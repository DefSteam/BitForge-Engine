#include "GraphDocument.h"
#include "Compiler.h"
#include "GraphMerge.h"
#include "GraphSearch.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

using namespace bitforge::scripting;

namespace
{
	void Require(bool condition, std::string_view message)
	{
		if (!condition)
			throw std::runtime_error(std::string(message));
	}

	struct TemporaryProject
	{
		std::filesystem::path path;

		TemporaryProject()
		{
			const auto timestamp = std::chrono::steady_clock::now().time_since_epoch().count();
			path = std::filesystem::temp_directory_path() / ("bitforge-graph-document-" + std::to_string(timestamp));
			Require(std::filesystem::create_directory(path), "create temporary project");
		}

		~TemporaryProject()
		{
			std::error_code ignored;
			std::filesystem::remove_all(path, ignored);
		}
	};

	void CheckExpandedPins(const std::filesystem::path& path)
	{
		Diagnostic diagnostic;
		auto loaded = GraphDocument::Open(path, diagnostic);
		Require(loaded.has_value(), diagnostic.message);
		auto& document = *loaded;
		const GraphPinAddress root{5570, 5578, 5580};
		const GraphPinAddress item{5570, 5578, 5581};
		const auto initial = document.Snapshot();
		Require(!document.CollapseStructPin(root, diagnostic) &&
			!document.Connect(root.graph, 5573, root.pin, diagnostic) &&
			document.Snapshot() == initial, "expanded edits keep the connected fields and prevent whole-value input wires");
		for (const auto edge : {Edge{5575, 5582}, Edge{5576, 5583}, Edge{5577, 5584}})
			Require(document.Disconnect(root.graph, edge, diagnostic), "disconnect authored child");
		const auto before = document.Snapshot();
		Require(document.CollapseStructPin(root, diagnostic) &&
			document.Current().logic.graphs.at(root.graph).nodes.at(root.node).pins.size() == 2,
			"collapse removes nested child pins and keeps the parent");
		Require(document.Undo() && document.Snapshot() == before && document.Redo(),
			"collapse is one edit and undo restores the exact field IDs");
		Require(document.Connect(root.graph, 5573, root.pin, diagnostic) &&
			!document.ExpandStructPin(root, 5292, initial->logic.members.at(5292), {}, diagnostic) &&
			document.Disconnect(root.graph, {5573, root.pin}, diagnostic),
			"cannot split a wired input");
		const auto& members = initial->logic.members;
		Require(document.ExpandStructPin(root, 5292, members.at(5292), {}, diagnostic), diagnostic.message);
		const auto& after = document.Current().logic.graphs.at(root.graph).nodes.at(root.node).pins;
		Require(after.size() == 3 && after.rbegin()->first > 5584, "expansion allocates a new child identity");
		const auto nested_id = after.rbegin()->first;
		const GraphPinAddress nested{item.graph, item.node, nested_id};
		Require(document.ExpandStructPin(nested, 5290, members.at(5290), {{"enum:4890", "123"}}, diagnostic),
			"expand a struct-valued child with enum defaults");
		const auto& expanded = document.Current().logic.graphs.at(root.graph).nodes.at(root.node).pins;
		Require(expanded.at(nested_id + 1).default_value == "0" &&
			expanded.at(nested_id + 3).default_value == "123", "expansion initializes scalar and enum children");
		TemporaryProject project;
		const auto destination = project.path / "Structs.bf";
		Require(document.Save(destination, diagnostic), diagnostic.message);
		auto reopened = GraphDocument::Open(destination, diagnostic);
		Require(reopened && reopened->Current().logic.graphs.at(root.graph).nodes.at(root.node).pins == expanded,
			"save and reopen preserve parent links, field IDs, and defaults");
		Require(reopened->AddParameter(root.graph, "Count", "i32", {}, diagnostic).has_value(),
			"expanded output fields do not occupy parameter names or indices");
	}

