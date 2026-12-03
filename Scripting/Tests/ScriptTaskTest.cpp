#include "ScriptTask.h"
#include "ScriptWorld.h"
#include "wiScene.h"

#include "wiJobSystem.h"

#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace bitforge::scripting;

namespace
{
	void Require(bool condition, std::string_view message)
	{
		if (!condition)
			throw std::runtime_error(std::string(message));
	}

	struct JobScope
	{
		JobScope() { wi::jobsystem::Initialize(4); }
		~JobScope() { wi::jobsystem::ShutDown(); }
	};

	Source Load(const std::filesystem::path& path)
	{
		std::ifstream input(path, std::ios::binary);
		Require(bool(input), "open task test graph");
		Source source;
		Diagnostic diagnostic;
		Require(ReadSource(input, source, diagnostic), diagnostic.message);
		return source;
	}

	std::shared_ptr<const VerifiedBytecode> Compile(const Source& source)
	{
		const Source* assets[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(assets, {}, ir, error), error.message);
		auto verified = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(verified.has_value(), error.message);
		return std::make_shared<const VerifiedBytecode>(std::move(*verified));
	}

	void CheckValueTasks(const std::shared_ptr<const VerifiedBytecode>& program)
	{
		std::string error;
		auto first = ScriptTask::Start(program, {200, 201}, {4}, {}, error);
		Require(first.has_value(), error);
		auto second = ScriptTask::Start(program, {200, 201}, {100}, {}, error);
		Require(second.has_value(), error);
		Require(!first->Ready() || !second->Ready() || first->Result()->value == 6,
			"task handles publish results only after invocation completion");
		first->Wait();
		second->Wait();
		const auto a = first->Result();
		const auto b = second->Result();
		Require(a && a->fault == Fault::None && a->value == 6 &&
			b && b->fault == Fault::None && b->value == 4950,
			"independent script tasks execute on the shared engine job system");
		std::string not_a_string;
		Require(!first->ReadStringResult(not_a_string), "numeric task results are not exposed as strings");

		// Keep many independent invocations in flight to exercise shared-pool
		// publication and per-task result isolation under sanitizers.
		ScriptTaskGroup stress;
		for (Scalar value = 0; value < 64; ++value)
		{
			Require(stress.Spawn(program, {200, 201}, {value}, {}, error), error);
		}
		stress.Wait();
		Require(stress.Ready() && stress.Size() == 64, "task group joins every child");
		for (std::size_t index = 0; index < stress.Size(); ++index)
		{
			const auto result = stress.Result(index);
			const auto value = static_cast<Scalar>(index);
			const auto expected = value ? value * (value - 1) / 2 : 0;
			Require(result && result->fault == Fault::None && result->value == expected,
				"parallel task stress keeps invocation results isolated");
		}

		ScriptTaskGroup guarded_group;
		Limits long_limits;
		long_limits.instructions = std::numeric_limits<std::size_t>::max();
		for (int index = 0; index < 2; ++index)
			Require(guarded_group.Spawn(program, {200, 201}, {1'000'000'000}, long_limits, error), error);
		std::atomic_bool begin_group_queries = false;
		std::atomic_bool group_queries_passed = true;
		std::thread group_worker([&] {
			while (!begin_group_queries.load(std::memory_order_acquire))
				std::this_thread::yield();
			for (int iteration = 0; iteration < 10000; ++iteration)
			{
				std::string worker_error;
				std::string worker_string;
				const bool accepted = guarded_group.Size() != 0 || guarded_group.Ready() ||
					guarded_group.Running(0) || guarded_group.Result(0).has_value() ||
					guarded_group.ReadStringResult(0, worker_string);
				const bool spawned = guarded_group.Spawn(program, {200, 201}, {1}, {}, worker_error);
				if (accepted || spawned || worker_error != "script task group may only be used on its owner thread")
					group_queries_passed.store(false, std::memory_order_release);
				guarded_group.Cancel();
				guarded_group.CancelAndWait();
				guarded_group.Wait();
			}
		});
		begin_group_queries.store(true, std::memory_order_release);
		for (int index = 0; index < 16; ++index)
			Require(guarded_group.Spawn(program, {200, 201}, {1'000'000'000}, long_limits, error), error);
		group_worker.join();
		Require(group_queries_passed.load(std::memory_order_acquire) && guarded_group.Size() == 18,
			"off-thread task-group calls fail closed while the owner appends children");
		guarded_group.CancelAndWait();
		Require(guarded_group.Ready(), "task-group cancellation joins all children");
		for (std::size_t index = 0; index < guarded_group.Size(); ++index)
		{
			const auto result = guarded_group.Result(index);
			Require(result && result->fault == Fault::Cancelled,
				"owner-thread cancellation reaches every task-group child");
		}

		auto loop = ScriptParallelLoop::Start(program, {200, 201}, 64, {}, error);
		Require(loop.has_value(), error);
		loop->Wait();
		Require(loop->Ready() && loop->Size() == 64, "parallel loop joins each indexed invocation");
		for (std::size_t index = 0; index < loop->Size(); ++index)
		{
			const auto result = loop->Result(index);
			const auto value = static_cast<Scalar>(index);
			const auto expected = value ? value * (value - 1) / 2 : 0;
			Require(result && result->fault == Fault::None && result->value == expected,
				"parallel loop preserves index order and isolated results");
		}
		auto empty_loop = ScriptParallelLoop::Start(program, {200, 201}, 0, {}, error);
		Require(empty_loop && empty_loop->Ready() && empty_loop->Size() == 0,
			"empty parallel loop completes without scheduling work");

		auto faulting = ScriptTask::Start(program, {200, 240}, {13}, {}, error);
		Require(faulting.has_value(), error);
		faulting->Wait();
		const auto fault = faulting->Result();
		Require(fault && fault->fault == Fault::Arithmetic && fault->location.node == 267,
			"task faults unwind its frames and preserve the graph source location");

		const auto invalid = ScriptTask::Start(program, {200, 999}, {}, {}, error);
		Require(!invalid && error == "script task entry does not exist", "reject a missing task entry");
		const auto wrong_arity = ScriptTask::Start(program, {200, 201}, {}, {}, error);
		Require(!wrong_arity && error == "script task argument count does not match its entry",
			"reject task arguments before scheduling work");
	}

	void CheckObjectTasksRejected()
	{
		for (const auto type : {ValueType::Object, ValueType::StrongObject})
		{
			const FunctionId id{910, static_cast<Id>(type) + 1};
			BytecodeFunction function;
			function.signature = {{type}, type};
			function.registers = {type};
			function.blocks = {0};
			function.code.push_back({Opcode::Return, 0});
			function.source.push_back({id, 1, 0});
			Bytecode bytecode{{id, std::move(function)}};
			CompileError compile_error;
			auto verified = VerifiedBytecode::Verify(std::move(bytecode), {}, compile_error);
			Require(verified.has_value(), compile_error.message);
			std::string error;
			auto task = ScriptTask::Start(std::make_shared<const VerifiedBytecode>(std::move(*verified)),
				id, {0}, {}, error);
			const std::string_view expected = type == ValueType::Object ?
				"script tasks currently support scalar values only" :
				"strong-object task graphs require an owner-thread root snapshot";
			Require(!task && error == expected,
				type == ValueType::Object ? "detached tasks reject weak object values" :
				"strong task values require an explicit lifetime snapshot");
		}
	}

	void CheckStrongObjectTaskRoots()
	{
		wi::gameplay::TypeRegistry registry;
		Require(wi::gameplay::RegisterExampleActorType(registry) && registry.Freeze(),
			"register the managed task root actor type");
		wi::scene::Scene scene;
		wi::gameplay::ObjectRuntime runtime(scene, registry);
		auto actor = runtime.CreateManagedActor(wi::gameplay::ACTOR_COMPONENT_TYPE, "Detached task root");
		Require(actor.IsValid(), "create a managed actor for the detached task");
		const auto actor_handle = actor.Handle();
		const Scalar object = EncodeU64(runtime.ObjectValue(actor_handle));
		StrongObjectStorage invocation_roots(runtime);
		Scalar strong = 0;
		Require(invocation_roots.Access().Create(object, strong), "retain an actor for the task invocation");
		auto task_roots = invocation_roots.CreateTaskRoots();
		Require(task_roots && task_roots->Access().Valid(strong), "snapshot strong task roots on the owner thread");
		bool off_thread_resolution_rejected = false;
		std::thread resolver([&] {
			Scalar ignored = 0;
			off_thread_resolution_rejected = !task_roots->ToObject(runtime, strong, ignored);
		});
		resolver.join();
		Require(off_thread_resolution_rejected, "task roots reject actor resolution from worker threads");
		invocation_roots.Reset();
		actor.Reset();
		Require(runtime.CollectManagedActors() == 0 && runtime.Resolve(actor_handle) != wi::ecs::INVALID_ENTITY,
			"the task root snapshot keeps its actor alive after the invocation roots are released");

		const FunctionId entry{920, 921};
		BytecodeFunction echo;
		echo.signature = {{ValueType::StrongObject}, ValueType::StrongObject};
		echo.registers = {ValueType::StrongObject};
		echo.blocks = {0};
		echo.code = {{Opcode::Return, 0}};
		echo.source = {{entry, 922, 0}};
		CompileError verification_error;
		auto verified = VerifiedBytecode::Verify({{entry, std::move(echo)}}, {}, verification_error);
		Require(verified.has_value(), verification_error.message);
		auto program = std::make_shared<const VerifiedBytecode>(std::move(*verified));
		std::string error;
		{
			auto task = ScriptTask::Start(program, entry, {strong}, {}, error, task_roots);
			Require(task.has_value(), error);
			task->Wait();
			const auto result = task->Result();
			Require(result && result->fault == Fault::None && result->value == strong,
				"worker task forwards its validated strong-object token");
			Scalar resolved_object = 0;
			Require(task_roots->ToObject(runtime, result->value, resolved_object) &&
				runtime.ResolveObjectValue(DecodeU64(resolved_object)) == actor_handle,
				"the owner thread resolves a returned strong token through the task root snapshot");
			task_roots.reset();
			Require(runtime.CollectManagedActors() == 0 && runtime.Resolve(actor_handle) != wi::ecs::INVALID_ENTITY,
				"the task handle retains transferred roots after the caller drops its snapshot");
		}
		Require(runtime.CollectManagedActors() == 1 && runtime.Resolve(actor_handle) == wi::ecs::INVALID_ENTITY,
			"a task root snapshot releases its actor after the task and external roots are dropped");
	}

	void CheckStringTaskRoots()
	{
		const FunctionId entry{930, 931};
		BytecodeFunction concat;
		concat.signature = {{ValueType::String, ValueType::String}, ValueType::String};
		concat.registers = {ValueType::String, ValueType::String, ValueType::String};
		concat.blocks = {0};
		concat.code = {{Opcode::StringConcat, 2, 0, 1}, {Opcode::Return, 2}};
		concat.source = {{entry, 932, 0}, {entry, 933, 0}};
		CompileError verification_error;
		auto verified = VerifiedBytecode::Verify({{entry, std::move(concat)}}, {}, verification_error);
		Require(verified.has_value(), verification_error.message);
		auto program = std::make_shared<const VerifiedBytecode>(std::move(*verified));

		StringStorage input;
		Scalar left = 0;
		Scalar right = 0;
		Require(input.Access().Intern("task ", left) && input.Access().Intern("string", right),
			"intern detached task string inputs");
		auto roots = input.CreateTaskRoots();
		auto group_roots = input.CreateTaskRoots();
		std::string error;
		auto missing_roots = ScriptTask::Start(program, entry, {left, right}, {}, error);
		Require(!missing_roots && error == "string task graphs require an immutable argument snapshot",
			"string task arguments require an explicit snapshot");
		StringStorage foreign;
		Scalar foreign_value = 0;
		Require(foreign.Access().Intern("foreign", foreign_value), "intern foreign-domain task input");
		auto foreign_task = ScriptTask::Start(program, entry, {foreign_value, right}, {}, error, {}, roots);
		Require(!foreign_task && error == "string task argument is not present in its root snapshot",
			"reject a string handle from another invocation domain");

		input.Reset();
		auto task = ScriptTask::Start(program, entry, {left, right}, {}, error, {}, roots);
		Require(task.has_value(), error);
		ScriptTaskGroup group;
		Require(group.Spawn(program, entry, {left, right}, {}, error, {}, group_roots), error);
		group_roots.reset();
		roots.reset();
		task->Wait();
		group.Wait();
		const auto result = task->Result();
		std::string returned;
		Require(result && result->fault == Fault::None && task->ReadStringResult(returned) && returned == "task string",
			"task-owned string storage supports worker concatenation and copied results after source teardown");
		Require(group.ReadStringResult(0, returned) && returned == "task string",
			"task groups expose copied string results without leaking task-domain handles");
	}

	void CheckBindingBoundary()
	{
		const FunctionId entry{900, 901};
		const BindingId binding{900, 902};
		BytecodeFunction function;
		function.signature = {{}, ValueType::Void};
		function.blocks = {0};
		function.code = {{.opcode = Opcode::Native, .binding = binding}, {.opcode = Opcode::Return}};
		function.source = {{entry, 903, 0}, {entry, 904, 0}};
		CompileError error;
		auto verified = VerifiedBytecode::Verify({{entry, std::move(function)}},
			{{binding, Signature{{}, ValueType::Void}}}, error);
		Require(verified.has_value(), error.message);
		std::string diagnostic;
		const auto task = ScriptTask::Start(std::make_shared<const VerifiedBytecode>(std::move(*verified)),
			entry, {}, {}, diagnostic);
		Require(!task && diagnostic == "script task call graphs cannot access engine bindings",
			"reject worker tasks that could cross into engine thread-affine bindings");
	}

	void CheckParallelLoopValidation(const std::shared_ptr<const VerifiedBytecode>& program)
	{
		std::string error;
		const auto missing = ScriptParallelLoop::Start(program, {200, 999}, 1, {}, error);
		Require(!missing && error == "script parallel loop body does not exist",
			"reject a missing parallel loop body");

		BytecodeFunction no_index;
		no_index.signature = {{}, ValueType::Void};
		no_index.blocks = {0};
		no_index.code = {{.opcode = Opcode::Return}};
		no_index.source = {{{900, 901}, 902, 0}};
		CompileError verification_error;
		auto verified = VerifiedBytecode::Verify({{{900, 901}, std::move(no_index)}}, {}, verification_error);
		Require(verified.has_value(), verification_error.message);
		const auto wrong_signature = ScriptParallelLoop::Start(
			std::make_shared<const VerifiedBytecode>(std::move(*verified)), {900, 901}, 1, {}, error);
		Require(!wrong_signature && error == "script parallel loop body requires one i32 or u32 index parameter",
			"reject parallel loop bodies without an integer index parameter");

		const auto index_overflow = ScriptParallelLoop::Start(program, {200, 201}, 2'147'483'649u, {}, error);
		Require(!index_overflow && error == "script parallel loop index exceeds the i32 range",
			"reject an iteration count that cannot be represented by the i32 index");
	}

	void CheckCancellation(const Source& original)
	{
		auto source = original;
		auto& graph = source.graphs.at(201);
		const std::set<Id> removed_nodes{220, 228};
		const std::set<Id> removed_pins{221, 222, 223, 229, 230, 231};
		for (const auto id : removed_nodes)
			graph.nodes.erase(id);
		std::erase_if(graph.edges, [&](Edge edge) {
			return removed_pins.contains(edge.source) || removed_pins.contains(edge.destination) ||
				edge == Edge{210, 238};
		});
		graph.edges.push_back({214, 233});
		graph.edges.push_back({207, 238});
		const auto program = Compile(source);

		Limits limits;
		limits.instructions = 2'000'000'000;
		std::string error;
		auto task = ScriptTask::Start(program, {200, 201}, {1'000'000'000}, limits, error);
		Require(task.has_value(), error);
		const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		while (!task->Running() && !task->Ready() && std::chrono::steady_clock::now() < deadline)
			std::this_thread::yield();
		Require(task->Running(), "long task entered bytecode execution");
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
		task->Cancel();
		task->Wait();
		const auto result = task->Result();
		Require(result && result->fault == Fault::Cancelled && result->location.node != 202,
			"cancellation stops a running VM task at an instruction boundary with its source location");

		auto parallel_source = source;
		auto& parallel_graph = parallel_source.graphs.at(201);
		std::erase(parallel_graph.edges, Edge{204, 218});
		parallel_graph.nodes.at(216).pins.at(218).default_value = "1000000000";
		const auto parallel_program = Compile(parallel_source);
		auto parallel = ScriptParallelLoop::Start(parallel_program, {200, 201}, 8, limits, error);
		Require(parallel.has_value(), error);
		const auto parallel_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		while (!parallel->Running() && !parallel->Ready() && std::chrono::steady_clock::now() < parallel_deadline)
			std::this_thread::yield();
		Require(parallel->Running(), "parallel loop entered bytecode execution");
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
		parallel->Cancel();
		parallel->Wait();
		for (std::size_t index = 0; index < parallel->Size(); ++index)
		{
			const auto child = parallel->Result(index);
			Require(child && child->fault == Fault::Cancelled,
				"parallel loop cancellation reaches every iteration before join");
		}

		ScriptTaskGroup cancelled_group;
		for (int index = 0; index < 8; ++index)
			Require(cancelled_group.Spawn(program, {200, 201}, {1'000'000'000}, limits, error), error);
		cancelled_group.Cancel();
		cancelled_group.Wait();
		for (std::size_t index = 0; index < cancelled_group.Size(); ++index)
		{
			const auto child = cancelled_group.Result(index);
			Require(child && child->fault == Fault::Cancelled,
				"group cancellation reaches queued and running child tasks before join");
		}

		{
			ScriptTaskGroup abandoned_group;
			for (int index = 0; index < 8; ++index)
				Require(abandoned_group.Spawn(program, {200, 201}, {1'000'000'000}, limits, error), error);
		}
		auto after_group_scope = ScriptTask::Start(program, {200, 201}, {10}, {}, error);
		Require(after_group_scope.has_value(), error);
		after_group_scope->Wait();
		Require(after_group_scope->Result()->fault == Fault::None && after_group_scope->Result()->value == 10,
			"group destruction cancels and joins unfinished child tasks");

		auto after_cancel = ScriptTask::Start(program, {200, 201}, {10}, {}, error);
		Require(after_cancel.has_value(), error);
		after_cancel->Wait();
		Require(after_cancel->Result()->fault == Fault::None && after_cancel->Result()->value == 10,
			"a cancelled task does not poison later invocations");

		{
			auto dropped = ScriptTask::Start(program, {200, 201}, {1'000'000'000}, limits, error);
			Require(dropped.has_value(), error);
			const auto drop_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
			while (!dropped->Running() && !dropped->Ready() && std::chrono::steady_clock::now() < drop_deadline)
				std::this_thread::yield();
			Require(dropped->Running(), "drop test task entered bytecode execution");
		}
	}

	void CheckWorldBoundTasks(const std::shared_ptr<const VerifiedBytecode>& program)
	{
		wi::gameplay::TypeRegistry registry;
		Require(wi::gameplay::RegisterExampleActorType(registry) && registry.Freeze(),
			"register the world task actor type");
		{
			wi::scene::Scene guarded_scene;
			ScriptWorld guarded_world(guarded_scene, registry);
			Require(guarded_world.Start({}), "start task-scope affinity world");
			ScriptWorldTaskScope guarded_tasks(guarded_world);
			Require(guarded_tasks.Valid(), "create owner-thread task scope");
			Limits long_limits;
			long_limits.instructions = std::numeric_limits<std::size_t>::max();
			std::string error;
			for (int index = 0; index < 4; ++index)
				Require(guarded_tasks.Spawn(program, {200, 201}, {1'000'000'000}, long_limits, error), error);

			std::atomic_bool begin_queries = false;
			std::atomic_bool queries_passed = true;
			std::thread worker([&] {
				while (!begin_queries.load(std::memory_order_acquire))
					std::this_thread::yield();
				for (int iteration = 0; iteration < 10000; ++iteration)
				{
					std::string worker_error;
					const bool accepted = guarded_tasks.Valid() || guarded_tasks.Ready() ||
						guarded_tasks.Running(0) || guarded_tasks.Size() != 0 ||
						guarded_tasks.Result(0).has_value() ||
						(guarded_tasks.Spawn(program, {200, 201}, {1}, {}, worker_error) &&
						worker_error != "script task scope may only be used on its play-world owner thread");
					if (accepted || worker_error != "script task scope may only be used on its play-world owner thread")
						queries_passed.store(false, std::memory_order_release);
					guarded_tasks.Wait();
				}
			});
			begin_queries.store(true, std::memory_order_release);
			for (int index = 0; index < 32; ++index)
				Require(guarded_tasks.Spawn(program, {200, 201}, {1'000'000'000}, long_limits, error), error);
			worker.join();
			Require(queries_passed.load(std::memory_order_acquire) && guarded_tasks.Size() == 36,
				"off-thread task-scope calls fail closed while the owner mutates its task group");
			guarded_world.Stop();
			Require(guarded_tasks.Ready(), "world stop joins the affinity stress group's tasks");
			for (std::size_t index = 0; index < guarded_tasks.Size(); ++index)
			{
				const auto result = guarded_tasks.Result(index);
				Require(result && result->fault == Fault::Cancelled,
					"world stop cancels every task in the affinity stress group");
			}
		}

		wi::scene::Scene scene;
		ScriptWorld world(scene, registry);
		Require(world.Start({}), "start empty task play world");
		ScriptWorldTaskScope tasks(world);
		Require(tasks.Valid(), "attach a task scope to the running play world");
		Limits limits;
		limits.instructions = std::numeric_limits<std::size_t>::max();
		std::string error;
		Require(tasks.Spawn(program, {200, 201}, {1'000'000'000}, limits, error), error);
		const FunctionId echo_id{920, 921};
		BytecodeFunction echo;
		echo.signature = {{ValueType::StrongObject}, ValueType::StrongObject};
		echo.registers = {ValueType::StrongObject};
		echo.blocks = {0};
		echo.code = {{Opcode::Return, 0}};
		echo.source = {{echo_id, 922, 0}};
		CompileError verification_error;
		auto verified_echo = VerifiedBytecode::Verify({{echo_id, std::move(echo)}}, {}, verification_error);
		Require(verified_echo.has_value(), verification_error.message);
		auto echo_program = std::make_shared<const VerifiedBytecode>(std::move(*verified_echo));
		auto* objects = world.Objects();
		auto actor = objects->CreateManagedActor(wi::gameplay::ACTOR_COMPONENT_TYPE, "World task root");
		Require(actor.IsValid(), "create world task strong root");
		StrongObjectStorage invocation_roots(*objects);
		Scalar strong = 0;
		const auto object = objects->ObjectValue(actor.Handle());
		Require(object != 0 && invocation_roots.Access().Create(EncodeU64(object), strong),
			"retain world actor for the task invocation");
		auto roots = invocation_roots.CreateTaskRoots();
		Require(roots && roots->Access().Valid(strong), "snapshot world task strong roots");
		std::weak_ptr<const StrongObjectTaskRoots> observed_roots = roots;
		Require(tasks.Spawn(echo_program, echo_id, {strong}, {}, error, roots), error);
		roots.reset();
		invocation_roots.Reset();
		actor.Reset();
		Require(objects->CollectManagedActors() == 0, "task root snapshot retains its managed actor");
		struct RootReleaseObservation
		{
			std::weak_ptr<const StrongObjectTaskRoots> roots;
			bool expired = false;
		};
		RootReleaseObservation root_release{observed_roots};
		Require(world.AddStopHandler(&root_release, +[](void* context) noexcept {
			auto& observation = *static_cast<RootReleaseObservation*>(context);
			observation.expired = observation.roots.expired();
		}) != 0, "observe root release before runtime teardown");
		const auto running_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
		while (!tasks.Running(0) && !tasks.Ready() && std::chrono::steady_clock::now() < running_deadline)
			std::this_thread::yield();
		Require(tasks.Running(0), "world-bound task entered bytecode before shutdown");
		world.Stop();
		const auto result = tasks.Result(0);
		Require(!world.Running() && tasks.Ready() && result && result->fault == Fault::Cancelled,
			"world stop cancels and joins its task scope before returning");
		Require(!tasks.Valid(), "world stop invalidates the task scope registration");
		Require(root_release.expired && observed_roots.expired(),
			"world task stop releases strong roots after joining and before object teardown");
		Require(!tasks.Spawn(program, {200, 201}, {1}, {}, error) &&
			error == "script task scope is not attached to a running play world",
			"reject task creation after world shutdown with a diagnostic");
	}
}

int main(int argc, char** argv)
{
	try
	{
		Require(argc == 2, "expected the flow graph path");
		JobScope jobs;
		auto source = Load(argv[1]);
		const auto program = Compile(source);
		CheckValueTasks(program);
		CheckObjectTasksRejected();
		CheckStrongObjectTaskRoots();
		CheckStringTaskRoots();
		CheckBindingBoundary();
		CheckParallelLoopValidation(program);
		CheckCancellation(source);
		CheckWorldBoundTasks(program);
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
	return 0;
}
