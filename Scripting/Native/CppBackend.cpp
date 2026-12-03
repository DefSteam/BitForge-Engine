#include "CppBackend.h"

#include <ostream>

namespace bitforge::scripting
{
	namespace
	{
		std::string Symbol(FunctionId id)
		{
			return "graph_" + std::to_string(id.asset) + "_" + std::to_string(id.graph);
		}

		std::string Typed(ValueType type)
		{
			if (IsEnumType(type))
				return "Enum_" + std::to_string(EnumTypeId(type));
			if (IsStructType(type))
				return "Scalar";
			switch (type)
			{
			case ValueType::Bool: return "bool";
			case ValueType::F32: return "float";
			case ValueType::F64: return "double";
			case ValueType::U32: return "std::uint32_t";
			case ValueType::U64: return "std::uint64_t";
			case ValueType::I64: return "Scalar";
			case ValueType::String: return "Scalar";
			case ValueType::Object: return "Scalar";
			case ValueType::StrongObject: return "Scalar";
			default: return "std::int32_t";
			}
		}

		void WritePacked(std::ostream& output, ValueType type, std::string_view expression)
		{
			if (IsEnumType(type))
				output << "EncodeU64(static_cast<std::uint64_t>(" << expression << "))";
			else if (type == ValueType::F32)
				output << "EncodeF32(" << expression << ')';
			else if (type == ValueType::F64)
				output << "EncodeF64(" << expression << ')';
			else if (type == ValueType::U32)
				output << "EncodeU32(" << expression << ')';
			else if (type == ValueType::U64)
				output << "EncodeU64(" << expression << ')';
			else
				output << expression;
		}

		void WriteFromScalar(std::ostream& output, ValueType type, std::string_view expression)
		{
			if (IsEnumType(type))
				output << "static_cast<" << Typed(type) << ">(DecodeU64(" << expression << "))";
			else if (type == ValueType::F32)
				output << "DecodeF32(" << expression << ')';
			else if (type == ValueType::F64)
				output << "DecodeF64(" << expression << ')';
			else if (type == ValueType::U32)
				output << "DecodeU32(" << expression << ')';
			else if (type == ValueType::U64)
				output << "DecodeU64(" << expression << ')';
			else if (type == ValueType::Bool)
				output << '(' << expression << " != 0)";
			else
				output << expression;
		}

		void WriteLiteral(std::ostream& output, ValueType type, Scalar value)
		{
			if (IsEnumType(type))
				output << Typed(type) << "::Case_" << DecodeU64(value);
			else if (type == ValueType::F32)
				output << "DecodeF32(static_cast<Scalar>(" << value << "))";
			else if (type == ValueType::F64)
				output << "DecodeF64(std::bit_cast<Scalar>(std::uint64_t{" << std::bit_cast<std::uint64_t>(value) << "ULL}))";
			else if (type == ValueType::U32)
				output << DecodeU32(value) << 'u';
			else if (type == ValueType::U64)
				output << DecodeU64(value) << "ULL";
			else if (type == ValueType::I64)
				output << "std::bit_cast<Scalar>(std::uint64_t{" << DecodeU64(value) << "ULL})";
			else
				output << value;
		}

		void WriteEnums(std::ostream& output, const ProgramIR& program, const std::set<FunctionId>* selected = nullptr)
		{
			std::map<ValueType, const std::vector<Id>*> types;
			for (const auto& [id, fn] : program.functions)
				if (!selected || selected->contains(id))
					for (const auto& [type, cases] : fn.enum_cases)
						types.try_emplace(type, &cases);
			if (!selected)
				for (const auto& [asset, variables] : program.class_variables)
					for (const auto& variable : variables)
						for (const auto& [type, cases] : variable.struct_cases)
							types.try_emplace(type, &cases);
			for (const auto& [type, cases] : types)
			{
				output << "enum class " << Typed(type) << " : std::uint64_t {\n";
				for (const auto id : *cases)
					output << "  Case_" << id << " = " << id << "ULL,\n";
				output << "};\n[[maybe_unused]] static constexpr bool IsCase_" << EnumTypeId(type)
					<< "(std::uint64_t value) noexcept {\n  switch (value) {\n";
				for (const auto id : *cases)
					output << "  case " << id << "ULL:\n";
				output << "    return true;\n  default: return false;\n  }\n}\n";
			}
		}

