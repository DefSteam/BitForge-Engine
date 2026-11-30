#include "GraphMerge.h"

#include <algorithm>
#include <set>
#include <sstream>
#include <type_traits>
#include <utility>

namespace bitforge::scripting
{
	namespace
	{
		template<typename T>
		bool Equal(const T* left, const T* right)
		{
			return left == right || (left && right && *left == *right);
		}

		template<typename Map, typename Combine>
		Map MergeMap(const Map& base, const Map& ours, const Map& theirs, Combine combine)
		{
			std::set<typename Map::key_type> keys;
			for (const auto* map : {&base, &ours, &theirs})
				for (const auto& [key, value] : *map)
					keys.insert(key);
			const auto find = [](const Map& map, const auto& key) -> const typename Map::mapped_type*
			{
				const auto item = map.find(key);
				return item == map.end() ? nullptr : &item->second;
			};
			Map result;
			for (const auto& key : keys)
				if (auto value = combine(key, find(base, key), find(ours, key), find(theirs, key)))
					result.emplace(key, std::move(*value));
			return result;
		}

		struct Merge
		{
			GraphMergePreference preference;
			const GraphConflictResolver& resolve;
			std::vector<GraphMergeConflict> conflicts;

			template<typename T, typename Describe>
			const T* Choose(GraphMergeConflict site, std::string_view field, const T* base, const T* ours,
				const T* theirs, Describe describe, std::string_view reason)
			{
				if (Equal(ours, theirs) || Equal(base, theirs))
					return ours;
				if (Equal(base, ours))
					return theirs;
				if (preference == GraphMergePreference::Theirs)
					return theirs;
				if (preference == GraphMergePreference::Ours)
					return ours;

				const auto render = [&](const T* value) -> std::optional<std::string>
				{
					return value ? std::optional<std::string>(describe(*value)) : std::nullopt;
				};
				site.field = field;
				site.base = render(base);
				site.ours = render(ours);
				site.theirs = render(theirs);
				site.reason = reason;
				site.can_choose_side = true;
				if (resolve)
				{
					const auto choice = resolve(site);
					if (choice == GraphMergePreference::Theirs)
						return theirs;
					if (choice == GraphMergePreference::Ours)
						return ours;
				}
				conflicts.push_back(std::move(site));
				return ours;
			}

			template<typename T>
			T Field(const GraphMergeConflict& site, std::string_view field, const T& base, const T& ours, const T& theirs)
			{
				const auto describe = [](const T& value) -> std::string_view
				{
					if constexpr (std::is_enum_v<T>)
						return SourceKindName(value);
					else
						return value;
				};
				return *Choose(site, field, &base, &ours, &theirs, describe, "both revisions changed this field");
			}

			template<typename T, typename Describe, typename Combine>
			std::optional<T> Record(const GraphMergeConflict& site, const T* base, const T* ours, const T* theirs,
				Describe describe, Combine combine)
			{
				if (base && ours && theirs)
				{
					if (*ours == *theirs || *base == *theirs)
						return *ours;
					if (*base == *ours)
						return *theirs;
					return combine(*base, *ours, *theirs);
				}
				const auto* selected = Choose(site, "record", base, ours, theirs, describe,
					base ? "one revision deleted a record edited by the other" : "both revisions introduced different records with this ID");
				return selected ? std::optional<T>(*selected) : std::nullopt;
			}

			template<typename T>
			auto Metadata(const GraphMergeConflict& site, const T& base, const T& ours, const T& theirs)
			{
				return MergeMap(base.metadata, ours.metadata, theirs.metadata,
					[&](const std::string& key, const auto* left, const auto* local, const auto* remote) -> std::optional<std::string>
					{
						const auto* selected = Choose(site, "meta." + key, left, local, remote,
							[](const auto& value) -> std::string_view { return value; }, "both revisions edited this metadata");
						return selected ? std::optional<std::string>(*selected) : std::nullopt;
					});
			}

