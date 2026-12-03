#include "Compiler.h"
#include "ClassInheritance.h"
#include "GraphSearch.h"
#include "MacroExpansion.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <limits>
#include <ostream>
#include <set>
#include <string_view>
#include <utility>

namespace bitforge::scripting
{
	namespace
	{
		// Explicit compile budgets bound both stack depth and expansion when
		// lowering pure expressions into multiple execution blocks.
		constexpr std::size_t max_expression_depth = 256;
		constexpr std::size_t max_registers = 65536;

		template<class T>
		bool ParseInteger(std::string_view text, T& value)
		{
			if (text.empty())
				return false;
			const auto end = text.data() + text.size();
			const auto result = std::from_chars(text.data(), end, value);
			return result.ec == std::errc{} && result.ptr == end;
		}

	}

	std::optional<ValueType> ParseScalarType(std::string_view type)
	{
		if (type == "i32")
			return ValueType::I32;
		if (type == "i64")
			return ValueType::I64;
		if (type == "u64")
			return ValueType::U64;
		if (type == "u32")
			return ValueType::U32;
		if (type == "bool")
			return ValueType::Bool;
		if (type == "f32")
			return ValueType::F32;
		if (type == "f64")
			return ValueType::F64;
		return std::nullopt;
	}

	bool ParseScalarLiteral(ValueType type, std::string_view text, Scalar& value)
	{
		if (type == ValueType::I64)
			return ParseInteger(text, value);
		if (type == ValueType::U64)
		{
			std::uint64_t parsed;
			if (!ParseInteger(text, parsed))
				return false;
			value = EncodeU64(parsed);
			return true;
		}
		if (type == ValueType::I32)
		{
			std::int32_t parsed;
			if (!ParseInteger(text, parsed))
				return false;
			value = parsed;
			return true;
		}
		if (type == ValueType::U32)
		{
			std::uint32_t parsed;
			if (!ParseInteger(text, parsed))
				return false;
			value = EncodeU32(parsed);
			return true;
		}
		if (type == ValueType::F32 || type == ValueType::F64)
		{
			if (text.empty())
				return false;
			const auto end = text.data() + text.size();
			const auto read = [&]<typename Float>(Scalar (*encode)(Float) noexcept) {
				Float parsed;
				const auto result = std::from_chars(text.data(), end, parsed, std::chars_format::general);
				if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(parsed))
					return false;
				value = encode(parsed);
				return true;
			};
			return type == ValueType::F32 ? read(EncodeF32) : read(EncodeF64);
		}
		if (type != ValueType::Bool || (text != "true" && text != "false"))
			return false;
		value = text == "true" ? 1 : 0;
		return true;
	}

	std::optional<ValueType> ParsePinType(std::string_view name)
	{
		if (name == "object")
			return ValueType::Object;
		if (name == "strong_object")
			return ValueType::StrongObject;
		if (name.starts_with("enum:"))
		{
			Id id = 0;
			const auto digits = name.substr(5);
			if (ParseInteger(digits, id) && id > 0 && id < EnumTypeBit && digits.front() != '0')
				return EnumType(id);
			return std::nullopt;
		}
		if (name.starts_with("struct:"))
		{
			Id id = 0;
			const auto digits = name.substr(7);
			if (ParseInteger(digits, id) && id > 0 && id < StructTypeBit && digits.front() != '0')
				return StructType(id);
			return std::nullopt;
		}
		return name == "string" ? std::optional{ValueType::String} : ParseScalarType(name);
	}

	bool ValidStructLayouts(const StructLayouts& layouts)
	{
		struct Extent { std::size_t depth = 0, fields = 0; };
		std::map<ValueType, Extent> extents;
		const auto visit = [&](auto&& self, ValueType type, std::size_t remaining) -> bool {
			if (remaining == 0)
				return false;
			const auto [entry, inserted] = extents.try_emplace(type);
			if (!inserted)
				return entry->second.depth != 0 && entry->second.depth <= remaining;
			const auto fields = FindStructLayout(layouts, type);
			if (fields.empty())
				return false;
			Extent extent{1, fields.size()};
			for (const auto& field : fields)
			{
				if (!IsStructType(field.type))
					continue;
				if (!self(self, field.type, remaining - 1))
					return false;
				const auto& child = extents.at(field.type);
				extent.depth = std::max(extent.depth, 1 + child.depth);
				extent.fields += child.fields;
				if (extent.fields > MaxExpandedStructFields)
					return false;
			}
			entry->second = extent;
			return true;
		};
		return std::ranges::all_of(layouts, [&](const auto& entry) { return visit(visit, entry.first, MaxStructDepth); });
	}

	std::optional<StructFieldDeclaration> ParseStructField(std::string_view key, std::string_view spec)
	{
		Id id;
		const auto separator = spec.find(':');
		if (!ParseInteger(key, id) || id == 0 || key.front() == '0' ||
			separator == 0 || separator == std::string_view::npos)
			return std::nullopt;
		const auto type = ParsePinType(spec.substr(separator + 1));
		if (!type || *type == ValueType::Void)
			return std::nullopt;
		return StructFieldDeclaration{id, spec.substr(0, separator), *type};
	}

	bool ValidPinLiteral(ValueType type, std::string_view text)
	{
		if (IsObjectType(type))
			return text == "null";
		if (IsEnumType(type))
		{
			Id id;
			return ParseInteger(text, id) && id != 0 && text.front() != '0';
		}
		if (type == ValueType::String)
			return text.size() <= MaxScriptStringBytes && std::ranges::none_of(text, [](unsigned char byte) {
				return byte < 32 || byte == 127;
			});
		Scalar ignored;
		return ParseScalarLiteral(type, text, ignored);
	}

	bool CanConnectPinTypes(std::string_view from, std::string_view to)
	{
		if (from == to)
			return true;
		const auto wildcard = [](std::string_view type) { return type == "?" || IsMacroTypeParameter(type); };
		if (wildcard(from) || wildcard(to))
			return (wildcard(from) || ParsePinType(from)) && (wildcard(to) || ParsePinType(to));
		const auto source = ParseScalarType(from);
		const auto destination = ParseScalarType(to);
		return source && destination && CanWidenNumeric(*source, *destination);
	}

	std::string TypeName(ValueType type)
	{
		if (IsEnumType(type))
			return "enum:" + std::to_string(EnumTypeId(type));
		if (IsStructType(type))
			return "struct:" + std::to_string(StructTypeId(type));
		switch (type)
		{
		case ValueType::I32: return "i32";
		case ValueType::I64: return "i64";
		case ValueType::U64: return "u64";
		case ValueType::U32: return "u32";
		case ValueType::Bool: return "bool";
		case ValueType::Void: return "void";
		case ValueType::F32: return "f32";
		case ValueType::F64: return "f64";
		case ValueType::String: return "string";
		case ValueType::Object: return "object";
		case ValueType::StrongObject: return "strong_object";
		}
		return "?";
	}

	namespace
	{
		std::string_view BinaryName(Binary op)
		{
			switch (op)
			{
			case Binary::Add: return "add";
			case Binary::Subtract: return "subtract";
			case Binary::Multiply: return "multiply";
			case Binary::Divide: return "divide";
			case Binary::Equal: return "equal";
			case Binary::Less: return "less";
			case Binary::BitAnd: return "bit_and";
			case Binary::BitOr: return "bit_or";
			case Binary::BitXor: return "bit_xor";
			case Binary::ShiftLeft: return "shift_left";
			case Binary::ShiftRight: return "shift_right";
			case Binary::NotEqual: return "not_equal";
			case Binary::LessEqual: return "less_equal";
			case Binary::Greater: return "greater";
			case Binary::GreaterEqual: return "greater_equal";
			case Binary::BoolAnd: return "bool_and";
			case Binary::BoolOr: return "bool_or";
			case Binary::BoolXor: return "bool_xor";
			case Binary::Remainder: return "remainder";
			case Binary::StringConcat: return "string_concat";
			}
			return "?";
		}

		void WriteValue(std::ostream& output, ValueType type, Scalar value)
		{
			if (type != ValueType::F32 && type != ValueType::F64)
			{
				if (type == ValueType::U32)
					output << DecodeU32(value);
				else if (type == ValueType::U64 || IsEnumType(type))
					output << DecodeU64(value);
				else
					output << value;
				return;
			}
			char text[64];
			const auto result = type == ValueType::F64 ?
				std::to_chars(text, text + sizeof(text), DecodeF64(value), std::chars_format::general) :
				std::to_chars(text, text + sizeof(text), DecodeF32(value),
					std::chars_format::general, std::numeric_limits<float>::max_digits10);
			if (result.ec == std::errc{})
				output.write(text, result.ptr - text);
		}

		std::optional<Binary> ParseBinary(std::string_view op)
		{
			for (auto value : {Binary::Add, Binary::Subtract, Binary::Multiply, Binary::Divide, Binary::Equal, Binary::Less,
				Binary::BitAnd, Binary::BitOr, Binary::BitXor, Binary::ShiftLeft, Binary::ShiftRight,
				Binary::NotEqual, Binary::LessEqual, Binary::Greater, Binary::GreaterEqual,
				Binary::BoolAnd, Binary::BoolOr, Binary::BoolXor, Binary::Remainder, Binary::StringConcat})
			{
				if (op == BinaryName(value))
					return value;
			}
			return std::nullopt;
		}

		bool IsExecution(PinKind kind) { return kind == PinKind::ExecIn || kind == PinKind::ExecOut; }
		bool IsOutput(PinKind kind) { return kind == PinKind::ExecOut || kind == PinKind::DataOut; }

		struct Literal
		{
			Scalar number = 0;
			std::string_view text;
		};

		std::optional<Literal> ReadLiteral(ValueType type, std::string_view text, const EnumCases* enums)
		{
			Literal value{};
			if (IsEnumType(type))
			{
				Id id;
				if (!ParseInteger(text, id) || id == 0 || text.front() == '0')
					return {};
				if (enums)
				{
					const auto found = enums->find(type);
					if (found == enums->end() || !std::ranges::binary_search(found->second, id))
						return {};
				}
				value.number = EncodeU64(id);
				return value;
			}
			if (type == ValueType::String)
			{
				if (!ValidPinLiteral(type, text))
					return {};
				value.text = text;
			}
			else if (IsObjectType(type))
			{
				if (text != "null")
					return {};
			}
			else if (!ParseScalarLiteral(type, text, value.number))
				return {};
			return value;
		}

		struct PinView
		{
			Id id = 0;
			Id node = 0;
			const Pin* pin = nullptr;
			ValueType type = ValueType::Void;
			std::optional<Literal> inherited_default;
		};

		struct SemanticNode
		{
			enum class Kind
			{
				Entry, Local, Store, Binary, Branch, Return, Call, TryCall, Native, TryNative, Convert, TryConvert,
				BitNot, BoolNot, Negate, StringByteLength, MakeStruct, GetStructField, WithStructField,
				Reroute, ExecReroute
			} kind;
			std::vector<PinView> inputs;
			std::vector<PinView> branches;
			Binary binary = Binary::Add;
			Slot local = NoSlot;
			FunctionId callee;
			BindingId binding;
			Id field = 0;

			bool IsExpression() const
			{
				return kind == Kind::Binary || kind == Kind::Convert ||
					kind == Kind::BitNot || kind == Kind::BoolNot || kind == Kind::Negate || kind == Kind::StringByteLength ||
					kind == Kind::MakeStruct || kind == Kind::GetStructField || kind == Kind::WithStructField ||
					kind == Kind::Reroute;
			}
		};

		struct Function
		{
			const Graph* graph = nullptr;
			const Source* source = nullptr;
			Id entry = 0;
			Signature signature;
			std::vector<std::optional<Literal>> parameter_defaults;
			std::map<Id, Slot> parameters;
			std::map<Id, PinView> pins;
			std::map<Id, SemanticNode> nodes;
			std::map<Id, Slot> locals;
			std::vector<LocalSlot> initial;
			std::map<Id, PinView> links; // data input -> source, exec output -> destination
		};

		class Compiler
		{
		public:
			explicit Compiler(const BindingSignatures& bindings, CompileError& error)
				: bindings(bindings), error(error) {}
			bool Build(std::span<const Source* const> assets, ProgramIR& output);
			bool Describe(const Source& asset, Id graph, Signature& signature);

		private:
			bool Fail(std::string message, Id node = 0, Id pin = 0)
			{
				error = {Location(node, pin), std::move(message)};
				return false;
			}

			SourceLocation Location(Id node, Id pin) const;
			bool ExpandStructPins(Graph& graph);
			bool Index(Function& fn);
			bool Resolve(Function& fn);
			bool Lower(const Function& fn, FunctionIR& output);
			bool Expression(const Function& fn, FunctionIR& output, BasicBlock& block,
				const PinView& input, Slot& value, std::map<Id, Slot>& reuse, std::set<Id>& active);
			bool ValidateData(const Function& fn);
			const BindingSignatures& bindings;
			CompileError& error;
			FunctionId current;
			std::map<FunctionId, Function> functions;
			std::map<FunctionId, Graph> expanded_graphs;
			std::map<FunctionId, std::map<Id, Id>> synthetic_nodes;
			std::map<FunctionId, std::map<Id, Id>> synthetic_pins;
			std::map<Id, std::vector<ClassVariableMember>> class_member_lookup;
			const EnumCases* enums = nullptr;
			const StructLayouts* structs = nullptr;
		};

		SourceLocation Compiler::Location(Id node, Id pin) const
		{
			const auto authored = [&](const auto& mappings, Id id) {
				if (const auto graph = mappings.find(current); graph != mappings.end())
					while (id)
					{
						const auto found = graph->second.find(id);
						if (found == graph->second.end() || found->second == id)
							break;
						id = found->second;
					}
				return id;
			};
			return {current, authored(synthetic_nodes, node), authored(synthetic_pins, pin)};
		}

		bool HasStructFieldPins(const Graph& graph)
		{
			return std::ranges::any_of(graph.nodes, [](const auto& entry) {
				return std::ranges::any_of(entry.second.pins,
					[](const auto& pin) { return IsStructFieldPin(pin.second); });
			});
		}

		bool Compiler::ExpandStructPins(Graph& graph)
		{
			std::set<Id> used;
			const auto reserve_origins = [&](const auto& mappings) {
				if (const auto origins = mappings.find(current); origins != mappings.end())
					for (const auto& [id, authored] : origins->second)
					{
						used.insert(id);
						used.insert(authored);
					}
			};
			reserve_origins(synthetic_nodes);
			reserve_origins(synthetic_pins);
			std::set<Id> wired_inputs;
			for (const auto& [node_id, node] : graph.nodes)
			{
				used.insert(node_id);
				for (const auto& [pin_id, pin] : node.pins)
					used.insert(pin_id);
			}
			for (const auto edge : graph.edges)
			{
				used.insert(edge.source);
				used.insert(edge.destination);
				wired_inputs.insert(edge.destination);
			}

			auto& node_origins = synthetic_nodes[current];
			auto& pin_origins = synthetic_pins[current];
			Id candidate = std::numeric_limits<Id>::max();
			const auto allocate = [&](auto& origins, Id original) {
				while (used.contains(candidate))
					--candidate;
				const auto id = candidate--;
				origins.emplace(id, original);
				return id;
			};

			std::map<Id, Node> adapters;
			for (auto& [node_id, node] : graph.nodes)
			{
				std::map<Id, std::map<Id, Id>> fields_by_parent;
				for (const auto& [pin_id, pin] : node.pins)
				{
					if (!IsStructFieldPin(pin))
						continue;
					const auto parent_id = ReadPinReference(pin, StructParentKey);
					const auto field_id = ReadPinReference(pin, StructFieldKey);
					const auto parent = node.pins.find(parent_id);
					if (!parent_id || !field_id || parent == node.pins.end() || parent_id == pin_id ||
						IsExecPin(pin.kind) || parent->second.kind != pin.kind)
						return Fail("invalid expanded struct pin parent or field", node_id, pin_id);
					if (!fields_by_parent[parent_id].emplace(field_id, pin_id).second)
						return Fail("duplicate expanded struct field", node_id, pin_id);
				}

				for (const auto& [parent_id, children] : fields_by_parent)
				{
					const auto& parent = node.pins.at(parent_id);
					const auto type = ParsePinType(parent.type);
					if (!type || !structs->contains(*type))
						return Fail("expanded pin requires a declared struct type", node_id, parent_id);
					const auto& layout = structs->at(*type);
					if (children.size() != layout.size())
						return Fail("expanded pin must cover the declared struct fields", node_id, parent_id);
					const bool input = parent.kind == PinKind::DataIn;
					if (input && (wired_inputs.contains(parent_id) ||
						(node.operation == "local" && parent.name == "initial")))
						return Fail("cannot expand a wired input or local initializer", node_id, parent_id);

					Node constructor;
					if (input)
					{
						constructor.operation = "make_struct";
						const auto result = allocate(pin_origins, parent_id);
						constructor.pins.emplace(result, Pin{PinKind::DataOut, "value", parent.type});
						graph.edges.push_back({result, parent_id});
					}
					for (const auto& field : layout)
					{
						const auto child = children.find(field.id);
						if (child == children.end())
							return Fail("missing declared field on expanded pin", node_id, parent_id);
						const auto& pin = node.pins.at(child->second);
						if (ParsePinType(pin.type) != field.type)
							return Fail("expanded pin field type differs from its declaration", node_id, child->second);
						if (input)
						{
							constructor.pins.emplace(child->second, Pin{PinKind::DataIn,
								"field_" + std::to_string(field.id), pin.type, pin.default_value});
						}
						else
						{
							const auto source = allocate(pin_origins, child->second);
							Node reader{"struct_get", {}, {{"field", std::to_string(field.id)}}};
							reader.pins.emplace(source, Pin{PinKind::DataIn, "input", parent.type});
							reader.pins.emplace(child->second, Pin{PinKind::DataOut, "value", pin.type});
							adapters.emplace(allocate(node_origins, node_id), std::move(reader));
							graph.edges.push_back({parent_id, source});
						}
					}
					if (input)
						adapters.emplace(allocate(node_origins, node_id), std::move(constructor));
				}
				std::erase_if(node.pins, [](const auto& entry) { return IsStructFieldPin(entry.second); });
			}
			graph.nodes.merge(adapters);
			return true;
		}

		// Input and output pins have independent name spaces. Using pin IDs for
		// graph edges keeps these names free to encode the builtin port contract.
		class Ports
		{
		public:
			Ports(Id node, const Node& record, const std::map<Id, PinView>& views) : node(node)
			{
				for (const auto& [id, pin] : record.pins)
					pins.emplace(std::make_pair(pin.kind, std::string_view(pin.name)), views.at(id));
				total = record.pins.size();
			}

			PinView Take(PinKind kind, std::string_view name)
			{
				const auto found = pins.find({kind, name});
				if (found == pins.end())
					return {0, node, nullptr, ValueType::Void};
				const auto result = found->second;
				pins.erase(found);
				++consumed;
				return result;
			}

			bool Done() const { return total == consumed; }

		private:
			Id node;
			std::size_t total = 0;
			std::size_t consumed = 0;
			std::map<std::pair<PinKind, std::string_view>, PinView> pins;
		};

		bool Compiler::Index(Function& fn)
		{
			std::map<Slot, PinView> parameters;
			bool has_return = false;
			for (const auto& [node_id, node] : fn.graph->nodes)
			{
				if (node_id == 0)
					return Fail("invalid node ID");
				if (node.operation == "entry")
				{
					if (fn.entry)
						return Fail("function contains multiple entry nodes", node_id);
					fn.entry = node_id;
				}

				for (const auto& [pin_id, pin] : node.pins)
				{
					const auto type = IsExecution(pin.kind) ? ValueType::Void : ParsePinType(pin.type);
					if (!type)
						return Fail("unsupported pin type: " + pin.type, node_id, pin_id);
					if (enums && IsEnumType(*type) && !enums->contains(*type))
						return Fail("undeclared enum pin type: " + pin.type, node_id, pin_id);
					if (structs && IsStructType(*type) && !structs->contains(*type))
						return Fail("undeclared struct pin type: " + pin.type, node_id, pin_id);
					if ((IsExecution(pin.kind) && !pin.type.empty()) ||
						(pin.kind != PinKind::DataIn && !pin.default_value.empty()))
						return Fail("invalid type or default on pin", node_id, pin_id);
					const PinView view{pin_id, node_id, &pin, *type};
					if (!pin_id || !fn.pins.emplace(pin_id, view).second)
						return Fail("invalid or duplicate pin ID", node_id, pin_id);
					if (node.operation == "entry" && pin.kind == PinKind::DataOut)
					{
						Slot index;
						const auto position = pin.metadata.find("index");
						if (position == pin.metadata.end() || !ParseInteger(position->second, index) ||
							!parameters.emplace(index, view).second)
							return Fail("parameter requires a unique zero-based index", node_id, pin_id);
					}
				}
				if (node.operation == "return")
				{
					Ports ports(node_id, node, fn.pins);
					const auto value = ports.Take(PinKind::DataIn, "value");
					if (has_return && value.type != fn.signature.result)
						return Fail("all return nodes must agree on the return type", node_id, value.id);
					fn.signature.result = value.type;
					has_return = true;
				}
				else if (node.operation == "local")
				{
					Ports ports(node_id, node, fn.pins);
					const auto initial = ports.Take(PinKind::DataIn, "initial");
					const auto value = ports.Take(PinKind::DataOut, "value");
					auto literal = initial.pin ? ReadLiteral(initial.type, initial.pin->default_value, enums) : std::nullopt;
					// Synthesized result locals have no authored default. Use the first
					// case in numeric ID order once the project registry is available.
					if (initial.pin && IsEnumType(initial.type) && initial.pin->default_value.empty())
						literal = Literal{enums ? EncodeU64(enums->at(initial.type).front()) : 0, {}};
					if (initial.pin && IsStructType(initial.type) && initial.pin->default_value.empty())
						literal = Literal{};
					if (!value.pin || initial.type != value.type || !literal || !ports.Done())
						return Fail("local requires a typed initial literal and matching value output", node_id);
					if (fn.initial.size() >= max_registers)
						return Fail("local slot budget exceeded", node_id);
					fn.locals.emplace(node_id, static_cast<Slot>(fn.initial.size()));
					fn.initial.push_back({value.type, literal->number, std::string(literal->text)});
				}
			}
			if (!fn.entry || !has_return)
				return Fail("function requires entry and return nodes");

			if (parameters.size() > max_registers)
				return Fail("parameter register budget exceeded", fn.entry);
			for (const auto& [position, pin] : parameters)
			{
				if (position != fn.signature.parameters.size())
					return Fail("parameter indices must be contiguous", pin.node, pin.id);
				std::optional<Literal> default_value;
				if (const auto found = pin.pin->metadata.find(ParameterDefaultKey); found != pin.pin->metadata.end())
				{
					default_value = ReadLiteral(pin.type, found->second, enums);
					if (!default_value)
						return Fail("invalid parameter default literal", pin.node, pin.id);
				}
				else if (!fn.parameter_defaults.empty() && fn.parameter_defaults.back())
					return Fail("required parameter follows a default parameter", pin.node, pin.id);
				fn.signature.parameters.push_back(pin.type);
				fn.parameter_defaults.push_back(default_value);
				fn.parameters.emplace(pin.id, position);
			}
			for (const auto& edge : fn.graph->edges)
			{
				const auto from = fn.pins.find(edge.source);
				const auto to = fn.pins.find(edge.destination);
				if (from == fn.pins.end() || to == fn.pins.end() || !IsOutput(from->second.pin->kind) ||
					IsOutput(to->second.pin->kind) ||
					IsExecution(from->second.pin->kind) != IsExecution(to->second.pin->kind))
					return Fail("invalid edge endpoints", to == fn.pins.end() ? 0 : to->second.node, edge.destination);
				const auto& source = from->second;
				const auto& destination = to->second;
				if (source.type != destination.type && !CanWidenNumeric(source.type, destination.type))
					return Fail("incompatible data edge types", destination.node, destination.id);
				if (destination.type != ValueType::Void && fn.locals.contains(destination.node))
					return Fail("a local initializer requires a literal", destination.node, destination.id);
				const bool exec = source.type == ValueType::Void;
				if (!fn.links.emplace(exec ? source.id : destination.id, exec ? destination : source).second)
					return Fail("multiple links on a single-link pin", destination.node, destination.id);
			}
			return true;
		}

		bool Compiler::Resolve(Function& fn)
		{
			using Kind = SemanticNode::Kind;
			for (const auto& [id, node] : fn.graph->nodes)
			{
				Ports ports(id, node, fn.pins);
				SemanticNode info{};
				const auto read_input = [&](PinView pin)
				{
					if (!fn.links.contains(pin.id))
					{
						if (!ReadLiteral(pin.type, pin.pin->default_value, enums))
							return Fail("missing input or invalid default literal", id, pin.id);
					}
					info.inputs.push_back(pin);
					return true;
				};
				const auto data = [&](std::string_view name, ValueType type, std::optional<Literal> fallback = {})
				{
					auto pin = ports.Take(PinKind::DataIn, name);
					if ((!pin.pin && !fallback) || (pin.pin && pin.type != type))
						return Fail("expected " + std::string(TypeName(type)) + " input " + std::string(name), id, pin.id);
					if (fallback && (!pin.pin || (!fn.links.contains(pin.id) && pin.pin->default_value.empty())))
					{
						pin.type = type;
						pin.inherited_default = fallback;
						info.inputs.push_back(pin);
						return true;
					}
					return read_input(pin);
				};
				const auto output = [&](std::string_view name, ValueType type)
				{
					const auto pin = ports.Take(PinKind::DataOut, name);
					return (pin.pin && pin.type == type) || Fail("invalid data output " + std::string(name), id, pin.id);
				};
				const auto next = [&](std::string_view name)
				{
					const auto pin = ports.Take(PinKind::ExecOut, name);
					if (!pin.pin || !fn.links.contains(pin.id))
						return Fail("missing execution successor " + std::string(name), id, pin.id);
					info.branches.push_back(fn.links.at(pin.id));
					return true;
				};
				const auto incoming = [&]()
				{
					if (!ports.Take(PinKind::ExecIn, "in").pin)
						return Fail("expected execution input in", id);
					return true;
				};
				const auto local = [&](const char* key, ValueType type)
				{
					const auto found = fn.locals.find(ReadNodeReference(node, key));
					if (found == fn.locals.end() || fn.initial[found->second].type != type)
						return Fail("missing local reference or incompatible local type", id);
					info.local = found->second;
					return true;
				};
				const auto arguments = [&](const Signature& signature, std::span<const std::optional<Literal>> defaults = {})
				{
					for (std::size_t i = 0; i < signature.parameters.size(); ++i)
						if (!data("arg" + std::to_string(i), signature.parameters[i],
							i < defaults.size() ? defaults[i] : std::nullopt))
							return false;
					return signature.result == ValueType::Void || local("result", signature.result);
				};

				const auto& op = node.operation;
				if (op == "entry")
				{
					info.kind = Kind::Entry;
					for (const auto& [pin_id, pin] : node.pins)
						if (pin.kind == PinKind::DataOut)
							ports.Take(pin.kind, pin.name);
					if (!next("then"))
						return false;
				}
				else if (op == "local")
				{
					info.kind = Kind::Local;
					info.local = fn.locals.at(id);
					ports.Take(PinKind::DataIn, "initial");
					ports.Take(PinKind::DataOut, "value");
				}
				else if (op == "store")
				{
					info.kind = Kind::Store;
					const auto found = fn.locals.find(ReadNodeReference(node, "local"));
					if (found == fn.locals.end())
						return Fail("unknown store destination local", id);
					info.local = found->second;
					if (!incoming() || !data("value", fn.initial[info.local].type) || !next("then"))
						return false;
				}
				else if (op == "branch")
				{
					info.kind = Kind::Branch;
					if (!incoming() || !data("condition", ValueType::Bool) || !next("true") || !next("false"))
						return false;
				}
				else if (op == "exec_reroute")
				{
					info.kind = Kind::ExecReroute;
					if (!incoming() || !next("then"))
						return false;
				}
				else if (op == "reroute")
				{
					info.kind = Kind::Reroute;
					const auto input = ports.Take(PinKind::DataIn, "input");
					if (!input.pin)
						return Fail("reroute requires a typed input", id);
					if (!output("value", input.type) || !read_input(input))
						return false;
				}
				else if (op == "return")
				{
					info.kind = Kind::Return;
					if (!incoming() || (fn.signature.result != ValueType::Void && !data("value", fn.signature.result)))
						return false;
				}
				else if (op == "call" || op == "try_call")
				{
					info.kind = op == "try_call" ? Kind::TryCall : Kind::Call;
					info.callee = ReadGraphCall(node, current.asset);
					const auto target = functions.find(info.callee);
					if (target == functions.end() || target->second.graph->kind != GraphKind::Function)
						return Fail("unresolved function call", id);
					if (!incoming() || !arguments(target->second.signature, target->second.parameter_defaults))
						return false;
					if (op == "try_call")
					{
						if (!next("success") || !next("failure"))
							return false;
					}
					else if (!next("then"))
						return false;
				}
				else if (op == "native" || op == "try_native" || op == "property_get" || op == "property_set" ||
					op == "member_get" || op == "member_set")
				{
					info.kind = op == "try_native" ? Kind::TryNative : Kind::Native;
					if (op == "member_get" || op == "member_set")
					{
						const Id member_id = ReadNodeReference(node, "member");
						const auto class_members = class_member_lookup.find(current.asset);
						const ClassVariableMember* member = nullptr;
						if (class_members != class_member_lookup.end())
							if (const auto found = std::ranges::find(class_members->second, member_id,
								&ClassVariableMember::id); found != class_members->second.end())
								member = &*found;
						if (member_id == 0 || member == nullptr)
							return Fail("unknown script variable member", id);
						const auto value_type = ParsePinType(member->member->type);
						if (!value_type || *value_type == ValueType::Void)
							return Fail("unsupported script variable type", id);
						info.binding = {ScriptVariableBindingTypeId(current.asset),
							op == "member_get" ? ScriptVariableReadBindingMemberId(member_id, *value_type) :
							ScriptVariableWriteBindingMemberId(member_id, *value_type)};
					}
					else
					{
						info.binding = {ReadNodeReference(node, "type"), ReadNodeReference(node, "member")};
					}
					if (op == "property_get")
						info.binding.member = PropertyReadBindingMemberId(info.binding.member);
					else if (op == "property_set")
						info.binding.member = PropertyWriteBindingMemberId(info.binding.member);
					const auto target = bindings.find(info.binding);
					if (target == bindings.end())
						return Fail("unregistered native or property binding", id);
					if (!incoming() || !arguments(target->second))
						return false;
					if (op == "try_native")
					{
						if (!next("success") || !next("failure"))
							return false;
					}
					else if (!next("then"))
						return false;
				}
				else if (op == "try_convert")
				{
					info.kind = Kind::TryConvert;
					const auto input = ports.Take(PinKind::DataIn, "input");
					const auto result = fn.locals.find(ReadNodeReference(node, "result"));
					if (!input.pin || result == fn.locals.end() ||
						!CanConvertNumeric(input.type, fn.initial[result->second].type))
						return Fail("try_convert requires a result local of a different numeric type", id, input.id);
					info.local = result->second;
					if (!incoming() || !read_input(input) || !next("success") || !next("failure"))
						return false;
				}
				else if (op == "convert")
				{
					info.kind = Kind::Convert;
					const auto input = ports.Take(PinKind::DataIn, "input");
					const auto result = ports.Take(PinKind::DataOut, "value");
					if (!input.pin || !result.pin || !CanConvertNumeric(input.type, result.type))
						return Fail("convert requires different numeric input and output types", id, result.id);
					if (!read_input(input))
						return false;
				}
				else if (op == "bit_not" || op == "bool_not")
				{
					const bool boolean = op == "bool_not";
					info.kind = boolean ? Kind::BoolNot : Kind::BitNot;
					const auto input = ports.Take(PinKind::DataIn, "input");
					const auto result = ports.Take(PinKind::DataOut, "value");
					if (!input.pin || !result.pin || (boolean ? input.type != ValueType::Bool : !IsInteger(input.type)) ||
						result.type != input.type)
						return Fail(boolean ? "bool_not requires Boolean input and output" :
							"bit_not requires matching integer input and output", id);
					if (!read_input(input))
						return false;
				}
				else if (op == "negate")
				{
					info.kind = Kind::Negate;
					const auto input = ports.Take(PinKind::DataIn, "input");
					const auto result = ports.Take(PinKind::DataOut, "value");
					if (!input.pin || !result.pin || !CanNegate(input.type) || input.type != result.type)
						return Fail("negate requires matching signed integer or floating-point input and output", id);
					if (!read_input(input))
						return false;
				}
				else if (op == "string_byte_length")
				{
					info.kind = Kind::StringByteLength;
					if (!data("input", ValueType::String) || !output("value", ValueType::I32))
						return false;
				}
				else if (op == "make_struct")
				{
					info.kind = Kind::MakeStruct;
					const auto result = ports.Take(PinKind::DataOut, "value");
					if (!result.pin || !IsStructType(result.type))
						return Fail("make_struct requires a declared struct output", id, result.id);
					for (const auto& field : structs->at(result.type))
						if (!data("field_" + std::to_string(field.id), field.type))
							return false;
				}
				else if (op == "struct_get" || op == "struct_with")
				{
					const bool replace = op == "struct_with";
					info.kind = replace ? Kind::WithStructField : Kind::GetStructField;
					const auto input = ports.Take(PinKind::DataIn, "input");
					info.field = ReadNodeReference(node, "field");
					if (!input.pin || !IsStructType(input.type))
						return Fail(op + " requires a declared struct input", id, input.id);
					const auto& fields = structs->at(input.type);
					const auto field = std::ranges::find(fields, info.field, &StructField::id);
					if (field == fields.end())
						return Fail("unknown struct field", id);
					if (!output("value", replace ? input.type : field->type) || !read_input(input) ||
						(replace && !data("replacement", field->type)))
						return false;
				}
				else if (const auto binary = ParseBinary(op))
				{
					info.kind = Kind::Binary;
					info.binary = *binary;
					const auto left = ports.Take(PinKind::DataIn, "left");
					const auto right = ports.Take(PinKind::DataIn, "right");
					const auto result = ports.Take(PinKind::DataOut, "value");
					const bool bits = IsBitwise(*binary);
					const bool remainder = *binary == Binary::Remainder;
					const bool predicate = IsPredicate(*binary);
					const bool concat = *binary == Binary::StringConcat;
					const bool accepts_type = predicate ? AcceptsPredicate(*binary, left.type) :
						concat ? left.type == ValueType::String :
						(bits || remainder) ? IsInteger(left.type) : IsNumeric(left.type);
					if (!left.pin || !right.pin || !result.pin ||
						!accepts_type ||
						right.type != (IsShift(*binary) ? ValueType::I32 : left.type) ||
						result.type != (predicate ? ValueType::Bool : left.type))
						return Fail(bits ? "bitwise node requires integer operands, an i32 shift count for shifts, and a matching output" :
							remainder ? "remainder requires matching integer inputs and output" :
							concat ? "string_concat requires two string inputs and a string output" :
							predicate ? "predicate requires matching supported input types and a Boolean output" :
							"binary node requires matching numeric inputs and a compatible output", id);
					if (!read_input(left) || !read_input(right))
						return false;
				}
				else
					return Fail("unsupported node operation: " + op, id);

				if (!ports.Done())
					return Fail("unexpected or duplicate pin name", id);
				fn.nodes.emplace(id, std::move(info));
			}
			return ValidateData(fn);
		}

		bool Compiler::ValidateData(const Function& fn)
		{
			// Iterative depth-first traversal also checks disconnected pure
			// nodes, so dead graph fragments cannot conceal cycles.
			struct Visit { Id node; std::size_t next; };
			std::set<Id> done;
			std::set<Id> active;
			std::vector<Visit> pending;
			for (const auto& [id, node] : fn.nodes)
			{
				if (!node.IsExpression() || done.contains(id))
					continue;
				pending.push_back({id, 0});
				active.insert(id);
				while (!pending.empty())
				{
					auto& visit = pending.back();
					const auto& inputs = fn.nodes.at(visit.node).inputs;
					if (visit.next == inputs.size())
					{
						active.erase(visit.node);
						done.insert(visit.node);
						pending.pop_back();
						continue;
					}
					const auto& port = inputs[visit.next++];
					const auto edge = fn.links.find(port.id);
					if (edge == fn.links.end())
						continue;
					const Id dependency = edge->second.node;
					if (active.contains(dependency))
						return Fail("data dependency cycle", port.node, port.id);
					if (fn.nodes.at(dependency).IsExpression() && !done.contains(dependency))
					{
						active.insert(dependency);
						pending.push_back({dependency, 0});
					}
				}
			}
			return true;
		}

		bool Compiler::Expression(const Function& fn, FunctionIR& output, BasicBlock& block,
			const PinView& input, Slot& value, std::map<Id, Slot>& reuse, std::set<Id>& active)
		{
			using Kind = SemanticNode::Kind;
			const auto edge = fn.links.find(input.id);
			const auto origin = edge == fn.links.end() ? input : edge->second;
			const auto emit = [&](Instruction step, Id cache)
			{
				if (output.registers.size() >= max_registers)
					return Fail("register budget exceeded", step.source.node, step.source.pin);
				value = static_cast<Slot>(output.registers.size());
				step.destination = value;
				output.registers.push_back(input.type);
				if (cache)
					reuse.emplace(cache, value);
				block.instructions.push_back(std::move(step));
				return true;
			};
			if (origin.type != input.type)
			{
				// Cache the widened result on the consumer pin. The producer's
				// slot can also serve other consumers with different types.
				if (const auto cached = reuse.find(input.id); cached != reuse.end())
				{
					value = cached->second;
					return true;
				}
				auto source = input;
				source.type = origin.type;
				Instruction widen{};
				widen.kind = Instruction::Kind::Widen;
				widen.source = Location(input.node, input.id);
				return Expression(fn, output, block, source, widen.a, reuse, active) &&
					emit(std::move(widen), input.id);
			}
			if (const auto cached = reuse.find(origin.id); cached != reuse.end())
			{
				value = cached->second;
				return true;
			}
			Instruction step{};
			step.source = Location(origin.node, origin.id);
			if (edge == fn.links.end())
			{
				step.kind = Instruction::Kind::Constant;
				const auto literal = input.inherited_default ? input.inherited_default :
					ReadLiteral(input.type, input.pin->default_value, enums);
				if (!literal)
					return Fail("invalid default value", input.node, input.id);
				step.constant = literal->number;
				step.text = literal->text;
			}
			else
			{
				const auto& node = fn.nodes.at(origin.node);
				if (node.kind == Kind::Entry)
				{
					value = fn.parameters.at(origin.id);
					return true;
				}
				if (node.kind == Kind::Local)
				{
					step.kind = Instruction::Kind::LoadLocal;
					step.a = node.local;
				}
				else if (node.IsExpression())
				{
					if (active.size() >= max_expression_depth || !active.insert(origin.id).second)
						return Fail("data expression exceeds nesting limit", origin.node, origin.id);
					if (node.kind == Kind::Reroute)
					{
						if (!Expression(fn, output, block, node.inputs.front(), value, reuse, active))
							return false;
						active.erase(origin.id);
						reuse.emplace(origin.id, value);
						return true;
					}
					const bool has_rhs = node.kind == Kind::Binary || node.kind == Kind::WithStructField;
					switch (node.kind)
					{
					case Kind::Binary: step.kind = Instruction::Kind::Binary; break;
					case Kind::BitNot: step.kind = Instruction::Kind::BitNot; break;
					case Kind::BoolNot: step.kind = Instruction::Kind::BoolNot; break;
					case Kind::Negate: step.kind = Instruction::Kind::Negate; break;
					case Kind::StringByteLength: step.kind = Instruction::Kind::StringByteLength; break;
					case Kind::MakeStruct: step.kind = Instruction::Kind::MakeStruct; break;
					case Kind::GetStructField: step.kind = Instruction::Kind::GetStructField; break;
					case Kind::WithStructField: step.kind = Instruction::Kind::WithStructField; break;
					default: step.kind = Instruction::Kind::Convert; break;
					}
					step.binary = node.binary;
					step.field = node.field;
					if (node.kind == Kind::MakeStruct)
					{
						for (const auto& field : node.inputs)
						{
							Slot argument;
							if (!Expression(fn, output, block, field, argument, reuse, active))
								return false;
							step.arguments.push_back(argument);
						}
					}
					else if (!Expression(fn, output, block, node.inputs[0], step.a, reuse, active) ||
						(has_rhs && !Expression(fn, output, block, node.inputs[1], step.b, reuse, active)))
						return false;
					active.erase(origin.id);
				}
				else
					return Fail("invalid data producer", origin.node, origin.id);
			}
			const auto defining_constant = [&](Slot slot) -> std::optional<Scalar>
			{
				const auto base = output.registers.size() - block.instructions.size();
				if (slot < base)
					return std::nullopt;
				const auto& definition = block.instructions[slot - base];
				return definition.kind == Instruction::Kind::Constant ?
					std::optional<Scalar>{definition.constant} : std::nullopt;
			};
			if (step.kind == Instruction::Kind::Negate)
			{
				const auto constant = defining_constant(step.a);
				if (constant && Negate(input.type, *constant, step.constant))
				{
					step.kind = Instruction::Kind::Constant;
					step.a = NoSlot;
				}
			}
			else if (step.kind == Instruction::Kind::BitNot || step.kind == Instruction::Kind::BoolNot)
			{
				if (const auto constant = defining_constant(step.a))
				{
					step.constant = step.kind == Instruction::Kind::BoolNot ? !*constant : BitNot(input.type, *constant);
					step.kind = Instruction::Kind::Constant;
					step.a = NoSlot;
				}
			}
			else if (step.kind == Instruction::Kind::Binary)
			{
				// Fold known values; retain checked integer operations that can fail.
				// Fault timing and source location remain observable.
				const auto left = defining_constant(step.a);
				const auto right = defining_constant(step.b);
				if (left && right)
				{
					Scalar folded = 0;
					bool valid = true;
					const auto type = output.registers[step.a];
					if (type == ValueType::String)
					{
						// Keep string materialization and its resource limits observable.
						valid = false;
					}
					else if (IsBitwise(step.binary))
						valid = BitwiseArithmetic(step.binary, type, *left, *right, folded);
					else if (step.binary == Binary::Remainder)
						valid = PackedIntegerRemainder(type, *left, *right, folded);
					else if (IsPredicate(step.binary))
						folded = EvaluatePackedPredicate(step.binary, type, *left, *right);
					else
					{
						switch (type)
						{
						case ValueType::F32: valid = FloatArithmetic(step.binary, *left, *right, folded); break;
						case ValueType::F64: valid = DoubleArithmetic(step.binary, *left, *right, folded); break;
						case ValueType::U32: valid = UnsignedArithmetic(step.binary, *left, *right, folded); break;
						case ValueType::U64: valid = Unsigned64Arithmetic(step.binary, *left, *right, folded); break;
						case ValueType::I64: valid = Signed64Arithmetic(step.binary, *left, *right, folded); break;
						default: valid = IntegerArithmetic(step.binary, *left, *right, folded); break;
						}
					}
					if (valid)
					{
						step.kind = Instruction::Kind::Constant;
						step.constant = folded;
						step.a = step.b = NoSlot;
					}
				}
			}
			return emit(std::move(step), origin.id);
		}

		bool Compiler::Lower(const Function& fn, FunctionIR& output)
		{
			using Kind = SemanticNode::Kind;
			output.kind = fn.graph->kind;
			output.signature = fn.signature;
			output.registers = fn.signature.parameters;
			output.locals = fn.initial;
			std::vector<Id> worklist{fn.entry};
			std::map<Id, Slot> ids{{fn.entry, 0}};
			for (std::size_t i = 0; i < worklist.size(); ++i)
			{
				const auto id = worklist[i];
				const auto& node = fn.nodes.at(id);
				BasicBlock block;
				block.end.source = Location(id, 0);
				std::map<Id, Slot> reuse;
				std::set<Id> active;
				std::vector<Slot> values;
				for (const auto& input : node.inputs)
				{
					Slot value;
					if (!Expression(fn, output, block, input, value, reuse, active))
						return false;
					values.push_back(value);
				}
				const auto successor = [&](std::size_t port)
				{
					const auto target = node.branches[port].node;
					const auto [item, inserted] = ids.try_emplace(target, static_cast<Slot>(ids.size()));
					if (inserted)
						worklist.push_back(target);
					return item->second;
				};

				if (node.kind == Kind::Store)
				{
					Instruction store{};
					store.kind = Instruction::Kind::StoreLocal;
					store.source = Location(id, node.inputs.front().id);
					store.destination = node.local;
					store.a = values.front();
					block.instructions.push_back(std::move(store));
				}
				else if (node.kind == Kind::Call || node.kind == Kind::Native)
				{
					Instruction call{};
					call.kind = node.kind == Kind::Call ? Instruction::Kind::Call : Instruction::Kind::Native;
					call.source = Location(id, 0);
					call.destination = node.local; // Calls commit the result to a local on success.
					call.callee = node.callee;
					call.binding = node.binding;
					call.arguments = std::move(values);
					block.instructions.push_back(std::move(call));
				}

				if (node.kind == Kind::Return)
				{
					block.end.kind = Terminator::Kind::Return;
					block.end.value = values.empty() ? NoSlot : values.front();
				}
				else if (node.kind == Kind::Branch)
				{
					block.end.kind = Terminator::Kind::Branch;
					block.end.value = values.front();
					block.end.first = successor(0);
					block.end.second = successor(1);
				}
				else if (node.kind == Kind::TryConvert)
				{
					block.end.kind = Terminator::Kind::TryConvert;
					block.end.value = values.front();
					block.end.destination_local = node.local;
					block.end.first = successor(0);
					block.end.second = successor(1);
					block.end.source = Location(id, node.inputs.front().id);
				}
				else if (node.kind == Kind::TryNative)
				{
					block.end.kind = Terminator::Kind::TryNative;
					block.end.destination_local = node.local;
					block.end.binding = node.binding;
					block.end.arguments = std::move(values);
					block.end.first = successor(0);
					block.end.second = successor(1);
				}
				else if (node.kind == Kind::TryCall)
				{
					block.end.kind = Terminator::Kind::TryCall;
					block.end.destination_local = node.local;
					block.end.callee = node.callee;
					block.end.arguments = std::move(values);
					block.end.first = successor(0);
					block.end.second = successor(1);
				}
				else
				{
					block.end.kind = Terminator::Kind::Jump;
					block.end.first = successor(0);
				}
				output.blocks.push_back(std::move(block));
			}
			bool reachable_return = false;
			for (const auto& [id, node] : fn.nodes)
			{
				if (node.IsExpression() || node.kind == Kind::Local)
					continue;
				if (!ids.contains(id))
					return Fail("unreachable execution node", id);
				reachable_return |= node.kind == Kind::Return;
			}
			const auto record_enum = [&](ValueType type) {
				if (IsEnumType(type))
					output.enum_cases.try_emplace(type, enums->at(type));
			};
			const auto record_type = [&](auto&& self, ValueType type) -> void {
				record_enum(type);
				if (IsStructType(type))
				{
					const auto& layout = structs->at(type);
					if (output.struct_layouts.try_emplace(type, layout).second)
						for (const auto& field : layout)
							self(self, field.type);
				}
			};
			for (const auto type : output.registers)
				record_type(record_type, type);
			for (const auto& local : output.locals)
				record_type(record_type, local.type);
			record_type(record_type, output.signature.result);
			return reachable_return || Fail("no reachable return");
		}

		bool Compiler::Describe(const Source& asset, Id graph, Signature& signature)
		{
			current = {asset.id, graph};
			const auto found = asset.graphs.find(graph);
			if (found == asset.graphs.end() || found->second.kind != GraphKind::Function)
				return Fail("select a function graph");
			Function function;
			function.graph = &found->second;
			Graph signature_graph;
			const bool macro_calls = detail::HasMacroCalls(found->second);
			if (macro_calls || HasStructFieldPins(found->second))
			{
				signature_graph = found->second;
				std::set<Id> excluded;
				if (macro_calls)
					std::erase_if(signature_graph.nodes, [&](const auto& entry) {
						if (entry.second.operation != "macro")
							return false;
						for (const auto& [pin_id, pin] : entry.second.pins)
							excluded.insert(pin_id);
						return true;
					});
				for (auto& [node_id, node] : signature_graph.nodes)
					std::erase_if(node.pins, [&](const auto& entry) {
						if (!IsStructFieldPin(entry.second))
							return false;
						excluded.insert(entry.first);
						return true;
					});
				std::erase_if(signature_graph.edges, [&](Edge edge) {
					return excluded.contains(edge.source) || excluded.contains(edge.destination);
				});
				function.graph = &signature_graph;
			}
			if (!Index(function))
				return false;
			signature = std::move(function.signature);
			return true;
		}

		bool Compiler::Build(std::span<const Source* const> assets, ProgramIR& output)
		{
			std::vector<Source> prepared_sources;
			if (!detail::PrepareGenericFunctions(assets, prepared_sources, error))
				return false;
			std::vector<const Source*> prepared_assets;
			if (!prepared_sources.empty())
			{
				prepared_assets.reserve(prepared_sources.size());
				for (const auto& source : prepared_sources)
					prepared_assets.push_back(&source);
				assets = std::span<const Source* const>{prepared_assets.data(), prepared_assets.size()};
			}
			std::set<Id> asset_ids;
			ProgramIR program;
			EnumCases declared;
			auto& layouts = program.struct_layouts;
			enums = &declared;
			structs = &layouts;
			for (const auto* asset : assets)
			{
				current = {asset ? asset->id : 0, 0};
				if (!asset || !asset->id || !asset_ids.insert(asset->id).second)
					return Fail("invalid or duplicate source asset");
				for (const auto& [id, member] : asset->members)
				{
					if (member.kind != MemberKind::Enum)
						continue;
					if (id == 0 || id >= EnumTypeBit || member.name.empty() || !member.type.empty() ||
						!member.default_value.empty() || member.metadata.empty())
						return Fail("invalid enum declaration " + std::to_string(id));
					const auto [it, added] = declared.try_emplace(EnumType(id));
					if (!added)
						return Fail("duplicate project enum type ID " + std::to_string(id));
					std::set<std::string_view> labels;
					auto& cases = it->second;
					for (const auto& [key, label] : member.metadata)
					{
						Id value;
						if (!ParseInteger(key, value) || value == 0 || key.front() == '0' ||
							label.empty() || !labels.insert(label).second)
							return Fail("invalid enum case in " + member.name);
						cases.push_back(value);
					}
					std::ranges::sort(cases);
				}
			}
			for (const auto* asset : assets)
			{
				current = {asset->id, 0};
				for (const auto& [id, member] : asset->members)
				{
					if (member.kind != MemberKind::Struct)
						continue;
					if (id == 0 || id >= StructTypeBit || member.name.empty() || !member.type.empty() ||
						!member.default_value.empty() || member.metadata.empty() || member.metadata.size() > MaxStructFields)
						return Fail("invalid struct declaration " + std::to_string(id));
					const auto [it, added] = layouts.try_emplace(StructType(id));
					if (!added)
						return Fail("duplicate project struct type ID " + std::to_string(id));
					std::set<std::string_view> names;
					for (const auto& [key, spec] : member.metadata)
					{
						const auto field = ParseStructField(key, spec);
						if (!field || !names.insert(field->name).second ||
							(IsEnumType(field->type) && !declared.contains(field->type)))
							return Fail("invalid struct field in " + member.name);
						const Scalar initial = IsEnumType(field->type) ? EncodeU64(declared.at(field->type).front()) : 0;
						it->second.push_back({field->id, field->type, initial});
					}
					std::ranges::sort(it->second, {}, &StructField::id);
				}
			}
			if (!ValidStructLayouts(layouts))
			{
				current = {};
				return Fail("struct layouts must be acyclic, declared, and within depth and field limits");
			}
			ClassInheritanceError inheritance_error;
			if (!ResolveClassInheritance(assets, class_member_lookup, inheritance_error, &program.class_bases,
				&program.class_native_types))
			{
				current = {inheritance_error.asset, 0};
				return Fail(std::move(inheritance_error.message));
			}
			detail::MacroDefinitions macros;
			if (!detail::LoadMacros(assets, macros, error))
				return false;
			for (const auto& [id, macro] : macros)
			{
				current = id;
				for (const auto& [pin_id, pin] : macro.ports)
					if (const auto type = ParsePinType(pin.type); type &&
						((IsEnumType(*type) && !declared.contains(*type)) ||
						(IsStructType(*type) && !layouts.contains(*type))))
						return Fail("macro port requires a declared value type", 0, pin_id);
			}
			for (const auto* asset : assets)
			{
				current = {asset->id, 0};
				auto* class_members = asset->kind == AssetKind::Class ?
					&program.class_variables.emplace(asset->id, std::vector<ScriptVariableDefinition>{}).first->second : nullptr;
				std::set<Id> ids{asset->id};
				for (const auto& [member_id, member] : asset->members)
				{
					current.graph = 0;
					if (!member_id || !ids.insert(member_id).second)
						return Fail("invalid or duplicate source member ID");
					if (member.kind == MemberKind::Enum || member.kind == MemberKind::Struct)
						continue;
					if (!class_members || member.kind != MemberKind::Variable)
						return Fail("only instance variable members are supported by this compiler slice");
				}
				if (class_members)
				{
					for (const auto& inherited_member : class_member_lookup.at(asset->id))
						if (inherited_member.declaring_asset != asset->id &&
							!ids.insert(inherited_member.id).second)
							return Fail("inherited variable ID conflicts with a source declaration");
				}
				if (class_members)
				for (const auto& inherited_member : class_member_lookup.at(asset->id))
				{
					const Id member_id = inherited_member.id;
					const Member& member = *inherited_member.member;
					const auto type = ParsePinType(member.type);
					if (type && IsStructType(*type))
					{
						const auto schema = layouts.find(*type);
						if (schema == layouts.end() || !member.default_value.empty())
							return Fail("struct actor fields require a declared type and an empty initializer");
						ScriptVariableDefinition field{member_id, *type, 0};
						const auto collect = [&](auto&& self, ValueType value_type) -> void {
							if (IsEnumType(value_type))
								field.struct_cases.try_emplace(value_type, declared.at(value_type));
							else if (IsStructType(value_type))
							{
								const auto& layout = layouts.at(value_type);
								if (field.struct_layouts.try_emplace(value_type, layout).second)
									for (const auto& child : layout)
										self(self, child.type);
							}
						};
						collect(collect, *type);
						class_members->push_back(std::move(field));
						continue;
					}
					const auto initial = type ? ReadLiteral(*type, member.default_value, enums) : std::nullopt;
					if (!initial)
						return Fail("unsupported or invalid script variable type/default");
					ScriptVariableDefinition field{member_id, *type, initial->number, std::string(initial->text)};
					if (IsEnumType(*type))
						field.cases = declared.at(*type);
					class_members->push_back(std::move(field));
				}
				for (const auto& [id, graph] : asset->graphs)
				{
					current.graph = id;
					if (id == 0 || !ids.insert(id).second ||
						(graph.kind != GraphKind::Function && graph.kind != GraphKind::Event && graph.kind != GraphKind::Macro))
						return Fail("expected a function, event or macro graph with a unique ID");
					for (const auto& [node_id, node] : graph.nodes)
					{
						if (node_id == 0 || !ids.insert(node_id).second)
							return Fail("invalid or duplicate node ID", node_id);
						for (const auto& [pin_id, pin] : node.pins)
							if (pin_id == 0 || !ids.insert(pin_id).second)
								return Fail("invalid or duplicate pin ID", node_id, pin_id);
					}
					if (graph.kind == GraphKind::Macro)
						continue;
					auto& fn = functions[current];
					fn.graph = &graph;
					const bool has_macros = detail::HasMacroCalls(graph);
					if (has_macros || HasStructFieldPins(graph))
					{
						auto& expanded = expanded_graphs.emplace(current, graph).first->second;
						if (has_macros && !detail::ExpandMacroCalls(expanded, current, macros,
							synthetic_nodes[current], synthetic_pins[current], error))
							return false;
						if (HasStructFieldPins(expanded) && !ExpandStructPins(expanded))
							return false;
						fn.graph = &expanded;
					}
					fn.source = asset;
					if (!Index(fn))
						return false;
					if (graph.kind == GraphKind::Event &&
						(!fn.signature.parameters.empty() || fn.signature.result != ValueType::Void))
						return Fail("actor lifecycle events require a void signature without parameters", fn.entry);
				}
			}
			for (auto& [id, function] : functions)
			{
				current = id;
				if (!Resolve(function) || !Lower(function, program.functions[id]))
					return false;
			}
			output = std::move(program);
			return true;
		}
	}

	bool Compile(std::span<const Source* const> assets, const BindingSignatures& bindings,
		ProgramIR& output, CompileError& error)
	{
		error = {};
		return Compiler(bindings, error).Build(assets, output);
	}

	bool DescribeFunction(const Source& asset, Id graph, Signature& signature, CompileError& error)
	{
		const BindingSignatures bindings;
		error = {};
		return Compiler(bindings, error).Describe(asset, graph, signature);
	}

	void WriteIR(std::ostream& output, const ProgramIR& program)
	{
		for (const auto& [asset, bases] : program.class_bases)
			for (const auto base : bases)
				output << "class_base " << asset << ' ' << base << '\n';
		for (const auto& [asset, native_type] : program.class_native_types)
			if (native_type != 0)
				output << "class_native_base " << asset << ' ' << native_type << '\n';
		for (const auto& [asset, variables] : program.class_variables)
		{
			output << "class " << asset << '\n';
			for (const auto& variable : variables)
			{
				output << "  variable " << variable.member << ' ' << TypeName(variable.type) << " = ";
				if (IsStructType(variable.type))
					output << "default";
				else
					WriteValue(output, variable.type, variable.initial);
				output << '\n';
			}
		}
		for (const auto& [id, fn] : program.functions)
		{
			output << (fn.kind == GraphKind::Event ? "event " : "function ") << id.asset << '/' << id.graph << '(';
			for (std::size_t i = 0; i < fn.signature.parameters.size(); ++i)
				output << (i == 0 ? "" : ", ") << TypeName(fn.signature.parameters[i]);
			output << ") -> " << TypeName(fn.signature.result) << '\n';
			for (std::size_t i = 0; i < fn.locals.size(); ++i)
			{
				output << "  local " << i << ' ' << TypeName(fn.locals[i].type) << " = ";
				if (IsStructType(fn.locals[i].type))
					output << "default";
				else
					WriteValue(output, fn.locals[i].type, fn.locals[i].initial);
				output << '\n';
			}
			for (std::size_t i = 0; i < fn.blocks.size(); ++i)
			{
				const auto& block = fn.blocks[i];
				output << "  block " << i << '\n';
				for (const auto& step : block.instructions)
				{
					output << "    ";
					switch (step.kind)
					{
					case Instruction::Kind::Constant:
						output << '%' << step.destination << " = const " << TypeName(fn.registers[step.destination]) << ' ';
						if (fn.registers[step.destination] == ValueType::String)
							output << std::quoted(step.text);
						else
							WriteValue(output, fn.registers[step.destination], step.constant);
						break;
					case Instruction::Kind::LoadLocal:
						output << '%' << step.destination << " = load local " << step.a;
						break;
					case Instruction::Kind::StoreLocal:
						output << "store %" << step.a << " -> local " << step.destination;
						break;
					case Instruction::Kind::Binary:
						output << '%' << step.destination << " = " << BinaryName(step.binary) << " %" << step.a << " %" << step.b;
						break;
					case Instruction::Kind::BitNot:
						output << '%' << step.destination << " = bit_not %" << step.a;
						break;
					case Instruction::Kind::BoolNot:
						output << '%' << step.destination << " = bool_not %" << step.a;
						break;
					case Instruction::Kind::Negate:
						output << '%' << step.destination << " = negate %" << step.a;
						break;
					case Instruction::Kind::StringByteLength:
						output << '%' << step.destination << " = string_byte_length %" << step.a;
						break;
					case Instruction::Kind::MakeStruct:
						output << '%' << step.destination << " = make_struct " << TypeName(fn.registers[step.destination]);
						for (const auto arg : step.arguments)
							output << " %" << arg;
						break;
					case Instruction::Kind::GetStructField:
						output << '%' << step.destination << " = struct_get %" << step.a << " field " << step.field;
						break;
					case Instruction::Kind::WithStructField:
						output << '%' << step.destination << " = struct_with %" << step.a << " field " << step.field
							<< " replacement %" << step.b;
						break;
					case Instruction::Kind::Convert:
					case Instruction::Kind::Widen:
						output << '%' << step.destination << " = "
							<< (step.kind == Instruction::Kind::Widen ? "widen " : "convert ")
							<< TypeName(fn.registers[step.a]) << " %"
							<< step.a << " to " << TypeName(fn.registers[step.destination]);
						break;
					case Instruction::Kind::Call:
					case Instruction::Kind::Native:
						if (step.kind == Instruction::Kind::Call)
							output << "call " << step.callee.asset << '/' << step.callee.graph;
						else
							output << "native " << step.binding.type << '/' << step.binding.member;
						for (const auto arg : step.arguments)
							output << " %" << arg;
						if (step.destination != NoSlot)
							output << " -> local " << step.destination;
						break;
					}
					output << " @" << step.source.node << '/' << step.source.pin << '\n';
				}
				output << "    ";
				const auto& end = block.end;
				switch (end.kind)
				{
				case Terminator::Kind::Jump: output << "jump " << end.first; break;
				case Terminator::Kind::Branch: output << "branch %" << end.value << ' ' << end.first << ' ' << end.second; break;
				case Terminator::Kind::TryConvert:
					output << "try_convert %" << end.value << " -> local " << end.destination_local <<
						" success " << end.first << " failure " << end.second;
					break;
				case Terminator::Kind::TryNative:
					output << "try_native " << end.binding.type << '/' << end.binding.member;
					for (const auto argument : end.arguments)
						output << " %" << argument;
					if (end.destination_local != NoSlot)
						output << " -> local " << end.destination_local;
					output << " success " << end.first << " failure " << end.second;
					break;
				case Terminator::Kind::TryCall:
					output << "try_call " << end.callee.asset << '/' << end.callee.graph;
					for (const auto argument : end.arguments)
						output << " %" << argument;
					if (end.destination_local != NoSlot)
						output << " -> local " << end.destination_local;
					output << " success " << end.first << " failure " << end.second;
					break;
				case Terminator::Kind::Return:
					output << "return";
					if (end.value != NoSlot)
						output << " %" << end.value;
					break;
				}
				output << " @" << end.source.node;
				if (end.source.pin)
					output << '/' << end.source.pin;
				output << '\n';
			}
		}
	}
}
