#include "Bytecode.h"

#include <algorithm>
#include <array>
#include <limits>
#include <set>

namespace bitforge::scripting
{
	namespace
	{
		Opcode EncodeBinary(Binary op, ValueType type)
		{
			if (IsBitwise(op))
				return Opcode::Bitwise;
			if (IsPredicate(op))
				return Opcode::Predicate;
			if (op == Binary::Remainder)
				return Opcode::Remainder;
			if (op == Binary::StringConcat)
				return Opcode::StringConcat;
			if (type == ValueType::U32)
			{
				switch (op)
				{
				case Binary::Add: return Opcode::U32Add;
				case Binary::Subtract: return Opcode::U32Subtract;
				case Binary::Multiply: return Opcode::U32Multiply;
				case Binary::Divide: return Opcode::U32Divide;
				default: break;
				}
			}
			if (type == ValueType::F32)
			{
				switch (op)
				{
				case Binary::Add: return Opcode::F32Add;
				case Binary::Subtract: return Opcode::F32Subtract;
				case Binary::Multiply: return Opcode::F32Multiply;
				case Binary::Divide: return Opcode::F32Divide;
				default: break;
				}
			}
			if (type == ValueType::F64)
			{
				switch (op)
				{
				case Binary::Add: return Opcode::F64Add;
				case Binary::Subtract: return Opcode::F64Subtract;
				case Binary::Multiply: return Opcode::F64Multiply;
				case Binary::Divide: return Opcode::F64Divide;
				default: break;
				}
			}
			if (type == ValueType::I64)
			{
				switch (op)
				{
				case Binary::Add: return Opcode::I64Add;
				case Binary::Subtract: return Opcode::I64Subtract;
				case Binary::Multiply: return Opcode::I64Multiply;
				case Binary::Divide: return Opcode::I64Divide;
				default: break;
				}
			}
			if (type == ValueType::U64)
			{
				switch (op)
				{
				case Binary::Add: return Opcode::U64Add;
				case Binary::Subtract: return Opcode::U64Subtract;
				case Binary::Multiply: return Opcode::U64Multiply;
				case Binary::Divide: return Opcode::U64Divide;
				default: break;
				}
			}
			switch (op)
			{
			case Binary::Add: return Opcode::I32Add;
			case Binary::Subtract: return Opcode::I32Subtract;
			case Binary::Multiply: return Opcode::I32Multiply;
			case Binary::Divide: return Opcode::I32Divide;
			default: break;
			}
			return static_cast<Opcode>(UINT8_MAX);
		}

		bool IsValue(ValueType type)
		{
			return type == ValueType::Bool || type == ValueType::String || IsNumeric(type) || IsEnumType(type) ||
				IsStructType(type) || IsObjectType(type);
		}

		bool ValidEnumCase(const EnumCases& cases, ValueType type, Scalar value)
		{
			const auto found = cases.find(type);
			return found != cases.end() && std::ranges::binary_search(found->second, DecodeU64(value));
		}

		bool ValidLeaf(const EnumCases& cases, ValueType type, Scalar value, StringAccess strings,
			ObjectAccess objects = {}, StrongObjectAccess strong_objects = {})
		{
			return IsEnumType(type) ? ValidEnumCase(cases, type, value) :
				ValidValue(type, value, strings, objects, strong_objects);
		}

		bool ValidArgument(const BytecodeFunction& fn, ValueType type, Scalar value,
			StringAccess strings, StructAccess structs, ObjectAccess objects, StrongObjectAccess strong_objects = {})
		{
			if (!IsStructType(type))
				return ValidLeaf(fn.enum_cases, type, value, strings, objects, strong_objects);
			return structs.Matches(type, value, [&](ValueType nested) { return FindStructLayout(fn.struct_layouts, nested); },
				[&](const StructField& leaf) {
					return ValidLeaf(fn.enum_cases, leaf.type, leaf.value, strings, objects, strong_objects);
				});
		}

