#include "ScriptTask.h"
#include "ScriptWorld.h"

#include "wiJobSystem.h"

#include <algorithm>
#include <array>
#include <exception>
#include <limits>
#include <set>
#include <utility>

namespace bitforge::scripting
{
	struct ScriptTask::State
	{
		~State()
		{
			cancelled.store(true, std::memory_order_release);
			wi::jobsystem::Wait(job);
		}

		std::shared_ptr<const VerifiedBytecode> program;
		FunctionId entry;
		std::vector<Scalar> arguments;
		Limits limits;
		std::shared_ptr<const StrongObjectTaskRoots> strong_roots;
		StringStorage strings;
		StructStorage structs;
		ValueType result_type = ValueType::Void;
		wi::jobsystem::context job;
		std::atomic_bool cancelled = false;
		std::atomic_bool started = false;
		std::atomic_bool completed = false;
		RunResult result;
	};

	namespace
	{
		bool WorkerSafe(ValueType type, const StructLayouts& layouts, bool& uses_structs,
			bool& uses_strong_objects, bool& uses_strings, std::set<ValueType>& active, std::size_t depth = 1)
		{
			if (IsStructType(type))
			{
				uses_structs = true;
				const auto layout = layouts.find(type);
				if (depth > MaxStructDepth || layout == layouts.end() || layout->second.empty() ||
					layout->second.size() > MaxStructFields || !active.insert(type).second)
					return false;
				for (const auto& field : layout->second)
					if (!WorkerSafe(field.type, layouts, uses_structs, uses_strong_objects, uses_strings, active, depth + 1))
					{
						active.erase(type);
						return false;
					}
				active.erase(type);
				return true;
			}
			if (type == ValueType::Object)
				return false;
			if (type == ValueType::Void)
				return true;
			uses_strong_objects = uses_strong_objects || type == ValueType::StrongObject;
			uses_strings = uses_strings || type == ValueType::String;
			return true;
		}

		bool WorkerSafeCallGraph(const VerifiedBytecode& program, FunctionId entry, bool& uses_structs,
			bool& uses_strong_objects, bool& uses_strings, std::string& error)
		{
			const auto& functions = program.Functions();
			std::set<FunctionId> visited;
			std::vector<FunctionId> pending{entry};
			while (!pending.empty())
			{
				const auto id = pending.back();
				pending.pop_back();
				if (!visited.insert(id).second)
					continue;
				const auto function = functions.find(id);
				if (function == functions.end())
				{
					error = "script task call target is missing";
					return false;
				}
				const auto& body = function->second;
				const auto safe_type = [&](ValueType type) {
					std::set<ValueType> active;
					return WorkerSafe(type, body.struct_layouts, uses_structs, uses_strong_objects, uses_strings, active);
				};
				if (!safe_type(body.signature.result) ||
					!std::ranges::all_of(body.signature.parameters, safe_type) ||
					!std::ranges::all_of(body.registers, safe_type) ||
					!std::ranges::all_of(body.locals, [&](const LocalSlot& local) { return safe_type(local.type); }))
				{
					error = "script task values must be scalar, string, strong_object, or bounded value structs without weak objects";
					return false;
				}
				for (const auto& operation : body.code)
				{
					if (operation.opcode == Opcode::Native)
					{
						error = "script task call graphs cannot access engine bindings";
						return false;
					}
					if (operation.opcode == Opcode::Call)
						pending.push_back(operation.callee);
				}
			}
			return true;
		}

		bool StructContains(ValueType type, const StructLayouts& layouts, ValueType wanted,
			std::set<ValueType>& active, std::size_t depth = 1)
		{
			if (type == wanted)
				return true;
			if (!IsStructType(type) || depth > MaxStructDepth || !active.insert(type).second)
				return false;
			const auto layout = layouts.find(type);
			if (layout == layouts.end())
			{
				active.erase(type);
				return false;
			}
			for (const auto& field : layout->second)
				if (StructContains(field.type, layouts, wanted, active, depth + 1))
				{
					active.erase(type);
					return true;
				}
			active.erase(type);
			return false;
		}

