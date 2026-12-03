#pragma once

#include "Bytecode.h"
#include "PatchModule.h"
#include "ScriptTask.h"

#include <array>
#include <memory>
#include <variant>
#include <vector>

namespace bitforge::scripting
{
	class ScriptWorld;

	enum class DebugMode { Interpreted, Hybrid, NativeOnly };
	enum class TargetKind { Missing, Bytecode, Native };

	// Ordered from the outermost caller to the call site nearest the fault.
	// The captured fault identity lets the editor match the trace to the play-world failure.
	struct DebugFaultTrace
	{
		static constexpr std::size_t MaxDepth = 128;
		std::array<SourceLocation, MaxDepth> callers{};
		std::size_t count = 0;
		Fault fault = Fault::None;
		SourceLocation location;
	};

	struct DebugFunctionProfile
	{
		FunctionId function;
		TargetKind backend;
		std::uint64_t calls = 0;
		std::uint64_t faults = 0;
		std::uint64_t wall_ns = 0;
		std::uint64_t self_wall_ns = 0;
	};

	struct DebugNodeProfile
	{
		FunctionId function;
		Id node;
		TargetKind backend;
		std::uint64_t operations = 0;
		std::uint64_t self_wall_ns = 0;
	};

	struct DebugExecutedNode
	{
		Id node;
		bool bytecode;
		bool native;
	};

	enum class DebugResume { Wait, Continue, StepNode };

	struct DebugSlot
	{
		enum class Kind { Parameter, Local } kind;
		std::size_t index;
		bool operator==(const DebugSlot&) const = default;
	};

	struct DebugStructField
	{
		Id id;
		ValueType type;
		Scalar value;
		std::optional<std::string> text{};
		std::vector<DebugStructField> fields{};
	};

	struct DebugValue
	{
		ValueType type;
		Scalar value;
		std::optional<std::string> text{};
		std::vector<DebugStructField> fields{};
	};

	struct DebugFrameWatch
	{
		std::size_t frame_from_top;
		DebugSlot slot;
		bool operator==(const DebugFrameWatch&) const = default;
	};

	struct DebugActorWatch
	{
		enum class Kind { ScriptField, NativeProperty } kind;
		Id member;
		bool operator==(const DebugActorWatch&) const = default;
	};
	using DebugWatch = std::variant<DebugFrameWatch, DebugActorWatch>;

	struct DebugActorInspection
	{
		struct Property
		{
			DebugActorWatch watch;
			std::string name;
			std::optional<DebugValue> value;
		};
		Id entity;
		Id asset;
		std::string name;
		std::string native_type;
		std::vector<Property> properties;
	};

	struct DebugCondition
	{
		DebugSlot slot;
		ValueType type;
		Scalar equals;
	};

	// Parse argN, localN, a frame-qualified slot, or self.field.ID / self.native.ID.
	std::optional<DebugWatch> ParseDebugWatch(std::string_view text);
	// Parse argN:type=value or localN:type=value using compiler scalar syntax.
	std::optional<DebugCondition> ParseBreakpointCondition(std::string_view text);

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

		// Supply the running world when compiling or publishing during play.
		bool ManualCompile(std::span<const Source* const> assets, ScriptWorld* world = nullptr);
		void Publish(ScriptWorld* world = nullptr);
		void Stop();
		bool Running() const;
		bool WaitingForNative() const;
		bool NativeBuildReady() const noexcept;
		bool WaitingForStructuralReload() const;
		bool LastNativeBuildReusedObject() const noexcept;
		// Owner-thread controls. Synchronous calls retain their initial capture.
		// A paused update uses the active capture when it resumes.
		void StartProfiling(bool include_nodes = false);
		std::vector<DebugFunctionProfile> FinishProfiling(std::vector<DebugNodeProfile>* nodes = nullptr);
		// Owner-thread controls for recent execution of the selected graph.
		void WatchExecution(FunctionId graph);
		void DrainExecution(std::vector<DebugExecutedNode>& nodes);
		// Owner-thread play controls for interpreted and hybrid updates. A paused update retains only
		// VM state. The actor binding is reacquired on every resume.
		void SetBreakpoint(FunctionId graph, Id node, bool enabled, std::optional<DebugCondition> condition = {});
		bool UpdateWorld(ScriptWorld& world, float dt, DebugResume action = DebugResume::Wait);
		// Debug play's world-bound task group. Available after the first world update.
		ScriptWorldTaskScope* TaskScope() noexcept;
		bool Paused() const noexcept;
		std::optional<BytecodeFrameView> InspectPaused(std::size_t from_top = 0) const noexcept;
	// The view expires when the paused update completes or is discarded.
	std::optional<std::string_view> ReadPausedString(Scalar value) const noexcept;
		std::span<const StructField> ReadPausedStruct(ValueType type, Scalar value) const noexcept;
		// Object watches require the current live world. These APIs return copies
		// and never expose scene component addresses to the debugger UI.
		std::optional<DebugValue> InspectWatch(DebugWatch watch, const ScriptWorld* world = nullptr) const;
		std::optional<DebugActorInspection> InspectActor(const ScriptWorld& world) const;
		std::optional<DebugActorInspection> InspectObject(const ScriptWorld& world, Scalar value) const;
		std::optional<DebugActorInspection> InspectObject(const ScriptWorld& world, ValueType type, Scalar value) const;
		void DiscardPausedUpdate() noexcept;
		TargetKind Target(FunctionId id) const;
		const CompileError& Diagnostic() const;
		// Owner-thread only. Creating the lifecycle adapter clears its fault trace.
		LifecycleBackend Lifecycle() noexcept;
		const DebugFaultTrace& LifecycleFaultTrace() const noexcept;

		// Called by the play-session host for configured lifecycle entries.
		// Native/VM calls inside the invocation share the captured target table.
		RunResult RunLifecycle(FunctionId id, std::span<const Scalar> parameters = {}, NativeHost native = {},
			DebugFaultTrace* trace = nullptr) const;

	private:
		static void WorldStopping(void* context) noexcept;
		Id ResolvePausedActor(const ScriptWorld& world) const;
		std::optional<DebugValue> ReadActorWatch(const ScriptWorld& world, Id entity, DebugActorWatch watch) const;
		bool MigrateVariables(ScriptWorld& world, const ScriptVariableDefinitions& definitions);
		struct State;
		std::unique_ptr<State> state;
	};
}
