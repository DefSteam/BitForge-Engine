#pragma once

#include "Bytecode.h"
#include "PatchModule.h"

#include <memory>

namespace bitforge::scripting
{
	enum class DebugMode { Interpreted, Hybrid, NativeOnly };
	enum class TargetKind { Missing, Bytecode, Native };

	// Editor-internal play-session controller. The owner calls ManualCompile,
	// Publish and Stop between world updates. Job workers only build modules.
	class DebugSession
	{
	public:
		DebugSession(NativePatch::Toolchain toolchain, BindingSignatures bindings,
			DebugMode mode = DebugMode::Hybrid);
		~DebugSession();
		DebugSession(const DebugSession&) = delete;
		DebugSession& operator=(const DebugSession&) = delete;

		bool ManualCompile(std::span<const Source* const> assets);
		void Publish();
		void Stop();
		bool Running() const;
		bool WaitingForNative() const;
		TargetKind Target(FunctionId id) const;
		const CompileError& Diagnostic() const;
		LifecycleBackend Lifecycle() noexcept;

		// Called by the play-session host for configured lifecycle entries.
		// Native/VM calls inside the invocation share the captured target table.
		RunResult RunLifecycle(FunctionId id, std::span<const Scalar> parameters = {}, NativeHost native = {}) const;

	private:
		struct State;
		std::unique_ptr<State> state;
	};
}
