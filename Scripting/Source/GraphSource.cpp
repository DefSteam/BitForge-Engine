#include "GraphSource.h"
#include "SourceRecords.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <iomanip>
#include <istream>
#include <locale>
#include <ostream>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

using namespace std::string_view_literals;

namespace bitforge::scripting
{
	Id ReadPinReference(const Pin& pin, const char* key)
	{
		const auto found = pin.metadata.find(key);
		if (found == pin.metadata.end())
			return 0;
		const auto& value = found->second;
		Id id = 0;
		const auto end = value.data() + value.size();
		const auto parsed = std::from_chars(value.data(), end, id);
		return parsed.ec == std::errc{} && parsed.ptr == end ? id : 0;
	}

	bool HasExpandedStructPin(const Node& node, Id parent)
	{
		return parent && std::ranges::any_of(node.pins, [parent](const auto& entry) {
			return ReadPinReference(entry.second, StructParentKey) == parent;
		});
	}

	std::optional<std::string_view> EditablePinDefault(GraphKind graph, const Node& node, const Pin& pin)
	{
		if (pin.kind == PinKind::DataIn)
			return pin.default_value;
		const bool macro_input = graph == GraphKind::Macro && node.operation == "macro_entry" &&
			pin.kind == PinKind::DataOut && !IsStructFieldPin(pin);
		if (!IsFunctionParameter(graph, node, pin) && !macro_input)
			return std::nullopt;
		const auto found = pin.metadata.find(ParameterDefaultKey);
		return found == pin.metadata.end() ? std::string_view{} : std::string_view(found->second);
	}

	namespace
	{
		using detail::Reader;
		using detail::Record;

		constexpr auto asset_names = std::array{"class"sv, "library"sv};
		constexpr auto graph_names = std::array{"event"sv, "function"sv, "macro"sv, "construction"sv, "collapsed"sv};
		constexpr auto pin_names = std::array{"data-in"sv, "data-out"sv, "exec-in"sv, "exec-out"sv};
		constexpr auto member_names = std::array{"variable"sv, "function"sv, "graph"sv, "enum"sv, "struct"sv};

		bool ReadMetadata(Record& record, std::map<std::string, std::string>& metadata)
		{
			std::string key;
			std::string value;
			return record.Text(key) && !key.empty() && record.Text(value) && record.Done()
				&& metadata.emplace(std::move(key), std::move(value)).second;
		}

		void WriteMetadata(std::ostream& output, std::string_view indent,
			const std::map<std::string, std::string>& metadata)
		{
			for (const auto& [key, value] : metadata)
				output << indent << "meta " << std::quoted(key) << ' ' << std::quoted(value) << '\n';
		}

	}

	std::string_view SourceKindName(AssetKind kind) { return asset_names[static_cast<std::size_t>(kind)]; }
	std::string_view SourceKindName(GraphKind kind) { return graph_names[static_cast<std::size_t>(kind)]; }
	std::string_view SourceKindName(PinKind kind) { return pin_names[static_cast<std::size_t>(kind)]; }
	std::string_view SourceKindName(MemberKind kind) { return member_names[static_cast<std::size_t>(kind)]; }

