#include "DebugSession.h"
#include "StringStorage.h"
#include "StructStorage.h"
#include "ScriptObjectStorage.h"
#include "ScriptTask.h"
#include "EngineBinding.h"
#include "EngineBindingSignatures.h"
#include "ScriptWorld.h"
#include "wiJobSystem.h"
#include "wiScene.h"

#include <array>
#include <bit>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <fcntl.h>
#include <spawn.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>

extern char** environ;

using namespace bitforge::scripting;
using namespace wi::gameplay;

namespace
{
	std::filesystem::path test_executable;
	constexpr FunctionId answer{100, 101};
	constexpr FunctionId caller{100, 150};
	constexpr FunctionId boost{300, 301};
	constexpr TypeId TEST_NATIVE_CLASS_TYPE = StableId("bitforge.tests.NativeClassRuntimeType");

	void Require(bool condition, std::string_view message)
	{
		if (!condition)
			throw std::runtime_error(std::string(message));
	}

	Source Read(const std::filesystem::path& file)
	{
		std::ifstream input(file, std::ios::binary);
		Source result;
		Diagnostic diagnostic;
		if (!input || !ReadSource(input, result, diagnostic))
			throw std::runtime_error("could not read debug graph " + file.string() + ": " + diagnostic.message);
		return result;
	}

	void AddCaller(Source& source)
	{
		// The caller stays native while its callee goes to bytecode. A direct
		// address baked into the module would return a stale value.
		auto& graph = source.graphs[150];
		graph.name = "Caller";
		graph.nodes = {
			{151, {"entry", {{152, {PinKind::ExecOut, "then", "", "", {}}}}, {}}},
			{153, {"local", {{154, {PinKind::DataIn, "initial", "i32", "0", {}}},
				{155, {PinKind::DataOut, "value", "i32", "", {}}}}, {}}},
			{156, {"call", {{157, {PinKind::ExecIn, "in", "", "", {}}},
				{158, {PinKind::ExecOut, "then", "", "", {}}}}, {{"graph", "101"}, {"result", "153"}}}},
			{159, {"return", {{160, {PinKind::ExecIn, "in", "", "", {}}},
				{161, {PinKind::DataIn, "value", "i32", "", {}}}}, {}}},
		};
		graph.edges = {{152, 157}, {155, 161}, {158, 160}};
	}

	void SetAnswer(Source& source, std::string value)
	{
		source.graphs.at(101).nodes.at(104).pins.at(106).default_value = std::move(value);
	}

	void WaitForPatch(DebugSession& session, ScriptWorld* world = nullptr)
	{
		using namespace std::chrono_literals;
		const auto timeout = std::chrono::steady_clock::now() + 15s;
		while (session.WaitingForNative() && std::chrono::steady_clock::now() < timeout)
		{
			session.Publish(world);
			std::this_thread::sleep_for(5ms);
		}
		Require(!session.WaitingForNative(), "native compiler timeout");
	}

	void CheckValue(const DebugSession& session, FunctionId id, Scalar expected)
	{
		const auto result = session.RunLifecycle(id);
		Require(result.fault == Fault::None && result.value == expected, "unexpected play-session result");
	}

	void* GetNativeClassRuntimeComponent(wi::scene::Scene&, wi::ecs::Entity) noexcept
	{
		return nullptr;
	}

	void* CastNativeClassRuntimeComponentToActor(void* component) noexcept
	{
		return component;
	}

	bool CheckNativeClassRuntimeValidation(const TypeRegistry& registry)
	{
		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Native class mismatch actor"));
		if (entity == wi::ecs::INVALID_ENTITY)
			return false;
		ActorBinding receiver{setup, setup.TrackActor(entity), registry};
		receiver.required_native_type = TEST_NATIVE_CLASS_TYPE;
		const auto host = receiver.Host();
		Scalar ignored = 0;
		if (!receiver.actor || host.call(host.context,
			{ACTOR_COMPONENT_TYPE, PropertyReadBindingMemberId(ACTOR_HEALTH_PROPERTY)}, {}, ignored))
			return false;
		auto& script = scene.actor_scripts.Create(entity);
		script.asset = 778800;
		script.update = 778801;
		LifecycleBackend backend{
			nullptr,
			[](void*, FunctionId) noexcept { return true; },
			[](void*, FunctionId, NativeHost) noexcept { return RunResult{}; },
			nullptr,
			nullptr,
			[](void*, Id) noexcept { return TEST_NATIVE_CLASS_TYPE; }
		};
		ScriptWorld world(scene, registry);
		return !world.Start(backend) && !world.Running() && world.FaultResult().fault == Fault::Native;
	}

	void CheckHybrid(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry, const BindingSignatures& bindings)
	{
		auto number = Read(samples / "Source" / "Answer.bf");
		AddCaller(number);
		auto actor_source = Read(samples / "Actor" / "Boost.bf");
		const Source* input[]{&number, &actor_source};
		DebugSession session(toolchain, bindings);
		constexpr FunctionId read_speed{300, 320};
		constexpr FunctionId write_speed{300, 340};
		Require(session.ManualCompile(input), "initial manual compile");
		Require(session.Target(answer) == TargetKind::Bytecode, "initial bytecode activation");
		Require(session.Target(read_speed) == TargetKind::Bytecode &&
			session.Target(write_speed) == TargetKind::Bytecode, "property access starts in bytecode");
		CheckValue(session, caller, 42);

		wi::scene::Scene scene;
		ObjectRuntime runtime(scene, registry);
		const auto actor = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Live scripting actor");
		Require(actor.IsValid(), "create live actor");
		runtime.Start();
		auto& script_instance = scene.actor_scripts.Create(runtime.Resolve(actor));
		script_instance.asset = boost.asset;
		Require(script_instance.InitializeVariable(350, ActorScriptComponent::VariableType::F32,
			static_cast<uint32_t>(EncodeF32(1.5f))), "initialize live script variables");
		ActorBinding binding{runtime, actor, registry, &script_instance, boost.asset};
		const auto interpreted_speed = session.RunLifecycle(read_speed, {}, binding.Host());
		Require(interpreted_speed.fault == Fault::None && DecodeF32(interpreted_speed.value) == 1.0f,
			"registered property getter executes in bytecode");
		const std::array<Scalar, 1> initial_speed{EncodeF32(1.0f)};
		Require(session.RunLifecycle(write_speed, initial_speed, binding.Host()).fault == Fault::None,
			"registered property setter executes in bytecode");
		WaitForPatch(session);
		if (!session.Running())
			throw std::runtime_error(session.Diagnostic().message);
		Require(session.Target(answer) == TargetKind::Native &&
			session.Target(caller) == TargetKind::Native && session.Target(boost) == TargetKind::Native &&
			session.Target(read_speed) == TargetKind::Native && session.Target(write_speed) == TargetKind::Native,
			"initial native activation");

		const auto native_speed = session.RunLifecycle(read_speed, {}, binding.Host());
		Require(native_speed.fault == Fault::None && native_speed.value == interpreted_speed.value,
			"registered property getter matches native patch execution");
		Require(session.RunLifecycle(write_speed, initial_speed, binding.Host()).fault == Fault::None,
			"registered property setter executes in native patch");
		Require(session.RunLifecycle(boost, {}, binding.Host()).fault == Fault::None, "native engine command");
		float speed = 0;
		const auto boosted_speed = session.RunLifecycle(read_speed, {}, binding.Host());
		Require(runtime.ReadFloat(actor, ACTOR_MOVE_SPEED_PROPERTY, speed) && speed == 2 &&
			boosted_speed.fault == Fault::None && DecodeF32(boosted_speed.value) == speed,
			"native command and property binding observe the same actor state");

		SetAnswer(number, "7");
		CheckValue(session, caller, 42);
		Require(session.ManualCompile(input), "manual body replacement");
		Require(session.Target(answer) == TargetKind::Bytecode &&
			session.Target(caller) == TargetKind::Native && session.Target(boost) == TargetKind::Native,
			"only edited function enters bytecode");
		CheckValue(session, caller, 7);

		// Supersede the pending generation before publication and then restore
		// the original source in another fresh compilation.
		SetAnswer(number, "9");
		Require(session.ManualCompile(input), "second rapid edit");
		SetAnswer(number, "42");
		Require(session.ManualCompile(input), "undo followed by manual compile");
		CheckValue(session, caller, 42);
		WaitForPatch(session);
		Require(session.Target(answer) == TargetKind::Native && session.Target(caller) == TargetKind::Native,
			"correct native generation activated");
		CheckValue(session, caller, 42);

		SetAnswer(number, "invalid");
		Require(!session.ManualCompile(input) && !session.Running() &&
			session.Target(caller) == TargetKind::Missing && session.Diagnostic().location.pin == 106,
			"graph compilation failure stops play");
		runtime.Stop();
	}

	void CheckWorldBreakpoints(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry, const BindingSignatures& bindings)
	{
		auto source = Read(samples / "Actor" / "Boost.bf");
		source.members.emplace(351, Member{MemberKind::Variable, "counter", "i32", "-7", {}});
		source.members.emplace(352, Member{MemberKind::Variable, "enabled", "bool", "true", {}});
		const Source* input[]{&source};
		DebugSession session(toolchain, bindings, DebugMode::Interpreted);
		Require(session.ManualCompile(input), "compile interpreted breakpoint fixture");
		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		std::array<wi::ecs::Entity, 2> actors{};
		for (int i = 0; i < 2; ++i)
		{
			const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Breakpoint actor"));
			Require(entity != wi::ecs::INVALID_ENTITY, "create breakpoint actor");
			actors[i] = entity;
			auto& attachment = scene.actor_scripts.Create(entity);
			attachment.asset = boost.asset;
			attachment.update = boost.graph;
			if (i == 1)
				Require(attachment.InitializeVariable(350, ActorScriptComponent::VariableType::F32,
					std::bit_cast<uint32_t>(2.5f)), "give the second actor different instance storage");
		}
		ScriptWorld world(scene, registry);
		Require(world.Start(session.Lifecycle()), "start interpreted breakpoint world");
		const auto never = ParseBreakpointCondition("local0:f32=99");
		const auto first_value = ParseBreakpointCondition("local0:f32=0");
		const auto argument = ParseBreakpointCondition("arg2:i32=-7");
		const auto boolean = ParseBreakpointCondition("arg0:bool=true");
		Require(never && first_value && argument && argument->slot == DebugSlot{DebugSlot::Kind::Parameter, 2} &&
			argument->type == ValueType::I32 && argument->equals == -7 &&
			boolean && boolean->type == ValueType::Bool && boolean->equals == 1,
			"editor condition grammar retains typed values and slot identity");
		for (const auto invalid : {"arg-1:i32=0", "local:i32=3", "arg0:f32=nan", "arg0:i32=2147483648",
			"arg0:bool=1", "arg0:vector=0", "arg0:i32=3x", "arg0=i32:3"})
			Require(!ParseBreakpointCondition(invalid), "reject malformed debug condition");
		const auto local = ParseDebugWatch("local0");
		const auto caller_argument = ParseDebugWatch("1.arg2");
		const auto script_watch = ParseDebugWatch("self.field.350");
		const auto native_watch = ParseDebugWatch("self.native." + std::to_string(ACTOR_MOVE_SPEED_PROPERTY));
		Require(local && ParseDebugWatch("0.local00") == local &&
			caller_argument == DebugWatch{DebugFrameWatch{1, {DebugSlot::Kind::Parameter, 2}}} &&
			script_watch == DebugWatch{DebugActorWatch{DebugActorWatch::Kind::ScriptField, 350}} &&
			native_watch == DebugWatch{DebugActorWatch{DebugActorWatch::Kind::NativeProperty, ACTOR_MOVE_SPEED_PROPERTY}},
			"watch expressions resolve stable frame and slot indices");
		for (const auto invalid : {"", "local", "arg-1", ".local0", "-1.arg0", "1..arg0", "1.local0=5",
			"999999999999999999999999999.arg0", "local999999999999999999999999999",
			"self.field.0", "self.field", "self.native.move_speed", "self.native.18446744073709551616"})
			Require(!ParseDebugWatch(invalid), "reject malformed watch");
		Require(!session.InspectWatch(*local) && !session.InspectWatch(*native_watch, &world) &&
			!session.InspectActor(world), "inspection is unavailable before a pause");
		session.SetBreakpoint(boost, 304, true, never);
		Require(session.UpdateWorld(world, 1.0f / 60) && !session.Paused() &&
			scene.gameplay_actors[0].move_speed == 2 && scene.gameplay_actors[1].move_speed == 2,
			"false typed condition does not stop an actor update");

		session.SetBreakpoint(boost, 304, true, first_value);
		const auto paused_at = [&](Id node)
		{
			const auto frame = session.InspectPaused();
			return frame && frame->location.function == boost && frame->location.node == node;
		};
		Require(session.UpdateWorld(world, 1.0f / 60) && paused_at(304) &&
			scene.gameplay_actors[0].move_speed == 2 && scene.gameplay_actors[1].move_speed == 2,
			"conditional breakpoint pauses before either actor's native work");
		Require(session.TaskScope() != nullptr && session.TaskScope()->Valid(),
			"Debug play owns a task scope attached to its running world");
		const auto initial = session.InspectWatch(*local);
		Require(initial && initial->type == ValueType::F32 && DecodeF32(initial->value) == 0 &&
			!session.InspectWatch(*caller_argument) && !session.InspectWatch(DebugFrameWatch{0, {DebugSlot::Kind::Local, 1}}),
			"watch reads a typed live slot and rejects missing frames and slots");
		const auto read_float = [&](const DebugWatch& watch, float expected)
		{
			const auto value = session.InspectWatch(watch, &world);
			return value && value->type == ValueType::F32 && DecodeF32(value->value) == expected;
		};
		const auto actor = session.InspectActor(world);
		Require(actor && actor->entity == actors[0] && actor->asset == boost.asset && actor->name == "Breakpoint actor" &&
			actor->native_type == "bitforge.gameplay.ActorComponent" && actor->properties.size() == 10 &&
			read_float(*script_watch, 1.5f) && read_float(*native_watch, 2), "inspect the owner of the paused invocation");
		const auto native_health = session.InspectWatch(
			DebugActorWatch{DebugActorWatch::Kind::NativeProperty, ACTOR_HEALTH_PROPERTY}, &world);
		const auto native_enabled = session.InspectWatch(
			DebugActorWatch{DebugActorWatch::Kind::NativeProperty, ACTOR_ENABLED_PROPERTY}, &world);
		Require(native_health && native_health->type == ValueType::I32 && native_health->value == 100 &&
			native_enabled && native_enabled->type == ValueType::Bool && native_enabled->value == 1,
			"native property watches preserve reflected scalar types");
		const auto field = [&](Id member) {
			return session.InspectWatch(DebugActorWatch{DebugActorWatch::Kind::ScriptField, member}, &world);
		};
		const auto integer_value = field(351);
		const auto bool_value = field(352);
		ScriptWorld unrelated_world(scene, registry);
		Require(integer_value && integer_value->type == ValueType::I32 && integer_value->value == -7 &&
			bool_value && bool_value->type == ValueType::Bool && bool_value->value == 1 && !field(9999) &&
			!session.InspectWatch(*script_watch, &unrelated_world) && !session.InspectActor(unrelated_world),
			"actor inspection validates world ownership, declarations and stored types");
		Require(session.UpdateWorld(world, 1.0f) && paused_at(304) && scene.gameplay_actors[0].move_speed == 2,
			"waiting leaves the same update paused");
		Require(session.UpdateWorld(world, 1.0f, DebugResume::StepNode) && paused_at(410) &&
			scene.gameplay_actors[0].move_speed == 3 && scene.gameplay_actors[1].move_speed == 2,
			"node step completes command and jump once and stops at the next visual node");
		Require(read_float(*native_watch, 3), "watch reads the live reflected property after stepping");
		Require(session.UpdateWorld(world, 0, DebugResume::StepNode) && paused_at(400), "step to the local read");
		const auto changed = session.InspectWatch(*local);
		Require(changed && changed->type == ValueType::F32 && DecodeF32(changed->value) == 1.5f &&
			DecodeF32(initial->value) == 0, "watch refresh reads the changed slot while earlier results stay valid");
		Require(session.UpdateWorld(world, 1.0f, DebugResume::Continue) && paused_at(304) &&
			scene.gameplay_actors[0].move_speed == 3 && scene.gameplay_actors[1].move_speed == 2,
			"continue finishes the first actor and then pauses before the second");
		const auto second_actor = session.InspectActor(world);
		Require(second_actor && second_actor->entity == actors[1] && read_float(*script_watch, 2.5f) &&
			read_float(*native_watch, 2), "object watches follow the current actor, including actors sharing the same asset");
		Require(session.UpdateWorld(world, 1.0f, DebugResume::Continue) && !session.Paused() &&
			scene.gameplay_actors[0].move_speed == 3 && scene.gameplay_actors[1].move_speed == 3,
			"continuing the second actor completes the original tick without replay");
		Require(!session.InspectActor(world) && !session.InspectWatch(*script_watch, &world),
			"resume clears readable actor state until the next pause");
		Require(session.UpdateWorld(world, 1.0f / 60) && paused_at(304) &&
			!session.ManualCompile(input, &world) && !session.Paused() &&
			session.Diagnostic().message.find("script update is paused") != std::string::npos &&
			scene.gameplay_actors[0].move_speed == 3 && scene.gameplay_actors[1].move_speed == 3,
			"unsafe compile discards the paused invocation without running it");
		world.Stop();

		DebugSession teardown_session(toolchain, bindings, DebugMode::Interpreted);
		Require(teardown_session.ManualCompile(input), "compile world teardown pause fixture");
		ScriptWorld teardown_world(scene, registry);
		Require(teardown_world.Start(teardown_session.Lifecycle()), "start world teardown pause fixture");
		teardown_session.SetBreakpoint(boost, 304, true, first_value);
		Require(teardown_session.UpdateWorld(teardown_world, 1.0f / 60) && teardown_session.Paused(),
			"pause an invocation before direct world shutdown");
		teardown_world.Stop();
		Require(!teardown_session.Paused() && teardown_session.TaskScope() && !teardown_session.TaskScope()->Valid(),
			"world teardown discards paused VM frames and invalidates its task scope before ObjectRuntime destruction");
	}

