#include "Bytecode.h"
#include "DemoGraphs.h"
#include "EngineBinding.h"
#include "EngineBindingSignatures.h"
#include "wiScene.h"

#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <random>
#include <sstream>
#include <stdexcept>

using namespace bitforge::scripting;

namespace
{
	void Require(bool condition, std::string_view message)
	{
		if (!condition)
			throw std::runtime_error(std::string(message));
	}

	Source Load(const std::filesystem::path& file)
	{
		std::ifstream input(file, std::ios::binary);
		Require(bool(input), "could not open graph");
		Source source;
		Diagnostic error;
		if (!ReadSource(input, source, error))
			throw std::runtime_error(error.message);
		return source;
	}

	void CheckCompile(const std::filesystem::path& samples)
	{
		auto answer = Load(samples / "Source" / "Answer.bf");
		const Source* inputs[]{&answer};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile golden graph");
		std::ostringstream output;
		WriteIR(output, ir);
		constexpr std::string_view golden =
			"function 100/101() -> i32\n"
			"  block 0\n"
			"    jump 1 @102\n"
			"  block 1\n"
			"    %0 = const i32 42 @104/106\n"
			"    return %0 @104\n";
		Require(output.view() == golden, "golden IR");

		auto& pin = answer.graphs.at(101).nodes.at(104).pins.at(106);
		pin.default_value = "2147483648";
		Require(!Compile(inputs, {}, ir, error) && error.location.function == FunctionId{100, 101} &&
			error.location.pin == 106 && error.location.node == 104, "invalid default source location");
		Require(ir.functions.at({100, 101}).blocks[1].instructions[0].constant == 42,
			"compiler failure leaves previous value intact");

		auto flow = Load(samples / "ControlFlow" / "Flow.bf");
		const Source* flow_inputs[]{&flow};
		auto& graph = flow.graphs.at(201);
		graph.edges.push_back({223, 213});
		Require(!Compile(flow_inputs, {}, ir, error) && error.message == "incompatible data edge types",
			"reject mismatched types");
		graph.edges.pop_back();
		graph.edges.push_back({223, 221});
		std::erase(graph.edges, Edge{210, 221});
		Require(!Compile(flow_inputs, {}, ir, error) && error.message == "data dependency cycle",
			"reject data cycle");
		graph.edges.pop_back();
		graph.edges.push_back({210, 221});
		std::erase(graph.edges, Edge{215, 237});
		Require(!Compile(flow_inputs, {}, ir, error) && error.message == "missing execution successor false",
			"reject missing control-flow branch");
	}

