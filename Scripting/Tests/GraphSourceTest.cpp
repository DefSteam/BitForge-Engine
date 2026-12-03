#include "GraphDiff.h"
#include "GraphMerge.h"
#include "GraphSource.h"
#include "Project.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string_view>

using namespace bitforge::scripting;

namespace
{
	void Require(bool condition, std::string_view message)
	{
		if (!condition)
			throw std::runtime_error(std::string(message));
	}

	std::string ReadFile(const std::filesystem::path& path)
	{
		std::ifstream input(path, std::ios::binary);
		Require(static_cast<bool>(input), "fixture open");
		return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
	}

	std::string Canonical(const Source& source)
	{
		std::ostringstream output;
		output << std::hex;
		WriteSource(output, source);
		return std::move(output).str();
	}

	void TestSource(const std::filesystem::path& samples)
	{
		const auto expected = ReadFile(samples / "Source" / "Answer.bf");
		std::istringstream input(expected);
		Diagnostic diagnostic;
		Source source;
		Require(ReadSource(input, source, diagnostic), diagnostic.message);
		Require(source.id == 100 && source.kind == AssetKind::Library, "source identity");
		Require(source.graphs.at(101).nodes.at(104).pins.at(106).default_value == "42", "pin default");
		Require(Canonical(source) == expected, "golden canonical source");
		const auto first_hash = SemanticFingerprint(source);

		std::istringstream reordered("bitforge-source 2\r\n"
			"asset 100 library \"Numbers\"\r\n"
			"graph 101 function \"Answer\"\r\n"
			"edge 103 105\r\n"
			"node 104 \"return\"\r\n"
			" pin 106 data-in \"value\" \"i32\" \"42\"\r\nendpin\r\n"
			" pin 105 exec-in \"in\" \"\" \"\"\r\nendpin\r\nendnode\r\n"
			"node 102 \"entry\"\r\n"
			" pin 103 exec-out \"then\" \"\" \"\"\r\nendpin\r\nendnode\r\nendgraph");
		Require(ReadSource(reordered, source, diagnostic), "reordered input");
		Require(Canonical(source) == expected, "record order normalizes");
		Require(SemanticFingerprint(source) == first_hash, "formatting does not alter fingerprint");

		std::istringstream positions(ReadFile(samples / "Source" / "Answer.bflayout"));
		Layout layout;
		Require(ReadLayout(positions, layout, diagnostic) && CheckLayout(source, layout, diagnostic), "layout");
		layout.nodes.at(101).at(102).x = -1280;
		std::ostringstream edited;
		WriteLayout(edited, layout);
		std::istringstream reload(edited.str());
		Require(ReadLayout(reload, layout, diagnostic) && layout.nodes.at(101).at(102).x == -1280,
			"layout position round trip");
		Require(SemanticFingerprint(source) == first_hash, "layout does not alter fingerprint");
		layout.nodes[101][2000] = {};
		Require(!CheckLayout(source, layout, diagnostic), "dangling layout position rejected");

		source.graphs.at(101).name = "Answer renamed";
		source.graphs.at(101).nodes.at(104).pins.at(106).default_value = "7";
		const auto edited_hash = SemanticFingerprint(source);
		Require(edited_hash != first_hash, "semantic edits alter fingerprint");
		std::istringstream renamed(Canonical(source));
		Require(ReadSource(renamed, source, diagnostic) && source.graphs.at(101).name == "Answer renamed" &&
			source.graphs.at(101).nodes.at(104).pins.at(106).default_value == "7", "rename preserves IDs");

		std::istringstream legacy("bitforge-source 1\nasset 100 \"A\\\"B\\\\C\"\n"
			"member 120 variable \"score\" \"i32\" \"0\"\nmeta \"range\" \"score\"\nendmember\n");
		Require(ReadSource(legacy, source, diagnostic) && source.kind == AssetKind::Class &&
			source.name == "A\"B\\C" && source.members.at(120).metadata.at("range") == "score" &&
			Canonical(source).starts_with("bitforge-source 2\nasset 100 class "), "v1 to v2 migration");
	}

