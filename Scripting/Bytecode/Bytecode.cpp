#include "Bytecode.h"

#include <algorithm>
#include <limits>
#include <set>

namespace bitforge::scripting
{
	namespace
	{
		Opcode EncodeBinary(Binary op, ValueType type)
		{
			if (type == ValueType::F32)
			{
				switch (op)
				{
				case Binary::Add: return Opcode::F32Add;
				case Binary::Subtract: return Opcode::F32Subtract;
				case Binary::Multiply: return Opcode::F32Multiply;
				case Binary::Divide: return Opcode::F32Divide;
				case Binary::Equal: return Opcode::F32Equal;
				case Binary::Less: return Opcode::F32Less;
				}
			}
			switch (op)
			{
			case Binary::Add: return Opcode::I32Add;
			case Binary::Subtract: return Opcode::I32Subtract;
			case Binary::Multiply: return Opcode::I32Multiply;
			case Binary::Divide: return Opcode::I32Divide;
			case Binary::Equal: return Opcode::I32Equal;
			case Binary::Less: return Opcode::I32Less;
			}
			return static_cast<Opcode>(UINT8_MAX);
		}

		bool IsScalar(ValueType type)
		{
			return type == ValueType::Bool || type == ValueType::I32 || type == ValueType::F32;
		}

		bool ValidScalar(ValueType type, Scalar value)
		{
			return type == ValueType::I32 || type == ValueType::F32 ||
				(type == ValueType::Bool && (value == 0 || value == 1));
		}

		bool CheckSignature(const Signature& signature)
		{
			return (signature.result == ValueType::Void || IsScalar(signature.result)) &&
				std::all_of(signature.parameters.begin(), signature.parameters.end(), IsScalar);
		}

		class Verifier
		{
		public:
			Verifier(const Bytecode& program, const BindingSignatures& bindings, CompileError& error)
				: program(program), bindings(bindings), error(error) {}

			bool Function(FunctionId id, const BytecodeFunction& body);

		private:
			bool Operands(const BytecodeFunction& fn, Slot pc, Slot block, bool terminal,
				std::vector<Slot>& assigned, const std::set<Slot>& starts);
			const Bytecode& program;
			const BindingSignatures& bindings;
			CompileError& error;
		};

		bool Verifier::Function(FunctionId id, const BytecodeFunction& fn)
		{
			constexpr std::size_t max_frame_slots = 65536;
			const auto fail = [&](const char* message)
			{
				error = {{id, 0, 0}, message};
				return false;
			};
			if (!id.asset || !id.graph || !CheckSignature(fn.signature) ||
				fn.registers.size() > max_frame_slots || fn.locals.size() > max_frame_slots ||
				fn.signature.parameters.size() > fn.registers.size() || fn.code.size() >= NoSlot ||
				fn.code.size() != fn.source.size() || fn.blocks.empty() || fn.blocks.front() != 0)
				return fail("invalid bytecode function header");
			if (!std::equal(fn.signature.parameters.begin(), fn.signature.parameters.end(), fn.registers.begin()) ||
				!std::all_of(fn.registers.begin(), fn.registers.end(), IsScalar))
				return fail("invalid bytecode register types");
			for (auto local : fn.locals)
				if (!ValidScalar(local.type, local.initial))
					return fail("invalid bytecode local initializer");

			std::set<Slot> starts;
			for (Slot start : fn.blocks)
			{
				if (start >= fn.code.size() || (!starts.empty() && start <= *starts.rbegin()))
					return fail("invalid or unordered block starts");
				starts.insert(start);
			}

			std::vector<Slot> assigned(fn.registers.size(), NoSlot);
			for (std::size_t i = 0; i < fn.blocks.size(); ++i)
			{
				const Slot start = fn.blocks[i];
				const Slot end = i + 1 == fn.blocks.size() ? static_cast<Slot>(fn.code.size()) : fn.blocks[i + 1];
				for (Slot pc = start; pc < end; ++pc)
				{
					if (fn.source[pc].function != id || fn.source[pc].node == 0)
						return fail("invalid bytecode source map");
					if (!Operands(fn, pc, start, pc + 1 == end, assigned, starts))
					{
						error = {fn.source[pc], "invalid bytecode opcode or operands at instruction " + std::to_string(pc)};
						return false;
					}
				}
			}
			return true;
		}

