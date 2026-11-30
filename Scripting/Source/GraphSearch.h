#pragma once

#include "Execution.h"
#include "GraphSource.h"

#include <limits>
#include <string_view>

namespace bitforge::scripting
{
	enum class GraphHitKind { Asset, Graph, Member, Node, Pin, Reference };

	struct GraphHit
	{
		GraphHitKind kind;
		SourceLocation location;
		Id member = 0;
		std::string label;
	};

	enum class GraphSymbolKind { Graph, Member };
	struct GraphSymbol
	{
		GraphSymbolKind kind;
		Id asset;
		Id id;
	};

	// Reference decoding is shared with semantic compilation. Invalid or
	// missing numeric references return zero. Graph calls default to their own asset.
	Id ReadNodeReference(const Node& node, const char* key);
	FunctionId ReadGraphCall(const Node& node, Id source_asset);

	// Source-only queries. Hits are returned in stable ID order and own their labels.
	// ASCII letters match without case. Other bytes compare exactly.
	std::vector<GraphHit> FindGraphText(const Source& source, std::string_view query,
		std::size_t limit = std::numeric_limits<std::size_t>::max());
	std::vector<GraphHit> FindGraphReferences(const Source& source, GraphSymbol symbol,
		std::size_t limit = std::numeric_limits<std::size_t>::max());
	std::string_view GraphHitKindName(GraphHitKind kind);
}
