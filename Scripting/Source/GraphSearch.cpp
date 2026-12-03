#include "GraphSearch.h"

#include <algorithm>
#include <charconv>

namespace bitforge::scripting
{
	Id ReadNodeReference(const Node& node, const char* key)
	{
		const auto found = node.metadata.find(key);
		if (found == node.metadata.end())
			return 0;
		const auto& text = found->second;
		Id result = 0;
		const auto end = text.data() + text.size();
		const auto parsed = std::from_chars(text.data(), end, result);
		return parsed.ec == std::errc{} && parsed.ptr == end ? result : 0;
	}

	FunctionId ReadGraphCall(const Node& node, Id source_asset)
	{
		return {node.metadata.contains("asset") ? ReadNodeReference(node, "asset") : source_asset,
			ReadNodeReference(node, "graph")};
	}

	std::vector<GraphHit> FindGraphText(const Source& source, std::string_view query, std::size_t limit)
	{
		std::vector<GraphHit> hits;
		if (query.empty() || limit == 0)
			return hits;
		const auto fold = [](char value)
		{
			return value >= 'A' && value <= 'Z' ? value + ('a' - 'A') : value;
		};
		const auto match = [&](GraphHitKind kind, SourceLocation location, Id member, const std::string& label)
		{
			if (hits.size() < limit && std::search(label.begin(), label.end(), query.begin(), query.end(),
				[&](char a, char b) { return fold(a) == fold(b); }) != label.end())
				hits.push_back({kind, location, member, label});
		};
		match(GraphHitKind::Asset, {{source.id, 0}, 0, 0}, 0, source.name);
		for (const auto& [id, member] : source.members)
		{
			if (hits.size() == limit)
				return hits;
			match(GraphHitKind::Member, {{source.id, 0}, 0, 0}, id, member.name);
		}
		for (const auto& [graph_id, graph] : source.graphs)
		{
			if (hits.size() == limit)
				return hits;
			const FunctionId function{source.id, graph_id};
			match(GraphHitKind::Graph, {function, 0, 0}, 0, graph.name);
			for (const auto& [node_id, node] : graph.nodes)
			{
				if (hits.size() == limit)
					return hits;
				match(GraphHitKind::Node, {function, node_id, 0}, 0, node.operation);
				for (const auto& [pin_id, pin] : node.pins)
				{
					if (hits.size() == limit)
						return hits;
					match(GraphHitKind::Pin, {function, node_id, pin_id}, 0, pin.name);
				}
			}
		}
		return hits;
	}

	std::vector<GraphHit> FindGraphReferences(const Source& source, GraphSymbol symbol, std::size_t limit)
	{
		std::vector<GraphHit> hits;
		if (limit == 0 || symbol.asset == 0 || symbol.id == 0 || (symbol.kind == GraphSymbolKind::Member && symbol.asset != source.id))
			return hits;
		for (const auto& [graph_id, graph] : source.graphs)
		{
			for (const auto& [node_id, node] : graph.nodes)
			{
				if (hits.size() == limit)
					return hits;
				const bool graph_reference = symbol.kind == GraphSymbolKind::Graph &&
					(node.operation == "call" || node.operation == "try_call" || node.operation == "macro") &&
					ReadGraphCall(node, source.id) == FunctionId{symbol.asset, symbol.id};
				const bool member_reference = symbol.kind == GraphSymbolKind::Member &&
					(node.operation == "member_get" || node.operation == "member_set") &&
					ReadNodeReference(node, "member") == symbol.id;
				if (graph_reference || member_reference)
					hits.push_back({GraphHitKind::Reference, {{source.id, graph_id}, node_id, 0},
						member_reference ? symbol.id : 0, node.operation});
			}
		}
		return hits;
	}

	std::string_view GraphHitKindName(GraphHitKind kind)
	{
		switch (kind)
		{
		case GraphHitKind::Asset: return "asset";
		case GraphHitKind::Graph: return "graph";
		case GraphHitKind::Member: return "member";
		case GraphHitKind::Node: return "node";
		case GraphHitKind::Pin: return "pin";
		case GraphHitKind::Reference: return "reference";
		}
		return {};
	}
}
