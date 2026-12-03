#pragma once

#include "Compiler.h"
#include "DebugOperation.h"

#include <atomic>
#include <memory>

namespace bitforge::scripting
{
	enum class Opcode : std::uint8_t
	{
		I32Constant, BoolConstant, LoadLocal, StoreLocal,
		I32Add, I32Subtract, I32Multiply, I32Divide,
		Call, Native, Jump, Branch, Return,
		F32Constant, F32Add, F32Subtract, F32Multiply, F32Divide,
		U32Constant, U32Add, U32Subtract, U32Multiply, U32Divide,
		Convert,
		F64Constant, F64Add, F64Subtract, F64Multiply, F64Divide,
		I64Constant, I64Add, I64Subtract, I64Multiply, I64Divide,
		U64Constant, U64Add, U64Subtract, U64Multiply, U64Divide,
		Widen, TryConvert, Bitwise, BitNot, Predicate, BoolNot, Remainder, Negate, StringConstant, StringConcat, StringByteLength,
		EnumConstant, MakeStruct, GetStructField, WithStructField, ObjectConstant, TryNative, TryCall
	};

	struct BytecodeOp
	{
		Opcode opcode;
		Slot x = NoSlot;
		Slot y = NoSlot;
		Slot z = NoSlot;
		Scalar immediate = 0;
		Slot destination_local = NoSlot;
		Binary binary = Binary::Add;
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
		std::vector<std::string> strings;
		EnumCases enum_cases;
		StructLayouts struct_layouts;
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
		const std::atomic_bool* cancellation = nullptr;
	};

	// Debug routing is internal to a captured play-session snapshot.
	struct ScriptDispatch
	{
		void* context = nullptr;
		RunResult (*call)(void*, FunctionId, const Scalar*, std::size_t, SourceLocation) noexcept = nullptr;
		DebugOperationHooks operations;
	};

	// Views expose read-only parameters and locals. They expire at the
	// next resume or destruction. Probes may inspect the current frame.
	struct BytecodeFrameView
	{
		SourceLocation location;
		SourceLocation called_from;
		Slot instruction;
		std::size_t depth;
		std::span<const ValueType> parameter_types;
		std::span<const Scalar> parameters;
		std::span<const LocalSlot> local_slots;
		std::span<const Scalar> locals;
	};

	struct BytecodeBreakpoint
	{
		void* context = nullptr;
		bool (*pause_before)(void*, const BytecodeFrameView&) noexcept = nullptr;
	};

	enum class BytecodeRunState { Complete, Paused, SliceEnded };
	struct BytecodeRun
	{
		BytecodeRunState state;
		RunResult result; // Only meaningful when complete.
		std::size_t operations = 0;
		std::size_t fault_callers_written = 0;
	};

	struct BytecodeFrameHooks
	{
		void* context = nullptr;
		void (*pushed)(void*, FunctionId) noexcept = nullptr;
		void (*returned)(void*) noexcept = nullptr;
	};

	struct BytecodeObservation
	{
		DebugOperationHooks operations;
		std::span<SourceLocation> fault_callers;
		BytecodeFrameHooks frames;
	};

	// The continuation retains verified code and VM frames and borrows its
	// string and struct domains until destruction. Bindings borrow the host during Resume. Nested
	// script calls remain in the VM. Engine bindings finish synchronously.
	// The owner must serialize access. Probes and bindings cannot resume or
	// destroy this same continuation while a resume is in progress.
	class BytecodeExecution
	{
	public:
		BytecodeExecution(std::shared_ptr<const VerifiedBytecode> program, FunctionId entry,
			std::span<const Scalar> arguments = {}, Limits limits = {}, StringAccess strings = {}, StructAccess structs = {},
			ObjectAccess objects = {}, StrongObjectAccess strong_objects = {});
		~BytecodeExecution();
		BytecodeExecution(const BytecodeExecution&) = delete;
		BytecodeExecution& operator=(const BytecodeExecution&) = delete;

		// A breakpoint is checked before its operation. On resume, that exact
		// operation runs once without checking the breakpoint again.
		// On a newly completed fault, writes the nearest caller locations that
		// fit the optional buffer, outermost first. The buffer is never retained.
		// Frame hooks report new child frames and successful returns. Use Inspect
		// for frames already present before entry, and the result for fault unwind.
		BytecodeRun Resume(NativeHost host = {}, std::size_t operations = SIZE_MAX,
			BytecodeBreakpoint breakpoint = {}, BytecodeObservation observation = {});
		std::size_t FrameCount() const noexcept;
		std::optional<BytecodeFrameView> Inspect(std::size_t from_top = 0) const noexcept;

	private:
		struct State;
		std::unique_ptr<State> state;
	};

	RunResult Execute(const VerifiedBytecode& program, FunctionId entry, std::span<const Scalar> arguments = {},
		NativeHost host = {}, Limits limits = {}, ScriptDispatch dispatch = {});
}