	void CheckMergeTransaction(const std::filesystem::path& path)
	{
		Diagnostic diagnostic;
		auto loaded = GraphDocument::Open(path, diagnostic);
		Require(loaded.has_value(), "open graph for merge transaction");
		auto& document = *loaded;
		const auto baseline = document.Snapshot();
		Require(document.MoveNode(101, 102, {16, 32}, diagnostic), "prepare a local layout edit");
		const auto working = document.Snapshot();
		auto incoming = working->logic;
		incoming.graphs.at(101).name = "Merged";
		incoming.graphs.at(101).nodes.emplace(110, Node{"return", {}, {}});
		auto incoming_layout = baseline->layout;
		incoming_layout.nodes[101][110] = {256, 64};
		const auto layout = MergeGraphLayouts(incoming, {baseline->logic, baseline->layout},
			{working->logic, working->layout}, {incoming, incoming_layout});
		Require(layout.layout && document.ApplyMergedRevision({incoming, *layout.layout}, diagnostic) &&
			document.Current().layout.nodes.at(101).at(102).x == 16 &&
			document.Current().layout.nodes.at(101).at(110).x == 256,
			"merge keeps local positions and imports positions for newly added nodes");
		const auto merged = document.Snapshot();
		Require(document.ApplyMergedRevision({incoming, *layout.layout}, diagnostic) && document.Snapshot() == merged,
			"a no-op merge leaves history intact");
		Require(document.Undo() && document.Snapshot() == working &&
			document.Redo() && document.Snapshot() == merged, "merge is one undoable edit");
		incoming.graphs.at(101).edges.push_back({103, 999});
		Require(!document.ApplyMergedRevision({std::move(incoming), *layout.layout}, diagnostic) && document.Snapshot() == merged,
			"invalid merged source leaves the transaction untouched");
		auto position_only = document.Current();
		position_only.layout.nodes[101][102] = {512, -32};
		Require(document.ApplyMergedRevision(std::move(position_only), diagnostic) &&
			document.Current().layout.nodes.at(101).at(102).x == 512 && document.Undo() &&
			document.Snapshot() == merged, "position-only merge can be undone");
	}

	void CheckRenameTransaction(const std::filesystem::path& path)
	{
		Diagnostic diagnostic;
		auto loaded = GraphDocument::Open(path.parent_path() / "FloatingPoint.bf", diagnostic);
		Require(loaded.has_value(), "open a multi-graph document");
		auto& document = *loaded;
		const auto baseline = document.Snapshot();
		Require(!document.RenameGraphs({{501, "Sum"}, {540, "   "}}, diagnostic) &&
			document.Snapshot() == baseline, "invalid name rejects the entire batch");
		Require(!document.RenameGraphs({{501, "Sum"}, {999, "Missing"}}, diagnostic) &&
			document.Snapshot() == baseline, "unknown graph rejects the entire batch");
		Require(document.RenameGraphs({{501, "Add constants"}}, diagnostic) &&
			document.Snapshot() == baseline, "unchanged names leave history intact");
		Require(document.RenameGraphs({{501, "Sum"}, {540, "Double"}}, diagnostic), "rename multiple graphs");
		const auto renamed = document.Snapshot();
		Require(renamed->logic.graphs.at(501).name == "Sum" && renamed->logic.graphs.at(540).name == "Double" &&
			renamed->layout.nodes == baseline->layout.nodes &&
			renamed->logic.graphs.at(580) == baseline->logic.graphs.at(580), "rename preserves layout and caller records");

		auto other = baseline->logic;
		other.id = 1500;
		auto caller = other.graphs.at(580);
		other.graphs.clear();
		caller.nodes.at(587).metadata["asset"] = "500";
		other.graphs.emplace(580, std::move(caller));
		const Source* assets[]{&renamed->logic, &other};
		ProgramIR program;
		CompileError error;
		Require(Compile(assets, {}, program, error), "local and cross-asset calls compile after the rename");
		for (const auto* source : assets)
		{
			const auto hits = FindGraphReferences(*source, {GraphSymbolKind::Graph, 500, 540});
			Require(hits.size() == 1 && hits.front().location.node == 587, "reference lookup finds the same calls");
		}
		Require(document.Undo() && document.Snapshot() == baseline && document.Redo() &&
			document.Snapshot() == renamed, "batch rename is one undoable edit");
		TemporaryProject project;
		const auto destination = project.path / "Renamed.bf";
		Require(document.Save(destination, diagnostic), "save renamed graphs");
		const auto reopened = GraphDocument::Open(destination, diagnostic);
		Require(reopened && reopened->Current().logic.graphs.at(540).name == "Double",
			"renamed label and stable graph ID round trip");
	}

