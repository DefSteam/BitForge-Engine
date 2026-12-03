#include "Bytecode.h"
#include "CppBackend.h"
#include "BitForgeGraphs.h"
#include "EngineBinding.h"
#include "EngineBindingSignatures.h"
#include "StringStorage.h"
#include "ScriptObjectStorage.h"
#include "StructStorage.h"
#include "wiScene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <random>
#include <ranges>
#include <sstream>
#include <stdexcept>

using namespace bitforge::scripting;

namespace
{
	constexpr wi::gameplay::TypeId SCRIPT_NATIVE_DERIVED_TYPE =
		wi::gameplay::StableId("bitforge.tests.CompilerVMNativeDerivedActor");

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

	RunResult RunRandomizedArithmeticNative(std::size_t index, NativeHost host, std::int32_t value)
	{
		switch (index)
		{
		case 0: return generated::graph_8100000_8100001(host, value);
		case 1: return generated::graph_8100000_8100002(host, value);
		case 2: return generated::graph_8100000_8100003(host, value);
		case 3: return generated::graph_8100000_8100004(host, value);
		case 4: return generated::graph_8100000_8100005(host, value);
		case 5: return generated::graph_8100000_8100006(host, value);
		case 6: return generated::graph_8100000_8100007(host, value);
		case 7: return generated::graph_8100000_8100008(host, value);
		case 8: return generated::graph_8100000_8100009(host, value);
		case 9: return generated::graph_8100000_8100010(host, value);
		case 10: return generated::graph_8100000_8100011(host, value);
		case 11: return generated::graph_8100000_8100012(host, value);
		case 12: return generated::graph_8100000_8100013(host, value);
		case 13: return generated::graph_8100000_8100014(host, value);
		case 14: return generated::graph_8100000_8100015(host, value);
		case 15: return generated::graph_8100000_8100016(host, value);
		case 16: return generated::graph_8100000_8100017(host, value);
		case 17: return generated::graph_8100000_8100018(host, value);
		case 18: return generated::graph_8100000_8100019(host, value);
		case 19: return generated::graph_8100000_8100020(host, value);
		case 20: return generated::graph_8100000_8100021(host, value);
		case 21: return generated::graph_8100000_8100022(host, value);
		case 22: return generated::graph_8100000_8100023(host, value);
		case 23: return generated::graph_8100000_8100024(host, value);
		default: return {Fault::InvalidEntry};
		}
	}

	void CheckRandomizedGraphDifferential(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "Randomized" / "DifferentialArithmetic.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), error.message);
		auto verified = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(verified.has_value(), error.message);
		std::mt19937 random(0xB17F0A6E);
		std::uniform_int_distribution<std::int32_t> values(-256, 256);
		std::map<Id, Id> incoming;
		const auto checked_i32 = [](std::int64_t value) {
			Require(value >= INT32_MIN && value <= INT32_MAX, "random differential reference overflowed");
			return static_cast<std::int32_t>(value);
		};
		for (std::size_t graph_index = 0; graph_index < 24; ++graph_index)
		{
			const FunctionId id{source.id, 8100001 + graph_index};
			const auto& graph = source.graphs.at(id.graph);
			incoming.clear();
			for (const auto& edge : graph.edges)
				incoming.emplace(edge.destination, edge.source);
			const auto find_pin = [](const Node& node, std::string_view name) -> const Pin& {
				const auto pin = std::ranges::find_if(node.pins,
					[&](const auto& entry) { return entry.second.name == name; });
				if (pin == node.pins.end())
					throw std::runtime_error("random differential graph is missing a named pin");
				return pin->second;
			};
			const auto find_pin_id = [](const Node& node, std::string_view name) -> Id {
				const auto pin = std::ranges::find_if(node.pins,
					[&](const auto& entry) { return entry.second.name == name; });
				return pin == node.pins.end() ? 0 : pin->first;
			};
			const auto owner = [&](Id pin) -> const Node& {
				for (const auto& [node_id, node] : graph.nodes)
					if (node.pins.contains(pin))
						return node;
				throw std::runtime_error("random differential graph has a dangling data pin");
			};
			const auto evaluate_output = [&](auto&& self, Id output, std::int32_t input) -> std::int32_t {
				const auto& node = owner(output);
				if (node.operation == "entry")
					return input;
				if (node.operation != "add" && node.operation != "subtract" && node.operation != "multiply")
					throw std::runtime_error("random differential graph contains an unsupported operation");
				const auto evaluate_input = [&](std::string_view name) {
					const Id pin = find_pin_id(node, name);
					if (const auto edge = incoming.find(pin); edge != incoming.end())
						return self(self, edge->second, input);
					const auto& descriptor = find_pin(node, name);
					Scalar value = 0;
					Require(descriptor.type == "i32" && ParseScalarLiteral(ValueType::I32,
						descriptor.default_value, value), "random differential graph has an invalid literal");
					return static_cast<std::int32_t>(value);
				};
				const std::int64_t left = evaluate_input("left");
				const std::int64_t right = evaluate_input("right");
				if (node.operation == "add") return checked_i32(left + right);
				if (node.operation == "subtract") return checked_i32(left - right);
				return checked_i32(left * right);
			};
			Id return_input = 0;
			for (const auto& [node_id, node] : graph.nodes)
				if (node.operation == "return")
					return_input = find_pin_id(node, "value");
			Require(return_input != 0 && incoming.contains(return_input), "random differential graph has no return value");
			for (int attempt = 0; attempt < 128; ++attempt)
			{
				const std::int32_t input = values(random);
				const std::array arguments{Scalar{input}};
				const auto vm = Execute(*verified, id, arguments);
				const auto native = RunRandomizedArithmeticNative(graph_index, {}, input);
				const auto expected = evaluate_output(evaluate_output, incoming.at(return_input), input);
				Require(vm.fault == Fault::None && native.fault == Fault::None &&
					vm.value == expected && native.value == expected && vm.location == native.location,
					"seeded randomized valid graph differs between reference, VM, and generated C++");
			}
		}
	}

	void* GetScriptNativeDerivedComponent(wi::scene::Scene& scene, wi::ecs::Entity entity) noexcept
	{
		auto* component = scene.gameplay_actors.GetComponent(entity);
		return component != nullptr && component->type_id == SCRIPT_NATIVE_DERIVED_TYPE ? component : nullptr;
	}

	void* CastScriptNativeDerivedToActorComponent(void* component) noexcept
	{
		return component;
	}

	struct NativeReceiverRemap
	{
		NativeHost host;
		wi::gameplay::TypeId source_type = 0;
		wi::gameplay::TypeId destination_type = 0;
	};

	NativeHost MakeNativeReceiverRemap(NativeHost host, NativeReceiverRemap& remap,
		wi::gameplay::TypeId source_type, wi::gameplay::TypeId destination_type) noexcept
	{
		remap = {host, source_type, destination_type};
		return {&remap, [](void* context, BindingId id, std::span<const Scalar> arguments, Scalar& result) noexcept {
			auto& remap = *static_cast<NativeReceiverRemap*>(context);
			if (id.type == remap.source_type)
				id.type = remap.destination_type;
			return remap.host.call(remap.host.context, id, arguments, result);
		}, host.strings, host.structs, host.objects, host.strong_objects};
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
		Require(!IntegerArithmetic(Binary::Divide, std::numeric_limits<std::int32_t>::min(), -1, result),
			"minimum integer divided by negative one");
		Require(IntegerArithmetic(Binary::Divide, -7, 2, result) && result == -3, "division rounds toward zero");
	}

	void CheckResumableExecution(const std::filesystem::path& samples)
	{
		const auto flow = Load(samples / "ControlFlow" / "Flow.bf");
		const Source* input[]{&flow};
		CompileError error;
		ProgramIR ir;
		Require(Compile(input, {}, ir, error), "compile resumable fixture");
		auto verified = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(verified.has_value(), "verify resumable fixture");
		auto program = std::make_shared<const VerifiedBytecode>(std::move(*verified));
		const std::array<Scalar, 1> ten{10};
		{
			BytecodeExecution limited(program, {200, 201}, ten, {.instructions = 5});
			Require(limited.Resume({}, 2).state == BytecodeRunState::SliceEnded &&
				limited.Resume({}, 2).state == BytecodeRunState::SliceEnded, "loop can yield twice on a slice limit");
			const auto budget = limited.Resume({}, 2);
			Require(budget.state == BytecodeRunState::Complete && budget.result.fault == Fault::InstructionLimit &&
				budget.operations == 1 && limited.FrameCount() == 0, "instruction budget spans the whole invocation");
		}
		{
			BytecodeExecution limited(program, {200, 240}, ten, {.frames = 4});
			const SourceLocation sentinel{{1, 2}, 3, 4};
			std::array callers{sentinel, sentinel, sentinel};
			const auto fault = limited.Resume({}, SIZE_MAX, {}, {.fault_callers = std::span(callers).first(2)});
			Require(fault.state == BytecodeRunState::Complete && fault.result.fault == Fault::StackLimit &&
				fault.fault_callers_written == 2 && callers[0] == fault.result.location &&
				callers[1] == fault.result.location && callers[2] == sentinel && limited.FrameCount() == 0,
				"stack-limit fault copies callers within capacity and releases the frames");
			Require(limited.Resume({}, SIZE_MAX, {}, {.fault_callers = callers}).fault_callers_written == 0,
				"only the resume that completes a fault writes callers");
		}

		std::weak_ptr<const VerifiedBytecode> lifetime = program;
		{
			BytecodeExecution factorial(std::move(program), {200, 240}, ten);
			const BytecodeBreakpoint condition{nullptr, [](void*, const BytecodeFrameView& frame) noexcept
			{
				return frame.location.node == 241 && frame.parameters.size() == 1 && frame.parameters.front() == 3;
			}};
			const auto paused = factorial.Resume({}, SIZE_MAX, condition);
			const auto frame = factorial.Inspect();
			const auto caller = factorial.Inspect(1);
			Require(paused.state == BytecodeRunState::Paused && paused.operations > 0 &&
				frame && frame->location.node == 241 && frame->called_from.node == 263 &&
				frame->parameter_types.front() == ValueType::I32 && frame->parameters.front() == 3 &&
				frame->locals.size() == 1 && frame->locals.front() == 0 &&
				caller && caller->location.node == 263 && caller->parameters.front() == 4 &&
				factorial.FrameCount() == 8 && !lifetime.expired(),
				"conditional pause retains recursion, caller location, values and code");

			const auto step = factorial.Resume({}, 1, condition);
			Require(step.state == BytecodeRunState::SliceEnded && step.operations == 1 &&
				factorial.Inspect()->location.node != 241, "resume executes the stopped operation once");
			BytecodeRun result = step;
			for (int slice = 0; result.state == BytecodeRunState::SliceEnded && slice < 200; ++slice)
				result = factorial.Resume({}, 5, condition);
			Require(result.state == BytecodeRunState::Complete && result.result.fault == Fault::None &&
				result.result.value == 3628800 && !factorial.Inspect(), "sliced recursion produces the original result");
			Require(factorial.Resume().operations == 0 && factorial.Resume().result.value == 3628800,
				"completed invocation never runs again");
		}
		Require(lifetime.expired(), "destroying the last continuation releases verified code");

		const FunctionId event{900, 901};
		const BindingId binding{30, 40};
		BytecodeFunction body;
		body.blocks = {0};
		body.code = {
			{.opcode = Opcode::Native, .binding = binding},
			{.opcode = Opcode::Native, .binding = binding},
			{.opcode = Opcode::Return},
		};
		body.source = {{event, 902, 0}, {event, 903, 0}, {event, 904, 0}};
		auto executable = VerifiedBytecode::Verify({{event, std::move(body)}}, {{binding, {}}}, error);
		Require(executable.has_value(), "verify two side effects around a breakpoint");
		auto code = std::make_shared<const VerifiedBytecode>(std::move(*executable));
		const auto record = [](void* context, BindingId, std::span<const Scalar>, Scalar&) noexcept
		{
			++*static_cast<int*>(context);
			return true;
		};
		const BytecodeBreakpoint breakpoint{nullptr, [](void*, const BytecodeFrameView& frame) noexcept
		{
			return frame.location.node == 903;
		}};
		int first = 0, second = 0;
		BytecodeExecution side_effects(code, event);
		Require(side_effects.Resume({&first, record}, SIZE_MAX, breakpoint).state == BytecodeRunState::Paused &&
			first == 1 && side_effects.Inspect()->location.node == 903, "pause happens before the second side effect");
		Require(side_effects.Resume({&second, record}, 0, breakpoint).operations == 0 && second == 0,
			"zero-operation slice leaves breakpoint bypass pending");
		const auto finished = side_effects.Resume({&second, record}, SIZE_MAX, breakpoint);
		Require(finished.state == BytecodeRunState::Complete && finished.result.fault == Fault::None &&
			finished.operations == 2 && first == 1 && second == 1, "resume uses the fresh host and never replays work");
		{
			BytecodeExecution cancelled(code, event);
			Require(cancelled.Resume({&first, record}, SIZE_MAX, breakpoint).state == BytecodeRunState::Paused,
				"pause before discarding a continuation");
		}
		Require(first == 2 && second == 1, "discarding a paused continuation never invokes the host");
	}

	void CheckFloatingPoint(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "Source" / "FloatingPoint.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile f32 graph source");
		std::ostringstream output;
		WriteIR(output, ir);
		Require(output.view().find("const f32 3.5") != std::string_view::npos,
			"IR prints f32 constants as readable values");
		auto verified = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(verified.has_value(), "verify f32 bytecode");
		const auto compare = [](RunResult vm, RunResult native)
		{
			Require(vm.fault == native.fault && vm.value == native.value &&
				vm.location.function == native.location.function && vm.location.node == native.location.node,
				"f32 VM/native behavior differs");
		};

		const auto added = Execute(*verified, {500, 501});
		compare(added, generated::graph_500_501({}));
		Require(added.fault == Fault::None && DecodeF32(added.value) == 3.5f, "f32 constant folding and return");

		const std::array<Scalar, 1> call_arguments{EncodeF32(1.25f)};
		const auto called = Execute(*verified, {500, 580}, call_arguments);
		compare(called, generated::graph_500_580({}, 1.25f));
		Require(called.fault == Fault::None && DecodeF32(called.value) == 2.5f,
			"f32 function call result passes through a typed local");

		for (const auto [left, right] : {std::pair{1.5f, 2.0f}, std::pair{2.0f, 1.5f}, std::pair{2.0f, 2.0f}})
		{
			const std::array<Scalar, 2> arguments{EncodeF32(left), EncodeF32(right)};
			const auto less = Execute(*verified, {500, 520}, arguments);
			compare(less, generated::graph_500_520({}, left, right));
			Require(less.fault == Fault::None && less.value == (left < right), "f32 comparison");
		}

		std::mt19937 random(0x463332);
		std::uniform_real_distribution<float> values(-1000.0f, 1000.0f);
		for (int attempt = 0; attempt < 125; ++attempt)
		{
			const float input = values(random);
			const std::array<Scalar, 1> arguments{EncodeF32(input)};
			compare(Execute(*verified, {500, 540}, arguments), generated::graph_500_540({}, input));
		}

		const std::array<Scalar, 2> divide_by_zero{EncodeF32(1.0f), EncodeF32(0.0f)};
		const auto quotient = Execute(*verified, {500, 560}, divide_by_zero);
		compare(quotient, generated::graph_500_560({}, 1.0f, 0.0f));
		Require(quotient.fault == Fault::None && std::isinf(DecodeF32(quotient.value)) &&
			!std::signbit(DecodeF32(quotient.value)), "f32 division by positive zero follows IEEE-754");