		void WriteType(std::ostream& output, ValueType type)
		{
			output << "static_cast<ValueType>(" << static_cast<std::uint64_t>(type) << "ULL)";
		}

		void WriteStructs(std::ostream& output, const ProgramIR& program, const std::set<FunctionId>* selected = nullptr)
		{
			std::map<ValueType, const std::vector<StructField>*> types;
			for (const auto& [id, fn] : program.functions)
				if (!selected || selected->contains(id))
					for (const auto& [type, fields] : fn.struct_layouts)
						types.try_emplace(type, &fields);
			if (!selected)
				for (const auto& [asset, variables] : program.class_variables)
					for (const auto& variable : variables)
						for (const auto& [type, fields] : variable.struct_layouts)
							types.try_emplace(type, &fields);
			for (const auto& [type, fields] : types)
			{
				const auto id = StructTypeId(type);
				output << "static constexpr std::array<StructField," << fields->size() << "> Layout_" << id << "{{\n";
				for (const auto& field : *fields)
				{
					output << "  {" << field.id << "ULL,";
					WriteType(output, field.type);
					output << ",EncodeU64(" << DecodeU64(field.value) << "ULL)},\n";
				}
				output << "}};\n";
			}
			if (types.empty())
				return;
			output << "[[maybe_unused]] static std::span<const StructField> FindLayout(ValueType type) noexcept {\n"
				<< "  switch (static_cast<std::uint64_t>(type)) {\n";
			for (const auto& [type, fields] : types)
			{
				output << "  case " << static_cast<std::uint64_t>(type) << "ULL: return Layout_" << StructTypeId(type) << ";\n";
			}
			output << "  default: return {};\n  }\n}\n"
				<< "[[maybe_unused]] static bool IsStructEnumCase(ValueType type, [[maybe_unused]] Id value) noexcept {\n"
				<< "  switch (static_cast<std::uint64_t>(type)) {\n";
			std::set<ValueType> enums;
			for (const auto& [type, fields] : types)
				for (const auto& field : *fields)
					if (IsEnumType(field.type))
						enums.insert(field.type);
			for (const auto type : enums)
				output << "  case " << static_cast<std::uint64_t>(type) << "ULL: return IsCase_" << EnumTypeId(type) << "(value);\n";
			output << "  default: return false;\n  }\n}\n"
				<< "[[maybe_unused]] static bool IsStruct(StructAccess structs, StringAccess strings, ObjectAccess objects, StrongObjectAccess strong_objects, ValueType type, Scalar value) noexcept {\n"
				<< "  return structs.Matches(type,value,FindLayout,[&](const StructField& field) noexcept {\n"
				<< "    return IsEnumType(field.type) ? IsStructEnumCase(field.type,DecodeU64(field.value)) : "
				<< "ValidValue(field.type,field.value,strings,objects,strong_objects);\n  });\n}\n";
		}

		void CheckStruct(std::ostream& output, ValueType type, std::string_view value)
		{
			output << "  if (!IsStruct(host.structs,host.strings,host.objects,host.strong_objects,";
			WriteType(output, type);
			output << ',' << value << ")) ";
		}

		void WriteConversion(std::ostream& output, ValueType from, ValueType to, Slot input)
		{
			output << "ConvertNumeric(static_cast<ValueType>(" << static_cast<unsigned>(from)
				<< "),static_cast<ValueType>(" << static_cast<unsigned>(to) << "),";
			WritePacked(output, from, "r" + std::to_string(input));
			output << ",converted)";
		}

		void At(std::ostream& output, SourceLocation source)
		{
			output << "{{" << source.function.asset << "ULL," << source.function.graph << "ULL},"
				<< source.node << "ULL," << source.pin << "ULL}";
		}

		void FaultAt(std::ostream& output, const char* fault, SourceLocation source)
		{
			output << "return {Fault::" << fault << ",0,";
			At(output, source);
			output << "};\n";
		}

		void WriteStringBytes(std::ostream& output, std::string_view text)
		{
			output << "std::string_view(\"";
			for (unsigned char byte : text)
			{
				if (byte >= 32 && byte <= 126 && byte != '"' && byte != '\\')
					output << static_cast<char>(byte);
				else
					output << '\\' << (byte >> 6) << ((byte >> 3) & 7) << (byte & 7);
			}
			output << "\"," << text.size() << ')';
		}