	void TestStructSource(const std::filesystem::path& samples)
	{
		auto fixture = ReadFile(samples / "ControlFlow" / "Structs.bf");
		std::istringstream input(fixture);
		Source source;
		Diagnostic diagnostic;
		Require(ReadSource(input, source, diagnostic) && source.members.at(5290).kind == MemberKind::Struct &&
			Canonical(source) == fixture, "version 4 struct source remains canonical");
		fixture.replace(16, 1, "3");
		std::istringstream old(fixture);
		Require(!ReadSource(old, source, diagnostic) &&
			diagnostic.message.starts_with("struct declarations require source version 4"),
			"a struct declaration requires source version 4");
	}

	void TestMalformed()
	{
		constexpr std::string_view bad[] = {
			"bitforge-source 5\nasset 1 library \"a\"\n",
			"bitforge-source 2\nasset 0 library \"a\"\n",
			"bitforge-source 2\nasset 1 library \"a\"extra\n",
			"bitforge-source 2\nasset 1 library \"\\q\"\n",
			"bitforge-source 2\nasset 18446744073709551616 library \"a\"\n",
			"bitforge-source 2\nasset 1 library \"a\"\ngraph 1 function \"g\"\nendgraph\n",
			"bitforge-source 2\nasset 1 library \"a\"\ngraph 2 function \"g\"\n",
			"bitforge-source 2\nasset 1 library \"a\"\ngraph 2 function \"g\"\nedge 3 4\nendgraph\n",
			"bitforge-source 2\nasset 1 library \"a\"\nmeta \"key\" \"a\"\nmeta \"key\" \"b\"\n",
		};
		Source output;
		output.id = 99;
		Diagnostic diagnostic;
		for (const auto text : bad)
		{
			std::istringstream input{std::string(text)};
			Require(!ReadSource(input, output, diagnostic) && output.id == 99 &&
				!diagnostic.message.empty(), "malformed input rejected without changing output");
		}

		std::istringstream layout("bitforge-layout 1\nasset 1\nposition 2 3 -1 2\nposition 2 3 0 0\n");
		Layout positions;
		Require(!ReadLayout(layout, positions, diagnostic) && diagnostic.line == 4 && positions.source == 0,
			"duplicate layout position rejected");
	}

