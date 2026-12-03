#include "GraphDocument.h"
#include "Compiler.h"
#include "GraphSearch.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <charconv>
#include <fstream>
#include <ranges>
#include <set>
#include <sstream>
#include <utility>

namespace bitforge::scripting
{
	namespace
	{
		bool Fail(Diagnostic& diagnostic, std::string message)
		{
			diagnostic = {0, std::move(message)};
			return false;
		}

		bool ReadFile(const std::filesystem::path& file, std::optional<std::string>& content, Diagnostic& diagnostic)
		{
			content.reset();
			std::error_code error;
			const auto status = std::filesystem::symlink_status(file, error);
			if (status.type() == std::filesystem::file_type::not_found)
				return true;
			if (error)
				return Fail(diagnostic, "could not check " + file.string() + ": " + error.message());
			if (!std::filesystem::is_regular_file(status))
				return Fail(diagnostic, "expected a regular graph file: " + file.string());
			std::ifstream input(file, std::ios::binary);
			if (!input)
				return Fail(diagnostic, "could not open " + file.string());
			std::string text;
			char buffer[4096];
			while (input.read(buffer, sizeof(buffer)) || input.gcount())
			{
				text.append(buffer, static_cast<std::size_t>(input.gcount()));
				if (text.size() > MaxSourceBytes)
					return Fail(diagnostic, "graph file exceeds 32 MiB: " + file.string());
			}
			if (input.bad() || !input.eof())
				return Fail(diagnostic, "could not read " + file.string());
			content = std::move(text);
			return true;
		}

		struct TemporaryFiles
		{
			std::filesystem::path directory;

			~TemporaryFiles()
			{
				if (!directory.empty())
				{
					std::error_code ignored;
					std::filesystem::remove_all(directory, ignored);
				}
			}

			bool Create(const std::filesystem::path& parent, Diagnostic& diagnostic)
			{
				static std::atomic<unsigned> serial{0};
				const auto time = std::chrono::steady_clock::now().time_since_epoch().count();
				for (int attempt = 0; attempt < 32; ++attempt)
				{
					auto candidate = parent / (".bitforge-save-" + std::to_string(time) +
						"-" + std::to_string(serial.fetch_add(1, std::memory_order_relaxed)));
					std::error_code error;
					if (std::filesystem::create_directory(candidate, error))
					{
						directory = std::move(candidate);
						return true;
					}
					if (error && error != std::errc::file_exists)
						return Fail(diagnostic, "could not stage graph save: " + error.message());
				}
				return Fail(diagnostic, "could not reserve a graph save workspace");
			}
		};

		bool WriteFile(const std::filesystem::path& path, const std::string& data, Diagnostic& diagnostic)
		{
			std::ofstream file(path, std::ios::binary);
			file.write(data.data(), static_cast<std::streamsize>(data.size()));
			file.close();
			return file.good() || Fail(diagnostic, "could not write graph save data");
		}

		bool Replace(const std::filesystem::path& temporary, const std::filesystem::path& destination,
			Diagnostic& diagnostic)
		{
			std::error_code error;
			std::filesystem::rename(temporary, destination, error);
			return !error || Fail(diagnostic, "could not replace " + destination.string() + ": " + error.message());
		}

		std::filesystem::path LayoutPath(std::filesystem::path logic)
		{
			return logic.replace_extension(".bflayout");
		}

		Id LastId(const Source& source)
		{
			Id last = source.id;
			for (const auto& [id, member] : source.members)
				last = std::max(last, id);
			for (const auto& [id, graph] : source.graphs)
			{
				last = std::max(last, id);
				for (const auto& [node_id, node] : graph.nodes)
				{
					last = std::max(last, node_id);
					for (const auto& [pin_id, pin] : node.pins)
						last = std::max(last, pin_id);
				}
			}
			return last;
		}

		std::string CanonicalLogic(const Source& source)
		{
			std::ostringstream output;
			WriteSource(output, source);
			return std::move(output).str();
		}
	}

	GraphDocument::GraphDocument(GraphRevision revision, std::filesystem::path path)
		: next_id(LastId(revision.logic) + 1), path(std::move(path))
	{
		history.push_back(std::make_shared<const GraphRevision>(std::move(revision)));
	}

	std::optional<GraphDocument> GraphDocument::Open(const std::filesystem::path& path, Diagnostic& diagnostic)
	{
		diagnostic = {};
		if (path.extension() != ".bf")
		{
			Fail(diagnostic, "graph path must end in .bf");
			return std::nullopt;
		}
		std::optional<std::string> logic_data;
		std::optional<std::string> layout_data;
		if (!ReadFile(path, logic_data, diagnostic) || !ReadFile(LayoutPath(path), layout_data, diagnostic))
			return std::nullopt;
		if (!logic_data)
		{
			Fail(diagnostic, "graph source file does not exist");
			return std::nullopt;
		}
		GraphRevision revision;
		std::istringstream logic(*logic_data);
		if (!ReadSource(logic, revision.logic, diagnostic))
			return std::nullopt;
		revision.layout.source = revision.logic.id;
		if (layout_data)
		{
			std::istringstream layout(*layout_data);
			if (!ReadLayout(layout, revision.layout, diagnostic))
				return std::nullopt;
			if (revision.layout.source != revision.logic.id)
			{
				Fail(diagnostic, "layout belongs to a different asset");
				return std::nullopt;
			}
			// Layout metadata can lag independently when the graph has been
			// edited outside the workspace or between file replacements.
			std::erase_if(revision.layout.nodes, [&](const auto& item)
			{
				return !revision.logic.graphs.contains(item.first);
			});
			for (auto& [id, nodes] : revision.layout.nodes)
			{
				const auto& graph = revision.logic.graphs.at(id);
				std::erase_if(nodes, [&](const auto& item) { return !graph.nodes.contains(item.first); });
			}
		}
		GraphDocument document(std::move(revision), path);
		document.saved = document.Snapshot();
		document.disk_source = std::move(logic_data);
		document.disk_layout = std::move(layout_data);
		return document;
	}