	void CheckRemoveGraphTransaction(const std::filesystem::path& path)
	{
		Diagnostic diagnostic;
		auto loaded = GraphDocument::Open(path, diagnostic);
		Require(loaded.has_value(), "open graph asset for graph deletion");
		auto& document = *loaded;
		const auto original = document.Snapshot();
		Require(!document.RemoveGraph(101, {}, diagnostic) && document.Snapshot() == original,
			"deletion cannot leave an asset without graphs");
		Require(document.AddGraph(130, GraphKind::Function, "Disposable", diagnostic), "add a disposable function");
		Require(document.AddNode(130, 131, Node{"comment"}, {64, 96}, diagnostic), "place a node in the disposable graph");
		const auto before_delete = document.Snapshot();

		Source external;
		external.id = 1400;
		external.kind = AssetKind::Library;
		Graph caller;
		caller.kind = GraphKind::Function;
		caller.name = "Caller";
		caller.nodes.emplace(1402, Node{"call", {}, {{"asset", "100"}, {"graph", "130"}}});
		external.graphs.emplace(1401, std::move(caller));
		const Source* external_assets[]{&external};
		Require(!document.RemoveGraph(130, external_assets, diagnostic) && document.Snapshot() == before_delete &&
			diagnostic.message.find("asset #1400 graph #1401") != std::string::npos,
			"cross-asset callers prevent deleting a referenced function");
		Require(document.AddGraph(160, GraphKind::Function, "Local caller", diagnostic) &&
			document.AddNode(160, 161, Node{"call", {}, {{"graph", "130"}}}, {32, 48}, diagnostic),
			"author a local reference to the disposable function");
		const auto before_local_reference_check = document.Snapshot();
		Require(!document.RemoveGraph(130, {}, diagnostic) && document.Snapshot() == before_local_reference_check &&
			diagnostic.message.find("graph #160") != std::string::npos,
			"local callers prevent deleting a referenced function");
		Require(document.RemoveGraph(160, {}, diagnostic), "remove the now-unused local caller");

		Require(document.AddGraph(150, GraphKind::Event, "Attached event", diagnostic), "add an event graph");
		const auto before_event_delete = document.Snapshot();
		Require(!document.RemoveGraph(150, {}, diagnostic) && document.Snapshot() == before_event_delete,
			"event graphs cannot be deleted while scene hooks are outside the graph index");

		Require(document.RemoveGraph(130, {}, diagnostic) &&
			!document.Current().logic.graphs.contains(130) && !document.Current().layout.nodes.contains(130),
			"deleting an unreferenced function removes its graph and layout together");
		const auto deleted = document.Snapshot();
		Require(document.Undo() && document.Snapshot() == before_event_delete &&
			document.Redo() && document.Snapshot() == deleted,
			"graph deletion is one undoable document transaction");
	}

	void CheckDefaultBatch(const std::filesystem::path& path)
	{
		Diagnostic diagnostic;
		auto loaded = GraphDocument::Open(path.parent_path() / "FloatingPoint.bf", diagnostic);
		Require(loaded.has_value(), "open a document for batch defaults");
		auto& document = *loaded;
		const auto baseline = document.Snapshot();
		std::map<GraphPinAddress, std::string> values;
		for (const auto graph : {501, 540})
			for (const auto& [node_id, node] : baseline->logic.graphs.at(graph).nodes)
				for (const auto& [pin_id, pin] : node.pins)
					if (pin_id == 507 || pin_id == 548)
						values.emplace(GraphPinAddress{Id(graph), node_id, pin_id}, "3.5");
		const GraphPinAddress parameter{540, 541, 543};
		values.emplace(parameter, "1.25");
		Require(values.size() == 3, "locate input and parameter defaults in two graphs");
		auto invalid = values;
		invalid.emplace(GraphPinAddress{999, 1, 2}, "0");
		Require(!document.SetDefaults(invalid, diagnostic) && document.Snapshot() == baseline,
			"invalid address rolls back the entire batch");
		Require(document.SetDefaults(values, diagnostic), "batch updates valid input and parameter defaults");
		const auto updated = document.Snapshot();
		for (const auto& [address, value] : values)
		{
			const auto& graph = updated->logic.graphs.at(address.graph);
			const auto& node = graph.nodes.at(address.node);
			Require(EditablePinDefault(graph.kind, node, node.pins.at(address.pin)) == value,
				"batch applied the value to the intended pin");
		}
		Require(updated->layout.nodes == baseline->layout.nodes &&
			document.SetDefaults(values, diagnostic) && document.Snapshot() == updated,
			"defaults keep node positions and no-op batches preserve history");
		Require(document.Undo() && document.Snapshot() == baseline && document.Redo() &&
			document.Snapshot() == updated, "batch defaults are one undoable edit");
		TemporaryProject project;
		const auto destination = project.path / "Defaults.bf";
		Require(document.Save(destination, diagnostic), "save parameter default metadata");
		auto reopened = GraphDocument::Open(destination, diagnostic);
		Require(reopened && reopened->Current().logic.graphs.at(540).nodes.at(541).pins.at(543)
			.metadata.at(ParameterDefaultKey) == "1.25", "parameter default survives saving and reopening");
		Require(reopened->SetDefault(540, 541, 543, "", diagnostic) &&
			!reopened->Current().logic.graphs.at(540).nodes.at(541).pins.at(543).metadata.contains(ParameterDefaultKey),
			"clearing a parameter default resets it to required");
	}