		bool Verifier::Operands(const BytecodeFunction& fn, Slot pc, Slot block, bool terminal,
			std::vector<Slot>& assigned, const std::set<Slot>& starts)
		{
			const auto& op = fn.code[pc];
			const auto read = [&](Slot slot, ValueType type)
			{
				return slot < fn.registers.size() && fn.registers[slot] == type &&
					(slot < fn.signature.parameters.size() || assigned[slot] == block);
			};
			const auto write = [&](Slot slot, ValueType type)
			{
				if (slot < fn.signature.parameters.size() || slot >= fn.registers.size() ||
					fn.registers[slot] != type || assigned[slot] != NoSlot)
					return false;
				assigned[slot] = block;
				return true;
			};
			const auto call = [&](const Signature& signature)
			{
				if (!CheckSignature(signature) || op.arguments.size() != signature.parameters.size())
					return false;
				for (std::size_t i = 0; i < op.arguments.size(); ++i)
					if (!read(op.arguments[i], signature.parameters[i]))
						return false;
				return signature.result == ValueType::Void ? op.x == NoSlot :
					op.x < fn.locals.size() && fn.locals[op.x].type == signature.result;
			};
			if (terminal)
			{
				switch (op.opcode)
				{
				case Opcode::Jump: return starts.contains(op.x);
				case Opcode::Branch: return read(op.x, ValueType::Bool) && starts.contains(op.y) && starts.contains(op.z);
				case Opcode::Return:
					return fn.signature.result == ValueType::Void ? op.x == NoSlot : read(op.x, fn.signature.result);
				default: return false;
				}
			}
			switch (op.opcode)
			{
			case Opcode::I32Constant:
				return write(op.x, ValueType::I32);
			case Opcode::BoolConstant:
				return ValidScalar(ValueType::Bool, op.immediate) && write(op.x, ValueType::Bool);
			case Opcode::F32Constant:
				return write(op.x, ValueType::F32);
			case Opcode::LoadLocal:
				return op.y < fn.locals.size() && write(op.x, fn.locals[op.y].type);
			case Opcode::StoreLocal:
				return op.x < fn.locals.size() && read(op.y, fn.locals[op.x].type);
			case Opcode::I32Add: case Opcode::I32Subtract: case Opcode::I32Multiply: case Opcode::I32Divide:
				return read(op.y, ValueType::I32) && read(op.z, ValueType::I32) && write(op.x, ValueType::I32);
			case Opcode::I32Equal: case Opcode::I32Less:
				return read(op.y, ValueType::I32) && read(op.z, ValueType::I32) && write(op.x, ValueType::Bool);
			case Opcode::F32Add: case Opcode::F32Subtract: case Opcode::F32Multiply: case Opcode::F32Divide:
				return read(op.y, ValueType::F32) && read(op.z, ValueType::F32) && write(op.x, ValueType::F32);
			case Opcode::F32Equal: case Opcode::F32Less:
				return read(op.y, ValueType::F32) && read(op.z, ValueType::F32) && write(op.x, ValueType::Bool);
			case Opcode::Call:
			{
				const auto target = program.find(op.callee);
				return target != program.end() && call(target->second.signature);
			}
			case Opcode::Native:
			{
				const auto target = bindings.find(op.binding);
				return target != bindings.end() && call(target->second);
			}
			default: return false;
			}
		}
	}