		bool CopyTaskValue(ValueType type, Scalar value, const StructLayouts& layouts, const EnumCases& enum_cases,
			StructAccess source, StructAccess destination,
			const StringTaskRoots* string_roots, StringStorage& strings, StrongObjectAccess strong_objects,
			Scalar& copied, std::size_t depth = 1, std::size_t* budget = nullptr)
		{
			std::size_t local_budget = MaxExpandedStructFields;
			if (budget == nullptr)
				budget = &local_budget;
			if (IsStructType(type))
			{
				if (depth > MaxStructDepth)
					return false;
				std::span<const StructField> fields;
				if (!source.Read(type, value, fields) || fields.size() > *budget)
					return false;
				const auto layout = layouts.find(type);
				if (layout == layouts.end() || layout->second.size() != fields.size() ||
					!std::equal(fields.begin(), fields.end(), layout->second.begin(), [](const auto& field, const auto& declared) {
						return field.id == declared.id && field.type == declared.type;
					}))
					return false;
				*budget -= fields.size();
				std::array<StructField, MaxStructFields> copy{};
				std::ranges::copy(fields, copy.begin());
				for (auto& field : std::span(copy).first(fields.size()))
					if (!CopyTaskValue(field.type, field.value, layouts, enum_cases, source, destination,
						string_roots, strings, strong_objects, field.value, depth + 1, budget))
						return false;
				return destination.Create(type, std::span(copy).first(fields.size()), copied);
			}
			if (type == ValueType::String)
				return string_roots != nullptr && string_roots->CopyTo(value, strings, copied);
			if (type == ValueType::StrongObject)
			{
				if (!strong_objects.Valid(value))
					return false;
				copied = value;
				return true;
			}
			if (type == ValueType::Object || type == ValueType::Void)
				return false;
			if (IsEnumType(type))
			{
				const auto cases = enum_cases.find(type);
				if (cases == enum_cases.end() ||
					!std::binary_search(cases->second.begin(), cases->second.end(), DecodeU64(value)))
					return false;
			}
			else if (!ValidScalar(type, value))
				return false;
			copied = value;
			return true;
		}

		bool CopyTaskResultValue(ValueType type, Scalar value, const StructLayouts& layouts, const EnumCases& enum_cases,
			StructAccess source, StructAccess destination, StringAccess source_strings, StringAccess destination_strings,
			const std::shared_ptr<const StrongObjectTaskRoots>& task_roots, wi::gameplay::ObjectRuntime* runtime,
			StrongObjectAccess destination_strong_objects, Scalar& copied, std::size_t depth = 1,
			std::size_t* budget = nullptr)
		{
			std::size_t local_budget = MaxExpandedStructFields;
			if (budget == nullptr)
				budget = &local_budget;
			if (IsStructType(type))
			{
				if (depth > MaxStructDepth)
					return false;
				std::span<const StructField> fields;
				const auto layout = layouts.find(type);
				if (!source.Read(type, value, fields) || layout == layouts.end() ||
					fields.size() > *budget || layout->second.size() != fields.size() ||
					!std::equal(fields.begin(), fields.end(), layout->second.begin(), [](const auto& field, const auto& declared) {
						return field.id == declared.id && field.type == declared.type;
					}))
					return false;
				*budget -= fields.size();
				std::array<StructField, MaxStructFields> copy{};
				std::ranges::copy(fields, copy.begin());
				for (auto& field : std::span(copy).first(fields.size()))
					if (!CopyTaskResultValue(field.type, field.value, layouts, enum_cases, source, destination,
						source_strings, destination_strings, task_roots, runtime, destination_strong_objects,
						field.value, depth + 1, budget))
						return false;
				return destination.Create(type, std::span(copy).first(fields.size()), copied);
			}
			if (type == ValueType::String)
			{
				std::string_view text;
				return source_strings.Read(value, text) && destination_strings.Intern(text, copied);
			}
			if (type == ValueType::StrongObject)
			{
				if (value == 0)
				{
					copied = 0;
					return true;
				}
				Scalar object = 0;
				return runtime != nullptr && task_roots && task_roots->ToObject(*runtime, value, object) &&
					destination_strong_objects.Create(object, copied);
			}
			if (type == ValueType::Object || type == ValueType::Void)
				return false;
			if (IsEnumType(type))
			{
				const auto cases = enum_cases.find(type);
				if (cases == enum_cases.end() ||
					!std::binary_search(cases->second.begin(), cases->second.end(), DecodeU64(value)))
					return false;
			}
			else if (!ValidScalar(type, value))
				return false;
			copied = value;
			return true;
		}
	}