			Source Asset(const Source& base, const Source& ours, const Source& theirs)
			{
				const GraphMergeConflict site{.location = {{base.id, 0}, 0, 0}};
				Source result;
				result.id = base.id;
				result.kind = Field(site, "kind", base.kind, ours.kind, theirs.kind);
				result.name = Field(site, "name", base.name, ours.name, theirs.name);
				result.metadata = Metadata(site, base, ours, theirs);
				result.members = MergeMap(base.members, ours.members, theirs.members,
					[&](Id id, const auto* left, const auto* local, const auto* remote) {
						return MergeMember(base.id, id, left, local, remote);
					});
				result.graphs = MergeMap(base.graphs, ours.graphs, theirs.graphs,
					[&](Id id, const auto* left, const auto* local, const auto* remote) {
						return MergeGraph({base.id, id}, left, local, remote);
					});
				return result;
			}

			std::optional<Member> MergeMember(Id asset, Id member, const Member* base, const Member* ours, const Member* theirs)
			{
				const GraphMergeConflict site{.record = GraphChangeRecord::Member, .location = {{asset, 0}, 0, 0}, .member = member};
				return Record(site, base, ours, theirs, [](const Member& item) -> std::string_view { return item.name; },
					[&](const Member& left, const Member& local, const Member& remote) {
						return MergeNamedTyped(site, left, local, remote);
					});
			}

			template<typename T>
			T MergeNamedTyped(const GraphMergeConflict& site, const T& base, const T& ours, const T& theirs)
			{
				return {
					Field(site, "kind", base.kind, ours.kind, theirs.kind),
					Field(site, "name", base.name, ours.name, theirs.name),
					Field(site, "type", base.type, ours.type, theirs.type),
					Field(site, "default", base.default_value, ours.default_value, theirs.default_value),
					Metadata(site, base, ours, theirs)
				};
			}

			std::optional<Graph> MergeGraph(FunctionId graph, const Graph* base, const Graph* ours, const Graph* theirs)
			{
				const GraphMergeConflict site{.record = GraphChangeRecord::Graph, .location = {graph, 0, 0}};
				return Record(site, base, ours, theirs, [](const Graph& item) -> std::string_view { return item.name; },
					[&](const Graph& left, const Graph& local, const Graph& remote) {
						Graph result;
						result.kind = Field(site, "kind", left.kind, local.kind, remote.kind);
						result.name = Field(site, "name", left.name, local.name, remote.name);
						result.metadata = Metadata(site, left, local, remote);
						result.nodes = MergeMap(left.nodes, local.nodes, remote.nodes,
							[&](Id id, const auto* ancestor, const auto* current, const auto* incoming) {
								return MergeNode(graph, id, ancestor, current, incoming);
							});
						result.edges = MergeConnections(graph, result, left, local, remote);
						return result;
					});
			}

			std::vector<Edge> MergeConnections(FunctionId scope, const Graph& merged, const Graph& base,
				const Graph& ours, const Graph& theirs)
			{
				if (ours.edges == theirs.edges && base.edges == ours.edges)
					return ours.edges;
				const auto index = [](const Graph& graph)
				{
					std::set<Id> execution_outputs;
					for (const auto& [node_id, node] : graph.nodes)
						for (const auto& [pin_id, pin] : node.pins)
							if (pin.kind == PinKind::ExecOut)
								execution_outputs.insert(pin_id);
					// Execution outputs have one destination. Data inputs have one source.
					std::map<Id, Edge> connections;
					for (const auto edge : graph.edges)
						connections.emplace(execution_outputs.contains(edge.source) ? edge.source : edge.destination, edge);
					return connections;
				};
				std::map<Id, Id> owners;
				for (const auto& [node_id, node] : merged.nodes)
					for (const auto& [pin_id, pin] : node.pins)
						owners.emplace(pin_id, node_id);
				const auto format = [](const Edge& edge) {
					return std::to_string(edge.source) + " → " + std::to_string(edge.destination);
				};
				const auto combined = MergeMap(index(base), index(ours), index(theirs),
					[&](Id pin, const Edge* ancestor, const Edge* local, const Edge* incoming) -> std::optional<Edge> {
						const auto owner = owners.find(pin);
						const GraphMergeConflict site{.record = GraphChangeRecord::Edge,
							.location = {scope, owner == owners.end() ? 0 : owner->second, pin}};
						const auto* selected = Choose(site, "connection", ancestor, local, incoming, format,
							"revisions disagree on the connection at this single-link pin");
						return selected ? std::optional(*selected) : std::nullopt;
					});
				std::vector<Edge> result;
				result.reserve(combined.size());
				for (const auto& [pin, edge] : combined)
					result.push_back(edge);
				std::ranges::sort(result);
				return result;
			}

