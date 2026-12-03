#include "ScriptTask.h"
#include "ScriptWorld.h"

#include "wiJobSystem.h"

#include <algorithm>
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
		ValueType result_type = ValueType::Void;
		wi::jobsystem::context job;
		std::atomic_bool cancelled = false;
		std::atomic_bool started = false;
		std::atomic_bool completed = false;
		RunResult result;
	};

	namespace
	{
		bool WorkerSafe(ValueType type)
		{
			return type == ValueType::StrongObject || type == ValueType::String ||
				(type != ValueType::Object && !IsStructType(type));
		}

		bool WorkerSafeCallGraph(const VerifiedBytecode& program, FunctionId entry, bool& uses_strong_objects,
			bool& uses_strings, std::string& error)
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
				if (!WorkerSafe(body.signature.result) ||
					!std::ranges::all_of(body.signature.parameters, WorkerSafe) ||
					!std::ranges::all_of(body.registers, WorkerSafe) ||
					!std::ranges::all_of(body.locals, [&](const LocalSlot& local) { return WorkerSafe(local.type); }))
				{
					error = "script tasks currently support scalar values only";
					return false;
				}
				uses_strong_objects = uses_strong_objects || body.signature.result == ValueType::StrongObject ||
					std::ranges::find(body.signature.parameters, ValueType::StrongObject) != body.signature.parameters.end() ||
					std::ranges::find(body.registers, ValueType::StrongObject) != body.registers.end() ||
					std::ranges::any_of(body.locals, [](const LocalSlot& local) {
						return local.type == ValueType::StrongObject;
					});
				uses_strings = uses_strings || body.signature.result == ValueType::String ||
					std::ranges::find(body.signature.parameters, ValueType::String) != body.signature.parameters.end() ||
					std::ranges::find(body.registers, ValueType::String) != body.registers.end() ||
					std::ranges::any_of(body.locals, [](const LocalSlot& local) {
						return local.type == ValueType::String;
					});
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
	}

	std::optional<ScriptTask> ScriptTask::Start(std::shared_ptr<const VerifiedBytecode> program,
		FunctionId entry, std::vector<Scalar> arguments, Limits limits, std::string& error,
		std::shared_ptr<const StrongObjectTaskRoots> strong_roots,
		std::shared_ptr<const StringTaskRoots> string_roots)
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

		bool uses_strong_objects = false;
		bool uses_strings = false;
		if (!WorkerSafeCallGraph(*program, entry, uses_strong_objects, uses_strings, error))
			return std::nullopt;
		if (uses_strong_objects && !strong_roots)
		{
			error = "strong-object task graphs require an owner-thread root snapshot";
			return std::nullopt;
		}
		const bool string_arguments = std::ranges::find(root->second.signature.parameters, ValueType::String) !=
			root->second.signature.parameters.end();
		if (string_arguments && !string_roots)
		{
			error = "string task graphs require an immutable argument snapshot";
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
		if (string_roots)
		{
			for (std::size_t i = 0; i < arguments.size(); ++i)
				if (root->second.signature.parameters[i] == ValueType::String)
				{
					Scalar copied = 0;
					if (!string_roots->CopyTo(arguments[i], task->strings, copied))
					{
						error = "string task argument is not present in its root snapshot";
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
		Limits limits;
		wi::jobsystem::context job;
		std::atomic_bool cancelled = false;
		std::atomic_bool started = false;
		std::atomic_bool completed = false;
		std::atomic_uint32_t finished = 0;
		std::vector<RunResult> results;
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
		if (signature.parameters.front() == ValueType::I32 &&
			count > static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()) + 1u)
		{
			error = "script parallel loop index exceeds the i32 range";
			return std::nullopt;
		}
		bool uses_strong_objects = false;
		bool uses_strings = false;
		if (!WorkerSafeCallGraph(*program, body, uses_strong_objects, uses_strings, error))
			return std::nullopt;
		if (uses_strong_objects || uses_strings)
		{
			error = "parallel loop graphs do not accept strings or managed object references";
			return std::nullopt;
		}

		auto loop = std::make_shared<State>();
		loop->program = std::move(program);
		loop->body = body;
		loop->index_type = signature.parameters.front();
		loop->limits = limits;
		loop->limits.cancellation = &loop->cancelled;
		loop->results.resize(count);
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
				state->results[args.jobIndex] = Execute(*state->program, state->body,
					std::span<const Scalar>{&index, 1}, {}, state->limits);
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

	ScriptTaskGroup::~ScriptTaskGroup()
	{
		CancelAndWaitUnchecked();
	}

	bool ScriptTaskGroup::Spawn(std::shared_ptr<const VerifiedBytecode> program, FunctionId entry,
		std::vector<Scalar> arguments, Limits limits, std::string& error,
		std::shared_ptr<const StrongObjectTaskRoots> strong_roots,
		std::shared_ptr<const StringTaskRoots> string_roots)
	{
		if (!OnOwnerThread())
		{
			error = "script task group may only be used on its owner thread";
			return false;
		}
		auto task = ScriptTask::Start(std::move(program), entry, std::move(arguments), limits, error,
			std::move(strong_roots), std::move(string_roots));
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
		std::shared_ptr<const StringTaskRoots> string_roots)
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
			std::move(strong_roots), std::move(string_roots));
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
