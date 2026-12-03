#pragma once

#include "GraphSource.h"
#include "ClassInheritance.h"
#include "Execution.h"

#include <iosfwd>
#include <map>
#include <optional>
#include <span>
#include <vector>

namespace bitforge::scripting
{
	// Shared scalar syntax for authored values and Debug conditions.
	std::optional<ValueType> ParseScalarType(std::string_view name);
	std::optional<ValueType> ParsePinType(std::string_view name);
	bool ParseScalarLiteral(ValueType type, std::string_view text, Scalar& value);
	bool ValidPinLiteral(ValueType type, std::string_view text);
	std::string TypeName(ValueType type);
	bool CanConnectPinTypes(std::string_view from, std::string_view to);

	struct StructFieldDeclaration
	{
		Id id;
		std::string_view name;
		ValueType type;
	};
	std::optional<StructFieldDeclaration> ParseStructField(std::string_view id, std::string_view spec);

	struct CompileError
	{
		SourceLocation location;
		std::string message;
	};

	struct Signature
	{
		std::vector<ValueType> parameters;
		ValueType result = ValueType::Void;
		bool operator==(const Signature&) const = default;
	};

	// Signatures come from the host registration snapshot. The VM's adapter
	// must match this snapshot before calls can reach engine code.
	using BindingSignatures = std::map<BindingId, Signature>;

	struct Instruction
	{
		enum class Kind
		{
			Constant, LoadLocal, StoreLocal, Binary, Call, Native, Convert, Widen, BitNot, BoolNot, Negate, StringByteLength, MakeStruct, GetStructField, WithStructField
		} kind;
		SourceLocation source;
		Slot destination = NoSlot;
		Slot a = NoSlot;
		Slot b = NoSlot;
		Scalar constant = 0;
		Binary binary = Binary::Add;
		FunctionId callee;
		BindingId binding;
		std::vector<Slot> arguments;
		std::string text{};
		Id field = 0;
		bool operator==(const Instruction&) const = default;
	};

	struct Terminator
	{
		enum class Kind { Jump, Branch, Return, TryConvert, TryNative, TryCall } kind;
		SourceLocation source;
		Slot value = NoSlot;
		Slot first = NoSlot;
		Slot second = NoSlot;
		Slot destination_local = NoSlot;
		BindingId binding;
		FunctionId callee;
		std::vector<Slot> arguments;
		bool operator==(const Terminator&) const = default;
	};

	struct BasicBlock
	{
		std::vector<Instruction> instructions;
		Terminator end{};
		bool operator==(const BasicBlock&) const = default;
	};

	struct LocalSlot
	{
		ValueType type;
		Scalar initial;
		std::string text{};
		bool operator==(const LocalSlot&) const = default;
	};

	using EnumCases = std::map<ValueType, std::vector<Id>>;
	using StructLayouts = std::map<ValueType, std::vector<StructField>>;
	bool ValidStructLayouts(const StructLayouts& layouts);
	inline std::span<const StructField> FindStructLayout(const StructLayouts& layouts, ValueType type) noexcept
	{
		const auto found = layouts.find(type);
		return found == layouts.end() ? std::span<const StructField>{} : std::span<const StructField>(found->second);
	}

	struct FunctionIR
	{
		GraphKind kind = GraphKind::Function;
		Signature signature;
		std::vector<ValueType> registers;
		std::vector<LocalSlot> locals;
		std::vector<BasicBlock> blocks; // block 0 is entry
		EnumCases enum_cases;
		StructLayouts struct_layouts;
		bool operator==(const FunctionIR&) const = default;
	};

	struct ScriptVariableDefinition
	{
		Id member = 0;
		ValueType type = ValueType::Void;
		Scalar initial = 0;
		std::string text{};
		std::vector<Id> cases{};
		StructLayouts struct_layouts{};
		EnumCases struct_cases{};
		bool operator==(const ScriptVariableDefinition&) const = default;
	};
	using ScriptVariableDefinitions = std::map<Id, std::vector<ScriptVariableDefinition>>;

	struct ProgramIR
	{
		std::map<FunctionId, FunctionIR> functions;
		// Defaults belong to the compiled class shape and are shared by VM and
		// native lifecycle initialization.
		ScriptVariableDefinitions class_variables;
		// Nearest base first. Used only to validate inherited actor field bindings;
		// function dispatch itself remains explicit by stable graph ID.
		ClassBaseAssets class_bases;
		// Effective registered native receiver type for each class asset, or zero.
		ClassNativeTypes class_native_types;
		StructLayouts struct_layouts;
	};

	// Source models can also come from unsaved editor transactions. Validation
	// therefore checks referenced pins and types independently of the reader.
	bool Compile(std::span<const Source* const> assets, const BindingSignatures& bindings,
		ProgramIR& output, CompileError& error);
	// Read a function's typed interface without resolving its body or calls.
	bool DescribeFunction(const Source& asset, Id graph, Signature& signature, CompileError& error);
	inline constexpr char MacroPortKey[] = "macro_port";
	inline constexpr std::string_view MacroConstraintPrefix = "constraint.";
	bool IsMacroTypeParameter(std::string_view type);
	bool IsMacroTypeConstraint(std::string_view constraint);
	// The returned ports have caller-facing directions and are keyed by the
	// stable IDs of the pins on the macro boundary.
	bool DescribeMacro(const Source& asset, Id graph, std::map<Id, Pin>& ports, CompileError& error);
	void WriteIR(std::ostream& output, const ProgramIR& program);
}
