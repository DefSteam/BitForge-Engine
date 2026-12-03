#pragma once

#include "Bytecode.h"
#include "ScriptObjectStorage.h"
#include "StringStorage.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bitforge::scripting
{
	// A detached bytecode invocation on the engine's shared job system. Values are
	// scalar values plus string arguments copied from an immutable snapshot and
	// strong-object tokens covered by an owner-thread root snapshot. Worker code
	// cannot resolve objects or call engine bindings.
	// Dropping the last task handle requests cancellation and joins its job.
	class ScriptTask
	{
	public:
		static std::optional<ScriptTask> Start(std::shared_ptr<const VerifiedBytecode> program,
			FunctionId entry, std::vector<Scalar> arguments, Limits limits, std::string& error,
			std::shared_ptr<const StrongObjectTaskRoots> strong_roots = {},
			std::shared_ptr<const StringTaskRoots> string_roots = {});

		void Cancel() noexcept;
		bool Running() const noexcept;
		bool Ready() const noexcept;
		void Wait() const;
		std::optional<RunResult> Result() const noexcept;
		bool ReadStringResult(std::string& value) const noexcept;

	private:
		struct State;
		explicit ScriptTask(std::shared_ptr<State> state) : state(std::move(state)) {}
		std::shared_ptr<State> state;
	};

	// A joined, side-effect-isolated parallel loop. Each iteration receives its
	// zero-based index and writes one result slot; no engine host is available.
	class ScriptParallelLoop
	{
	public:
		static std::optional<ScriptParallelLoop> Start(std::shared_ptr<const VerifiedBytecode> program,
			FunctionId body, std::uint32_t count, Limits limits, std::string& error);

		void Cancel() noexcept;
		bool Running() const noexcept;
		bool Ready() const noexcept;
		void Wait() const;
		std::size_t Size() const noexcept;
		std::optional<RunResult> Result(std::size_t index) const noexcept;

	private:
		struct State;
		explicit ScriptParallelLoop(std::shared_ptr<State> state) : state(std::move(state)) {}
		std::shared_ptr<State> state;
	};

	// A structured cancellation/join scope for independent ScriptTask children.
	// It owns task handles and joins every child before leaving scope.
	class ScriptTaskGroup
	{
	public:
		ScriptTaskGroup() = default;
		~ScriptTaskGroup();
		ScriptTaskGroup(const ScriptTaskGroup&) = delete;
		ScriptTaskGroup& operator=(const ScriptTaskGroup&) = delete;

		bool Spawn(std::shared_ptr<const VerifiedBytecode> program, FunctionId entry,
			std::vector<Scalar> arguments, Limits limits, std::string& error,
			std::shared_ptr<const StrongObjectTaskRoots> strong_roots = {},
			std::shared_ptr<const StringTaskRoots> string_roots = {});
		void Cancel() noexcept;
		bool Ready() const noexcept;
		void Wait() const;
		std::size_t Size() const noexcept { return tasks.size(); }
		std::optional<RunResult> Result(std::size_t index) const noexcept;
		bool ReadStringResult(std::size_t index, std::string& value) const noexcept;

	private:
		std::vector<ScriptTask> tasks;
	};
}