	Bytecode Encode(const ProgramIR& program)
	{
		Bytecode result;
		for (const auto& [id, fn] : program.functions)
		{
			auto& body = result[id];
			body.signature = fn.signature;
			body.registers = fn.registers;
			body.locals = fn.locals;
			Slot address = 0;
			for (const auto& block : fn.blocks)
			{
				body.blocks.push_back(address);
				address += static_cast<Slot>(block.instructions.size() + 1);
			}
			for (const auto& block : fn.blocks)
			{
				for (const auto& step : block.instructions)
				{
					BytecodeOp op{};
					op.x = step.destination;
					op.y = step.a;
					op.z = step.b;
					switch (step.kind)
					{
					case Instruction::Kind::Constant:
						switch (fn.registers[step.destination])
						{
						case ValueType::Bool: op.opcode = Opcode::BoolConstant; break;
						case ValueType::F32: op.opcode = Opcode::F32Constant; break;
						default: op.opcode = Opcode::I32Constant; break;
						}
						op.immediate = step.constant;
						break;
					case Instruction::Kind::LoadLocal: op.opcode = Opcode::LoadLocal; break;
					case Instruction::Kind::StoreLocal: op.opcode = Opcode::StoreLocal; break;
					case Instruction::Kind::Binary:
						op.opcode = EncodeBinary(step.binary, fn.registers[step.a]);
						break;
					case Instruction::Kind::Call:
						op.opcode = Opcode::Call;
						op.callee = step.callee;
						op.arguments = step.arguments;
						break;
					case Instruction::Kind::Native:
						op.opcode = Opcode::Native;
						op.binding = step.binding;
						op.arguments = step.arguments;
						break;
					}
					body.code.push_back(std::move(op));
					body.source.push_back(step.source);
				}
				BytecodeOp op{};
				switch (block.end.kind)
				{
				case Terminator::Kind::Jump:
					op.opcode = Opcode::Jump;
					op.x = body.blocks[block.end.first];
					break;
				case Terminator::Kind::Branch:
					op.opcode = Opcode::Branch;
					op.x = block.end.value;
					op.y = body.blocks[block.end.first];
					op.z = body.blocks[block.end.second];
					break;
				case Terminator::Kind::Return:
					op.opcode = Opcode::Return;
					op.x = block.end.value;
					break;
				}
				body.code.push_back(std::move(op));
				body.source.push_back(block.end.source);
			}
		}
		return result;
	}

	std::optional<VerifiedBytecode> VerifiedBytecode::Verify(Bytecode program, const BindingSignatures& bindings,
		CompileError& error)
	{
		error = {};
		Verifier verifier(program, bindings, error);
		for (const auto& [id, fn] : program)
			if (!verifier.Function(id, fn))
				return std::nullopt;
		return VerifiedBytecode(std::move(program));
	}