	void CheckFunctionAuthoring(const std::filesystem::path& path)
	{
		Diagnostic diagnostic;
		auto sample = GraphDocument::Open(path, diagnostic);
		auto library = GraphDocument::Open(path.parent_path().parent_path() / "ControlFlow" / "Defaults.bf", diagnostic);
		Require(sample && library, "open function authoring samples");
		auto source = sample->Current().logic;
		source.graphs.at(101).nodes.at(104).pins.at(106).type = "u32";
		auto draft = GraphDocument::Create(std::move(source), diagnostic);
		Require(draft.has_value(), "create the caller document");
		auto& document = *draft;
		const auto parameter = document.AddParameter(101, "seed", "u32", "30", diagnostic);
		Require(parameter && parameter->node == 102, "append a typed parameter on entry");
		const auto before_call = document.Snapshot();
		Require(!document.AddParameter(101, "other", "bool", "", diagnostic) &&
			!document.AddParameter(101, "seed", "u32", "1", diagnostic) &&
			!document.AddParameter(101, "bad", "u32", "-1", diagnostic) &&
			document.Snapshot() == before_call, "parameter validation rejects edits atomically");
		const auto& callee_asset = library->Current().logic;
		Require(!document.AddCall(101, callee_asset, 1, {}, {}, diagnostic) &&
			document.Snapshot() == before_call, "invalid target leaves document untouched");
		const auto call = document.AddCall(101, callee_asset, 1301, {100, 200}, {300, 400}, diagnostic);
		Require(call.has_value(), "create a call and result local");
		const auto authored = document.Snapshot();
		const auto& nodes = authored->logic.graphs.at(101).nodes;
		const auto result = ReadNodeReference(nodes.at(*call), "result");
		Require(result && nodes.at(result).operation == "local" && authored->layout.nodes.at(101).contains(result),
			"call owns a reference to a placed, typed result local");
		Require(document.Undo() && document.Snapshot() == before_call && document.Redo() &&
			document.Snapshot() == authored, "call and result local are one transaction");
		const auto find_pin = [](const Node& node, std::string_view name) {
			for (const auto& [id, pin] : node.pins)
				if (pin.name == name)
					return id;
			return Id{};
		};
		Require(document.Disconnect(101, {103, 105}, diagnostic) &&
			document.Connect(101, 103, find_pin(nodes.at(*call), "in"), diagnostic) &&
			document.Connect(101, find_pin(nodes.at(*call), "then"), 105, diagnostic) &&
			document.Connect(101, parameter->pin, find_pin(nodes.at(*call), "arg0"), diagnostic) &&
			document.Connect(101, find_pin(nodes.at(result), "value"), 106, diagnostic),
			"wire the authored call, required argument and returned local");
		TemporaryProject saved;
		const auto file = saved.path / "Caller.bf";
		Require(document.Save(file, diagnostic), "save function authoring edits");
		const auto reopened = GraphDocument::Open(file, diagnostic);
		Require(reopened && FindGraphReferences(reopened->Current().logic, {GraphSymbolKind::Graph, 1300, 1301}).size() == 1,
			"the authored call keeps its cross-asset identity after reopening");
		const Source* inputs[]{&reopened->Current().logic, &callee_asset};
		ProgramIR program;
		CompileError error;
		Require(Compile(inputs, {}, program, error) &&
			program.functions.at({100, 101}).signature == Signature{{ValueType::U32}, ValueType::U32},
			"authored graph uses the new signature and callee");

		auto recoverable_source = sample->Current().logic;
		recoverable_source.graphs.at(101).nodes.at(104).pins.at(106).type = "u32";
		auto recoverable_draft = GraphDocument::Create(std::move(recoverable_source), diagnostic);
		Require(recoverable_draft.has_value(), "create a recoverable-call caller document");
		const auto recoverable_parameter = recoverable_draft->AddParameter(101, "seed", "u32", "30", diagnostic);
		Require(recoverable_parameter.has_value(), "add the recoverable caller argument");
		const auto recoverable_call = recoverable_draft->AddCall(101, callee_asset, 1301,
			{100, 200}, {300, 400}, diagnostic, true);
		Require(recoverable_call.has_value(), "create a recoverable call and result local");
		const auto recoverable_snapshot = recoverable_draft->Snapshot();
		const auto& recoverable_node = recoverable_snapshot->logic.graphs.at(101).nodes.at(*recoverable_call);
		const auto has_pin = [&](std::string_view name, PinKind kind) {
			return std::ranges::any_of(recoverable_node.pins, [&](const auto& entry) {
				return entry.second.name == name && entry.second.kind == kind;
			});
		};
		Require(recoverable_node.operation == "try_call" && has_pin("success", PinKind::ExecOut) &&
			has_pin("failure", PinKind::ExecOut) && !has_pin("then", PinKind::ExecOut) &&
			ReadNodeReference(recoverable_node, "result") != 0,
			"recoverable call exposes success/failure execution pins and a typed result local");
		Source macro_asset = callee_asset;
		macro_asset.graphs.at(1301).kind = GraphKind::Macro;
		Require(!recoverable_draft->AddCall(101, macro_asset, 1301, {500, 200}, {}, diagnostic, true),
			"recoverable call rejects macro targets");
	}

