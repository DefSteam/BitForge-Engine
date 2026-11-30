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

		const char* Typed(ValueType type)
		{
			return type == ValueType::Bool ? "bool" : "Scalar";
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

		void Step(std::ostream& output, const Instruction& step, const FunctionIR& fn)
		{
			using Kind = Instruction::Kind;
			switch (step.kind)
			{
			case Kind::Constant:
				output << "  r" << step.destination << " = " << step.constant << ";\n";
				break;
			case Kind::LoadLocal:
				output << "  r" << step.destination << " = l" << step.a << ";\n";
				break;
			case Kind::StoreLocal:
				output << "  l" << step.destination << " = r" << step.a << ";\n";
				break;
			case Kind::Binary:
				if (step.binary == Binary::Equal || step.binary == Binary::Less)
				{
					output << "  r" << step.destination << " = r" << step.a
						<< (step.binary == Binary::Equal ? " == " : " < ") << 'r' << step.b << ";\n";
				}
				else
				{
					output << "  if (!IntegerArithmetic(static_cast<Binary>(" << static_cast<unsigned>(step.binary)
						<< "),r" << step.a << ",r" << step.b << ",r" << step.destination << ")) ";
					FaultAt(output, "Arithmetic", step.source);
				}
				break;
			case Kind::Call:
				output << "  { auto result = " << Symbol(step.callee) << "(host";
				for (Slot arg : step.arguments)
					output << ",r" << arg;
				output << ",depth+1,live_slots+" << (fn.registers.size() + fn.locals.size())
					<< ");\n    if (result.fault != Fault::None) return result;\n";
				if (step.destination != NoSlot)
					output << "    l" << step.destination << " = result.value;\n";
				output << "  }\n";
				break;
			case Kind::Native:
				output << "  { Scalar value = 0;\n    const std::array<Scalar," << step.arguments.size() << "> args{";
				for (Slot arg : step.arguments)
					output << 'r' << arg << ',';
				output << "};\n    if (!host.call || !host.call(host.context,{"
					<< step.binding.type << "ULL," << step.binding.member << "ULL},args,value)) ";
				FaultAt(output, "Native", step.source);
				if (step.destination != NoSlot)
				{
					if (fn.locals[step.destination].type == ValueType::Bool)
					{
						output << "    if (value != 0 && value != 1) ";
						FaultAt(output, "Native", step.source);
					}
					output << "    l" << step.destination << " = value;\n";
				}
				output << "  }\n";
				break;
			}
		}

		void Body(std::ostream& output, FunctionId id, const FunctionIR& fn)
		{
			Prototype(output, id, fn.signature, false);
			output << "\n{\n  if (depth >= 256 || live_slots > " <<
				(128 * 1024 - fn.registers.size() - fn.locals.size()) << ") ";
			FaultAt(output, "StackLimit", fn.blocks.front().end.source);
			for (std::size_t i = fn.signature.parameters.size(); i < fn.registers.size(); ++i)
				output << "  " << Typed(fn.registers[i]) << " r" << i << "{};\n";
			for (std::size_t i = 0; i < fn.locals.size(); ++i)
				output << "  " << Typed(fn.locals[i].type) << " l" << i << " = " << fn.locals[i].initial << ";\n";
			output << "  goto b0;\n";
			for (std::size_t i = 0; i < fn.blocks.size(); ++i)
			{
				const auto& block = fn.blocks[i];
				output << 'b' << i << ":\n";
				for (const auto& step : block.instructions)
					Step(output, step, fn);
				const auto& end = block.end;
				switch (end.kind)
				{
				case Terminator::Kind::Jump:
					output << "  goto b" << end.first << ";\n";
					break;
				case Terminator::Kind::Branch:
					output << "  if (r" << end.value << ") goto b" << end.first << ";\n"
						<< "  goto b" << end.second << ";\n";
					break;
				case Terminator::Kind::Return:
					output << "  return {Fault::None,";
					if (end.value == NoSlot)
						output << '0';
					else
						output << 'r' << end.value;
					output << ',';
					At(output, end.source);
					output << "};\n";
					break;
				}
			}
			output << "}\n";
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
		for (const auto& [id, fn] : program.functions)
		{
			Prototype(output, id, fn.signature, declarations);
			output << ";\n";
		}
		if (!declarations)
			for (const auto& [id, fn] : program.functions)
				Body(output, id, fn);
		output << "}\n";
	}
}
