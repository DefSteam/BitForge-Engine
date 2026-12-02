#include "ScriptTask.h"

#include "wiJobSystem.h"

#include <algorithm>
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
			return type != ValueType::String && !IsStructType(type);
		}
	}

	std::optional<ScriptTask> ScriptTask::Start(std::shared_ptr<const VerifiedBytecode> program,
		FunctionId entry, std::vector<Scalar> arguments, Limits limits, std::string& error)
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
				return std::nullopt;
			}
			const auto& body = function->second;
			if (!WorkerSafe(body.signature.result) ||
				!std::ranges::all_of(body.signature.parameters, WorkerSafe) ||
				!std::ranges::all_of(body.registers, WorkerSafe) ||
				!std::ranges::all_of(body.locals, [&](const LocalSlot& local) { return WorkerSafe(local.type); }))
			{
				error = "script tasks currently support scalar values only";
				return std::nullopt;
			}
			for (const auto& operation : body.code)
			{
				if (operation.opcode == Opcode::Native)
				{
					error = "script task call graphs cannot access engine bindings";
					return std::nullopt;
				}
				if (operation.opcode == Opcode::Call)
					pending.push_back(operation.callee);
			}
		}

		auto task = std::make_shared<State>();
		task->program = std::move(program);
		task->entry = entry;
		task->arguments = std::move(arguments);
		task->limits = limits;
		task->limits.cancellation = &task->cancelled;
		wi::jobsystem::Execute(task->job, [task_state = task.get()](wi::jobsystem::JobArgs) noexcept
		{
			task_state->started.store(true, std::memory_order_release);
			try
			{
				task_state->result = Execute(*task_state->program, task_state->entry, task_state->arguments, {}, task_state->limits);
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

	ScriptTaskGroup::~ScriptTaskGroup()
	{
		Cancel();
		Wait();
	}

	bool ScriptTaskGroup::Spawn(std::shared_ptr<const VerifiedBytecode> program, FunctionId entry,
		std::vector<Scalar> arguments, Limits limits, std::string& error)
	{
		auto task = ScriptTask::Start(std::move(program), entry, std::move(arguments), limits, error);
		if (!task)
			return false;
		tasks.push_back(std::move(*task));
		return true;
	}

	void ScriptTaskGroup::Cancel() noexcept
	{
		for (auto& task : tasks)
			task.Cancel();
	}

	bool ScriptTaskGroup::Ready() const noexcept
	{
		return std::ranges::all_of(tasks, [](const ScriptTask& task) { return task.Ready(); });
	}

	void ScriptTaskGroup::Wait() const
	{
		for (const auto& task : tasks)
			task.Wait();
	}

	std::optional<RunResult> ScriptTaskGroup::Result(std::size_t index) const noexcept
	{
		if (index >= tasks.size())
			return std::nullopt;
		return tasks[index].Result();
	}
}
