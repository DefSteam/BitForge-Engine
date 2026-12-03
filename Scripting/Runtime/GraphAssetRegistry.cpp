#include "GraphAssetRegistry.h"

#include <set>
#include <sstream>
#include <system_error>

namespace bitforge::scripting
{
	namespace
	{
		bool IsWithin(const std::filesystem::path& file, const std::filesystem::path& root)
		{
			auto file_part = file.begin();
			for (auto root_part = root.begin(); root_part != root.end(); ++root_part, ++file_part)
				if (file_part == file.end() || *file_part != *root_part)
					return false;
			return true;
		}
	}

	bool GraphAssetRegistry::LoadProject(const std::filesystem::path& project_file,
		std::filesystem::path& problem_file, Diagnostic& diagnostic)
	{
		std::error_code error;
		const auto canonical_project = std::filesystem::canonical(project_file, error);
		if (error)
		{
			problem_file = project_file;
			diagnostic = {0, "could not resolve project file: " + error.message()};
			return false;
		}

		auto next_project_resource = wi::resourcemanager::Load(canonical_project.string());
		if (!next_project_resource.IsValid())
		{
			problem_file = canonical_project;
			diagnostic = {0, "could not load project resource"};
			return false;
		}
		Project project;
		std::istringstream project_text(next_project_resource.GetScript());
		if (!ReadProject(project_text, project, diagnostic))
		{
			problem_file = canonical_project;
			return false;
		}

		const auto fail = [&](const std::filesystem::path& path, std::string message)
		{
			problem_file = path;
			diagnostic = {0, std::move(message)};
			return false;
		};

		std::set<std::filesystem::path> source_files;
		std::set<std::filesystem::path> source_roots;
		for (const auto& relative_root : project.source_roots)
		{
			const auto requested_root = canonical_project.parent_path() / relative_root;
			const auto root = std::filesystem::canonical(requested_root, error);
			if (error)
				return fail(requested_root, "could not resolve source root: " + error.message());
			if (!std::filesystem::is_directory(root, error) || error)
				return fail(root, "source root is not a readable directory");
			if (!source_roots.insert(root).second)
				continue;

			std::filesystem::recursive_directory_iterator it(root, error);
			const std::filesystem::recursive_directory_iterator end;
			for (; !error && it != end; it.increment(error))
			{
				if (it->path().extension() != ".bf")
					continue;
				if (!it->is_regular_file(error))
				{
					if (error)
						break;
					continue;
				}
				const auto source_file = std::filesystem::canonical(it->path(), error);
				if (error)
					break;
				source_files.insert(source_file);
			}
			if (error)
				return fail(root, "could not enumerate source root: " + error.message());
		}

		std::map<Id, Asset> next_assets;
		for (const auto& source_file : source_files)
		{
			auto resource = wi::resourcemanager::Load(source_file.string());
			if (!resource.IsValid())
				return fail(source_file, "could not load graph source resource");

			Source source;
			std::istringstream source_text(resource.GetScript());
			if (!ReadSource(source_text, source, diagnostic))
			{
				problem_file = source_file;
				return false;
			}
			const auto existing = next_assets.find(source.id);
			if (existing != next_assets.end())
			{
				return fail(source_file, "duplicate asset ID " + std::to_string(source.id) +
					" also used in " + existing->second.file.string());
			}
			next_assets.emplace(source.id, Asset{source_file, std::move(source), std::move(resource)});
		}

		std::set<std::filesystem::path> content_roots;
		for (const auto& relative_root : project.content_roots)
		{
			const auto requested_root = canonical_project.parent_path() / relative_root;
			const auto root = std::filesystem::canonical(requested_root, error);
			if (error || !std::filesystem::is_directory(root, error) || error)
				return fail(requested_root, "could not resolve content root");
			content_roots.insert(root);
		}
		std::map<Id, ContentAsset> next_content_assets;
		std::set<std::filesystem::path> referenced_files;
		for (const auto& reference : project.assets)
		{
			if (next_assets.contains(reference.id))
				return fail(canonical_project, "project asset ID collides with a graph asset ID");
			const auto requested_file = canonical_project.parent_path() / reference.path;
			const auto file = std::filesystem::canonical(requested_file, error);
			if (error || !std::filesystem::is_regular_file(file, error) || error)
				return fail(requested_file, "project asset does not resolve to a regular file");
			if (std::ranges::none_of(content_roots,
				[&](const std::filesystem::path& root) { return IsWithin(file, root); }))
				return fail(file, "project asset must be inside a configured content-root");
			if (!referenced_files.insert(file).second)
				return fail(file, "project asset path is referenced more than once");
			auto resource = wi::resourcemanager::Load(file.string());
			if (!resource.IsValid())
				return fail(file, "could not load project asset resource");
			next_content_assets.emplace(reference.id, ContentAsset{file, std::move(resource)});
		}

		project_resource = std::move(next_project_resource);
		configuration = std::move(project);
		assets = std::move(next_assets);
		content_assets = std::move(next_content_assets);
		problem_file.clear();
		diagnostic = {};
		return true;
	}

	const GraphAssetRegistry::Asset* GraphAssetRegistry::Find(Id asset_id) const noexcept
	{
		const auto it = assets.find(asset_id);
		return it != assets.end() ? &it->second : nullptr;
	}

	const GraphAssetRegistry::ContentAsset* GraphAssetRegistry::FindContentAsset(Id asset_id) const noexcept
	{
		const auto it = content_assets.find(asset_id);
		return it != content_assets.end() ? &it->second : nullptr;
	}
}