		auto invalid = source;
		invalid.graphs.at(501).nodes.at(504).pins.at(507).default_value = "inf";
		const Source* invalid_inputs[]{&invalid};
		Require(!Compile(invalid_inputs, {}, ir, error) && error.location.pin == 507,
			"reject non-finite f32 source literals");
	}

	void CheckLegacyScriptInstanceFormat()
	{
		wi::gameplay::ActorScriptComponent legacy;
		legacy.asset = 300;
		legacy.start = 301;
		legacy.update = 320;
		legacy.stop = 301;
		wi::ecs::EntitySerializer serializer;
		serializer.version = 1;
		wi::Archive archive;
		archive.SetReadModeAndResetPos(false);
		legacy.Serialize(archive, serializer);
		archive.SetReadModeAndResetPos(true);
		wi::gameplay::ActorScriptComponent migrated;
		migrated.Serialize(archive, serializer);
		Require(migrated.asset == legacy.asset && migrated.start == legacy.start &&
			migrated.update == legacy.update && migrated.stop == legacy.stop && migrated.variables.empty(),
			"version-one actor script components load without instance variables");

		using FieldType = wi::gameplay::ActorScriptComponent::VariableType;
		wi::Archive v2;
		v2 << legacy.asset << legacy.start << legacy.update << legacy.stop << uint64_t{1}
			<< uint64_t{19} << static_cast<uint8_t>(FieldType::U64) << uint64_t{UINT64_MAX};
		v2.SetReadModeAndResetPos(true);
		serializer.version = 2;
		migrated.Serialize(v2, serializer);
		uint64_t payload = 0;
		Require(migrated.ReadVariable(19, FieldType::U64, payload) && payload == UINT64_MAX,
			"version-two numeric fields retain their complete payload");

		wi::Archive malformed;
		malformed << legacy.asset << legacy.start << legacy.update << legacy.stop;
		const auto end = malformed.WriteUnknownJumpPosition();
		malformed << uint64_t{1} << uint64_t{19} << static_cast<uint8_t>(FieldType::String) << uint64_t{UINT64_MAX};
		malformed.PatchUnknownJumpPosition(end);
		malformed << uint64_t{73};
		malformed.SetReadModeAndResetPos(true);
		serializer.version = 3;
		migrated.Serialize(malformed, serializer);
		malformed >> payload;
		Require(migrated.variables.empty() && payload == 73,
			"oversized fields discard the bounded variable block without consuming the next record");

		wi::Archive v3;
		v3 << legacy.asset << legacy.start << legacy.update << legacy.stop;
		const auto v3_end = v3.WriteUnknownJumpPosition();
		const std::string v3_text("x\0y", 3);
		v3 << uint64_t{1} << uint64_t{20} << static_cast<uint8_t>(FieldType::String) << v3_text;
		v3.PatchUnknownJumpPosition(v3_end);
		v3.SetReadModeAndResetPos(true);
		migrated.Serialize(v3, serializer);
		std::string_view text;
		Require(migrated.ReadString(20, text) && text == v3_text, "version-three string fields remain readable");

		wi::Archive truncated;
		truncated << legacy.asset << legacy.start << legacy.update << legacy.stop;
		const auto v4_end = truncated.WriteUnknownJumpPosition();
		truncated << uint64_t{1} << uint64_t{20} << static_cast<uint8_t>(FieldType::Enum) << uint64_t{123};
		truncated.PatchUnknownJumpPosition(v4_end);
		truncated << uint64_t{42};
		truncated.SetReadModeAndResetPos(true);
		serializer.version = 4;
		migrated.Serialize(truncated, serializer);
		truncated >> payload;
		Require(migrated.variables.empty() && payload == 42, "truncated enum record stays within its field block");
		wi::Archive v4;
		v4 << legacy.asset << legacy.start << legacy.update << legacy.stop;
		const auto legacy_enum_end = v4.WriteUnknownJumpPosition();
		v4 << uint64_t{1} << uint64_t{20} << static_cast<uint8_t>(FieldType::Enum)
			<< uint64_t{UINT64_MAX} << uint64_t{4890};
		v4.PatchUnknownJumpPosition(legacy_enum_end);
		v4.SetReadModeAndResetPos(true);
		migrated.Serialize(v4, serializer);
		Require(migrated.ReadEnum(20, 4890, payload) && payload == UINT64_MAX,
			"version-four enums remain readable in the current engine");

		wi::Archive bad_struct;
		bad_struct << legacy.asset << legacy.start << legacy.update << legacy.stop;
		const auto v5_end = bad_struct.WriteUnknownJumpPosition();
		bad_struct << uint64_t{1} << uint64_t{20} << static_cast<uint8_t>(FieldType::Struct) << uint64_t{5290}
			<< uint64_t{1} << uint64_t{2} << static_cast<uint8_t>(FieldType::String) << uint64_t{3};
		bad_struct.PatchUnknownJumpPosition(v5_end);
		bad_struct << uint64_t{51};
		bad_struct.SetReadModeAndResetPos(true);
		serializer.version = 5;
		migrated.Serialize(bad_struct, serializer);
		bad_struct >> payload;
		Require(migrated.variables.empty() && payload == 51, "truncated struct leaf preserves alignment of the next record");

		using Component = wi::gameplay::ActorScriptComponent;
		const std::vector<Component::StructField> fields{{2, FieldType::I32, 42},
			{10, FieldType::String, 0, std::string("x\0y", 3)}, {27, FieldType::Enum, UINT64_MAX, {}, 4890}};
		Require(legacy.InitializeStruct(20, 5290, fields), "initialize a flat struct field");
		auto duplicate = fields;
		duplicate[1].id = 2;
		Require(!legacy.WriteStruct(20, 5290, duplicate), "reject duplicate stored leaf IDs");
		wi::Archive v5;
		legacy.Serialize(v5, serializer);
		v5.SetReadModeAndResetPos(true);
		migrated.Serialize(v5, serializer);
		std::span<const Component::StructField> stored;
		Require(migrated.ReadStruct(20, 5290, stored) && std::ranges::equal(stored, fields) &&
			!migrated.ReadStruct(20, 5291, stored), "version-five struct round trip preserves shape and bytes");

		const std::vector<Component::StructField> nested{{1, FieldType::Struct, 0, {}, 0, 5290, fields}};
		Require(legacy.InitializeStruct(21, 5292, nested), "store a nested structure");
		serializer.version = 6;
		wi::Archive v6;
		legacy.Serialize(v6, serializer);
		v6.SetReadModeAndResetPos(true);
		migrated.Serialize(v6, serializer);
		Require(migrated.ReadStruct(21, 5292, stored) && std::ranges::equal(stored, nested),
			"version-six preserves nested nominal types, enum cases and string bytes");

		constexpr wi::ecs::Entity persisted_target = 123456789;
		Require(legacy.InitializeStrongObject(22, persisted_target), "initialize serialized strong object field");
		serializer.version = 8;
		wi::Archive v8;
		legacy.Serialize(v8, serializer);
		v8.SetReadModeAndResetPos(true);
		migrated.Serialize(v8, serializer);
		wi::ecs::Entity remapped_target = wi::ecs::INVALID_ENTITY;
		Require(migrated.ReadStrongObject(22, remapped_target) && remapped_target != wi::ecs::INVALID_ENTITY &&
			remapped_target != persisted_target, "version-eight strong object fields remap through the scene entity serializer");
		Require(legacy.InitializeStruct(23, 5394, {{1, FieldType::StrongObject, persisted_target}}),
			"initialize a struct containing a persistent strong object field");
		wi::Archive nested_v8;
		legacy.Serialize(nested_v8, serializer);
		nested_v8.SetReadModeAndResetPos(true);
		migrated.Serialize(nested_v8, serializer);
		Require(migrated.ReadStruct(23, 5394, stored) && stored.size() == 1 &&
			stored[0].type == FieldType::StrongObject && stored[0].value != wi::ecs::INVALID_ENTITY &&
			stored[0].value != persisted_target,
			"version-eight archives remap strong entity identities nested inside structs");
		serializer.version = 7;
		wi::Archive nested_v7;
		legacy.Serialize(nested_v7, serializer);
		nested_v7.SetReadModeAndResetPos(true);
		migrated.Serialize(nested_v7, serializer);
		Require(!migrated.ReadStruct(23, 5394, stored),
			"older scene archives omit struct values containing unsupported strong references");
		serializer.version = 8;

		wi::Archive too_deep;
		too_deep << legacy.asset << legacy.start << legacy.update << legacy.stop;
		const auto deep_end = too_deep.WriteUnknownJumpPosition();
		too_deep << uint64_t{1};
		for (size_t i = 0; i <= Component::MaxStructDepth; ++i)
			too_deep << uint64_t{1} << static_cast<uint8_t>(FieldType::Struct) << uint64_t{5292} << uint64_t{1};
		too_deep << uint64_t{1} << static_cast<uint8_t>(FieldType::I32) << uint64_t{5};
		too_deep.PatchUnknownJumpPosition(deep_end);
		too_deep << uint64_t{93};
		too_deep.SetReadModeAndResetPos(true);
		migrated.Serialize(too_deep, serializer);
		too_deep >> payload;
		Require(migrated.variables.empty() && payload == 93, "nested archive depth guard preserves the following record");

		const Id first = 4890, other_type_with_same_low_bits = first + 256;
		Require(ScriptVariableReadBindingMemberId(5090, EnumType(first)) !=
			ScriptVariableReadBindingMemberId(5090, EnumType(other_type_with_same_low_bits)),
			"enum member bindings hash the complete nominal type ID");
		Require(ScriptVariableReadBindingMemberId(20, StructType(5290)) !=
			ScriptVariableReadBindingMemberId(20, StructType(5290 + 256)) &&
			ScriptVariableReadBindingMemberId(20, StructType(5290)) != ScriptVariableReadBindingMemberId(20, EnumType(5290)),
			"struct binding identity includes the full type ID and kind");
	}

	void CheckUnsigned(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "Unsigned" / "Values.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile unsigned graph source");
		std::ostringstream output;
		WriteIR(output, ir);
		Require(output.view().find("const u32 4294967295") != std::string_view::npos, "IR keeps unsigned constants readable");
		auto encoded = Encode(ir);
		const auto verified = VerifiedBytecode::Verify(encoded, {}, error);
		Require(verified.has_value(), "verify unsigned bytecode");
		const auto compare = [](RunResult vm, RunResult native) {
			Require(vm.fault == native.fault && vm.value == native.value && vm.location == native.location,
				"unsigned VM and native results differ");
		};
		using Number = std::uint32_t;
		const Number maximum = std::numeric_limits<Number>::max();
		const auto binary = [&](Id graph, auto native, Number a, Number b, Fault fault, Number expected = 0)
		{
			const std::array args{EncodeU32(a), EncodeU32(b)};
			const auto vm = Execute(*verified, {700, graph}, args);
			compare(vm, native({}, a, b, 0, 0));
			Require(vm.fault == fault && (fault != Fault::None || DecodeU32(vm.value) == expected), "unsigned result");
		};
		binary(701, generated::graph_700_701, maximum - 1, 1, Fault::None, maximum);
		binary(701, generated::graph_700_701, maximum, 1, Fault::Arithmetic);
		binary(720, generated::graph_700_720, 0, 1, Fault::Arithmetic);
		binary(720, generated::graph_700_720, maximum, 1, Fault::None, maximum - 1);
		binary(740, generated::graph_700_740, maximum, maximum, Fault::Arithmetic);
		binary(740, generated::graph_700_740, 65535, 65535, Fault::None, 4294836225u);
		binary(760, generated::graph_700_760, maximum, 0, Fault::Arithmetic);
		binary(760, generated::graph_700_760, maximum, 2, Fault::None, maximum / 2);
		binary(780, generated::graph_700_780, 0x7fffffffu, 0x80000000u, Fault::None, 1);
		binary(780, generated::graph_700_780, maximum, 0, Fault::None, 0);
		binary(800, generated::graph_700_800, maximum, maximum, Fault::None, 1);
		binary(840, generated::graph_700_840, maximum - 2, 2, Fault::None, maximum);
		binary(840, generated::graph_700_840, maximum, 1, Fault::Arithmetic);
		compare(Execute(*verified, {700, 820}), generated::graph_700_820({}));

		std::mt19937 random(0x553332);
		for (int i = 0; i < 100; ++i)
		{
			const auto a = Number(random()), b = Number(random());
			const std::array args{EncodeU32(a), EncodeU32(b)};
			compare(Execute(*verified, {700, 701}, args), generated::graph_700_701({}, a, b));
			compare(Execute(*verified, {700, 720}, args), generated::graph_700_720({}, a, b));
			compare(Execute(*verified, {700, 740}, args), generated::graph_700_740({}, a, b));
			compare(Execute(*verified, {700, 760}, args), generated::graph_700_760({}, a, b));
		}
		for (auto& op : encoded.at({700, 701}).code)
			if (op.opcode == Opcode::U32Add)
				op.opcode = Opcode::I32Add;
		Require(!VerifiedBytecode::Verify(std::move(encoded), {}, error), "verifier rejects using signed opcodes for unsigned registers");
		for (const char* invalid : {"-1", "4294967296", "1.0"})
		{
			source.graphs.at(820).nodes.at(825).pins.at(826).default_value = invalid;
			Require(!Compile(inputs, {}, ir, error) && error.location.pin == 826, "reject out-of-domain u32 literals");
		}
	}

	void CheckDouble(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "Double" / "Values.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile binary64 sample");
		const auto encoded = Encode(ir);
		const auto verified = VerifiedBytecode::Verify(encoded, {}, error);
		Require(verified.has_value(), "verify binary64 bytecode");
		const auto compare = [](RunResult vm, RunResult native, Scalar expected) {
			Require(vm.fault == Fault::None && native.fault == Fault::None &&
				vm.value == expected && native.value == expected, "binary64 backend results differ");
		};
		compare(Execute(*verified, {1700, 1701}), generated::graph_1700_1701({}), EncodeF64(-0.0));
		const double precise = 1.0000000000000002;
		const std::array unary{EncodeF64(precise)};
		compare(Execute(*verified, {1700, 1780}, unary), generated::graph_1700_1780({}, precise), EncodeF64(2 * precise));
		const std::array ordered{EncodeF64(1), EncodeF64(precise)};
		compare(Execute(*verified, {1700, 1720}, ordered), generated::graph_1700_1720({}, 1, precise), 1);
		compare(Execute(*verified, {1700, 1941}, ordered), generated::graph_1700_1941({}, 1, precise),
			EncodeF64(-std::numeric_limits<double>::epsilon()));
		const std::array signed_zero{EncodeF64(-0.0), EncodeF64(0.0)};
		compare(Execute(*verified, {1700, 1961}, signed_zero), generated::graph_1700_1961({}, -0.0, 0.0), 1);
		const std::array divide{EncodeF64(1), EncodeF64(-0.0)};
		compare(Execute(*verified, {1700, 1760}, divide), generated::graph_1700_1760({}, 1, -0.0),
			EncodeF64(-std::numeric_limits<double>::infinity()));
		const auto nan = std::numeric_limits<double>::quiet_NaN();
		const std::array unordered{EncodeF64(nan), EncodeF64(precise)};
		compare(Execute(*verified, {1700, 1720}, unordered), generated::graph_1700_1720({}, nan, precise), 0);
		compare(Execute(*verified, {1700, 1901}, unary), generated::graph_1700_1901({}, precise), EncodeF32(1));
		const std::array negative_zero{EncodeF32(-0.0f)};
		compare(Execute(*verified, {1700, 1921}, negative_zero), generated::graph_1700_1921({}, -0.0f), EncodeF64(-0.0));
		for (const auto invalid : {std::numeric_limits<double>::max(), nan})
		{
			const std::array arguments{EncodeF64(invalid)};
			const auto vm = Execute(*verified, {1700, 1901}, arguments);
			const auto native = generated::graph_1700_1901({}, invalid);
			Require(vm.fault == Fault::Arithmetic && vm.fault == native.fault && vm.location == native.location,
				"out-of-range or unordered conversions fault at the same source");
		}
		std::mt19937_64 random(0x4d91a3);
		for (int i = 0; i < 100; ++i)
		{
			const double sample = std::bit_cast<double>((random() & 0x000fffffffffffffULL) | 0x3ff0000000000000ULL);
			const std::array arguments{EncodeF64(sample)};
			compare(Execute(*verified, {1700, 1780}, arguments), generated::graph_1700_1780({}, sample),
				EncodeF64(sample * 2));
		}
		auto malformed = encoded;
		for (auto& op : malformed.at({1700, 1701}).code)
			if (op.opcode == Opcode::F64Constant)
				op.opcode = Opcode::F32Constant;
		Require(!VerifiedBytecode::Verify(std::move(malformed), {}, error), "reject a narrow opcode for a wide value");
		source.graphs.at(1701).nodes.at(1704).pins.at(1707).default_value = "1e309";
		Require(!Compile(inputs, {}, ir, error) && error.location.pin == 1707, "reject an out-of-range f64 literal");
	}

	void CheckIntegerBits(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "WideInteger" / "Bits.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile integer bit operations");
		std::ostringstream description;
		WriteIR(description, ir);
		Require(description.view().find("const i64 9223372036854775807 @3606/3609") != std::string_view::npos,
			"constant complement uses the full signed width");
		const auto encoded = Encode(ir);
		const auto verified = VerifiedBytecode::Verify(encoded, {}, error);
		Require(verified.has_value(), "verify integer bit operation bytecode");
		const auto check = [&](Id graph, std::span<const Scalar> args, RunResult native,
			Scalar value, Fault fault = Fault::None) {
			const auto vm = Execute(*verified, {3400, graph}, args);
			Require(vm.fault == fault && vm.value == value && vm.fault == native.fault && vm.value == native.value &&
				vm.location == native.location, "bit operation has matching VM and native behavior");
			if (fault != Fault::None)
				Require(vm.location == SourceLocation{{3400, graph}, graph + 5, graph + 8}, "shift fault identifies the output");
		};
		check(3401, std::array<Scalar, 2>{1, 31}, generated::graph_3400_3401({}, 1, 31), INT32_MIN);
		check(3401, std::array<Scalar, 2>{INT32_MIN, 1}, generated::graph_3400_3401({}, INT32_MIN, 1), 0);
		check(3421, std::array<Scalar, 2>{-17, 3}, generated::graph_3400_3421({}, -17, 3), -3);
		check(3421, std::array<Scalar, 2>{INT32_MIN, 0}, generated::graph_3400_3421({}, INT32_MIN, 0), INT32_MIN);
		check(3441, std::array<Scalar, 2>{INT64_MIN, 63}, generated::graph_3400_3441({}, INT64_MIN, 63), -1);
		check(3461, std::array{EncodeU32(UINT32_MAX), Scalar{31}}, generated::graph_3400_3461({}, UINT32_MAX, 31), 1);
		check(3481, std::array<Scalar, 2>{1, 63}, generated::graph_3400_3481({}, 1, 63), INT64_MIN);
		check(3501, std::array{EncodeU64(UINT64_MAX), Scalar{63}}, generated::graph_3400_3501({}, UINT64_MAX, 63), 1);
		for (std::int32_t count : {-1, 64})
			check(3501, std::array<Scalar, 2>{-1, count}, generated::graph_3400_3501({}, UINT64_MAX, count), 0, Fault::Arithmetic);
		check(3621, {}, generated::graph_3400_3621({}), 0, Fault::Arithmetic);
		constexpr std::uint64_t high = UINT64_C(1) << 63;
		const std::array operands{EncodeU64(high | 5), EncodeU64(high | 3)};
		check(3521, operands, generated::graph_3400_3521({}, high | 5, high | 3), EncodeU64(high | 1));
		check(3541, operands, generated::graph_3400_3541({}, high | 5, high | 3), EncodeU64(high | 7));
		check(3561, operands, generated::graph_3400_3561({}, high | 5, high | 3), 6);
		check(3581, std::array{EncodeU32(0x80000000u)}, generated::graph_3400_3581({}, 0x80000000u), INT32_MAX);
		check(3601, {}, generated::graph_3400_3601({}), INT64_MAX);

		std::mt19937_64 random(0x5348494654);
		for (int i = 0; i < 128; ++i)
		{
			const std::uint64_t value = random();
			const auto count = static_cast<std::int32_t>(random() % 64);
			const std::array args{EncodeU64(value), Scalar(count)};
			check(3481, args, generated::graph_3400_3481({}, value, count), EncodeU64(value << count));
			check(3501, args, generated::graph_3400_3501({}, value, count), EncodeU64(value >> count));
		}
		auto invalid = encoded;
		for (auto& op : invalid.at({3400, 3501}).code)
			if (op.opcode == Opcode::Bitwise)
				op.z = op.y;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "verifier requires a signed i32 shift count");
		invalid = encoded;
		for (auto& op : invalid.at({3400, 3521}).code)
			if (op.opcode == Opcode::Bitwise)
				op.binary = Binary::Add;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "verifier rejects an invalid bit operation selector");
		auto& graph = source.graphs.at(3581);
		graph.nodes.at(3582).pins.at(3584).type = "f32";
		graph.nodes.at(3586).pins.at(3587).type = "f32";
		Require(!Compile(inputs, {}, ir, error) && error.location.node == 3586, "complement rejects floating point");
	}

	void CheckStrings(const std::filesystem::path& samples)
	{
		const auto source = Load(samples / "ControlFlow" / "Strings.bf");
		const auto& expected = source.graphs.at(4401).nodes.at(4402).pins.at(4404).metadata.at("default");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile string call, literals, locals and equality");
		const auto encoded = Encode(ir);
		auto verified = VerifiedBytecode::Verify(encoded, {}, error);
		Require(verified.has_value(), "verify strings");
		const auto vm = std::make_shared<const VerifiedBytecode>(std::move(*verified));
		StringStorage storage;
		const auto strings = storage.Access();
		NativeHost host{.strings = strings};
		std::string_view text;
		Scalar argument;
		Require(strings.Intern(expected, argument), "intern caller's string");
		const auto read = [&](RunResult result, std::string_view correct) {
			Require(result.fault == Fault::None && strings.Read(result.value, text) && text == correct, "read script string");
		};
		const auto vm_result = Execute(*vm, {4400, 4421}, {}, host);
		const auto native_result = generated::graph_4400_4421(host);
		read(vm_result, expected);
		read(native_result, expected);
		Require(vm_result.value == argument && native_result.value == argument, "identical bytes share one handle");
		const std::string_view embedded("a\0b", 3);
		Scalar embedded_handle;
		Require(strings.Intern(embedded, embedded_handle), "length-bearing string accepts embedded NUL from host");
		const std::array args{embedded_handle};
		read(Execute(*vm, {4400, 4401}, args, host), embedded);
		read(generated::graph_4400_4401(host, embedded_handle), embedded);
		Require(Execute(*vm, {4400, 4441}, std::array{argument}, host).value == 1 &&
			generated::graph_4400_4441(host, argument).value == 1 &&
			Execute(*vm, {4400, 4441}, args, host).value == 0 &&
			generated::graph_4400_4441(host, embedded_handle).value == 0, "compare string bytes through canonical handles");
		Require(Execute(*vm, {4400, 4461}, {}, {}).value == 0 && generated::graph_4400_4461({}).value == 0,
			"empty string needs no storage");
		Require(Execute(*vm, {4400, 4421}, {}, {}).fault == Fault::Runtime &&
			generated::graph_4400_4421({}).fault == Fault::Runtime, "fail explicitly without storage");

		{
			BytecodeExecution suspended(vm, {4400, 4421}, {}, {}, strings);
			Require(suspended.Resume(host, 2).state == BytecodeRunState::SliceEnded, "suspend string execution");
			read(suspended.Resume(host).result, expected);
		}
		StringStorage foreign;
		NativeHost other{.strings = foreign.Access()};
		Scalar other_id;
		Require(other.strings.Intern(expected, other_id) && other_id != argument &&
			Execute(*vm, {4400, 4401}, std::array{argument}, other).fault == Fault::InvalidArguments &&
			generated::graph_4400_4401(other, argument).fault == Fault::InvalidArguments,
			"reject foreign-domain handles in both backends");
		storage.Reset();
		Scalar fresh;
		Require(strings.Intern(expected, fresh) && fresh != argument && !strings.Read(argument, text),
			"reset invalidates old handles even when a slot is reused");
		const std::string full(MaxScriptStringBytes, 'x');
		Scalar capped;
		foreign.Reset();
		Require(other.strings.Intern(full, capped) && other.strings.Intern(full, other_id) && capped == other_id &&
			!other.strings.Intern("overflow", other_id) && other_id == capped, "allocation budget preserves existing values");

		auto invalid = encoded;
		for (auto& op : invalid.at({4400, 4421}).code)
			if (op.opcode == Opcode::StringConstant)
				op.immediate = -1;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject invalid string constant index");
	}

	void CheckEnums(const std::filesystem::path& samples)
	{
		auto schema = Load(samples / "ControlFlow" / "Enums.bf");
		auto consumer = Load(samples / "ControlFlow" / "EnumConsumer.bf");
		const Source* sources[]{&consumer, &schema};
		constexpr FunctionId echo{4800, 4801}, is_running{4800, 4841}, caller{4900, 4901};
		ProgramIR ir;
		CompileError error;
		Require(Compile(sources, {}, ir, error), "enum declarations resolve across assets in either order");
		const auto type = EnumType(4890);
		Require(ir.functions.at(echo).signature.parameters == std::vector{type} &&
			ir.functions.at(caller).locals.front().initial == 123, "enum signature and synthesized local are nominal");
		std::ostringstream output;
		WriteIR(output, ir);
		Require(output.view().find("enum:4890 18446744073709551615") != std::string_view::npos,
			"IR prints the complete enum case ID");
		const auto bytecode = Encode(ir);
		const auto verified = VerifiedBytecode::Verify(bytecode, {}, error);
		Require(verified.has_value(), "verify enum bytecode");
		const auto forwarded = Execute(*verified, caller, {}, {});
		const auto native = generated::graph_4900_4901({});
		Require(forwarded.fault == Fault::None && native.fault == Fault::None &&
			DecodeU64(forwarded.value) == UINT64_MAX && native.value == forwarded.value,
			"a full-width enum default survives cross-asset call and local initialization");
		const auto idle = std::array{Scalar{123}};
		const auto running = std::array{EncodeU64(UINT64_MAX)};
		const auto compare = [&](const auto& args, generated::Enum_4890 input, Scalar expected) {
			const auto vm = Execute(*verified, is_running, args, {});
			const auto generated_value = generated::graph_4800_4841({}, input);
			Require(vm.fault == Fault::None && generated_value.fault == Fault::None &&
				vm.value == expected && generated_value.value == expected, "VM and native enum equality agree");
		};
		compare(idle, generated::Enum_4890::Case_123, 0);
		compare(running, generated::Enum_4890::Case_18446744073709551615, 1);
		Require(Execute(*verified, echo, std::array{Scalar{124}}, {}).fault == Fault::InvalidArguments &&
			generated::graph_4800_4801({}, static_cast<generated::Enum_4890>(124)).fault == Fault::InvalidArguments,
			"both backends reject an unknown case at entry");

		auto invalid = bytecode;
		for (auto& op : invalid.at(caller).code)
			if (op.opcode == Opcode::EnumConstant)
				op.immediate = 124;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject unknown bytecode enum literal");
		invalid = bytecode;
		invalid.at(is_running).enum_cases.at(type).push_back(123);
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject malformed bytecode enum registry");
		invalid = bytecode;
		invalid.at(caller).enum_cases.at(type).insert(invalid.at(caller).enum_cases.at(type).begin() + 1, 124);
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject inconsistent enum registries");
		auto& pin = schema.graphs.at(4841).nodes.at(4845).pins.at(4847);
		pin.type = "enum:4891";
		Require(!Compile(sources, {}, ir, error) && error.location.node == 4845,
			"types that share their entire representation still cannot be compared");
		pin.type = "enum:4890";
		pin.default_value = "124";
		Require(!Compile(sources, {}, ir, error) && error.location.pin == 4847, "reject unknown authored case");
		pin.default_value = "123";
		auto [it, inserted] = consumer.members.emplace(4890, schema.members.at(4890));
		Require(inserted && !Compile(sources, {}, ir, error) && error.message.find("duplicate project enum") != std::string::npos,
			"enum type IDs must be unique across a project");
	}

	void CheckStructs(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "ControlFlow" / "Structs.bf");
		auto enums = Load(samples / "ControlFlow" / "Enums.bf");
		const Source* sources[]{&source, &enums};
		constexpr auto item = StructType(5290);
		constexpr FunctionId make{5200, 5201}, read{5200, 5221}, label{5200, 5241};
		constexpr FunctionId copy{5200, 5301}, default_item{5200, 5351}, replace{5200, 5361};
		ProgramIR ir;
		CompileError error;
		if (!Compile(sources, {}, ir, error))
			throw std::runtime_error(error.message);
		const auto bytecode = Encode(ir);
		const auto vm = VerifiedBytecode::Verify(bytecode, {}, error);
		Require(vm.has_value(), error.message);

		StringStorage strings, foreign_strings;
		StructStorage structs, foreign;
		const NativeHost host{.strings = strings.Access(), .structs = structs.Access()};
		const auto dual = [&](Scalar value, Fault fault = Fault::None) {
			const auto interpreted = Execute(*vm, read, std::array{value}, host);
			const auto native = generated::graph_5200_5221(host, value);
			Require(interpreted.fault == fault && native.fault == fault && interpreted.value == native.value,
				"VM and generated C++ agree on struct argument validity and field value");
			return native.value;
		};
		for (const std::int32_t count : {-42, 0, 99, INT32_MAX})
		{
			const auto copied = Execute(*vm, copy, std::array{static_cast<Scalar>(count)}, host);
			const auto native_copy = generated::graph_5200_5301(host, count);
			Require(copied.fault == Fault::None && native_copy.fault == Fault::None &&
				copied.value == count && native_copy.value == count,
				"copy retains the original value across a later assignment to its source");
		}
		const auto a = Execute(*vm, make, std::array{Scalar{-12}}, host);
		const auto b = generated::graph_5200_5201(host, -13);
		Require(a.fault == Fault::None && b.fault == Fault::None && dual(a.value) == -12 && dual(b.value) == -13,
			"either backend can consume values from the invocation domain");
		const auto text_vm = Execute(*vm, label, std::array{b.value}, host);
		const auto text_native = generated::graph_5200_5241(host, a.value);
		std::string_view text;
		Require(text_vm.fault == Fault::None && text_native.fault == Fault::None &&
			text_vm.value == text_native.value && host.strings.Read(text_vm.value, text) && text == "Café",
			"field reads preserve immutable UTF-8 bytes");
		const auto d1 = Execute(*vm, default_item, {}, host);
		const auto d2 = generated::graph_5200_5351(host);
		std::span<const StructField> left, right;
		Require(d1.fault == Fault::None && d2.fault == Fault::None &&
			host.structs.Read(item, d1.value, left) && host.structs.Read(item, d2.value, right) &&
			std::ranges::equal(left, right) && left.size() == 3 && left[0].id == 2 && left[0].value == 0 &&
			left[1].id == 10 && left[1].value == 0 && left[2].id == 27 && left[2].value == 123,
			"defaults preserve numeric zero, empty string, and the lowest enum case in stable field order");

		Scalar alternate;
		const std::string_view embedded("x\0y", 3);
		Require(host.strings.Intern(embedded, alternate), "intern replacement with embedded NUL");
		const auto changed_vm = Execute(*vm, replace, std::array{a.value, alternate}, host);
		const auto changed_native = generated::graph_5200_5361(host, a.value, alternate);
		for (const auto result : {changed_vm, changed_native})
		{
			Require(result.fault == Fault::None && result.value != a.value && dual(result.value) == -12,
				"field replacement leaves the original count unchanged");
			std::span<const StructField> changed;
			Require(host.structs.Read(item, result.value, changed) && changed[1].value == alternate &&
				host.strings.Read(changed[1].value, text) && text == embedded && changed[2].value == EncodeU64(UINT64_MAX),
				"replacement preserves exact string bytes and the unchanged enum");
		}
		const auto old_label = generated::graph_5200_5241(host, a.value);
		Require(host.strings.Read(old_label.value, text) && text == "Café", "existing aliases retain their old field");

		StructStorage limited;
		const NativeHost budget{.strings = host.strings, .structs = limited.Access()};
		const auto storage = budget.structs;
		Scalar initial;
		Require(storage.Create(item, left, initial), "create a value in a bounded domain");
		Scalar unused;
		while (storage.Create(item, left, unused))
		{
		}
		const auto exhausted = Execute(*vm, replace, std::array{initial, alternate}, budget);
		const auto exhausted_native = generated::graph_5200_5361(budget, initial, alternate);
		Require(exhausted.fault == Fault::Runtime && exhausted_native.fault == Fault::Runtime &&
			exhausted.location == exhausted_native.location && exhausted.location.node == 5366,
			"replacement budget errors agree at the original node");
		const auto unchanged = Execute(*vm, replace, std::array{initial, Scalar{0}}, budget);
		Require(unchanged.fault == Fault::None && unchanged.value == initial &&
			generated::graph_5200_5361(budget, initial, 0).value == initial, "an identical replacement reuses its input");

		Scalar malformed;
		Require(foreign.Access().Create(item, left, malformed), "create a struct in a foreign domain");
		dual(malformed, Fault::InvalidArguments);
		Require(host.structs.Create(StructType(5291), left, malformed), "create a different nominal struct");
		dual(malformed, Fault::InvalidArguments);
		Require(host.structs.Create(item, left.first(1), malformed), "create a struct with an incomplete layout");
		dual(malformed, Fault::InvalidArguments);
		auto fields = std::vector(left.begin(), left.end());
		fields[2].value = EncodeU64(456);
		Require(host.structs.Create(item, fields, malformed), "create a struct with an invalid host enum field");
		dual(malformed, Fault::InvalidArguments);
		fields[2].value = EncodeU64(UINT64_MAX);
		Require(foreign_strings.Access().Intern("foreign", fields[1].value) &&
			host.structs.Create(item, fields, malformed), "create a struct with a foreign string token");
		dual(malformed, Fault::InvalidArguments);
		structs.Reset();
		dual(a.value, Fault::InvalidArguments);
		Require(Execute(*vm, make, std::array{Scalar{1}}, {.strings = host.strings}).fault == Fault::Runtime &&
			generated::graph_5200_5201({.strings = host.strings}, 1).fault == Fault::Runtime,
			"constructing without a host struct domain fails");

		auto invalid = bytecode;
		for (auto& op : invalid.at(make).code)
			if (op.opcode == Opcode::MakeStruct)
				std::swap(op.arguments[0], op.arguments[1]);
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject reordered constructor operands");
		invalid = bytecode;
		for (auto& op : invalid.at(read).code)
			if (op.opcode == Opcode::GetStructField)
				op.immediate = EncodeU64(10);
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject field reads with the wrong result type");
		invalid = bytecode;
		for (auto& op : invalid.at(replace).code)
			if (op.opcode == Opcode::WithStructField)
				op.z = op.y;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject a replacement with an incompatible operand");

		invalid = bytecode;
		invalid.at(read).struct_layouts.at(item).back().id = 28;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject inconsistent layouts across functions");
		source.graphs.at(read.graph).nodes.at(5225).metadata.at("field") = "99";
		Require(!Compile(sources, {}, ir, error) && error.location.node == 5225 &&
			error.message == "unknown struct field", "reject missing stable field at the source node");
		source.graphs.at(read.graph).nodes.at(5225).metadata.at("field") = "2";
		auto& replacement = source.graphs.at(replace.graph).nodes.at(5366).pins.at(5368);
		replacement.type = "i32";
		Require(!Compile(sources, {}, ir, error) && error.location.pin == 5368,
			"reject a replacement pin with the wrong declared type");
		replacement.type = "string";
		enums.members.emplace(5290, source.members.at(5290));
		Require(!Compile(sources, {}, ir, error) && error.message.find("duplicate project struct") != std::string::npos,
			"reject duplicate project struct IDs");
	}

	void CheckMacros(const std::filesystem::path& samples)
	{
		auto definitions = Load(samples / "ControlFlow" / "Macros.bf");
		auto callers = Load(samples / "ControlFlow" / "MacroUse.bf");
		const Source* sources[]{&callers, &definitions};
		constexpr FunctionId choice{6200, 6201};
		CompileError error;
		ProgramIR ir;
		if (!Compile(sources, {}, ir, error))
			throw std::runtime_error(error.message);
		Require(ir.functions.size() == 1 && ir.functions.contains(choice), "macros have no runtime entry points");
		const auto vm = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(vm.has_value(), error.message);
		for (const auto [choose, accept, amount, expected] : {
			std::array<Scalar, 4>{1, 1, 32, 42}, {1, 0, INT64_MAX, -1}, {0, 1, INT64_MAX, -1}})
		{
			const auto interpreted = Execute(*vm, choice, std::array{choose, accept, amount});
			const auto native = generated::graph_6200_6201({}, choose, accept, amount);
			Require(interpreted.fault == Fault::None && native.fault == Fault::None &&
				interpreted.value == expected && native.value == expected,
				"expanded execution inputs and outputs agree and evaluate values only on the chosen path");
		}
		const auto overflow = Execute(*vm, choice, std::array<Scalar, 3>{1, 1, INT64_MAX});
		const auto native_fault = generated::graph_6200_6201({}, 1, 1, INT64_MAX);
		Require(overflow.fault == Fault::Arithmetic && native_fault.fault == overflow.fault &&
			overflow.location == SourceLocation{choice, 6212, 0} && native_fault.location == overflow.location,
			"a fault in a nested macro maps back to the authored caller in both backends");

		auto& call = callers.graphs.at(choice.graph).nodes.at(6212);
		auto& port = call.pins.at(6216);
		port.type = "i32";
		Require(!Compile(sources, {}, ir, error) && error.location == SourceLocation{choice, 6212, 6216},
			"macro call rejects a pin that disagrees with its declared type");
		port.type = "i64";
		callers.graphs.at(choice.graph).nodes.at(6202).pins.at(6206).type = "i32";
		Require(Compile(sources, {}, ir, error), "macro boundary accepts ordinary safe numeric widening");
		const auto widened = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(widened && Execute(*widened, choice, std::array<Scalar, 3>{1, 1, 32}).value == 42,
			"widening is preserved at the expanded macro boundary");

		auto recursive = call;
		recursive.metadata.erase("asset");
		definitions.graphs.at(6001).nodes.emplace(6212, std::move(recursive));
		const Source* unused_macro[]{&definitions};
		Require(!Compile(unused_macro, {}, ir, error) && error.message == "recursive macro expansion" &&
			error.location == SourceLocation{{6000, 6020}, 6031, 0}, "reject mutually recursive macros even when unused");
	}

	void CheckGenericMacros(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "ControlFlow" / "GenericMacros.bf");
		const Source* inputs[]{&source};
		constexpr FunctionId integer{6400, 6450}, floating{6400, 6470};
		CompileError error;
		ProgramIR ir;
		if (!Compile(inputs, {}, ir, error))
			throw std::runtime_error(error.message);
		const auto vm = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(vm.has_value(), error.message);
		Require(Execute(*vm, integer, std::array<Scalar, 1>{7}).value == 28 &&
			generated::graph_6400_6450({}, 7).value == 28 &&
			Execute(*vm, floating, std::array{EncodeF64(1.25)}).value == EncodeF64(5.0) &&
			generated::graph_6400_6470({}, 1.25).value == EncodeF64(5.0),
			"nested macro chains specialize independently in bytecode and generated code");
		Signature signature;
		Require(DescribeFunction(source, integer.graph, signature, error) &&
			signature == Signature{{ValueType::I32}, ValueType::I32}, "wildcards do not affect the caller signature");
		auto& graph = source.graphs.at(integer.graph);
		auto& call = graph.nodes.at(6454);
		auto& result = graph.nodes.at(6457).pins.at(6459).type;
		Require(call.pins.at(6455).type == "?", "specialization preserves authored wildcard ports");
		result = "i64";
		Require(Compile(inputs, {}, ir, error), "allow safe widening after explicit specialization");
		const auto widened = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(widened && Execute(*widened, integer, std::array<Scalar, 1>{7}).value == 28,
			"specialized wildcard outputs widen to compatible consumer types");
		call.pins.at(6455).type = "i32";
		call.pins.at(6456).type = "i64";
		Require(!Compile(inputs, {}, ir, error) && error.message.find("conflicting explicit macro types") != std::string::npos,
			"reject conflicting explicit types");
		call.pins.at(6455).type = call.pins.at(6456).type = "?";
		graph.nodes.at(6451).pins.at(6453).type = result = "bool";
		Require(!Compile(inputs, {}, ir, error) && error.location.node == 6454 &&
			error.message.find("numeric constraint") != std::string::npos, "reject a type outside the declared constraint");
		std::erase_if(graph.edges, [](Edge edge) { return edge.source != 6452; });
		Require(!Compile(inputs, {}, ir, error) &&
			error.message.find("cannot infer macro type") != std::string::npos, "require type evidence for every specialization");
		source.graphs.at(6401).metadata["constraint.T"] = "unknown";
		Require(!Compile(inputs, {}, ir, error) && error.location.function == FunctionId{6400, 6401},
			"validate unsupported constraints on the definition");
	}

	void CheckGenericFunctions(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "ControlFlow" / "GenericMacros.bf");
		const Source* inputs[]{&source};
		constexpr FunctionId integer{6400, 6490}, floating{6400, 6510}, nested_macro{6400, 6570};
		CompileError error;
		ProgramIR ir;
		if (!Compile(inputs, {}, ir, error))
			throw std::runtime_error(error.message);
		const auto vm = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(vm.has_value(), error.message);
		const auto integer_result = Execute(*vm, integer, std::array<Scalar, 1>{37});
		const auto floating_argument = EncodeF64(1.0000000000000002);
		const auto floating_result = Execute(*vm, floating, std::array{floating_argument});
		const auto nested_result = Execute(*vm, nested_macro, std::array<Scalar, 1>{83});
		Require(integer_result.fault == Fault::None && integer_result.value == 37 &&
			generated::graph_6400_6490({}, 37).value == 37 &&
			floating_result.fault == Fault::None && floating_result.value == floating_argument &&
			generated::graph_6400_6510({}, 1.0000000000000002).value == floating_argument &&
			nested_result.fault == Fault::None && nested_result.value == 83 && generated::graph_6400_6570({}, 83).value == 83,
			"generic function calls infer independent numeric types and preserve nested results in bytecode and generated code");
		Require(ir.functions.contains(integer) && ir.functions.contains(floating) && ir.functions.contains(nested_macro) &&
			!ir.functions.contains({6400, 6480}), "generic function definitions specialize at callers and have no runtime body");
		Require(source.graphs.at(integer.graph).nodes.at(6494).pins.at(6497).type == "?",
			"generic call source retains its wildcard argument type");

		auto invalid = source;
		invalid.graphs.at(integer.graph).nodes.at(6491).pins.at(6493).type = "bool";
		invalid.graphs.at(integer.graph).nodes.at(6501).pins.at(6503).type = "bool";
		const Source* invalid_inputs[]{&invalid};
		Require(!Compile(invalid_inputs, {}, ir, error) && error.message.find("numeric constraint") != std::string::npos,
			"generic function calls enforce the declared type constraint: " + error.message);
	}

	void CheckNestedStructs(const std::filesystem::path& samples)
	{
		auto values = Load(samples / "ControlFlow" / "Structs.bf");
		auto enums = Load(samples / "ControlFlow" / "Enums.bf");
		// Resolve nested types across asset boundaries independently of source ordering.
		enums.members.insert(values.members.extract(5292));
		const Source* sources[]{&values, &enums};
		constexpr auto item = StructType(5290);
		constexpr auto slot = StructType(5292);
		constexpr FunctionId read{5200, 5501}, replace{5200, 5514}, wrapper{5200, 5534}, expanded{5200, 5570};

		ProgramIR ir;
		CompileError error;
		if (!Compile(sources, {}, ir, error))
			throw std::runtime_error(error.message);
		const auto bytecode = Encode(ir);
		const auto vm = VerifiedBytecode::Verify(bytecode, {}, error);
		Require(vm.has_value(), error.message);
		Require(vm->Functions().at(read).struct_layouts.contains(item) &&
			vm->Functions().at(read).enum_cases.contains(EnumType(4890)), "field access includes the transitive layout and enum cases");
		StructStorage structs, foreign;
		StringStorage strings;
		const NativeHost host{.strings = strings.Access(), .structs = structs.Access()};
		const auto interpreted = Execute(*vm, wrapper, {}, host);
		const auto native = generated::graph_5200_5534(host);
		Require(interpreted.fault == Fault::None && native.fault == Fault::None &&
			interpreted.value == 17 && native.value == 17, "nested defaults, reads, and replacements agree across backends");

		wi::scene::Scene object_scene;
		wi::gameplay::TypeRegistry object_registry;
		Require(wi::gameplay::RegisterExampleActorType(object_registry) && object_registry.Freeze(),
			"register managed struct reference actor type");
		wi::gameplay::ObjectRuntime object_runtime(object_scene, object_registry);
		auto managed_target = object_runtime.CreateManagedActor(wi::gameplay::ACTOR_COMPONENT_TYPE, "Nested strong struct target");
		const auto weak_target = EncodeU64(object_runtime.ObjectValue(managed_target.Handle()));
		StrongObjectStorage roots(object_runtime), foreign_roots(object_runtime);
		const auto root_access = roots.Access();
		const auto foreign_access = foreign_roots.Access();
		Scalar strong_target = 0;
		Require(managed_target.IsValid() && root_access.Create(weak_target, strong_target),
			"retain the nested struct target");
		StructStorage strong_structs, foreign_strong_structs;
		const auto link = StructType(5294);
		const auto strong_host = NativeHost{.strings = strings.Access(), .structs = strong_structs.Access(root_access),
			.objects = MakeObjectAccess(object_runtime), .strong_objects = root_access};
		Scalar link_value;
		Require(strong_host.structs.Create(link, std::array{StructField{1, ValueType::StrongObject, strong_target}}, link_value),
			"construct a struct containing a validated strong actor");
		const FunctionId read_link{5200, 5590}, replace_link{5200, 5600};
		const auto read_vm = Execute(*vm, read_link, std::array{link_value}, strong_host);
		const auto read_native = generated::graph_5200_5590(strong_host, link_value);
		Scalar read_weak_vm = 0, read_weak_native = 0;
		Require(read_vm.fault == Fault::None && read_native.fault == Fault::None &&
			read_vm.value == strong_target && read_native.value == strong_target &&
			root_access.ToObject(read_vm.value, read_weak_vm) && read_weak_vm == weak_target &&
			root_access.ToObject(read_native.value, read_weak_native) && read_weak_native == weak_target,
			"VM and native code read a nested strong actor field");
		for (const auto result : {Execute(*vm, replace_link, std::array{link_value, Scalar{0}}, strong_host),
			generated::graph_5200_5600(strong_host, link_value, 0)})
		{
			const auto field = Execute(*vm, read_link, std::array{result.value}, strong_host);
			const auto native_field = generated::graph_5200_5590(strong_host, result.value);
			Require(result.fault == Fault::None && field.fault == Fault::None && native_field.fault == Fault::None &&
				field.value == 0 && native_field.value == 0,
				"VM and native code replace a nested strong actor field with null");
		}
		Scalar foreign_target = 0, foreign_link = 0;
		Require(foreign_access.Create(weak_target, foreign_target) &&
			foreign_strong_structs.Access(foreign_access).Create(link,
				std::array{StructField{1, ValueType::StrongObject, foreign_target}}, foreign_link),
			"construct a foreign struct value in its own strong storage domain");
		Require(Execute(*vm, read_link, std::array{foreign_link}, strong_host).fault == Fault::InvalidArguments &&
			generated::graph_5200_5590(strong_host, foreign_link).fault == Fault::InvalidArguments,
			"both backends reject nested strong tokens from a different invocation domain");

		const auto original = [&](ValueType type) { return FindStructLayout(ir.struct_layouts, type); };
		Scalar before, after, child, leaf;
		Require(host.structs.Default(slot, original, before) &&
			host.structs.Get(slot, before, 1, item, child) &&
			host.structs.Get(item, child, 27, EnumType(4890), leaf) && leaf == EncodeU64(123),
			"nested locals produce the child's enum default");
		const auto replacement = generated::graph_5200_5514(host);
		Require(replacement.fault == Fault::None, "native returns the nested struct");
		after = replacement.value;
		Require(Execute(*vm, read, std::array{before}, host).value == 0 &&
			generated::graph_5200_5501(host, after).value == 17, "existing nested values retain their old fields");

		Signature signature;
		Require(DescribeFunction(values, expanded.graph, signature, error) &&
			signature == Signature{{slot}, slot}, "expanded children do not change the public signature");
		Scalar label, original_slot;
		Require(host.strings.Intern("Café", label) &&
			host.structs.Create(item, std::array{StructField{2, ValueType::I32, 19},
				StructField{10, ValueType::String, label}, StructField{27, EnumType(4890), EncodeU64(UINT64_MAX)}}, child) &&
			host.structs.Create(slot, std::array{StructField{1, item, child}}, original_slot),
			"create an input containing every expanded field type");
		for (const auto result : {Execute(*vm, expanded, std::array{original_slot}, host),
			generated::graph_5200_5570(host, original_slot)})
		{
			Scalar restored, field_value;
			Require(result.fault == Fault::None && host.structs.Get(slot, result.value, 1, item, restored) &&
				host.structs.Get(item, restored, 2, ValueType::I32, field_value) && field_value == 19 &&
				host.structs.Get(item, restored, 10, ValueType::String, field_value) && field_value == label &&
				host.structs.Get(item, restored, 27, EnumType(4890), field_value) && field_value == EncodeU64(UINT64_MAX),
				"nested expansion round-trips numeric, string, and enum fields in both backends");
		}

		Scalar foreign_child, malformed;
		Require(foreign.Access().Default(item, original, foreign_child) &&
			!host.structs.Create(slot, std::array{StructField{1, item, foreign_child}}, malformed),
			"storage rejects nested handles from another invocation");
		Require(host.structs.Create(item, std::array{StructField{2, ValueType::I32, 9}}, child) &&
			host.structs.Create(slot, std::array{StructField{1, item, child}}, malformed), "model a native caller with a malformed child");
		Require(Execute(*vm, read, std::array{malformed}, host).fault == Fault::InvalidArguments &&
			generated::graph_5200_5501(host, malformed).fault == Fault::InvalidArguments,
			"both backends inspect the child's complete layout at the call boundary");

		using Component = wi::gameplay::ActorScriptComponent;
		using Stored = Component::VariableType;
		const auto pair = StructType(5293);
		Component stored;
		const std::vector<Component::StructField> initial_child{{1, Stored::String, 0, "original"}};
		Require(stored.InitializeStruct(1, 5293, {{1, Stored::Struct, 0, {}, 0, 5290, initial_child},
			{2, Stored::Struct, 0, {}, 0, 5290, initial_child}}), "initialize a pair of owned strings");
		Scalar large, repeated;
		Require(strings.Access().Intern(std::string(Component::MaxStringBytes / 2 + 1, 'x'), large) &&
			host.structs.Create(item, std::array{StructField{1, ValueType::String, large}}, child) &&
			host.structs.Create(pair, std::array{StructField{1, item, child}, StructField{2, item, child}}, repeated),
			"create a nested value that shares one large invocation string");
		std::span<const Component::StructField> persisted;
		Require(!StoreActorStruct(stored, 1, pair, repeated, strings.Access(), host.structs) &&
			stored.ReadStruct(1, 5293, persisted) && persisted[0].fields[0].text == "original" &&
			persisted[1].fields[0].text == "original", "the owned byte budget covers all descendants and preserves the previous value");

		auto broken = bytecode;
		broken.at(read).struct_layouts.erase(item);
		Require(!VerifiedBytecode::Verify(std::move(broken), {}, error), "bytecode rejects a missing child definition");
		broken = {{replace, bytecode.at(replace)}};
		broken.at(replace).struct_layouts.at(slot)[0].type = slot;
		Require(!VerifiedBytecode::Verify(std::move(broken), {}, error) && error.message == "invalid bytecode struct nesting",
			"bytecode rejects a recursive layout");
		auto& expanded_graph = values.graphs.at(expanded.graph);
		expanded_graph.edges.push_back({5573, 5580});
		Require(!Compile(sources, {}, ir, error) && error.location.pin == 5580,
			"an expanded input rejects a second producer for its whole value");
		expanded_graph.edges.pop_back();
		auto& count = expanded_graph.nodes.at(5578).pins.at(5582);
		count.type = "bool";
		Require(!Compile(sources, {}, ir, error) && error.location.node == 5578 && error.location.pin == 5582,
			"expanded fields must retain the declared type");
		count.type = "i32";
		auto& count_id = count.metadata.at(StructFieldKey);
		count_id = "10";
		Require(!Compile(sources, {}, ir, error) && error.message == "duplicate expanded struct field",
			"expanded pins reject duplicate stable field IDs");
		count_id = "2";
		std::erase(expanded_graph.edges, Edge{5575, 5582});
		count.default_value = "invalid";
		Require(!Compile(sources, {}, ir, error) && error.location.node == 5578 && error.location.pin == 5582,
			"adapter diagnostics retain the authored node and field pin");
		count.default_value = "0";
		auto& field = enums.members.at(5292).metadata.at("1");
		field = "Item:struct:5292";
		Require(!Compile(sources, {}, ir, error), "source rejects recursive by-value structs");
		field = "Item:struct:9999";
		Require(!Compile(sources, {}, ir, error), "source rejects an undeclared child type");

		StructLayouts excessive;
		for (std::size_t i = 1; i <= MaxStructDepth; ++i)
			excessive[StructType(i)] = {{1, StructType(i + 1), 0}};
		excessive[StructType(MaxStructDepth + 1)] = {{1, ValueType::Bool, 0}};
		Require(!ValidStructLayouts(excessive), "layout validation limits nesting depth");
		excessive.clear();
		excessive[StructType(4)] = {{1, ValueType::Bool, 0}};
		for (Id i = 1; i <= 3; ++i)
			for (Id child_id = 1; child_id <= 17; ++child_id)
				excessive[StructType(i)].push_back({child_id, StructType(i + 1), 0});
		Require(!ValidStructLayouts(excessive), "layout validation limits expanded size even when child types repeat");
	}

	void CheckStringOperations(const std::filesystem::path& samples)
	{
		const auto source = Load(samples / "ControlFlow" / "Strings.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile string operations");
		const auto encoded = Encode(ir);
		const auto vm = VerifiedBytecode::Verify(encoded, {}, error);
		Require(vm.has_value(), "verify string operations");

		StringStorage storage;
		const auto strings = storage.Access();
		const NativeHost host{.strings = strings};
		const auto intern = [&](std::string_view bytes) {
			Scalar value;
			Require(strings.Intern(bytes, value), "intern operand");
			return value;
		};
		const auto concat = [&](Scalar left, Scalar right, Fault fault = Fault::None) {
			const auto interpreted = Execute(*vm, {4400, 4481}, std::array{left, right}, host);
			const auto native = generated::graph_4400_4481(host, left, right);
			Require(interpreted.fault == fault && interpreted.fault == native.fault &&
				interpreted.value == native.value && interpreted.location == native.location, "VM/native concatenation agrees");
			if (fault == Fault::Runtime)
				Require(interpreted.location == SourceLocation{{4400, 4481}, 4486, 4489},
					"string budget fault identifies concatenation output");
			return interpreted.value;
		};
		const auto length = [&](Scalar value, std::int32_t expected) {
			const auto interpreted = Execute(*vm, {4400, 4501}, std::array{value}, host);
			const auto native = generated::graph_4400_4501(host, value);
			Require(interpreted.fault == Fault::None && native.fault == Fault::None &&
				interpreted.value == expected && native.value == expected, "VM/native byte length agrees");
		};
		std::string_view text;
		const auto first = intern("Café");
		const auto second = intern(" λ");
		const auto joined = concat(first, second);
		Require(strings.Read(joined, text) && text == "Café λ" && concat(first, second) == joined,
			"join preserves exact bytes and shares equivalent values");
		Require(concat(0, first) == first && concat(first, 0) == first && concat(0, 0) == 0, "empty string is identity");
		length(joined, 8);
		length(0, 0);
		const auto binary = concat(intern(std::string_view("a\0", 2)), intern("b"));
		Require(strings.Read(binary, text) && text == std::string_view("a\0b", 3), "join retains embedded NUL");
		length(binary, 3);
		const auto literal_vm = Execute(*vm, {4400, 4521}, {}, host);
		const auto literal_native = generated::graph_4400_4521(host);
		Require(literal_vm.fault == Fault::None && literal_native.fault == Fault::None &&
			literal_vm.value == 8 && literal_native.value == 8, "compose the authored string expressions");

		storage.Reset();
		Scalar unchanged = 42;
		std::int32_t size = 42;
		Require(!strings.Concat(0, first, unchanged) && unchanged == 42 && !strings.ByteLength(first, size) && size == 42,
			"stale handles fail without writing output");
		const auto large = intern(std::string(MaxScriptStringBytes - 2, 'x'));
		const auto small = intern("ab");
		concat(large, large, Fault::Runtime);
		concat(large, small, Fault::Runtime);
		length(small, 2);

		storage.Reset();
		const auto a = intern("first");
		const auto b = intern("second");
		const auto existing = intern("firstsecond");
		for (std::size_t i = 0; i < 4093; ++i)
			intern(std::to_string(i));
		Require(concat(a, b) == existing, "a duplicate remains available at the slot limit");
		concat(b, a, Fault::Runtime);

		auto invalid = encoded;
		for (auto& op : invalid.at({4400, 4501}).code)
			if (op.opcode == Opcode::StringByteLength)
				op.y = op.x;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject malformed byte length operand");
		invalid = encoded;
		for (auto& op : invalid.at({4400, 4521}).code)
			if (op.opcode == Opcode::StringConcat)
				op.x = static_cast<Slot>(invalid.at({4400, 4521}).registers.size() - 1);
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject concatenation result of wrong type");
	}

	void CheckRemainderAndNegation(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "WideInteger" / "Arithmetic.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile remainder and negation");
		std::ostringstream description;
		WriteIR(description, ir);
		Require(description.view().find("const i32 -2 @4164/4167") != std::string_view::npos &&
			description.view().find("const f64 -0 @4224/4226") != std::string_view::npos,
			"fold valid remainder and preserve negative floating zero");
		const auto encoded = Encode(ir);
		const auto vm = VerifiedBytecode::Verify(encoded, {}, error);
		Require(vm.has_value(), "verify remainder and negation");
		const auto check = [&](Id graph, std::span<const Scalar> args, RunResult native, Scalar expected,
			SourceLocation fault_at = {}) {
			const auto actual = Execute(*vm, {4000, graph}, args);
			const auto fault = fault_at.node ? Fault::Arithmetic : Fault::None;
			Require(actual.fault == fault && actual.value == expected && actual.fault == native.fault &&
				actual.value == native.value && actual.location == native.location, "VM and native numeric operation result");
			if (fault_at.node)
				Require(actual.location == fault_at, "arithmetic fault identifies original output pin");
		};
		using Args = std::array<Scalar, 2>;
		check(4001, Args{-17, 3}, generated::graph_4000_4001({}, -17, 3), -2);
		check(4001, Args{17, -3}, generated::graph_4000_4001({}, 17, -3), 2);
		check(4001, Args{INT32_MIN, -1}, generated::graph_4000_4001({}, INT32_MIN, -1), 0);
		check(4021, Args{INT64_MIN, -1}, generated::graph_4000_4021({}, INT64_MIN, -1), 0);
		check(4021, Args{INT64_MIN, 3}, generated::graph_4000_4021({}, INT64_MIN, 3), -2);
		check(4041, Args{EncodeU32(UINT32_MAX), 2}, generated::graph_4000_4041({}, UINT32_MAX, 2), 1);
		check(4061, Args{EncodeU64(UINT64_MAX), 11}, generated::graph_4000_4061({}, UINT64_MAX, 11), 4);
		check(4061, Args{EncodeU64(UINT64_MAX), 0}, generated::graph_4000_4061({}, UINT64_MAX, 0), 0,
			{{4000, 4061}, 4066, 4069});
		check(4081, std::array<Scalar, 1>{-17}, generated::graph_4000_4081({}, -17), 17);
		check(4081, std::array<Scalar, 1>{INT32_MIN}, generated::graph_4000_4081({}, INT32_MIN), 0,
			{{4000, 4081}, 4085, 4087});
		check(4101, std::array<Scalar, 1>{INT64_MAX}, generated::graph_4000_4101({}, INT64_MAX), -INT64_MAX);
		check(4101, std::array<Scalar, 1>{INT64_MIN}, generated::graph_4000_4101({}, INT64_MIN), 0,
			{{4000, 4101}, 4105, 4107});
		constexpr std::uint32_t nan32 = 0x7fc00042u, sign32 = UINT32_C(1) << 31;
		constexpr std::uint64_t nan64 = UINT64_C(0x7ff8000000000042), sign64 = UINT64_C(1) << 63;
		check(4121, std::array{EncodeF32(-0.0f)}, generated::graph_4000_4121({}, -0.0f), EncodeF32(0.0f));
		check(4121, std::array{EncodeU32(nan32)}, generated::graph_4000_4121({}, std::bit_cast<float>(nan32)),
			EncodeU32(nan32 ^ sign32));
		check(4141, std::array{EncodeU64(nan64)}, generated::graph_4000_4141({}, std::bit_cast<double>(nan64)),
			EncodeU64(nan64 ^ sign64));
		check(4141, std::array{EncodeF64(-std::numeric_limits<double>::infinity())},
			generated::graph_4000_4141({}, -std::numeric_limits<double>::infinity()),
			EncodeF64(std::numeric_limits<double>::infinity()));
		check(4161, {}, generated::graph_4000_4161({}), -2);
		check(4181, {}, generated::graph_4000_4181({}), 0, {{4000, 4181}, 4184, 4187});
		check(4201, {}, generated::graph_4000_4201({}), 0, {{4000, 4201}, 4204, 4206});
		check(4221, {}, generated::graph_4000_4221({}), EncodeF64(-0.0));

		std::mt19937_64 random(0x52454d);
		for (int i = 0; i < 128; ++i)
		{
			const std::uint64_t a = random();
			const std::uint64_t b = random() | 1;
			check(4061, Args{EncodeU64(a), EncodeU64(b)}, generated::graph_4000_4061({}, a, b), EncodeU64(a % b));
		}

		auto invalid = encoded;
		for (auto& op : invalid.at({4000, 4041}).code)
			if (op.opcode == Opcode::Remainder)
				op.opcode = Opcode::Negate;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "verifier rejects unsigned negation");
		invalid = encoded;
		for (auto& op : invalid.at({4000, 4141}).code)
			if (op.opcode == Opcode::Negate)
			{
				op.opcode = Opcode::Remainder;
				op.z = op.y;
			}
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "verifier rejects floating remainder");
		for (auto& [node_id, node] : source.graphs.at(4081).nodes)
			for (auto& [pin_id, pin] : node.pins)
				if (pin.type == "i32")
					pin.type = "u32";
		Require(!Compile(inputs, {}, ir, error) && error.location.node == 4085, "compiler rejects unsigned negation");
	}

	void CheckPredicates(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "ControlFlow" / "Predicates.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile Boolean operations and comparisons");
		std::ostringstream description;
		WriteIR(description, ir);
		Require(description.view().find("const bool 0 @3958/3960") != std::string_view::npos,
			"fold Boolean negation of a constant comparison");
		const auto encoded = Encode(ir);
		const auto verified = VerifiedBytecode::Verify(encoded, {}, error);
		Require(verified.has_value(), "verify predicate bytecode");
		const auto check = [&](Id id, std::span<const Scalar> args, RunResult native, bool expected) {
			const auto vm = Execute(*verified, {3700, id}, args);
			Require(vm.fault == Fault::None && vm.value == expected && vm.fault == native.fault &&
				vm.value == native.value, "predicate matches expected VM and native result");
		};
		for (bool left : {false, true})
		{
			check(3901, std::array<Scalar, 1>{left}, generated::graph_3700_3901({}, left), !left);
			for (bool right : {false, true})
			{
				const std::array<Scalar, 2> args{left, right};
				check(3701, args, generated::graph_3700_3701({}, left, right), left && right);
				check(3721, args, generated::graph_3700_3721({}, left, right), left || right);
				check(3741, args, generated::graph_3700_3741({}, left, right), left != right);
				check(3761, args, generated::graph_3700_3761({}, left, right), left == right);
			}
		}
		const double nan = std::numeric_limits<double>::quiet_NaN();
		const float nan32 = std::numeric_limits<float>::quiet_NaN();
		const auto f64 = [](double a, double b) { return std::array{EncodeF64(a), EncodeF64(b)}; };
		const auto f32 = [](float a, float b) { return std::array{EncodeF32(a), EncodeF32(b)}; };
		check(3781, f64(nan, nan), generated::graph_3700_3781({}, nan, nan), true);
		check(3781, f64(-0.0, 0.0), generated::graph_3700_3781({}, -0.0, 0.0), false);
		check(3801, f64(0.0, nan), generated::graph_3700_3801({}, 0.0, nan), false);
		check(3801, f64(-0.0, 0.0), generated::graph_3700_3801({}, -0.0, 0.0), true);
		check(3821, std::array{EncodeU64(UINT64_MAX), Scalar{1}}, generated::graph_3700_3821({}, UINT64_MAX, 1), true);
		check(3841, f32(nan32, 0.0f), generated::graph_3700_3841({}, nan32, 0.0f), false);
		check(3841, f32(1.0f, 1.0f), generated::graph_3700_3841({}, 1.0f, 1.0f), true);
		check(3861, f32(nan32, nan32), generated::graph_3700_3861({}, nan32, nan32), false);
		check(3861, f32(0.0f, -0.0f), generated::graph_3700_3861({}, 0.0f, -0.0f), true);
		check(3881, f64(nan, 1.0), generated::graph_3700_3881({}, nan, 1.0), false);
		check(3881, f64(-1.0, 1.0), generated::graph_3700_3881({}, -1.0, 1.0), true);
		check(3921, std::array<Scalar, 2>{true, 2}, generated::graph_3700_3921({}, true, 2), true);
		check(3951, {}, generated::graph_3700_3951({}), false);
		const auto eager = Execute(*verified, {3700, 3921}, std::array<Scalar, 2>{false, 0});
		const auto native = generated::graph_3700_3921({}, false, 0);
		Require(eager.fault == Fault::Arithmetic && eager.fault == native.fault &&
			eager.location == native.location && eager.location == SourceLocation{{3700, 3921}, 3926, 3929},
			"Boolean AND evaluates a faulting right operand even when the left is false");

		auto invalid = encoded;
		for (auto& op : invalid.at({3700, 3701}).code)
			if (op.opcode == Opcode::Predicate)
				op.binary = Binary::Less;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject order comparison on Boolean registers");
		invalid = encoded;
		for (auto& op : invalid.at({3700, 3801}).code)
			if (op.opcode == Opcode::Predicate)
				op.binary = Binary::BoolAnd;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error), "reject Boolean logic on numeric registers");
		auto& bad = source.graphs.at(3701).nodes.at(3706);
		bad.operation = "less";
		Require(!Compile(inputs, {}, ir, error) && error.location.node == 3706, "compiler rejects Boolean order");
	}

	void CheckRecoverableConversion(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "ControlFlow" / "Recover.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile recoverable conversions");
		std::ostringstream description;
		WriteIR(description, ir);
		Require(description.view().find("try_convert %0 -> local 0 success 2 failure 3 @3308/3310") != std::string_view::npos,
			"IR records both branches and the conversion input");
		const auto encoded = Encode(ir);
		auto verified = VerifiedBytecode::Verify(encoded, {}, error);
		Require(verified.has_value(), "verify conversion branches");
		auto program = std::make_shared<const VerifiedBytecode>(std::move(*verified));
		const auto compare = [&](double input, Scalar expected, bool takes_success) {
			const std::array args{EncodeF64(input)};
			BytecodeExecution execution(program, {3300, 3301}, args);
			const BytecodeBreakpoint before_conversion{nullptr, [](void*, const BytecodeFrameView& frame) noexcept {
				return frame.location.node == 3308 && frame.location.pin == 3310;
			}};
			Require(execution.Resume({}, SIZE_MAX, before_conversion).state == BytecodeRunState::Paused &&
				execution.Inspect()->locals[0] == 17, "debugger pauses before any destination write");
			Require(execution.Resume({}, 1, before_conversion).state == BytecodeRunState::SliceEnded &&
				execution.Inspect()->locals[0] == (takes_success ? expected : 17), "only success commits the new value");
			const auto vm = execution.Resume().result;
			const auto native = generated::graph_3300_3301({}, input);
			Require(vm.fault == Fault::None && native.fault == Fault::None && vm.value == expected &&
				native.value == expected && vm.location == native.location &&
				vm.location.node == (takes_success ? 3313 : 3316), "both backends reach the correct recovery branch");
		};
		compare(42.75, 42, true);
		compare(-2147483648.0, INT32_MIN, true);
		compare(2147483648.0, -17, false);
		compare(std::numeric_limits<double>::infinity(), -17, false);
		compare(std::numeric_limits<double>::quiet_NaN(), -17, false);
		const std::array negative{Scalar{-1}};
		const auto fallback = Execute(*program, {3300, 3341}, negative);
		Require(fallback.fault == Fault::None && DecodeU64(fallback.value) == UINT64_MAX &&
			generated::graph_3300_3341({}, -1).value == fallback.value, "merged branch keeps a full-width fallback");

		auto invalid = encoded;
		for (auto& op : invalid.at({3300, 3301}).code)
			if (op.opcode == Opcode::TryConvert)
				op.destination_local = NoSlot;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error) && error.location.pin == 3310,
			"verifier rejects an invalid result local");
		invalid = encoded;
		for (auto& op : invalid.at({3300, 3301}).code)
			if (op.opcode == Opcode::TryConvert)
				op.z = NoSlot;
		Require(!VerifiedBytecode::Verify(std::move(invalid), {}, error) && error.location.pin == 3310,
			"verifier checks the failure target");
		auto& graph = source.graphs.at(3301);
		graph.nodes.at(3308).metadata.at("result") = "3313";
		Require(!Compile(inputs, {}, ir, error) && error.location.pin == 3310, "compiler requires a typed result local");
		graph.nodes.at(3308).metadata.at("result") = "3305";
		std::erase(graph.edges, Edge{3312, 3317});
		Require(!Compile(inputs, {}, ir, error) && error.location.pin == 3312, "compiler requires a wired failure output");
	}

	void CheckRecoverableNativeCall(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "ControlFlow" / "Recover.bf");
		auto& call = source.graphs.at(3301).nodes.at(3308);
		call.operation = "try_native";
		call.metadata["type"] = "9001";
		call.metadata["member"] = "9002";
		call.metadata["result"] = "3305";
		call.pins.at(3310).name = "arg0";
		const Source* inputs[]{&source};
		BindingSignatures bindings{{BindingId{9001, 9002}, Signature{{ValueType::F64}, ValueType::I32}}};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, bindings, ir, error), error.message);
		std::ostringstream description;
		WriteIR(description, ir);
		Require(description.view().find("try_native 9001/9002 %0 -> local 0 success 2 failure 3") != std::string_view::npos,
			"IR records native binding, result local and both control-flow targets");
		const auto encoded = Encode(ir);
		auto verified = VerifiedBytecode::Verify(encoded, bindings, error);
		Require(verified.has_value(), error.message);
		struct NativeState { std::size_t calls = 0; } state;
		NativeHost host{&state, [](void* context, BindingId binding, std::span<const Scalar> arguments,
			Scalar& result) noexcept {
			auto& state = *static_cast<NativeState*>(context);
			++state.calls;
			if (binding != BindingId{9001, 9002} || arguments.size() != 1 || DecodeF64(arguments[0]) < 0)
				return false;
			result = 42;
			return true;
		}};
		const auto success = Execute(*verified, {3300, 3301}, std::array{EncodeF64(2.0)}, host);
		const auto failure = Execute(*verified, {3300, 3301}, std::array{EncodeF64(-1.0)}, host);
		Require(success.fault == Fault::None && success.value == 42 && success.location.node == 3313 &&
			failure.fault == Fault::None && failure.value == -17 && failure.location.node == 3316 &&
			state.calls == 2, "VM routes a failed native binding to recovery and commits results only on success");

		std::ostringstream generated;
		WriteCpp(generated, ir, false);
		const auto binding_call = generated.view().find("host.call && host.call(host.context,{9001ULL,9002ULL},args,value)");
		const auto failure_branch = generated.view().find("if (!success) goto b", binding_call);
		const auto result_commit = generated.view().find("l0 = ", failure_branch);
		Require(binding_call != std::string_view::npos && failure_branch != std::string_view::npos &&
			result_commit != std::string_view::npos,
			"native C++ emission branches on binding failure before committing the result local");

		auto invalid = encoded;
		for (auto& op : invalid.at({3300, 3301}).code)
			if (op.opcode == Opcode::TryNative)
				op.z = NoSlot;
		Require(!VerifiedBytecode::Verify(std::move(invalid), bindings, error),
			"bytecode verifier rejects a missing recoverable-call failure target");
		auto missing_failure = source;
		std::erase(missing_failure.graphs.at(3301).edges, Edge{3312, 3317});
		const Source* malformed_inputs[]{&missing_failure};
		Require(!Compile(malformed_inputs, bindings, ir, error) && error.location.pin == 3312,
			"compiler requires a wired native-call failure output");
	}

	void CheckRecoverableNativeBackends(const std::filesystem::path& samples, const wi::gameplay::TypeRegistry& registry)
	{
		auto source = Load(samples / "Actor" / "Boost.bf");
		const Source* inputs[]{&source};
		const std::array receivers{wi::gameplay::ACTOR_COMPONENT_TYPE};
		auto bindings = ExportActorBindings(registry, receivers);
		Require(ExtendScriptVariableBindings(inputs, bindings), "export script-variable bindings for native recovery fixture");
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, bindings, ir, error), error.message);
		auto verified = VerifiedBytecode::Verify(Encode(ir), bindings, error);
		Require(verified.has_value(), error.message);
		struct NativeState { bool succeeds = false; } state;
		const NativeHost host{&state, [](void* context, BindingId binding, std::span<const Scalar> arguments,
			Scalar&) noexcept {
			const auto& state = *static_cast<const NativeState*>(context);
			return binding == BindingId{wi::gameplay::ACTOR_COMPONENT_TYPE,
				wi::gameplay::ACTOR_BOOST_SPEED_FUNCTION} && arguments.empty() &&
				state.succeeds;
		}};
		for (const bool succeeds : {false, true})
		{
			state.succeeds = succeeds;
			const auto vm = Execute(*verified, {300, 580}, {}, host);
			const auto native = generated::graph_300_580(host);
			const Id expected_node = succeeds ? 587 : 589;
			Require(vm.fault == Fault::None && native.fault == Fault::None && vm.location == native.location &&
				vm.location.node == expected_node,
				"registered native call failure and success agree between bytecode and generated C++");
		}
	}

	void CheckRecoverableFunctionCall(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "ControlFlow" / "Recover.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), error.message);
		std::ostringstream description;
		WriteIR(description, ir);
		Require(description.view().find("try_call 3300/3401 %0 -> local 0 success 2 failure 3") != std::string_view::npos,
			"IR records the recoverable function call and both branches");
		auto malformed_target = Encode(ir);
		for (auto& op : malformed_target.at({3300, 3361}).code)
			if (op.opcode == Opcode::TryCall)
			{
				op.callee.graph = 9999;
				break;
			}
		Require(!VerifiedBytecode::Verify(std::move(malformed_target), {}, error),
			"bytecode verifier rejects an unresolved recoverable call target");
		auto malformed_branch = Encode(ir);
		for (auto& op : malformed_branch.at({3300, 3361}).code)
			if (op.opcode == Opcode::TryCall)
			{
				op.z = 9999;
				break;
			}
		Require(!VerifiedBytecode::Verify(std::move(malformed_branch), {}, error),
			"bytecode verifier rejects an invalid recoverable call branch");
		auto verified = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(verified.has_value(), error.message);
		const auto check = [&](Scalar divisor, Scalar expected, Id expected_node, Limits limits = {}) {
			const std::array arguments{divisor};
			const auto direct = Execute(*verified, {3300, 3381}, arguments);
			const auto vm = Execute(*verified, {3300, 3361}, arguments, {}, limits);
			const auto native = generated::graph_3300_3361({}, static_cast<std::int32_t>(divisor));
			Require(vm.fault == Fault::None && native.fault == Fault::None && vm.value == expected &&
				native.value == expected && vm.location == native.location && vm.location.node == expected_node,
				"VM/native try-call mismatch (input " + std::to_string(divisor) + ", vm fault/value/node " +
				std::to_string(static_cast<unsigned>(vm.fault)) + "/" + std::to_string(vm.value) + "/" +
				std::to_string(vm.location.node) + ", direct callee fault/value/node " +
				std::to_string(static_cast<unsigned>(direct.fault)) + "/" + std::to_string(direct.value) + "/" +
				std::to_string(direct.location.node) + ", native fault/value/node " +
				std::to_string(static_cast<unsigned>(native.fault)) + "/" + std::to_string(native.value) + "/" +
				std::to_string(native.location.node) + ")");
		};
		check(2, 5, 3373);
		check(0, -17, 3376);
		struct PatchedCall { bool fails = false; } patched;
		const ScriptDispatch dispatch{&patched, [](void* context, FunctionId callee, const Scalar* arguments,
			std::size_t count, SourceLocation) noexcept {
			auto& state = *static_cast<PatchedCall*>(context);
			if (callee != FunctionId{3300, 3401} || count != 1)
				return RunResult{Fault::Runtime};
			return state.fails ? RunResult{Fault::Arithmetic} : RunResult{Fault::None, 10 / arguments[0]};
		}};
		for (const bool fails : {false, true})
		{
			patched.fails = fails;
			const std::array arguments{Scalar{2}};
			const auto routed = Execute(*verified, {3300, 3361}, arguments, {}, {}, dispatch);
			Require(routed.fault == Fault::None && routed.value == (fails ? -17 : 5) &&
				routed.location.node == (fails ? 3376 : 3373),
				"try_call routes Debug native-dispatch success and faults through the matching branch");
		}
		const std::array arguments{Scalar{2}};
		const auto limited = Execute(*verified, {3300, 3361}, arguments, {}, {.frames = 1});
		Require(limited.fault == Fault::None && limited.value == -17 && limited.location.node == 3376,
			"try_call routes a frame-limit failure to its fallback branch");

		BytecodeExecution resumed(std::make_shared<const VerifiedBytecode>(std::move(*verified)),
			{3300, 3361}, std::array<Scalar, 1>{0});
		const auto caught = resumed.Resume({}, SIZE_MAX);
		Require(caught.state == BytecodeRunState::SliceEnded && resumed.FrameCount() == 1,
			"resumable VM yields after unwinding a caught callee fault");
		const auto recovered = resumed.Resume({}, SIZE_MAX);
		Require(recovered.state == BytecodeRunState::Complete && recovered.result.fault == Fault::None &&
			recovered.result.value == -17 && recovered.result.location.node == 3376,
			"resuming continues at the caller failure branch after a caught fault");
	}

	void CheckWidening(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "WideInteger" / "Widen.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile implicit widening graph");
		std::ostringstream description;
		WriteIR(description, ir);
		Require(description.view().find("widen f32 %0 to f64 @3105/3107") != std::string_view::npos,
			"widening records the consumer pin");
		auto encoded = Encode(ir);
		const auto verified = VerifiedBytecode::Verify(encoded, {}, error);
		Require(verified.has_value(), "verify typed widening bytecode");
		const auto compare = [&](Id graph, Scalar input, RunResult native, Scalar expected) {
			const auto vm = Execute(*verified, {3000, graph}, std::array{input});
			Require(vm.fault == Fault::None && native.fault == Fault::None &&
				vm.value == expected && native.value == expected, "implicit widening backend parity");
		};
		compare(3001, INT32_MIN, generated::graph_3000_3001({}, INT32_MIN), INT32_MIN);
		compare(3021, INT32_MIN, generated::graph_3000_3021({}, INT32_MIN), EncodeF64(INT32_MIN));
		const auto upper = EncodeU32(UINT32_MAX);
		compare(3041, upper, generated::graph_3000_3041({}, UINT32_MAX), UINT32_MAX);
		compare(3061, upper, generated::graph_3000_3061({}, UINT32_MAX), EncodeU64(UINT32_MAX));
		compare(3081, upper, generated::graph_3000_3081({}, UINT32_MAX), EncodeF64(UINT32_MAX));
		for (float value : {-0.0f, std::numeric_limits<float>::denorm_min(), std::numeric_limits<float>::infinity()})
			compare(3101, EncodeF32(value), generated::graph_3000_3101({}, value), EncodeF64(value));
		const auto nan = std::numeric_limits<float>::quiet_NaN();
		const auto vm_nan = Execute(*verified, {3000, 3101}, std::array{EncodeF32(nan)});
		const auto native_nan = generated::graph_3000_3101({}, nan);
		Require(vm_nan.fault == Fault::None && native_nan.fault == Fault::None &&
			std::isnan(DecodeF64(vm_nan.value)) && std::isnan(DecodeF64(native_nan.value)), "widen a NaN as a NaN");
		const auto shared_vm = Execute(*verified, {3000, 3141});
		const auto shared_native = generated::graph_3000_3141({});
		Require(shared_vm.fault == Fault::None && shared_native.fault == Fault::None &&
			shared_vm.value == UINT32_MAX && shared_native.value == UINT32_MAX,
			"one producer widens separately for two argument types");

		auto& bad = encoded.at({3000, 3081});
		bad.signature.result = bad.registers.back() = ValueType::F32;
		Require(!VerifiedBytecode::Verify(std::move(encoded), {}, error), "bytecode rejects implicit rounding");
		source.graphs.at(3081).nodes.at(3085).pins.at(3087).type = "f32";
		Require(!Compile(inputs, {}, ir, error) && error.location.pin == 3087, "compiler rejects implicit rounding");
		Require(!CanConnectPinTypes("i32", "u64") && !CanConnectPinTypes("u64", "f64") &&
			!CanConnectPinTypes("f64", "f32") && !CanConnectPinTypes("bool", "i64"),
			"editor rejects unsafe or nonnumeric implicit conversion");
	}

	void CheckWideIntegers(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "WideInteger" / "Values.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile wide integer graphs");
		auto bytecode = Encode(ir);
		const auto verified = VerifiedBytecode::Verify(bytecode, {}, error);
		Require(verified.has_value(), "verify wide integer bytecode");
		const auto check = [&](Id graph, std::span<const Scalar> args, RunResult native,
			Scalar expected, Fault fault = Fault::None) {
			const auto vm = Execute(*verified, {2000, graph}, args);
			Require(vm.fault == fault && native.fault == fault && vm.value == expected &&
				native.value == expected && vm.location == native.location, "wide integer execution or source locations differ");
		};
		const auto signed_case = [&](Id graph, auto native, Scalar a, Scalar b, Scalar result, Fault fault = Fault::None) {
			check(graph, std::array{a, b}, native({}, a, b, 0, 0), result, fault);
		};
		const auto unsigned_case = [&](Id graph, auto native, std::uint64_t a, std::uint64_t b,
			std::uint64_t result, Fault fault = Fault::None) {
			check(graph, std::array{EncodeU64(a), EncodeU64(b)}, native({}, a, b, 0, 0), EncodeU64(result), fault);
		};
		constexpr Scalar min = INT64_MIN, max = INT64_MAX;
		constexpr std::uint64_t top = UINT64_MAX;
		signed_case(2001, generated::graph_2000_2001, max - 1, 1, max);
		signed_case(2001, generated::graph_2000_2001, max, 1, 0, Fault::Arithmetic);
		signed_case(2001, generated::graph_2000_2001, min, -1, 0, Fault::Arithmetic);
		signed_case(2021, generated::graph_2000_2021, min, 1, 0, Fault::Arithmetic);
		signed_case(2021, generated::graph_2000_2021, -1, min, max);
		signed_case(2041, generated::graph_2000_2041, min, -1, 0, Fault::Arithmetic);
		signed_case(2041, generated::graph_2000_2041, min / 2, 2, min);
		signed_case(2061, generated::graph_2000_2061, min, -1, 0, Fault::Arithmetic);
		signed_case(2061, generated::graph_2000_2061, -7, 2, -3);
		signed_case(2081, generated::graph_2000_2081, min, min, 1);
		signed_case(2101, generated::graph_2000_2101, min, max, 1);
		unsigned_case(2201, generated::graph_2000_2201, top, 1, 0, Fault::Arithmetic);
		unsigned_case(2221, generated::graph_2000_2221, 0, 1, 0, Fault::Arithmetic);
		unsigned_case(2221, generated::graph_2000_2221, top, 1, top - 1);
		unsigned_case(2241, generated::graph_2000_2241, top, 2, 0, Fault::Arithmetic);
		unsigned_case(2241, generated::graph_2000_2241, top, 1, top);
		unsigned_case(2261, generated::graph_2000_2261, top, 0, 0, Fault::Arithmetic);
		unsigned_case(2261, generated::graph_2000_2261, top, 2, top / 2);
		unsigned_case(2281, generated::graph_2000_2281, top, top, 1);
		unsigned_case(2301, generated::graph_2000_2301, max, std::uint64_t{1} << 63, 1);
		unsigned_case(2321, generated::graph_2000_2321, top - 1, 1, top);
		check(2461, {}, generated::graph_2000_2461({}), min);

		check(2341, std::array{EncodeU64(top)}, generated::graph_2000_2341({}, top), 0, Fault::Arithmetic);
		check(2361, std::array{Scalar(-1)}, generated::graph_2000_2361({}, -1), 0, Fault::Arithmetic);
		check(2381, std::array{EncodeU64(top)}, generated::graph_2000_2381({}, top), EncodeF64(0x1p64));
		check(2401, std::array{EncodeF64(0x1p64)}, generated::graph_2000_2401({}, 0x1p64), 0, Fault::Arithmetic);
		check(2401, std::array{EncodeF64(0x1p64 - 2048)}, generated::graph_2000_2401({}, 0x1p64 - 2048),
			EncodeU64(top - 2047));
		check(2421, std::array{EncodeF64(0x1p63)}, generated::graph_2000_2421({}, 0x1p63), 0, Fault::Arithmetic);
		check(2421, std::array{EncodeF64(-0x1p63)}, generated::graph_2000_2421({}, -0x1p63), min);
		constexpr Scalar round_once = (INT64_C(1) << 62) + (INT64_C(1) << 38) + 1;
		check(2441, std::array{round_once}, generated::graph_2000_2441({}, round_once),
			EncodeF32(std::nextafter(0x1p62f, std::numeric_limits<float>::infinity())));

		for (auto& op : bytecode.at({2000, 2001}).code)
			if (op.opcode == Opcode::I64Add)
				op.opcode = Opcode::I32Add;
		Require(!VerifiedBytecode::Verify(std::move(bytecode), {}, error), "reject a narrow opcode for wide integers");
		source.graphs.at(2461).nodes.at(2464).pins.at(2466).default_value = "-9223372036854775809";
		Require(!Compile(inputs, {}, ir, error) && error.location.pin == 2466, "reject a signed literal below the minimum");
	}

	void CheckNumericConversions(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "Unsigned" / "Conversions.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile all six numeric conversions");
		std::ostringstream output;
		WriteIR(output, ir);
		Require(output.view().find("convert f32 %0 to u32 @1105/1107") != std::string_view::npos,
			"IR reports conversion types and source");
		const auto encoded = Encode(ir);
		const auto verified = VerifiedBytecode::Verify(encoded, {}, error);
		Require(verified.has_value(), "verify conversion bytecode");

		const auto check = [&](Id graph, Scalar input, RunResult native, Scalar expected, Fault fault = Fault::None) {
			const auto vm = Execute(*verified, {1000, graph}, std::span<const Scalar>(&input, 1));
			Require(vm.fault == native.fault && vm.value == native.value && vm.location == native.location,
				"conversion in VM and AOT disagrees");
			Require(vm.fault == fault && vm.value == expected, "conversion returned an unexpected result");
			if (fault != Fault::None)
				Require(vm.location == SourceLocation{{1000, graph}, graph + 4, graph + 6}, "conversion fault source");
		};
		const auto max_i = std::numeric_limits<std::int32_t>::max();
		const auto min_i = std::numeric_limits<std::int32_t>::min();
		const auto max_u = std::numeric_limits<std::uint32_t>::max();
		check(1001, max_i, generated::graph_1000_1001({}, max_i), EncodeU32(max_i));
		check(1001, -1, generated::graph_1000_1001({}, -1), 0, Fault::Arithmetic);
		check(1021, EncodeU32(max_i), generated::graph_1000_1021({}, max_i), max_i);
		check(1021, EncodeU32(max_u), generated::graph_1000_1021({}, max_u), 0, Fault::Arithmetic);
		check(1041, 16777217, generated::graph_1000_1041({}, 16777217), EncodeF32(16777216.0f));
		check(1061, EncodeU32(max_u), generated::graph_1000_1061({}, max_u), EncodeF32(4294967296.0f));
		check(1081, EncodeF32(-1.75f), generated::graph_1000_1081({}, -1.75f), -1);
		check(1081, EncodeF32(-2147483648.0f), generated::graph_1000_1081({}, -2147483648.0f), min_i);
		check(1081, EncodeF32(2147483648.0f), generated::graph_1000_1081({}, 2147483648.0f), 0, Fault::Arithmetic);
		check(1101, EncodeF32(-0.75f), generated::graph_1000_1101({}, -0.75f), EncodeU32(0));
		check(1101, EncodeF32(-0.0f), generated::graph_1000_1101({}, -0.0f), EncodeU32(0));
		check(1101, EncodeF32(4294967040.0f), generated::graph_1000_1101({}, 4294967040.0f), EncodeU32(4294967040u));
		for (float invalid : {-1.0f, 4294967296.0f, std::numeric_limits<float>::infinity(),
			std::numeric_limits<float>::quiet_NaN()})
			check(1101, EncodeF32(invalid), generated::graph_1000_1101({}, invalid), 0, Fault::Arithmetic);

		auto malformed = encoded;
		auto& body = malformed.at({1000, 1001});
		body.registers[0] = body.signature.parameters[0] = ValueType::Bool;
		Require(!VerifiedBytecode::Verify(std::move(malformed), {}, error), "boolean conversion bytecode is rejected");
		malformed = encoded;
		for (auto& op : malformed.at({1000, 1001}).code)
			if (op.opcode == Opcode::Convert)
				op.y = NoSlot;
		Require(!VerifiedBytecode::Verify(std::move(malformed), {}, error), "out-of-range conversion input is rejected");

		auto& graph = source.graphs.at(1001);
		graph.nodes.at(1002).pins.at(1004).type = "bool";
		graph.nodes.at(1005).pins.at(1006).type = "bool";
		Require(!Compile(inputs, {}, ir, error) && error.location.pin == 1007, "boolean conversion source is rejected");
		graph.nodes.at(1002).pins.at(1004).type = "i32";
		graph.nodes.at(1005).pins.at(1006).type = "i32";
		Node reverse{"convert", {}, {}};
		reverse.pins.emplace(1201, Pin{PinKind::DataIn, "input", "u32", "", {}});
		reverse.pins.emplace(1202, Pin{PinKind::DataOut, "value", "i32", "", {}});
		graph.nodes.emplace(1200, std::move(reverse));
		std::erase(graph.edges, Edge{1004, 1006});
		graph.edges.push_back({1007, 1201});
		graph.edges.push_back({1202, 1006});
		Require(!Compile(inputs, {}, ir, error) && error.message == "data dependency cycle",
			"conversion nodes participate in data cycle checking");
	}

	void CheckParameterDefaults(const std::filesystem::path& samples)
	{
		auto source = Load(samples / "ControlFlow" / "Defaults.bf");
		const Source* inputs[]{&source};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error), "compile functions with default parameters");
		const auto verified = VerifiedBytecode::Verify(Encode(ir), {}, error);
		Require(verified.has_value(), "verify calls with filled defaults");
		const auto check = [&](Id graph, RunResult native, std::uint32_t result) {
			const auto interpreted = Execute(*verified, {1300, graph});
			Require(native.fault == Fault::None && interpreted.fault == Fault::None &&
				native.value == interpreted.value && DecodeU32(native.value) == result, "default argument execution");
		};
		check(1341, generated::graph_1300_1341({}), 42);
		check(1381, generated::graph_1300_1381({}), 43);
		Require(Execute(*verified, {1300, 1301}).fault == Fault::InvalidArguments,
			"direct VM entries still require a complete typed argument list");

		auto& parameters = source.graphs.at(1301).nodes.at(1302).pins;
		parameters.at(1305).metadata[ParameterDefaultKey] = "11";
		ProgramIR edited;
		Require(Compile(inputs, {}, edited, error), "change a parameter default");
		Require(ir.functions.at({1300, 1301}) == edited.functions.at({1300, 1301}) &&
			ir.functions.at({1300, 1381}) == edited.functions.at({1300, 1381}) &&
			ir.functions.at({1300, 1341}) != edited.functions.at({1300, 1341}),
			"only the caller inheriting the changed value has different IR");
		auto& override_call = source.graphs.at(1381);
		override_call.edges.push_back({1386, 1391});
		Require(Compile(inputs, {}, edited, error), "compile a wired override");
		const auto wired = VerifiedBytecode::Verify(Encode(edited), {}, error);
		Require(wired.has_value(), "verify wired override");
		const auto overridden = Execute(*wired, {1300, 1381});
		Require(overridden.fault == Fault::None && DecodeU32(overridden.value) == 35,
			"wired value overrides the pin literal and declared default");
		override_call.edges.pop_back();
		parameters.at(1305).metadata[ParameterDefaultKey] = "-1";
		Require(!Compile(inputs, {}, edited, error) && error.location.pin == 1305 &&
			error.message == "invalid parameter default literal", "reject a bad default at the declaration");
		parameters.at(1305).metadata[ParameterDefaultKey] = "7";
		parameters.at(1306).metadata.erase(ParameterDefaultKey);
		Require(!Compile(inputs, {}, edited, error) && error.location.pin == 1306 &&
			error.message == "required parameter follows a default parameter", "default parameters must be trailing");
		parameters.at(1305).metadata.erase(ParameterDefaultKey);
		Require(!Compile(inputs, {}, edited, error) && error.location.node == 1347 &&
			error.message == "expected u32 input arg1", "omission of a required argument is an error");
	}

	void CheckEngineBinding(const std::filesystem::path& samples)
	{
		using namespace wi::gameplay;
		TypeRegistry registry;
		TypeDescriptor native_derived;
		native_derived.id = SCRIPT_NATIVE_DERIVED_TYPE;
		native_derived.name = "bitforge.tests.CompilerVMNativeDerivedActor";
		native_derived.get_component = GetScriptNativeDerivedComponent;
		native_derived.base_type = ACTOR_COMPONENT_TYPE;
		native_derived.cast_base = CastScriptNativeDerivedToActorComponent;
		Require(RegisterExampleActorType(registry) && registry.RegisterType(native_derived) && registry.Freeze(),
			"register real and derived actor bindings");
		const TypeId actor_types[]{ACTOR_COMPONENT_TYPE, SCRIPT_NATIVE_DERIVED_TYPE};
		auto signatures = ExportActorBindings(registry, actor_types);
		const std::array<std::pair<MemberId, ValueType>, 7> reflected_types{{
			{ACTOR_ENABLED_PROPERTY, ValueType::Bool}, {ACTOR_HEALTH_PROPERTY, ValueType::I32},
			{ACTOR_MOVE_SPEED_PROPERTY, ValueType::F32}, {ACTOR_SCORE_PROPERTY, ValueType::U32},
			{ACTOR_MULTIPLIER_PROPERTY, ValueType::F64}, {ACTOR_LIFETIME_TICKS_PROPERTY, ValueType::I64},
			{ACTOR_FLAGS_PROPERTY, ValueType::U64}}};
		for (const auto [property, type] : reflected_types)
		{
			const auto read = signatures.find({ACTOR_COMPONENT_TYPE, PropertyReadBindingMemberId(property)});
			const auto write = signatures.find({ACTOR_COMPONENT_TYPE, PropertyWriteBindingMemberId(property)});
			Require(read != signatures.end() && read->second == Signature{{}, type} &&
				write != signatures.end() && write->second == Signature{{type}, ValueType::Void},
				"export reflected properties with their declared scalar signatures");
		}
		const auto inherited_speed = signatures.find({SCRIPT_NATIVE_DERIVED_TYPE,
			PropertyReadBindingMemberId(ACTOR_MOVE_SPEED_PROPERTY)});
		const auto inherited_boost = signatures.find({SCRIPT_NATIVE_DERIVED_TYPE, ACTOR_BOOST_SPEED_FUNCTION});
		Require(inherited_speed != signatures.end() && inherited_speed->second == Signature{{}, ValueType::F32} &&
			inherited_boost != signatures.end(), "export inherited native properties and functions for a derived receiver");
		auto boost = Load(samples / "Actor" / "Boost.bf");
		auto object_asset = Load(samples / "Actor" / "ObjectReferences.bf");
		auto armored = Load(samples / "Actor" / "ArmoredBoost.bf");
		auto derived_armored = armored;
		auto unsigned_asset = Load(samples / "Unsigned" / "Values.bf");
		const Source* inputs[]{&boost, &object_asset, &armored, &unsigned_asset};
		Require(ExtendScriptVariableBindings(inputs, signatures), "export stable script member accessors");
		ProgramIR ir;
		CompileError error;
		Require(!Compile(inputs, {}, ir, error) && error.location.node == 304, "reject missing native registration");
		Require(Compile(inputs, signatures, ir, error), "compile registered native binding");
		const auto boost_defaults = ir.class_variables.find(boost.id);
		const auto object_defaults = ir.class_variables.find(object_asset.id);
		const auto armored_defaults = ir.class_variables.find(armored.id);
		Require(boost_defaults != ir.class_variables.end() && boost_defaults->second.size() == 1 &&
			boost_defaults->second.front() == ScriptVariableDefinition{350, ValueType::F32, EncodeF32(1.5f)} &&
			object_defaults != ir.class_variables.end() && object_defaults->second.size() == 3 &&
			object_defaults->second[0] == ScriptVariableDefinition{391, ValueType::Object, 0} &&
			object_defaults->second[1] == ScriptVariableDefinition{392, ValueType::StrongObject, 0} &&
			object_defaults->second[2].member == 393 && object_defaults->second[2].type == StructType(5394) &&
			armored_defaults != ir.class_variables.end() && armored_defaults->second.size() == 2 &&
			armored_defaults->second[0] == ScriptVariableDefinition{350, ValueType::F32, EncodeF32(1.5f)} &&
			armored_defaults->second[1] == ScriptVariableDefinition{8500, ValueType::I32, 3},
			"compiler retains base-to-derived class defaults for native and VM lifecycle setup");
		std::ostringstream default_ir;
		WriteIR(default_ir, ir);
		Require(default_ir.view().find("class 300\n  variable 350 f32 = 1.5\n") != std::string_view::npos,
			"IR reports the compiled class member default");
		Require(!VerifiedBytecode::Verify(Encode(ir), {}, error), "reject unregistered binding in bytecode");
		const auto verified = VerifiedBytecode::Verify(Encode(ir), signatures, error);
		Require(verified.has_value(), "verify engine bytecode");
		CheckRecoverableNativeBackends(samples, registry);

		auto derived_boost = boost;
		const auto base_type_text = std::to_string(ACTOR_COMPONENT_TYPE);
		const auto derived_type_text = std::to_string(SCRIPT_NATIVE_DERIVED_TYPE);
		derived_boost.metadata[NativeBaseClassMetadataKey] = derived_type_text;
		derived_armored.metadata[NativeBaseClassMetadataKey] = derived_type_text;
		for (auto& [graph_id, graph] : derived_boost.graphs)
		{
			(void)graph_id;
			for (auto& [node_id, node] : graph.nodes)
			{
				(void)node_id;
				const auto type = node.metadata.find("type");
				if (type != node.metadata.end() && type->second == base_type_text)
					type->second = derived_type_text;
			}
		}
		const Source* derived_inputs[]{&derived_boost, &object_asset, &derived_armored, &unsigned_asset};
		ProgramIR derived_ir;
		Require(Compile(derived_inputs, signatures, derived_ir, error),
			"compile script-native calls through a registered derived receiver");
		const auto verified_derived = VerifiedBytecode::Verify(Encode(derived_ir), signatures, error);
		Require(verified_derived.has_value() && derived_ir.class_native_types.at(boost.id) == SCRIPT_NATIVE_DERIVED_TYPE &&
			derived_ir.class_native_types.at(armored.id) == SCRIPT_NATIVE_DERIVED_TYPE,
			"verify derived receiver bytecode and inherited native class metadata");
		BindingSignatures project_bindings;
		ClassNativeTypes exported_native_types;
		ClassInheritanceError export_error;
		Require(ExportProjectActorBindings(registry, derived_inputs, actor_types, project_bindings,
			&exported_native_types, &export_error) &&
			exported_native_types.at(boost.id) == SCRIPT_NATIVE_DERIVED_TYPE &&
			exported_native_types.at(armored.id) == SCRIPT_NATIVE_DERIVED_TYPE &&
			project_bindings.contains({SCRIPT_NATIVE_DERIVED_TYPE,
				PropertyReadBindingMemberId(ACTOR_MOVE_SPEED_PROPERTY)}),
			"project binding export resolves and exposes registered native class types");
		{
			auto invalid = derived_boost;
			invalid.metadata[NativeBaseClassMetadataKey] = "999999";
			const Source* invalid_inputs[]{&invalid, &object_asset, &derived_armored, &unsigned_asset};
			Require(!ExportProjectActorBindings(registry, invalid_inputs, actor_types, project_bindings,
				&exported_native_types, &export_error) &&
				export_error.message.find("unregistered native type") != std::string::npos,
				"project binding export rejects unregistered native class types");
		}
		{
			auto invalid = derived_armored;
			invalid.metadata[NativeBaseClassMetadataKey] = base_type_text;
			const Source* invalid_inputs[]{&derived_boost, &object_asset, &invalid, &unsigned_asset};
			Require(!ExportProjectActorBindings(registry, invalid_inputs, actor_types, project_bindings,
				&exported_native_types, &export_error) &&
				export_error.message.find("must derive from the visual base") != std::string::npos,
				"project binding export rejects an incompatible native specialization");
		}

		const auto expect_invalid_inheritance = [&](Source changed_boost, Source changed_armored,
			std::string_view reason) {
			const Source* changed[]{&changed_boost, &object_asset, &changed_armored, &unsigned_asset};
			ProgramIR ignored;
			CompileError failure;
			Require(!Compile(changed, signatures, ignored, failure), reason);
		};
		{
			auto changed = armored;
			changed.metadata[BaseClassMetadataKey] = "999999";
			expect_invalid_inheritance(boost, std::move(changed), "reject a missing base class");
		}
		{
			auto changed = boost;
			changed.metadata[NativeBaseClassMetadataKey] = "01";
			expect_invalid_inheritance(std::move(changed), armored,
				"reject non-canonical native base type IDs");
		}
		{
			auto changed = armored;
			changed.metadata[BaseClassMetadataKey] = std::to_string(unsigned_asset.id);
			expect_invalid_inheritance(boost, std::move(changed), "reject a non-class base asset");
		}
		{
			auto changed_base = boost;
			changed_base.metadata[BaseClassMetadataKey] = std::to_string(armored.id);
			expect_invalid_inheritance(std::move(changed_base), armored, "reject class inheritance cycles");
		}
		{
			auto changed = armored;
			changed.members.at(8500).name = "boost_amount";
			expect_invalid_inheritance(boost, std::move(changed), "reject inherited variable name shadowing");
		}
		{
			auto changed_base = boost;
			changed_base.members.emplace(8010, Member{MemberKind::Variable, "event_collision", "i32", "0", {}});
			expect_invalid_inheritance(std::move(changed_base), armored,
				"reject inherited member IDs that collide with child graph IDs");
		}

		wi::scene::Scene scene;
		ObjectRuntime runtime(scene, registry);
		auto original = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Scripting test actor");
		Require(original.IsValid(), "create actor");
		const auto derived_actor = runtime.CreateActor(SCRIPT_NATIVE_DERIVED_TYPE, "Scripting derived actor");
		wi::gameplay::ActorScriptComponent derived_instance;
		derived_instance.asset = boost.id;
		Require(derived_actor.IsValid() && derived_instance.InitializeVariable(350,
			wi::gameplay::ActorScriptComponent::VariableType::F32, static_cast<uint32_t>(EncodeF32(1.5f))),
			"create a script actor using the registered native derived component");
		ActorBinding derived_context{runtime, derived_actor, registry, &derived_instance, boost.id};
		derived_context.objects = MakeObjectAccess(runtime);
		const auto derived_vm_event = Execute(*verified_derived, {boost.id, 301}, {}, derived_context.Host());
		float derived_speed = 0;
		const auto derived_vm_read = Execute(*verified_derived, {boost.id, 320}, {}, derived_context.Host());
		Require(derived_vm_event.fault == Fault::None && derived_vm_read.fault == Fault::None &&
			derived_vm_read.value == EncodeF32(2.0f) && runtime.ReadFloat(derived_actor,
			SCRIPT_NATIVE_DERIVED_TYPE, ACTOR_MOVE_SPEED_PROPERTY, derived_speed) && derived_speed == 2.0f,
			"VM dispatches inherited native functions and properties for a derived receiver");
		ActorBinding wrong_native_receiver{runtime, original, registry, &derived_instance, boost.id};
		wrong_native_receiver.objects = MakeObjectAccess(runtime);
		Require(Execute(*verified_derived, {boost.id, 320}, {}, wrong_native_receiver.Host()).fault == Fault::Native,
			"derived native binding rejects an actor that has only the base component type");
		NativeReceiverRemap native_receiver_remap;
		const NativeHost derived_native_host = MakeNativeReceiverRemap(derived_context.Host(), native_receiver_remap,
			ACTOR_COMPONENT_TYPE, SCRIPT_NATIVE_DERIVED_TYPE);
		const auto derived_native_event = generated::graph_300_301(derived_native_host);
		const auto derived_native_read = generated::graph_300_320(derived_native_host);
		Require(derived_native_event.fault == Fault::None && derived_native_read.fault == Fault::None &&
			derived_native_read.value == EncodeF32(3.0f) && runtime.ReadFloat(derived_actor,
			SCRIPT_NATIVE_DERIVED_TYPE, ACTOR_MOVE_SPEED_PROPERTY, derived_speed) && derived_speed == 3.0f,
			"generated C++ dispatches through the inherited native receiver adapter");
		wi::gameplay::ActorScriptComponent instance;
		instance.asset = boost.id;
		Require(instance.InitializeVariable(350, wi::gameplay::ActorScriptComponent::VariableType::F32,
			static_cast<uint32_t>(EncodeF32(1.5f))), "initialize stable script variables");
		ActorBinding context{runtime, original, registry, &instance, boost.id};
		context.objects = MakeObjectAccess(runtime);
		const NativeHost property_host = context.Host();
		Scalar property_result = 0;
		const std::array<Scalar, 1> max_u32{EncodeU32(UINT32_MAX)};
		Require(property_host.call(property_host.context,
			{ACTOR_COMPONENT_TYPE, PropertyWriteBindingMemberId(ACTOR_SCORE_PROPERTY)}, max_u32, property_result) &&
			property_host.call(property_host.context,
				{ACTOR_COMPONENT_TYPE, PropertyReadBindingMemberId(ACTOR_SCORE_PROPERTY)}, {}, property_result) &&
			DecodeU32(property_result) == UINT32_MAX,
			"native binding preserves the full u32 property value");
		const std::array<Scalar, 1> negative_zero{EncodeF64(-0.0)};
		Require(property_host.call(property_host.context,
			{ACTOR_COMPONENT_TYPE, PropertyWriteBindingMemberId(ACTOR_MULTIPLIER_PROPERTY)}, negative_zero, property_result) &&
			property_host.call(property_host.context,
				{ACTOR_COMPONENT_TYPE, PropertyReadBindingMemberId(ACTOR_MULTIPLIER_PROPERTY)}, {}, property_result) &&
			property_result == EncodeF64(-0.0),
			"native binding preserves f64 signed zero");
		const std::array<Scalar, 1> min_i64{EncodeU64(std::bit_cast<uint64_t>(INT64_MIN))};
		Require(property_host.call(property_host.context,
			{ACTOR_COMPONENT_TYPE, PropertyWriteBindingMemberId(ACTOR_LIFETIME_TICKS_PROPERTY)}, min_i64, property_result) &&
			property_host.call(property_host.context,
				{ACTOR_COMPONENT_TYPE, PropertyReadBindingMemberId(ACTOR_LIFETIME_TICKS_PROPERTY)}, {}, property_result) &&
			property_result == min_i64.front(),
			"native binding preserves the i64 minimum");
		const std::array<Scalar, 1> max_u64{EncodeU64(UINT64_MAX)};
		Require(property_host.call(property_host.context,
			{ACTOR_COMPONENT_TYPE, PropertyWriteBindingMemberId(ACTOR_FLAGS_PROPERTY)}, max_u64, property_result) &&
			property_host.call(property_host.context,
				{ACTOR_COMPONENT_TYPE, PropertyReadBindingMemberId(ACTOR_FLAGS_PROPERTY)}, {}, property_result) &&
			DecodeU64(property_result) == UINT64_MAX,
			"native binding preserves the full u64 property value");
		const auto executed = Execute(*verified, {300, 301}, {}, context.Host());
		float speed;
		Require(executed.fault == Fault::None && runtime.ReadFloat(original, ACTOR_MOVE_SPEED_PROPERTY, speed) &&
			speed == 2.0f, "native call mutates actual scene actor");
		const auto read = Execute(*verified, {300, 320}, {}, context.Host());
		const auto read_native = generated::graph_300_320(context.Host());
		Require(read.fault == Fault::None && read.value == EncodeF32(speed) &&
			read_native.fault == read.fault && read_native.value == read.value,
			"registered property getter matches VM and generated native execution");
		Require(!runtime.ReadFloat(original, ACTOR_COMPONENT_TYPE + 1, ACTOR_MOVE_SPEED_PROPERTY, speed) &&
			!runtime.WriteFloat(original, ACTOR_COMPONENT_TYPE + 1, ACTOR_MOVE_SPEED_PROPERTY, 9.0f),
			"reflected property access checks the expected receiver type");
		const std::array<Scalar, 1> new_speed{EncodeF32(5.25f)};
		const auto written = Execute(*verified, {300, 340}, new_speed, context.Host());
		const auto written_native = generated::graph_300_340(context.Host(), 5.25f);
		Require(written.fault == Fault::None && written_native.fault == Fault::None &&
			runtime.ReadFloat(original, ACTOR_MOVE_SPEED_PROPERTY, speed) && speed == 5.25f,
			"registered property setter accepts typed f32 values in both backends");
		const auto health_read = Execute(*verified, {300, 500}, {}, context.Host());
		const auto health_read_native = generated::graph_300_500(context.Host());
		Require(health_read.fault == Fault::None && health_read.value == 100 &&
			health_read_native.fault == health_read.fault && health_read_native.value == health_read.value,
			"registered i32 property getter matches VM and generated native execution");
		const std::array<Scalar, 1> new_health{-35};
		const auto health_write = Execute(*verified, {300, 520}, new_health, context.Host());
		const auto health_write_native = generated::graph_300_520(context.Host(), -35);
		uint64_t health_payload = 0;
		Require(health_write.fault == Fault::None && health_write_native.fault == Fault::None &&
			runtime.ReadProperty(original, ACTOR_HEALTH_PROPERTY, PropertyType::I32, health_payload) &&
			std::bit_cast<int32_t>(static_cast<uint32_t>(health_payload)) == -35,
			"registered i32 property setter preserves signed values in both backends");
		const auto enabled_read = Execute(*verified, {300, 540}, {}, context.Host());
		const auto enabled_read_native = generated::graph_300_540(context.Host());
		Require(enabled_read.fault == Fault::None && enabled_read.value == 1 &&
			enabled_read_native.fault == enabled_read.fault && enabled_read_native.value == enabled_read.value,
			"registered bool property getter matches VM and generated native execution");
		const std::array<Scalar, 1> disabled{0};
		const auto enabled_write = Execute(*verified, {300, 560}, disabled, context.Host());
		const auto enabled_write_native = generated::graph_300_560(context.Host(), false);
		uint64_t enabled_payload = 1;
		Require(enabled_write.fault == Fault::None && enabled_write_native.fault == Fault::None &&
			runtime.ReadProperty(original, ACTOR_ENABLED_PROPERTY, PropertyType::Bool, enabled_payload) &&
			enabled_payload == 0,
			"registered bool property setter accepts canonical values in both backends");
		const auto member_read = Execute(*verified, {300, 360}, {}, context.Host());
		const auto member_read_native = generated::graph_300_360(context.Host());
		Require(member_read.fault == Fault::None && DecodeF32(member_read.value) == 1.5f &&
			member_read_native.fault == member_read.fault && member_read_native.value == member_read.value,
			"script member read matches generated native execution");
		wi::gameplay::ActorScriptComponent wrong_type_instance;
		wrong_type_instance.asset = boost.id;
		Require(wrong_type_instance.InitializeVariable(350,
			wi::gameplay::ActorScriptComponent::VariableType::I32, 1), "initialize mismatched persisted member");
		ActorBinding wrong_type_context{runtime, original, registry, &wrong_type_instance, boost.id};
		Require(Execute(*verified, {300, 360}, {}, wrong_type_context.Host()).fault == Fault::Native &&
			generated::graph_300_360(wrong_type_context.Host()).fault == Fault::Native,
			"member access rejects persisted values with an incompatible declared type");
		const std::array<Scalar, 1> member_value{EncodeF32(3.25f)};
		const auto member_write = Execute(*verified, {300, 380}, member_value, context.Host());
		const auto member_write_native = generated::graph_300_380(context.Host(), 3.25f);
		uint64_t stored_member = 0;
		Require(member_write.fault == Fault::None && member_write_native.fault == Fault::None &&
			instance.ReadVariable(350, wi::gameplay::ActorScriptComponent::VariableType::F32, stored_member) &&
			std::bit_cast<float>(static_cast<uint32_t>(stored_member)) == 3.25f,
			"script member write updates serialized instance storage in both backends");
		wi::gameplay::ActorScriptComponent armored_instance;
		armored_instance.asset = armored.id;
		Require(armored_instance.InitializeVariable(350,
			wi::gameplay::ActorScriptComponent::VariableType::F32, static_cast<uint32_t>(EncodeF32(1.5f))) &&
			armored_instance.InitializeVariable(8500,
				wi::gameplay::ActorScriptComponent::VariableType::I32, 3),
			"initialize inherited and local variables for a derived class");
		ActorBinding armored_context{runtime, original, registry, &armored_instance, armored.id};
		const auto inherited_read = Execute(*verified, {armored.id, 8020}, {}, armored_context.Host());
		const auto inherited_read_native = generated::graph_8000_8020(armored_context.Host());
		const std::array<Scalar, 1> inherited_update{EncodeF32(4.25f)};
		const auto inherited_write = Execute(*verified, {armored.id, 8040}, inherited_update, armored_context.Host());
		const auto inherited_write_native = generated::graph_8000_8040(armored_context.Host(), 4.25f);
		const auto inherited_after = Execute(*verified, {armored.id, 8020}, {}, armored_context.Host());
		Require(inherited_read.fault == Fault::None && inherited_read.value == EncodeF32(1.5f) &&
			inherited_read_native.fault == inherited_read.fault && inherited_read_native.value == inherited_read.value &&
			inherited_write.fault == Fault::None && inherited_write_native.fault == Fault::None &&
			inherited_after.fault == Fault::None && inherited_after.value == EncodeF32(4.25f),
			"inherited variable access matches verified bytecode and generated C++");
		wi::gameplay::ActorScriptComponent object_instance;
		object_instance.asset = object_asset.id;
		Require(object_instance.InitializeObject(391, wi::ecs::INVALID_ENTITY), "initialize nullable object field");
		Require(object_instance.InitializeStrongObject(392), "initialize nullable strong object field");
		Require(object_instance.InitializeStruct(393, 5394,
			{{1, wi::gameplay::ActorScriptComponent::VariableType::StrongObject}}),
			"initialize a struct field containing a nullable strong object");
		ActorBinding object_context{runtime, original, registry, &object_instance, object_asset.id};
		object_context.objects = MakeObjectAccess(runtime);
		const auto target = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Script object target");
		const auto target_entity = runtime.Resolve(target);
		const auto target_value = EncodeU64(runtime.ObjectValue(target));
		const std::array<Scalar, 1> target_argument{target_value};
		const auto object_write = Execute(*verified, {390, 690}, target_argument, object_context.Host());
		const auto object_write_native = generated::graph_390_690(object_context.Host(), target_value);
		uint64_t stored_target = 0;
		Require(target && target_entity != wi::ecs::INVALID_ENTITY && target_value != 0 &&
			object_write.fault == Fault::None && object_write_native.fault == Fault::None &&
			object_instance.ReadObject(391, stored_target) && stored_target == target_entity,
			"typed object writes resolve runtime tokens into persistent actor identities in both backends");
		const auto object_read = Execute(*verified, {390, 680}, {}, object_context.Host());
		const auto object_read_native = generated::graph_390_680(object_context.Host());
		Require(object_read.fault == Fault::None && object_read_native.fault == object_read.fault &&
			object_read.value == target_value && object_read_native.value == target_value &&
			runtime.ResolveObjectEntity(DecodeU64(object_read.value)) == target_entity,
			"typed object reads return an opaque, runtime-validated value in both backends");
		const std::array<Scalar, 1> null_argument{0};
		Require(Execute(*verified, {390, 690}, null_argument, object_context.Host()).fault == Fault::None &&
			generated::graph_390_690(object_context.Host(), 0).fault == Fault::None &&
			object_instance.ReadObject(391, stored_target) && stored_target == wi::ecs::INVALID_ENTITY,
			"nullable object values round-trip as null in both backends");
		Require(object_instance.WriteObject(391, target_entity), "restore object field for remaining binding checks");
		Require(runtime.DestroyActor(target), "destroy script object target");
		const auto stale_object_write = Execute(*verified, {390, 690}, target_argument, object_context.Host());
		const auto stale_object_write_native = generated::graph_390_690(object_context.Host(), target_value);
		Require(stale_object_write.fault == Fault::InvalidArguments &&
			stale_object_write_native.fault == stale_object_write.fault &&
			object_instance.ReadObject(391, stored_target) && stored_target == target_entity,
			"stale object tokens are rejected at the VM and native entry boundary without changing stored state");
		StrongObjectStorage strong_objects(runtime);
		const auto strong_access = strong_objects.Access();
		auto managed_target = runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Strong script value target");
		const auto managed_handle = managed_target.Handle();
		const auto managed_token = EncodeU64(runtime.ObjectValue(managed_handle));
		Scalar strong_token = 0;
		Scalar promoted_object = 0;
		Require(managed_target.IsValid() && managed_token != 0 && strong_access.Create(managed_token, strong_token) &&
			strong_access.Valid(strong_token) && strong_objects.Count() == 1 &&
			strong_access.ToObject(strong_token, promoted_object) && promoted_object == managed_token,
			"invocation strong-object storage retains a managed actor and round-trips its weak token");
		const auto unmanaged_token = EncodeU64(runtime.ObjectValue(original));
		Scalar rejected_strong = 0;
		Require(unmanaged_token != 0 && !strong_access.Create(unmanaged_token, rejected_strong),
			"invocation strong-object storage rejected an unmanaged scene actor");
		managed_target.Reset();
		Require(runtime.CollectManagedActors() == 0 && strong_access.Valid(strong_token),
			"invocation strong-object storage roots a managed target after its external reference is released");
		strong_objects.Reset();
		Require(!strong_access.Valid(strong_token) && runtime.CollectManagedActors() == 1 &&
			runtime.Resolve(managed_handle) == wi::ecs::INVALID_ENTITY,
			"resetting invocation strong-object storage releases and invalidates its managed target");
		StrongObjectStorage language_storage(runtime);
		context.strong_objects = language_storage.Access();
		auto language_target = runtime.CreateManagedActor(ACTOR_COMPONENT_TYPE, "Typed strong script target");
		const auto language_handle = language_target.Handle();
		const auto language_weak = EncodeU64(runtime.ObjectValue(language_handle));
		const std::array<Scalar, 1> language_argument{language_weak};
		const auto retained_vm = Execute(*verified, {390, 730}, language_argument, context.Host());
		const auto retained_native = generated::graph_390_730(context.Host(), language_weak);
		Scalar retained_vm_weak = 0;
		Scalar retained_native_weak = 0;
		Require(retained_vm.fault == Fault::None && retained_native.fault == Fault::None &&
			language_storage.Access().Valid(retained_vm.value) && language_storage.Access().Valid(retained_native.value) &&
			retained_vm.value == retained_native.value &&
			language_storage.Access().ToObject(retained_vm.value, retained_vm_weak) && retained_vm_weak == language_weak &&
			language_storage.Access().ToObject(retained_native.value, retained_native_weak) && retained_native_weak == language_weak,
			"strong_object retain binding returns validated managed values in VM and generated C++");
		const std::array<Scalar, 1> retained_vm_argument{retained_vm.value};
		const auto weakened_vm = Execute(*verified, {390, 740}, retained_vm_argument, context.Host());
		const auto weakened_native = generated::graph_390_740(context.Host(), retained_native.value);
		Require(weakened_vm.fault == Fault::None && weakened_vm.value == language_weak &&
			weakened_native.fault == Fault::None && weakened_native.value == language_weak,
			"strong_object weaken binding returns matching validated object values in both backends");
		object_context.strong_objects = language_storage.Access();
		const std::array<Scalar, 1> strong_field_argument{retained_vm.value};
		const auto strong_field_write = Execute(*verified, {390, 760}, strong_field_argument, object_context.Host());
		const auto strong_field_write_native = generated::graph_390_760(object_context.Host(), retained_native.value);
		uint64_t stored_strong_target = wi::ecs::INVALID_ENTITY;
		Require(strong_field_write.fault == Fault::None && strong_field_write_native.fault == Fault::None &&
			object_instance.ReadStrongObject(392, stored_strong_target) &&
			stored_strong_target == runtime.Resolve(language_handle),
			"strong actor fields store managed targets as scene entity references in both backends");
		const auto strong_field_read = Execute(*verified, {390, 770}, {}, object_context.Host());
		const auto strong_field_read_native = generated::graph_390_770(object_context.Host());
		Require(strong_field_read.fault == Fault::None && strong_field_read_native.fault == Fault::None &&
			strong_field_read.value == retained_vm.value && strong_field_read_native.value == retained_native.value,
			"strong actor field reads promote the stored entity into invocation-owned values in both backends");
		const std::array<Scalar, 1> null_strong_field_argument{0};
		Require(Execute(*verified, {390, 760}, null_strong_field_argument, object_context.Host()).fault == Fault::None &&
			generated::graph_390_760(object_context.Host(), 0).fault == Fault::None &&
			object_instance.ReadStrongObject(392, stored_strong_target) && stored_strong_target == wi::ecs::INVALID_ENTITY,
			"nullable strong actor fields clear consistently in both backends");
		Require(Execute(*verified, {390, 760}, strong_field_argument, object_context.Host()).fault == Fault::None &&
			object_instance.ReadStrongObject(392, stored_strong_target) &&
			stored_strong_target == runtime.Resolve(language_handle), "restore strong actor field after null test");
		StructStorage actor_structs;
		object_context.structs = actor_structs.Access(language_storage.Access());
		Scalar strong_link;
		Require(object_context.structs.Create(StructType(5394),
			std::array{StructField{1, ValueType::StrongObject, retained_vm.value}}, strong_link),
			"create the class struct value with a strong actor");
		const auto nested_write = Execute(*verified, {390, 780}, std::array{strong_link}, object_context.Host());
		const auto nested_write_native = generated::graph_390_780(object_context.Host(), strong_link);
		const auto nested_read = Execute(*verified, {390, 790}, {}, object_context.Host());
		const auto nested_read_native = generated::graph_390_790(object_context.Host());
		std::span<const StructField> nested_fields;
		Scalar nested_vm_target = 0, nested_native_target = 0;
		Require(nested_write.fault == Fault::None && nested_write_native.fault == Fault::None &&
			nested_read.fault == Fault::None && nested_read_native.fault == Fault::None &&
			object_context.structs.Read(StructType(5394), nested_read.value, nested_fields) && nested_fields.size() == 1 &&
			(nested_vm_target = nested_fields[0].value) == retained_vm.value &&
			object_context.structs.Read(StructType(5394), nested_read_native.value, nested_fields) && nested_fields.size() == 1 &&
			(nested_native_target = nested_fields[0].value) == retained_native.value &&
			language_storage.Access().Valid(nested_vm_target) && language_storage.Access().Valid(nested_native_target),
			"class struct fields persist and reload strong actor values through both backends");
		Scalar cleared_link;
		Require(object_context.structs.Create(StructType(5394),
			std::array{StructField{1, ValueType::StrongObject, 0}}, cleared_link), "create a null nested strong value");
		const auto nested_clear = Execute(*verified, {390, 780}, std::array{cleared_link}, object_context.Host());
		const auto nested_clear_native = generated::graph_390_780(object_context.Host(), cleared_link);
		const auto nested_empty = Execute(*verified, {390, 790}, {}, object_context.Host());
		Require(nested_clear.fault == Fault::None && nested_clear_native.fault == Fault::None &&
			nested_empty.fault == Fault::None && object_context.structs.Read(StructType(5394), nested_empty.value, nested_fields) &&
			nested_fields.size() == 1 && nested_fields[0].value == 0,
			"VM and native class struct setters clear a persisted strong field");
		language_target.Reset();
		Require(runtime.CollectManagedActors() == 0 && language_storage.Access().Valid(retained_vm.value) &&
			language_storage.Access().Valid(retained_native.value),
			"typed strong values root their managed actor for the invocation lifetime");
		language_storage.Reset();
		Require(!language_storage.Access().Valid(retained_vm.value) &&
			!language_storage.Access().Valid(retained_native.value) && runtime.CollectManagedActors() == 1 &&
			runtime.Resolve(language_handle) == wi::ecs::INVALID_ENTITY,
			"discarding typed strong values releases their actor and invalidates their tokens");
		context.strong_objects = {};
		auto invalid_member = boost;
		invalid_member.members.at(350).default_value = "nan";
		const Source* invalid_member_inputs[]{&invalid_member};
		Require(!Compile(invalid_member_inputs, signatures, ir, error) &&
			error.message == "unsupported or invalid script variable type/default",
			"script variable defaults use the same finite typed literal rules as graph pins");
		const std::array<Scalar, 1> infinite_speed{EncodeF32(std::numeric_limits<float>::infinity())};
		Require(Execute(*verified, {300, 340}, infinite_speed, context.Host()).fault == Fault::Native &&
			generated::graph_300_340(context.Host(), std::numeric_limits<float>::infinity()).fault == Fault::Native &&
			runtime.ReadFloat(original, ACTOR_MOVE_SPEED_PROPERTY, speed) && speed == 5.25f,
			"property validation rejects non-finite writes without changing actor state");
		Require(runtime.DestroyActor(original), "destroy actor");
		const auto replacement = runtime.CreateActor(ACTOR_COMPONENT_TYPE, "Replacement actor");
		const auto stale = Execute(*verified, {300, 301}, {}, context.Host());
		const auto stale_read = Execute(*verified, {300, 320}, {}, context.Host());
		const auto stale_read_native = generated::graph_300_320(context.Host());
		const auto stale_member_read = Execute(*verified, {300, 360}, {}, context.Host());
		const auto stale_write = Execute(*verified, {300, 340}, new_speed, context.Host());
		const auto stale_write_native = generated::graph_300_340(context.Host(), 5.25f);
		Require(stale.fault == Fault::Native && stale.location.node == 304 &&
			stale_read.fault == Fault::Native && stale_read_native.fault == Fault::Native &&
			stale_member_read.fault == Fault::Native && stale_write.fault == Fault::Native &&
			stale_write_native.fault == Fault::Native &&
			runtime.ReadFloat(replacement, ACTOR_MOVE_SPEED_PROPERTY, speed) && speed == 1.0f,
			"stale receiver cannot invoke bindings or mutate replacement");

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
		CheckRandomizedGraphDifferential(samples);
		CheckExecution(samples);
		CheckResumableExecution(samples);
		CheckFloatingPoint(samples);
		CheckUnsigned(samples);
		CheckDouble(samples);
		CheckWideIntegers(samples);
		CheckWidening(samples);
		CheckRecoverableConversion(samples);
		CheckRecoverableNativeCall(samples);
		CheckRecoverableFunctionCall(samples);
		CheckIntegerBits(samples);
		CheckRemainderAndNegation(samples);
		CheckStrings(samples);
		CheckStringOperations(samples);
		CheckEnums(samples);
		CheckStructs(samples);
		CheckNestedStructs(samples);
		CheckMacros(samples);
		CheckGenericMacros(samples);
		CheckGenericFunctions(samples);
		CheckPredicates(samples);
		CheckNumericConversions(samples);
		CheckParameterDefaults(samples);
		CheckLegacyScriptInstanceFormat();
		CheckEngineBinding(samples);
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