	std::optional<ScriptTask> ScriptTask::Start(std::shared_ptr<const VerifiedBytecode> program,
		FunctionId entry, std::vector<Scalar> arguments, Limits limits, std::string& error,
		std::shared_ptr<const StrongObjectTaskRoots> strong_roots,
		std::shared_ptr<const StringTaskRoots> string_roots, StructAccess source_structs)
	{
		error.clear();
		if (!program)
		{
			error = "script task requires verified bytecode";
			return std::nullopt;
		}
		const auto& functions = program->Functions();
		const auto root = functions.find(entry);
		if (root == functions.end())
		{
			error = "script task entry does not exist";
			return std::nullopt;
		}
		if (arguments.size() != root->second.signature.parameters.size())
		{
			error = "script task argument count does not match its entry";
			return std::nullopt;
		}
		bool uses_structs = false;
		bool uses_strong_objects = false;
		bool uses_strings = false;
		if (!WorkerSafeCallGraph(*program, entry, uses_structs, uses_strong_objects, uses_strings, error))
			return std::nullopt;
		if (uses_strong_objects && !strong_roots)
		{
			error = "strong-object task graphs require an owner-thread root snapshot";
			return std::nullopt;
		}
		const bool struct_arguments = std::ranges::any_of(root->second.signature.parameters, IsStructType);
		if (struct_arguments && (!source_structs.read || !source_structs.context))
		{
			error = "value-struct task arguments require an owner-thread struct snapshot";
			return std::nullopt;
		}
		bool string_arguments = false;
		bool strong_arguments = false;
		for (const auto type : root->second.signature.parameters)
		{
			if (type == ValueType::String)
				string_arguments = true;
			if (type == ValueType::StrongObject)
				strong_arguments = true;
			if (IsStructType(type))
			{
				std::set<ValueType> active;
				string_arguments = string_arguments || StructContains(type, root->second.struct_layouts,
					ValueType::String, active);
				active.clear();
				strong_arguments = strong_arguments || StructContains(type, root->second.struct_layouts,
					ValueType::StrongObject, active);
			}
		}
		if (string_arguments && !string_roots)
		{
			error = "string task graphs require an immutable argument snapshot";
			return std::nullopt;
		}
		if (strong_arguments && !strong_roots)
		{
			error = "strong-object task arguments require an owner-thread root snapshot";
			return std::nullopt;
		}
		if (strong_roots)
		{
			const auto access = strong_roots->Access();
			for (std::size_t i = 0; i < arguments.size(); ++i)
				if (root->second.signature.parameters[i] == ValueType::StrongObject && !access.Valid(arguments[i]))
				{
					error = "strong-object task argument is not retained by its root snapshot";
					return std::nullopt;
				}
		}

		auto task = std::make_shared<State>();
		const auto result_type = root->second.signature.result;
		const auto destination_structs = task->structs.Access(strong_roots ? strong_roots->Access() : StrongObjectAccess{});
		std::size_t struct_field_budget = MaxExpandedStructFields;
		for (std::size_t i = 0; i < arguments.size(); ++i)
		{
			const auto type = root->second.signature.parameters[i];
			if (type == ValueType::String)
			{
				Scalar copied = 0;
				if (!string_roots->CopyTo(arguments[i], task->strings, copied))
				{
					error = "string task argument is not present in its root snapshot";
					return std::nullopt;
				}
				arguments[i] = copied;
			}
			else if (IsStructType(type))
			{
				Scalar copied = 0;
				if (!CopyTaskValue(type, arguments[i], root->second.struct_layouts, root->second.enum_cases,
					source_structs, destination_structs, string_roots.get(), task->strings,
					strong_roots ? strong_roots->Access() : StrongObjectAccess{}, copied, 1, &struct_field_budget))
				{
					error = "value-struct task argument is not valid in its supplied snapshots";
					return std::nullopt;
				}
				arguments[i] = copied;
			}
		}
		task->program = std::move(program);
		task->entry = entry;
		task->arguments = std::move(arguments);
		task->limits = limits;
		task->strong_roots = std::move(strong_roots);
		task->result_type = result_type;
		task->limits.cancellation = &task->cancelled;
		wi::jobsystem::Execute(task->job, [task_state = task.get()](wi::jobsystem::JobArgs) noexcept
		{
			task_state->started.store(true, std::memory_order_release);
			try
			{
				NativeHost host;
				host.strings = task_state->strings.Access();
				if (task_state->strong_roots)
					host.strong_objects = task_state->strong_roots->Access();
				host.structs = task_state->structs.Access(host.strong_objects);
				task_state->result = Execute(*task_state->program, task_state->entry, task_state->arguments,
					host, task_state->limits);
			}
			catch (...)
			{
				task_state->result = {Fault::Runtime, 0, {task_state->entry, 0, 0}};
			}
			task_state->completed.store(true, std::memory_order_release);
		});
		return ScriptTask(std::move(task));
	}

