#include "GraphAssetRegistry.h"
#include "ProjectContentRegistry.h"

#include <chrono>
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
		Require(bool(input), "could not open indexed graph source");
		return std::string(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
	}
}

int main(int argc, char** argv)
{
	try
	{
		Require(argc == 2, "sample directory argument required");
		const std::filesystem::path sample_dir(argv[1]);
		bitforge::scripting::GraphAssetRegistry registry;
		std::filesystem::path problem_file;
		bitforge::scripting::Diagnostic diagnostic;
		const auto project_file = sample_dir / "NativeDemo.bfproj";
		std::ifstream project_input(project_file, std::ios::binary);
		bitforge::scripting::Project project;
		std::map<bitforge::scripting::Id, bitforge::scripting::SourceAsset> source_assets;
		Require(bitforge::scripting::ReadProject(project_input, project, diagnostic) &&
			bitforge::scripting::LoadProjectAssets(project_file, project, source_assets, problem_file, diagnostic),
			"could not read the sample project source index");
		Require(registry.LoadProject(project_file, problem_file, diagnostic), "sample project indexing failed");
		Require(registry.Size() == source_assets.size(), "project did not index each graph source");
		for (const auto& [id, source] : source_assets)
		{
			const auto* registered = registry.Find(id);
			Require(registered && registered->file == source.file && registered->resource.IsValid(),
				"engine registry and source index disagree on an asset");
		}
		Require(registry.ProjectResource().IsValid(), "project is not retained as an engine resource");

		const auto* answer = registry.Find(100);
		const auto answer_file = std::filesystem::canonical(sample_dir / "Source" / "Answer.bf");
		Require(answer && answer->source.id == 100 && answer->file == answer_file,
			"stable asset ID did not resolve to the project graph");
		Require(answer->resource.IsValid() && answer->resource.GetScript() == ReadText(answer_file),
			"indexed graph is not backed by its engine text resource");
		Require(registry.Find(999999) == nullptr, "unknown stable asset ID unexpectedly resolved");

		const auto unique = std::chrono::steady_clock::now().time_since_epoch().count();
		const auto reference_project = std::filesystem::temp_directory_path() /
			("BitForgeAssetReferenceTest-" + std::to_string(unique));
		std::filesystem::create_directories(reference_project / "Source");
		std::filesystem::create_directories(reference_project / "Content");
		std::filesystem::copy_file(answer_file, reference_project / "Source" / "Answer.bf");
		std::filesystem::copy_file(answer_file, reference_project / "Content" / "Shared.bf");
		{
			std::ofstream output(reference_project / "Assets.bfproj", std::ios::binary);
			bitforge::scripting::Project project;
			project.name = "Asset reference test";
			project.source_roots.emplace_back("Source");
			project.content_roots.emplace_back("Content");
			project.assets.push_back({7001, "Content/Shared.bf"});
			bitforge::scripting::WriteProject(output, project);
		}
		bitforge::scripting::GraphAssetRegistry reference_registry;
		Require(reference_registry.LoadProject(reference_project / "Assets.bfproj", problem_file, diagnostic),
			"project asset reference failed to resolve");
		const auto* referenced = reference_registry.FindContentAsset(7001);
		Require(referenced && referenced->file.filename() == "Shared.bf" &&
			referenced->resource.IsValid() && referenced->resource.GetScript() == ReadText(referenced->file),
			"stable project asset ID did not resolve to a retained engine resource");
		std::filesystem::create_directories(reference_project / "Package" / "Content" / "ContentAssets");
		std::filesystem::copy_file(answer_file,
			reference_project / "Package" / "Content" / "ContentAssets" / "Shared.bf");
		const auto manifest_file = reference_project / "Package" / "Content" / "BitForgeContent.bfmanifest";
		{
			std::ofstream output(manifest_file, std::ios::binary);
			output << "bitforge-content-manifest 1\nasset 7001 \"ContentAssets/Shared.bf\"\n";
		}
		bitforge::scripting::ProjectContentRegistry packaged_registry;
		std::string manifest_error;
		Require(packaged_registry.LoadManifest(manifest_file, manifest_error) && packaged_registry.Find(7001) &&
			packaged_registry.Find(7001)->resource.GetScript() == ReadText(packaged_registry.Find(7001)->file),
			"packaged stable asset manifest did not resolve a retained engine resource");
		const auto outside_asset = reference_project.parent_path() /
			(reference_project.filename().string() + "-outside.bf");
		std::filesystem::copy_file(answer_file, outside_asset);
		{
			std::ofstream output(reference_project / "Invalid.bfproj", std::ios::binary);
			output << "bitforge-project 2\nname \"Asset reference test\"\nsource-root \"Source\"\n"
			"content-root \"Content\"\nasset 7002 \"../" << outside_asset.filename().string() << "\"\n";
		}
		Require(!reference_registry.LoadProject(reference_project / "Invalid.bfproj", problem_file, diagnostic) &&
			diagnostic.message.find("inside a configured content-root") != std::string::npos &&
			reference_registry.FindContentAsset(7001),
			"out-of-root asset path was accepted or replaced the previous registry");
		const auto invalid_manifest = reference_project / "Package" / "Content" / "Invalid.bfmanifest";
		{
			std::ofstream output(invalid_manifest, std::ios::binary);
			output << "bitforge-content-manifest 1\nasset 7002 \"../../" << outside_asset.filename().string() << "\"\n";
		}
		Require(!packaged_registry.LoadManifest(invalid_manifest, manifest_error) && packaged_registry.Find(7001),
			"escaping packaged asset path was accepted or replaced the prior registry");
		std::filesystem::remove(outside_asset);
		std::filesystem::remove_all(reference_project);

		wi::unordered_map<std::string, wi::Resource> resources;
		wi::resourcemanager::CollectResources(resources, wi::resourcemanager::ResourceType::SCRIPT);
		Require(resources.contains(std::filesystem::canonical(project_file).string()) &&
			resources.contains(answer_file.string()), "project graph resources were not registered with the engine");

		const auto invalid_project = std::filesystem::temp_directory_path() /
			("BitForgeGraphAssetRegistryTest-" + std::to_string(unique) + ".bfproj");
		{
			std::ofstream output(invalid_project, std::ios::binary);
			Require(bool(output), "could not create invalid project fixture");
			output << "bitforge-project 1\n";
		}
		const bool invalid_loaded = registry.LoadProject(invalid_project, problem_file, diagnostic);
		std::filesystem::remove(invalid_project);
		Require(!invalid_loaded && !diagnostic.message.empty() && registry.Size() == source_assets.size() && registry.Find(100),
			"failed project load changed the previously valid index");

		std::cout << "Project stable asset IDs resolve to retained engine graph resources\n";
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