	void CheckHybridBreakpoints(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry, const BindingSignatures& bindings)
	{
		auto source = Read(samples / "Actor" / "Boost.bf");
		const FunctionId root{boost.asset, 600};
		const FunctionId leaf{boost.asset, 610};
		const FunctionId middle{boost.asset, 620};
		const auto chain = [](Id node, GraphKind kind, const char* operation)
		{
			Graph graph;
			graph.kind = kind;
			graph.nodes = {
				{node, {"entry", {{node+1, {PinKind::ExecOut, "then", "", "", {}}}}, {}}},
				{node+2, {operation, {
					{node+3, {PinKind::ExecIn, "in", "", "", {}}},
					{node+4, {PinKind::ExecOut, "then", "", "", {}}},
				}, {}}},
				{node+5, {"return", {{node+6, {PinKind::ExecIn, "in", "", "", {}}}}, {}}},
			};
			graph.edges = {{node+1, node+3}, {node+4, node+6}};
			return graph;
		};
		auto entry = chain(601, GraphKind::Event, "call");
		entry.nodes.at(603).metadata["graph"] = "620";
		auto intermediate = chain(621, GraphKind::Function, "call");
		intermediate.nodes.at(623).metadata["graph"] = "610";
		auto command = chain(611, GraphKind::Function, "native");
		command.nodes.at(613).metadata = source.graphs.at(boost.graph).nodes.at(304).metadata;
		source.graphs.emplace(root.graph, std::move(entry));
		source.graphs.emplace(leaf.graph, std::move(command));
		source.graphs.emplace(middle.graph, std::move(intermediate));
		const Source* input[]{&source};
		DebugSession session(toolchain, bindings);
		if (!session.ManualCompile(input))
			throw std::runtime_error("compile hybrid breakpoint fixture: " + session.Diagnostic().message);
		WaitForPatch(session);
		Require(session.Target(boost) == TargetKind::Native && session.Target(root) == TargetKind::Native &&
			session.Target(leaf) == TargetKind::Native, "all actor updates start native");

		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		for (const auto event : {boost, root})
		{
			const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Hybrid breakpoint actor"));
			Require(entity != wi::ecs::INVALID_ENTITY, "create hybrid breakpoint actor");
			auto& attachment = scene.actor_scripts.Create(entity);
			attachment.asset = event.asset;
			attachment.update = event.graph;
		}
		ScriptWorld world(scene, registry);
		Require(world.Start(session.Lifecycle()), "start hybrid breakpoint world");
		session.StartProfiling(true);
		session.SetBreakpoint(leaf, 613, true);
		session.WatchExecution(boost);
		std::vector<DebugExecutedNode> marks;
		using Clock = std::chrono::steady_clock;
		Clock::duration active_wall{};
		const auto update = [&](float dt, DebugResume action = DebugResume::Wait)
		{
			const auto start = Clock::now();
			const bool updated = session.UpdateWorld(world, dt, action);
			active_wall += Clock::now() - start;
			return updated;
		};
		Require(update(1.0f / 60) && session.Paused(), "route transitive breakpoint before dispatch");
		const auto frame = session.InspectPaused();
		const auto caller = session.InspectPaused(1);
		const auto actor_entry = session.InspectPaused(2);
		Require(frame && frame->location == SourceLocation{leaf, 613, 0} &&
			caller && caller->location == SourceLocation{middle, 623, 0} &&
			actor_entry && actor_entry->location == SourceLocation{root, 603, 0} &&
			scene.gameplay_actors[0].move_speed == 2 && scene.gameplay_actors[1].move_speed == 1,
			"nested break retains the actor and its caller with no replay");
		session.DrainExecution(marks);
		Require(!marks.empty() && std::ranges::all_of(marks, [](const auto& mark) { return mark.native && !mark.bytecode; }),
			"unrelated event kept running native");
		session.WatchExecution(leaf);
		std::this_thread::sleep_for(std::chrono::milliseconds(20));
		Require(update(0, DebugResume::StepNode) &&
			session.InspectPaused()->location.node == 616 && scene.gameplay_actors[1].move_speed == 2,
			"step reaches the callee return after running its command once");
		session.DrainExecution(marks);
		Require(!marks.empty() && std::ranges::all_of(marks, [](const auto& mark) { return mark.bytecode && !mark.native; }),
			"stepped operations run in the resumable interpreter");
		session.SetBreakpoint(leaf, 613, false);
		Require(update(0, DebugResume::Continue) && !session.Paused() &&
			scene.gameplay_actors[0].move_speed == 2 && scene.gameplay_actors[1].move_speed == 2,
			"clearing the last breakpoint during pause keeps the current update cursor");
		session.DrainExecution(marks);
		Require(session.UpdateWorld(world, 1.0f / 60) && !session.Paused() &&
			scene.gameplay_actors[0].move_speed == 3 && scene.gameplay_actors[1].move_speed == 3,
			"next update returns to the original native targets");
		session.DrainExecution(marks);
		Require(!marks.empty() && std::ranges::all_of(marks, [](const auto& mark) { return mark.native && !mark.bytecode; }),
			"original callee patch is still available after clearing a breakpoint");
		std::vector<DebugNodeProfile> nodes;
		const auto profile = session.FinishProfiling(&nodes);
		const auto profiled = [&](FunctionId function, TargetKind backend) -> const DebugFunctionProfile&
		{
			const auto row = std::ranges::find_if(profile, [&](const auto& entry) {
				return entry.function == function && entry.backend == backend;
			});
			Require(row != profile.end() && row->calls == 1 && row->faults == 0 && row->wall_ns >= row->self_wall_ns,
				"each backend records one completed call for each function in the routed chain");
			return *row;
		};
		const auto& root_profile = profiled(root, TargetKind::Bytecode);
		const auto& middle_profile = profiled(middle, TargetKind::Bytecode);
		const auto& leaf_profile = profiled(leaf, TargetKind::Bytecode);
		Require(root_profile.wall_ns <= std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(active_wall).count()) &&
			root_profile.wall_ns - root_profile.self_wall_ns >= middle_profile.wall_ns &&
			middle_profile.wall_ns - middle_profile.self_wall_ns >= leaf_profile.wall_ns &&
			leaf_profile.wall_ns == leaf_profile.self_wall_ns, "profile excludes pause time and separates child calls");
		for (const auto function : {root, middle, leaf})
			profiled(function, TargetKind::Native);
		for (const auto backend : {TargetKind::Bytecode, TargetKind::Native})
		{
			const auto node = std::ranges::find_if(nodes, [&](const auto& entry) {
				return entry.function == leaf && entry.node == 613 && entry.backend == backend;
			});
			Require(node != nodes.end() && node->operations == 2, "stepping preserves node profile counts across backends");
		}

		session.SetBreakpoint(leaf, 613, true, DebugCondition{{DebugSlot::Kind::Parameter, 0}, ValueType::Bool, 1});
		Require(session.UpdateWorld(world, 0) && !session.Paused(), "warm the bytecode route with a false condition");
		const auto measure = [&] {
			const auto start = Clock::now();
			for (int tick = 0; tick < 2000; ++tick)
				Require(session.UpdateWorld(world, 0) && !session.Paused(), "profile benchmark update");
			return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
		};
		const auto disabled = measure();
		session.StartProfiling();
		const auto functions_only = measure();
		session.StartProfiling(true);
		const auto with_nodes = measure();
		session.FinishProfiling();
		std::cout << "Routed update profile, 2000 ticks: off " << disabled << " ms, functions "
			<< functions_only << " ms, functions and nodes " << with_nodes << " ms\n";

