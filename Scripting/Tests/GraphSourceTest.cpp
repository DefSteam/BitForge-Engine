#include "GraphDiff.h"
#include "GraphSource.h"
#include "Project.h"

#include <algorithm>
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

	void TestMalformed()
	{
		constexpr std::string_view bad[] = {
			"bitforge-source 3\nasset 1 library \"a\"\n",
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
		Require(output.str() == text, "project golden output");

		Project packaged = project;
		packaged.content_roots.emplace_back("Assets/Models");
		packaged.game_source = "Game Source/Main.cpp";
		packaged.toolchain = "toolchains/Linux.cmake";
		packaged.target = "Linux";
		packaged.output = "Artifacts/Development";
		packaged.modules.emplace_back("engine.gameplay");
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
			package_round_trip.modules == packaged.modules && package_round_trip.build_settings == packaged.build_settings,
			"project package configuration fields round-trip");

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
}

int main(int argc, char** argv)
{
	try
	{
		Require(argc == 2, "expected sample directory");
		const std::filesystem::path samples = argv[1];
		TestSource(samples);
		TestMalformed();
		TestProject(samples);
		TestDiff(samples);
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