		void WriteStringLiteral(std::ostream& output, std::string_view text, char destination, std::size_t slot,
			SourceLocation source)
		{
			output << "  if (!host.strings.Intern(";
			WriteStringBytes(output, text);
			output << ',' << destination << slot << ")) ";
			FaultAt(output, "Runtime", source);
		}

		void Prototype(std::ostream& output, FunctionId id, const Signature& signature, bool declarations)
		{
			output << "RunResult " << Symbol(id) << "(NativeHost host";
			for (std::size_t i = 0; i < signature.parameters.size(); ++i)
				output << ',' << Typed(signature.parameters[i]) << " r" << i;
			output << ",std::size_t depth";
			if (declarations)
				output << " = 0";
			output << ",std::size_t live_slots";
			if (declarations)
				output << " = 0";
			output << ')';
		}

		void Step(std::ostream& output, const Instruction& step, const FunctionIR& fn, bool patch)
		{
			using Kind = Instruction::Kind;
			switch (step.kind)
			{
			case Kind::Constant:
				if (fn.registers[step.destination] == ValueType::String)
					WriteStringLiteral(output, step.text, 'r', step.destination, step.source);
				else
				{
					output << "  r" << step.destination << " = ";
					WriteLiteral(output, fn.registers[step.destination], step.constant);
					output << ";\n";
				}
				break;
			case Kind::LoadLocal:
				output << "  r" << step.destination << " = l" << step.a << ";\n";
				break;
			case Kind::StoreLocal:
				output << "  l" << step.destination << " = r" << step.a << ";\n";
				break;
			case Kind::Binary:
				if (IsBitwise(step.binary))
				{
					const auto type = fn.registers[step.a];
					output << "  { Scalar value;\n    if (!BitwiseArithmetic(static_cast<Binary>("
						<< static_cast<unsigned>(step.binary) << "),static_cast<ValueType>("
						<< static_cast<unsigned>(type) << "),";
					WritePacked(output, type, "r" + std::to_string(step.a));
					output << ',';
					WritePacked(output, fn.registers[step.b], "r" + std::to_string(step.b));
					output << ",value)) ";
					FaultAt(output, "Arithmetic", step.source);
					output << "    r" << step.destination << " = ";
					WriteFromScalar(output, type, "value");
					output << ";\n  }\n";
				}
				else if (IsPredicate(step.binary))
				{
					output << "  r" << step.destination << " = EvaluatePredicate(static_cast<Binary>("
						<< static_cast<unsigned>(step.binary) << "),r" << step.a << ",r" << step.b << ");\n";
				}
				else if (step.binary == Binary::Remainder)
				{
					output << "  if (!IntegerRemainder(r" << step.a << ",r" << step.b << ",r"
						<< step.destination << ")) ";
					FaultAt(output, "Arithmetic", step.source);
				}
				else if (step.binary == Binary::StringConcat)
				{
					output << "  if (!host.strings.Concat(r" << step.a << ",r" << step.b << ",r"
						<< step.destination << ")) ";
					FaultAt(output, "Runtime", step.source);
				}
				else
				{
					const auto type = fn.registers[step.a];
					const char* function = type == ValueType::F32 || type == ValueType::F64 ? "FloatArithmetic" :
						type == ValueType::I64 ? "Signed64Arithmetic" : type == ValueType::U64 ? "Unsigned64Arithmetic" :
						type == ValueType::U32 ? "UnsignedArithmetic" : "IntegerArithmetic";
					output << "  if (!" << function << "(static_cast<Binary>(" << static_cast<unsigned>(step.binary)
						<< "),r" << step.a << ",r" << step.b << ",r" << step.destination << ")) ";
					FaultAt(output, "Arithmetic", step.source);
				}
				break;
			case Kind::BoolNot:
				output << "  r" << step.destination << " = !r" << step.a << ";\n";
				break;
			case Kind::StringByteLength:
				output << "  if (!host.strings.ByteLength(r" << step.a << ",r" << step.destination << ")) ";
				FaultAt(output, "Runtime", step.source);
				break;
			case Kind::MakeStruct:
			{
				const auto type = fn.registers[step.destination];
				const auto& fields = fn.struct_layouts.at(type);
				output << "  { const std::array<StructField," << fields.size() << "> fields{{\n";
				for (std::size_t i = 0; i < fields.size(); ++i)
				{
					const auto& field = fields[i];
					output << "    {" << field.id << "ULL,";
					WriteType(output, field.type);
					output << ',';
					WritePacked(output, field.type, "r" + std::to_string(step.arguments[i]));
					output << "},\n";
				}
				output << "  }};\n    if (!host.structs.Create(";
				WriteType(output, type);
				output << ",fields,r" << step.destination << ")) ";
				FaultAt(output, "Runtime", step.source);
				output << "  }\n";
				break;
			}
			case Kind::GetStructField:
			{
				const auto type = fn.registers[step.destination];
				output << "  { Scalar value;\n    if (!host.structs.Get(";
				WriteType(output, fn.registers[step.a]);
				output << ",r" << step.a << ',' << step.field << "ULL,";
				WriteType(output, type);
				output << ",value)) ";
				FaultAt(output, "Runtime", step.source);
				output << "    r" << step.destination << " = ";
				WriteFromScalar(output, type, "value");
				output << ";\n  }\n";
				break;
			}
			case Kind::WithStructField:
			{
				const auto type = fn.registers[step.b];
				output << "  if (!host.structs.With(";
				WriteType(output, fn.registers[step.a]);
				output << ",r" << step.a << ",{" << step.field << "ULL,";
				WriteType(output, type);
				output << ',';
				WritePacked(output, type, "r" + std::to_string(step.b));
				output << "},r" << step.destination << ")) ";
				FaultAt(output, "Runtime", step.source);
				break;
			}
			case Kind::Negate:
			{
				const auto type = fn.registers[step.a];
				output << "  { Scalar value;\n    if (!Negate(static_cast<ValueType>("
					<< static_cast<unsigned>(type) << "),";
				WritePacked(output, type, "r" + std::to_string(step.a));
				output << ",value)) ";
				FaultAt(output, "Arithmetic", step.source);
				output << "    r" << step.destination << " = ";
				WriteFromScalar(output, type, "value");
				output << ";\n  }\n";
				break;
			}
			case Kind::BitNot:
			{
				const auto type = fn.registers[step.a];
				output << "  { const Scalar value = BitNot(static_cast<ValueType>(" << static_cast<unsigned>(type) << "),";
				WritePacked(output, type, "r" + std::to_string(step.a));
				output << ");\n    r" << step.destination << " = ";
				WriteFromScalar(output, type, "value");
				output << ";\n  }\n";
				break;
			}
			case Kind::Widen:
				output << "  r" << step.destination << " = static_cast<" << Typed(fn.registers[step.destination])
					<< ">(r" << step.a << ");\n";
				break;
			case Kind::Convert:
				output << "  { Scalar converted;\n    if (!";
				WriteConversion(output, fn.registers[step.a], fn.registers[step.destination], step.a);
				output << ") ";
				FaultAt(output, "Arithmetic", step.source);
				output << "    r" << step.destination << " = ";
				WriteFromScalar(output, fn.registers[step.destination], "converted");
				output << ";\n  }\n";
				break;
			case Kind::Call:
				if (patch)
				{
					output << "  { const std::array<Scalar," << step.arguments.size() << "> args{";
					for (Slot arg : step.arguments)
					{
						WritePacked(output, fn.registers[arg], "r" + std::to_string(arg));
						output << ',';
					}
					output << "};\n    auto result = host.script(host.context,{" << step.callee.asset << "ULL,"
						<< step.callee.graph << "ULL},args.data(),args.size(),";
					At(output, step.source);
					output << ");\n";
				}
				else
				{
					output << "  { auto result = " << Symbol(step.callee) << "(host";
					for (Slot arg : step.arguments)
						output << ",r" << arg;
					output << ",depth+1,live_slots+" << (fn.registers.size() + fn.locals.size()) << ");\n";
				}
				output << "    if (result.fault != Fault::None) return result;\n";
				if (step.destination != NoSlot)
				{
					const auto type = fn.locals[step.destination].type;
					if (patch && IsEnumType(type))
					{
						output << "    if (!IsCase_" << EnumTypeId(type) << "(DecodeU64(result.value))) ";
						FaultAt(output, "Runtime", step.source);
					}
					if (patch && IsStructType(type))
					{
						CheckStruct(output, type, "result.value");
						FaultAt(output, "Runtime", step.source);
					}
					if (patch && IsObjectType(type))
					{
						output << "    if (!ValidValue(";
						WriteType(output, type);
						output << ",result.value,host.strings,host.objects,host.strong_objects)) ";
						FaultAt(output, "Runtime", step.source);
					}
					output << "    l" << step.destination << " = ";
					WriteFromScalar(output, type, "result.value");
					output << ";\n";
				}
				output << "  }\n";
				break;
			case Kind::Native:
				for (Slot arg : step.arguments)
				{
					const auto type = fn.registers[arg];
					if (IsEnumType(type))
						output << "  if (!IsCase_" << EnumTypeId(type) << "(static_cast<std::uint64_t>(r" << arg << "))) ";
					else if (IsStructType(type))
						CheckStruct(output, type, "r" + std::to_string(arg));
					else
					{
						output << "  if (!ValidValue(static_cast<ValueType>(" << static_cast<unsigned>(type) << "),";
						WritePacked(output, type, "r" + std::to_string(arg));
						output << ",host.strings,host.objects,host.strong_objects)) ";
					}
					FaultAt(output, "Native", step.source);
				}
				output << "  { Scalar value = 0;\n    const std::array<Scalar," << step.arguments.size() << "> args{";
				for (Slot arg : step.arguments)
				{
					WritePacked(output, fn.registers[arg], "r" + std::to_string(arg));
					output << ',';
				}
				output << "};\n    if (";
				if (patch)
					output << "!host.native(host.context,{" << step.binding.type << "ULL," << step.binding.member
						<< "ULL},args.data(),args.size(),&value)) ";
				else
					output << "!host.call || !host.call(host.context,{" << step.binding.type << "ULL,"
						<< step.binding.member << "ULL},args,value)) ";
				FaultAt(output, "Native", step.source);
				if (step.destination != NoSlot)
				{
					const auto type = fn.locals[step.destination].type;
					if (IsEnumType(type))
						output << "    if (!IsCase_" << EnumTypeId(type) << "(DecodeU64(value))) ";
					else if (IsStructType(type))
						CheckStruct(output, type, "value");
					else
						output << "    if (!ValidValue(static_cast<ValueType>("
							<< static_cast<unsigned>(type) << "),value,host.strings,host.objects,host.strong_objects)) ";
					FaultAt(output, "Native", step.source);
					output << "    l" << step.destination << " = ";
					WriteFromScalar(output, fn.locals[step.destination].type, "value");
					output << ";\n";
				}
				output << "  }\n";
				break;
			}
		}