	bool ReadSource(std::istream& input, Source& source, Diagnostic& diagnostic)
	{
		diagnostic = {};
		Reader reader{input, diagnostic};
		unsigned version;
		if (!reader.Header("bitforge-source", version, 4))
			return false;

		Source result;
		std::unordered_set<Id> ids;
		std::string text;
		if (!reader.Next(text))
			return diagnostic.message.empty() ? reader.Fail("missing asset record") : false;
		Record asset(text);
		if (asset.Word() != "asset" || !asset.Number(result.id) || result.id == 0 ||
			(version >= 2 && !asset.Choice(result.kind, asset_names)) ||
			!asset.Text(result.name) || result.name.empty() || !asset.Done())
			return reader.Fail("invalid asset record");
		ids.insert(result.id);

		Graph* graph = nullptr;
		Node* node = nullptr;
		Pin* pin = nullptr;
		Member* member = nullptr;
		std::unordered_map<Id, PinKind> endpoints;
		std::unordered_set<Id> connected_inputs;
		std::unordered_set<Id> connected_outputs;
		std::vector<std::size_t> edge_lines;
		const auto read_id = [&ids](Record& record, Id& id)
		{
			return record.Number(id) && id != 0 && ids.insert(id).second;
		};

		while (reader.Next(text))
		{
			Record record(text);
			const auto tag = record.Word();
			if (tag.empty())
				continue;
			if (tag == "meta")
			{
				auto& metadata = pin ? pin->metadata : node ? node->metadata :
					graph ? graph->metadata : member ? member->metadata : result.metadata;
				if (!ReadMetadata(record, metadata))
					return reader.Fail("invalid or duplicate metadata");
			}
			else if (tag == "member" && !graph && !member)
			{
				Id id;
				Member value;
				if (!read_id(record, id) || !record.Choice(value.kind, member_names) ||
					!record.Text(value.name) || value.name.empty() || !record.Text(value.type) ||
					!record.Text(value.default_value) || !record.Done())
					return reader.Fail("invalid member record or duplicate ID");
				if (value.kind == MemberKind::Enum && (version < 3 || !value.type.empty() || !value.default_value.empty()))
					return reader.Fail("enum declarations require source version 3 and empty type and default fields");
				if (value.kind == MemberKind::Struct && (version < 4 || !value.type.empty() || !value.default_value.empty()))
					return reader.Fail("struct declarations require source version 4 and empty type and default fields");
				member = &result.members.emplace(id, std::move(value)).first->second;
			}
			else if (tag == "endmember" && member && record.Done())
			{
				member = nullptr;
			}
			else if (tag == "graph" && !graph && !member)
			{
				Id id;
				Graph value;
				if (!read_id(record, id) || !record.Choice(value.kind, graph_names) ||
					!record.Text(value.name) || value.name.empty() || !record.Done())
					return reader.Fail("invalid graph record or duplicate ID");
				graph = &result.graphs.emplace(id, std::move(value)).first->second;
			}
			else if (tag == "node" && graph && !node)
			{
				Id id;
				Node value;
				if (!read_id(record, id) || !record.Text(value.operation) ||
					value.operation.empty() || !record.Done())
					return reader.Fail("invalid node record or duplicate ID");
				node = &graph->nodes.emplace(id, std::move(value)).first->second;
			}
			else if (tag == "pin" && node && !pin)
			{
				Id id;
				Pin value;
				if (!read_id(record, id) || !record.Choice(value.kind, pin_names) ||
					!record.Text(value.name) || value.name.empty() || !record.Text(value.type) ||
					!record.Text(value.default_value) || !record.Done())
					return reader.Fail("invalid pin record or duplicate ID");
				if (IsExecPin(value.kind) ? (!value.type.empty() || !value.default_value.empty()) :
					(value.type.empty() || (IsOutputPin(value.kind) && !value.default_value.empty())))
					return reader.Fail("pin type or default is inconsistent with its direction");
				endpoints.emplace(id, value.kind);
				pin = &node->pins.emplace(id, std::move(value)).first->second;
			}
			else if (tag == "endpin" && pin && record.Done())
			{
				pin = nullptr;
			}
			else if (tag == "endnode" && node && !pin && record.Done())
			{
				node = nullptr;
			}
			else if (tag == "edge" && graph && !node)
			{
				Edge edge;
				if (!record.Number(edge.source) || !record.Number(edge.destination) || !record.Done())
					return reader.Fail("invalid edge record");
				graph->edges.push_back(edge);
				edge_lines.push_back(reader.line);
			}
			else if (tag == "endgraph" && graph && !node && record.Done())
			{
				auto line = edge_lines.begin();
				for (const auto& edge : graph->edges)
				{
					const auto from = endpoints.find(edge.source);
					const auto to = endpoints.find(edge.destination);
					if (from == endpoints.end() || to == endpoints.end() ||
						!IsOutputPin(from->second) || IsOutputPin(to->second) ||
						IsExecPin(from->second) != IsExecPin(to->second) ||
						(!IsExecPin(to->second) && !connected_inputs.insert(edge.destination).second) ||
						(IsExecPin(from->second) && !connected_outputs.insert(edge.source).second))
					{
						reader.line = *line;
						return reader.Fail("invalid edge endpoints or multiple connections to a single-link pin");
					}
					++line;
				}
				std::sort(graph->edges.begin(), graph->edges.end());
				endpoints.clear();
				edge_lines.clear();
				connected_inputs.clear();
				connected_outputs.clear();
				graph = nullptr;
			}
			else
			{
				return reader.Fail("unexpected record: " + std::string(tag));
			}
		}
		if (!diagnostic.message.empty())
			return false;
		if (graph || member)
			return reader.Fail("unterminated record");
		source = std::move(result);
		return true;
	}