			std::optional<Node> MergeNode(FunctionId graph, Id node, const Node* base, const Node* ours, const Node* theirs)
			{
				const GraphMergeConflict site{.record = GraphChangeRecord::Node, .location = {graph, node, 0}};
				return Record(site, base, ours, theirs, [](const Node& item) -> std::string_view { return item.operation; },
					[&](const Node& left, const Node& local, const Node& remote) {
						Node result;
						result.operation = Field(site, "operation", left.operation, local.operation, remote.operation);
						result.metadata = Metadata(site, left, local, remote);
						result.pins = MergeMap(left.pins, local.pins, remote.pins,
							[&](Id id, const Pin* ancestor, const Pin* current, const Pin* incoming) {
								const GraphMergeConflict pin_site{.record = GraphChangeRecord::Pin, .location = {graph, node, id}};
								return Record(pin_site, ancestor, current, incoming,
									[](const Pin& item) -> std::string_view { return item.name; },
									[&](const Pin& first, const Pin& second, const Pin& third) {
										return MergeNamedTyped(pin_site, first, second, third);
									});
							});
						return result;
					});
			}
		};

		const Source& SortedEdges(const Source& source, std::optional<Source>& storage)
		{
			if (std::ranges::all_of(source.graphs, [](const auto& item) { return std::ranges::is_sorted(item.second.edges); }))
				return source;
			storage = source;
			for (auto& [id, graph] : storage->graphs)
				std::ranges::sort(graph.edges);
			return *storage;
		}

		void ResolveMergedTopology(Source& source, const GraphConflictResolver& resolve,
			std::vector<GraphMergeConflict>& conflicts)
		{
			std::set<Id> ids{source.id};
			const auto check_id = [&](Id id, GraphMergeConflict site)
			{
				if (ids.insert(id).second)
					return;
				site.field = "id";
				site.reason = "merged records reuse stable ID " + std::to_string(id);
				conflicts.push_back(std::move(site));
			};
			for (const auto& [member, value] : source.members)
				check_id(member, {.record = GraphChangeRecord::Member, .location = {{source.id, 0}, 0, 0}, .member = member});
			for (auto& [id, graph] : source.graphs)
			{
				const FunctionId scope{source.id, id};
				check_id(id, {.record = GraphChangeRecord::Graph, .location = {scope, 0, 0}});
				std::map<Id, PinKind> pins;
				for (const auto& [node_id, node] : graph.nodes)
				{
					check_id(node_id, {.record = GraphChangeRecord::Node, .location = {scope, node_id, 0}});
					for (const auto& [pin_id, pin] : node.pins)
					{
						pins.try_emplace(pin_id, pin.kind);
						check_id(pin_id, {.record = GraphChangeRecord::Pin, .location = {scope, node_id, pin_id}});
					}
				}
				std::set<Id> constrained_pins;
				std::erase_if(graph.edges, [&](Edge edge)
				{
					const auto from = pins.find(edge.source);
					const auto to = pins.find(edge.destination);
					if (from == pins.end() || to == pins.end() || !IsOutputPin(from->second) ||
						IsOutputPin(to->second) || IsExecPin(from->second) != IsExecPin(to->second))
					{
						GraphMergeConflict conflict{.record = GraphChangeRecord::Edge, .location = {scope, 0, 0},
							.edge = edge, .field = "connection", .reason = "connection has missing or incompatible endpoints after merge",
							.can_drop_connection = true};
						if (resolve && resolve(conflict) == GraphMergePreference::DropConnection)
							return true;
						conflicts.push_back(std::move(conflict));
						return false;
					}
					const auto constrained = IsExecPin(from->second) ? edge.source : edge.destination;
					if (!constrained_pins.insert(constrained).second)
						conflicts.push_back({.record = GraphChangeRecord::Edge, .location = {scope, 0, constrained},
							.edge = edge, .field = "connection", .reason = "independent edits connect the same single-link pin"});
					return false;
				});
			}
		}
	}

