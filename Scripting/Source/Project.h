#pragma once

#include "GraphSource.h"

#include <filesystem>

namespace bitforge::scripting
{
	struct NativeModuleSource
	{
		std::string name;
		std::filesystem::path source;
	};

	struct ProjectAssetReference
	{
		Id id = 0;
		std::filesystem::path path;
	};

	struct Project
	{
		std::string name;
		std::vector<std::filesystem::path> source_roots;
		std::vector<std::filesystem::path> content_roots;
		std::vector<std::string> modules;
		std::vector<NativeModuleSource> native_modules;
		std::vector<ProjectAssetReference> assets;
		std::filesystem::path toolchain;
		std::string target;
		std::filesystem::path game_source;
		std::filesystem::path output;
		std::map<std::string, std::string> build_settings;
	};

	struct SourceAsset
	{
		std::filesystem::path file;
		Source source;
	};

	bool ReadProject(std::istream& input, Project& project, Diagnostic& diagnostic);
	void WriteProject(std::ostream& output, const Project& project);

	// Explicit module records select required registrations. Older projects without
	// them continue to request every declared native-module source.
	std::vector<std::string_view> RequiredProjectModules(const Project& project);

	// Index the project's authoring source by stable asset ID. Re-read from disk
	// for each manual compile so externally edited files don't yield stale assets.
	bool LoadProjectAssets(const std::filesystem::path& file, const Project& project,
		std::map<Id, SourceAsset>& assets, std::filesystem::path& problem_file, Diagnostic& diagnostic);
	// Move a referenced content file and atomically update its project-relative path,
	// preserving the stable ID. Destinations must remain under a configured content root.
	bool MoveProjectAsset(const std::filesystem::path& project_file, Id asset_id,
		const std::filesystem::path& destination, std::filesystem::path& problem_file, Diagnostic& diagnostic);
	bool DuplicateProjectAsset(const std::filesystem::path& project_file, Id asset_id,
		const std::filesystem::path& destination, Id& duplicate_id,
		std::filesystem::path& problem_file, Diagnostic& diagnostic);
	// Remove an indexed content asset and its reference. The project and file are
	// staged so failures restore both. Destination must resolve inside a content-root.
	bool DeleteProjectAsset(const std::filesystem::path& project_file, Id asset_id,
		std::filesystem::path& problem_file, Diagnostic& diagnostic);
}