		bool CheckSignature(const Signature& signature)
		{
			return (signature.result == ValueType::Void || IsValue(signature.result)) &&
				std::all_of(signature.parameters.begin(), signature.parameters.end(), IsValue);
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
			std::map<ValueType, const std::vector<Id>*> enum_registry;
			std::map<ValueType, const std::vector<StructField>*> struct_registry;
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
				!std::all_of(fn.registers.begin(), fn.registers.end(), IsValue))
				return fail("invalid bytecode register types");
			for (const auto& [type, cases] : fn.enum_cases)
			{
				if (!IsEnumType(type) || EnumTypeId(type) == 0 || cases.empty() || cases.front() == 0 ||
					!std::ranges::is_sorted(cases) || std::ranges::adjacent_find(cases) != cases.end())
					return fail("invalid bytecode enum declaration");
				const auto [entry, inserted] = enum_registry.try_emplace(type, &cases);
				if (!inserted && *entry->second != cases)
					return fail("inconsistent bytecode enum declaration");
			}
			for (const auto& [type, fields] : fn.struct_layouts)
			{
				if (!IsStructType(type) || StructTypeId(type) == 0 || fields.empty() || fields.size() > MaxStructFields)
					return fail("invalid bytecode struct declaration");
				Id previous = 0;
				for (const auto& field : fields)
				{
					if (field.id <= previous || !IsValue(field.type) ||
						(IsStructType(field.type) ? field.value != 0 : !ValidLeaf(fn.enum_cases, field.type, field.value, {})))
						return fail("invalid bytecode struct field");
					previous = field.id;
				}
				const auto [entry, inserted] = struct_registry.try_emplace(type, &fields);
				if (!inserted && *entry->second != fields)
					return fail("inconsistent bytecode struct declaration");
			}
			if (!ValidStructLayouts(fn.struct_layouts))
				return fail("invalid bytecode struct nesting");
			const auto declared = [&](ValueType type) {
				if (IsEnumType(type))
					return fn.enum_cases.contains(type);
				if (IsStructType(type))
					return fn.struct_layouts.contains(type);
				return true;
			};
			if (!declared(fn.signature.result) || !std::ranges::all_of(fn.registers, declared))
				return fail("undeclared bytecode nominal type");
			for (const auto& local : fn.locals)
			{
				const bool valid = local.type == ValueType::String ?
					local.initial == 0 && local.text.size() <= MaxScriptStringBytes :
					local.text.empty() && (IsStructType(local.type) ?
						declared(local.type) && local.initial == 0 :
						ValidLeaf(fn.enum_cases, local.type, local.initial, {}));
				if (!valid)
					return fail("invalid bytecode local initializer");
			}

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
				case Opcode::TryConvert:
					return op.x < fn.registers.size() && op.destination_local < fn.locals.size() &&
						read(op.x, fn.registers[op.x]) &&
						CanConvertNumeric(fn.registers[op.x], fn.locals[op.destination_local].type) &&
						starts.contains(op.y) && starts.contains(op.z);
				case Opcode::TryNative:
				{
					const auto target = bindings.find(op.binding);
					return target != bindings.end() && call(target->second) &&
						starts.contains(op.y) && starts.contains(op.z);
				}
				case Opcode::TryCall:
				{
					const auto target = program.find(op.callee);
					return target != program.end() && call(target->second.signature) &&
						starts.contains(op.y) && starts.contains(op.z);
				}
				case Opcode::Return:
					return fn.signature.result == ValueType::Void ? op.x == NoSlot : read(op.x, fn.signature.result);
				default: return false;
				}
			}
			switch (op.opcode)
			{
			case Opcode::I32Constant:
				return ValidScalar(ValueType::I32, op.immediate) && write(op.x, ValueType::I32);
			case Opcode::BoolConstant:
				return ValidScalar(ValueType::Bool, op.immediate) && write(op.x, ValueType::Bool);
			case Opcode::F32Constant:
				return ValidScalar(ValueType::F32, op.immediate) && write(op.x, ValueType::F32);
			case Opcode::U32Constant:
				return ValidScalar(ValueType::U32, op.immediate) && write(op.x, ValueType::U32);
			case Opcode::F64Constant:
				return write(op.x, ValueType::F64);
			case Opcode::I64Constant:
				return write(op.x, ValueType::I64);
			case Opcode::U64Constant:
				return write(op.x, ValueType::U64);
			case Opcode::ObjectConstant:
				return op.immediate == 0 && op.x < fn.registers.size() && IsObjectType(fn.registers[op.x]) &&
					write(op.x, fn.registers[op.x]);
			case Opcode::EnumConstant:
				return op.x < fn.registers.size() && IsEnumType(fn.registers[op.x]) &&
					ValidEnumCase(fn.enum_cases, fn.registers[op.x], op.immediate) && write(op.x, fn.registers[op.x]);
			case Opcode::StringConstant:
				return op.immediate >= 0 && static_cast<std::uint64_t>(op.immediate) < fn.strings.size() &&
					fn.strings[op.immediate].size() <= MaxScriptStringBytes && write(op.x, ValueType::String);
			case Opcode::StringConcat:
				return read(op.y, ValueType::String) && read(op.z, ValueType::String) && write(op.x, ValueType::String);
			case Opcode::StringByteLength:
				return read(op.y, ValueType::String) && write(op.x, ValueType::I32);
			case Opcode::MakeStruct:
			{
				if (op.x >= fn.registers.size())
					return false;
				const auto layout = fn.struct_layouts.find(fn.registers[op.x]);
				if (layout == fn.struct_layouts.end() || layout->second.size() != op.arguments.size())
					return false;
				for (std::size_t i = 0; i < op.arguments.size(); ++i)
					if (!read(op.arguments[i], layout->second[i].type))
						return false;
				return write(op.x, layout->first);
			}
			case Opcode::GetStructField:
			case Opcode::WithStructField:
			{
				if (op.y >= fn.registers.size())
					return false;
				const auto layout = fn.struct_layouts.find(fn.registers[op.y]);
				if (layout == fn.struct_layouts.end() || !read(op.y, layout->first))
					return false;
				const auto field = std::ranges::find(layout->second, DecodeU64(op.immediate), &StructField::id);
				if (field == layout->second.end())
					return false;
				if (op.opcode == Opcode::WithStructField)
					return read(op.z, field->type) && write(op.x, layout->first);
				return write(op.x, field->type);
			}
			case Opcode::LoadLocal:
				return op.y < fn.locals.size() && write(op.x, fn.locals[op.y].type);
			case Opcode::StoreLocal:
				return op.x < fn.locals.size() && read(op.y, fn.locals[op.x].type);
			case Opcode::I32Add: case Opcode::I32Subtract: case Opcode::I32Multiply: case Opcode::I32Divide:
				return read(op.y, ValueType::I32) && read(op.z, ValueType::I32) && write(op.x, ValueType::I32);
			case Opcode::F32Add: case Opcode::F32Subtract: case Opcode::F32Multiply: case Opcode::F32Divide:
				return read(op.y, ValueType::F32) && read(op.z, ValueType::F32) && write(op.x, ValueType::F32);
			case Opcode::F64Add: case Opcode::F64Subtract: case Opcode::F64Multiply: case Opcode::F64Divide:
				return read(op.y, ValueType::F64) && read(op.z, ValueType::F64) && write(op.x, ValueType::F64);
			case Opcode::I64Add: case Opcode::I64Subtract: case Opcode::I64Multiply: case Opcode::I64Divide:
				return read(op.y, ValueType::I64) && read(op.z, ValueType::I64) && write(op.x, ValueType::I64);
			case Opcode::U64Add: case Opcode::U64Subtract: case Opcode::U64Multiply: case Opcode::U64Divide:
				return read(op.y, ValueType::U64) && read(op.z, ValueType::U64) && write(op.x, ValueType::U64);
			case Opcode::U32Add: case Opcode::U32Subtract: case Opcode::U32Multiply: case Opcode::U32Divide:
				return read(op.y, ValueType::U32) && read(op.z, ValueType::U32) && write(op.x, ValueType::U32);
			case Opcode::Convert:
			case Opcode::Widen:
				return op.y < fn.registers.size() && op.x < fn.registers.size() &&
					(op.opcode == Opcode::Widen ? CanWidenNumeric(fn.registers[op.y], fn.registers[op.x]) :
						CanConvertNumeric(fn.registers[op.y], fn.registers[op.x])) &&
					read(op.y, fn.registers[op.y]) && write(op.x, fn.registers[op.x]);
			case Opcode::Predicate:
			{
				if (op.y >= fn.registers.size())
					return false;
				const auto type = fn.registers[op.y];
				return AcceptsPredicate(op.binary, type) && read(op.y, type) && read(op.z, type) &&
					write(op.x, ValueType::Bool);
			}
			case Opcode::BoolNot:
				return read(op.y, ValueType::Bool) && write(op.x, ValueType::Bool);
			case Opcode::Negate:
			{
				if (op.y >= fn.registers.size())
					return false;
				const auto type = fn.registers[op.y];
				return CanNegate(type) && read(op.y, type) && write(op.x, type);
			}
			case Opcode::Remainder:
			{
				if (op.y >= fn.registers.size())
					return false;
				const auto type = fn.registers[op.y];
				return IsInteger(type) && read(op.y, type) && read(op.z, type) && write(op.x, type);
			}
			case Opcode::Bitwise:
			case Opcode::BitNot:
			{
				if (op.y >= fn.registers.size())
					return false;
				const auto type = fn.registers[op.y];
				return IsInteger(type) && read(op.y, type) &&
					(op.opcode == Opcode::BitNot || (IsBitwise(op.binary) &&
						read(op.z, IsShift(op.binary) ? ValueType::I32 : type))) && write(op.x, type);
			}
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
			body.enum_cases = fn.enum_cases;
			body.struct_layouts = fn.struct_layouts;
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
						op.immediate = step.constant;
						switch (fn.registers[step.destination])
						{
						case ValueType::Bool: op.opcode = Opcode::BoolConstant; break;
						case ValueType::F32: op.opcode = Opcode::F32Constant; break;
						case ValueType::F64: op.opcode = Opcode::F64Constant; break;
						case ValueType::I64: op.opcode = Opcode::I64Constant; break;
						case ValueType::U64: op.opcode = Opcode::U64Constant; break;
						case ValueType::U32: op.opcode = Opcode::U32Constant; break;
						case ValueType::String:
							op.opcode = Opcode::StringConstant;
							op.immediate = static_cast<Scalar>(body.strings.size());
							body.strings.push_back(step.text);
							break;
						case ValueType::Object: case ValueType::StrongObject: op.opcode = Opcode::ObjectConstant; break;
						default:
							op.opcode = IsEnumType(fn.registers[step.destination]) ? Opcode::EnumConstant : Opcode::I32Constant;
							break;
						}
						break;
					case Instruction::Kind::LoadLocal: op.opcode = Opcode::LoadLocal; break;
					case Instruction::Kind::StoreLocal: op.opcode = Opcode::StoreLocal; break;
					case Instruction::Kind::Binary:
						op.opcode = EncodeBinary(step.binary, fn.registers[step.a]);
						if (op.opcode == Opcode::Bitwise || op.opcode == Opcode::Predicate)
							op.binary = step.binary;
						break;
					case Instruction::Kind::BitNot: op.opcode = Opcode::BitNot; break;
					case Instruction::Kind::BoolNot: op.opcode = Opcode::BoolNot; break;
					case Instruction::Kind::Negate: op.opcode = Opcode::Negate; break;
					case Instruction::Kind::StringByteLength: op.opcode = Opcode::StringByteLength; break;
					case Instruction::Kind::MakeStruct:
						op.opcode = Opcode::MakeStruct;
						op.arguments = step.arguments;
						break;
					case Instruction::Kind::GetStructField:
						op.opcode = Opcode::GetStructField;
						op.immediate = EncodeU64(step.field);
						break;
					case Instruction::Kind::WithStructField:
						op.opcode = Opcode::WithStructField;
						op.immediate = EncodeU64(step.field);
						break;
					case Instruction::Kind::Convert: op.opcode = Opcode::Convert; break;
					case Instruction::Kind::Widen: op.opcode = Opcode::Widen; break;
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
				case Terminator::Kind::TryConvert:
					op.opcode = Opcode::TryConvert;
					op.x = block.end.value;
					op.y = body.blocks[block.end.first];
					op.z = body.blocks[block.end.second];
					op.destination_local = block.end.destination_local;
					break;
				case Terminator::Kind::TryNative:
					op.opcode = Opcode::TryNative;
					op.x = block.end.destination_local;
					op.y = body.blocks[block.end.first];
					op.z = body.blocks[block.end.second];
					op.binding = block.end.binding;
					op.arguments = block.end.arguments;
					break;
				case Terminator::Kind::TryCall:
					op.opcode = Opcode::TryCall;
					op.x = block.end.destination_local;
					op.y = body.blocks[block.end.first];
					op.z = body.blocks[block.end.second];
					op.callee = block.end.callee;
					op.arguments = block.end.arguments;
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

	namespace
	{
		class Machine
		{
		public:
			Machine(const VerifiedBytecode* program, FunctionId entry, std::span<const Scalar> arguments, Limits limits,
				StringAccess strings, StructAccess structs, ObjectAccess objects, StrongObjectAccess strong_objects)
				: functions(program ? &program->Functions() : nullptr), limits(limits), strings(strings), structs(structs),
				objects(objects), strong_objects(strong_objects), location{entry, 0, 0}
			{
				if (!functions)
				{
					Finish({Fault::InvalidEntry, 0, location}, 0);
					return;
				}
				const auto start = functions->find(entry);
				if (start == functions->end())
				{
					Finish({Fault::InvalidEntry, 0, location}, 0);
					return;
				}
				const auto& signature = start->second.signature;
				bool valid = arguments.size() == signature.parameters.size();
				for (std::size_t i = 0; valid && i < arguments.size(); ++i)
					valid = ValidArgument(start->second, signature.parameters[i], arguments[i], strings, structs,
						objects, strong_objects);
				if (!valid)
				{
					Finish({Fault::InvalidArguments, 0, location}, 0);
					return;
				}
				if (const auto fault = Push(start->second, arguments, NoSlot, {}); fault != Fault::None)
					Finish({fault, 0, fault == Fault::StackLimit ? location : start->second.source.front()}, 0);
			}

			BytecodeRun Run(NativeHost host, std::size_t quantum, ScriptDispatch dispatch, BytecodeBreakpoint breakpoint,
				std::span<SourceLocation> fault_callers = {}, BytecodeFrameHooks frames = {});
			std::size_t FrameCount() const noexcept { return stack.size(); }
			std::optional<BytecodeFrameView> Inspect(std::size_t from_top) const noexcept;
			std::size_t Remaining() const noexcept { return remaining; }
			BytecodeRun Abort(std::size_t count, std::span<SourceLocation> fault_callers)
			{
				return Finish({Fault::Runtime, 0, location}, count, fault_callers);
			}

		private:
			struct Frame
			{
				const BytecodeFunction* fn;
				std::vector<Scalar> registers;
				std::vector<Scalar> locals;
				Slot ip;
				Slot result_local;
				SourceLocation called_from;
				Slot catch_success = NoSlot;
				Slot catch_failure = NoSlot;
			};

			Fault Push(const BytecodeFunction& fn, std::span<const Scalar> args, Slot destination, SourceLocation caller)
			{
				const auto slots = fn.registers.size() + fn.locals.size();
				if (stack.size() >= limits.frames || slots > limits.live_slots - live_slots)
					return Fault::StackLimit;
				Frame frame{&fn, std::vector<Scalar>(fn.registers.size()), {}, 0, destination, caller};
				std::copy(args.begin(), args.end(), frame.registers.begin());
				frame.locals.reserve(fn.locals.size());
				for (const auto& local : fn.locals)
				{
					Scalar initial = local.initial;
					if (local.type == ValueType::String && !strings.Intern(local.text, initial))
						return Fault::Runtime;
					if (IsStructType(local.type) && !structs.Default(local.type,
						[&](ValueType type) { return FindStructLayout(fn.struct_layouts, type); }, initial))
						return Fault::Runtime;
					frame.locals.push_back(initial);
				}
				stack.push_back(std::move(frame));
				live_slots += slots;
				return Fault::None;
			}

			BytecodeRun Finish(RunResult result, std::size_t count, std::span<SourceLocation> fault_callers = {})
			{
				std::size_t written = 0;
				if (result.fault != Fault::None && !stack.empty())
				{
					written = std::min(fault_callers.size(), stack.size() - 1);
					const auto first = stack.size() - written;
					for (std::size_t index = 0; index < written; ++index)
						fault_callers[index] = stack[first + index].called_from;
				}
				completed = result;
				stack.clear();
				return {BytecodeRunState::Complete, result, count, written};
			}

			const Bytecode* functions;
			Limits limits;
			StringAccess strings;
			StructAccess structs;
			ObjectAccess objects;
			StrongObjectAccess strong_objects;
			SourceLocation location;
			std::vector<Frame> stack;
			std::vector<Scalar> call_arguments;
			std::size_t live_slots = 0;
			std::size_t remaining = limits.instructions;
			std::optional<RunResult> completed;
			bool paused_before = false;
		};

		std::optional<BytecodeFrameView> Machine::Inspect(std::size_t from_top) const noexcept
		{
			if (from_top >= stack.size())
				return std::nullopt;
			const auto index = stack.size() - 1 - from_top;
			const auto& frame = stack[index];
			const auto where = from_top ? stack[index + 1].called_from : frame.fn->source[frame.ip];
			return BytecodeFrameView{where, frame.called_from, from_top ? frame.ip - 1 : frame.ip, index + 1,
				frame.fn->signature.parameters,
				std::span(frame.registers).first(frame.fn->signature.parameters.size()), frame.fn->locals, frame.locals};
		}

		BytecodeRun Machine::Run(NativeHost host, std::size_t quantum, ScriptDispatch dispatch, BytecodeBreakpoint breakpoint,
			std::span<SourceLocation> fault_callers, BytecodeFrameHooks frames)
		{
			if (completed)
				return {BytecodeRunState::Complete, *completed};
			const ObjectAccess object_access = host.objects.validate ? host.objects : objects;
			const StrongObjectAccess strong_access = host.strong_objects.validate ? host.strong_objects : strong_objects;
			std::size_t count = 0;
			const auto finish = [&](RunResult result) {
				if (result.fault != Fault::None)
				{
					for (std::size_t index = stack.size(); index > 1; --index)
					{
						const auto caller_index = index - 2;
						if (stack[caller_index].catch_failure == NoSlot)
							continue;
						while (stack.size() > caller_index + 1)
						{
							live_slots -= stack.back().registers.size() + stack.back().locals.size();
							stack.pop_back();
							if (frames.returned)
								frames.returned(frames.context);
						}
						stack.back().ip = stack.back().catch_failure;
						stack.back().catch_success = NoSlot;
						stack.back().catch_failure = NoSlot;
						return BytecodeRun{BytecodeRunState::SliceEnded, {}, count};
					}
				}
				return Finish(result, count, fault_callers);
			};
			while (true)
			{
				auto& frame = stack.back();
				location = frame.fn->source[frame.ip];
				if (limits.cancellation && limits.cancellation->load(std::memory_order_acquire))
					return finish({Fault::Cancelled, 0, location});
				if (remaining == 0)
					return finish({Fault::InstructionLimit, 0, location});
				if (count == quantum)
					return {BytecodeRunState::SliceEnded, {}, count};
				if (!paused_before && breakpoint.pause_before && breakpoint.pause_before(breakpoint.context, *Inspect(0)))
				{
					paused_before = true;
					return {BytecodeRunState::Paused, {}, count};
				}
				paused_before = false;
				const Slot pc = frame.ip++;
				++count;
				--remaining;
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
				case Opcode::I32Constant: case Opcode::BoolConstant: case Opcode::F32Constant: case Opcode::U32Constant: case Opcode::F64Constant:
				case Opcode::I64Constant: case Opcode::U64Constant: case Opcode::EnumConstant: case Opcode::ObjectConstant:
					r[op.x] = op.immediate;
					break;
				case Opcode::StringConstant:
					if (!strings.Intern(frame.fn->strings[op.immediate], r[op.x]))
						return finish({Fault::Runtime, 0, location});
					break;
				case Opcode::StringConcat:
					if (!strings.Concat(r[op.y], r[op.z], r[op.x]))
						return finish({Fault::Runtime, 0, location});
					break;
				case Opcode::StringByteLength:
				{
					std::int32_t length;
					if (!strings.ByteLength(r[op.y], length))
						return finish({Fault::Runtime, 0, location});
					r[op.x] = length;
					break;
				}
				case Opcode::MakeStruct:
				{
					const auto type = frame.fn->registers[op.x];
					const auto& layout = frame.fn->struct_layouts.at(type);
					std::array<StructField, MaxStructFields> fields;
					for (std::size_t i = 0; i < layout.size(); ++i)
						fields[i] = {layout[i].id, layout[i].type, r[op.arguments[i]]};
					if (!structs.Create(type, {fields.data(), layout.size()}, r[op.x]))
						return finish({Fault::Runtime, 0, location});
					break;
				}
				case Opcode::GetStructField:
					if (!structs.Get(frame.fn->registers[op.y], r[op.y], DecodeU64(op.immediate),
						frame.fn->registers[op.x], r[op.x]))
						return finish({Fault::Runtime, 0, location});
					break;
				case Opcode::WithStructField:
					if (!structs.With(frame.fn->registers[op.y], r[op.y],
						{DecodeU64(op.immediate), frame.fn->registers[op.z], r[op.z]}, r[op.x]))
						return finish({Fault::Runtime, 0, location});
					break;
				case Opcode::LoadLocal: r[op.x] = frame.locals[op.y]; break;
				case Opcode::StoreLocal: frame.locals[op.x] = r[op.y]; break;
				case Opcode::I32Add: success = binary(Binary::Add); break;
				case Opcode::I32Subtract: success = binary(Binary::Subtract); break;
				case Opcode::I32Multiply: success = binary(Binary::Multiply); break;
				case Opcode::I32Divide: success = binary(Binary::Divide); break;
				case Opcode::F32Add: success = FloatArithmetic(Binary::Add, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::F32Subtract: success = FloatArithmetic(Binary::Subtract, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::F32Multiply: success = FloatArithmetic(Binary::Multiply, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::F32Divide: success = FloatArithmetic(Binary::Divide, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::F64Add: success = DoubleArithmetic(Binary::Add, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::F64Subtract: success = DoubleArithmetic(Binary::Subtract, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::F64Multiply: success = DoubleArithmetic(Binary::Multiply, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::F64Divide: success = DoubleArithmetic(Binary::Divide, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::I64Add: success = Signed64Arithmetic(Binary::Add, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::I64Subtract: success = Signed64Arithmetic(Binary::Subtract, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::I64Multiply: success = Signed64Arithmetic(Binary::Multiply, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::I64Divide: success = Signed64Arithmetic(Binary::Divide, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::U64Add: success = Unsigned64Arithmetic(Binary::Add, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::U64Subtract: success = Unsigned64Arithmetic(Binary::Subtract, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::U64Multiply: success = Unsigned64Arithmetic(Binary::Multiply, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::U64Divide: success = Unsigned64Arithmetic(Binary::Divide, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::U32Add: success = UnsignedArithmetic(Binary::Add, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::U32Subtract: success = UnsignedArithmetic(Binary::Subtract, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::U32Multiply: success = UnsignedArithmetic(Binary::Multiply, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::U32Divide: success = UnsignedArithmetic(Binary::Divide, r[op.y], r[op.z], r[op.x]); break;
				case Opcode::Convert:
					success = ConvertNumeric(frame.fn->registers[op.y], frame.fn->registers[op.x], r[op.y], r[op.x]);
					break;
				case Opcode::Widen:
					r[op.x] = WidenNumeric(frame.fn->registers[op.y], frame.fn->registers[op.x], r[op.y]);
					break;
				case Opcode::Predicate:
					r[op.x] = EvaluatePackedPredicate(op.binary, frame.fn->registers[op.y], r[op.y], r[op.z]);
					break;
				case Opcode::BoolNot:
					r[op.x] = !r[op.y];
					break;
				case Opcode::Negate:
					success = Negate(frame.fn->registers[op.y], r[op.y], r[op.x]);
					break;
				case Opcode::Remainder:
					success = PackedIntegerRemainder(frame.fn->registers[op.y], r[op.y], r[op.z], r[op.x]);
					break;
				case Opcode::Bitwise:
					success = BitwiseArithmetic(op.binary, frame.fn->registers[op.y], r[op.y], r[op.z], r[op.x]);
					break;
				case Opcode::BitNot:
					r[op.x] = BitNot(frame.fn->registers[op.y], r[op.y]);
					break;
				case Opcode::Jump: frame.ip = op.x; break;
				case Opcode::Branch: frame.ip = r[op.x] ? op.y : op.z; break;
				case Opcode::TryConvert:
					frame.ip = ConvertNumeric(frame.fn->registers[op.x],
						frame.fn->locals[op.destination_local].type, r[op.x],
						frame.locals[op.destination_local]) ? op.y : op.z;
					break;
				case Opcode::TryNative:
				{
					bool valid = true;
					for (const auto slot : op.arguments)
						valid = valid && ValidArgument(*frame.fn, frame.fn->registers[slot], r[slot], strings, structs,
							object_access, strong_access);
					Scalar value = 0;
					if (valid)
					{
						marshal();
						valid = host.call && host.call(host.context, op.binding, call_arguments, value);
					}
					if (valid && op.x != NoSlot)
					{
						const auto type = frame.fn->locals[op.x].type;
						valid = ValidArgument(*frame.fn, type, value, strings, structs, object_access, strong_access);
						if (valid)
							frame.locals[op.x] = value;
					}
					frame.ip = valid ? op.y : op.z;
					break;
				}
				case Opcode::TryCall:
				{
					bool valid = true;
					for (const auto slot : op.arguments)
						valid = valid && ValidArgument(*frame.fn, frame.fn->registers[slot], r[slot], strings, structs,
							object_access, strong_access);
					if (!valid)
					{
						frame.ip = op.z;
						break;
					}
					marshal();
					if (dispatch.call)
					{
						const auto result = dispatch.call(dispatch.context, op.callee, call_arguments.data(),
							call_arguments.size(), location);
						valid = result.fault == Fault::None;
						if (valid && op.x != NoSlot)
						{
							const auto type = frame.fn->locals[op.x].type;
							valid = ValidArgument(*frame.fn, type, result.value, strings, structs,
								object_access, strong_access);
							if (valid)
								frame.locals[op.x] = result.value;
						}
						frame.ip = valid ? op.y : op.z;
					}
					else
					{
						frame.catch_success = op.y;
						frame.catch_failure = op.z;
						frame.ip = op.y;
						const auto& callee = functions->at(op.callee);
						if (const auto fault = Push(callee, call_arguments, op.x, location); fault != Fault::None)
						{
							frame.ip = op.z;
							frame.catch_success = NoSlot;
							frame.catch_failure = NoSlot;
						}
						else if (frames.pushed)
							frames.pushed(frames.context, op.callee);
					}
					break;
				}
				case Opcode::Call:
					for (std::size_t i = 0; i < op.arguments.size(); ++i)
					{
						const auto slot = op.arguments[i];
						if (!ValidArgument(*frame.fn, frame.fn->registers[slot], r[slot], strings, structs,
							object_access, strong_access))
							return finish({Fault::Runtime, 0, location});
					}
					marshal();
					if (dispatch.call)
					{
						const auto result = dispatch.call(dispatch.context, op.callee, call_arguments.data(), call_arguments.size(), location);
						if (result.fault != Fault::None)
							return finish(result);
						if (op.x != NoSlot)
						{
							const auto type = frame.fn->locals[op.x].type;
							if ((type == ValueType::String || IsObjectType(type) || IsEnumType(type) || IsStructType(type)) &&
								!ValidArgument(*frame.fn, type, result.value, strings, structs, object_access, strong_access))
								return finish({Fault::Runtime, 0, location});
							frame.locals[op.x] = result.value;
						}
					}
					else
					{
						const auto& callee = functions->at(op.callee);
						if (const auto fault = Push(callee, call_arguments, op.x, location); fault != Fault::None)
							return finish({fault, 0, fault == Fault::Runtime ? callee.source.front() : location});
						if (frames.pushed)
							frames.pushed(frames.context, op.callee);
					}
					break;
				case Opcode::Native:
				{
					for (std::size_t i = 0; i < op.arguments.size(); ++i)
					{
						const auto slot = op.arguments[i];
						if (!ValidArgument(*frame.fn, frame.fn->registers[slot], r[slot], strings, structs,
							object_access, strong_access))
							return finish({Fault::Native, 0, location});
					}
					marshal();
					Scalar value = 0;
					if (!host.call || !host.call(host.context, op.binding, call_arguments, value))
						return finish({Fault::Native, 0, location});
					if (op.x != NoSlot)
					{
						if (!ValidArgument(*frame.fn, frame.fn->locals[op.x].type, value, strings, structs,
							object_access, strong_access))
							return finish({Fault::Native, 0, location});
						frame.locals[op.x] = value;
					}
					break;
				}
				case Opcode::Return:
				{
					const Scalar value = op.x == NoSlot ? 0 : r[op.x];
					if (op.x != NoSlot && IsObjectType(frame.fn->signature.result) &&
						!ValidValue(frame.fn->signature.result, value, strings, object_access, strong_access))
						return finish({Fault::Runtime, 0, location});
					const Slot destination = frame.result_local;
					live_slots -= frame.registers.size() + frame.locals.size();
					stack.pop_back();
					if (frames.returned)
						frames.returned(frames.context);
					if (stack.empty())
						return finish({Fault::None, value, location});
					stack.back().catch_success = NoSlot;
					stack.back().catch_failure = NoSlot;
					if (destination != NoSlot)
						stack.back().locals[destination] = value;
					break;
				}
				}
				if (!success)
					return finish({Fault::Arithmetic, 0, location});
			}
		}
	}

	struct BytecodeExecution::State
	{
		std::shared_ptr<const VerifiedBytecode> program;
		Machine machine;

		State(std::shared_ptr<const VerifiedBytecode> program, FunctionId entry,
			std::span<const Scalar> arguments, Limits limits, StringAccess strings, StructAccess structs, ObjectAccess objects,
			StrongObjectAccess strong_objects)
			: program(std::move(program)), machine(this->program.get(), entry, arguments, limits, strings, structs,
				objects, strong_objects) {}
	};

	BytecodeExecution::BytecodeExecution(std::shared_ptr<const VerifiedBytecode> program, FunctionId entry,
		std::span<const Scalar> arguments, Limits limits, StringAccess strings, StructAccess structs, ObjectAccess objects,
		StrongObjectAccess strong_objects)
		: state(std::make_unique<State>(std::move(program), entry, arguments, limits, strings, structs,
			objects, strong_objects)) {}

	BytecodeExecution::~BytecodeExecution() = default;

	BytecodeRun BytecodeExecution::Resume(NativeHost host, std::size_t operations, BytecodeBreakpoint breakpoint,
		BytecodeObservation observation)
	{
		const auto previous_budget = state->machine.Remaining();
		try
		{
			return state->machine.Run(host, operations, {nullptr, nullptr, observation.operations}, breakpoint,
				observation.fault_callers, observation.frames);
		}
		catch (...)
		{
			return state->machine.Abort(previous_budget - state->machine.Remaining(), observation.fault_callers);
		}
	}

	std::size_t BytecodeExecution::FrameCount() const noexcept { return state->machine.FrameCount(); }

	std::optional<BytecodeFrameView> BytecodeExecution::Inspect(std::size_t from_top) const noexcept
	{
		return state->machine.Inspect(from_top);
	}

	RunResult Execute(const VerifiedBytecode& program, FunctionId entry, std::span<const Scalar> arguments,
		NativeHost host, Limits limits, ScriptDispatch dispatch)
	{
		try
		{
			Machine machine(&program, entry, arguments, limits, host.strings, host.structs, host.objects,
				host.strong_objects);
			while (true)
			{
				const auto run = machine.Run(host, SIZE_MAX, dispatch, {});
				if (run.state != BytecodeRunState::SliceEnded)
					return run.result;
			}
		}
		catch (...)
		{
			return {Fault::Runtime, 0, {entry, 0, 0}};
		}
	}
}