	std::optional<GraphDocument> GraphDocument::Create(Source source, Diagnostic& diagnostic)
	{
		Source validated;
		std::istringstream input(CanonicalLogic(source));
		if (!ReadSource(input, validated, diagnostic))
			return std::nullopt;
		const Id id = validated.id;
		return GraphDocument({std::move(validated), {id, {}}}, {});
	}

	Id GraphDocument::NewId()
	{
		return next_id == 0 ? 0 : next_id++;
	}

	bool GraphDocument::AddVariable(Id id, std::string name, std::string type,
		std::string default_value, Diagnostic& diagnostic)
	{
		auto revision = Current();
		if (revision.logic.kind != AssetKind::Class)
			return Fail(diagnostic, "only class assets can declare instance variables");
		if (revision.logic.members.size() >= 65536)
			return Fail(diagnostic, "class member limit reached");
		if (id == 0 || revision.logic.members.contains(id))
			return Fail(diagnostic, "invalid or duplicate variable ID");
		if (std::any_of(revision.logic.members.begin(), revision.logic.members.end(),
			[&](const auto& entry) { return entry.second.kind == MemberKind::Variable && entry.second.name == name; }))
			return Fail(diagnostic, "class variable name already exists");
		Member member;
		member.kind = MemberKind::Variable;
		member.name = std::move(name);
		member.type = std::move(type);
		member.default_value = std::move(default_value);
		revision.logic.members.emplace(id, std::move(member));
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::SetBaseClass(Id base_class, Diagnostic& diagnostic)
	{
		auto revision = Current();
		if (revision.logic.kind != AssetKind::Class)
			return Fail(diagnostic, "only class assets can inherit from a base class");
		if (base_class == revision.logic.id)
			return Fail(diagnostic, "a class cannot inherit from itself");
		if (base_class == 0)
			revision.logic.metadata.erase(BaseClassMetadataKey);
		else
			revision.logic.metadata[BaseClassMetadataKey] = std::to_string(base_class);
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::SetNativeBaseType(Id native_base_type, Diagnostic& diagnostic)
	{
		auto revision = Current();
		if (revision.logic.kind != AssetKind::Class)
			return Fail(diagnostic, "only class assets can declare a native base type");
		if (native_base_type == 0)
			revision.logic.metadata.erase(NativeBaseClassMetadataKey);
		else
			revision.logic.metadata[NativeBaseClassMetadataKey] = std::to_string(native_base_type);
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::UpdateVariable(Id id, std::string name, std::string type,
		std::string default_value, Diagnostic& diagnostic)
	{
		auto revision = Current();
		if (revision.logic.kind != AssetKind::Class)
			return Fail(diagnostic, "only class assets can declare instance variables");
		const auto variable = revision.logic.members.find(id);
		if (id == 0 || variable == revision.logic.members.end() ||
			variable->second.kind != MemberKind::Variable)
			return Fail(diagnostic, "unknown class variable");
		if (std::any_of(revision.logic.members.begin(), revision.logic.members.end(),
			[&](const auto& entry) { return entry.first != id && entry.second.kind == MemberKind::Variable &&
				entry.second.name == name; }))
			return Fail(diagnostic, "class variable name already exists");
		variable->second.name = std::move(name);
		variable->second.type = std::move(type);
		variable->second.default_value = std::move(default_value);
		return GraphEdit(std::move(revision), diagnostic);
	}

	void GraphDocument::Commit(GraphRevision revision)
	{
		constexpr std::size_t history_limit = 32;
		const Id highest = LastId(revision.logic);
		if (next_id && highest >= next_id)
			next_id = highest + 1;
		auto snapshot = std::make_shared<const GraphRevision>(std::move(revision));
		history.resize(position + 1);
		history.push_back(std::move(snapshot));
		if (history.size() > history_limit)
			history.erase(history.begin());
		position = history.size() - 1;
	}

	bool GraphDocument::GraphEdit(GraphRevision revision, Diagnostic& diagnostic)
	{
		std::istringstream output(CanonicalLogic(revision.logic));
		if (!ReadSource(output, revision.logic, diagnostic))
			return false;
		Commit(std::move(revision));
		return true;
	}

	bool GraphDocument::AddGraph(Id id, GraphKind kind, std::string name, Diagnostic& diagnostic)
	{
		auto revision = Current();
		auto [graph, added] = revision.logic.graphs.emplace(id, Graph{kind, std::move(name), {}, {}, {}});
		if (!added)
			return Fail(diagnostic, "graph ID already exists");
		if (kind == GraphKind::Macro)
		{
			if (next_id && id >= next_id)
				next_id = id + 1;
			const auto entry = NewId();
			const auto exit = NewId();
			if (!entry || !exit)
				return Fail(diagnostic, "node ID space exhausted");
			graph->second.nodes.emplace(entry, Node{"macro_entry"});
			graph->second.nodes.emplace(exit, Node{"macro_exit"});
			revision.layout.nodes[id][entry] = {10240, 20480};
			revision.layout.nodes[id][exit] = {373760, 20480};
		}
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::RemoveGraph(Id id, std::span<const Source* const> project_assets,
		Diagnostic& diagnostic)
	{
		const auto target = Current().logic.graphs.find(id);
		if (target == Current().logic.graphs.end())
			return Fail(diagnostic, "unknown graph #" + std::to_string(id));
		if (target->second.kind != GraphKind::Function && target->second.kind != GraphKind::Macro)
			return Fail(diagnostic, "only function and macro graphs can be deleted safely");
		if (Current().logic.graphs.size() <= 1)
			return Fail(diagnostic, "an asset must keep at least one graph");

		const GraphSymbol symbol{GraphSymbolKind::Graph, Current().logic.id, id};
		const auto local_refs = FindGraphReferences(Current().logic, symbol, 1);
		if (!local_refs.empty())
			return Fail(diagnostic, "cannot delete graph #" + std::to_string(id) +
				"; it is referenced by graph #" + std::to_string(local_refs.front().location.function.graph));
		for (const auto* asset : project_assets)
		{
			if (asset == nullptr)
				return Fail(diagnostic, "project graph reference scan is incomplete");
			if (asset->id == Current().logic.id)
				continue;
			const auto refs = FindGraphReferences(*asset, symbol, 1);
			if (!refs.empty())
				return Fail(diagnostic, "cannot delete graph #" + std::to_string(id) +
					"; it is referenced by asset #" + std::to_string(asset->id) + " graph #" +
					std::to_string(refs.front().location.function.graph));
		}

		auto revision = Current();
		revision.logic.graphs.erase(id);
		revision.layout.nodes.erase(id);
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::RenameGraphs(const std::map<Id, std::string>& names, Diagnostic& diagnostic)
	{
		const auto& graphs = Current().logic.graphs;
		bool changed = false;
		for (const auto& [id, name] : names)
		{
			const auto graph = graphs.find(id);
			if (graph == graphs.end())
				return Fail(diagnostic, "unknown graph #" + std::to_string(id));
			if (std::ranges::all_of(name, [](char ch) { return ch == ' '; }) ||
				std::ranges::any_of(name, [](unsigned char ch) { return ch < 32 || ch == 127; }))
				return Fail(diagnostic, "graph #" + std::to_string(id) + " needs a nonblank name without control characters");
			changed |= graph->second.name != name;
		}
		if (!changed)
		{
			diagnostic = {};
			return true;
		}
		auto revision = Current();
		for (const auto& [id, name] : names)
			revision.logic.graphs.at(id).name = name;
		return GraphEdit(std::move(revision), diagnostic);
	}

	std::optional<GraphPinAddress> GraphDocument::AddParameter(Id graph, std::string name, std::string type,
		std::string default_value, Diagnostic& diagnostic)
	{
		const auto fail = [&](std::string message) -> std::optional<GraphPinAddress> {
			Fail(diagnostic, std::move(message));
			return std::nullopt;
		};
		const auto parameter_type = ParsePinType(type);
		if (name.empty() || !parameter_type || (!default_value.empty() &&
			!ValidPinLiteral(*parameter_type, default_value)))
			return fail("Choose a name, a pin type and a valid optional default.");
		auto revision = Current();
		const auto function = revision.logic.graphs.find(graph);
		if (function == revision.logic.graphs.end() || function->second.kind != GraphKind::Function)
			return fail("Select a function graph to add a parameter.");
		auto& nodes = function->second.nodes;
		const auto entry = std::ranges::find_if(nodes, [](const auto& item) { return item.second.operation == "entry"; });
		if (entry == nodes.end() || std::ranges::any_of(std::ranges::subrange(std::next(entry), nodes.end()),
			[](const auto& item) { return item.second.operation == "entry"; }))
			return fail("Add exactly one entry node before adding parameters.");

		std::set<std::size_t> indices;
		for (const auto& [id, pin] : entry->second.pins)
		{
			if (!IsFunctionParameter(function->second.kind, entry->second, pin))
				continue;
			if (pin.name == name)
				return fail("A parameter already uses that name.");
			if (default_value.empty() && pin.metadata.contains(ParameterDefaultKey))
				return fail("Add a default after parameters that already have defaults.");
			const auto index = pin.metadata.find("index");
			if (index == pin.metadata.end())
				return fail("Existing parameters need contiguous indices.");
			std::size_t value;
			const auto end = index->second.data() + index->second.size();
			const auto read = std::from_chars(index->second.data(), end, value);
			if (read.ec != std::errc{} || read.ptr != end || !indices.insert(value).second)
				return fail("Existing parameters need unique contiguous indices.");
		}
		if (!indices.empty() && *indices.rbegin() != indices.size() - 1)
			return fail("Existing parameters need contiguous indices.");
		const Id pin_id = NewId();
		Pin pin{PinKind::DataOut, std::move(name), std::move(type), {}, {{"index", std::to_string(indices.size())}}};
		if (!default_value.empty())
			pin.metadata.emplace(ParameterDefaultKey, std::move(default_value));
		entry->second.pins.emplace(pin_id, std::move(pin));
		const GraphPinAddress address{graph, entry->first, pin_id};
		if (!GraphEdit(std::move(revision), diagnostic))
			return std::nullopt;
		return address;
	}

	std::optional<GraphPinAddress> GraphDocument::AddMacroPort(Id graph, Id boundary, std::string name,
		std::string type, std::string default_value, Diagnostic& diagnostic)
	{
		const auto fail = [&](std::string message) -> std::optional<GraphPinAddress> {
			Fail(diagnostic, std::move(message));
			return std::nullopt;
		};
		const bool execution = type == "exec";
		std::string constraint;
		if (type.starts_with('$'))
			if (const auto separator = type.find('.'); separator != std::string::npos)
			{
				constraint = type.substr(separator + 1);
				type.resize(separator);
				if (!IsMacroTypeConstraint(constraint))
					return fail("Choose a macro constraint such as numeric or any.");
			}
		const bool wildcard = IsMacroTypeParameter(type);
		const auto value_type = ParsePinType(type);
		if (name.empty() || (!execution && !wildcard && !value_type) ||
			(!default_value.empty() && !wildcard && (!value_type || !ValidPinLiteral(*value_type, default_value))))
			return fail("Choose a port name, a value type or exec, and a compatible default.");
		auto revision = Current();
		const auto macro = revision.logic.graphs.find(graph);
		if (macro == revision.logic.graphs.end() || macro->second.kind != GraphKind::Macro)
			return fail("Select a macro graph.");
		const auto node = macro->second.nodes.find(boundary);
		if (node == macro->second.nodes.end() ||
			(node->second.operation != "macro_entry" && node->second.operation != "macro_exit"))
			return fail("Select the macro entry or exit node.");
		const bool input = node->second.operation == "macro_entry";
		const auto direction = execution ? (input ? PinKind::ExecOut : PinKind::ExecIn) :
			(input ? PinKind::DataOut : PinKind::DataIn);
		if (std::ranges::any_of(node->second.pins, [&](const auto& other) {
			return other.second.kind == direction && other.second.name == name;
		}))
			return fail("The macro boundary already has a port with that name and direction.");
		if (wildcard && !constraint.empty())
		{
			const auto key = std::string(MacroConstraintPrefix) + type.substr(1);
			const auto [bound, added] = macro->second.metadata.emplace(key, constraint);
			if (!added && bound->second != constraint)
				return fail("Use the same constraint on every port sharing the macro type parameter.");
		}
		Pin pin{direction, std::move(name), execution ? std::string{} : std::move(type)};
		if (input && !default_value.empty())
			pin.metadata.emplace(ParameterDefaultKey, std::move(default_value));
		else
			pin.default_value = std::move(default_value);
		const auto id = NewId();
		node->second.pins.emplace(id, std::move(pin));
		if (!GraphEdit(std::move(revision), diagnostic))
			return std::nullopt;
		return GraphPinAddress{graph, boundary, id};
	}

	std::optional<Id> GraphDocument::AddCall(Id graph, const Source& asset, Id function,
		NodePosition location, NodePosition result_position, Diagnostic& diagnostic, bool recoverable)
	{
		auto revision = Current();
		const auto parent = revision.logic.graphs.find(graph);
		if (parent == revision.logic.graphs.end())
		{
			Fail(diagnostic, "Select a graph to place the call.");
			return std::nullopt;
		}
		Signature signature;
		CompileError error;
		const bool local = asset.id == revision.logic.id;
		const auto& target_asset = local ? revision.logic : asset;
		const auto target = target_asset.graphs.find(function);
		const bool macro = target != target_asset.graphs.end() && target->second.kind == GraphKind::Macro;
		if (macro)
		{
			if (recoverable)
			{
				Fail(diagnostic, "recoverable calls require a function graph target");
				return std::nullopt;
			}
			std::map<Id, Pin> ports;
			if (!DescribeMacro(target_asset, function, ports, error))
			{
				Fail(diagnostic, "Macro target: " + error.message);
				return std::nullopt;
			}
			const auto node_id = NewId();
			Node node{"macro", {}, {{"graph", std::to_string(function)}}};
			if (!local)
				node.metadata.emplace("asset", std::to_string(asset.id));
			for (auto& [port, pin] : ports)
			{
				if (IsMacroTypeParameter(pin.type))
					pin.type = "?";
				pin.default_value.clear();
				pin.metadata.emplace(MacroPortKey, std::to_string(port));
				node.pins.emplace(NewId(), std::move(pin));
			}
			parent->second.nodes.emplace(node_id, std::move(node));
			revision.layout.nodes[graph][node_id] = location;
			if (!GraphEdit(std::move(revision), diagnostic))
				return std::nullopt;
			return node_id;
		}
		const auto generic_function = target != target_asset.graphs.end() &&
			target->second.kind == GraphKind::Function && std::ranges::any_of(target->second.nodes,
				[](const auto& entry) {
					return (entry.second.operation == "entry" || entry.second.operation == "return") &&
						std::ranges::any_of(entry.second.pins, [](const auto& pin) {
							return IsMacroTypeParameter(pin.second.type);
						});
				});
		if (generic_function)
		{
			if (recoverable)
			{
				Fail(diagnostic, "recoverable calls do not support generic function targets");
				return std::nullopt;
			}
			Source template_asset = target_asset;
			auto& template_graph = template_asset.graphs.at(function);
			template_graph.kind = GraphKind::Macro;
			for (auto& [id, boundary] : template_graph.nodes)
			{
				if (boundary.operation == "entry")
					boundary.operation = "macro_entry";
				else if (boundary.operation == "return")
					boundary.operation = "macro_exit";
			}
			std::map<Id, Pin> ports;
			if (!DescribeMacro(template_asset, function, ports, error))
			{
				Fail(diagnostic, "Generic function target: " + error.message);
				return std::nullopt;
			}
			std::map<Id, std::size_t> parameter_indices;
			std::set<std::size_t> parameter_values;
			std::size_t entry_execution_pins = 0, exit_execution_pins = 0, return_value_pins = 0;
			for (const auto& [node_id, boundary] : template_graph.nodes)
				if (boundary.operation == "macro_entry")
					for (const auto& [pin_id, pin] : boundary.pins)
					{
						if (pin.kind == PinKind::ExecOut)
							++entry_execution_pins;
						if (pin.kind == PinKind::DataOut)
						{
							const auto index = pin.metadata.find("index");
							std::size_t value = 0;
							if (index == pin.metadata.end())
							{
								Fail(diagnostic, "generic function parameters need contiguous indices");
								return std::nullopt;
							}
							const auto end = index->second.data() + index->second.size();
							const auto parsed = std::from_chars(index->second.data(), end, value);
							if (parsed.ec != std::errc{} || parsed.ptr != end || !parameter_indices.emplace(pin_id, value).second || !parameter_values.insert(value).second)
							{
								Fail(diagnostic, "generic function parameters need unique indices");
								return std::nullopt;
							}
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
			if (entry_execution_pins != 1 || exit_execution_pins != 1 || return_value_pins > 1 || (!parameter_values.empty() && *parameter_values.rbegin() != parameter_values.size() - 1))
			{
				Fail(diagnostic, "generic functions require one execution entry, one return and contiguous parameters");
				return std::nullopt;
			}
			const Id call_id = NewId();
			if (!call_id)
			{
				Fail(diagnostic, "ID space exhausted");
				return std::nullopt;
			}
			Node call{"call", {}, {{"graph", std::to_string(function)}}};
			if (!local)
				call.metadata.emplace("asset", std::to_string(asset.id));
			const Id execution_input = NewId(), execution_output = NewId();
			if (!execution_input || !execution_output)
			{
				Fail(diagnostic, "ID space exhausted");
				return std::nullopt;
			}
			call.pins.emplace(execution_input, Pin{PinKind::ExecIn, "in", {}, {}, {}});
			call.pins.emplace(execution_output, Pin{PinKind::ExecOut, "then", {}, {}, {}});
			for (const auto& [port, pin] : ports)
				if (pin.kind == PinKind::DataIn)
				{
					const auto index = parameter_indices.find(port);
					if (index == parameter_indices.end())
					{
						Fail(diagnostic, "generic function argument index is missing");
						return std::nullopt;
					}
					const auto id = NewId();
					if (!id)
					{
						Fail(diagnostic, "ID space exhausted");
						return std::nullopt;
					}
					call.pins.emplace(id, Pin{PinKind::DataIn, "arg" + std::to_string(index->second),
						IsMacroTypeParameter(pin.type) ? "?" : pin.type, {}, {}});
				}
			const auto result_pin = std::ranges::find_if(ports, [](const auto& item) { return item.second.kind == PinKind::DataOut; });
			if (result_pin != ports.end())
			{
				const auto result_id = NewId(), initial_id = NewId(), value_id = NewId();
				if (!result_id || !initial_id || !value_id)
				{
					Fail(diagnostic, "ID space exhausted");
					return std::nullopt;
				}
				const auto parsed_type = ParsePinType(result_pin->second.type);
				const auto type = IsMacroTypeParameter(result_pin->second.type) ? std::string("?") : result_pin->second.type;
				const auto initial = !parsed_type || IsEnumType(*parsed_type) || IsStructType(*parsed_type) || *parsed_type == ValueType::String ? "" : *parsed_type == ValueType::Bool ? "false" : "0";
				Node result{"local", {}, {}};
				result.pins.emplace(initial_id, Pin{PinKind::DataIn, "initial", type, initial, {}});
				result.pins.emplace(value_id, Pin{PinKind::DataOut, "value", type, {}, {}});
				call.metadata.emplace("result", std::to_string(result_id));
				parent->second.nodes.emplace(result_id, std::move(result));
				revision.layout.nodes[graph][result_id] = result_position;
			}
			parent->second.nodes.emplace(call_id, std::move(call));
			revision.layout.nodes[graph][call_id] = location;
			if (!GraphEdit(std::move(revision), diagnostic))
				return std::nullopt;
			return call_id;
		}
		if (!DescribeFunction(target_asset, function, signature, error))
		{
			Fail(diagnostic, "Call target: " + error.message);
			return std::nullopt;
		}
		const Id call_id = NewId();
		Node call{recoverable ? "try_call" : "call", {}, {{"graph", std::to_string(function)}}};
		if (!local)
			call.metadata.emplace("asset", std::to_string(asset.id));
		call.pins.emplace(NewId(), Pin{PinKind::ExecIn, "in", {}, {}, {}});
		if (recoverable)
		{
			call.pins.emplace(NewId(), Pin{PinKind::ExecOut, "success", {}, {}, {}});
			call.pins.emplace(NewId(), Pin{PinKind::ExecOut, "failure", {}, {}, {}});
		}
		else
			call.pins.emplace(NewId(), Pin{PinKind::ExecOut, "then", {}, {}, {}});
		for (std::size_t index = 0; index < signature.parameters.size(); ++index)
			call.pins.emplace(NewId(), Pin{PinKind::DataIn, "arg" + std::to_string(index),
				TypeName(signature.parameters[index]), {}, {}});
		if (signature.result != ValueType::Void)
		{
			const Id result_id = NewId();
			const std::string type(TypeName(signature.result));
			Node result{"local", {}, {}};
			result.pins.emplace(NewId(), Pin{PinKind::DataIn, "initial", type,
				signature.result == ValueType::Bool ? "false" :
				(IsEnumType(signature.result) || IsStructType(signature.result) ||
					signature.result == ValueType::String) ? "" : "0", {}});
			result.pins.emplace(NewId(), Pin{PinKind::DataOut, "value", type, {}, {}});
			call.metadata.emplace("result", std::to_string(result_id));
			parent->second.nodes.emplace(result_id, std::move(result));
			revision.layout.nodes[graph][result_id] = result_position;
		}
		parent->second.nodes.emplace(call_id, std::move(call));
		revision.layout.nodes[graph][call_id] = location;
		if (!GraphEdit(std::move(revision), diagnostic))
			return std::nullopt;
		return call_id;
	}

	bool GraphDocument::RefreshMacroCall(Id graph_id, Id node_id, const Source& asset,
		Diagnostic& diagnostic)
	{
		auto revision = Current();
		const auto graph = revision.logic.graphs.find(graph_id);
		if (graph == revision.logic.graphs.end())
			return Fail(diagnostic, "unknown graph");
		const auto node = graph->second.nodes.find(node_id);
		if (node == graph->second.nodes.end() || node->second.operation != "macro")
			return Fail(diagnostic, "select a macro call to refresh");
		const auto target = ReadGraphCall(node->second, revision.logic.id);
		if (target.asset != asset.id)
			return Fail(diagnostic, "macro asset identity changed");
		std::map<Id, Pin> ports;
		CompileError error;
		if (!DescribeMacro(asset, target.graph, ports, error))
			return Fail(diagnostic, "macro interface: " + error.message);

		std::map<Id, Id> existing;
		for (const auto& [pin_id, pin] : node->second.pins)
		{
			if (IsStructFieldPin(pin))
				continue;
			const auto port = ReadPinReference(pin, MacroPortKey);
			if (!port || !existing.emplace(port, pin_id).second)
				return Fail(diagnostic, "macro call has an invalid or duplicate stable port ID");
		}
		std::set<Id> removed_pins;
		for (const auto& [port, pin_id] : existing)
		{
			if (ports.contains(port))
				continue;
			removed_pins.insert(pin_id);
			std::vector<Id> pending{pin_id};
			for (std::size_t index = 0; index < pending.size(); ++index)
				for (const auto& [child_id, child] : node->second.pins)
					if (ReadPinReference(child, StructParentKey) == pending[index] &&
						removed_pins.insert(child_id).second)
						pending.push_back(child_id);
		}
		for (const auto edge : graph->second.edges)
			if (removed_pins.contains(edge.source) || removed_pins.contains(edge.destination))
				return Fail(diagnostic, "disconnect removed macro ports and expanded fields before refreshing");

		Node refreshed{"macro", {}, node->second.metadata};
		for (const auto& [port, declaration] : ports)
		{
			Pin pin = declaration;
			pin.default_value.clear();
			pin.metadata[MacroPortKey] = std::to_string(port);
			if (const auto prior = existing.find(port); prior != existing.end())
			{
				const auto& old = node->second.pins.at(prior->second);
				if (IsMacroTypeParameter(pin.type))
					pin.type = ParsePinType(old.type) ? old.type : "?";
				if (old.default_value.size() && pin.kind != PinKind::DataIn)
					return Fail(diagnostic, "a macro port default cannot move to an output");
				if (!old.default_value.empty() && ParsePinType(pin.type) &&
					!ValidPinLiteral(*ParsePinType(pin.type), old.default_value))
					return Fail(diagnostic, "updated macro port type rejects its saved default");
				pin.default_value = old.default_value;
				refreshed.pins.emplace(prior->second, std::move(pin));
				for (const auto& [child_id, child] : node->second.pins)
				{
					if (ReadPinReference(child, StructParentKey) != prior->second)
						continue;
					auto copy = child;
					copy.metadata[StructParentKey] = std::to_string(prior->second);
					refreshed.pins.emplace(child_id, std::move(copy));
				}
			}
			else
			{
				if (IsMacroTypeParameter(pin.type))
					pin.type = "?";
				const auto id = NewId();
				if (!id)
					return Fail(diagnostic, "pin ID space exhausted");
				refreshed.pins.emplace(id, std::move(pin));
			}
		}
		node->second = std::move(refreshed);
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::SetMacroCallPinType(Id graph_id, Id node_id, Id pin_id, std::string type,
		const Source& asset, Diagnostic& diagnostic)
	{
		auto revision = Current();
		const auto graph = revision.logic.graphs.find(graph_id);
		if (graph == revision.logic.graphs.end())
			return Fail(diagnostic, "unknown graph");
		const auto node = graph->second.nodes.find(node_id);
		if (node == graph->second.nodes.end() || node->second.operation != "macro")
			return Fail(diagnostic, "select a macro call to specialize");
		const auto target = ReadGraphCall(node->second, revision.logic.id);
		if (target.asset != asset.id)
			return Fail(diagnostic, "macro asset identity changed");
		const auto call_pin = node->second.pins.find(pin_id);
		if (call_pin == node->second.pins.end())
			return Fail(diagnostic, "select a macro call pin to specialize");
		const auto stable_port = ReadPinReference(call_pin->second, MacroPortKey);
		if (!stable_port)
			return Fail(diagnostic, "macro call pin has no stable boundary port ID");

		std::map<Id, Pin> ports;
		CompileError error;
		if (!DescribeMacro(asset, target.graph, ports, error))
			return Fail(diagnostic, "macro interface: " + error.message);
		const auto declaration = ports.find(stable_port);
		if (declaration == ports.end() || !IsMacroTypeParameter(declaration->second.type) ||
			declaration->second.kind != call_pin->second.kind)
			return Fail(diagnostic, "select a generic data pin from the current macro interface");
		const auto parsed_type = type == "?" ? std::optional<ValueType>{} : ParsePinType(type);
		if (type != "?" && (!parsed_type || *parsed_type == ValueType::Void))
			return Fail(diagnostic, "enter a concrete pin type or ? to restore inference");
		if (parsed_type && !call_pin->second.default_value.empty() &&
			!ValidPinLiteral(*parsed_type, call_pin->second.default_value))
			return Fail(diagnostic, "the selected type rejects this pin's saved default");
		if (call_pin->second.type == type)
		{
			diagnostic = {};
			return true;
		}
		call_pin->second.type = std::move(type);
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::AddNode(Id graph, Id id, Node node, NodePosition location, Diagnostic& diagnostic)
	{
		auto revision = Current();
		const auto parent = revision.logic.graphs.find(graph);
		if (parent == revision.logic.graphs.end() || !parent->second.nodes.emplace(id, std::move(node)).second)
			return Fail(diagnostic, "unknown graph or duplicate node ID");
		revision.layout.nodes[graph][id] = location;
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::RemoveNode(Id graph, Id node, Diagnostic& diagnostic)
	{
		auto revision = Current();
		const auto parent = revision.logic.graphs.find(graph);
		if (parent == revision.logic.graphs.end())
			return Fail(diagnostic, "unknown graph");
		auto removed = parent->second.nodes.extract(node);
		if (removed.empty())
			return Fail(diagnostic, "unknown node");
		const auto& pins = removed.mapped().pins;
		std::erase_if(parent->second.edges, [&pins](Edge edge)
		{
			return pins.contains(edge.source) || pins.contains(edge.destination);
		});
		revision.layout.nodes[graph].erase(node);
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::Connect(Id graph, Id source_pin, Id destination_pin, Diagnostic& diagnostic)
	{
		auto revision = Current();
		const auto parent = revision.logic.graphs.find(graph);
		if (parent == revision.logic.graphs.end())
			return Fail(diagnostic, "unknown graph");
		for (const auto& [node_id, node] : parent->second.nodes)
			if (node.pins.contains(destination_pin) && HasExpandedStructPin(node, destination_pin))
				return Fail(diagnostic, "collapse the struct input before connecting the whole value");
		parent->second.edges.push_back({source_pin, destination_pin});
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::ExpandStructPin(GraphPinAddress address, Id type_id, const Member& declaration,
		const std::map<std::string, std::string>& defaults, Diagnostic& diagnostic)
	{
		auto revision = Current();
		const auto graph = revision.logic.graphs.find(address.graph);
		if (graph == revision.logic.graphs.end())
			return Fail(diagnostic, "unknown graph");
		const auto node = graph->second.nodes.find(address.node);
		if (node == graph->second.nodes.end())
			return Fail(diagnostic, "unknown node");
		const auto pin = node->second.pins.find(address.pin);
		if (pin == node->second.pins.end() || IsExecPin(pin->second.kind))
			return Fail(diagnostic, "select a struct data pin");
		if (node->second.operation == "macro_entry" || node->second.operation == "macro_exit")
			return Fail(diagnostic, "expand the struct on a macro call or inside its body");
		const auto type = ParsePinType(pin->second.type);
		if (!type || !IsStructType(*type) || StructTypeId(*type) != type_id || declaration.kind != MemberKind::Struct ||
			declaration.metadata.empty() || declaration.metadata.size() > MaxStructFields)
			return Fail(diagnostic, "a valid struct declaration is required");
		if (HasExpandedStructPin(node->second, address.pin))
			return Fail(diagnostic, "this struct pin is already expanded");
		const bool input = pin->second.kind == PinKind::DataIn;
		if (input && ((node->second.operation == "local" && pin->second.name == "initial") ||
			std::ranges::any_of(graph->second.edges, [&](Edge edge) { return edge.destination == address.pin; })))
			return Fail(diagnostic, "cannot expand a wired input or local initializer");

		std::map<Id, StructFieldDeclaration> fields;
		for (const auto& [id, spec] : declaration.metadata)
		{
			const auto field = ParseStructField(id, spec);
			if (!field || !fields.emplace(field->id, *field).second)
				return Fail(diagnostic, "invalid or duplicate struct field declaration");
		}
		for (const auto& [id, field] : fields)
		{
			auto field_type = TypeName(field.type);
			std::string initial;
			if (input)
			{
				if (const auto value = defaults.find(field_type); value != defaults.end())
					initial = value->second;
				else if (IsNumeric(field.type))
					initial = "0";
				else if (field.type == ValueType::Bool)
					initial = "false";
			}
			const auto child_id = NewId();
			if (!child_id)
				return Fail(diagnostic, "pin ID space exhausted");
			node->second.pins.emplace(child_id, Pin{pin->second.kind,
				std::string(field.name), std::move(field_type), std::move(initial),
				{{StructParentKey, std::to_string(address.pin)}, {StructFieldKey, std::to_string(id)}}});
		}
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::CollapseStructPin(GraphPinAddress address, Diagnostic& diagnostic)
	{
		auto revision = Current();
		const auto graph = revision.logic.graphs.find(address.graph);
		if (graph == revision.logic.graphs.end())
			return Fail(diagnostic, "unknown graph");
		const auto node = graph->second.nodes.find(address.node);
		if (node == graph->second.nodes.end() || !node->second.pins.contains(address.pin))
			return Fail(diagnostic, "unknown pin");
		std::multimap<Id, Id> children;
		for (const auto& [id, pin] : node->second.pins)
			if (const auto parent = ReadPinReference(pin, StructParentKey))
				children.emplace(parent, id);
		std::set<Id> removed;
		std::vector<Id> pending{address.pin};
		for (std::size_t i = 0; i < pending.size(); ++i)
		{
			const auto [begin, end] = children.equal_range(pending[i]);
			for (auto child = begin; child != end; ++child)
				if (removed.insert(child->second).second)
					pending.push_back(child->second);
		}
		if (removed.empty() || removed.contains(address.pin))
			return Fail(diagnostic, "select an expanded struct pin");
		for (const auto edge : graph->second.edges)
			if (removed.contains(edge.source) || removed.contains(edge.destination))
				return Fail(diagnostic, "disconnect expanded fields before collapsing the pin");
		for (const auto id : removed)
			node->second.pins.erase(id);
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::Disconnect(Id graph, Edge edge, Diagnostic& diagnostic)
	{
		auto revision = Current();
		const auto parent = revision.logic.graphs.find(graph);
		if (parent == revision.logic.graphs.end() || std::erase(parent->second.edges, edge) == 0)
			return Fail(diagnostic, "unknown wire");
		diagnostic = {};
		Commit(std::move(revision));
		return true;
	}

	bool GraphDocument::SetDefault(Id graph, Id node, Id pin, std::string value, Diagnostic& diagnostic)
	{
		return SetDefaults({{{graph, node, pin}, std::move(value)}}, diagnostic);
	}

	bool GraphDocument::SetDefaults(const std::map<GraphPinAddress, std::string>& values, Diagnostic& diagnostic)
	{
		auto revision = Current();
		bool changed = false;
		for (const auto& [address, value] : values)
		{
			const auto parent = revision.logic.graphs.find(address.graph);
			if (parent == revision.logic.graphs.end())
				return Fail(diagnostic, "unknown graph #" + std::to_string(address.graph));
			const auto item = parent->second.nodes.find(address.node);
			if (item == parent->second.nodes.end())
				return Fail(diagnostic, "unknown node #" + std::to_string(address.node));
			const auto port = item->second.pins.find(address.pin);
			const auto prior = port == item->second.pins.end() ? std::nullopt :
				EditablePinDefault(parent->second.kind, item->second, port->second);
			if (!prior)
				return Fail(diagnostic, "expected a data input or function parameter at pin #" + std::to_string(address.pin));
			if (*prior == value)
				continue;
			changed = true;
			if (port->second.kind == PinKind::DataIn)
				port->second.default_value = value;
			else if (value.empty())
				port->second.metadata.erase(ParameterDefaultKey);
			else
				port->second.metadata.insert_or_assign(ParameterDefaultKey, value);
		}
		if (!changed)
		{
			diagnostic = {};
			return true;
		}
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::MoveNode(Id graph, Id node, NodePosition location, Diagnostic& diagnostic)
	{
		const auto parent = Current().logic.graphs.find(graph);
		if (parent == Current().logic.graphs.end() || !parent->second.nodes.contains(node))
			return Fail(diagnostic, "unknown node");
		auto revision = Current();
		revision.layout.nodes[graph][node] = location;
		diagnostic = {};
		Commit(std::move(revision));
		return true;
	}

	bool GraphDocument::ApplyMergedRevision(GraphRevision revision, Diagnostic& diagnostic)
	{
		const auto& working = Current();
		if (revision.logic.id != working.logic.id)
			return Fail(diagnostic, "merge source must match the open asset");
		if (!CheckLayout(revision.logic, revision.layout, diagnostic))
			return false;
		const auto populated = [](const auto& item) { return !item.second.empty(); };
		if (CanonicalLogic(revision.logic) == CanonicalLogic(working.logic) &&
			std::ranges::equal(revision.layout.nodes | std::views::filter(populated),
				working.layout.nodes | std::views::filter(populated)))
		{
			diagnostic = {};
			return true;
		}
		return GraphEdit(std::move(revision), diagnostic);
	}

	bool GraphDocument::Undo()
	{
		if (position == 0)
			return false;
		--position;
		return true;
	}

	bool GraphDocument::Redo()
	{
		if (position + 1 == history.size())
			return false;
		++position;
		return true;
	}

	bool GraphDocument::Save(const std::filesystem::path& destination, Diagnostic& diagnostic)
	{
		diagnostic = {};
		if (destination.extension() != ".bf")
			return Fail(diagnostic, "graph path must end in .bf");
		const auto layout_path = LayoutPath(destination);
		std::optional<std::string> existing_source;
		std::optional<std::string> existing_layout;
		if (!ReadFile(destination, existing_source, diagnostic) ||
			!ReadFile(layout_path, existing_layout, diagnostic))
			return false;
		if (destination == path)
		{
			if (existing_source != disk_source || existing_layout != disk_layout)
				return Fail(diagnostic, "graph source or layout changed on disk");
		}
		else if (existing_source || existing_layout)
			return Fail(diagnostic, "save destination already exists");

		auto logic = CanonicalLogic(Current().logic);
		std::ostringstream positions;
		WriteLayout(positions, Current().layout);
		auto layout = std::move(positions).str();
		const bool write_source = existing_source != logic;
		const bool write_layout = existing_layout != layout;
		TemporaryFiles temp;
		if (write_source || write_layout)
		{
			const auto parent = destination.has_parent_path() ? destination.parent_path() : std::filesystem::path(".");
			if (!temp.Create(parent, diagnostic) ||
				(write_source && !WriteFile(temp.directory / "source", logic, diagnostic)) ||
				(write_layout && !WriteFile(temp.directory / "layout", layout, diagnostic)))
				return false;
			if (write_source && !Replace(temp.directory / "source", destination, diagnostic))
				return false;
		}

		path = destination;
		disk_source = std::move(logic);
		disk_layout = std::move(existing_layout);
		if (write_layout && !Replace(temp.directory / "layout", layout_path, diagnostic))
			return false;
		disk_layout = std::move(layout);
		saved = Snapshot();
		return true;
	}
}
