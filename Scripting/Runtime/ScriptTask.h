#pragma once

#include "Bytecode.h"
#include "ScriptObjectStorage.h"
#include "StringStorage.h"
#include "StructStorage.h"

#include <memory>
#include <cstdint>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace bitforge::scripting
{
	class ScriptWorld;

	// A detached bytecode invocation on the engine's shared job system. Value
	// struct arguments are copied on the owner thread into task-owned storage;
	// nested strings and strong-object tokens use explicit immutable snapshots.
	// Weak object values and engine bindings are rejected. Worker code cannot
	// resolve actors or call engine bindings.
	// The optional StructAccess argument to Start/Spawn is borrowed only for the
	// synchronous owner-thread copy performed before the worker is scheduled.
	// Dropping the last task handle requests cancellation and joins its job.
	class ScriptTask
	{
	public:
		static std::optional<ScriptTask> Start(std::shared_ptr<const VerifiedBytecode> program,
			FunctionId entry, std::vector<Scalar> arguments, Limits limits, std::string& error,
			std::shared_ptr<const StrongObjectTaskRoots> strong_roots = {},
			std::shared_ptr<const StringTaskRoots> string_roots = {}, StructAccess structs = {});

		void Cancel() noexcept;
		bool Running() const noexcept;
		bool Ready() const noexcept;
		void Wait() const;
		std::optional<RunResult> Result() const noexcept;
		bool ReadStringResult(std::string& value) const noexcept;
		// Copies a completed struct result into caller-owned domains. Strong fields
		// require a live owner-thread runtime and destination strong-object storage.
		bool ReadStructResult(ValueType type, StructAccess structs, StringAccess strings,
			wi::gameplay::ObjectRuntime* runtime, StrongObjectAccess strong_objects, Scalar& value) const noexcept;

	private:
		friend class ScriptTaskGroup;
		// A pre-completion call is ignored so worker execution retains its roots.
		void ReleaseStrongRoots() noexcept;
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
		bool ReadStringResult(std::size_t index, std::string& value) const noexcept;
		bool ReadStructResult(std::size_t index, ValueType type, StructAccess structs,
			StringAccess strings, Scalar& value) const noexcept;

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
		// Create, use, and observe the group on one owner thread. Destruction may
		// happen elsewhere and still cancels and joins its children.
		ScriptTaskGroup() = default;
		~ScriptTaskGroup();
		ScriptTaskGroup(const ScriptTaskGroup&) = delete;
		ScriptTaskGroup& operator=(const ScriptTaskGroup&) = delete;

		bool Spawn(std::shared_ptr<const VerifiedBytecode> program, FunctionId entry,
			std::vector<Scalar> arguments, Limits limits, std::string& error,
			std::shared_ptr<const StrongObjectTaskRoots> strong_roots = {},
			std::shared_ptr<const StringTaskRoots> string_roots = {}, StructAccess structs = {});
		void Cancel() noexcept;
		void CancelAndWait() noexcept;
		bool Running(std::size_t index) const noexcept;
		bool Ready() const noexcept;
		void Wait() const;
		std::size_t Size() const noexcept { return OnOwnerThread() ? tasks.size() : 0; }
		std::optional<RunResult> Result(std::size_t index) const noexcept;
		bool ReadStringResult(std::size_t index, std::string& value) const noexcept;
		bool ReadStructResult(std::size_t index, ValueType type, StructAccess structs, StringAccess strings,
			wi::gameplay::ObjectRuntime* runtime, StrongObjectAccess strong_objects, Scalar& value) const noexcept;

	private:
		bool OnOwnerThread() const noexcept { return owner_thread == std::this_thread::get_id(); }
		void CancelAndWaitUnchecked() noexcept;
		std::thread::id owner_thread = std::this_thread::get_id();
		std::vector<ScriptTask> tasks;
	};

	// Owns a structured task group whose children are cancelled and joined when
	// their play world stops. Create, use, and destroy it on the world owner thread,
	// and create it only after ScriptWorld::Start().
	class ScriptWorldTaskScope
	{
	public:
		explicit ScriptWorldTaskScope(ScriptWorld& world);
		~ScriptWorldTaskScope();
		ScriptWorldTaskScope(const ScriptWorldTaskScope&) = delete;
		ScriptWorldTaskScope& operator=(const ScriptWorldTaskScope&) = delete;

		bool Valid() const noexcept { return OnOwnerThread() && world != nullptr && handler_id != 0; }
		bool Spawn(std::shared_ptr<const VerifiedBytecode> program, FunctionId entry,
			std::vector<Scalar> arguments, Limits limits, std::string& error,
			std::shared_ptr<const StrongObjectTaskRoots> strong_roots = {},
			std::shared_ptr<const StringTaskRoots> string_roots = {}, StructAccess structs = {});
		bool Ready() const noexcept { return OnOwnerThread() && tasks.Ready(); }
		bool Running(std::size_t index) const noexcept { return OnOwnerThread() && tasks.Running(index); }
		void Wait() const { if (OnOwnerThread()) tasks.Wait(); }
		std::size_t Size() const noexcept { return OnOwnerThread() ? tasks.Size() : 0; }
		std::optional<RunResult> Result(std::size_t index) const noexcept
		{
			return OnOwnerThread() ? tasks.Result(index) : std::nullopt;
		}
		bool ReadStructResult(std::size_t index, ValueType type, StructAccess structs, StringAccess strings,
			wi::gameplay::ObjectRuntime* runtime, StrongObjectAccess strong_objects, Scalar& value) const noexcept
		{
			return OnOwnerThread() && tasks.ReadStructResult(index, type, structs, strings, runtime,
				strong_objects, value);
		}

	private:
		static void Stop(void* context) noexcept;
		bool OnOwnerThread() const noexcept { return owner_thread == std::this_thread::get_id(); }
		ScriptWorld* world = nullptr;
		std::uint64_t handler_id = 0;
		std::thread::id owner_thread;
		ScriptTaskGroup tasks;
	};
}