		session.SetBreakpoint(leaf, 613, true);
		Require(session.UpdateWorld(world, 0) && session.Paused(), "pause for actor lifetime inspection");
		const auto actor = session.InspectActor(world);
		Require(actor && actor->entity == scene.gameplay_actors.GetEntity(1), "nested pause inspects the update receiver");
		scene.Entity_Remove(actor->entity);
		Require(!session.InspectActor(world) &&
			!session.InspectWatch(DebugActorWatch{DebugActorWatch::Kind::NativeProperty, ACTOR_MOVE_SPEED_PROPERTY}, &world),
			"removing the receiver invalidates the paused actor inspection");
	}

	void CheckExecutionWatch(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain)
	{
		auto source = Read(samples / "Source" / "Answer.bf");
		AddCaller(source);
		const Source* input[]{&source};
		DebugSession session(toolchain, {});
		Require(session.ManualCompile(input), "compile execution watch fixture");
		std::vector<DebugExecutedNode> marks;
		CheckValue(session, caller, 42);
		session.DrainExecution(marks);
		Require(marks.empty(), "watch is off until a graph is selected");

		session.WatchExecution(caller);
		CheckValue(session, caller, 42);
		session.DrainExecution(marks);
		Require(marks.size() == 4 && marks[1].node == 153 && marks[2].node == 156 && marks[2].bytecode && !marks[2].native,
			"watch reports only selected graph nodes and de-duplicates bytecode operations");
		session.DrainExecution(marks);
		Require(marks.empty(), "drain consumes the current execution marks");
		CheckValue(session, caller, 42);
		WaitForPatch(session);
		CheckValue(session, caller, 42);
		session.DrainExecution(marks);
		Require(marks.size() == 4 && marks[2].node == 156 && marks[2].bytecode && marks[2].native,
			"watch retains both backend marks across one patch activation");

		session.WatchExecution(answer);
		CheckValue(session, caller, 42);
		session.DrainExecution(marks);
		Require(marks.size() == 2 && marks.back().node == 104 && !marks.back().bytecode && marks.back().native,
			"switching the watch reports the called graph in the native backend");
		auto& leaf = source.graphs.at(answer.graph);
		leaf.nodes.emplace(110, Node{"divide", {
			{111, {PinKind::DataIn, "left", "i32", "42", {}}},
			{112, {PinKind::DataIn, "right", "i32", "1", {}}},
			{113, {PinKind::DataOut, "value", "i32", "", {}}},
		}, {}});
		leaf.edges.push_back({113, 106});
		Require(session.ManualCompile(input), "compile a newly watched node");
		session.WatchExecution(answer);
		CheckValue(session, caller, 42);
		session.DrainExecution(marks);
		Require(marks.size() == 3 && marks.back().node == 110 && marks.back().bytecode && !marks.back().native,
			"watch rebuilds node identities after a manual compile");
		session.WatchExecution({});
		CheckValue(session, caller, 42);
		session.DrainExecution(marks);
		Require(marks.empty(), "clearing the watch discards pending highlights");
	}

	void CheckFunctionProfile(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain)
	{
		auto source = Read(samples / "Source" / "Answer.bf");
		AddCaller(source);
		const Source* input[]{&source};
		DebugSession session(toolchain, {});
		session.StartProfiling(true);
		Require(session.ManualCompile(input), "compile profile fixture");
		CheckValue(session, caller, 42);
		CheckValue(session, caller, 42);
		WaitForPatch(session);
		CheckValue(session, caller, 42);
		SetAnswer(source, "7");
		Require(session.ManualCompile(input), "compile profiled edit");
		CheckValue(session, caller, 7);

		std::vector<DebugNodeProfile> nodes;
		auto rows = session.FinishProfiling(&nodes);
		const auto check = [&](FunctionId id, TargetKind backend, std::uint64_t calls)
		{
			const auto row = std::find_if(rows.begin(), rows.end(), [=](const auto& entry) {
				return entry.function == id && entry.backend == backend;
			});
			Require(row != rows.end() && row->calls == calls && row->faults == 0 &&
				row->wall_ns > 0 && row->self_wall_ns <= row->wall_ns &&
				(id == answer ? row->self_wall_ns == row->wall_ns : row->self_wall_ns < row->wall_ns),
				"profile attributes calls and elapsed time to the actual backend and excludes callees from self time");
		};
		Require(rows.size() == 4, "profile keeps separate backend rows across patch activation");
		check(caller, TargetKind::Bytecode, 2);
		check(caller, TargetKind::Native, 2);
		check(answer, TargetKind::Bytecode, 3);
		check(answer, TargetKind::Native, 1);
		const auto operations = [&](FunctionId function, Id node, TargetKind backend)
		{
			const auto row = std::find_if(nodes.begin(), nodes.end(), [=](const auto& entry) {
				return entry.function == function && entry.node == node && entry.backend == backend;
			});
			Require(row != nodes.end() && row->self_wall_ns > 0, "time is available for the source node");
			return row->operations;
		};
		// The call node lowers to both a call and its successor jump.
		Require(operations(caller, 156, TargetKind::Bytecode) == 4 &&
			operations(caller, 156, TargetKind::Native) == 4 &&
			operations(answer, 104, TargetKind::Bytecode) == 3 * operations(answer, 104, TargetKind::Native),
			"lowered node operations follow stable identities across both backends");

		CheckValue(session, caller, 7);
		Require(session.FinishProfiling().empty(), "disabled profiling does not record calls");

		WaitForPatch(session);
		constexpr int repetitions = 20000;
		const auto time_calls = [&]
		{
			const auto start = std::chrono::steady_clock::now();
			for (int i = 0; i < repetitions; ++i)
				CheckValue(session, answer, 7);
			return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		};
		const auto unprofiled = time_calls();
		session.StartProfiling();
		const auto profiled = time_calls();
		rows = session.FinishProfiling(&nodes);
		Require(rows.size() == 1 && rows.front().calls == repetitions && nodes.empty(),
			"function-only capture has no node samples");

		session.StartProfiling(true);
		const auto profiled_nodes = time_calls();
		rows = session.FinishProfiling(&nodes);
		Require(rows.size() == 1 && rows.front().calls == repetitions &&
			operations(answer, 104, TargetKind::Native) >= repetitions, "node capture reports new samples");
		std::cout << "Profile fixture " << repetitions << " native calls: off " << unprofiled
			<< " ms, functions " << profiled << " ms, functions and nodes " << profiled_nodes << " ms\n";
	}

	void CheckNativeObjectCache(const std::filesystem::path& samples, NativePatch::Toolchain toolchain)
	{
		auto temporary = (std::filesystem::temp_directory_path() / "bitforge-cache-test.XXXXXX").string();
		Require(mkdtemp(temporary.data()) != nullptr, "create cache header workspace");
		struct Workspace
		{
			std::filesystem::path path;
			~Workspace()
			{
				std::error_code ignored;
				std::filesystem::remove_all(path, ignored);
			}
		} workspace{temporary};
		for (const auto* name : {"Execution.h", "Scalar.h", "ScriptStrings.h", "ScriptStructs.h", "SourceId.h", "DebugOperation.h"})
			std::filesystem::copy_file(toolchain.runtime_headers / name, workspace.path / name);
		std::filesystem::copy_file(toolchain.debug_headers / "PatchABI.h", workspace.path / "PatchABI.h");
		toolchain.runtime_headers = toolchain.debug_headers = workspace.path;
		toolchain.cache_directory = workspace.path / "process-cache";

		auto source = Read(samples / "Source" / "Answer.bf");
		source.id = 990001;
		const FunctionId function{source.id, answer.graph};
		const Source* input[]{&source};
		DebugSession session(toolchain, {});
		const auto compile = [&](DebugSession& target, bool reused)
		{
			const auto start = std::chrono::steady_clock::now();
			Require(target.ManualCompile(input), "compile cache fixture");
			WaitForPatch(target);
			Require(target.Running() && target.Target(function) == TargetKind::Native &&
				target.LastNativeBuildReusedObject() == reused, "native object cache hit or miss differs");
			return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		};
		const auto cold = compile(session, false);
		CheckValue(session, function, 42);
		SetAnswer(source, "7");
		compile(session, false);
		CheckValue(session, function, 7);
		SetAnswer(source, "42");
		const auto warm = compile(session, true);
		CheckValue(session, function, 42);

		// A transitive header can change executable code even with identical IR.
		std::ofstream header(workspace.path / "Scalar.h", std::ios::app);
		header << "\nstatic_assert(sizeof(float) == 4);\n";
		header.close();
		Require(bool(header), "change copied transitive header");
		DebugSession changed_headers(toolchain, {});
		compile(changed_headers, false);
		CheckValue(changed_headers, function, 42);

		toolchain.cache_directory = workspace.path / "persistent-cache";
		const auto child_samples = samples.string();
		const auto compiler = toolchain.compiler.string();
		const auto runtime_headers = toolchain.runtime_headers.string();
		const auto debug_headers = toolchain.debug_headers.string();
		const auto cache_directory = toolchain.cache_directory.string();
		std::array<std::string, 7> child_arguments{
			test_executable.string(), "--cache-fill", child_samples, compiler, runtime_headers, debug_headers, cache_directory};
		std::array<char*, 8> child_argv{};
		for (std::size_t i = 0; i < child_arguments.size(); ++i)
			child_argv[i] = child_arguments[i].data();
		pid_t process = 0;
		const int spawn_result = posix_spawn(&process, child_arguments.front().c_str(), nullptr, nullptr,
			child_argv.data(), environ);
		Require(spawn_result == 0, "start a separate cache writer process");
		int status = 0;
		pid_t waited;
		do
		{
			waited = waitpid(process, &status, 0);
		} while (waited < 0 && errno == EINTR);
		Require(waited == process && WIFEXITED(status) && WEXITSTATUS(status) == 0,
			"a fresh process compiles and stores a native object in the persistent cache");
		std::filesystem::path persistent_cache_file;
		for (const auto& entry : std::filesystem::directory_iterator(toolchain.cache_directory))
			if (entry.path().extension() == ".bfobj")
			{
				persistent_cache_file = entry.path();
				break;
			}
		Require(!persistent_cache_file.empty(), "persistent cache writer created an object entry");
		{
			std::ifstream input_file(persistent_cache_file, std::ios::binary);
			std::string bytes((std::istreambuf_iterator<char>(input_file)), std::istreambuf_iterator<char>());
			Require(input_file.is_open() && bytes.size() > 24 && bytes.starts_with(std::string_view("BFPOBJ1\0", 8)),
				"persistent cache object envelope is readable");
			std::uint64_t key_size = 0;
			for (unsigned shift = 0; shift < 64; shift += 8)
				key_size |= static_cast<std::uint64_t>(static_cast<unsigned char>(bytes[8 + shift / 8])) << shift;
			const auto object_offset = 16 + static_cast<std::size_t>(key_size);
			Require(object_offset < bytes.size(), "persistent cache entry contains object bytes");
			bytes[object_offset] ^= 0x7f; // Keep the cache envelope and key valid; damage the ELF object.
			std::ofstream output_file(persistent_cache_file, std::ios::binary | std::ios::trunc);
			output_file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
			Require(bool(output_file), "corrupt cached object while preserving its envelope");
		}
		auto persistent_source = Read(samples / "Source" / "Answer.bf");
		persistent_source.id = 990002;
		const FunctionId persistent_function{persistent_source.id, answer.graph};
		const Source* persistent_input[]{&persistent_source};
		DebugSession recovered_session(toolchain, {});
		const auto recovery_start = std::chrono::steady_clock::now();
		Require(recovered_session.ManualCompile(persistent_input), "compile after persistent cache corruption");
		WaitForPatch(recovered_session);
		const auto recovery = std::chrono::duration<double, std::milli>(
			std::chrono::steady_clock::now() - recovery_start).count();
		Require(recovered_session.Running() && recovered_session.Target(persistent_function) == TargetKind::Native &&
			!recovered_session.LastNativeBuildReusedObject(),
			"a damaged persistent object is rebuilt rather than failing native activation");
		CheckValue(recovered_session, persistent_function, 42);
		DebugSession persistent_session(toolchain, {});
		const auto persistent_start = std::chrono::steady_clock::now();
		Require(persistent_session.ManualCompile(persistent_input), "compile the persistent cache fixture");
		WaitForPatch(persistent_session);
		const auto persistent = std::chrono::duration<double, std::milli>(
			std::chrono::steady_clock::now() - persistent_start).count();
		Require(persistent_session.Running() && persistent_session.Target(persistent_function) == TargetKind::Native &&
			persistent_session.LastNativeBuildReusedObject(),
			"a rebuilt persistent object is reused by a subsequent session");
		CheckValue(persistent_session, persistent_function, 42);
		std::cout << "Patch cache fixture activation: cold " << cold << " ms, memory " << warm
			<< " ms, corrupt-entry recovery " << recovery << " ms, persistent " << persistent << " ms\n";
	}

	void CheckAbandonedPatchWorkspaceCleanup()
	{
		auto temporary = (std::filesystem::temp_directory_path() / "bitforge-cleanup-test.XXXXXX").string();
		Require(mkdtemp(temporary.data()) != nullptr, "create patch cleanup test root");
		struct Workspace
		{
			std::filesystem::path path;
			~Workspace()
			{
				std::error_code ignored;
				std::filesystem::remove_all(path, ignored);
			}
		} workspace{temporary};

		const auto old_time = std::filesystem::file_time_type::clock::now() - std::chrono::hours(48);
		const auto create_workspace = [&](std::string_view name, bool with_lock_file) {
			const auto path = workspace.path / std::string(name);
			std::filesystem::create_directory(path);
			if (with_lock_file)
				std::ofstream(path / "workspace.lock").put('x');
			std::filesystem::last_write_time(path, old_time);
			return path;
		};
		const auto old_legacy = create_workspace("bitforge-script-patch.legacy", false);
		const auto old_unlocked = create_workspace("bitforge-script-patch.unlocked", true);
		const auto old_active = create_workspace("bitforge-script-patch.active", true);
		const auto fresh = workspace.path / "bitforge-script-patch.fresh";
		std::filesystem::create_directory(fresh);
		const auto symlink_target = workspace.path / "external";
		std::filesystem::create_directory(symlink_target);
		std::ofstream(symlink_target / "keep.txt") << "keep";
		const auto symlink = workspace.path / "bitforge-script-patch.external";
		std::filesystem::create_directory_symlink(symlink_target, symlink);

		const int active_lock = open((old_active / "workspace.lock").c_str(), O_RDWR | O_CLOEXEC | O_NOFOLLOW);
		Require(active_lock >= 0 && flock(active_lock, LOCK_EX | LOCK_NB) == 0,
			"lock the simulated active patch workspace");
		NativePatch::CleanupAbandonedWorkspaces(workspace.path);
		Require(!std::filesystem::exists(old_legacy) && !std::filesystem::exists(old_unlocked),
			"remove stale legacy and unlocked patch workspaces");
		Require(std::filesystem::exists(old_active) && std::filesystem::exists(fresh) &&
			std::filesystem::is_symlink(std::filesystem::symlink_status(symlink)) &&
			std::filesystem::exists(symlink_target / "keep.txt"),
			"preserve active, recent, and symlinked patch paths");
		flock(active_lock, LOCK_UN);
		close(active_lock);
		NativePatch::CleanupAbandonedWorkspaces(workspace.path);
		Require(!std::filesystem::exists(old_active), "remove an abandoned workspace after its lock is released");
	}

	void CheckFaultTrace(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry)
	{
		auto source = Read(samples / "Source" / "Answer.bf");
		AddCaller(source);
		auto& event = source.graphs.at(caller.graph);
		event.kind = GraphKind::Event;
		event.nodes.at(159).pins.erase(161);
		std::erase(event.edges, Edge{155, 161});
		auto& leaf = source.graphs.at(answer.graph);
		leaf.nodes.emplace(110, Node{"divide", {
			{111, {PinKind::DataIn, "left", "i32", "42", {}}},
			{112, {PinKind::DataIn, "right", "i32", "1", {}}},
			{113, {PinKind::DataOut, "value", "i32", "", {}}},
		}, {}});
		leaf.edges.push_back({113, 106});
		const Source* input[]{&source};
		DebugSession session(toolchain, {});
		Require(session.ManualCompile(input), "compile stack trace fixture");
		WaitForPatch(session);
		session.StartProfiling();

		DebugFaultTrace trace;
		const auto check = [](RunResult result, const DebugFaultTrace& captured)
		{
			Require(result.fault == Fault::Arithmetic && result.location == SourceLocation{answer, 110, 113} &&
				captured.fault == Fault::Arithmetic && captured.location == result.location && captured.count == 1 &&
				captured.callers[0].function == caller && captured.callers[0].node == 156,
				"trace preserves the fault and the caller's graph and node");
		};
		Require(session.RunLifecycle(caller, {}, {}, &trace).fault == Fault::None &&
			trace.count == 0 && trace.fault == Fault::None, "successful invocation leaves no fault trace");
		leaf.nodes.at(110).pins.at(112).default_value = "0";
		Require(session.ManualCompile(input) && session.Target(caller) == TargetKind::Native &&
			session.Target(answer) == TargetKind::Bytecode, "fault in bytecode called by native");
		check(session.RunLifecycle(caller, {}, {}, &trace), trace);
		WaitForPatch(session);
		Require(session.Target(answer) == TargetKind::Native, "faulting callee is now native");
		check(session.RunLifecycle(caller, {}, {}, &trace), trace);

		event.nodes.at(153).pins.at(154).default_value = "2";
		Require(session.ManualCompile(input) && session.Target(caller) == TargetKind::Bytecode &&
			session.Target(answer) == TargetKind::Native, "fault in native called by bytecode");

		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Fault trace actor"));
		Require(entity != wi::ecs::INVALID_ENTITY, "create fault trace actor");
		auto& attachment = scene.actor_scripts.Create(entity);
		attachment.asset = caller.asset;
		attachment.update = caller.graph;
		ScriptWorld world(scene, registry);
		Require(world.Start(session.Lifecycle()) && !world.Update(1.0f / 60.0f) && !world.Running(),
			"fault stops the script world");
		check(world.FaultResult(), session.LifecycleFaultTrace());
		std::uint64_t profiled_faults = 0;
		for (const auto& row : session.FinishProfiling())
			profiled_faults += row.faults;
		Require(profiled_faults == 6, "profiling counts each failing caller and callee");

		WaitForPatch(session);
		Require(session.Target(caller) == TargetKind::Native && session.Target(answer) == TargetKind::Native,
			"the breakpoint redirects an otherwise native event");
		session.SetBreakpoint(answer, 110, true);
		Require(world.Start(session.Lifecycle()) && session.UpdateWorld(world, 1.0f / 60.0f) && session.Paused() &&
			session.LifecycleFaultTrace().fault == Fault::None, "pause before the arithmetic fault");
		const auto caller_value = session.InspectWatch(DebugFrameWatch{1, {DebugSlot::Kind::Local, 0}});
		Require(caller_value && caller_value->type == ValueType::I32 && caller_value->value == 2,
			"watch reads the suspended caller frame");
		session.StartProfiling(true);
		Require(!session.UpdateWorld(world, 0, DebugResume::Continue) && !session.Paused() && !world.Running(),
			"resuming through the fault stops the world and releases the continuation");
		check(world.FaultResult(), session.LifecycleFaultTrace());
		const auto resumed_profile = session.FinishProfiling();
		Require(resumed_profile.size() == 2 &&
			std::ranges::all_of(resumed_profile, [](const auto& row) {
				return row.backend == TargetKind::Bytecode && row.calls == 1 && row.faults == 1;
			}), "capture started in the paused callee counts both faulting frames");
		Require(world.Start(session.Lifecycle()) && session.LifecycleFaultTrace().count == 0 &&
			session.LifecycleFaultTrace().fault == Fault::None, "a new world starts with an empty trace");
		session.SetBreakpoint(answer, 110, true, DebugCondition{{DebugSlot::Kind::Local, 0}, ValueType::I32, 0});
		Require(!session.UpdateWorld(world, 1.0f / 60.0f) && !world.Running(),
			"a nonmatching condition routes the update without pausing");
		check(world.FaultResult(), session.LifecycleFaultTrace());
	}

	void CheckSerializedLifecycle(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry, const BindingSignatures& bindings)
	{
		auto actor_source = Read(samples / "Actor" / "Boost.bf");
		const Source* input[]{&actor_source};
		DebugSession session(toolchain, bindings);
		Require(session.ManualCompile(input), "compile lifecycle source");

		wi::scene::Scene authored;
		ObjectRuntime setup(authored, registry);
		const auto actor = setup.CreateActor(ACTOR_COMPONENT_TYPE, "Serialized graph actor");
		Require(actor.IsValid(), "create serialized actor");
		const auto entity = setup.Resolve(actor);
		Require(setup.TrackActor(entity) == actor, "tracking the same actor reuses its handle");
		auto& authored_script = authored.actor_scripts.Create(entity);
		authored_script.asset = boost.asset;
		authored_script.start = boost.graph;
		authored_script.update = boost.graph;
		authored_script.stop = boost.graph;
		Require(authored_script.InitializeVariable(350, ActorScriptComponent::VariableType::F32,
			static_cast<uint32_t>(EncodeF32(1.75f))), "initialize serialized script variable");
		struct TemporaryScene
		{
			std::filesystem::path directory;
			~TemporaryScene()
			{
				std::error_code ignored;
				std::filesystem::remove_all(directory, ignored);
			}
		};
		auto workspace = (std::filesystem::temp_directory_path() / "bitforge-scene-test.XXXXXX").string();
		Require(mkdtemp(workspace.data()) != nullptr, "create temporary scene workspace");
		const TemporaryScene owner{workspace};
		const auto path = (owner.directory / "actor.wiscene").string();
		wi::Archive archive;
		archive.SetReadModeAndResetPos(false);
		authored.Serialize(archive);
		Require(archive.SaveFile(path), "save actor scene to disk");

		wi::Archive reopened(path);
		Require(reopened.IsOpen(), "reopen actor scene from disk");
		wi::scene::Scene play;
		play.Serialize(reopened);
		uint64_t serialized_value = 0;
		Require(play.actor_scripts.GetCount() == 1 && play.actor_scripts[0].asset == boost.asset &&
			play.actor_scripts.GetEntity(0) == play.gameplay_actors.GetEntity(0) &&
			play.actor_scripts.GetEntity(0) != entity &&
			play.actor_scripts[0].ReadVariable(350, ActorScriptComponent::VariableType::F32, serialized_value) &&
			std::bit_cast<float>(static_cast<uint32_t>(serialized_value)) == 1.75f,
			"archives preserve graph references, stable script variables, and remap entity references");
		ScriptWorld world(play, registry);
		play.actor_scripts[0].update = 9999;
		Require(!world.Start(session.Lifecycle()) && !world.Running() &&
			world.FaultResult().location.function == FunctionId{boost.asset, 9999} &&
			play.gameplay_actors[0].move_speed == 1.0f, "unresolved graph rejected before lifecycle effects");
		play.actor_scripts[0].update = boost.graph;
		Require(world.Start(session.Lifecycle()) && play.gameplay_actors[0].move_speed == 2.0f,
			"serialized start runs in bytecode");
		WaitForPatch(session);
		Require(session.Target(boost) == TargetKind::Native && world.Update(1.0f / 60.0f) &&
			play.gameplay_actors[0].move_speed == 3.0f, "same play world updates with native patch");
		struct StopObservation
		{
			wi::scene::Scene* scene;
			int calls = 0;
			float speed_before_stop = 0;
		};
		StopObservation stop_observation{&play};
		const auto stop_handler = +[](void* context) noexcept {
			auto& observation = *static_cast<StopObservation*>(context);
			++observation.calls;
			observation.speed_before_stop = observation.scene->gameplay_actors[0].move_speed;
		};
		const auto stop_handler_id = world.AddStopHandler(&stop_observation, stop_handler);
		const auto removed_handler_id = world.AddStopHandler(&stop_observation,
			+[](void* context) noexcept { ++static_cast<StopObservation*>(context)->calls; });
		Require(stop_handler_id != 0 && removed_handler_id != 0 && world.RemoveStopHandler(removed_handler_id),
			"world stop handler registration and removal");
		world.Stop();
		world.Stop();
		Require(stop_observation.calls == 1 && stop_observation.speed_before_stop == 3.0f &&
			play.gameplay_actors[0].move_speed == 4.0f && authored.gameplay_actors[0].move_speed == 1.0f,
			"world handlers run once before script stop and authored scene remains unchanged by play");

		play.actor_scripts[0].variables.clear();
		uint64_t default_value = 0;
		Require(world.Start(session.Lifecycle()) && play.gameplay_actors[0].move_speed == 5.0f &&
			play.actor_scripts[0].ReadVariable(350, ActorScriptComponent::VariableType::F32, default_value) &&
			std::bit_cast<float>(static_cast<uint32_t>(default_value)) == 1.5f,
			"restart initializes missing instance values from stable class defaults");
		const auto play_entity = play.actor_scripts.GetEntity(0);
		actor_source.members.at(350).default_value = "8.5";
		actor_source.members.emplace(351, Member{MemberKind::Variable, "counter", "i32", "12", {}});
		actor_source.members.emplace(352, Member{MemberKind::Variable, "enabled", "bool", "true", {}});
		Require(session.ManualCompile(input, &world) && !session.WaitingForNative() &&
			session.Target(boost) == TargetKind::Native && world.Running(), "migrate scalar fields without recompiling unchanged functions");
		uint64_t value = 0;
		Require(play.actor_scripts.GetEntity(0) == play_entity &&
			play.actor_scripts[0].ReadVariable(350, ActorScriptComponent::VariableType::F32, value) &&
			DecodeF32(std::bit_cast<int32_t>(static_cast<uint32_t>(value))) == 1.5f &&
			play.actor_scripts[0].ReadVariable(351, ActorScriptComponent::VariableType::I32, value) && value == 12 &&
			play.actor_scripts[0].ReadVariable(352, ActorScriptComponent::VariableType::Bool, value) && value == 1 &&
			authored_script.variables.size() == 1, "migration preserves live values and installs new defaults only in play");
		actor_source.members.erase(352);
		Require(session.ManualCompile(input, &world) && play.actor_scripts[0].variables.size() == 2 &&
			world.Update(1.0f / 60.0f) && play.gameplay_actors[0].move_speed == 6.0f,
			"removed scalar field is cleaned up and the same actor keeps updating");

		actor_source.members.at(351).type = "bool";
		actor_source.members.at(351).default_value = "false";
		actor_source.members.emplace(353, Member{MemberKind::Variable, "uncommitted", "i32", "3", {}});
		Require(!session.ManualCompile(input, &world) && !session.Running() &&
			session.Diagnostic().message.find("incompatible script field type change") != std::string::npos &&
			play.actor_scripts[0].variables.size() == 2 &&
			play.actor_scripts[0].ReadVariable(351, ActorScriptComponent::VariableType::I32, value) && value == 12 &&
			!world.Update(1.0f / 60.0f) && !world.Running() &&
			play.gameplay_actors[0].move_speed == 6.0f, "unsafe migration stops events without changing live state");

		actor_source.members.at(351).type = "i32";
		actor_source.members.at(351).default_value = "12";
		actor_source.members.erase(353);
		DebugSession busy(toolchain, bindings, DebugMode::Interpreted);
		ScriptWorld busy_world(play, registry);
		Require(busy.ManualCompile(input) && busy_world.Start(busy.Lifecycle()),
			"start a fresh world for the quiescence check");
		struct BusyCall
		{
			std::promise<void> entered;
			std::promise<void> release;
		} call;
		auto entered = call.entered.get_future();
		NativeHost host{&call, [](void* context, BindingId, std::span<const Scalar>, Scalar&) noexcept
		{
			auto& call = *static_cast<BusyCall*>(context);
			call.entered.set_value();
			call.release.get_future().wait();
			return false;
		}};
		actor_source.members.emplace(353, Member{MemberKind::Variable, "blocked", "i32", "3", {}});
		auto invocation = std::async(std::launch::async, [&] { return busy.RunLifecycle(boost, {}, host); });
		bool rejected = false;
		try
		{
			const bool active = entered.wait_for(std::chrono::seconds(5)) == std::future_status::ready;
			rejected = active && !busy.ManualCompile(input, &busy_world);
		}
		catch (...)
		{
			call.release.set_value();
			throw;
		}
		call.release.set_value();
		Require(invocation.get().fault == Fault::Native && rejected && !busy.Running() &&
			busy.Diagnostic().message.find("active calls") != std::string::npos &&
			play.actor_scripts[0].variables.size() == 2, "migration rejects a live frame before touching actor storage");
		busy_world.Stop();
	}

	void CheckLifecycleEventOrdering(const TypeRegistry& registry)
	{
		struct Event
		{
			Id asset = 0;
			Id graph = 0;
		};
		struct Recorder
		{
			std::array<Event, 8> events{};
			std::size_t count = 0;
		};
		Recorder recorder;
		const LifecycleBackend backend{
			&recorder,
			+[](void*, FunctionId id) noexcept {
				return (id.asset == 8801 || id.asset == 8802) && (id.graph == 11 || id.graph == 12 || id.graph == 13);
			},
			+[](void* context, FunctionId id, NativeHost) noexcept {
				auto& output = *static_cast<Recorder*>(context);
				if (output.count < output.events.size())
					output.events[output.count++] = {id.asset, id.graph};
				return RunResult{};
			}
		};

		wi::scene::Scene scene;
		wi::gameplay::ObjectRuntime setup(scene, registry);
		const auto first = setup.CreateActor(ACTOR_COMPONENT_TYPE, "First lifecycle actor");
		const auto second = setup.CreateActor(ACTOR_COMPONENT_TYPE, "Second lifecycle actor");
		Require(first && second, "create actors for lifecycle ordering");
		for (const auto [actor, asset] : {std::pair{first, Id{8801}}, std::pair{second, Id{8802}}})
		{
			auto& attachment = scene.actor_scripts.Create(setup.Resolve(actor));
			attachment.asset = asset;
			attachment.start = 11;
			attachment.update = 12;
			attachment.stop = 13;
		}
		ScriptWorld world(scene, registry);
		Require(world.Start(backend), "start both lifecycle actors");
		Require(recorder.count == 2 && recorder.events[0].asset == 8801 && recorder.events[0].graph == 11 &&
			recorder.events[1].asset == 8802 && recorder.events[1].graph == 11,
			"start events follow actor-script component order");
		Require(world.Update(1.0f / 60.0f) && recorder.count == 4 &&
			recorder.events[2].asset == 8801 && recorder.events[2].graph == 12 &&
			recorder.events[3].asset == 8802 && recorder.events[3].graph == 12,
			"update events follow actor-script component order");
		const auto stop_handler = world.AddStopHandler(&recorder, +[](void* context) noexcept {
			auto& output = *static_cast<Recorder*>(context);
			if (output.count < output.events.size())
				output.events[output.count++] = {};
		});
		Require(stop_handler != 0, "register a stop handler for event ordering");
		world.Stop();
		Require(recorder.count == 7 && recorder.events[4].asset == 0 && recorder.events[4].graph == 0 &&
			recorder.events[5].asset == 8802 && recorder.events[5].graph == 13 &&
			recorder.events[6].asset == 8801 && recorder.events[6].graph == 13,
			"world stop handlers precede reverse-order stop events for successfully started actors");
	}

	void CheckInheritedClassSchemaReload(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry, const BindingSignatures& bindings)
	{
		auto base = Read(samples / "Actor" / "Boost.bf");
		auto derived = Read(samples / "Actor" / "ArmoredBoost.bf");
		base.metadata[NativeBaseClassMetadataKey] = std::to_string(ACTOR_COMPONENT_TYPE);
		Source alternate{8200, AssetKind::Class, "Alternate Boost", {}, {}, {}};
		alternate.metadata[NativeBaseClassMetadataKey] = std::to_string(ACTOR_COMPONENT_TYPE);
		alternate.members.emplace(350, Member{MemberKind::Variable, "boost_amount", "f32", "9.0", {}});
		alternate.members.emplace(352, Member{MemberKind::Variable, "alternate_counter", "u32", "23", {}});
		const Source* assets[]{&base, &derived, &alternate};
		DebugSession session(toolchain, bindings);
		Require(session.ManualCompile(assets), "compile a derived class schema");
		const auto initial_lifecycle = session.Lifecycle();
		Require(initial_lifecycle.native_base_type != nullptr &&
			initial_lifecycle.native_base_type(&session, derived.id) == ACTOR_COMPONENT_TYPE,
			"inherit the registered native component requirement through a visual base class");

		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Inherited reload actor"));
		Require(entity != wi::ecs::INVALID_ENTITY, "create actor with a derived script class");
		auto& component = scene.actor_scripts.Create(entity);
		component.asset = derived.id;
		component.start = 8060;
		component.update = 8010;
		ScriptWorld world(scene, registry);
		Require(world.Start(session.Lifecycle()) && session.Target({derived.id, 8060}) == TargetKind::Bytecode,
			"run the derived base-access event in bytecode before native publication");
		WaitForPatch(session, &world);
		Require(session.Target({8000, 8020}) == TargetKind::Native, "publish inherited accessor code during play");
		uint64_t value = 0;
		Require(component.ReadVariable(350, ActorScriptComponent::VariableType::F32, value) &&
			DecodeF32(static_cast<uint32_t>(value)) == 1.5f &&
			component.ReadVariable(8500, ActorScriptComponent::VariableType::I32, value) && value == 3,
			"play startup applies inherited and derived defaults");
		Require(component.WriteVariable(350, ActorScriptComponent::VariableType::F32,
			static_cast<uint32_t>(EncodeF32(2.75f))) &&
			component.WriteVariable(8500, ActorScriptComponent::VariableType::I32, 7),
			"author live overrides before reloading the schema");

		base.members.emplace(351, Member{MemberKind::Variable, "counter", "i32", "12", {}});
		derived.members.emplace(8501, Member{MemberKind::Variable, "enabled", "bool", "true", {}});
		Require(session.ManualCompile(assets, &world) && !session.WaitingForNative() && world.Running() &&
			component.ReadVariable(350, ActorScriptComponent::VariableType::F32, value) &&
			DecodeF32(static_cast<uint32_t>(value)) == 2.75f &&
			component.ReadVariable(351, ActorScriptComponent::VariableType::I32, value) && value == 12 &&
			component.ReadVariable(8500, ActorScriptComponent::VariableType::I32, value) && value == 7 &&
			component.ReadVariable(8501, ActorScriptComponent::VariableType::Bool, value) && value == 1,
			"inherited and local schema additions initialize while live overrides survive");

		derived.metadata[BaseClassMetadataKey] = std::to_string(alternate.id);
		Require(session.ManualCompile(assets, &world) && !session.WaitingForNative() && world.Running() &&
			component.variables.size() == 4 &&
			!component.ReadVariable(351, ActorScriptComponent::VariableType::I32, value) &&
			component.ReadVariable(350, ActorScriptComponent::VariableType::F32, value) &&
			DecodeF32(static_cast<uint32_t>(value)) == 2.75f &&
			component.ReadVariable(352, ActorScriptComponent::VariableType::U32, value) && value == 23 &&
			component.ReadVariable(8500, ActorScriptComponent::VariableType::I32, value) && value == 7 &&
			component.ReadVariable(8501, ActorScriptComponent::VariableType::Bool, value) && value == 1,
			"reparenting migrates stable inherited fields, removes retired fields, and installs new base defaults");
		ActorBinding binding{*world.Objects(), world.Objects()->TrackActor(entity), registry, &component, derived.id};
		const auto inherited_read = session.RunLifecycle({derived.id, 8020}, {}, binding.Host());
		Require(inherited_read.fault == Fault::None && inherited_read.value == EncodeF32(2.75f) &&
			session.Target({derived.id, 8020}) == TargetKind::Native && world.Update(0),
			"published native inherited accessor reads the reparented class instance");
		world.Stop();
		component.start = 8060;
		ScriptWorld reparented_world(scene, registry);
		Require(!reparented_world.Start(session.Lifecycle()) && !reparented_world.Running() &&
			reparented_world.FaultResult().fault == Fault::Native,
			"a former base binding is rejected after the class is reparented");
		reparented_world.Stop();

		derived.metadata[NativeBaseClassMetadataKey] = std::to_string(TEST_NATIVE_CLASS_TYPE);
		Require(session.ManualCompile(assets), "compile a compatible native component specialization on a visual class");
		const auto lifecycle = session.Lifecycle();
		Require(lifecycle.native_base_type != nullptr && lifecycle.native_base_type(&session, derived.id) == TEST_NATIVE_CLASS_TYPE,
			"resolve a visual class's explicit native component specialization");
		wi::scene::Scene incompatible_scene;
		ObjectRuntime incompatible_setup(incompatible_scene, registry);
		const auto incompatible_entity = incompatible_setup.Resolve(
			incompatible_setup.CreateActor(ACTOR_COMPONENT_TYPE, "Incompatible native class actor"));
		Require(incompatible_entity != wi::ecs::INVALID_ENTITY, "create an actor with the base native component");
		auto& incompatible_script = incompatible_scene.actor_scripts.Create(incompatible_entity);
		incompatible_script.asset = derived.id;
		incompatible_script.update = 8010;
		ScriptWorld incompatible_world(incompatible_scene, registry);
		Require(!incompatible_world.Start(lifecycle) && !incompatible_world.Running() &&
			incompatible_world.FaultResult().fault == Fault::Native,
			"reject a class whose required native component is not attached to its actor");
		incompatible_world.Stop();
	}

	void CheckDefaultArgumentReload(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain)
	{
		auto library = Read(samples / "ControlFlow" / "Defaults.bf");
		Source client{1500, AssetKind::Library, "Client", {}, {}, {}};
		client.graphs.insert(library.graphs.extract(1341));
		client.graphs.at(1341).nodes.at(1347).metadata["asset"] = "1300";
		const Source* assets[]{&library, &client};
		DebugSession session(toolchain, {});
		Require(session.ManualCompile(assets), "compile default-argument caller across assets");
		WaitForPatch(session);
		constexpr FunctionId caller{1500, 1341};
		constexpr FunctionId callee{1300, 1301};
		constexpr FunctionId override_caller{1300, 1381};
		const auto check = [&](FunctionId id, TargetKind target, std::uint32_t expected) {
			const auto result = session.RunLifecycle(id, {}, {});
			Require(session.Target(id) == target && result.fault == Fault::None &&
				DecodeU32(result.value) == expected, "default-argument result or active backend differs");
		};
		check(caller, TargetKind::Native, 42);
		library.graphs.at(1301).nodes.at(1302).pins.at(1305).metadata[ParameterDefaultKey] = "11";
		Require(session.ManualCompile(assets), "recompile a changed parameter default");
		check(caller, TargetKind::Bytecode, 46);
		check(override_caller, TargetKind::Native, 43);
		Require(session.Target(callee) == TargetKind::Native, "changing defaults keeps callee native");
		WaitForPatch(session);
		check(caller, TargetKind::Native, 46);
	}

	void CheckStrings(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry)
	{
		auto graph = Read(samples / "ControlFlow" / "Strings.bf");
		const Source* input[]{&graph};
		DebugSession session(toolchain, {});
		constexpr FunctionId caller{4400, 4421}, callee{4400, 4401};
		constexpr FunctionId operations{4400, 4521};
		StringStorage storage;
		const auto strings = storage.Access();
		const NativeHost host{.strings = strings};
		const auto check = [&](TargetKind caller_kind, TargetKind callee_kind, std::string_view expected) {
			Require(session.Target(caller) == caller_kind && session.Target(callee) == callee_kind, "string call routing");
			const auto result = session.RunLifecycle(caller, {}, host);
			std::string_view text;
			Require(result.fault == Fault::None && strings.Read(result.value, text) && text == expected,
				"string call uses one host domain across both execution modes");
			return result.value;
		};
		Require(session.ManualCompile(input), "compile Debug strings");
		const auto check_operations = [&](TargetKind backend) {
			const auto result = session.RunLifecycle(operations, {}, host);
			Require(session.Target(operations) == backend && result.fault == Fault::None && result.value == 8,
				"Debug string operations agree in both backends");
		};
		check_operations(TargetKind::Bytecode);
		auto& echo = graph.graphs.at(4401);
		auto& parameter_default = echo.nodes.at(4402).pins.at(4404).metadata.at(ParameterDefaultKey);
		const auto initial = parameter_default;
		check(TargetKind::Bytecode, TargetKind::Bytecode, initial);
		WaitForPatch(session);
		check_operations(TargetKind::Native);
		const auto retained = check(TargetKind::Native, TargetKind::Native, initial);
		parameter_default = "updated default";
		Require(session.ManualCompile(input), "replace string default");
		check(TargetKind::Bytecode, TargetKind::Native, parameter_default);
		WaitForPatch(session);
		check(TargetKind::Native, TargetKind::Native, parameter_default);
		std::erase_if(echo.edges, [](const Edge& edge) { return edge.destination == 4407; });
		echo.nodes.at(4405).pins.at(4407).default_value = "replacement";
		Require(session.ManualCompile(input), "replace string-returning body");
		check(TargetKind::Native, TargetKind::Bytecode, "replacement");
		WaitForPatch(session);
		check(TargetKind::Native, TargetKind::Native, "replacement");
		std::string_view text;
		Require(strings.Read(retained, text) && text == initial, "returned bytes survive patch retirement");
		StringStorage foreign;
		Require(session.RunLifecycle(callee, std::array{retained}, {.strings = foreign.Access()}).fault == Fault::InvalidArguments,
			"Debug rejects foreign handles before entering native code");

		graph.kind = AssetKind::Class;
		auto& event = graph.graphs.at(4421);
		event.kind = GraphKind::Event;
		event.nodes.at(4430).pins.erase(4432);
		std::erase(event.edges, Edge{4426, 4432});
		DebugSession interpreted(toolchain, {}, DebugMode::Interpreted);
		Require(interpreted.ManualCompile(input), "compile a string-using lifecycle event");
		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "String breakpoint actor"));
		Require(entity != wi::ecs::INVALID_ENTITY, "create string breakpoint actor");
		auto& attachment = scene.actor_scripts.Create(entity);
		attachment.asset = caller.asset;
		attachment.update = caller.graph;
		ScriptWorld world(scene, registry);
		Require(world.Start(interpreted.Lifecycle()) && world.Update(0), "ordinary lifecycle event has a string domain");
		interpreted.SetBreakpoint(caller, 4430, true);
		Require(interpreted.UpdateWorld(world, 0) && interpreted.Paused(), "pause with a live string local");
		const auto watch = interpreted.InspectWatch(DebugFrameWatch{0, {DebugSlot::Kind::Local, 0}});
		Require(watch && watch->type == ValueType::String && interpreted.ReadPausedString(watch->value) == "replacement",
			"paused frame exposes its string value");
		Require(interpreted.UpdateWorld(world, 0, DebugResume::Continue) && !interpreted.Paused() &&
			!interpreted.ReadPausedString(watch->value), "pausing retains bytes until the frame completes");
		world.Stop();
	}

	void CheckEnums(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain)
	{
		auto schema = Read(samples / "ControlFlow" / "Enums.bf");
		const auto consumer = Read(samples / "ControlFlow" / "EnumConsumer.bf");
		const Source* input[]{&schema, &consumer};
		constexpr FunctionId echo{4800, 4801}, caller{4900, 4901};
		DebugSession session(toolchain, {});
		const auto check = [&](TargetKind kind, Scalar expected) {
			const auto result = session.RunLifecycle(caller);
			Require(session.Target(echo) == kind && session.Target(caller) == kind &&
				result.fault == Fault::None && result.value == expected, "Debug enum schema and call targets agree");
		};
		Require(session.ManualCompile(input), "compile Debug enum cases");
		check(TargetKind::Bytecode, EncodeU64(UINT64_MAX));
		WaitForPatch(session);
		check(TargetKind::Native, EncodeU64(UINT64_MAX));
		const std::array added{Scalar{456}};
		Require(session.RunLifecycle(echo, added).fault == Fault::InvalidArguments, "patch rejects an unknown case");
		schema.members.at(4890).metadata.emplace("456", "Paused");
		Require(session.ManualCompile(input), "change the enum schema");
		check(TargetKind::Bytecode, EncodeU64(UINT64_MAX));
		Require(session.RunLifecycle(echo, added).value == 456, "updated bytecode accepts a new case");
		WaitForPatch(session);
		check(TargetKind::Native, EncodeU64(UINT64_MAX));
		const auto updated = session.RunLifecycle(echo, added);
		Require(updated.fault == Fault::None && updated.value == 456, "updated patch accepts a new case");
	}

	void CheckMacros(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain)
	{
		auto macros = Read(samples / "ControlFlow" / "Macros.bf");
		auto caller = Read(samples / "ControlFlow" / "MacroUse.bf");
		auto unrelated = Read(samples / "Source" / "Answer.bf");
		const Source* assets[]{&macros, &caller, &unrelated};
		constexpr FunctionId entry{6200, 6201}, answer{100, 101};
		const std::array<Scalar, 3> args{1, 1, 32};
		DebugSession session(toolchain, {}, DebugMode::Hybrid);
		Require(session.ManualCompile(assets), "compile a nested macro in Debug");
		WaitForPatch(session);
		Require(session.Target(entry) == TargetKind::Native && session.Target(answer) == TargetKind::Native &&
			session.RunLifecycle(entry, args).value == 42, "native patch executes the inlined macro");
		macros.graphs.at(6001).nodes.at(6002).pins.at(6004).metadata.at(ParameterDefaultKey) = "20";
		Require(session.ManualCompile(assets) && session.Target(entry) == TargetKind::Bytecode &&
			session.Target(answer) == TargetKind::Native && session.RunLifecycle(entry, args).value == 52,
			"a nested macro change rebuilds its caller and keeps unrelated native code active");
		WaitForPatch(session);
		Require(session.Target(entry) == TargetKind::Native && session.RunLifecycle(entry, args).value == 52,
			"the new expanded native patch matches the earlier interpreted result");
	}

	void CheckStructs(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain)
	{
		auto enums = Read(samples / "ControlFlow" / "Enums.bf");
		auto items = Read(samples / "ControlFlow" / "Structs.bf");
		const Source* assets[]{&enums, &items};
		constexpr FunctionId ctor{5200, 5201}, caller{5200, 5301}, read{5200, 5241}, replace{5200, 5361};
		StringStorage strings;
		StructStorage structs;
		const NativeHost host{.strings = strings.Access(), .structs = structs.Access()};
		const std::array args{Scalar{42}};
		DebugSession session(toolchain, {});
		const auto check = [&](TargetKind constructor, TargetKind consumer, std::string_view expected) {
			Require(session.Target(ctor) == constructor && session.Target(caller) == consumer,
				"constructor and unaffected consumers use the expected backends");
			const auto copied = session.RunLifecycle(caller, args, host);
			Require(copied.fault == Fault::None && copied.value == 42, "struct copies cross the hybrid boundary");
			const auto item = session.RunLifecycle(ctor, args, host);
			const auto label = session.RunLifecycle(read, std::array{item.value}, host);
			std::string_view text;
			Require(item.fault == Fault::None && label.fault == Fault::None &&
				host.strings.Read(label.value, text) && text == expected, "updated constructor bytes reach the consumer");
			Scalar new_label;
			Require(host.strings.Intern("replacement", new_label), "intern the replacement label");
			const auto changed = session.RunLifecycle(replace, std::array{item.value, new_label}, host);
			const auto changed_label = session.RunLifecycle(read, std::array{changed.value}, host);
			Require(changed.fault == Fault::None && changed_label.fault == Fault::None && changed_label.value == new_label &&
				session.RunLifecycle(read, std::array{item.value}, host).value == label.value,
				"replacement crosses the Debug boundary and preserves the previous value");
			const auto nested = session.RunLifecycle({5200, 5534}, {}, host);
			Require(nested.fault == Fault::None && nested.value == 17, "nested struct values cross the Debug dispatch boundary");
			return item.value;
		};
		Require(session.ManualCompile(assets), "compile structs in Debug");
		check(TargetKind::Bytecode, TargetKind::Bytecode, "Café");
		WaitForPatch(session);
		check(TargetKind::Native, TargetKind::Native, "Café");
		items.graphs.at(ctor.graph).nodes.at(5205).pins.at(5207).default_value = "New label";
		Require(session.ManualCompile(assets), "compile a struct body edit");
		check(TargetKind::Bytecode, TargetKind::Native, "New label");
		WaitForPatch(session);
		check(TargetKind::Native, TargetKind::Native, "New label");
		items.graphs.at(caller.graph).nodes.at(5322).pins.at(5325).default_value = "77";
		Require(session.ManualCompile(assets), "compile a caller while the constructor remains native");
		const auto live_value = check(TargetKind::Native, TargetKind::Bytecode, "New label");
		WaitForPatch(session);
		structs.Reset();
		Require(session.RunLifecycle(read, std::array{live_value}, host).fault == Fault::InvalidArguments,
			"patch rejects a stale struct argument");
		const auto old_layout = check(TargetKind::Native, TargetKind::Native, "New label");
		auto& declaration = items.members.at(5290).metadata;
		declaration["28"] = declaration.at("27");
		declaration.erase("27");
		items.graphs.at(ctor.graph).nodes.at(5205).pins.at(5208).name = "field_28";
		auto& expanded = items.graphs.at(5570);
		expanded.nodes.at(5571).pins.at(5577).metadata.at(StructFieldKey) = "28";
		expanded.nodes.at(5578).pins.at(5584).metadata.at(StructFieldKey) = "28";
		Require(session.ManualCompile(assets) && session.WaitingForStructuralReload() &&
			session.RunLifecycle(read, std::array{old_layout}, host).fault == Fault::None,
			"pending layout changes preserve active functions and their old argument contracts");
		WaitForPatch(session);
		Require(!session.WaitingForStructuralReload() &&
			session.RunLifecycle(read, std::array{old_layout}, host).fault == Fault::InvalidArguments,
			"active functions reject an external handle carrying the old layout");
		check(TargetKind::Native, TargetKind::Native, "New label");
	}

	void CheckStructFields(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry)
	{
		auto schema = Read(samples / "ControlFlow" / "Enums.bf");
		schema.members.at(4890).metadata["456"] = "Paused";
		const auto values = Read(samples / "ControlFlow" / "Structs.bf");
		auto actor = Read(samples / "Actor" / "StructFields.bf");
		const Source* sources[]{&schema, &values, &actor};
		constexpr FunctionId event{5400, 5401};
		constexpr Id member = 5490, type = 5290;
		using Component = wi::gameplay::ActorScriptComponent;
		using Stored = Component::VariableType;

		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		for (int i = 0; i < 2; ++i)
		{
			const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Persistent item"));
			Require(entity != wi::ecs::INVALID_ENTITY, "create scene actor");
			auto& component = scene.actor_scripts.Create(entity);
			component.asset = event.asset;
			component.update = event.graph;
			if (i == 1)
				Require(component.InitializeStruct(member, type, {{2, Stored::I32, 7},
					{10, Stored::String, 0, std::string("x\0y", 3)}, {27, Stored::Enum, 456, {}, 4890}}),
					"configure an owned scene override");
		}
		const auto check = [&](std::size_t actor, Id count, std::string_view text, Id expected_case) {
			std::span<const Component::StructField> fields;
			return scene.actor_scripts[actor].ReadStruct(member, type, fields) && fields.size() == 3 &&
				fields[0].value == count && fields[1].text == text && fields[2].value == expected_case;
		};
		const std::string_view embedded("x\0y", 3);
		DebugSession session(toolchain, {});
		ScriptWorld world(scene, registry);
		Require(session.ManualCompile(sources) && world.Start(session.Lifecycle()) &&
			check(0, 0, "", 123) && check(1, 7, embedded, 456), "initialize missing fields and preserve scene overrides");
		Require(session.Target(event) == TargetKind::Bytecode && world.Update(0) && check(0, 42, "Café", UINT64_MAX) &&
			check(1, 7, embedded, 456), "VM reads and writes scene-owned structs");
		WaitForPatch(session, &world);
		Require(session.Target(event) == TargetKind::Native && world.Update(0) && check(0, 42, "Café", UINT64_MAX) &&
			check(1, 7, embedded, 456), "native patch reads existing values after invocation storage teardown");

		session.SetBreakpoint(event, 5417, true);
		Require(session.UpdateWorld(world, 0) && session.Paused(), "pause after loading a scene-owned struct into a local");
		const auto watched = session.InspectWatch(DebugActorWatch{DebugActorWatch::Kind::ScriptField, member}, &world);
		const auto frame = session.InspectPaused();
		Require(watched && watched->type == StructType(type) && watched->fields.size() == 3 &&
			watched->fields[1].text == "Café" && frame && !frame->locals.empty() &&
			session.ReadPausedStruct(StructType(type), frame->locals[0]).size() == 3,
			"actor watches own the struct bytes and paused frames expose borrowed struct values");
		const auto token = frame->locals[0];
		session.SetBreakpoint(event, 5417, false);
		Require(session.UpdateWorld(world, 0, DebugResume::Continue) && !session.Paused() &&
			session.ReadPausedStruct(StructType(type), token).empty() && watched->fields[1].text == "Café",
			"frame values expire on resume and the actor watch retains its owned copy");

		actor.members[5491] = {MemberKind::Variable, "extra", "struct:5290", "", {}};
		Require(session.ManualCompile(sources, &world), "add an instance struct field during play");
		std::span<const Component::StructField> added;
		Require(scene.actor_scripts[0].ReadStruct(5491, type, added) && added.front().value == 0 &&
			check(0, 42, "Café", UINT64_MAX), "live defaults initialize only new fields");
		actor.members.erase(5491);
		schema.members.at(4890).metadata.erase("456");
		Require(!session.ManualCompile(sources, &world) && !session.Running() &&
			scene.actor_scripts[0].ReadStruct(5491, type, added) && check(1, 7, embedded, 456),
			"removed live struct enum case rejects migration without committing another actor's changes");
	}

	void CheckStructLayoutMigration(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry, DebugMode mode, const std::filesystem::path& reject_build = {}, bool nested = false)
	{
		auto enums = Read(samples / "ControlFlow" / "Enums.bf");
		auto values = Read(samples / "ControlFlow" / "Structs.bf");
		values.graphs.clear();
		auto actor = Read(samples / "Actor" / (nested ? "NestedStructFields.bf" : "StructFields.bf"));
		const Source* sources[]{&enums, &values, &actor};
		const Id offset = nested ? 200 : 0;
		const FunctionId event{5400 + offset, 5401 + offset};
		const Id member = 5490 + offset, type = nested ? 5292 : 5290;
		using Component = wi::gameplay::ActorScriptComponent;
		using Stored = Component::VariableType;
		const bool asynchronous = mode != DebugMode::Interpreted;

		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const std::string embedded("x\0y", 3);
		for (const Id count : {Id{42}, Id{16777217}})
		{
			const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Migrating item"));
			Require(entity != wi::ecs::INVALID_ENTITY, "create struct migration actor");
			auto& component = scene.actor_scripts.Create(entity);
			component.asset = event.asset;
			component.update = event.graph;
			std::vector<Component::StructField> leaves{{2, Stored::I32, count},
				{10, Stored::String, 0, embedded}, {27, Stored::Enum, UINT64_MAX, {}, 4890}};
			if (nested)
			{
				auto child = std::move(leaves);
				leaves.push_back({1, Stored::Struct, 0, {}, 0, 5290, std::move(child)});
			}
			Require(component.InitializeStruct(member, type, std::move(leaves)),
				"initialize struct data that must survive until activation");
		}
		DebugSession session(toolchain, {}, mode);
		Require(session.ManualCompile(sources), "compile initial struct migration schema");
		if (asynchronous)
			WaitForPatch(session);
		ScriptWorld world(scene, registry);
		Require(world.Start(session.Lifecycle()), "start the world with the initial layout");

		const auto read = [&](std::size_t index) {
			std::span<const Component::StructField> result;
			Require(scene.actor_scripts[index].ReadStruct(member, type, result), "read persisted struct layout");
			return std::vector(result.begin(), result.end());
		};
		const auto unwrap = [&](std::span<const Component::StructField> fields) -> std::span<const Component::StructField> {
			if (!nested)
				return fields;
			if (fields.size() == 1 && fields[0].id == 1 && fields[0].type == Stored::Struct && fields[0].struct_type == 5290)
				return fields[0].fields;
			return {};
		};
		const auto before_first = read(0);
		const auto before_second = read(1);
		auto& declaration = values.members.at(5290).metadata;
		declaration.at("2") = "Renamed count:f64";
		declaration.emplace("9", "Active:bool");
		declaration.erase("27");
		auto& graph = actor.graphs.at(event.graph);
		auto& make = graph.nodes.at(5422 + offset);
		make.pins.erase(5425 + offset);
		make.pins.emplace(5425 + offset, Pin{PinKind::DataIn, "field_9", "bool", "false", {}});
		const auto number_pins = {std::pair{Id{5410}, Id{5412}}, std::pair{Id{5413}, Id{5414}},
			std::pair{Id{5413}, Id{5415}}, std::pair{Id{5422}, Id{5423}}};
		for (const auto& [node, pin] : number_pins)
			graph.nodes.at(node + offset).pins.at(pin + offset).type = "f64";
		if (!reject_build.empty())
		{
			std::ofstream marker(reject_build);
			Require(bool(marker), "activate the failing compiler");
			marker << "reject";
		}
		Require(session.ManualCompile(sources, &world), "accept a compatible layout change");
		if (asynchronous)
		{
			Require(session.WaitingForStructuralReload() && read(0) == before_first && read(1) == before_second &&
				session.Target(event) == TargetKind::Native && world.Update(0),
				"the whole world stays on its published layout while native compilation is pending");
			if (!reject_build.empty())
			{
				WaitForPatch(session, &world);
				Require(!session.Running() && session.Diagnostic().message.find("test compiler declined the layout change") != std::string::npos &&
					read(0) == before_first && read(1) == before_second,
					"a failed native build leaves live struct data on the previous layout");
				return;
			}

			if (mode == DebugMode::Hybrid)
			{
				session.SetBreakpoint(event, 5417 + offset, true);
				Require(session.UpdateWorld(world, 0) && session.Paused(), "suspend a frame on the old layout");
				const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
				while (!session.NativeBuildReady() && std::chrono::steady_clock::now() < deadline)
					std::this_thread::sleep_for(std::chrono::milliseconds(5));
				Require(session.NativeBuildReady(), "native build finishes while the frame stays suspended");
				session.Publish();
				Require(session.WaitingForStructuralReload() && read(1) == before_second,
					"publishing without the owning world cannot bypass scene migration");
				session.Publish(&world);
				Require(session.WaitingForStructuralReload() && read(1) == before_second,
					"pending migration cannot publish while a frame borrows the old layout");
				session.SetBreakpoint(event, 5417 + offset, false);
				Require(session.UpdateWorld(world, 0, DebugResume::Continue) && !session.Paused(), "release the old frame");
			}
			actor.members.emplace(member + 1, Member{MemberKind::Variable, "extra", TypeName(StructType(type)), "", {}});
			Require(session.ManualCompile(sources, &world) && session.WaitingForStructuralReload() &&
				scene.actor_scripts[0].variables.size() == 1, "retain a newer schema-only edit without exposing it early");
			WaitForPatch(session, &world);
		}
		const auto first = read(0);
		const auto second = read(1);
		const auto check = [&](const auto& fields, double count) {
			return fields.size() == 3 && fields[0] == Component::StructField{2, Stored::F64, std::bit_cast<Id>(count)} &&
				fields[1] == Component::StructField{9, Stored::Bool, 0} &&
				fields[2] == Component::StructField{10, Stored::String, 0, embedded};
		};
		Require(check(unwrap(first), 42) && check(unwrap(second), 16777217) && world.Update(0),
			"new code reads renamed, converted and added leaves after old leaves are removed");

		if (asynchronous)
		{
			std::span<const Component::StructField> added;
			Require(scene.actor_scripts[0].ReadStruct(member + 1, type, added), "read schema-only addition");
			added = unwrap(added);
			Require(added.size() == 3 && added[0].type == Stored::F64 && added[0].value == 0 && added[1].id == 9,
				"activate the latest schema-only edit alongside the compiled layout");
		}

		if (mode == DebugMode::Hybrid)
		{
			session.SetBreakpoint(event, 5417 + offset, true);
			Require(session.UpdateWorld(world, 0) && session.Paused(), "pause the replacement bytecode on the new layout");
			const auto frame = session.InspectPaused();
			auto fields = frame && !frame->locals.empty() ?
				session.ReadPausedStruct(StructType(type), frame->locals[0]) : std::span<const StructField>{};
			if (nested)
			{
				Require(fields.size() == 1 && fields[0].type == StructType(5290), "paused frame has the nested value");
				fields = session.ReadPausedStruct(fields[0].type, fields[0].value);
				const auto watched = session.InspectWatch(DebugActorWatch{DebugActorWatch::Kind::ScriptField, member}, &world);
				Require(watched && watched->fields.size() == 1 && watched->fields[0].fields.size() == 3 &&
					watched->fields[0].fields[2].text == embedded, "paused actor watches copy nested fields and strings");
			}
			Require(fields.size() == 3 && fields[0].type == ValueType::F64 && fields[1].id == 9,
				"debugger routing switches to the published struct layout");
			session.SetBreakpoint(event, 5417 + offset, false);
			Require(session.UpdateWorld(world, 0, DebugResume::Continue) && !session.Paused(), "resume the migrated actor");
		}

		declaration.at("2") = "Renamed count:f32";
		for (const auto& [node, pin] : number_pins)
			graph.nodes.at(node + offset).pins.at(pin + offset).type = "f32";
		const bool accepted = session.ManualCompile(sources, &world);
		if (asynchronous)
		{
			Require(accepted, "defer migration validation until the native build is ready");
			const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(12);
			while (session.Running() && session.WaitingForNative() && std::chrono::steady_clock::now() < deadline)
			{
				session.Publish(&world);
				std::this_thread::sleep_for(std::chrono::milliseconds(5));
			}
		}
		else
			Require(!accepted, "reject an inexact leaf conversion during interpreted activation");
		Require(!session.Running() && session.Diagnostic().message.find("field 2 (member " + std::to_string(member) + ")") != std::string::npos &&
			read(0) == first && read(1) == second, "a rejected numeric conversion rolls back every actor");
	}

	void CheckFailedStructBuild(const std::filesystem::path& samples, NativePatch::Toolchain toolchain,
		const TypeRegistry& registry)
	{
		auto temporary = (std::filesystem::temp_directory_path() / "bitforge-struct-failure-test.XXXXXX").string();
		Require(mkdtemp(temporary.data()) != nullptr, "create temporary compiler workspace");
		struct Workspace
		{
			std::filesystem::path path;
			~Workspace()
			{
				std::error_code ignored;
				std::filesystem::remove_all(path, ignored);
			}
		} workspace{temporary};
		std::filesystem::create_symlink(toolchain.compiler, workspace.path / "compiler");
		const auto wrapper = workspace.path / "patch-cxx";
		{
			std::ofstream output(wrapper);
			output << "#!/bin/sh\n"
				"directory=${0%/*}\n"
				"if [ -f \"$directory/reject\" ]; then\n"
				"    echo 'test compiler declined the layout change' >&2\n"
				"    exit 23\n"
				"fi\n"
				"exec \"$directory/compiler\" \"$@\"\n";
			Require(bool(output), "write compiler wrapper");
		}
		std::filesystem::permissions(wrapper, std::filesystem::perms::owner_exec, std::filesystem::perm_options::add);
		toolchain.compiler = wrapper;
		CheckStructLayoutMigration(samples, toolchain, registry, DebugMode::Hybrid, workspace.path / "reject");
	}

	void CheckEnumFields(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry)
	{
		auto schema = Read(samples / "ControlFlow" / "Enums.bf");
		auto actor = Read(samples / "Actor" / "EnumFields.bf");
		auto& cases = schema.members.at(4890).metadata;
		cases.emplace("456", "Paused");
		const Source* sources[]{&actor, &schema};
		constexpr FunctionId event{5000, 5001};
		constexpr Id member = 5090, state_type = 4890;
		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		for (int i = 0; i < 2; ++i)
		{
			const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Enum field actor"));
			Require(entity != wi::ecs::INVALID_ENTITY, "create enum field actor");
			auto& component = scene.actor_scripts.Create(entity);
			component.asset = event.asset;
			component.update = event.graph;
			if (i == 1)
				Require(component.InitializeEnum(member, state_type, 456), "configure scene override");
		}
		const auto field = [&](std::size_t actor, Id expected) {
			Id value = 0;
			return scene.actor_scripts[actor].ReadEnum(member, state_type, value) && value == expected;
		};
		DebugSession session(toolchain, {});
		ScriptWorld world(scene, registry);
		Require(session.ManualCompile(sources) && world.Start(session.Lifecycle()) && field(0, 123) && field(1, 456),
			"initialize enum default and preserve the saved override");
		Require(session.Target(event) == TargetKind::Bytecode && world.Update(0) && field(0, UINT64_MAX) && field(1, 456),
			"bytecode reads and writes typed enum fields");
		WaitForPatch(session, &world);
		Require(session.Target(event) == TargetKind::Native && scene.actor_scripts[0].WriteEnum(member, state_type, 123) &&
			world.Update(0) && field(0, UINT64_MAX) && field(1, 456), "native patch reads and writes typed enum fields");

		session.SetBreakpoint(event, 5014, true);
		Require(session.UpdateWorld(world, 0) && session.Paused(), "pause to inspect the stored enum");
		const auto watch = session.InspectWatch(DebugActorWatch{DebugActorWatch::Kind::ScriptField, member}, &world);
		Require(watch && watch->type == EnumType(state_type) && DecodeU64(watch->value) == UINT64_MAX,
			"actor watch retains the enum type and complete case ID");
		session.SetBreakpoint(event, 5014, false);
		Require(session.UpdateWorld(world, 0, DebugResume::Continue) && !session.Paused(), "resume enum actor updates");

		cases.emplace("789", "Sleeping");
		cases.at("456") = "Waiting";
		actor.members.at(member).default_value = "789";
		Require(session.ManualCompile(sources, &world) && field(0, UINT64_MAX) && field(1, 456),
			"case-set and default changes preserve valid saved values");
		WaitForPatch(session, &world);
		cases.erase("456");
		actor.members.emplace(5091, Member{MemberKind::Variable, "enabled", "bool", "true", {}});
		Require(!session.ManualCompile(sources, &world) && !session.Running() &&
			session.Diagnostic().message.find("stored enum") != std::string::npos &&
			field(0, UINT64_MAX) && field(1, 456) &&
			scene.actor_scripts[0].variables.size() == 1 && scene.actor_scripts[1].variables.size() == 1,
			"removed live case stops reload and rolls back every actor");
		world.Stop();
	}

	void CheckStringFields(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry)
	{
		auto source = Read(samples / "Actor" / "StringFields.bf");
		const Source* input[]{&source};
		constexpr FunctionId event{4600, 4601};
		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto actor = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "String field actor"));
		Require(actor != wi::ecs::INVALID_ENTITY, "create string field actor");
		auto& component = scene.actor_scripts.Create(actor);
		component.asset = event.asset;
		component.update = event.graph;
		DebugSession session(toolchain, {});
		ScriptWorld world(scene, registry);
		const auto field = [&](Id id, std::string_view expected) {
			std::string_view current;
			return component.ReadString(id, current) && current == expected;
		};
		Require(session.ManualCompile(input) && world.Start(session.Lifecycle()) && field(4690, "Café"),
			"initialize persistent string default");
		Require(session.Target(event) == TargetKind::Bytecode && world.Update(0) && field(4690, "Café λ"),
			"VM copies updated bytes back to the scene");
		WaitForPatch(session, &world);
		Require(session.Target(event) == TargetKind::Native && world.Update(0) && field(4690, "Café λ λ"),
			"native patch reads the prior invocation's scene-owned bytes");

		session.SetBreakpoint(event, 4614, true);
		Require(session.UpdateWorld(world, 0) && session.Paused(), "pause before writing the string field");
		const auto watch = session.InspectWatch(DebugActorWatch{DebugActorWatch::Kind::ScriptField, 4690}, &world);
		Require(watch && watch->type == ValueType::String && watch->text == "Café λ λ",
			"actor watch returns owned text independently of the paused frame domain");
		Require(session.UpdateWorld(world, 0, DebugResume::Continue) && field(4690, "Café λ λ λ") &&
			watch->text == "Café λ λ", "resuming updates the field and preserves the previously sampled watch");
		session.SetBreakpoint(event, 4614, false);

		source.members.at(4690).default_value = "new default";
		source.members.emplace(4692, Member{MemberKind::Variable, "extra", "string", "", {}});
		Require(session.ManualCompile(input, &world) && field(4690, "Café λ λ λ") && field(4692, ""),
			"metadata reload preserves existing bytes and initializes an empty string field");
		Require(component.WriteString(4692, "saved extra"), "write a reloaded string field");
		source.members.erase(4692);
		Require(session.ManualCompile(input, &world) && component.variables.size() == 2 && field(4690, "Café λ λ λ"),
			"removing a string field keeps the remaining fields");
		source.members.at(4691).type = "string";
		source.members.at(4691).default_value = "enabled";
		uint64_t enabled = 0;
		Require(!session.ManualCompile(input, &world) && !session.Running() && field(4690, "Café λ λ λ") &&
			component.ReadVariable(4691, ActorScriptComponent::VariableType::Bool, enabled) && enabled == 1,
			"reject a string type change and preserve every stored value");
		world.Stop();
	}

	void CheckUnsignedDebug(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry)
	{
		const auto values = Read(samples / "Unsigned" / "Values.bf");
		const auto counter = Read(samples / "Unsigned" / "Counter.bf");
		const auto conversions = Read(samples / "Unsigned" / "Conversions.bf");
		const Source* input[]{&values, &counter, &conversions};
		DebugSession session(toolchain, {});
		Require(session.ManualCompile(input), "compile unsigned Debug fixture");
		constexpr FunctionId call{700, 840};
		const std::array arguments{EncodeU32(4294967294u), EncodeU32(1)};
		const auto check = [&](TargetKind backend) {
			const auto result = session.RunLifecycle(call, arguments, {});
			Require(session.Target(call) == backend && result.fault == Fault::None &&
				DecodeU32(result.value) == 4294967295u, "Debug dispatch preserves unsigned payloads");
			constexpr FunctionId conversion{1000, 1101};
			const std::array positive{EncodeF32(42.75f)};
			const std::array negative{EncodeF32(-1.75f)};
			const auto cast = session.RunLifecycle(conversion, positive, {});
			const auto invalid = session.RunLifecycle(conversion, negative, {});
			Require(session.Target(conversion) == backend && cast.fault == Fault::None && DecodeU32(cast.value) == 42,
				"Debug numeric conversion truncates in both backends");
			Require(invalid.fault == Fault::Arithmetic && invalid.location == SourceLocation{conversion, 1105, 1107},
				"Debug numeric conversion faults at its output pin in both backends");
		};
		check(TargetKind::Bytecode);
		WaitForPatch(session);
		check(TargetKind::Native);

		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Unsigned actor"));
		Require(entity != wi::ecs::INVALID_ENTITY, "create unsigned actor");
		auto& attachment = scene.actor_scripts.Create(entity);
		attachment.asset = 900;
		attachment.update = 901;
		ScriptWorld world(scene, registry);
		Require(world.Start(session.Lifecycle()), "initialize the compiled unsigned property");
		const auto condition = ParseBreakpointCondition("local0:u32=0");
		Require(condition && condition->type == ValueType::U32, "parse an unsigned breakpoint condition");
		session.SetBreakpoint({900, 901}, 907, true, condition);
		Require(session.UpdateWorld(world, 0) && session.Paused(), "arm an unsigned condition on the update");
		Require(session.UpdateWorld(world, 0, DebugResume::StepNode) && session.Paused(), "step through unsigned member read");
		const auto watch = session.InspectWatch(DebugFrameWatch{0, {DebugSlot::Kind::Local, 0}});
		Require(watch && watch->type == ValueType::U32 && DecodeU32(watch->value) == 4294967295u,
			"watch reads the full unsigned value");
		Require(session.UpdateWorld(world, 0, DebugResume::Continue) && !session.Paused(), "complete unsigned member update");
		uint64_t persisted = 0;
		Require(attachment.ReadVariable(950, ActorScriptComponent::VariableType::U32, persisted) &&
			persisted == 4294967295u, "unsigned member access preserves all 32 bits");
	}

	void CheckDoubleDebug(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry)
	{
		const auto values = Read(samples / "Double" / "Values.bf");
		const auto counter = Read(samples / "Double" / "Counter.bf");
		const Source* input[]{&values, &counter};
		DebugSession session(toolchain, {});
		Require(session.ManualCompile(input), "compile binary64 Debug graphs");
		constexpr FunctionId id{1700, 1780};
		const std::array arguments{EncodeF64(1.0000000000000002)};
		const auto check = [&](TargetKind target) {
			const auto result = session.RunLifecycle(id, arguments, {});
			Require(session.Target(id) == target && result.fault == Fault::None &&
				result.value == EncodeF64(2.0000000000000004), "Debug call preserves the binary64 payload");
		};
		check(TargetKind::Bytecode);
		WaitForPatch(session);
		check(TargetKind::Native);

		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Binary64 actor"));
		Require(entity != wi::ecs::INVALID_ENTITY, "create binary64 actor");
		auto& attachment = scene.actor_scripts.Create(entity);
		attachment.asset = 1800;
		attachment.update = 1801;
		ScriptWorld world(scene, registry);
		Require(world.Start(session.Lifecycle()), "initialize the binary64 field");
		const auto condition = ParseBreakpointCondition("local0:f64=-0");
		Require(condition && condition->type == ValueType::F64, "parse signed zero in a binary64 condition");
		session.SetBreakpoint({1800, 1801}, 1807, true, condition);
		Require(session.UpdateWorld(world, 0) && session.Paused(), "numeric floating equality matches signed zero");
		Require(session.UpdateWorld(world, 0, DebugResume::StepNode) && session.Paused(), "step over binary64 member read");
		const auto watch = session.InspectWatch(DebugFrameWatch{0, {DebugSlot::Kind::Local, 0}});
		Require(watch && watch->type == ValueType::F64 && watch->value == arguments.front(),
			"watch preserves the least-significant bits");
		Require(session.UpdateWorld(world, 0, DebugResume::Continue) && !session.Paused(), "continue binary64 actor update");
	}

	void CheckWideIntegerDebug(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry)
	{
		const auto values = Read(samples / "WideInteger" / "Values.bf");
		const auto counter = Read(samples / "WideInteger" / "Counter.bf");
		const auto widen = Read(samples / "WideInteger" / "Widen.bf");
		const auto recover = Read(samples / "ControlFlow" / "Recover.bf");
		const auto bits = Read(samples / "WideInteger" / "Bits.bf");
		const auto predicates = Read(samples / "ControlFlow" / "Predicates.bf");
		const auto arithmetic = Read(samples / "WideInteger" / "Arithmetic.bf");
		const Source* input[]{&values, &counter, &widen, &recover, &bits, &predicates, &arithmetic};
		DebugSession session(toolchain, {});
		Require(session.ManualCompile(input), "compile wide integers for Debug");
		constexpr FunctionId id{2000, 2321};
		const std::array arguments{EncodeU64(UINT64_MAX - 1), EncodeU64(1)};
		const auto check = [&](TargetKind target) {
			const auto result = session.RunLifecycle(id, arguments, {});
			Require(session.Target(id) == target && result.fault == Fault::None &&
				DecodeU64(result.value) == UINT64_MAX, "Debug retains all unsigned bits");
			constexpr FunctionId widening{3000, 3141};
			const auto converted = session.RunLifecycle(widening, {}, {});
			Require(session.Target(widening) == target && converted.fault == Fault::None &&
				converted.value == UINT32_MAX, "Debug preserves both widened call operands");
			constexpr FunctionId fallback{3300, 3301};
			const std::array outside{EncodeF64(1e20)};
			const auto recovered = session.RunLifecycle(fallback, outside, {});
			Require(session.Target(fallback) == target && recovered.fault == Fault::None &&
				recovered.value == -17 && recovered.location.node == 3316, "Debug takes the recoverable failure path");
			constexpr FunctionId shift{3400, 3441};
			const std::array shift_args{Scalar(INT64_MIN), Scalar(63)};
			const std::array invalid_shift{Scalar(INT64_MIN), Scalar(64)};
			const auto shifted = session.RunLifecycle(shift, shift_args, {});
			const auto shift_fault = session.RunLifecycle(shift, invalid_shift, {});
			Require(session.Target(shift) == target && shifted.fault == Fault::None && shifted.value == -1 &&
				shift_fault.fault == Fault::Arithmetic && shift_fault.location == SourceLocation{shift, 3446, 3449},
				"Debug shifts agree before and after native activation");
			constexpr FunctionId predicate{3700, 3921};
			const std::array<Scalar, 2> predicate_args{true, 2};
			const std::array<Scalar, 2> invalid_predicate{false, 0};
			const auto passed = session.RunLifecycle(predicate, predicate_args, {});
			const auto eager_fault = session.RunLifecycle(predicate, invalid_predicate, {});
			Require(session.Target(predicate) == target && passed.fault == Fault::None && passed.value == 1 &&
				eager_fault.fault == Fault::Arithmetic && eager_fault.location == SourceLocation{predicate, 3926, 3929},
				"Debug Boolean evaluation agrees before and after native activation");
			constexpr FunctionId remainder{4000, 4021};
			const std::array remainder_args{Scalar{INT64_MIN}, Scalar{-1}};
			const auto remainder_result = session.RunLifecycle(remainder, remainder_args, {});
			Require(session.Target(remainder) == target && remainder_result.fault == Fault::None && remainder_result.value == 0,
				"Debug preserves representable remainder at the quotient overflow boundary");
			constexpr FunctionId negate{4000, 4101};
			const std::array negate_input{Scalar{INT64_MIN}};
			const auto overflow = session.RunLifecycle(negate, negate_input, {});
			Require(session.Target(negate) == target && overflow.fault == Fault::Arithmetic &&
				overflow.location == SourceLocation{negate, 4105, 4107}, "Debug maps signed negation overflow");
		};
		check(TargetKind::Bytecode);
		WaitForPatch(session);
		check(TargetKind::Native);

		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Wide integer actor"));
		Require(entity != wi::ecs::INVALID_ENTITY, "create wide integer actor");
		auto& attachment = scene.actor_scripts.Create(entity);
		attachment.asset = 2600;
		attachment.update = 2601;
		ScriptWorld world(scene, registry);
		Require(world.Start(session.Lifecycle()), "initialize full-width integer fields");
		const auto condition = ParseBreakpointCondition("local0:u64=18446744073709551615");
		Require(condition && DecodeU64(condition->equals) == UINT64_MAX, "parse full-width condition");
		session.SetBreakpoint({2600, 2601}, 2610, true, condition);
		Require(session.UpdateWorld(world, 0) && session.Paused(), "pause at the full-width condition");
		const auto watch = session.InspectWatch(DebugFrameWatch{0, {DebugSlot::Kind::Local, 0}});
		Require(watch && watch->type == ValueType::U64 && DecodeU64(watch->value) == UINT64_MAX,
			"watch retains all unsigned bits");
		Require(session.UpdateWorld(world, 0, DebugResume::Continue) && !session.Paused(), "continue wide integer update");
	}

	void CheckScalarConversions(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry, const BindingSignatures& bindings)
	{
		using Type = ActorScriptComponent::VariableType;
		constexpr Id member = 351;
		const auto bits = [](auto value) { return std::bit_cast<uint32_t>(value); };
		struct Conversion
		{
			Type source, destination;
			uint64_t input;
			uint64_t expected;
			bool accepted;
		};
		const Conversion cases[]{
			{Type::I32, Type::F32, bits(int32_t(-16777216)), bits(-16777216.0f), true},
			{Type::I32, Type::F32, bits(std::numeric_limits<int32_t>::min()), bits(-2147483648.0f), true},
			{Type::I32, Type::F32, bits(int32_t(16777217)), 0, false},
			{Type::I32, Type::F32, bits(std::numeric_limits<int32_t>::max()), 0, false},
			{Type::F32, Type::I32, bits(2147483520.0f), bits(int32_t(2147483520)), true},
			{Type::F32, Type::I32, bits(-2147483648.0f), bits(std::numeric_limits<int32_t>::min()), true},
			{Type::F32, Type::I32, bits(0.0f), 0, true},
			{Type::F32, Type::I32, bits(-0.0f), 0, false},
			{Type::F32, Type::I32, bits(0.5f), 0, false},
			{Type::F32, Type::I32, bits(2147483648.0f), 0, false},
			{Type::F32, Type::I32, bits(-2147483904.0f), 0, false},
			{Type::F32, Type::I32, bits(std::numeric_limits<float>::infinity()), 0, false},
			{Type::F32, Type::I32, bits(std::numeric_limits<float>::quiet_NaN()), 0, false},
			{Type::I32, Type::U32, bits(int32_t(2147483647)), 2147483647u, true},
			{Type::I32, Type::U32, bits(int32_t(-1)), 0, false},
			{Type::U32, Type::I32, 2147483647u, bits(int32_t(2147483647)), true},
			{Type::U32, Type::I32, 2147483648u, 0, false},
			{Type::U32, Type::F32, 2147483648u, bits(2147483648.0f), true},
			{Type::U32, Type::F32, 4294967295u, 0, false},
			{Type::F32, Type::U32, bits(4294967040.0f), 4294967040u, true},
			{Type::F32, Type::U32, bits(4294967296.0f), 0, false},
			{Type::F32, Type::U32, bits(-0.0f), 0, false},
			{Type::F32, Type::F64, bits(-0.0f), std::bit_cast<uint64_t>(-0.0), true},
			{Type::F64, Type::F32, std::bit_cast<uint64_t>(-0.0), bits(-0.0f), true},
			{Type::F64, Type::F32, std::bit_cast<uint64_t>(1.0000000000000002), 0, false},
			{Type::U32, Type::F64, 4294967295u, std::bit_cast<uint64_t>(4294967295.0), true},
			{Type::F64, Type::U32, std::bit_cast<uint64_t>(4294967295.0), 4294967295u, true},
			{Type::F64, Type::I32, std::bit_cast<uint64_t>(-0.0), 0, false},
			{Type::I64, Type::F64, DecodeU64(INT64_MIN), std::bit_cast<uint64_t>(-0x1p63), true},
			{Type::I64, Type::F64, DecodeU64(INT64_MAX), 0, false},
			{Type::U64, Type::F64, UINT64_MAX, 0, false},
			{Type::U64, Type::I64, INT64_MAX, INT64_MAX, true},
			{Type::U64, Type::I64, UINT64_MAX, 0, false},
			{Type::F64, Type::U64, std::bit_cast<uint64_t>(0x1p64), 0, false},
			{Type::F64, Type::U64, std::bit_cast<uint64_t>(0x1p64 - 2048), UINT64_MAX - 2047, true},
		};
		for (const auto& example : cases)
		{
			const auto name = [](Type type) {
				if (type == Type::I64) return "i64";
				if (type == Type::U64) return "u64";
				return type == Type::I32 ? "i32" : type == Type::U32 ? "u32" : type == Type::F64 ? "f64" : "f32";
			};
			const uint64_t safe = example.source == Type::F64 ? std::bit_cast<uint64_t>(5.0) :
				example.source == Type::F32 ? bits(5.0f) : 5u;
			auto source = Read(samples / "Actor" / "Boost.bf");
			source.members.emplace(member, Member{MemberKind::Variable, "value",
				name(example.source), "0", {}});
			const Source* input[]{&source};
			DebugSession session(toolchain, bindings, DebugMode::Interpreted);
			Require(session.ManualCompile(input), "compile scalar conversion fixture");
			wi::scene::Scene scene;
			ObjectRuntime setup(scene, registry);
			for (const auto payload : {safe, example.input})
			{
				const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Numeric actor"));
				Require(entity != wi::ecs::INVALID_ENTITY, "create scalar conversion actor");
				auto& attachment = scene.actor_scripts.Create(entity);
				attachment.asset = boost.asset;
				attachment.update = boost.graph;
				Require(attachment.InitializeVariable(member, example.source, payload), "store conversion input");
			}
			ScriptWorld world(scene, registry);
			Require(world.Start(session.Lifecycle()), "start scalar conversion fixture");
			source.members.at(member).type = name(example.destination);
			source.members.at(member).default_value = "42";
			const bool accepted = session.ManualCompile(input, &world);
			Require(accepted == example.accepted, "scalar conversion decision differs");
			uint64_t payload = 0;
			if (accepted)
			{
				Require(scene.actor_scripts[1].ReadVariable(member, example.destination, payload) && payload == example.expected,
					"conversion preserves the numeric value instead of using the new default");
			}
			else
			{
				Require(!session.Running() &&
					session.Diagnostic().message.find("no lossless conversion") != std::string::npos &&
					scene.actor_scripts[0].ReadVariable(member, example.source, payload) && payload == safe &&
					scene.actor_scripts[1].ReadVariable(member, example.source, payload) && payload == example.input,
					"failed conversion leaves both actors in their original storage");
			}
		}
	}

	void CheckNativeOnlyMigration(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry, const BindingSignatures& bindings)
	{
		auto source = Read(samples / "Actor" / "Boost.bf");
		const Source* input[]{&source};
		source.members.emplace(351, Member{MemberKind::Variable, "counter", "i32", "12", {}});
		DebugSession session(toolchain, bindings, DebugMode::NativeOnly);
		Require(session.ManualCompile(input), "compile native-only migration fixture");
		WaitForPatch(session);

		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto entity = setup.Resolve(setup.CreateActor(ACTOR_COMPONENT_TYPE, "Native migration actor"));
		Require(entity != wi::ecs::INVALID_ENTITY, "create native migration actor");
		auto& attachment = scene.actor_scripts.Create(entity);
		attachment.asset = boost.asset;
		attachment.update = boost.graph;
		ScriptWorld world(scene, registry);
		Require(world.Start(session.Lifecycle()), "start native-only world");
		const auto field = [&](Id id, float expected)
		{
			uint64_t value = 0;
			return attachment.ReadVariable(id, ActorScriptComponent::VariableType::F32, value) &&
				std::bit_cast<float>(static_cast<uint32_t>(value)) == expected;
		};

		auto& tick = source.graphs.at(boost.graph);
		tick.nodes.at(410).metadata.at("member") = "351";
		tick.nodes.at(420).metadata.at("member") = "352";
		source.members.emplace(352, Member{MemberKind::Variable, "bonus", "f32", "2.0", {}});
		source.members.at(351).type = "f32";
		source.members.at(351).default_value = "42";
		Require(session.ManualCompile(input, &world) && session.WaitingForNative() &&
			session.Target(boost) == TargetKind::Native && world.Update(1.0f / 60.0f) &&
			attachment.variables.size() == 2 && field(350, 1.5f),
			"pending native body keeps running with the published schema");
		source.members.at(352).default_value = "3.5";
		Require(session.ManualCompile(input, &world) && session.WaitingForNative() &&
			attachment.variables.size() == 2, "pending generation retains newer schema-only edits");
		WaitForPatch(session, &world);
		Require(session.Running() && session.Target(boost) == TargetKind::Native &&
			field(350, 1.5f) && field(351, 12.0f) && field(352, 3.5f) && world.Update(1.0f / 60.0f) &&
			field(352, 12.0f), "new native code and scalar schema activate together");

		tick.nodes.at(410).metadata.at("member") = "350";
		source.members.at(351).type = "bool";
		source.members.at(351).default_value = "true";
		source.members.erase(352);
		tick.nodes.at(420).metadata.at("member") = "350";
		Require(session.ManualCompile(input, &world) && session.WaitingForNative() && field(352, 12.0f),
			"pending incompatible edit has no world side effects");
		WaitForPatch(session, &world);
		Require(!session.Running() && session.Target(boost) == TargetKind::Missing &&
			session.Diagnostic().message.find("incompatible script field type change") != std::string::npos &&
			field(350, 1.5f) && field(352, 12.0f) &&
			field(351, 12.0f),
			"native publication rejects unsafe migration and preserves the complete old storage");
	}

	void CheckInFlight(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const BindingSignatures& bindings)
	{
		auto source = Read(samples / "Actor" / "Boost.bf");
		auto& fixture = source.graphs.at(boost.graph);
		fixture.kind = GraphKind::Function;
		auto& return_pins = fixture.nodes.at(307).pins;
		return_pins[309] = {PinKind::DataIn, "value", "i32", "12", {}};
		const Source* input[]{&source};
		DebugSession session(toolchain, bindings);
		Require(session.ManualCompile(input), "compile in-flight fixture");
		WaitForPatch(session);
		Require(session.Target(boost) == TargetKind::Native, "in-flight fixture native");

		struct Gate
		{
			std::promise<void> entered;
			std::shared_future<void> released;
			bool notified = false;
		};
		std::promise<void> release;
		Gate gate{{}, release.get_future().share(), false};
		NativeHost host{&gate, [](void* context, BindingId, std::span<const Scalar>, Scalar&) noexcept
		{
			auto& gate = *static_cast<Gate*>(context);
			if (!gate.notified)
			{
				gate.notified = true;
				gate.entered.set_value();
			}
			gate.released.wait();
			return true;
		}};
		auto entered = gate.entered.get_future();
		RunResult result;
		std::jthread invocation([&] { result = session.RunLifecycle(boost, {}, host); });
		try
		{
			using namespace std::chrono_literals;
			Require(entered.wait_for(5s) == std::future_status::ready, "native entry did not reach the host gate");
			return_pins.at(309).default_value = "22";
			Require(session.ManualCompile(input), "compile replacement while old frame executes");
			WaitForPatch(session);
			Require(session.Target(boost) == TargetKind::Native, "replacement native target");
			session.Stop();
		}
		catch (...)
		{
			release.set_value();
			throw;
		}
		release.set_value();
		invocation.join();
		Require(result.fault == Fault::None && result.value == 12, "old frame retained its old native module");
	}

	void CheckModes(const std::filesystem::path& samples, NativePatch::Toolchain toolchain)
	{
		auto source = Read(samples / "Source" / "Answer.bf");
		const Source* input[]{&source};

		DebugSession only_native(toolchain, {}, DebugMode::NativeOnly);
		Require(only_native.ManualCompile(input) && only_native.Target(answer) == TargetKind::Missing,
			"native-only mode waits for its first patch");
		WaitForPatch(only_native);
		Require(only_native.Target(answer) == TargetKind::Native, "native-only activation");
		CheckValue(only_native, answer, 42);

		toolchain.compiler = "/usr/bin/false";
		DebugSession only_vm(toolchain, {}, DebugMode::Interpreted);
		Require(only_vm.ManualCompile(input) && !only_vm.WaitingForNative() &&
			only_vm.Target(answer) == TargetKind::Bytecode, "interpreted mode skips native compiler");
		CheckValue(only_vm, answer, 42);

		DebugSession native_failure(toolchain, {});
		Require(native_failure.ManualCompile(input), "bytecode compiles prior to native failure");
		CheckValue(native_failure, answer, 42);
		WaitForPatch(native_failure);
		Require(!native_failure.Running() && native_failure.Target(answer) == TargetKind::Missing &&
			native_failure.Diagnostic().message.starts_with("native compilation failed"), "native failure stops play");
	}

	void CheckF32Hybrid(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain)
	{
		auto source = Read(samples / "Source" / "FloatingPoint.bf");
		const Source* input[]{&source};
		constexpr FunctionId scale{500, 540};
		constexpr FunctionId call_scale{500, 580};
		DebugSession session(toolchain, {}, DebugMode::Hybrid);
		Require(session.ManualCompile(input) && session.Target(scale) == TargetKind::Bytecode &&
			session.Target(call_scale) == TargetKind::Bytecode,
			"f32 bytecode activates before native compilation");
		const std::array<Scalar, 1> arguments{EncodeF32(1.25f)};
		const auto interpreted = session.RunLifecycle(scale, arguments);
		Require(interpreted.fault == Fault::None && DecodeF32(interpreted.value) == 2.5f,
			"f32 patch ABI decodes bytecode arguments and result");
		const auto called = session.RunLifecycle(call_scale, arguments);
		Require(called.fault == Fault::None && DecodeF32(called.value) == 2.5f,
			"f32 calls and locals cross the bytecode patch ABI");
		WaitForPatch(session);
		Require(session.Target(scale) == TargetKind::Native, "f32 native patch activates");
		const auto native = session.RunLifecycle(scale, arguments);
		Require(native.fault == Fault::None && DecodeF32(native.value) == 2.5f,
			"f32 patch ABI decodes native arguments and result");
		const auto native_call = session.RunLifecycle(call_scale, arguments);
		Require(native_call.fault == Fault::None && DecodeF32(native_call.value) == 2.5f,
			"f32 function calls pass through a native typed local");

		source.graphs.at(scale.graph).nodes.at(544).pins.at(548).default_value = "3.0";
		Require(session.ManualCompile(input) && session.Target(scale) == TargetKind::Bytecode,
			"f32 edit immediately activates as bytecode");
		const auto edited = session.RunLifecycle(scale, arguments);
		Require(edited.fault == Fault::None && DecodeF32(edited.value) == 3.75f,
			"f32 edit changes the result before native compilation");
		const auto edited_call = session.RunLifecycle(call_scale, arguments);
		Require(edited_call.fault == Fault::None && DecodeF32(edited_call.value) == 3.75f,
			"f32 callers observe the edited bytecode target");
		WaitForPatch(session);
		Require(session.Target(scale) == TargetKind::Native, "edited f32 native patch activates");
		const auto replaced = session.RunLifecycle(scale, arguments);
		Require(replaced.fault == Fault::None && DecodeF32(replaced.value) == 3.75f,
			"edited f32 result remains consistent after native activation");
		const auto replaced_call = session.RunLifecycle(call_scale, arguments);
		Require(replaced_call.fault == Fault::None && DecodeF32(replaced_call.value) == 3.75f,
			"f32 callers observe the edited native target");
	}

	void CheckObjectValues(const std::filesystem::path& samples, const NativePatch::Toolchain& toolchain,
		const TypeRegistry& registry, const BindingSignatures& bindings)
	{
		auto source = Read(samples / "Actor" / "ObjectReferences.bf");
		const Source* input[]{&source};
		DebugSession session(toolchain, bindings, DebugMode::Hybrid);
		if (!session.ManualCompile(input))
			throw std::runtime_error("compile hybrid object fixture: " + session.Diagnostic().message);

		wi::scene::Scene scene;
		ObjectRuntime runtime(scene, registry);
		const auto actor = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Object value owner");
		const auto target = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Object value target");
		const auto entity = runtime.Resolve(actor);
		Require(actor && target && entity != wi::ecs::INVALID_ENTITY, "create object value actors");
		auto& attachment = scene.actor_scripts.Create(entity);
		attachment.asset = source.id;
		Require(attachment.InitializeObject(391, wi::ecs::INVALID_ENTITY), "initialize object field");
		ActorBinding binding{runtime, actor, registry, &attachment, source.id};
		binding.objects = MakeObjectAccess(runtime);
		const auto target_entity = runtime.Resolve(target);
		const auto target_value = EncodeU64(runtime.ObjectValue(target));
		const std::array<Scalar, 1> argument{target_value};
		const FunctionId read{source.id, 680}, write{source.id, 690};
		const auto run = [&](DebugSession& debug)
		{
			const auto stored = debug.RunLifecycle(write, argument, binding.Host());
			const auto loaded = debug.RunLifecycle(read, {}, binding.Host());
			uint64_t value = wi::ecs::INVALID_ENTITY;
			return stored.fault == Fault::None && loaded.fault == Fault::None && loaded.value == target_value &&
				attachment.ReadObject(391, value) && value == target_entity;
		};
		Require(target_value != 0 && target_entity != wi::ecs::INVALID_ENTITY && session.Target(read) == TargetKind::Bytecode &&
			run(session), "object values cross the interpreted debug call path");
		StrongObjectStorage strong_values(runtime);
		binding.strong_objects = strong_values.Access();
		auto managed_target = runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Debug strong script target");
		const auto managed_handle = managed_target.Handle();
		const auto managed_value = EncodeU64(runtime.ObjectValue(managed_handle));
		const std::array<Scalar, 1> managed_argument{managed_value};
		const FunctionId retain{source.id, 730}, weaken{source.id, 740};
		const auto run_strong = [&](DebugSession& debug)
		{
			const auto strong = debug.RunLifecycle(retain, managed_argument, binding.Host());
			Scalar weak = 0;
			const std::array<Scalar, 1> strong_argument{strong.value};
			const auto weakened = debug.RunLifecycle(weaken, strong_argument, binding.Host());
			return strong.fault == Fault::None && strong_values.Access().Valid(strong.value) &&
				strong_values.Access().ToObject(strong.value, weak) && weak == managed_value &&
				weakened.fault == Fault::None && weakened.value == managed_value;
		};
		Require(session.Target(retain) == TargetKind::Bytecode && run_strong(session),
			"managed strong values round-trip through the interpreted debug call path");
		WaitForPatch(session);
		Require(session.Target(read) == TargetKind::Native && run(session),
			"object values cross the v9 native patch host");
		Require(session.Target(retain) == TargetKind::Native && run_strong(session),
			"managed strong values round-trip through the native patch host");
		managed_target.Reset();
		Require(runtime.CollectManagedActors() == 0,
			"debug invocation storage roots a managed actor after its external owner releases it");
		strong_values.Reset();
		Require(runtime.CollectManagedActors() == 1 && runtime.Resolve(managed_handle) == wi::ecs::INVALID_ENTITY,
			"releasing debug invocation storage allows managed actor collection");
		binding.strong_objects = {};

		const std::array<Scalar, 1> null_argument{0};
		const auto null_write = session.RunLifecycle(write, null_argument, binding.Host());
		uint64_t stored = target_entity;
		Require(null_write.fault == Fault::None && session.RunLifecycle(read, {}, binding.Host()).value == 0 &&
			attachment.ReadObject(391, stored) && stored == wi::ecs::INVALID_ENTITY,
			"debug patch preserves nullable object values");
		Require(runtime.DestroyActor(target), "destroy object value target");
		const auto stale_write = session.RunLifecycle(write, argument, binding.Host());
		Require(stale_write.fault == Fault::InvalidArguments &&
			attachment.ReadObject(391, stored) && stored == wi::ecs::INVALID_ENTITY,
			"debug patch rejects a stale object token before changing the field");

		wi::scene::Scene inspect_scene;
		const auto owner_entity = inspect_scene.Entity_CreateTransform("Object inspection owner");
		const auto inspect_target = inspect_scene.Entity_CreateTransform("Object inspection target");
		inspect_scene.gameplay_actors.Create(owner_entity).type_id = ACTOR_COMPONENT_TYPE;
		inspect_scene.gameplay_actors.Create(inspect_target).type_id = ACTOR_COMPONENT_TYPE;
		auto& inspect_attachment = inspect_scene.actor_scripts.Create(owner_entity);
		inspect_attachment.asset = source.id;
		inspect_attachment.update = 720;
		Require(inspect_attachment.InitializeObject(391, inspect_target), "initialize inspectable object reference");
		Require(inspect_attachment.InitializeStrongObject(392, inspect_target), "initialize inspectable strong actor field");
		Require(inspect_attachment.InitializeStruct(393, 5394,
			{{1, wi::gameplay::ActorScriptComponent::VariableType::StrongObject,
				static_cast<uint64_t>(inspect_target)}}), "initialize inspectable nested strong actor field");
		ScriptWorld inspect_world(inspect_scene, registry);
		Require(inspect_world.Start(session.Lifecycle()), "start object inspection world");
		session.SetBreakpoint({source.id, 720}, 7203, true);
		Require(session.UpdateWorld(inspect_world, 1.0f / 60) && session.Paused(), "pause for object inspection");
		const auto object_value = session.InspectWatch(
			DebugActorWatch{DebugActorWatch::Kind::ScriptField, 391}, &inspect_world);
		const auto object = object_value && object_value->type == ValueType::Object ?
			session.InspectObject(inspect_world, object_value->value) : std::nullopt;
		Require(object && object->entity == inspect_target && object->name == "Object inspection target" &&
			object->native_type == "bitforge.gameplay.ActorComponent" && object->properties.size() == 7 &&
			object_value->text && object_value->text->find("Object inspection target") != std::string::npos,
			"paused object references inspect the target actor and reflected properties");
		const auto strong_value = session.InspectWatch(
			DebugActorWatch{DebugActorWatch::Kind::ScriptField, 392}, &inspect_world);
		const auto strong_object = strong_value && strong_value->type == ValueType::StrongObject ?
			session.InspectObject(inspect_world, strong_value->type, strong_value->value) : std::nullopt;
		Require(strong_object && strong_object->entity == inspect_target &&
			strong_value->text && strong_value->text->find("Object inspection target") != std::string::npos,
			"paused strong actor field watches retain and inspect their target");
		const auto nested_value = session.InspectWatch(
			DebugActorWatch{DebugActorWatch::Kind::ScriptField, 393}, &inspect_world);
		Require(nested_value && nested_value->type == StructType(5394) && nested_value->fields.size() == 1 &&
			nested_value->fields[0].type == ValueType::StrongObject && nested_value->fields[0].text &&
			nested_value->fields[0].text->find("Object inspection target") != std::string::npos,
			"paused actor inspection resolves a strong actor field nested in a struct");
		Require(inspect_attachment.WriteStrongObject(392, wi::ecs::INVALID_ENTITY),
			"clear the persisted strong field before invalidating its actor");
		inspect_scene.Entity_Remove(inspect_target);
		Require(!session.InspectObject(inspect_world, object_value->value),
			"object inspection rejects a target removed from the scene");
		Require(session.UpdateWorld(inspect_world, 0, DebugResume::Continue) && !session.Paused(),
			"finish the paused object inspection update");
		inspect_world.Stop();

		wi::scene::Scene pause_scene;
		const auto pause_owner = pause_scene.Entity_CreateTransform("Strong pause owner");
		pause_scene.gameplay_actors.Create(pause_owner).type_id = ACTOR_COMPONENT_TYPE;
		auto& pause_attachment = pause_scene.actor_scripts.Create(pause_owner);
		pause_attachment.asset = source.id;
		pause_attachment.update = 750;
		Require(pause_attachment.InitializeObject(391, wi::ecs::INVALID_ENTITY),
			"initialize strong pause owner field");
		ScriptWorld pause_world(pause_scene, registry);
		Require(pause_world.Objects() == nullptr, "play-world runtime is unavailable before start");
		Require(pause_world.Start(session.Lifecycle()), "start strong pause world");
		auto* pause_objects = pause_world.Objects();
		Require(pause_objects != nullptr, "expose the running play world's object runtime to its engine host");
		auto pause_target = pause_objects->CreateManagedActor(ACTOR_COMPONENT_TYPE, "Paused strong target");
		const auto pause_handle = pause_target.Handle();
		const auto pause_entity = pause_objects->Resolve(pause_handle);
		Require(pause_target.IsValid() && pause_entity != wi::ecs::INVALID_ENTITY &&
			pause_attachment.WriteObject(391, pause_entity), "create and attach a managed play-world actor");
		session.SetBreakpoint({source.id, 750}, 7517, true);
		Require(session.UpdateWorld(pause_world, 1.0f / 60) && session.Paused(),
			"pause after the update retains its managed target");
		const auto pause_frame = session.InspectPaused();
		std::optional<Scalar> pause_strong;
		if (pause_frame)
			for (std::size_t index = 0; index < pause_frame->local_slots.size(); ++index)
				if (pause_frame->local_slots[index].type == ValueType::StrongObject)
					pause_strong = pause_frame->locals[index];
		const auto pause_inspection = pause_strong ?
			session.InspectObject(pause_world, ValueType::StrongObject, *pause_strong) : std::nullopt;
		Require(pause_strong && pause_inspection && pause_inspection->entity == pause_entity,
			"paused strong frame values inspect through their retained object domain");
		pause_target.Reset();
		Require(pause_objects->CollectManagedActors() == 0 &&
			session.InspectObject(pause_world, ValueType::StrongObject, *pause_strong).has_value(),
			"paused VM continuation keeps its managed target alive after external release");
		Require(session.UpdateWorld(pause_world, 0, DebugResume::Continue) && !session.Paused() &&
			pause_objects->CollectManagedActors() == 1 &&
			pause_objects->Resolve(pause_handle) == wi::ecs::INVALID_ENTITY,
			"completed paused update releases its strong roots");
		auto teardown_target = pause_objects->CreateManagedActor(ACTOR_COMPONENT_TYPE, "Paused teardown target");
		const auto teardown_handle = teardown_target.Handle();
		const auto teardown_entity = pause_objects->Resolve(teardown_handle);
		Require(teardown_target.IsValid() && teardown_entity != wi::ecs::INVALID_ENTITY &&
			pause_attachment.WriteObject(391, teardown_entity) &&
			session.UpdateWorld(pause_world, 1.0f / 60) && session.Paused(),
			"pause again with a strong managed actor root before direct world stop");
		teardown_target.Reset();
		pause_world.Stop();
		Require(!session.Paused() && pause_world.Objects() == nullptr,
			"world stop discards a suspended strong root before ObjectRuntime destruction");

		wi::scene::Scene authored_scene;
		wi::scene::Scene loaded_scene;
		wi::ecs::Entity authored_nested_target = wi::ecs::INVALID_ENTITY;
		{
			ObjectRuntime setup(authored_scene, registry);
			const auto owner = setup.CreateActor(ACTOR_COMPONENT_TYPE, "Persistent strong field owner");
			auto target = setup.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Persistent strong field target");
			auto nested_target = setup.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Persistent nested strong field target");
			const auto owner_entity = setup.Resolve(owner);
			const auto target_entity = setup.Resolve(target.Handle());
			authored_nested_target = setup.Resolve(nested_target.Handle());
			auto& attachment = authored_scene.actor_scripts.Create(owner_entity);
			attachment.asset = source.id;
			attachment.update = 720;
			Require(target.IsValid() && nested_target.IsValid() &&
				attachment.InitializeStrongObject(392, target_entity) &&
				attachment.InitializeStruct(393, 5394, {{1, wi::gameplay::ActorScriptComponent::VariableType::StrongObject,
					static_cast<uint64_t>(authored_nested_target)}}),
				"author a scene-persisted strong actor field");
			wi::Archive archive;
			archive.SetReadModeAndResetPos(false);
			authored_scene.Serialize(archive);
			archive.SetReadModeAndResetPos(true);
			loaded_scene.Serialize(archive);
		}
		wi::ecs::Entity loaded_target = wi::ecs::INVALID_ENTITY;
		std::span<const wi::gameplay::ActorScriptComponent::StructField> loaded_link;
		Require(loaded_scene.actor_scripts.GetCount() == 1 &&
			loaded_scene.actor_scripts[0].ReadStrongObject(392, loaded_target) &&
			loaded_target != wi::ecs::INVALID_ENTITY && loaded_scene.gameplay_actors.GetComponent(loaded_target) &&
			loaded_scene.actor_scripts[0].ReadStruct(393, 5394, loaded_link) && loaded_link.size() == 1 &&
			loaded_link[0].type == wi::gameplay::ActorScriptComponent::VariableType::StrongObject &&
			loaded_link[0].value != wi::ecs::INVALID_ENTITY && loaded_link[0].value != authored_nested_target &&
			loaded_scene.gameplay_actors.GetComponent(loaded_link[0].value),
			"scene serialization restores remapped root-level and nested strong actor identities");
		const auto loaded_nested = loaded_link[0].value;
		ScriptWorld persistent_world(loaded_scene, registry);
		Require(persistent_world.Start(session.Lifecycle()), "start a world with a serialized strong actor field");
		auto* persistent_objects = persistent_world.Objects();
		const auto loaded_handle = persistent_objects->TrackActor(loaded_target);
		Require(loaded_handle && persistent_objects->CollectManagedActors() == 0 &&
			persistent_objects->Resolve(loaded_handle) == loaded_target,
			"a serialized strong field reattaches ownership and roots its target at play startup");
		const auto loaded_nested_handle = persistent_objects->TrackActor(loaded_nested);
		Require(loaded_nested_handle && persistent_objects->CollectManagedActors() == 0 &&
			persistent_objects->Resolve(loaded_nested_handle) == loaded_nested,
			"a serialized nested strong field reattaches and roots its managed target");
		persistent_world.Stop();
		Require(loaded_scene.gameplay_actors.GetComponent(loaded_target) != nullptr,
			"runtime teardown preserves adopted actors still owned by serialized strong fields");
		ScriptWorld reopened_world(loaded_scene, registry);
		Require(reopened_world.Start(session.Lifecycle()), "reattach serialized ownership in a reopened play world");
		auto* reopened_objects = reopened_world.Objects();
		const auto reopened_handle = reopened_objects->TrackActor(loaded_target);
		const auto reopened_nested_handle = reopened_objects->TrackActor(loaded_nested);
		Require(reopened_handle && reopened_objects->CollectManagedActors() == 0 &&
			reopened_objects->Resolve(reopened_handle) == loaded_target && reopened_nested_handle &&
			reopened_objects->Resolve(reopened_nested_handle) == loaded_nested,
			"persistent root and nested strong ownership survive runtime recreation");
		Require(loaded_scene.actor_scripts[0].WriteStrongObject(392, wi::ecs::INVALID_ENTITY) &&
			reopened_world.Update(1.0f / 60.0f) &&
			reopened_objects->Resolve(reopened_handle) == wi::ecs::INVALID_ENTITY &&
			reopened_objects->Resolve(reopened_nested_handle) == loaded_nested,
			"clearing the direct field leaves the nested strong target retained");
		Require(loaded_scene.actor_scripts[0].WriteStruct(393, 5394,
			{{1, wi::gameplay::ActorScriptComponent::VariableType::StrongObject}}) &&
			reopened_world.Update(1.0f / 60.0f) &&
			reopened_objects->Resolve(reopened_nested_handle) == wi::ecs::INVALID_ENTITY,
			"clearing the nested persistent field releases its managed actor at the next safe point");
		reopened_world.Stop();
	}

	void CheckStrongStructMigration(const std::filesystem::path& samples, const TypeRegistry& registry,
		const BindingSignatures& bindings)
	{
		using namespace wi::gameplay;
		auto source = Read(samples / "Actor" / "ObjectReferences.bf");
		const Source* input[]{&source};
		DebugSession session({}, bindings, DebugMode::Interpreted);
		Require(session.ManualCompile(input), "compile the initial nested strong field schema");

		wi::scene::Scene scene;
		ObjectRuntime setup(scene, registry);
		const auto owner = setup.CreateActor(ACTOR_COMPONENT_TYPE, "Nested migration owner");
		const auto target = setup.CreateActor(ACTOR_COMPONENT_TYPE, "Nested migration target");
		const auto owner_entity = setup.Resolve(owner);
		const auto target_entity = setup.Resolve(target);
		Require(owner && target && owner_entity != wi::ecs::INVALID_ENTITY && target_entity != wi::ecs::INVALID_ENTITY,
			"create actors for nested strong field migration");
		auto& component = scene.actor_scripts.Create(owner_entity);
		component.asset = source.id;
		component.update = 720;
		Require(component.InitializeStruct(393, 5394,
			{{1, ActorScriptComponent::VariableType::StrongObject, static_cast<uint64_t>(target_entity)}}),
			"initialize the strong struct value before reload");
		ScriptWorld world(scene, registry);
		Require(world.Start(session.Lifecycle()), "start the initial nested strong field world");
		auto* objects = world.Objects();
		const auto handle = objects->TrackActor(target_entity);
		Require(handle && objects->CollectManagedActors() == 0 && objects->Resolve(handle) == target_entity,
			"the initial struct field roots its target");

		auto& fields = source.members.at(5394).metadata;
		fields.emplace("2", "Optional target:strong_object");
		Require(session.ManualCompile(input, &world), "add a nullable strong field during play");
		std::span<const ActorScriptComponent::StructField> stored;
		Require(component.ReadStruct(393, 5394, stored) && stored.size() == 2 && stored[0].id == 1 &&
			stored[0].value == target_entity && stored[1].id == 2 && stored[1].value == wi::ecs::INVALID_ENTITY &&
			world.Update(0) && objects->Resolve(handle) == target_entity,
			"compatible migration preserves the strong target and defaults the new strong field to null");

		fields.erase("1");
		Require(session.ManualCompile(input, &world) && component.ReadStruct(393, 5394, stored) && stored.size() == 1 &&
			stored[0].id == 2 && stored[0].value == wi::ecs::INVALID_ENTITY && world.Update(0) &&
			objects->Resolve(handle) == wi::ecs::INVALID_ENTITY,
			"removing the last strong field releases its target at the next play-world safe point");
		world.Stop();
	}
}