	void TestProject(const std::filesystem::path& samples)
	{
		const auto file = samples / "SourceExample.bfproj";
		const auto text = ReadFile(file);
		std::istringstream input(text);
		Project project;
		Diagnostic diagnostic;
		Require(ReadProject(input, project, diagnostic), "project source read");
		std::ostringstream output;
		WriteProject(output, project);
		Require(output.str().starts_with("bitforge-project 2\n") &&
			output.str().find("source-root \"Source\"\n") != std::string::npos,
			"v1 project migrates to canonical v2 output");

		Project packaged = project;
		packaged.content_roots.emplace_back("Assets/Models");
		packaged.assets.push_back({9001, "Assets/Models/mesh.wimodel"});
		packaged.game_source = "Game Source/Main.cpp";
		packaged.toolchain = "toolchains/Linux.cmake";
		packaged.target = "Linux";
		packaged.output = "Artifacts/Development";
		packaged.modules.emplace_back("bitforge.gameplay.ActorComponentModule");
		packaged.modules.emplace_back("SampleGameplay");
		packaged.native_modules.push_back({"SampleGameplay", "Native/Gameplay.cpp"});
		packaged.build_settings.emplace("optimization", "speed");
		std::ostringstream package_output;
		WriteProject(package_output, packaged);
		std::istringstream package_input(package_output.str());
		Project package_round_trip;
		Require(ReadProject(package_input, package_round_trip, diagnostic) &&
			package_round_trip.content_roots == packaged.content_roots &&
			package_round_trip.game_source == packaged.game_source &&
			package_round_trip.toolchain == packaged.toolchain &&
			package_round_trip.target == packaged.target && package_round_trip.output == packaged.output &&
			package_round_trip.assets.size() == 1 && package_round_trip.assets[0].id == 9001 &&
			package_round_trip.assets[0].path == packaged.assets[0].path &&
			package_round_trip.modules == packaged.modules &&
			package_round_trip.native_modules.size() == 1 &&
			package_round_trip.native_modules[0].name == "SampleGameplay" &&
			package_round_trip.native_modules[0].source == packaged.native_modules[0].source &&
			package_round_trip.build_settings == packaged.build_settings,
			"project package configuration fields round-trip");
		const auto required_modules = RequiredProjectModules(package_round_trip);
		Require(required_modules.size() == 2 &&
			required_modules[0] == "bitforge.gameplay.ActorComponentModule" &&
			required_modules[1] == "SampleGameplay",
			"explicit project modules select required registrations");
		package_round_trip.modules.clear();
		const auto legacy_required_modules = RequiredProjectModules(package_round_trip);
		Require(legacy_required_modules.size() == 1 && legacy_required_modules[0] == "SampleGameplay",
			"projects without module records require all declared native modules");

		Project indexed_content = project;
		indexed_content.content_roots = {"Source"};
		indexed_content.assets.push_back({777, "Source/Answer.bf"});
		std::map<Id, SourceAsset> referenced_graphs;
		std::filesystem::path reference_problem;
		Require(LoadProjectAssets(file, indexed_content, referenced_graphs, reference_problem, diagnostic) &&
			referenced_graphs.size() == 2,
			"project source indexing accepts a stable reference inside a content-root");
		indexed_content.assets[0].id = 100;
		Require(!LoadProjectAssets(file, indexed_content, referenced_graphs, reference_problem, diagnostic) &&
			referenced_graphs.size() == 2 && diagnostic.message.find("collides") != std::string::npos,
			"project source indexing rejects stable IDs shared with graph assets transactionally");
		indexed_content.assets[0] = {778, "ControlFlow/Flow.bf"};
		Require(!LoadProjectAssets(file, indexed_content, referenced_graphs, reference_problem, diagnostic) &&
			referenced_graphs.size() == 2 && diagnostic.message.find("inside a configured content-root") != std::string::npos,
			"project source indexing rejects references outside content-roots transactionally");

		const auto move_root = std::filesystem::temp_directory_path() /
			("bitforge-project-move-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
		std::filesystem::create_directories(move_root / "ContentAssets" / "New");
		{
			std::ofstream asset(move_root / "ContentAssets" / "asset.txt", std::ios::binary);
			asset << "stable asset content";
			std::ofstream project_file(move_root / "Move.bfproj", std::ios::binary);
			project_file << "bitforge-project 2\nname \"Move test\"\nsource-root \".\"\n"
				"content-root \"ContentAssets\"\nasset 777 \"ContentAssets/asset.txt\"\n";
		}
		const auto move_project = move_root / "Move.bfproj";
		Require(MoveProjectAsset(move_project, 777, "ContentAssets/New/renamed.txt", reference_problem, diagnostic) &&
			std::filesystem::exists(move_root / "ContentAssets" / "New" / "renamed.txt") &&
			!std::filesystem::exists(move_root / "ContentAssets" / "asset.txt"),
			"project asset move updates the file");
		{
			std::ifstream moved_project(move_project, std::ios::binary);
			Project moved;
			Require(ReadProject(moved_project, moved, diagnostic) && moved.assets.size() == 1 &&
				moved.assets[0].id == 777 && moved.assets[0].path == "ContentAssets/New/renamed.txt",
				"project asset move preserves stable ID and updates project-relative path");
		}
		Require(!MoveProjectAsset(move_project, 777, "../outside.txt", reference_problem, diagnostic) &&
			std::filesystem::exists(move_root / "ContentAssets" / "New" / "renamed.txt"),
			"project asset move rejects paths outside the project content root");
		Id duplicate_id = 0;
		Require(DuplicateProjectAsset(move_project, 777, "ContentAssets/New/duplicate.txt", duplicate_id,
			reference_problem, diagnostic) && duplicate_id == 778 &&
			std::filesystem::exists(move_root / "ContentAssets" / "New" / "duplicate.txt") &&
			std::filesystem::exists(move_root / "ContentAssets" / "New" / "renamed.txt"),
			"project asset duplication preserves the original and creates a new referenced copy");
		{
			std::ifstream duplicated_project(move_project, std::ios::binary);
			Project duplicated;
			Require(ReadProject(duplicated_project, duplicated, diagnostic) && duplicated.assets.size() == 2 &&
				duplicated.assets[0].id == 777 && duplicated.assets[0].path == "ContentAssets/New/renamed.txt" &&
				duplicated.assets[1].id == 778 && duplicated.assets[1].path == "ContentAssets/New/duplicate.txt",
				"project asset duplication appends a distinct stable ID without changing the original reference");
		}
		Require(!DuplicateProjectAsset(move_project, 777, "../outside.txt", duplicate_id,
			reference_problem, diagnostic) && duplicate_id == 0 &&
			!std::filesystem::exists(move_root / "outside.txt"),
			"project asset duplication rejects paths outside the content root");
		Require(DeleteProjectAsset(move_project, 778, reference_problem, diagnostic) &&
			!std::filesystem::exists(move_root / "ContentAssets" / "New" / "duplicate.txt") &&
			std::filesystem::exists(move_root / "ContentAssets" / "New" / "renamed.txt"),
			"project asset deletion removes only the selected referenced file");
		{
			std::ifstream remaining_project(move_project, std::ios::binary);
			Project remaining;
			Require(ReadProject(remaining_project, remaining, diagnostic) && remaining.assets.size() == 1 &&
				remaining.assets[0].id == 777 && remaining.assets[0].path == "ContentAssets/New/renamed.txt",
				"project asset deletion preserves unrelated stable references");
		}
		Require(!DeleteProjectAsset(move_project, 999, reference_problem, diagnostic) &&
			std::filesystem::exists(move_root / "ContentAssets" / "New" / "renamed.txt"),
			"project asset deletion rejects an unreferenced ID");
		std::filesystem::remove_all(move_root);

		std::istringstream invalid_module("bitforge-project 1\nname \"Invalid\"\nsource-root \"Source\"\n"
			"native-module \"invalid-name\" \"Module.cpp\"\n");
		Project invalid_project;
		Require(!ReadProject(invalid_module, invalid_project, diagnostic), "invalid C++ module identifier rejected");
		std::istringstream invalid_asset("bitforge-project 2\nname \"Invalid\"\nsource-root \"Source\"\n"
			"asset 0 \"Source/Answer.bf\"\n");
		Require(!ReadProject(invalid_asset, invalid_project, diagnostic), "zero project asset ID rejected");
		std::istringstream absolute_asset("bitforge-project 2\nname \"Invalid\"\nsource-root \"Source\"\n"
			"asset 42 \"/tmp/asset.bf\"\n");
		Require(!ReadProject(absolute_asset, invalid_project, diagnostic), "absolute project asset path rejected");

		project.source_roots.emplace_back("./Source/.");
		std::map<Id, SourceAsset> assets;
		std::filesystem::path problem;
		Require(LoadProjectAssets(file, project, assets, problem, diagnostic) && assets.size() == 2 &&
			assets.at(100).file.filename() == "Answer.bf", "asset discovery deduplicates overlapping roots");
		project.source_roots.emplace_back("nonexistent");
		Require(!LoadProjectAssets(file, project, assets, problem, diagnostic) && assets.size() == 2 &&
			problem.filename() == "nonexistent", "missing root leaves previous index intact");
	}

	void TestDiff(const std::filesystem::path& samples)
	{
		std::istringstream input(ReadFile(samples / "ControlFlow" / "Flow.bf"));
		Diagnostic diagnostic;
		Source before;
		Require(ReadSource(input, before, diagnostic), diagnostic.message);
		auto after = before;
		for (auto& [id, graph] : after.graphs)
			std::reverse(graph.edges.begin(), graph.edges.end());
		Require(DiffGraphSources(before, after).empty(), "diff ignores connection ordering");
		const auto first_node = after.graphs.begin()->second.nodes.begin();
		first_node->second.operation = "unknown_operation";
		const auto edited = DiffGraphSources(before, after);
		Require(edited.size() == 1 && edited[0].record == GraphChangeRecord::Node &&
			edited[0].kind == GraphChangeKind::Modified && edited[0].location.node == first_node->first &&
			edited[0].field == "operation", "diff names source edits before semantic compilation");
		after.id += 1000;
		const auto replacement = DiffGraphSources(before, after);
		Require(replacement.size() == 2 && replacement[0].kind == GraphChangeKind::Removed &&
			replacement[1].kind == GraphChangeKind::Added &&
			replacement[0].location.function.asset == before.id &&
			replacement[1].location.function.asset == after.id, "different asset IDs report replacement");
	}

	void TestMerge(const std::filesystem::path& samples)
	{
		std::istringstream input(ReadFile(samples / "Source" / "Answer.bf"));
		Diagnostic diagnostic;
		Source base;
		Require(ReadSource(input, base, diagnostic), diagnostic.message);
		const auto add_return = [](Source& source, Id node, Id pin) {
			source.graphs.at(101).nodes.emplace(node, Node{"return", {{pin, {PinKind::ExecIn, "in", "", "", {}}}}, {}});
		};
		add_return(base, 110, 111);
		add_return(base, 112, 113);
		auto ours = base;
		auto theirs = base;
		const auto value_pin = [](auto& source) -> auto& { return source.graphs.at(101).nodes.at(104).pins.at(106); };
		value_pin(ours).default_value = "unfinished";
		value_pin(theirs).metadata["review"] = "";
		theirs.graphs.at(101).name = "Renamed";
		const auto clean = MergeGraphSources(base, ours, theirs);
		Require(clean.source && clean.conflicts.empty() && value_pin(*clean.source).default_value == "unfinished" &&
			value_pin(*clean.source).metadata.at("review").empty() && clean.source->graphs.at(101).name == "Renamed",
			"independent nested edits merge before semantic compilation");
		Require(value_pin(base).default_value == "42", "merge does not mutate the input");

		value_pin(theirs).default_value = "27";
		const auto conflict = MergeGraphSources(base, ours, theirs);
		Require(!conflict.source && conflict.conflicts.size() == 1 &&
			conflict.conflicts.front().location == SourceLocation{{100, 101}, 104, 106} &&
			conflict.conflicts.front().field == "default" && conflict.conflicts.front().base == "42" &&
			conflict.conflicts.front().ours == "unfinished" && conflict.conflicts.front().theirs == "27",
			"competing pin defaults report all three values and stable location");
		const auto favored = MergeGraphSources(base, ours, theirs, GraphMergePreference::Ours);
		Require(favored.source && value_pin(*favored.source).default_value == "unfinished" &&
			value_pin(*favored.source).metadata.contains("review"), "explicit resolution preserves independent edits");

		ours.graphs.at(101).name = "Local name";
		const auto unresolved = MergeGraphSources(base, ours, theirs);
		Require(unresolved.conflicts.size() == 2 && unresolved.conflicts[0].can_choose_side &&
			unresolved.conflicts[1].can_choose_side, "detect two independently selectable conflicts");
		const auto resolved = MergeGraphSources(base, ours, theirs, GraphMergePreference::None,
			[&](const GraphMergeConflict& item) {
				return item.SameField(unresolved.conflicts[0]) ? GraphMergePreference::Ours : GraphMergePreference::Theirs;
			});
		Require(resolved.source && resolved.source->graphs.at(101).name == "Local name" &&
			value_pin(*resolved.source).default_value == "27" && value_pin(*resolved.source).metadata.contains("review"),
			"resolve separate fields to different sides in the same merge");
		theirs.graphs.at(101).name = base.graphs.at(101).name;

		ours = base;
		ours.graphs.at(101).nodes.at(104).pins.erase(106);
		const auto deletion = MergeGraphSources(base, ours, theirs);
		Require(!deletion.source && deletion.conflicts.size() == 1 &&
			deletion.conflicts.front().record == GraphChangeRecord::Pin && !deletion.conflicts.front().ours &&
			deletion.conflicts.front().field == "record", "deletion conflicts with an edit to the record");

		ours = theirs = base;
		ours.graphs.at(101).edges.front().destination = 111;
		theirs.graphs.at(101).edges.front().destination = 113;
		ours.graphs.at(101).nodes.at(110).pins.emplace(116, Pin{PinKind::ExecOut, "then", "", "", {}});
		ours.graphs.at(101).edges.push_back({116, 105});
		theirs.graphs.at(101).nodes.at(112).pins.emplace(118, Pin{PinKind::ExecOut, "then", "", "", {}});
		theirs.graphs.at(101).edges.push_back({118, 111});
		const auto rewire = MergeGraphSources(base, ours, theirs);
		Require(!rewire.source && rewire.conflicts.size() == 1 &&
			rewire.conflicts.front().record == GraphChangeRecord::Edge &&
			rewire.conflicts.front().location == SourceLocation{{100, 101}, 102, 103} &&
			rewire.conflicts.front().can_choose_side && rewire.conflicts.front().base == "103 → 105" &&
			rewire.conflicts.front().ours == "103 → 111" && rewire.conflicts.front().theirs == "103 → 113",
			"competing execution rewires report the shared output and three endpoint pairs");
		const auto use_incoming = MergeGraphSources(base, ours, theirs, GraphMergePreference::Theirs);
		Require(use_incoming.source &&
			use_incoming.source->graphs.at(101).edges == std::vector<Edge>{{103, 113}, {116, 105}, {118, 111}},
			"side selection settles the rewire and keeps independent connections");
		ours.graphs.at(101).edges.erase(ours.graphs.at(101).edges.begin());
		const auto disconnected = MergeGraphSources(base, ours, theirs, GraphMergePreference::Ours);
		Require(disconnected.source &&
			disconnected.source->graphs.at(101).edges == std::vector<Edge>{{116, 105}, {118, 111}},
			"choosing the disconnected branch removes only the disputed connection");

		ours = theirs = base;
		ours.graphs.at(101).nodes.at(110).pins.emplace(116, Pin{PinKind::DataOut, "value", "i32", "", {}});
		theirs.graphs.at(101).nodes.at(112).pins.emplace(118, Pin{PinKind::DataOut, "value", "i32", "", {}});
		ours.graphs.at(101).edges.push_back({116, 106});
		theirs.graphs.at(101).edges.push_back({118, 106});
		const auto data = MergeGraphSources(base, ours, theirs);
		Require(!data.source && data.conflicts.size() == 1 &&
			data.conflicts.front().location == SourceLocation{{100, 101}, 104, 106} &&
			!data.conflicts.front().base, "data wiring conflicts are keyed by their shared input");

		ours = theirs = base;
		ours.graphs.at(101).nodes.erase(110);
		ours.graphs.at(101).nodes.at(112).pins.emplace(118, Pin{PinKind::ExecOut, "then", "", "", {}});
		ours.graphs.at(101).edges.push_back({118, 105});
		theirs.graphs.at(101).edges.front().destination = 111;
		const auto dangling = MergeGraphSources(base, ours, theirs);
		Require(!dangling.source && dangling.conflicts.size() == 1 &&
			dangling.conflicts.front().edge == Edge{103, 111} && dangling.conflicts.front().can_drop_connection &&
			!dangling.conflicts.front().can_choose_side, "merge requires a decision on a wire to a deleted node");
		Require(!MergeGraphSources(base, ours, theirs, GraphMergePreference::Ours).source,
			"preferred side does not silently discard a dangling wire");
		const auto repaired = MergeGraphSources(base, ours, theirs, GraphMergePreference::None,
			[&](const GraphMergeConflict& item) {
				return item.SameField(dangling.conflicts.front()) ? GraphMergePreference::DropConnection :
					GraphMergePreference::None;
			});
		Require(repaired.source && repaired.source->graphs.at(101).edges == std::vector<Edge>{{118, 105}},
			"explicit drop removes only the selected invalid wire");

		ours = theirs = base;
		ours.graphs.at(101).nodes.at(110).pins.emplace(120, Pin{PinKind::ExecIn, "in", "", "", {}});
		theirs.graphs.at(101).nodes.at(112).pins.emplace(120, Pin{PinKind::ExecIn, "in", "", "", {}});
		const auto id_collision = MergeGraphSources(base, ours, theirs);
		Require(!id_collision.source && id_collision.conflicts.size() == 1 &&
			id_collision.conflicts.front().field == "id" && id_collision.conflicts.front().location.pin == 120,
			"merge detects stable ID reuse across records");
		theirs.id += 1;
		Require(!MergeGraphSources(base, ours, theirs).source, "merge rejects different asset IDs");
	}

	void TestLayoutMerge(const std::filesystem::path& samples)
	{
		std::istringstream input(ReadFile(samples / "Source" / "Answer.bf"));
		Diagnostic diagnostic;
		Source source;
		Require(ReadSource(input, source, diagnostic), diagnostic.message);
		const Layout base{100, {{101, {{102, {1, 2}}, {104, {10, 20}}}}}};
		auto ours = base;
		auto theirs = base;
		ours.nodes[101][102] = {3, 4};
		theirs.nodes[101][104] = {-30, 40};
		const auto independent = MergeGraphLayouts(source, {source, base}, {source, ours}, {source, theirs});
		Require(independent.layout && independent.conflicts.empty() &&
			independent.layout->nodes.at(101).at(102) == NodePosition{3, 4} &&
			independent.layout->nodes.at(101).at(104) == NodePosition{-30, 40},
			"position changes on separate nodes combine");
		theirs.nodes[101][102] = {5, 6};
		const auto conflicts = MergeGraphLayouts(source, {source, base}, {source, ours}, {source, theirs});
		Require(!conflicts.layout && conflicts.conflicts.size() == 1 &&
			conflicts.conflicts.front().location == SourceLocation{{100, 101}, 102, 0} &&
			conflicts.conflicts.front().field == "position" && conflicts.conflicts.front().base == "1, 2",
			"competing position edits report coordinates by stable node ID");
		const auto resolved = MergeGraphLayouts(source, {source, base}, {source, ours}, {source, theirs},
			[](const GraphMergeConflict&) { return GraphMergePreference::Theirs; });
		Require(resolved.layout && resolved.layout->nodes == theirs.nodes, "select the incoming position");

		auto deleted = source;
		deleted.graphs.at(101).nodes.erase(102);
		deleted.graphs.at(101).edges.clear();
		ours.nodes[101].erase(102);
		const auto kept = MergeGraphLayouts(source, {source, base}, {deleted, ours}, {source, theirs});
		Require(kept.layout && kept.layout->nodes == theirs.nodes, "deleting a source node does not move a retained node");
		const auto pruned = MergeGraphLayouts(deleted, {source, base}, {deleted, ours}, {source, theirs});
		Require(pruned.layout && !pruned.layout->nodes.at(101).contains(102), "prune positions for deleted nodes");
		const auto removed_position = MergeGraphLayouts(source, {source, base}, {source, ours}, {source, base});
		Require(removed_position.layout && !removed_position.layout->nodes.at(101).contains(102),
			"explicit position removal on a surviving node restores default placement");
	}
}

int main(int argc, char** argv)
{
	try
	{
		Require(argc == 2, "expected sample directory");
		const std::filesystem::path samples = argv[1];
		TestSource(samples);
		TestStructSource(samples);
		TestMalformed();
		TestProject(samples);
		TestDiff(samples);
		TestMerge(samples);
		TestLayoutMerge(samples);
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
