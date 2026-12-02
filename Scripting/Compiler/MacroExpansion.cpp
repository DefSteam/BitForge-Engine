#include "MacroExpansion.h"
#include "GraphSearch.h"

#include <algorithm>
#include <limits>
#include <set>

namespace bitforge::scripting
{
	namespace
	{
		constexpr std::size_t MaxMacroDepth = 32;
		constexpr std::size_t MaxMacroRecords = 65536;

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
				if (pin.kind != expected->second.kind || pin.type != expected->second.type ||
					(pin.kind != PinKind::DataIn && !pin.default_value.empty()))
					return Fail(error, caller, node_id, pin_id, "macro pin does not match the declared port");
			}
			if (call_pins.size() != macro.ports.size())
				return Fail(error, caller, node_id, 0, "macro call is missing declared ports");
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
					IsStructFieldPin(pin) || (exec ? !pin.type.empty() : !type))
					return Fail(error, id, node_id, pin_id, "invalid typed macro boundary port");
				auto initial = pin.default_value;
				if (const auto value = pin.metadata.find(ParameterDefaultKey); value != pin.metadata.end())
				{
					if (exec || !incoming || !ValidPinLiteral(*type, value->second))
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
					const auto& literal = call.mapped().pins.at(external).default_value;
					Node adapter{exec ? "exec_reroute" : "reroute"};
					adapter.pins.emplace(in, Pin{exec ? PinKind::ExecIn : PinKind::DataIn, exec ? "in" : "input", pin.type,
						output || literal.empty() ? pin.default_value : literal});
					adapter.pins.emplace(out, Pin{exec ? PinKind::ExecOut : PinKind::DataOut, exec ? "then" : "value", pin.type});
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

				for (const auto& [id, node] : macro.graph->nodes)
					if (!IsBoundary(node))
					{
						nodes.emplace(id, allocate(node_origins, origin));
						for (const auto& [pin_id, pin] : node.pins)
							endpoints.emplace(pin_id, allocate(pin_origins, 0));
					}
				for (const auto& [old_id, id] : nodes)
				{
					const auto& original = macro.graph->nodes.at(old_id);
					Node cloned{original.operation, {}, original.metadata};
					if (cloned.operation == "call" && !cloned.metadata.contains("asset"))
						cloned.metadata["asset"] = std::to_string(target.asset);
					if (target.asset != caller.asset && (cloned.operation == "member_get" || cloned.operation == "member_set"))
						return Fail(error, caller, origin, 0, "macro cannot access instance members from another asset");
					for (const auto* key : {"local", "result"})
						if (cloned.metadata.contains(key))
						{
							const auto local = nodes.find(ReadNodeReference(original, key));
							if (local == nodes.end() || macro.graph->nodes.at(local->first).operation != "local")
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
				for (const auto edge : macro.graph->edges)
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
