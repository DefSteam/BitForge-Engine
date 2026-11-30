#include "wiResourceManager.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>

namespace
{
	void Require(bool condition, const char* message)
	{
		if (!condition)
			throw std::runtime_error(message);
	}

	std::string ReadText(const std::filesystem::path& path)
	{
		std::ifstream input(path, std::ios::binary);
		Require(bool(input), "could not open sample asset");
		return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
	}

	bool Supports(const wi::vector<std::string>& extensions, const std::string& extension)
	{
		return std::find(extensions.begin(), extensions.end(), extension) != extensions.end();
	}
}

int main(int argc, char** argv)
{
	try
	{
		Require(argc == 2, "sample directory argument required");
		const auto extensions = wi::resourcemanager::GetSupportedScriptExtensions();
		Require(Supports(extensions, "LUA"), "Lua resource support was removed");
		Require(Supports(extensions, "BF"), "BitForge graph sources are not registered");
		Require(Supports(extensions, "BFPROJ"), "BitForge project files are not registered");

		const std::filesystem::path sample_dir(argv[1]);
		const auto graph_path = sample_dir / "Source" / "Answer.bf";
		const auto project_path = sample_dir / "NativeDemo.bfproj";
		const std::string expected_graph = ReadText(graph_path);
		const std::string expected_project = ReadText(project_path);
		auto graph = wi::resourcemanager::Load(graph_path.string());
		auto project = wi::resourcemanager::Load(project_path.string());
		Require(graph.IsValid() && project.IsValid(), "graph or project resource failed to load");
		Require(graph.GetScript() == expected_graph && graph.GetScriptHash() != 0,
			"graph resource did not preserve source text and hash");
		Require(project.GetScript() == expected_project && project.GetScriptHash() != 0,
			"project resource did not preserve project text and hash");

		wi::unordered_map<std::string, wi::Resource> resources;
		wi::resourcemanager::CollectResources(resources, wi::resourcemanager::ResourceType::SCRIPT);
		Require(resources.contains(graph_path.string()) && resources.contains(project_path.string()),
			"loaded graph assets are missing from script resource collection");
		std::cout << "BitForge graph and project assets load as script text resources; Lua remains registered\n";
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