	void ScriptTask::Cancel() noexcept
	{
		if (state && !state->completed.load(std::memory_order_acquire))
			state->cancelled.store(true, std::memory_order_release);
	}

	bool ScriptTask::Running() const noexcept
	{
		return state && state->started.load(std::memory_order_acquire) &&
			!state->completed.load(std::memory_order_acquire);
	}

	bool ScriptTask::Ready() const noexcept
	{
		return state && state->completed.load(std::memory_order_acquire);
	}

	void ScriptTask::Wait() const
	{
		if (state)
			wi::jobsystem::Wait(state->job);
	}

	std::optional<RunResult> ScriptTask::Result() const noexcept
	{
		if (!Ready())
			return std::nullopt;
		return state->result;
	}

	bool ScriptTask::ReadStringResult(std::string& value) const noexcept
	{
		if (!Ready() || state->result.fault != Fault::None || state->result_type != ValueType::String)
			return false;
		std::string_view text;
		if (!state->strings.Access().Read(state->result.value, text))
			return false;
		try
		{
			value.assign(text);
			return true;
		}
		catch (...)
		{
			return false;
		}
	}

	bool ScriptTask::ReadStructResult(ValueType type, StructAccess structs, StringAccess strings,
		wi::gameplay::ObjectRuntime* runtime, StrongObjectAccess strong_objects, Scalar& value) const noexcept
	{
		if (!Ready() || state->result.fault != Fault::None || type != state->result_type || !IsStructType(type))
			return false;
		const auto function = state->program->Functions().find(state->entry);
		if (function == state->program->Functions().end() || !structs.create)
			return false;
		std::size_t budget = MaxExpandedStructFields;
		Scalar copied = 0;
		const auto source_structs = state->structs.Access(state->strong_roots ? state->strong_roots->Access() : StrongObjectAccess{});
		if (!CopyTaskResultValue(type, state->result.value, function->second.struct_layouts,
			function->second.enum_cases, source_structs, structs, state->strings.Access(), strings,
			state->strong_roots, runtime, strong_objects, copied, 1, &budget))
			return false;
		value = copied;
		return true;
	}

	void ScriptTask::ReleaseStrongRoots() noexcept
	{
		// The worker reads this shared pointer while executing. Completion's
		// release store/acquire load makes the reset safe only after Execute ends.
		if (state && Ready())
			state->strong_roots.reset();
	}

	struct ScriptParallelLoop::State
	{
		~State()
		{
			cancelled.store(true, std::memory_order_release);
			wi::jobsystem::Wait(job);
		}

		std::shared_ptr<const VerifiedBytecode> program;
		FunctionId body;
		ValueType index_type = ValueType::I32;
		ValueType result_type = ValueType::Void;
		Limits limits;
		wi::jobsystem::context job;
		std::atomic_bool cancelled = false;
		std::atomic_bool started = false;
		std::atomic_bool completed = false;
		std::atomic_uint32_t finished = 0;
		std::vector<RunResult> results;
		std::vector<std::unique_ptr<StringStorage>> strings;
		std::vector<std::unique_ptr<StructStorage>> structs;
	};

	std::optional<ScriptParallelLoop> ScriptParallelLoop::Start(std::shared_ptr<const VerifiedBytecode> program,
		FunctionId body, std::uint32_t count, Limits limits, std::string& error)
	{
		error.clear();
		if (!program)
		{
			error = "script parallel loop requires verified bytecode";
			return std::nullopt;
		}
		const auto function = program->Functions().find(body);
		if (function == program->Functions().end())
		{
			error = "script parallel loop body does not exist";
			return std::nullopt;
		}
		const auto& signature = function->second.signature;
		if (signature.parameters.size() != 1 ||
			(signature.parameters.front() != ValueType::I32 && signature.parameters.front() != ValueType::U32))
		{
			error = "script parallel loop body requires one i32 or u32 index parameter";
			return std::nullopt;
		}
		if (signature.result == ValueType::Void || IsObjectType(signature.result))
		{
			error = "script parallel loop body must return a scalar, enum, string, or value struct";
			return std::nullopt;
		}
		if (signature.parameters.front() == ValueType::I32 &&
			count > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) + 1u)
		{
			error = "script parallel loop index exceeds the i32 range";
			return std::nullopt;
		}
		bool uses_structs = false;
		bool uses_strong_objects = false;
		bool uses_strings = false;
		if (!WorkerSafeCallGraph(*program, body, uses_structs, uses_strong_objects, uses_strings, error))
			return std::nullopt;
		if (uses_strong_objects)
		{
			error = "parallel loop graphs cannot use managed strong-object values without per-iteration root snapshots";
			return std::nullopt;
		}