	void CheckMacroAuthoring(const std::filesystem::path& path)
	{
		Diagnostic diagnostic;
		auto loaded = GraphDocument::Open(path, diagnostic);
		Require(loaded.has_value(), diagnostic.message);
		auto& document = *loaded;
		const auto macro = document.NewId();
		Require(document.AddGraph(macro, GraphKind::Macro, "Forward a value", diagnostic), diagnostic.message);
		const auto& boundaries = document.Current().logic.graphs.at(macro).nodes;
		const auto entry = boundaries.begin()->first;
		const auto exit = boundaries.rbegin()->first;
		const auto input = document.AddMacroPort(macro, entry, "input", "$Number.numeric", "57", diagnostic);
		const auto output = document.AddMacroPort(macro, exit, "output", "$Number", "", diagnostic);
		Require(input && output && document.Connect(macro, input->pin, output->pin, diagnostic),
			"author and wire a typed macro interface");
		const auto before_call = document.Snapshot();
		const auto call = document.AddCall(101, before_call->logic, macro, {100, 200}, {}, diagnostic);
		Require(call.has_value(), diagnostic.message);
		const auto authored = document.Snapshot();
		const auto& node = authored->logic.graphs.at(101).nodes.at(*call);
		Require(node.operation == "macro" && node.pins.size() == 2 &&
			ReadPinReference(node.pins.begin()->second, MacroPortKey) == input->pin &&
			node.pins.begin()->second.type == "?" && node.pins.begin()->second.default_value.empty() &&
			ReadPinReference(node.pins.rbegin()->second, MacroPortKey) == output->pin,
			"macro call retains boundary port identities, wildcard type and inherited default");
		Require(document.Undo() && document.Snapshot() == before_call && document.Redo() &&
			document.Snapshot() == authored, "placing a macro call is one transaction");
		Require(document.Connect(101, node.pins.rbegin()->first, 106, diagnostic), "wire the macro output to the return");
		const auto call_pin = [&](Id stable_port) {
			for (const auto& [id, pin] : document.Current().logic.graphs.at(101).nodes.at(*call).pins)
				if (ReadPinReference(pin, MacroPortKey) == stable_port)
					return id;
			return Id{};
		};
		const auto stable_input = call_pin(input->pin);
		const auto initial_call_state = document.Snapshot();
		Require(!document.SetMacroCallPinType(101, *call, stable_input, "unknown", document.Current().logic, diagnostic) &&
			document.Snapshot() == initial_call_state,
			"reject an unknown call-site type without changing the document");
		Require(!document.SetMacroCallPinType(101, *call, stable_input, "void", document.Current().logic, diagnostic) &&
			document.Snapshot() == initial_call_state,
			"reject void as a macro call-pin specialization");
		auto fixed_definition = document.Current().logic;
		fixed_definition.graphs.at(macro).nodes.at(input->node).pins.at(input->pin).type = "i32";
		Require(!document.SetMacroCallPinType(101, *call, stable_input, "f64", fixed_definition, diagnostic) &&
			document.Snapshot() == initial_call_state,
			"reject specialization when the stable port is no longer generic");
		Require(document.SetDefault(101, *call, stable_input, "not a number", diagnostic), diagnostic.message);
		const auto invalid_default_state = document.Snapshot();
		Require(!document.SetMacroCallPinType(101, *call, stable_input, "i32", document.Current().logic, diagnostic) &&
			document.Snapshot() == invalid_default_state,
			"reject a specialization that invalidates the call pin's saved default");
		Require(document.SetDefault(101, *call, stable_input, "", diagnostic), diagnostic.message);
		const auto before_specialization = document.Snapshot();
		Require(document.SetMacroCallPinType(101, *call, stable_input, "i32", document.Current().logic, diagnostic),
			diagnostic.message.empty() ? "set an explicit call-site specialization" : diagnostic.message);
		const auto specialized = document.Snapshot();
		Require(document.Undo() && document.Snapshot() == before_specialization && document.Redo() &&
			document.Snapshot() == specialized,
			"explicit macro specialization is one undoable edit");
		Require(document.SetMacroCallPinType(101, *call, stable_input, "?", document.Current().logic, diagnostic) &&
			document.Current().logic.graphs.at(101).nodes.at(*call).pins.at(stable_input).type == "?" &&
			document.Undo() && document.Snapshot() == specialized && document.Redo(),
			"restore inferred type and retain the specialization through undo/redo");
		Require(document.Undo() && document.Snapshot() == specialized,
			"restore explicit specialization for the refresh check");
		const auto stable_output = call_pin(output->pin);
		auto removed_output = document.Current().logic;
		removed_output.graphs.at(macro).nodes.at(output->node).pins.erase(output->pin);
		Require(!document.RefreshMacroCall(101, *call, removed_output, diagnostic) &&
			document.Current().logic.graphs.at(101).nodes.at(*call).pins.contains(stable_output),
			"refresh refuses to discard a removed port that still has a wire");
		auto updated = document.Current().logic;
		updated.graphs.at(macro).nodes.at(output->node).pins.at(output->pin).name = "renamed output";
		updated.graphs.at(macro).nodes.at(input->node).pins.emplace(9900,
			Pin{PinKind::DataOut, "extra", "i32", "", {}});
		Require(document.RefreshMacroCall(101, *call, updated, diagnostic), diagnostic.message);
		auto revision = document.Current();
		revision.logic.graphs.at(macro) = updated.graphs.at(macro);
		Require(document.ApplyMergedRevision(std::move(revision), diagnostic),
			"apply the updated macro definition to the authoring document");
		const auto& refreshed = document.Current().logic.graphs.at(101).nodes.at(*call);
		Require(refreshed.pins.contains(stable_output) && refreshed.pins.at(stable_input).type == "i32" &&
			refreshed.pins.size() == 3 &&
			std::ranges::any_of(refreshed.pins, [](const auto& entry) {
				return ReadPinReference(entry.second, MacroPortKey) == 9900 && entry.second.type == "i32";
			}) && std::ranges::find(document.Current().logic.graphs.at(101).edges,
				Edge{stable_output, 106}) != document.Current().logic.graphs.at(101).edges.end(),
			"refresh preserves connected stable ports and adds new interface ports");
		auto removed_unwired = document.Current().logic;
		removed_unwired.graphs.at(macro).nodes.at(input->node).pins.erase(9900);
		Require(document.RefreshMacroCall(101, *call, removed_unwired, diagnostic),
			"remove a retired unconnected port from its call");
		revision = document.Current();
		revision.logic.graphs.at(macro) = removed_unwired.graphs.at(macro);
		Require(document.ApplyMergedRevision(std::move(revision), diagnostic) &&
			document.Current().logic.graphs.at(101).nodes.at(*call).pins.size() == 2,
			"refresh removes a retired port that has no connections");
		TemporaryProject project;
		const auto file = project.path / "Macros.bf";
		Require(document.Save(file, diagnostic), diagnostic.message);
		const auto reopened = GraphDocument::Open(file, diagnostic);
		Require(reopened && FindGraphReferences(reopened->Current().logic, {GraphSymbolKind::Graph, 100, macro}).size() == 1,
			"saved macro references resolve by stable graph ID");
		const Source* inputs[]{&reopened->Current().logic};
		ProgramIR ir;
		CompileError error;
		Require(Compile(inputs, {}, ir, error) && ir.functions.size() == 1 &&
			ir.functions.at({100, 101}).blocks.back().instructions.front().constant == 57,
			"compile a macro authored through the document and resolve the inherited default");
	}