		void BeginPatchOperation(std::ostream& output, SourceLocation source)
		{
			output << "  { const DebugOperationScope operation(host.operations,";
			At(output, source);
			output << ");\n";
		}

		void Body(std::ostream& output, FunctionId id, const FunctionIR& fn, bool patch)
		{
			if (patch)
			{
				output << "static RunResult " << Symbol(id)
					<< "(PatchHost host,const Scalar* arguments,std::size_t count) noexcept\n{\n"
					<< "  if (count != " << fn.signature.parameters.size() << ") ";
				FaultAt(output, "InvalidArguments", fn.blocks.front().end.source);
				for (std::size_t i = 0; i < fn.signature.parameters.size(); ++i)
				{
					output << "  " << Typed(fn.signature.parameters[i]) << " r" << i << " = ";
					WriteFromScalar(output, fn.signature.parameters[i], "arguments[" + std::to_string(i) + "]");
					output << ";\n";
				}
			}
			else
			{
				Prototype(output, id, fn.signature, false);
				output << "\n{\n  if (depth >= 256 || live_slots > " <<
					(128 * 1024 - fn.registers.size() - fn.locals.size()) << ") ";
				FaultAt(output, "StackLimit", fn.blocks.front().end.source);
			}
			output << "  SourceLocation current_source = ";
			At(output, {id, 0, 0});
			output << ";\n  try {\n";
			for (std::size_t i = 0; i < fn.signature.parameters.size(); ++i)
			{
				const auto type = fn.signature.parameters[i];
				if (IsEnumType(type))
					output << "  if (!IsCase_" << EnumTypeId(type) << "(static_cast<std::uint64_t>(r" << i << "))) ";
				else if (type == ValueType::String)
					output << "  if (!ValidValue(ValueType::String,r" << i << ",host.strings)) ";
				else if (IsObjectType(type))
				{
					output << "  if (!ValidValue(";
					WriteType(output, type);
					output << ",r" << i << ",host.strings,host.objects,host.strong_objects)) ";
				}
				else if (IsStructType(type))
					CheckStruct(output, type, "r" + std::to_string(i));
				else
					continue;
				FaultAt(output, "InvalidArguments", fn.blocks.front().end.source);
			}
			for (std::size_t i = fn.signature.parameters.size(); i < fn.registers.size(); ++i)
				output << "  " << Typed(fn.registers[i]) << " r" << i << "{};\n";
			for (std::size_t i = 0; i < fn.locals.size(); ++i)
			{
				const auto& local = fn.locals[i];
				output << "  " << Typed(local.type) << " l" << i;
				if (local.type == ValueType::String)
				{
					output << "{};\n";
					WriteStringLiteral(output, local.text, 'l', i, fn.blocks.front().end.source);
				}
				else if (IsStructType(local.type))
				{
					output << "{};\n  if (!host.structs.Default(";
					WriteType(output, local.type);
					output << ",FindLayout,l" << i << ")) ";
					FaultAt(output, "Runtime", fn.blocks.front().end.source);
				}
				else
				{
					output << " = ";
					WriteLiteral(output, local.type, local.initial);
					output << ";\n";
				}
			}
			output << "  goto b0;\n";
			for (std::size_t i = 0; i < fn.blocks.size(); ++i)
			{
				const auto& block = fn.blocks[i];
				output << 'b' << i << ":\n";
				for (const auto& step : block.instructions)
				{
					output << "  current_source = ";
					At(output, step.source);
					output << ";\n";
					if (patch)
						BeginPatchOperation(output, step.source);
					Step(output, step, fn, patch);
					if (patch)
						output << "  }\n";
				}
				const auto& end = block.end;
				output << "  current_source = ";
				At(output, end.source);
				output << ";\n";
				if (patch)
					BeginPatchOperation(output, end.source);
				switch (end.kind)
				{
				case Terminator::Kind::Jump:
					output << "  goto b" << end.first << ";\n";
					break;
				case Terminator::Kind::Branch:
					output << "  if (r" << end.value << ") goto b" << end.first << ";\n"
						<< "  goto b" << end.second << ";\n";
					break;
				case Terminator::Kind::TryConvert:
				{
					const auto destination = fn.locals[end.destination_local].type;
					output << "  { Scalar converted;\n    if (!";
					WriteConversion(output, fn.registers[end.value], destination, end.value);
					output << ") goto b" << end.second << ";\n    l" << end.destination_local << " = ";
					WriteFromScalar(output, destination, "converted");
					output << ";\n    goto b" << end.first << ";\n  }\n";
					break;
				}
				case Terminator::Kind::TryNative:
				{
					for (Slot argument : end.arguments)
					{
						const auto type = fn.registers[argument];
						if (IsEnumType(type))
							output << "  if (!IsCase_" << EnumTypeId(type) << "(static_cast<std::uint64_t>(r" << argument << "))) goto b"
								<< end.second << ";\n";
						else if (IsStructType(type))
						{
							output << "  if (!IsStruct(host.structs,host.strings,host.objects,host.strong_objects,";
							WriteType(output, type);
							output << ",r" << argument << ")) goto b" << end.second << ";\n";
						}
						else
						{
							output << "  if (!ValidValue(static_cast<ValueType>(" << static_cast<unsigned>(type) << "),";
							WritePacked(output, type, "r" + std::to_string(argument));
							output << ",host.strings,host.objects,host.strong_objects)) goto b" << end.second << ";\n";
						}
					}
					output << "  { Scalar value = 0; const std::array<Scalar," << end.arguments.size() << "> args{";
					for (Slot argument : end.arguments)
					{
						WritePacked(output, fn.registers[argument], "r" + std::to_string(argument));
						output << ',';
					}
					output << "}; bool success = ";
					if (patch)
						output << "host.native(host.context,{" << end.binding.type << "ULL," << end.binding.member
							<< "ULL},args.data(),args.size(),&value)";
					else
						output << "host.call && host.call(host.context,{" << end.binding.type << "ULL,"
							<< end.binding.member << "ULL},args,value)";
					output << "; if (!success) goto b" << end.second << ";\n";
					if (end.destination_local != NoSlot)
					{
						const auto type = fn.locals[end.destination_local].type;
						if (IsEnumType(type))
							output << "    if (!IsCase_" << EnumTypeId(type) << "(DecodeU64(value))) goto b" << end.second << ";\n";
						else if (IsStructType(type))
						{
							output << "    if (!IsStruct(host.structs,host.strings,host.objects,host.strong_objects,";
							WriteType(output, type);
							output << ",value)) goto b" << end.second << ";\n";
						}
						else
						{
							output << "    if (!ValidValue(static_cast<ValueType>(" << static_cast<unsigned>(type)
								<< "),value,host.strings,host.objects,host.strong_objects)) goto b" << end.second << ";\n";
						}
						output << "    l" << end.destination_local << " = ";
						WriteFromScalar(output, type, "value");
						output << ";\n";
					}
					output << "    goto b" << end.first << "; }\n";
					break;
				}
				case Terminator::Kind::TryCall:
				{
					output << "  { const std::array<Scalar," << end.arguments.size() << "> args{";
					for (Slot argument : end.arguments)
					{
						WritePacked(output, fn.registers[argument], "r" + std::to_string(argument));
						output << ',';
					}
					output << "}; auto result = ";
					if (patch)
					{
						output << "host.script(host.context,{" << end.callee.asset << "ULL," << end.callee.graph
							<< "ULL},args.data(),args.size(),";
						At(output, end.source);
						output << ")";
					}
					else
					{
						output << Symbol(end.callee) << "(host";
						for (Slot argument : end.arguments)
							output << ",r" << argument;
						output << ",depth+1,live_slots+" << (fn.registers.size() + fn.locals.size()) << ')';
					}
					output << "; if (result.fault != Fault::None) goto b" << end.second << ";\n";
					if (end.destination_local != NoSlot)
					{
						const auto type = fn.locals[end.destination_local].type;
						if (IsEnumType(type))
							output << "    if (!IsCase_" << EnumTypeId(type) << "(DecodeU64(result.value))) goto b" << end.second << ";\n";
						else if (IsStructType(type))
						{
							output << "    if (!IsStruct(host.structs,host.strings,host.objects,host.strong_objects,";
							WriteType(output, type);
							output << ",result.value)) goto b" << end.second << ";\n";
						}
						else if (IsObjectType(type))
						{
							output << "    if (!ValidValue(";
							WriteType(output, type);
							output << ",result.value,host.strings,host.objects,host.strong_objects)) goto b"
								<< end.second << ";\n";
						}
						output << "    l" << end.destination_local << " = ";
						WriteFromScalar(output, type, "result.value");
						output << ";\n";
					}
					output << "    goto b" << end.first << "; }\n";
					break;
				}
				case Terminator::Kind::Return:
					if (end.value != NoSlot && IsObjectType(fn.registers[end.value]))
					{
						output << "  if (!ValidValue(";
						WriteType(output, fn.registers[end.value]);
						output << ',';
						WritePacked(output, fn.registers[end.value], "r" + std::to_string(end.value));
						output << ",host.strings,host.objects,host.strong_objects)) ";
						FaultAt(output, "Runtime", end.source);
					}
					output << "  return {Fault::None,";
					if (end.value == NoSlot)
						output << '0';
					else
						WritePacked(output, fn.registers[end.value], "r" + std::to_string(end.value));
					output << ',';
					At(output, end.source);
					output << "};\n";
					break;
				}
				if (patch)
					output << "  }\n";
			}
			output << "  } catch (...) { return {Fault::Runtime,0,current_source}; }\n}\n";
		}
		void Lifecycle(std::ostream& output, const ProgramIR& program, bool declarations)
		{
			output << "LifecycleBackend ActorLifecycle() noexcept";
			if (declarations)
			{
				output << ";\n";
				return;
			}

			output << " { return { nullptr,\n"
				<< "  [](void*, FunctionId id) noexcept {\n";
			for (const auto& [id, fn] : program.functions)
				if (fn.kind == GraphKind::Event)
					output << "    if (id == FunctionId{" << id.asset << "ULL," << id.graph << "ULL}) return true;\n";
			output << "    return false;\n"
				<< "  },\n  [](void*, FunctionId id, NativeHost host) noexcept -> RunResult {\n";
			for (const auto& [id, fn] : program.functions)
				if (fn.kind == GraphKind::Event)
					output << "    if (id == FunctionId{" << id.asset << "ULL," << id.graph << "ULL}) return "
						<< Symbol(id) << "(host,0,0);\n";
			output << "    return {Fault::InvalidEntry,0,{id,0,0}};\n  },\n"
				<< "  [](void*, Id asset, VariableInitializer defaults) noexcept {\n";
			for (const auto& [asset_id, variables] : program.class_variables)
			{
				output << "    if (asset == " << asset_id << "ULL) return ";
				if (variables.empty())
				{
					output << "true;\n";
					continue;
				}
				for (std::size_t i = 0; i < variables.size(); ++i)
				{
					const auto& variable = variables[i];
					if (i != 0)
						output << "\n      && ";
					if (IsStructType(variable.type))
					{
						output << "defaults.initialize_struct && defaults.initialize_struct(defaults.context,"
							<< variable.member << "ULL," << StructTypeId(variable.type)
							<< "ULL,{nullptr,[](const void*, ValueType type) noexcept { return FindLayout(type); },"
							<< "[](const void*, ValueType type, Id value) noexcept { return IsStructEnumCase(type,value); }})";
						continue;
					}
					if (IsEnumType(variable.type))
					{
						output << "defaults.initialize_enum && defaults.initialize_enum(defaults.context,"
							<< variable.member << "ULL," << EnumTypeId(variable.type) << "ULL,"
							<< DecodeU64(variable.initial) << "ULL,std::array<Id," << variable.cases.size() << ">{";
						for (const auto id : variable.cases)
							output << id << "ULL,";
						output << "})";
						continue;
					}
					if (variable.type == ValueType::String)
					{
						output << "defaults.initialize_string && defaults.initialize_string(defaults.context,"
							<< variable.member << "ULL,";
						WriteStringBytes(output, variable.text);
						output << ')';
						continue;
					}
					output << "defaults.initialize && defaults.initialize(defaults.context," << variable.member << "ULL,"
						<< "static_cast<ValueType>(" << static_cast<unsigned>(variable.type) << "),"
						<< "std::bit_cast<Scalar>(std::uint64_t{" << std::bit_cast<std::uint64_t>(variable.initial) << "ULL}))";
				}
				output << ";\n";
			}
			output << "    return true;\n  },\n"
				<< "  [](void*, Id asset, Id binding_type) noexcept {\n";
			for (const auto& [derived, bases] : program.class_bases)
			{
				if (bases.empty())
					continue;
				output << "    if (asset == " << derived << "ULL) {\n";
				for (const auto base : bases)
					output << "      if (binding_type == ScriptVariableBindingTypeId(" << base << "ULL)) return true;\n";
				output << "    }\n";
			}
			output << "    return false;\n  },\n"
				<< "  [](void*, Id asset) noexcept -> std::uint64_t {\n";
			for (const auto& [asset, native_type] : program.class_native_types)
				if (native_type != 0)
					output << "    if (asset == " << asset << "ULL) return " << native_type << "ULL;\n";
			output << "    return 0;\n  }\n}; }\n";
		}

	}