	void CheckExecution(const std::filesystem::path& samples)
	{
		auto flow = Load(samples / "ControlFlow" / "Flow.bf");
		const Source* inputs[]{&flow};
		CompileError error;
		ProgramIR ir;
		if (!Compile(inputs, {}, ir, error))
			throw std::runtime_error(error.message);
		auto encoded = Encode(ir);
		const auto verified = VerifiedBytecode::Verify(encoded, {}, error);
		Require(verified.has_value(), "verify bytecode");
		const std::array<Scalar, 1> ten{10};
		const auto sum = Execute(*verified, {200, 201}, ten);
		Require(sum.fault == Fault::None && sum.value == 45, "loop result and state");
		const auto factorial = Execute(*verified, {200, 240}, ten);
		Require(factorial.fault == Fault::None && factorial.value == 3628800, "recursive call result");
		constexpr std::array<Scalar, 1> overflow{13};
		const auto fault = Execute(*verified, {200, 240}, overflow);
		Require(fault.fault == Fault::Arithmetic && fault.location.node == 267, "arithmetic fault source map");
		Require(Execute(*verified, {200, 240}, ten, {}, {.frames = 4}).fault == Fault::StackLimit,
			"frame limit");
		Require(Execute(*verified, {200, 201}, ten, {}, {.instructions = 5}).fault == Fault::InstructionLimit,
			"instruction limit");
		Require(Execute(*verified, {200, 201}, ten, {}, {.live_slots = 1}).fault == Fault::StackLimit,
			"live slot limit");
		Require(Execute(*verified, {200, 201}).fault == Fault::InvalidArguments, "arity validation");

		std::mt19937 random(0x425346);
		std::uniform_int_distribution<Scalar> sum_limits(-10, 200);
		std::uniform_int_distribution<Scalar> factorial_limits(-5, 15);
		for (int attempt = 0; attempt < 125; ++attempt)
		{
			const std::array<Scalar, 1> bound{sum_limits(random)};
			const std::array<Scalar, 1> n{factorial_limits(random)};
			const auto compare = [](RunResult vm, RunResult native)
			{
				Require(vm.value == native.value && vm.fault == native.fault &&
					vm.location.function == native.location.function && vm.location.node == native.location.node &&
					vm.location.pin == native.location.pin, "VM/native behavior differs");
			};
			compare(Execute(*verified, {200, 201}, bound), generated::graph_200_201({}, bound.front()));
			compare(Execute(*verified, {200, 240}, n), generated::graph_200_240({}, n.front()));
		}

		auto invalid = encoded;
		auto& bad = invalid.at({200, 201});
		bad.code[0].x = bad.blocks[1] + 1;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error) && error.location.node == 202,
			"reject jump into a block");
		invalid = encoded;
		auto& ret = invalid.at({200, 201}).code.back();
		ret.opcode = static_cast<Opcode>(255);
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject invalid opcode");
		invalid = encoded;
		auto& body = invalid.at({200, 201});
		auto& branch = body.code[body.blocks[2] - 1];
		branch.x = 0;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject wrong branch operand type");
		invalid = encoded;
		auto& recursive = invalid.at({200, 240});
		for (auto& op : recursive.code)
			if (op.opcode == Opcode::Call)
				op.arguments[0] = NoSlot;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject uninitialized call operand");

		Scalar result = 20;
		Require(!IntegerArithmetic(Binary::Divide, 2, 0, result) && result == 20, "division by zero");
		Require(!IntegerArithmetic(Binary::Divide, std::numeric_limits<Scalar>::min(), -1, result),
			"minimum integer divided by negative one");
		Require(IntegerArithmetic(Binary::Divide, -7, 2, result) && result == -3, "division rounds toward zero");
	}

	void CheckEngineBinding(const std::filesystem::path& samples)
	{
		using namespace wi::gameplay;
		TypeRegistry registry;
		Require(RegisterExampleActorType(registry) && registry.Freeze(), "register real actor binding");
		const TypeId actor_types[]{ACTOR_COMPONENT_TYPE};
		const auto signatures = ExportActorCommands(registry, actor_types);
		auto boost = Load(samples / "Actor" / "Boost.bf");
		const Source* inputs[]{&boost};
		ProgramIR ir;
		CompileError error;
		Require(!Compile(inputs, {}, ir, error) && error.location.node == 304, "reject missing native registration");
		Require(Compile(inputs, signatures, ir, error), "compile registered native binding");
		Require(!VerifiedBytecode::Verify(Encode(ir), {}, error), "reject unregistered binding in bytecode");
		const auto verified = VerifiedBytecode::Verify(Encode(ir), signatures, error);
		Require(verified.has_value(), "verify engine bytecode");

		wi::scene::Scene scene;
		ObjectRuntime runtime(scene, registry);
		auto original = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Scripting test actor");
		Require(original.IsValid(), "create actor");
		ActorBinding context{runtime, original};
		const auto executed = Execute(*verified, {300, 301}, {}, context.Host());
		float speed;
		Require(executed.fault == Fault::None && runtime.ReadFloat(original, ACTOR_MOVE_SPEED_PROPERTY, speed) &&
			speed == 2.0f, "native call mutates actual scene actor");
		Require(runtime.DestroyActor(original), "destroy actor");
		const auto replacement = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Replacement actor");
		const auto stale = Execute(*verified, {300, 301}, {}, context.Host());
		Require(stale.fault == Fault::Native && stale.location.node == 304 &&
			runtime.ReadFloat(replacement, ACTOR_MOVE_SPEED_PROPERTY, speed) && speed == 1.0f,
			"stale receiver cannot mutate replacement");

		boost.graphs.at(301).nodes.at(307).pins[309] = {PinKind::DataIn, "value", "i32", "1", {}};
		Require(!Compile(inputs, signatures, ir, error) && error.location.node == 302 &&
			error.message == "actor lifecycle events require a void signature without parameters",
			"event signature validation");
	}
}

int main(int argc, char** argv)
{
	try
	{
		Require(argc == 2, "expected sample directory");
		const std::filesystem::path samples = argv[1];
		CheckCompile(samples);
		CheckExecution(samples);
		CheckEngineBinding(samples);
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