	bool GraphMergeConflict::SameField(const GraphMergeConflict& other) const
	{
		return record == other.record && location == other.location && member == other.member &&
			edge == other.edge && field == other.field;
	}

	GraphMergeResult MergeGraphSources(const Source& base, const Source& ours, const Source& theirs,
		GraphMergePreference preference, const GraphConflictResolver& resolve)
	{
		if (base.id == 0 || base.id != ours.id || base.id != theirs.id)
			return {std::nullopt, {{.location = {{base.id, 0}, 0, 0}, .field = "asset-id",
				.base = std::to_string(base.id), .ours = std::to_string(ours.id), .theirs = std::to_string(theirs.id),
				.reason = "all revisions must share one nonzero asset ID"}}};
		std::optional<Source> base_storage, ours_storage, theirs_storage;
		const auto& origin = SortedEdges(base, base_storage);
		const auto& local = SortedEdges(ours, ours_storage);
		const auto& incoming = SortedEdges(theirs, theirs_storage);
		Merge merger{preference, resolve};
		auto candidate = merger.Asset(origin, local, incoming);
		if (merger.conflicts.empty())
			ResolveMergedTopology(candidate, resolve, merger.conflicts);
		if (!merger.conflicts.empty())
			return {std::nullopt, std::move(merger.conflicts)};

		// The merged record still obeys the same format and size limits as a loaded asset.
		std::ostringstream serialized;
		WriteSource(serialized, candidate);
		std::istringstream input(std::move(serialized).str());
		Source validated;
		Diagnostic diagnostic;
		if (!ReadSource(input, validated, diagnostic))
			return {std::nullopt, {{.location = {{base.id, 0}, 0, 0}, .field = "source",
				.reason = "merged source line " + std::to_string(diagnostic.line) + ": " + diagnostic.message}}};
		return {std::move(validated), {}};
	}

	GraphLayoutMergeResult MergeGraphLayouts(const Source& merged, GraphLayoutInput base, GraphLayoutInput ours,
		GraphLayoutInput theirs, const GraphConflictResolver& resolve)
	{
		for (const auto& revision : {base, ours, theirs})
			if (merged.id == 0 || revision.source.id != merged.id || revision.layout.source != merged.id)
				return {std::nullopt, {{.location = {{merged.id, 0}, 0, 0}, .field = "layout",
					.reason = "all layouts must match the merged asset ID"}}};
		const auto position = [](GraphLayoutInput input, Id graph, Id node, const NodePosition* inherited) -> const NodePosition*
		{
			const auto source_graph = input.source.graphs.find(graph);
			// A deleted record has no position to contribute if the merge keeps it.
			if (source_graph == input.source.graphs.end() || !source_graph->second.nodes.contains(node))
				return inherited;
			const auto positions = input.layout.nodes.find(graph);
			if (positions == input.layout.nodes.end())
				return nullptr;
			const auto found = positions->second.find(node);
			return found == positions->second.end() ? nullptr : &found->second;
		};
		const auto format = [](NodePosition value)
		{
			return std::to_string(value.x) + ", " + std::to_string(value.y);
		};
		Merge merger{GraphMergePreference::None, resolve};
		Layout result{merged.id};
		for (const auto& [graph_id, graph] : merged.graphs)
			for (const auto& [node, item] : graph.nodes)
			{
				const GraphMergeConflict site{.record = GraphChangeRecord::Node,
					.location = {{merged.id, graph_id}, node, 0}};
				const auto* origin = position(base, graph_id, node, nullptr);
				const auto* chosen = merger.Choose(site, "position", origin,
					position(ours, graph_id, node, origin), position(theirs, graph_id, node, origin), format,
					"both revisions changed this node position");
				if (chosen)
					result.nodes[graph_id].emplace(node, *chosen);
			}
		if (!merger.conflicts.empty())
			return {std::nullopt, std::move(merger.conflicts)};
		return {std::move(result), {}};
	}
}