	bool ReadLayout(std::istream& input, Layout& layout, Diagnostic& diagnostic)
	{
		diagnostic = {};
		Reader reader{input, diagnostic};
		unsigned version;
		if (!reader.Header("bitforge-layout", version, 1))
			return false;

		std::string text;
		Layout result;
		if (!reader.Next(text))
			return diagnostic.message.empty() ? reader.Fail("missing layout asset record") : false;
		Record asset(text);
		if (asset.Word() != "asset" || !asset.Number(result.source) ||
			result.source == 0 || !asset.Done())
			return reader.Fail("invalid layout asset record");

		while (reader.Next(text))
		{
			Record record(text);
			const auto tag = record.Word();
			if (tag.empty())
				continue;
			Id graph;
			Id node;
			NodePosition position;
			if (tag != "position" || !record.Number(graph) || graph == 0 ||
				!record.Number(node) || node == 0 || !record.Number(position.x) ||
				!record.Number(position.y) || !record.Done() ||
				!result.nodes[graph].emplace(node, position).second)
				return reader.Fail("invalid or duplicate position record");
		}
		if (!diagnostic.message.empty())
			return false;
		layout = std::move(result);
		return true;
	}

	void WriteSource(std::ostream& output, const Source& source)
	{
		// Build canonical output with our own locale and formatting state. The
		// caller's stream might be configured to group digits or print hex.
		std::ostringstream text;
		text.imbue(std::locale::classic());
		const bool declares_enums = std::ranges::any_of(source.members,
			[](const auto& entry) { return entry.second.kind == MemberKind::Enum; });
		const bool declares_structs = std::ranges::any_of(source.members,
			[](const auto& entry) { return entry.second.kind == MemberKind::Struct; });
		text << "bitforge-source " << (declares_structs ? 4 : declares_enums ? 3 : 2) << "\nasset " << source.id << ' '
			<< SourceKindName(source.kind) << ' ' << std::quoted(source.name) << '\n';
		WriteMetadata(text, "", source.metadata);
		for (const auto& [id, member] : source.members)
		{
			text << "member " << id << ' ' << SourceKindName(member.kind) << ' '
				<< std::quoted(member.name) << ' ' << std::quoted(member.type) << ' '
				<< std::quoted(member.default_value) << '\n';
			WriteMetadata(text, "  ", member.metadata);
			text << "endmember\n";
		}
		for (const auto& [graph_id, graph] : source.graphs)
		{
			text << "graph " << graph_id << ' ' << SourceKindName(graph.kind)
				<< ' ' << std::quoted(graph.name) << '\n';
			WriteMetadata(text, "  ", graph.metadata);
			for (const auto& [node_id, node] : graph.nodes)
			{
				text << "  node " << node_id << ' ' << std::quoted(node.operation) << '\n';
				WriteMetadata(text, "    ", node.metadata);
				for (const auto& [pin_id, pin] : node.pins)
				{
					text << "    pin " << pin_id << ' ' << SourceKindName(pin.kind)
						<< ' ' << std::quoted(pin.name) << ' ' << std::quoted(pin.type)
						<< ' ' << std::quoted(pin.default_value) << '\n';
					WriteMetadata(text, "      ", pin.metadata);
					text << "    endpin\n";
				}
				text << "  endnode\n";
			}
			auto edges = graph.edges;
			std::sort(edges.begin(), edges.end());
			for (const auto& edge : edges)
				text << "  edge " << edge.source << ' ' << edge.destination << '\n';
			text << "endgraph\n";
		}
		const auto value = std::move(text).str();
		output.write(value.data(), static_cast<std::streamsize>(value.size()));
	}

	void WriteLayout(std::ostream& output, const Layout& layout)
	{
		std::ostringstream text;
		text.imbue(std::locale::classic());
		text << "bitforge-layout 1\nasset " << layout.source << '\n';
		for (const auto& [graph, nodes] : layout.nodes)
		{
			for (const auto& [node, position] : nodes)
				text << "position " << graph << ' ' << node << ' ' << position.x << ' ' << position.y << '\n';
		}
		const auto value = std::move(text).str();
		output.write(value.data(), static_cast<std::streamsize>(value.size()));
	}

	std::uint64_t SemanticFingerprint(const Source& source)
	{
		std::ostringstream text;
		WriteSource(text, source);
		std::uint64_t value = 14695981039346656037ull;
		for (const unsigned char byte : text.view())
		{
			value ^= byte;
			value *= 1099511628211ull;
		}
		return value;
	}

	bool CheckLayout(const Source& source, const Layout& layout, Diagnostic& diagnostic)
	{
		diagnostic = {};
		if (layout.source != source.id)
		{
			diagnostic.message = "layout belongs to a different asset";
			return false;
		}
		for (const auto& [graph_id, nodes] : layout.nodes)
		{
			const auto graph = source.graphs.find(graph_id);
			if (graph == source.graphs.end())
			{
				diagnostic.message = "unknown layout graph " + std::to_string(graph_id);
				return false;
			}
			for (const auto& [node_id, position] : nodes)
			{
				if (!graph->second.nodes.contains(node_id))
				{
					diagnostic.message = "unknown layout node " + std::to_string(node_id);
					return false;
				}
			}
		}
		return true;
	}
}
