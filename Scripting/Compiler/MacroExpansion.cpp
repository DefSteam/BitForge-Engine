#include "MacroExpansion.h"
#include "GraphSearch.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <set>

namespace bitforge::scripting
{
	bool IsMacroTypeParameter(std::string_view type)
	{
		if (type.size() < 2 || type.front() != '$')
			return false;
		type.remove_prefix(1);
		const auto letter = [](char ch) { return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_'; };
		return letter(type.front()) && std::ranges::all_of(type, [&](char ch) {
			return letter(ch) || (ch >= '0' && ch <= '9');
		});
	}

	bool IsMacroTypeConstraint(std::string_view constraint)
	{
		return constraint == "any" || constraint == "numeric" || constraint == "integer" ||
			constraint == "floating" || constraint == "enum" || constraint == "struct";
	}

	namespace
	{
		constexpr std::size_t MaxMacroDepth = 32;
		constexpr std::size_t MaxMacroRecords = 65536;
		constexpr auto GenericResultLocalKey = "generic_result_local";
		constexpr auto GenericResultStoreKey = "generic_result_store";

		bool Fail(CompileError& error, FunctionId graph, Id node, Id pin, std::string message)
		{
			error = {{graph, node, pin}, std::move(message)};
			return false;
		}

		PinKind Opposite(PinKind kind)
		{
			switch (kind)
			{
			case PinKind::DataIn: return PinKind::DataOut;
			case PinKind::DataOut: return PinKind::DataIn;
			case PinKind::ExecIn: return PinKind::ExecOut;
			case PinKind::ExecOut: return PinKind::ExecIn;
			}
			return kind;
		}

		bool IsBoundary(const Node& node)
		{
			return node.operation == "macro_entry" || node.operation == "macro_exit";
		}

		bool ValidateMacroWires(FunctionId id, const Graph& graph, CompileError& error)
		{
			std::map<Id, std::pair<Id, const Pin*>> endpoints;
			for (const auto& [node_id, node] : graph.nodes)
				for (const auto& [pin_id, pin] : node.pins)
					if (!pin_id || !endpoints.emplace(pin_id, std::pair{node_id, &pin}).second)
						return Fail(error, id, node_id, pin_id, "invalid or duplicate pin ID in macro");
			std::set<Id> single_links;
			for (const auto edge : graph.edges)
			{
				const auto from = endpoints.find(edge.source);
				const auto to = endpoints.find(edge.destination);
				if (from == endpoints.end() || to == endpoints.end())
					return Fail(error, id, 0, edge.destination, "invalid wire endpoint in macro");
				const auto& source = *from->second.second;
				const auto& destination = *to->second.second;
				const bool execution = IsExecPin(source.kind);
				if (!IsOutputPin(source.kind) || IsOutputPin(destination.kind) ||
					execution != IsExecPin(destination.kind) ||
					!single_links.insert(execution ? edge.source : edge.destination).second)
					return Fail(error, id, to->second.first, edge.destination, "invalid wire direction or multiple links in macro");
			}
			return true;
		}

		bool MatchPorts(const Node& node, const detail::MacroDefinition& macro, FunctionId caller, Id node_id,
			std::map<Id, Id>& call_pins, CompileError& error)
		{
			for (const auto& [pin_id, pin] : node.pins)
			{
				if (IsStructFieldPin(pin))
					continue;
				const auto port = ReadPinReference(pin, MacroPortKey);
				const auto expected = macro.ports.find(port);
				if (expected == macro.ports.end() || !call_pins.emplace(port, pin_id).second)
					return Fail(error, caller, node_id, pin_id, "unknown or duplicate macro port");
				const auto& type = expected->second.type;
				const bool matches = IsMacroTypeParameter(type) ?
					pin.type == "?" || IsMacroTypeParameter(pin.type) || ParsePinType(pin.type).has_value() :
					pin.type == type;
				if (pin.kind != expected->second.kind || !matches ||
					(pin.kind != PinKind::DataIn && !pin.default_value.empty()))
					return Fail(error, caller, node_id, pin_id, "macro pin does not match the declared port");
			}
			if (call_pins.size() != macro.ports.size())
				return Fail(error, caller, node_id, 0, "macro call is missing declared ports");
			return true;
		}

		bool Satisfies(ValueType type, std::string_view constraint)
		{
			return constraint == "any" || (constraint == "numeric" && IsNumeric(type)) ||
				(constraint == "integer" && IsInteger(type)) ||
				(constraint == "floating" && (type == ValueType::F32 || type == ValueType::F64)) ||
				(constraint == "enum" && IsEnumType(type)) || (constraint == "struct" && IsStructType(type));
		}

		// Each invocation has independent type variables. Unresolved ports joined
		// by a wire share a type, so chains are solved without depending on node order.
		bool SpecializeCalls(Graph& graph, Id asset, const detail::MacroDefinitions& macros,
			FunctionId caller, Id origin, CompileError& error)
		{
			constexpr auto NoVariable = std::numeric_limits<std::size_t>::max();
			struct Variable
			{
				std::size_t parent;
				std::size_t weight = 1;
				Id node, pin;
				std::string_view name, constraint;
				std::optional<ValueType> type;
			};
			struct Endpoint
			{
				Pin* pin;
				std::size_t variable = NoVariable;
				std::optional<ValueType> concrete;
			};
			std::vector<Variable> variables;
			std::map<Id, Endpoint> endpoints;
			struct GenericResultBinding
			{
				Id local = 0;
				std::size_t variable = NoVariable;
				std::optional<ValueType> concrete;
			};
			std::vector<GenericResultBinding> generic_results;
			const auto fail = [&](const Variable& variable, std::string message) {
				return Fail(error, caller, origin ? origin : variable.node, origin ? 0 : variable.pin,
					std::move(message) + " for " + std::string(variable.name));
			};
			for (auto& [id, node] : graph.nodes)
			{
				for (auto& [pin_id, pin] : node.pins)
					endpoints.emplace(pin_id, Endpoint{&pin, NoVariable, ParsePinType(pin.type)});
				if (node.operation != "macro")
					continue;
				const auto macro = macros.find(ReadGraphCall(node, asset));
				if (macro == macros.end())
					return Fail(error, caller, origin ? origin : id, 0, "unresolved macro");
				std::map<Id, Id> pins;
				if (!MatchPorts(node, macro->second, caller, origin ? origin : id, pins, error))
					return false;
				std::map<std::string_view, std::size_t> instance;
				for (const auto& [port, pin_id] : pins)
				{
					const auto& type = macro->second.ports.at(port).type;
					if (!IsMacroTypeParameter(type))
						continue;
					const auto [binding, added] = instance.emplace(type, variables.size());
					if (added)
						variables.push_back({binding->second, 1, id, pin_id, type, macro->second.parameters.at(type)});
					endpoints.at(pin_id).variable = binding->second;
				}
			}
			const auto read_id = [](std::string_view text, Id& value) {
				const auto end = text.data() + text.size();
				const auto result = std::from_chars(text.data(), end, value);
				return !text.empty() && result.ec == std::errc{} && result.ptr == end;
			};
			for (auto& [node_id, node] : graph.nodes)
			{
				const auto local = node.metadata.find("generic_result");
				if (node.operation != "macro" || local == node.metadata.end())
					continue;
				Id local_id;
				if (!read_id(local->second, local_id) || !local_id)
					return Fail(error, caller, origin ? origin : node_id, 0, "invalid generic result local");
				const auto target = macros.find(ReadGraphCall(node, asset));
				if (target == macros.end())
					return Fail(error, caller, origin ? origin : node_id, 0, "unresolved generic function");
				std::map<Id, Id> call_pins;
				if (!MatchPorts(node, target->second, caller, origin ? origin : node_id, call_pins, error))
					return false;
				const auto result_port = std::ranges::find_if(target->second.ports, [](const auto& port) {
					return port.second.kind == PinKind::DataOut;
				});
				if (result_port == target->second.ports.end())
					return Fail(error, caller, origin ? origin : node_id, 0, "generic function result port is missing");
				const auto call_pin = call_pins.at(result_port->first);
				const auto endpoint = endpoints.find(call_pin);
				if (endpoint == endpoints.end())
					return Fail(error, caller, origin ? origin : node_id, call_pin, "generic result pin is missing");
				GenericResultBinding binding{local_id, endpoint->second.variable, endpoint->second.concrete};
				for (auto& [owner_id, owner] : graph.nodes)
				{
					if (owner_id == local_id && owner.operation == "local")
						for (const auto& [pin_id, pin] : owner.pins)
						{
							auto& local_endpoint = endpoints.at(pin_id);
							local_endpoint.variable = binding.variable;
							if (binding.concrete)
								local_endpoint.concrete = binding.concrete;
						}
					if (owner.operation == "store" && ReadNodeReference(owner, "local") == local_id)
						for (const auto& [pin_id, pin] : owner.pins)
							if (pin.kind == PinKind::DataIn && pin.name == "value")
							{
								auto& store_endpoint = endpoints.at(pin_id);
								store_endpoint.variable = binding.variable;
								if (binding.concrete)
									store_endpoint.concrete = binding.concrete;
							}
				}
				generic_results.push_back(binding);
			}
			if (variables.empty())
				return true;
			const auto root = [&](std::size_t index) {
				while (variables[index].parent != index)
				{
					auto& parent = variables[index].parent;
					parent = variables[parent].parent;
					index = parent;
				}
				return index;
			};
			for (const auto edge : graph.edges)
			{
				const auto from = endpoints.find(edge.source), to = endpoints.find(edge.destination);
				if (from == endpoints.end() || to == endpoints.end())
					continue;
				const auto& a = from->second;
				const auto& b = to->second;
				if (a.variable == NoVariable || b.variable == NoVariable)
					continue;
				auto first = root(a.variable), second = root(b.variable);
				if (first == second)
					continue;
				if (variables[first].weight < variables[second].weight)
					std::swap(first, second);
				variables[second].parent = first;
				variables[first].weight += variables[second].weight;
			}
			for (const auto& [id, endpoint] : endpoints)
			{
				if (endpoint.variable == NoVariable || !endpoint.concrete)
					continue;
				auto& binding = variables[root(endpoint.variable)];
				if (binding.type && binding.type != endpoint.concrete)
					return fail(variables[endpoint.variable], "conflicting explicit macro types");
				binding.type = endpoint.concrete;
			}
			for (const auto edge : graph.edges)
			{
				const auto from = endpoints.find(edge.source), to = endpoints.find(edge.destination);
				if (from == endpoints.end() || to == endpoints.end())
					continue;
				const auto get_type = [&](const Endpoint& endpoint) -> std::optional<ValueType> {
					return endpoint.variable == NoVariable ? endpoint.concrete :
						variables[root(endpoint.variable)].type;
				};
				auto source_type = get_type(from->second);
				auto destination_type = get_type(to->second);
				if (!source_type && destination_type && from->second.variable != NoVariable)
					variables[root(from->second.variable)].type = destination_type;
				else if (source_type && !destination_type && to->second.variable != NoVariable)
					variables[root(to->second.variable)].type = source_type;
				else if (source_type && destination_type && source_type != destination_type &&
					!CanWidenNumeric(*source_type, *destination_type))
					return fail(from->second.variable != NoVariable ? variables[from->second.variable] :
						variables[to->second.variable], "incompatible macro type evidence");
			}
			for (std::size_t index = 0; index < variables.size(); ++index)
			{
				const auto concrete = variables[root(index)].type;
				const auto& variable = variables[index];
				if (!concrete)
					return fail(variable, "cannot infer macro type");
				if (!Satisfies(*concrete, variable.constraint))
					return fail(variable, "macro type " + TypeName(*concrete) + " does not meet the " +
						std::string(variable.constraint) + " constraint");
			}
			for (const auto& [id, endpoint] : endpoints)
				if (endpoint.variable != NoVariable)
					endpoint.pin->type = TypeName(*variables[root(endpoint.variable)].type);
			for (const auto& binding : generic_results)
			{
				const auto type = binding.variable == NoVariable ? binding.concrete : variables[root(binding.variable)].type;
				if (!type)
					return Fail(error, caller, origin ? origin : binding.local, 0, "cannot infer generic function result");
				for (auto& [node_id, node] : graph.nodes)
				{
					if (node_id == binding.local && node.operation == "local")
						for (auto& [pin_id, pin] : node.pins)
						{
							pin.type = TypeName(*type);
							if (pin.kind == PinKind::DataIn && pin.name == "initial")
								pin.default_value = IsEnumType(*type) || IsStructType(*type) || *type == ValueType::String ? "" :
									*type == ValueType::Bool ? "false" : "0";
						}
					if (node.operation == "store" && ReadNodeReference(node, "local") == binding.local)
						for (auto& [pin_id, pin] : node.pins)
							if (pin.kind == PinKind::DataIn && pin.name == "value")
								pin.type = TypeName(*type);
				}
			}
			return true;
		}
	}

	bool DescribeMacro(const Source& asset, Id graph_id, std::map<Id, Pin>& ports, CompileError& error)
	{
		const FunctionId id{asset.id, graph_id};
		const auto found = asset.graphs.find(graph_id);
		if (found == asset.graphs.end() || found->second.kind != GraphKind::Macro)
			return Fail(error, id, 0, 0, "select a macro graph");
		bool entry = false, exit = false;
		bool exec_in = false, exec_out = false;
		std::set<std::pair<PinKind, std::string_view>> names;
		std::map<Id, Pin> signature;
		for (const auto& [node_id, node] : found->second.nodes)
		{
			if (node.operation == "entry" || node.operation == "return")
				return Fail(error, id, node_id, 0, "use macro boundaries in a macro graph");
			if (!IsBoundary(node))
				continue;
			const bool incoming = node.operation == "macro_entry";
			bool& seen = incoming ? entry : exit;
			if (seen)
				return Fail(error, id, node_id, 0, "duplicate macro boundary");
			seen = true;
			for (const auto& [pin_id, pin] : node.pins)
			{
				const bool exec = IsExecPin(pin.kind);
				const auto type = exec ? std::optional<ValueType>{} : ParsePinType(pin.type);
				if (!pin_id || pin.name.empty() || IsOutputPin(pin.kind) != incoming ||
					IsStructFieldPin(pin) || (exec ? !pin.type.empty() : !type && !IsMacroTypeParameter(pin.type)))
					return Fail(error, id, node_id, pin_id, "invalid typed macro boundary port");
				auto initial = pin.default_value;
				if (const auto value = pin.metadata.find(ParameterDefaultKey); value != pin.metadata.end())
				{
					if (exec || !incoming || (type && !ValidPinLiteral(*type, value->second)))
						return Fail(error, id, node_id, pin_id, "invalid macro input default");
					initial = value->second;
				}
				if ((incoming || exec) && !pin.default_value.empty())
					return Fail(error, id, node_id, pin_id, "unexpected literal on macro boundary");
				if (exec)
					(incoming ? exec_in : exec_out) = true;
				const auto direction = Opposite(pin.kind);
				if (!names.emplace(direction, pin.name).second ||
					!signature.emplace(pin_id, Pin{direction, pin.name, pin.type, std::move(initial), {}}).second)
					return Fail(error, id, node_id, pin_id, "duplicate macro port name or ID");
			}
		}
		if (!entry || !exit || signature.empty() || exec_in != exec_out)
			return Fail(error, id, 0, 0, "macro requires entry and exit boundaries with paired execution directions");
		ports = std::move(signature);
		return true;
	}

	namespace detail
	{
		bool PrepareGenericFunctions(std::span<const Source* const> input, std::vector<Source>& sources,
			CompileError& error)
		{
			sources.clear();
			std::set<Id> source_ids;
			bool has_generic_function = false;
			for (const auto* source : input)
			{
				if (!source || !source->id || !source_ids.insert(source->id).second)
					return Fail(error, {}, 0, 0, "invalid or duplicate generic source asset");
				for (const auto& [graph_id, graph] : source->graphs)
				{
					if (graph.kind != GraphKind::Function)
						continue;
					for (const auto& [node_id, node] : graph.nodes)
						if (node.operation == "entry" || node.operation == "return")
							for (const auto& [pin_id, pin] : node.pins)
								has_generic_function |= IsMacroTypeParameter(pin.type);
				}
			}
			if (!has_generic_function)
				return true;

			sources.reserve(input.size());
			std::map<Id, std::size_t> source_indices;
			for (const auto* source : input)
			{
				source_indices.emplace(source->id, sources.size());
				sources.push_back(*source);
			}
			const auto read_number = [](std::string_view text, Id& value) {
				const auto end = text.data() + text.size();
				const auto result = std::from_chars(text.data(), end, value);
				return !text.empty() && result.ec == std::errc{} && result.ptr == end;
			};
			std::set<FunctionId> generic_functions;
			for (auto& source : sources)
				for (auto& [id, graph] : source.graphs)
				{
					if (graph.kind != GraphKind::Function)
						continue;
					bool generic = false;
					for (const auto& [node_id, node] : graph.nodes)
						if (node.operation == "entry" || node.operation == "return")
							for (const auto& [pin_id, pin] : node.pins)
								generic |= IsMacroTypeParameter(pin.type);
					if (!generic)
						continue;
					for (auto& [node_id, node] : graph.nodes)
					{
						if (node.operation == "entry")
							node.operation = "macro_entry";
						else if (node.operation == "return")
							node.operation = "macro_exit";
					}
					graph.kind = GraphKind::Macro;
					generic_functions.insert({source.id, id});
				}
			if (generic_functions.empty())
				return true;

			for (auto& source : sources)
			{
				Id next_id = 1;
				const auto reserve_id = [&](Id id) {
					if (id >= next_id)
						next_id = id == std::numeric_limits<Id>::max() ? id : id + 1;
				};
				for (const auto& [graph_id, graph] : source.graphs)
				{
					reserve_id(graph_id);
					for (const auto& [node_id, node] : graph.nodes)
					{
						reserve_id(node_id);
						for (const auto& [pin_id, pin] : node.pins)
							reserve_id(pin_id);
					}
				}
				const auto allocate = [&]() -> Id {
					if (next_id == 0 || next_id == std::numeric_limits<Id>::max())
						return 0;
					return next_id++;
				};
				for (auto& [graph_id, graph] : source.graphs)
					for (auto& [node_id, call] : graph.nodes)
					{
						if (call.operation != "call" && call.operation != "try_call")
							continue;
						const auto target = ReadGraphCall(call, source.id);
						if (!generic_functions.contains(target))
							continue;
						if (call.operation == "try_call")
							return Fail(error, {source.id, graph_id}, node_id, 0,
								"recoverable calls do not support generic function targets");
						const auto target_source = source_indices.find(target.asset);
						if (target_source == source_indices.end())
							return Fail(error, {source.id, graph_id}, node_id, 0, "generic function asset is unavailable");
						auto& definition_asset = sources[target_source->second];
						const auto definition = definition_asset.graphs.find(target.graph);
						if (definition == definition_asset.graphs.end() || definition->second.kind != GraphKind::Macro)
							return Fail(error, {source.id, graph_id}, node_id, 0, "generic function definition is unavailable");
						std::map<Id, Pin> ports;
						if (!DescribeMacro(definition_asset, target.graph, ports, error))
							return false;

						std::map<Id, std::string> argument_names;
						std::set<std::size_t> parameter_indices;
						std::size_t entry_execution_pins = 0, exit_execution_pins = 0, return_value_pins = 0;
						for (const auto& [boundary_id, boundary] : definition->second.nodes)
						{
							if (boundary.operation == "macro_entry")
							{
								for (const auto& [pin_id, pin] : boundary.pins)
								{
									if (pin.kind == PinKind::ExecOut)
										++entry_execution_pins;
									if (pin.kind != PinKind::DataOut)
										continue;
									const auto index = pin.metadata.find("index");
									Id parsed;
									if (index == pin.metadata.end() || !read_number(index->second, parsed) || parsed >= std::numeric_limits<std::size_t>::max() ||
										!parameter_indices.insert(static_cast<std::size_t>(parsed)).second)
										return Fail(error, target, boundary_id, pin_id, "generic parameters require unique contiguous indices");
									argument_names.emplace(pin_id, "arg" + std::to_string(parsed));
								}
							}
							else if (boundary.operation == "macro_exit")
								for (const auto& [pin_id, pin] : boundary.pins)
								{
									if (pin.kind == PinKind::ExecIn)
										++exit_execution_pins;
									if (pin.kind == PinKind::DataIn)
										++return_value_pins;
								}
						}
						if (entry_execution_pins != 1 || exit_execution_pins != 1 || return_value_pins > 1 ||
							(!parameter_indices.empty() && *parameter_indices.rbegin() != parameter_indices.size() - 1))
							return Fail(error, target, 0, 0,
								"generic functions require one execution entry, one return and contiguous parameters");

						std::map<Id, Pin> macro_pins;
						std::set<Id> consumed_call_pins;
						Id return_pin = 0, call_exec_out = 0, call_exec_in = 0;
						for (const auto& [port, declaration] : ports)
						{
							Id pin_id = 0;
							const Pin* prior = nullptr;
							if (declaration.kind == PinKind::DataIn)
							{
								const auto name = argument_names.find(port);
								if (name == argument_names.end())
									return Fail(error, target, node_id, port, "generic argument index is missing");
								const auto found = std::ranges::find_if(call.pins, [&](const auto& entry) {
									return entry.second.kind == PinKind::DataIn && entry.second.name == name->second;
								});
								if (found == call.pins.end())
									return Fail(error, {source.id, graph_id}, node_id, 0, "generic call argument is missing");
								pin_id = found->first;
								prior = &found->second;
							}
							else if (declaration.kind == PinKind::ExecIn || declaration.kind == PinKind::ExecOut)
							{
								const auto kind = declaration.kind;
								const auto name = declaration.kind == PinKind::ExecIn ? "in" : "then";
								const auto found = std::ranges::find_if(call.pins, [&](const auto& entry) {
									return entry.second.kind == kind && entry.second.name == name;
								});
								if (found == call.pins.end())
									return Fail(error, {source.id, graph_id}, node_id, 0, "generic call execution port is missing");
								pin_id = found->first;
								prior = &found->second;
								if (kind == PinKind::ExecIn)
									call_exec_in = pin_id;
								else
									call_exec_out = pin_id;
							}
							else if (declaration.kind == PinKind::DataOut)
							{
								pin_id = allocate();
								if (!pin_id)
									return Fail(error, {source.id, graph_id}, node_id, 0, "generic call ID space exhausted");
								return_pin = pin_id;
							}
							if (prior && !consumed_call_pins.insert(pin_id).second)
								return Fail(error, {source.id, graph_id}, node_id, pin_id, "duplicate generic call pin");
							Pin pin = prior ? *prior : Pin{PinKind::DataOut, declaration.name, IsMacroTypeParameter(declaration.type) ? "?" : declaration.type, {}, {}};
							pin.name = declaration.name;
							if (IsMacroTypeParameter(declaration.type))
							{
								if (prior && ParsePinType(prior->type))
									pin.type = prior->type;
								else if (!prior || prior->type == "?" || IsMacroTypeParameter(prior->type))
									pin.type = prior ? prior->type : "?";
								else
									return Fail(error, {source.id, graph_id}, node_id, pin_id, "invalid generic call pin type");
							}
							else
							{
								if (prior && prior->type != declaration.type)
									return Fail(error, {source.id, graph_id}, node_id, pin_id,
										"generic call pin disagrees with the fixed function type");
								pin.type = declaration.type;
							}
							pin.metadata[MacroPortKey] = std::to_string(port);
							if (!macro_pins.emplace(pin_id, std::move(pin)).second)
								return Fail(error, {source.id, graph_id}, node_id, pin_id, "duplicate generic call pin");
						}
						if (macro_pins.size() != ports.size() || !call_exec_in || !call_exec_out || consumed_call_pins.size() != call.pins.size())
							return Fail(error, {source.id, graph_id}, node_id, 0, "generic call pins do not match the definition");

						Id generic_result = 0;
						if (const auto result = call.metadata.find("result"); result != call.metadata.end() && !read_number(result->second, generic_result))
							return Fail(error, {source.id, graph_id}, node_id, 0, "invalid generic call result reference");
						if ((return_pin != 0) != (generic_result != 0))
							return Fail(error, {source.id, graph_id}, node_id, 0, "generic return value requires its result local");
						if (generic_result)
						{
							const auto local = graph.nodes.find(generic_result);
							if (local == graph.nodes.end() || local->second.operation != "local")
								return Fail(error, {source.id, graph_id}, node_id, 0, "generic result must reference a local");
							local->second.metadata[GenericResultLocalKey] = "1";
						}

						Node expanded{"macro", {}, call.metadata};
						expanded.metadata.erase("result");
						if (generic_result)
							expanded.metadata["generic_result"] = std::to_string(generic_result);
						expanded.pins = std::move(macro_pins);
						const Id value_store_node = generic_result ? allocate() : 0;
						const Id store_exec_in = value_store_node ? allocate() : 0;
						const Id store_value = value_store_node ? allocate() : 0;
						const Id store_exec_out = value_store_node ? allocate() : 0;
						if (value_store_node && (!store_exec_in || !store_value || !store_exec_out))
							return Fail(error, {source.id, graph_id}, node_id, 0, "generic result store ID space exhausted");
						call = std::move(expanded);
						if (value_store_node)
						{
							const auto return_type = call.pins.at(return_pin).type;
							Node store{"store",
									   {{store_exec_in, Pin{PinKind::ExecIn, "in", {}, {}, {}}},
										{store_value, Pin{PinKind::DataIn, "value", return_type, {}, {}}},
										{store_exec_out, Pin{PinKind::ExecOut, "then", {}, {}, {}}}},
								   {{"local", std::to_string(generic_result)}, {GenericResultStoreKey, "1"}}};
							graph.nodes.emplace(value_store_node, std::move(store));
							for (auto& edge : graph.edges)
								if (edge.source == call_exec_out)
									edge.source = store_exec_out;
							graph.edges.push_back({call_exec_out, store_exec_in});
							graph.edges.push_back({return_pin, store_value});
						}
					}
			}
			return true;
		}
		bool HasMacroCalls(const Graph& graph)
		{
			return std::ranges::any_of(graph.nodes, [](const auto& entry) { return entry.second.operation == "macro"; });
		}

		bool LoadMacros(std::span<const Source* const> assets, MacroDefinitions& macros, CompileError& error)
		{
			for (const auto* asset : assets)
				for (const auto& [id, graph] : asset->graphs)
				{
					if (graph.kind != GraphKind::Macro)
						continue;
					const FunctionId key{asset->id, id};
					auto& macro = macros[key];
					macro.graph = &graph;
					if (!DescribeMacro(*asset, id, macro.ports, error) || !ValidateMacroWires(key, graph, error))
						return false;
					for (const auto& [port, pin] : macro.ports)
						if (IsMacroTypeParameter(pin.type))
							macro.parameters.try_emplace(pin.type, "any");
					for (const auto& [name, value] : graph.metadata)
					{
						if (!name.starts_with(MacroConstraintPrefix))
							continue;
						const auto parameter = macro.parameters.find("$" + name.substr(MacroConstraintPrefix.size()));
						if (parameter == macro.parameters.end() || !IsMacroTypeConstraint(value))
							return Fail(error, key, 0, 0, "unknown macro type parameter or constraint " + name);
						parameter->second = value;
					}
					for (const auto& [node_id, node] : graph.nodes)
						for (const auto& [pin_id, pin] : node.pins)
							if ((pin.type.starts_with('$') && !macro.parameters.contains(pin.type)) ||
								(pin.type == "?" && node.operation != "macro" &&
									!(node.operation == "local" && node.metadata.contains(GenericResultLocalKey)) &&
									!(node.operation == "store" && node.metadata.contains(GenericResultStoreKey))))
								return Fail(error, key, node_id, pin_id, "undeclared macro type parameter");
				}
			std::set<FunctionId> active, done;
			const auto visit = [&](auto&& self, FunctionId id) -> bool {
				active.insert(id);
				for (const auto& [node_id, node] : macros.at(id).graph->nodes)
				{
					if (node.operation != "macro")
						continue;
					const auto target = ReadGraphCall(node, id.asset);
					const auto macro = macros.find(target);
					if (macro == macros.end())
						return Fail(error, id, node_id, 0, "unresolved macro");
					if (active.contains(target))
						return Fail(error, id, node_id, 0, "recursive macro expansion");
					std::map<Id, Id> ports;
					if (!MatchPorts(node, macro->second, id, node_id, ports, error))
						return false;
					if (!done.contains(target))
					{
						if (active.size() >= MaxMacroDepth)
							return Fail(error, id, node_id, 0, "macro expansion exceeds nesting limit");
						if (!self(self, target))
							return false;
					}
				}
				active.erase(id);
				done.insert(id);
				return true;
			};
			for (const auto& [id, macro] : macros)
				if (!done.contains(id) && !visit(visit, id))
					return false;
			return true;
		}

		bool ExpandMacroCalls(Graph& graph, FunctionId caller, const MacroDefinitions& macros,
			std::map<Id, Id>& node_origins, std::map<Id, Id>& pin_origins, CompileError& error)
		{
			if (!SpecializeCalls(graph, caller.asset, macros, caller, 0, error))
				return false;
			std::set<Id> used;
			std::vector<Id> calls;
			for (const auto& [id, node] : graph.nodes)
			{
				used.insert(id);
				if (node.operation == "macro")
					calls.push_back(id);
				for (const auto& [pin, spec] : node.pins)
					used.insert(pin);
			}
			for (const auto edge : graph.edges)
			{
				used.insert(edge.source);
				used.insert(edge.destination);
			}
			Id candidate = std::numeric_limits<Id>::max();
			std::size_t records = 0;
			const auto allocate = [&](std::map<Id, Id>& origins, Id authored) {
				++records;
				while (used.contains(candidate))
					--candidate;
				const auto id = candidate--;
				origins.emplace(id, authored);
				return id;
			};
			const auto expand = [&](auto&& self, Id call_id, Id source_asset, Id origin, std::size_t depth) -> bool {
				auto call = graph.nodes.extract(call_id);
				const auto target = ReadGraphCall(call.mapped(), source_asset);
				const auto found = macros.find(target);
				if (found == macros.end())
					return Fail(error, caller, origin, 0, "unresolved macro");
				if (depth > MaxMacroDepth)
					return Fail(error, caller, origin, 0, "macro expansion exceeds nesting limit");
				const auto& macro = found->second;
				std::size_t needed = macro.ports.size() * 2;
				for (const auto& [id, node] : macro.graph->nodes)
					if (!IsBoundary(node))
						needed += node.pins.size() + 1;
				if (needed > MaxMacroRecords - records)
					return Fail(error, caller, origin, 0, "macro expansion exceeds record budget");

				std::map<Id, Id> call_pins;
				if (!MatchPorts(call.mapped(), macro, caller, origin, call_pins, error))
					return false;

				const Graph* body = macro.graph;
				Graph specialized;
				if (!macro.parameters.empty() || HasMacroCalls(*body))
				{
					std::map<std::string_view, std::string_view> types;
					for (const auto& [port, pin] : macro.ports)
						if (IsMacroTypeParameter(pin.type))
							types.try_emplace(pin.type, call.mapped().pins.at(call_pins.at(port)).type);
					specialized = *body;
					for (auto& [node_id, node] : specialized.nodes)
						for (auto& [pin_id, pin] : node.pins)
							if (const auto type = types.find(pin.type); type != types.end())
								pin.type = type->second;
					if (!SpecializeCalls(specialized, target.asset, macros, caller, origin, error))
						return false;
					body = &specialized;
				}
				std::map<Id, Id> nodes, endpoints, adapters;
				for (const auto& [port, pin] : macro.ports)
				{
					const auto external = call_pins.at(port);
					const auto external_origin = pin_origins.contains(external) ? pin_origins.at(external) : external;
					const auto internal = allocate(pin_origins, external_origin);
					const auto adapter_id = allocate(node_origins, origin);
					const bool exec = IsExecPin(pin.kind);
					const bool output = IsOutputPin(pin.kind);
					const auto in = output ? internal : external;
					const auto out = output ? external : internal;
					const auto& caller_pin = call.mapped().pins.at(external);
					const auto& literal = caller_pin.default_value;
					Node adapter{exec ? "exec_reroute" : "reroute"};
					adapter.pins.emplace(in, Pin{exec ? PinKind::ExecIn : PinKind::DataIn, exec ? "in" : "input", caller_pin.type,
						output || literal.empty() ? pin.default_value : literal});
					adapter.pins.emplace(out, Pin{exec ? PinKind::ExecOut : PinKind::DataOut, exec ? "then" : "value", caller_pin.type});
					endpoints.emplace(port, internal);
					graph.nodes.emplace(adapter_id, std::move(adapter));
					adapters.emplace(external, adapter_id);
				}
				for (const auto& [id, pin] : call.mapped().pins)
				{
					if (!IsStructFieldPin(pin))
						continue;
					// Keep expanded fields on the adapter carrying their root port.
					auto parent = ReadPinReference(pin, StructParentKey);
					std::size_t levels = 0;
					while (call.mapped().pins.contains(parent) && IsStructFieldPin(call.mapped().pins.at(parent)) &&
						levels++ < MaxStructDepth)
						parent = ReadPinReference(call.mapped().pins.at(parent), StructParentKey);
					const auto adapter = adapters.find(parent);
					if (adapter == adapters.end())
						return Fail(error, caller, origin, id, "invalid expanded macro pin parent");
					graph.nodes.at(adapter->second).pins.emplace(id, pin);
				}

				for (const auto& [id, node] : body->nodes)
					if (!IsBoundary(node))
					{
						nodes.emplace(id, allocate(node_origins, origin));
						for (const auto& [pin_id, pin] : node.pins)
							endpoints.emplace(pin_id, allocate(pin_origins, 0));
					}
				for (const auto& [old_id, id] : nodes)
				{
					const auto& original = body->nodes.at(old_id);
					Node cloned{original.operation, {}, original.metadata};
					if ((cloned.operation == "call" || cloned.operation == "try_call") && !cloned.metadata.contains("asset"))
						cloned.metadata["asset"] = std::to_string(target.asset);
					if (target.asset != caller.asset && (cloned.operation == "member_get" || cloned.operation == "member_set"))
						return Fail(error, caller, origin, 0, "macro cannot access instance members from another asset");
					for (const auto* key : {"local", "result", "generic_result"})
						if (cloned.metadata.contains(key))
						{
							const auto local = nodes.find(ReadNodeReference(original, key));
							if (local == nodes.end() || body->nodes.at(local->first).operation != "local")
								return Fail(error, caller, origin, 0, "macro local reference must target a local in its definition");
							cloned.metadata[key] = std::to_string(local->second);
						}
					for (const auto& [pin_id, pin] : original.pins)
					{
						auto& copy = cloned.pins.emplace(endpoints.at(pin_id), pin).first->second;
						if (copy.metadata.contains(StructParentKey))
						{
							const auto parent = endpoints.find(ReadPinReference(pin, StructParentKey));
							if (parent == endpoints.end())
								return Fail(error, caller, origin, 0, "invalid expanded pin parent in macro");
							copy.metadata[StructParentKey] = std::to_string(parent->second);
						}
					}
					graph.nodes.emplace(id, std::move(cloned));
				}
				for (const auto edge : body->edges)
					graph.edges.push_back({endpoints.at(edge.source), endpoints.at(edge.destination)});
				for (const auto& [old_id, id] : nodes)
					if (graph.nodes.at(id).operation == "macro" && !self(self, id, target.asset, origin, depth + 1))
						return false;
				return true;
			};
			for (const auto id : calls)
				if (!expand(expand, id, caller.asset, id, 1))
					return false;
			return true;
		}
	}
}
