#pragma once

#include "Compiler.h"
#include "DebugOperation.h"

namespace bitforge::scripting
{
	enum class Opcode : std::uint8_t
	{
		I32Constant, BoolConstant, LoadLocal, StoreLocal,
		I32Add, I32Subtract, I32Multiply, I32Divide, I32Equal, I32Less,
		Call, Native, Jump, Branch, Return,
		F32Constant, F32Add, F32Subtract, F32Multiply, F32Divide, F32Equal, F32Less
	};

	struct BytecodeOp
	{
		Opcode opcode;
		Slot x = NoSlot;
		Slot y = NoSlot;
		Slot z = NoSlot;
		Scalar immediate = 0;
		FunctionId callee;
		BindingId binding;
		std::vector<Slot> arguments;
	};

	struct BytecodeFunction
	{
		Signature signature;
		std::vector<ValueType> registers;
		std::vector<LocalSlot> locals;
		std::vector<Slot> blocks;
		std::vector<BytecodeOp> code;
		std::vector<SourceLocation> source;
	};

	using Bytecode = std::map<FunctionId, BytecodeFunction>;

	Bytecode Encode(const ProgramIR& program);

	class VerifiedBytecode
	{
	public:
		static std::optional<VerifiedBytecode> Verify(Bytecode program, const BindingSignatures& bindings,
			CompileError& error);
		const Bytecode& Functions() const { return program; }

	private:
		explicit VerifiedBytecode(Bytecode program) : program(std::move(program)) {}
		Bytecode program;
	};

	struct Limits
	{
		std::size_t instructions = 1000000;
		std::size_t frames = 256;
		std::size_t live_slots = 1024 * 1024;
	};

	// Debug routing is internal to a captured play-session snapshot.
	struct ScriptDispatch
	{
		void* context = nullptr;
		RunResult (*call)(void*, FunctionId, const Scalar*, std::size_t, SourceLocation) noexcept = nullptr;
		DebugOperationHooks operations;
	};

	RunResult Execute(const VerifiedBytecode& program, FunctionId entry, std::span<const Scalar> arguments = {},
		NativeHost host = {}, Limits limits = {}, ScriptDispatch dispatch = {});
}