	void WriteCpp(std::ostream& output, const ProgramIR& program, bool declarations)
	{
		if (declarations)
			output << "#pragma once\n";
		output << "#include \"Execution.h\"\n";
		if (!declarations)
			output << "#include <array>\n";
		output << "namespace bitforge::scripting::generated {\n";
		WriteEnums(output, program);
		if (!declarations)
			WriteStructs(output, program);
		for (const auto& [id, fn] : program.functions)
		{
			Prototype(output, id, fn.signature, declarations);
			output << ";\n";
		}
		if (!declarations)
			for (const auto& [id, fn] : program.functions)
				Body(output, id, fn, false);
		Lifecycle(output, program, declarations);
		output << "}\n";
	}
	void WritePatchCpp(std::ostream& output, const ProgramIR& program, const std::set<FunctionId>& functions)
	{
		output << "#include \"PatchABI.h\"\n#include <array>\n"
			<< "using namespace bitforge::scripting;\n";
		WriteEnums(output, program, &functions);
		WriteStructs(output, program, &functions);
		for (const auto id : functions)
			Body(output, id, program.functions.at(id), true);
		output << "static constexpr std::array<PatchFunction," << functions.size() << "> entries{{\n";
		for (const auto id : functions)
			output << "  {{" << id.asset << "ULL," << id.graph << "ULL}," << Symbol(id) << "},\n";
		output << "}};\n"
			<< "extern \"C\" const unsigned long long bitforge_patch_generation;\n"
			<< "extern \"C\" __attribute__((visibility(\"default\"))) const PatchManifest* "
			<< "bitforge_script_patch_v9() noexcept {\n"
			<< "  static const PatchManifest manifest{PatchABI,bitforge_patch_generation,entries.size(),entries.data()};\n"
			<< "  return &manifest;\n}\n";
	}

}