int main(int argc, char** argv)
{
	try
	{
		if (argc == 7 && std::string_view(argv[1]) == "--cache-fill")
		{
			struct JobScope
			{
				JobScope() { wi::jobsystem::Initialize(2); }
				~JobScope() { wi::jobsystem::ShutDown(); }
			} jobs;
			NativePatch::Toolchain toolchain{argv[3], argv[4], argv[5], argv[6]};
			auto source = Read(std::filesystem::path(argv[2]) / "Source" / "Answer.bf");
			source.id = 990002;
			const Source* assets[]{&source};
			DebugSession session(toolchain, {});
			Require(session.ManualCompile(assets), "compile native object in the cache writer process");
			WaitForPatch(session);
			Require(session.Target({source.id, answer.graph}) == TargetKind::Native &&
				!session.LastNativeBuildReusedObject(), "the first process writes a cold object cache entry");
			return 0;
		}
		test_executable = std::filesystem::absolute(argv[0]);
		Require(argc == 5, "expected samples directory, compiler and include paths");
		const std::filesystem::path samples = argv[1];
		const NativePatch::Toolchain toolchain{argv[2], argv[3], argv[4]};
		TypeRegistry registry;
		TypeDescriptor native_class_type;
		native_class_type.id = TEST_NATIVE_CLASS_TYPE;
		native_class_type.name = "bitforge.tests.NativeClassRuntimeType";
		native_class_type.get_component = GetNativeClassRuntimeComponent;
		native_class_type.base_type = ACTOR_COMPONENT_TYPE;
		native_class_type.cast_base = CastNativeClassRuntimeComponentToActor;
		Require(RegisterExampleActorType(registry) && registry.RegisterType(native_class_type) && registry.Freeze(),
			"register actor and native class runtime types");
		const TypeId types[]{ACTOR_COMPONENT_TYPE};
		const auto bindings = ExportActorBindings(registry, types);
		Require(CheckNativeClassRuntimeValidation(registry), "reject native class bindings on incompatible actor components");
		struct JobScope
		{
			JobScope() { wi::jobsystem::Initialize(4); }
			~JobScope() { wi::jobsystem::ShutDown(); }
		} jobs;
		CheckAbandonedPatchWorkspaceCleanup();
		CheckHybrid(samples, toolchain, registry, bindings);
		CheckWorldBreakpoints(samples, toolchain, registry, bindings);
		CheckHybridBreakpoints(samples, toolchain, registry, bindings);
		CheckExecutionWatch(samples, toolchain);
		CheckFunctionProfile(samples, toolchain);
		CheckNativeObjectCache(samples, toolchain);
		CheckFaultTrace(samples, toolchain, registry);
		CheckSerializedLifecycle(samples, toolchain, registry, bindings);
		CheckLifecycleEventOrdering(registry);
		CheckInheritedClassSchemaReload(samples, toolchain, registry, bindings);
		CheckUnsignedDebug(samples, toolchain, registry);
		CheckStrings(samples, toolchain, registry);
		CheckStringFields(samples, toolchain, registry);
		CheckEnums(samples, toolchain);
		CheckStructs(samples, toolchain);
		CheckMacros(samples, toolchain);
		CheckStructFields(samples, toolchain, registry);
		for (const auto mode : {DebugMode::Interpreted, DebugMode::Hybrid, DebugMode::NativeOnly})
			CheckStructLayoutMigration(samples, toolchain, registry, mode);
		CheckStructLayoutMigration(samples, toolchain, registry, DebugMode::Hybrid, {}, true);
		CheckFailedStructBuild(samples, toolchain, registry);
		CheckEnumFields(samples, toolchain, registry);
		CheckDoubleDebug(samples, toolchain, registry);
		CheckWideIntegerDebug(samples, toolchain, registry);
		CheckDefaultArgumentReload(samples, toolchain);
		CheckScalarConversions(samples, toolchain, registry, bindings);
		CheckNativeOnlyMigration(samples, toolchain, registry, bindings);
		CheckInFlight(samples, toolchain, bindings);
		CheckModes(samples, toolchain);
		CheckF32Hybrid(samples, toolchain);
		CheckObjectValues(samples, toolchain, registry, bindings);
		CheckStrongStructMigration(samples, registry, bindings);
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