	void CheckGenericFunctionAuthoring(const std::filesystem::path& path)
	{
		Diagnostic diagnostic;
		auto document = GraphDocument::Open(path, diagnostic);
		auto library = GraphDocument::Open(path.parent_path().parent_path() / "ControlFlow" / "GenericMacros.bf", diagnostic);
		Require(document && library, "open generic function authoring samples");
		const auto parameter = document->AddParameter(101, "value", "i32", "7", diagnostic);
		Require(parameter.has_value(), diagnostic.message.empty() ? "add a generic caller parameter" : diagnostic.message);
		const auto before_call = document->Snapshot();
		const auto call = document->AddCall(101, library->Current().logic, 6480, {120, 180}, {340, 180}, diagnostic);
		Require(call.has_value(), diagnostic.message.empty() ? "place a generic function call" : diagnostic.message);
		const auto authored = document->Snapshot();
		const auto& graph = authored->logic.graphs.at(101);
		const auto& call_node = graph.nodes.at(*call);
		const auto result = ReadNodeReference(call_node, "result");
		const auto find_pin = [](const Node& node, std::string_view name) {
			for (const auto& [id, pin] : node.pins)
				if (pin.name == name)
					return id;
			return Id{};
		};
		Require(call_node.operation == "call" && result && graph.nodes.at(result).operation == "local" &&
			graph.nodes.at(*call).pins.at(find_pin(call_node, "arg0")).type == "?" &&
			graph.nodes.at(result).pins.at(find_pin(graph.nodes.at(result), "value")).type == "?" &&
			document->Undo() && document->Snapshot() == before_call && document->Redo() &&
			document->Snapshot() == authored,
			"generic call authoring creates wildcard pins and an undoable result local");
		const auto& entry = graph.nodes.at(102);
		const auto& returned = graph.nodes.at(104);
		Require(document->Disconnect(101, {103, 105}, diagnostic),
			diagnostic.message.empty() ? "disconnect the original execution wire" : diagnostic.message);
		Require(find_pin(entry, "then") && find_pin(call_node, "in") && find_pin(call_node, "then") &&
			find_pin(returned, "in") && find_pin(call_node, "arg0") &&
			find_pin(graph.nodes.at(result), "value"), "generic call pins are present for wiring");
		Require(document->Connect(101, find_pin(entry, "then"), find_pin(call_node, "in"), diagnostic),
			diagnostic.message.empty() ? "connect generic call execution input" : diagnostic.message);
		Require(document->Connect(101, find_pin(call_node, "then"), find_pin(returned, "in"), diagnostic),
			diagnostic.message.empty() ? "connect generic call execution output" : diagnostic.message);
		Require(document->Connect(101, parameter->pin, find_pin(call_node, "arg0"), diagnostic),
			diagnostic.message.empty() ? "connect generic call argument" : diagnostic.message);
		Require(document->Connect(101, find_pin(graph.nodes.at(result), "value"), 106, diagnostic),
			diagnostic.message.empty() ? "connect generic call result" : diagnostic.message);
		const Source* inputs[]{&document->Current().logic, &library->Current().logic};
		ProgramIR program;
		CompileError error;
		Require(Compile(inputs, {}, program, error) && program.functions.contains({100, 101}),
			error.message.empty() ? "compile an authored generic call" : error.message);
	}
}

