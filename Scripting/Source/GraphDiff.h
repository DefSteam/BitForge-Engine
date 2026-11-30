#pragma once

#include "GraphSource.h"
#include "Execution.h"

#include <optional>
#include <string_view>

namespace bitforge::scripting
{
	enum class GraphChangeKind { Added, Removed, Modified };
	enum class GraphChangeRecord { Asset, Member, Graph, Node, Pin, Edge };

	struct GraphChange
	{
		GraphChangeKind kind;
		GraphChangeRecord record;
		SourceLocation location;
		Id member = 0;
		Edge edge;
		std::string field;
		std::optional<std::string> before;
		std::optional<std::string> after;
	};

	// Compare graph source records without compiling. Edge order and formatting have no effect.
	// Added or removed records summarize their entire subtree. A changed asset ID is a replacement.
	std::vector<GraphChange> DiffGraphSources(const Source& before, const Source& after);
	std::string_view GraphChangeName(GraphChangeKind kind);
	std::string_view GraphChangeName(GraphChangeRecord record);
}
