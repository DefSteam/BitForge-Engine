#include "GraphDiff.h"

#include <algorithm>
#include <array>
#include <functional>
#include <set>
#include <utility>

using namespace std::string_view_literals;

namespace bitforge::scripting
{
	namespace
	{
		template<class Map, class Compare>
		void CompareRecords(const Map& before, const Map& after, Compare compare)
		{
			auto left = before.begin();
			auto right = after.begin();
			while (left != before.end() || right != after.end())
			{
				if (right == after.end() || (left != before.end() && left->first < right->first))
				{
					compare(left->first, &left->second, nullptr);
					++left;
				}
				else if (left == before.end() || right->first < left->first)
				{
					compare(right->first, nullptr, &right->second);
					++right;
				}
				else
				{
					compare(left->first, &left->second, &right->second);
					++left;
					++right;
				}
			}
		}

		struct Diff
		{
			std::vector<GraphChange> changes;

			void Add(GraphChange location, std::string_view field, std::optional<std::string_view> before,
				std::optional<std::string_view> after)
			{
				if (before == after)
					return;
				location.kind = !before ? GraphChangeKind::Added :
					!after ? GraphChangeKind::Removed : GraphChangeKind::Modified;
				location.field = field;
				if (before)
					location.before = std::string(*before);
				if (after)
					location.after = std::string(*after);
				changes.push_back(std::move(location));
			}

			template<class Record, class Name, class Fields>
			void RecordChange(GraphChange location, const Record* before, const Record* after, Name name, Fields fields)
			{
				if (!before || !after)
				{
					Add(location, "record",
						before ? std::optional<std::string_view>(std::invoke(name, *before)) : std::nullopt,
						after ? std::optional<std::string_view>(std::invoke(name, *after)) : std::nullopt);
					return;
				}
				fields(*before, *after);
				CompareRecords(before->metadata, after->metadata, [&](const std::string& key,
					const std::string* left, const std::string* right) {
					if (!left || !right || *left != *right)
						Add(location, "meta." + key, left ? std::optional<std::string_view>(*left) : std::nullopt,
							right ? std::optional<std::string_view>(*right) : std::nullopt);
				});
			}

			template<class Kind>
			void KindChange(GraphChange location, Kind before, Kind after)
			{
				if (before != after)
					Add(location, "kind", SourceKindName(before), SourceKindName(after));
			}

			void Asset(const Source* before, const Source* after)
			{
				const auto asset = (after ? after : before)->id;
				const GraphChange location{.record = GraphChangeRecord::Asset, .location = {{asset, 0}, 0, 0}};
				RecordChange(location, before, after, &Source::name, [&](const Source& left, const Source& right) {
					KindChange(location, left.kind, right.kind);
					Add(location, "name", left.name, right.name);
					CompareRecords(left.members, right.members, [&](Id id, const Member* old_member, const Member* new_member) {
						MemberChange(asset, id, old_member, new_member);
					});
					CompareRecords(left.graphs, right.graphs, [&](Id id, const Graph* old_graph, const Graph* new_graph) {
						GraphRecord({asset, id}, old_graph, new_graph);
					});
				});
			}

			void MemberChange(Id asset, Id member, const Member* before, const Member* after)
			{
				const GraphChange location{.record = GraphChangeRecord::Member, .location = {{asset, 0}, 0, 0}, .member = member};
				RecordChange(location, before, after, &Member::name, [&](const Member& left, const Member& right) {
					KindChange(location, left.kind, right.kind);
					Add(location, "name", left.name, right.name);
					Add(location, "type", left.type, right.type);
					Add(location, "default", left.default_value, right.default_value);
				});
			}

			void GraphRecord(FunctionId graph, const Graph* before, const Graph* after)
			{
				const GraphChange location{.record = GraphChangeRecord::Graph, .location = {graph, 0, 0}};
				RecordChange(location, before, after, &Graph::name, [&](const Graph& left, const Graph& right) {
					KindChange(location, left.kind, right.kind);
					Add(location, "name", left.name, right.name);
					CompareRecords(left.nodes, right.nodes, [&](Id id, const Node* old_node, const Node* new_node) {
						NodeRecord(graph, id, old_node, new_node);
					});
					if (left.edges != right.edges)
					{
						const std::set<Edge> old_edges(left.edges.begin(), left.edges.end());
						const std::set<Edge> new_edges(right.edges.begin(), right.edges.end());
						for (const auto edge : old_edges)
							if (!new_edges.contains(edge))
								changes.push_back({GraphChangeKind::Removed, GraphChangeRecord::Edge, {graph, 0, 0}, 0, edge, "record"});
						for (const auto edge : new_edges)
							if (!old_edges.contains(edge))
								changes.push_back({GraphChangeKind::Added, GraphChangeRecord::Edge, {graph, 0, 0}, 0, edge, "record"});
					}
				});
			}

			void NodeRecord(FunctionId graph, Id node, const Node* before, const Node* after)
			{
				const GraphChange location{.record = GraphChangeRecord::Node, .location = {graph, node, 0}};
				RecordChange(location, before, after, &Node::operation, [&](const Node& left, const Node& right) {
					Add(location, "operation", left.operation, right.operation);
					CompareRecords(left.pins, right.pins, [&](Id id, const Pin* old_pin, const Pin* new_pin) {
						PinRecord({graph, node, id}, old_pin, new_pin);
					});
				});
			}

			void PinRecord(SourceLocation source, const Pin* before, const Pin* after)
			{
				const GraphChange location{.record = GraphChangeRecord::Pin, .location = source};
				RecordChange(location, before, after, &Pin::name, [&](const Pin& left, const Pin& right) {
					KindChange(location, left.kind, right.kind);
					Add(location, "name", left.name, right.name);
					Add(location, "type", left.type, right.type);
					Add(location, "default", left.default_value, right.default_value);
				});
			}
		};
	}

	std::vector<GraphChange> DiffGraphSources(const Source& before, const Source& after)
	{
		Diff diff;
		if (before.id == after.id)
			diff.Asset(&before, &after);
		else
		{
			diff.Asset(&before, nullptr);
			diff.Asset(nullptr, &after);
		}
		return std::move(diff.changes);
	}

	std::string_view GraphChangeName(GraphChangeKind kind)
	{
		constexpr std::array names{"added"sv, "removed"sv, "modified"sv};
		return names[static_cast<std::size_t>(kind)];
	}

	std::string_view GraphChangeName(GraphChangeRecord record)
	{
		constexpr std::array names{"asset"sv, "member"sv, "graph"sv, "node"sv, "pin"sv, "edge"sv};
		return names[static_cast<std::size_t>(record)];
	}
}