int main(int argc, char** argv)
{
	try
	{
		Require(argc == 2, "expected sample source");
		CheckExpandedPins(std::filesystem::path(argv[1]).parent_path().parent_path() / "ControlFlow" / "Structs.bf");
		CheckMergeTransaction(argv[1]);
		CheckRenameTransaction(argv[1]);
		CheckRemoveGraphTransaction(argv[1]);
		CheckDefaultBatch(argv[1]);
		CheckFunctionAuthoring(argv[1]);
		CheckMacroAuthoring(argv[1]);
		CheckGenericFunctionAuthoring(argv[1]);
		Diagnostic diagnostic;
		auto loaded = GraphDocument::Open(argv[1], diagnostic);
		Require(loaded.has_value() && !loaded->IsDirty(), "open canonical source and positions");
		auto& document = *loaded;
		const auto semantic = SemanticFingerprint(document.Current().logic);
		Require(document.MoveNode(101, 102, {-32, 64}, diagnostic) && document.IsDirty() &&
			SemanticFingerprint(document.Current().logic) == semantic, "layout drag commits independently");
		Require(document.SetDefault(101, 104, 106, "7", diagnostic), "edit pin default");
		Require(!document.Connect(101, 105, 103, diagnostic), "reject reversed wire");
		Require(document.SetDefault(101, 104, 106, "invalid integer", diagnostic),
			"authoring can hold an invalid intermediate value");
		const Source* authored[]{&document.Current().logic};
		ProgramIR program;
		CompileError compile_error;
		Require(!Compile(authored, {}, program, compile_error) && compile_error.location.pin == 106,
			"manual compilation reports the edited pin");
		Require(document.Undo(), "undo invalid intermediate edit");
		Require(document.Undo() && document.Current().logic.graphs.at(101).nodes.at(104).pins.at(106).default_value == "42",
			"undo preserves graph identities");
		Require(document.Redo() && document.Current().logic.graphs.at(101).nodes.at(104).pins.at(106).default_value == "7",
			"redo restores the authored value");

		const Id node_id = document.NewId();
		const Id in = document.NewId();
		Require(node_id > 106 && in > node_id, "allocate stable new IDs");
		Node node{"return", {{in, {PinKind::ExecIn, "in", "", "", {}}}}, {}};
		Require(document.AddNode(101, node_id, std::move(node), {10, 30}, diagnostic), "add node and position");
		Require(document.Disconnect(101, {103, 105}, diagnostic) && document.Connect(101, 103, in, diagnostic),
			"edit execution connections");
		Require(document.RemoveNode(101, node_id, diagnostic) && document.Current().logic.graphs.at(101).edges.empty() &&
			!document.Current().layout.nodes.at(101).contains(node_id), "delete associated wires and position");
		Require(document.Undo() && document.Current().logic.graphs.at(101).edges.size() == 1, "undo restores wires");
		Require(document.Undo() && document.Connect(101, 103, 105, diagnostic) &&
			!document.Redo(), "new edits discard old redo history");
		Require(document.RemoveNode(101, node_id, diagnostic), "remove unused node");

		TemporaryProject project;
		Source class_source;
		class_source.id = 900;
		class_source.kind = AssetKind::Class;
		class_source.name = "Variables";
		auto class_document = GraphDocument::Create(std::move(class_source), diagnostic);
		Require(class_document.has_value(), "create class source document");
		const Id variable_id = class_document->NewId();
		Require(class_document->AddVariable(variable_id, "charge", "f32", "2.5", diagnostic),
			"add stable class variable");
		Require(!class_document->AddVariable(variable_id, "duplicate", "i32", "0", diagnostic),
			"reject duplicate variable ID");
		Require(!class_document->AddVariable(class_document->NewId(), "charge", "i32", "0", diagnostic),
			"reject duplicate variable name");
		Require(!class_document->AddVariable(class_document->NewId(), "", "i32", "0", diagnostic),
			"reject an empty variable name");
		Require(class_document->UpdateVariable(variable_id, "charge", "f32", "3.25", diagnostic),
			"update class variable default");
		Require(class_document->Undo() && class_document->Current().logic.members.at(variable_id).default_value == "2.5",
			"undo class variable edit");
		Require(class_document->Redo() && class_document->Current().logic.members.at(variable_id).default_value == "3.25",
			"redo class variable edit");
		Require(class_document->SetBaseClass(901, diagnostic) &&
			class_document->Current().logic.metadata.at(BaseClassMetadataKey) == "901" &&
			class_document->Undo() && !class_document->Current().logic.metadata.contains(BaseClassMetadataKey) &&
			class_document->Redo() && class_document->Current().logic.metadata.at(BaseClassMetadataKey) == "901",
			"base class metadata is canonical and participates in undo and redo");
		Require(class_document->SetBaseClass(0, diagnostic) &&
			!class_document->Current().logic.metadata.contains(BaseClassMetadataKey) && class_document->Undo() &&
			class_document->Current().logic.metadata.at(BaseClassMetadataKey) == "901" && class_document->Redo() &&
			class_document->SetBaseClass(901, diagnostic),
			"clearing a base class is undoable");
		Require(class_document->SetNativeBaseType(901, diagnostic) &&
			class_document->Current().logic.metadata.at(NativeBaseClassMetadataKey) == "901" &&
			class_document->Undo() && !class_document->Current().logic.metadata.contains(NativeBaseClassMetadataKey) &&
			class_document->Redo() && class_document->Current().logic.metadata.at(NativeBaseClassMetadataKey) == "901" &&
			class_document->SetNativeBaseType(0, diagnostic) &&
			!class_document->Current().logic.metadata.contains(NativeBaseClassMetadataKey) && class_document->Undo(),
			"native base type metadata is canonical and participates in undo and redo");
		const auto variable_path = project.path / "Variables.bf";
		Require(class_document->Save(variable_path, diagnostic), "save class variable source");
		auto variables_reopened = GraphDocument::Open(variable_path, diagnostic);
		Require(variables_reopened && variables_reopened->Current().logic.members.at(variable_id).name == "charge" &&
			variables_reopened->Current().logic.members.at(variable_id).default_value == "3.25" &&
			variables_reopened->Current().logic.metadata.at(BaseClassMetadataKey) == "901" &&
			variables_reopened->Current().logic.metadata.at(NativeBaseClassMetadataKey) == "901",
			"round trip class variables, visual base, and native base metadata");

		const auto path = project.path / "Edited.bf";
		Require(document.Save(path, diagnostic) && !document.IsDirty(), "save logic and layout");
		Require(document.MoveNode(101, 102, {12, 17}, diagnostic) && document.Undo() && !document.IsDirty(),
			"undo returns to the saved revision");
		auto reopened = GraphDocument::Open(path, diagnostic);
		Require(reopened && reopened->Current().layout.nodes.at(101).at(102).x == -32 &&
			reopened->Current().logic.graphs.at(101).nodes.at(104).pins.at(106).default_value == "7",
			"round trip saved graph and layout");
		const auto past = std::filesystem::file_time_type::clock::now() - std::chrono::hours(24);
		std::filesystem::last_write_time(path, past);
		const auto write_time = std::filesystem::last_write_time(path);
		Require(document.MoveNode(101, 102, {400, 300}, diagnostic) && document.Save(path, diagnostic) &&
			std::filesystem::last_write_time(path) == write_time, "layout-only save preserves the logic file");
		{
			std::ofstream external(path, std::ios::app);
			external << "meta \"external\" \"edit\"\n";
		}
		Require(!document.Save(path, diagnostic) && diagnostic.message.find("changed on disk") != std::string::npos,
			"protect external edits from a stale editor save");
		reopened = GraphDocument::Open(path, diagnostic);
		Require(reopened && reopened->Current().logic.metadata.at("external") == "edit", "external edit preserved");
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