		auto loop = std::make_shared<State>();
		loop->program = std::move(program);
		loop->body = body;
		loop->index_type = signature.parameters.front();
		loop->result_type = signature.result;
		loop->limits = limits;
		loop->limits.cancellation = &loop->cancelled;
		loop->results.resize(count);
		loop->strings.reserve(count);
		loop->structs.reserve(count);
		for (std::uint32_t index = 0; index < count; ++index)
		{
			loop->strings.push_back(std::make_unique<StringStorage>());
			loop->structs.push_back(std::make_unique<StructStorage>());
		}
		if (count == 0)
		{
			loop->completed.store(true, std::memory_order_release);
			return ScriptParallelLoop(std::move(loop));
		}

		wi::jobsystem::Dispatch(loop->job, count, 1, [state = loop.get()](wi::jobsystem::JobArgs args) noexcept
		{
			state->started.store(true, std::memory_order_release);
			const Scalar index = state->index_type == ValueType::U32 ? EncodeU32(args.jobIndex) :
				static_cast<Scalar>(args.jobIndex);
			try
			{
				NativeHost host;
				host.strings = state->strings[args.jobIndex]->Access();
				host.structs = state->structs[args.jobIndex]->Access();
				state->results[args.jobIndex] = Execute(*state->program, state->body,
					std::span<const Scalar>{&index, 1}, host, state->limits);
			}
			catch (...)
			{
				state->results[args.jobIndex] = {Fault::Runtime, 0, {state->body, 0, 0}};
			}
			if (state->finished.fetch_add(1, std::memory_order_acq_rel) + 1 == state->results.size())
				state->completed.store(true, std::memory_order_release);
		});
		return ScriptParallelLoop(std::move(loop));
	}

	void ScriptParallelLoop::Cancel() noexcept
	{
		if (state && !state->completed.load(std::memory_order_acquire))
			state->cancelled.store(true, std::memory_order_release);
	}

	bool ScriptParallelLoop::Running() const noexcept
	{
		return state && state->started.load(std::memory_order_acquire) &&
			!state->completed.load(std::memory_order_acquire);
	}

	bool ScriptParallelLoop::Ready() const noexcept
	{
		return state && state->completed.load(std::memory_order_acquire);
	}

	void ScriptParallelLoop::Wait() const
	{
		if (state)
			wi::jobsystem::Wait(state->job);
	}

	std::size_t ScriptParallelLoop::Size() const noexcept
	{
		return state ? state->results.size() : 0;
	}

	std::optional<RunResult> ScriptParallelLoop::Result(std::size_t index) const noexcept
	{
		if (!Ready() || index >= state->results.size())
			return std::nullopt;
		return state->results[index];
	}

	bool ScriptParallelLoop::ReadStringResult(std::size_t index, std::string& value) const noexcept
	{
		if (!Ready() || index >= state->results.size() || state->results[index].fault != Fault::None ||
			state->result_type != ValueType::String)
			return false;
		std::string_view text;
		if (!state->strings[index]->Access().Read(state->results[index].value, text))
			return false;
		try
		{
			value.assign(text);
			return true;
		}
		catch (...)
		{
			return false;
		}
	}

	bool ScriptParallelLoop::ReadStructResult(std::size_t index, ValueType type, StructAccess structs,
		StringAccess strings, Scalar& value) const noexcept
	{
		if (!Ready() || index >= state->results.size() || state->results[index].fault != Fault::None ||
			type != state->result_type || !IsStructType(type) || !structs.create)
			return false;
		const auto function = state->program->Functions().find(state->body);
		if (function == state->program->Functions().end())
			return false;
		std::size_t budget = MaxExpandedStructFields;
		Scalar copied = 0;
		if (!CopyTaskResultValue(type, state->results[index].value, function->second.struct_layouts,
			function->second.enum_cases, state->structs[index]->Access(), structs,
			state->strings[index]->Access(), strings, {}, nullptr, {}, copied, 1, &budget))
			return false;
		value = copied;
		return true;
	}

	ScriptTaskGroup::~ScriptTaskGroup()
	{
		CancelAndWaitUnchecked();
	}

	bool ScriptTaskGroup::Spawn(std::shared_ptr<const VerifiedBytecode> program, FunctionId entry,
		std::vector<Scalar> arguments, Limits limits, std::string& error,
		std::shared_ptr<const StrongObjectTaskRoots> strong_roots,
		std::shared_ptr<const StringTaskRoots> string_roots, StructAccess structs)
	{
		if (!OnOwnerThread())
		{
			error = "script task group may only be used on its owner thread";
			return false;
		}
		auto task = ScriptTask::Start(std::move(program), entry, std::move(arguments), limits, error,
			std::move(strong_roots), std::move(string_roots), structs);
		if (!task)
			return false;
		tasks.push_back(std::move(*task));
		return true;
	}

	void ScriptTaskGroup::Cancel() noexcept
	{
		if (!OnOwnerThread())
			return;
		for (auto& task : tasks)
			task.Cancel();
	}

	void ScriptTaskGroup::CancelAndWait() noexcept
	{
		if (!OnOwnerThread())
			return;
		CancelAndWaitUnchecked();
	}

	void ScriptTaskGroup::CancelAndWaitUnchecked() noexcept
	{
		for (auto& task : tasks)
			task.Cancel();
		for (const auto& task : tasks)
			task.Wait();
		for (auto& task : tasks)
			task.ReleaseStrongRoots();
	}

	bool ScriptTaskGroup::Running(std::size_t index) const noexcept
	{
		return OnOwnerThread() && index < tasks.size() && tasks[index].Running();
	}

	bool ScriptTaskGroup::Ready() const noexcept
	{
		return OnOwnerThread() &&
			std::ranges::all_of(tasks, [](const ScriptTask& task) { return task.Ready(); });
	}

	void ScriptTaskGroup::Wait() const
	{
		if (!OnOwnerThread())
			return;
		for (const auto& task : tasks)
			task.Wait();
	}

	std::optional<RunResult> ScriptTaskGroup::Result(std::size_t index) const noexcept
	{
		if (!OnOwnerThread() || index >= tasks.size())
			return std::nullopt;
		return tasks[index].Result();
	}

	bool ScriptTaskGroup::ReadStringResult(std::size_t index, std::string& value) const noexcept
	{
		return OnOwnerThread() && index < tasks.size() && tasks[index].ReadStringResult(value);
	}

	bool ScriptTaskGroup::ReadStructResult(std::size_t index, ValueType type, StructAccess structs,
		StringAccess strings, wi::gameplay::ObjectRuntime* runtime, StrongObjectAccess strong_objects,
		Scalar& value) const noexcept
	{
		return OnOwnerThread() && index < tasks.size() &&
			tasks[index].ReadStructResult(type, structs, strings, runtime, strong_objects, value);
	}

	ScriptWorldTaskScope::ScriptWorldTaskScope(ScriptWorld& owner)
		: world(&owner), owner_thread(std::this_thread::get_id())
	{
		handler_id = world->AddStopHandler(this, Stop);
		if (handler_id == 0)
			world = nullptr;
	}

	ScriptWorldTaskScope::~ScriptWorldTaskScope()
	{
		// The registered callback stores this object's address. Destroying the
		// scope elsewhere could race ScriptWorld::Stop() and leave a dangling
		// callback context, so fail loudly instead of risking use-after-free.
		if (!OnOwnerThread())
			std::terminate();
		if (world && handler_id != 0)
			world->RemoveStopHandler(handler_id);
		tasks.CancelAndWait();
	}

	bool ScriptWorldTaskScope::Spawn(std::shared_ptr<const VerifiedBytecode> program, FunctionId entry,
		std::vector<Scalar> arguments, Limits limits, std::string& error,
		std::shared_ptr<const StrongObjectTaskRoots> strong_roots,
		std::shared_ptr<const StringTaskRoots> string_roots, StructAccess structs)
	{
		if (!OnOwnerThread())
		{
			error = "script task scope may only be used on its play-world owner thread";
			return false;
		}
		if (!Valid())
		{
			error = "script task scope is not attached to a running play world";
			return false;
		}
		return tasks.Spawn(std::move(program), entry, std::move(arguments), limits, error,
		std::move(strong_roots), std::move(string_roots), structs);
	}

	void ScriptWorldTaskScope::Stop(void* context) noexcept
	{
		auto& scope = *static_cast<ScriptWorldTaskScope*>(context);
		if (!scope.OnOwnerThread())
			std::terminate();
		scope.handler_id = 0;
		scope.world = nullptr;
		scope.tasks.CancelAndWait();
	}
}
