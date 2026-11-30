#pragma once

#include "GraphDiff.h"

#include <functional>

namespace bitforge::scripting
{
	enum class GraphMergePreference { None, Ours, Theirs, DropConnection };

	struct GraphMergeConflict
	{
		GraphChangeRecord record = GraphChangeRecord::Asset;
		SourceLocation location;
		Id member = 0;
		Edge edge;
		std::string field;
		std::optional<std::string> base;
		std::optional<std::string> ours;
		std::optional<std::string> theirs;
		std::string reason;
		bool can_choose_side = false;
		bool can_drop_connection = false;

		bool SameField(const GraphMergeConflict& other) const;
	};

	struct GraphMergeResult
	{
		std::optional<Source> source;
		std::vector<GraphMergeConflict> conflicts;
	};

	using GraphConflictResolver = std::function<GraphMergePreference(const GraphMergeConflict&)>;

	struct GraphLayoutMergeResult
	{
		std::optional<Layout> layout;
		std::vector<GraphMergeConflict> conflicts;
	};

	struct GraphLayoutInput
	{
		const Source& source;
		const Layout& layout;
	};

	// Compare three structurally valid revisions of the same asset, using stable
	// IDs. Favoring one side resolves overlapping source edits only. The
	// resulting graph still has to pass source-format integrity checks.
	// A resolver may explicitly drop a connection with invalid endpoints.
	GraphMergeResult MergeGraphSources(const Source& base, const Source& ours, const Source& theirs,
		GraphMergePreference preference = GraphMergePreference::None, const GraphConflictResolver& resolve = {});

	// Reconcile explicit positions for nodes present in the merged logic.
	// A missing position represents the canvas's default placement.
	GraphLayoutMergeResult MergeGraphLayouts(const Source& merged, GraphLayoutInput base, GraphLayoutInput ours,
		GraphLayoutInput theirs, const GraphConflictResolver& resolve = {});
}