	RunResult Execute(const VerifiedBytecode& program, FunctionId entry, std::span<const Scalar> arguments,
		NativeHost host, Limits limits, ScriptDispatch dispatch)
	{
		struct Frame
		{
			const BytecodeFunction* fn;
			std::vector<Scalar> registers;
			std::vector<Scalar> locals;
			Slot ip = 0;
			Slot result_local;
		};
		const auto& functions = program.Functions();
		const auto start = functions.find(entry);
		const SourceLocation entry_source{entry, 0, 0};
		if (start == functions.end())
			return {Fault::InvalidEntry, 0, entry_source};
		const auto& signature = start->second.signature;
		if (arguments.size() != signature.parameters.size())
			return {Fault::InvalidArguments, 0, entry_source};
		for (std::size_t i = 0; i < arguments.size(); ++i)
			if (!ValidScalar(signature.parameters[i], arguments[i]))
				return {Fault::InvalidArguments, 0, entry_source};

		std::vector<Frame> stack;
		std::vector<Scalar> call_arguments;
		std::size_t live_slots = 0;
		const auto push = [&](const BytecodeFunction& fn, std::span<const Scalar> args, Slot destination)
		{
			const auto slots = fn.registers.size() + fn.locals.size();
			if (stack.size() >= limits.frames || slots > limits.live_slots - live_slots)
				return false;
			Frame frame{&fn, std::vector<Scalar>(fn.registers.size()), {}, 0, destination};
			std::copy(args.begin(), args.end(), frame.registers.begin());
			frame.locals.reserve(fn.locals.size());
			for (auto local : fn.locals)
				frame.locals.push_back(local.initial);
			stack.push_back(std::move(frame));
			live_slots += slots;
			return true;
		};
		if (!push(start->second, arguments, NoSlot))
			return {Fault::StackLimit, 0, entry_source};

		for (std::size_t count = 0; count < limits.instructions; ++count)
		{
			auto& frame = stack.back();
			const Slot pc = frame.ip++;
			const auto location = frame.fn->source[pc];
			const auto& op = frame.fn->code[pc];
			auto& r = frame.registers;
			const auto binary = [&](Binary kind)
			{
				return IntegerArithmetic(kind, r[op.y], r[op.z], r[op.x]);
			};
			const auto marshal = [&]()
			{
				call_arguments.clear();
				for (auto slot : op.arguments)
					call_arguments.push_back(r[slot]);
			};

			const DebugOperationScope operation(dispatch.operations, location);
			bool success = true;
			switch (op.opcode)
			{
			case Opcode::I32Constant: case Opcode::BoolConstant: case Opcode::F32Constant:
				r[op.x] = op.immediate;
				break;
			case Opcode::LoadLocal: r[op.x] = frame.locals[op.y]; break;
			case Opcode::StoreLocal: frame.locals[op.x] = r[op.y]; break;
			case Opcode::I32Add: success = binary(Binary::Add); break;
			case Opcode::I32Subtract: success = binary(Binary::Subtract); break;
			case Opcode::I32Multiply: success = binary(Binary::Multiply); break;
			case Opcode::I32Divide: success = binary(Binary::Divide); break;
			case Opcode::I32Equal: r[op.x] = r[op.y] == r[op.z]; break;
			case Opcode::I32Less: r[op.x] = r[op.y] < r[op.z]; break;
			case Opcode::F32Add: success = FloatArithmetic(Binary::Add, r[op.y], r[op.z], r[op.x]); break;
			case Opcode::F32Subtract: success = FloatArithmetic(Binary::Subtract, r[op.y], r[op.z], r[op.x]); break;
			case Opcode::F32Multiply: success = FloatArithmetic(Binary::Multiply, r[op.y], r[op.z], r[op.x]); break;
			case Opcode::F32Divide: success = FloatArithmetic(Binary::Divide, r[op.y], r[op.z], r[op.x]); break;
			case Opcode::F32Equal: r[op.x] = DecodeF32(r[op.y]) == DecodeF32(r[op.z]); break;
			case Opcode::F32Less: r[op.x] = DecodeF32(r[op.y]) < DecodeF32(r[op.z]); break;
			case Opcode::Jump: frame.ip = op.x; break;
			case Opcode::Branch: frame.ip = r[op.x] ? op.y : op.z; break;
			case Opcode::Call:
				marshal();
				if (dispatch.call)
				{
					const auto result = dispatch.call(dispatch.context, op.callee, call_arguments.data(), call_arguments.size(), location);
					if (result.fault != Fault::None)
						return result;
					if (op.x != NoSlot)
						frame.locals[op.x] = result.value;
				}
				else if (!push(functions.at(op.callee), call_arguments, op.x))
					return {Fault::StackLimit, 0, location};
				break;
			case Opcode::Native:
			{
				marshal();
				Scalar value = 0;
				if (!host.call || !host.call(host.context, op.binding, call_arguments, value))
					return {Fault::Native, 0, location};
				if (op.x != NoSlot)
				{
					if (!ValidScalar(frame.fn->locals[op.x].type, value))
						return {Fault::Native, 0, location};
					frame.locals[op.x] = value;
				}
				break;
			}
			case Opcode::Return:
			{
				const Scalar value = op.x == NoSlot ? 0 : r[op.x];
				const Slot destination = frame.result_local;
				live_slots -= frame.registers.size() + frame.locals.size();
				stack.pop_back();
				if (stack.empty())
					return {Fault::None, value, location};
				if (destination != NoSlot)
					stack.back().locals[destination] = value;
				break;
			}
			}
			if (!success)
				return {Fault::Arithmetic, 0, location};
		}
		const auto& frame = stack.back();
		return {Fault::InstructionLimit, 0, frame.fn->source[frame.ip]};
	}
}
