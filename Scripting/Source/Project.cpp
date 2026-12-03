#include "Project.h"
#include "SourceRecords.h"

#include <fstream>
#include <iomanip>
#include <ostream>
#include <set>
#include <chrono>
#include <limits>

namespace bitforge::scripting
{
	namespace
	{
		std::filesystem::path PathFromUtf8(std::string_view text)
		{
			return std::filesystem::path(std::u8string(text.begin(), text.end()));
		}

		bool ReadUniqueText(detail::Record& record, std::vector<std::string>& values)
		{
			std::string value;
			if (!record.Text(value) || value.empty() || !record.Done() ||
				std::find(values.begin(), values.end(), value) != values.end())
				return false;
			values.push_back(std::move(value));
			return true;
		}

		bool IsNativeModuleName(std::string_view value)
		{
			if (value.empty())
				return false;
			const auto first = [](unsigned char ch) { return (ch >= 'a' && ch <= 'z') ||
				(ch >= 'A' && ch <= 'Z') || ch == '_'; };
			const auto rest = [&](unsigned char ch) { return first(ch) || (ch >= '0' && ch <= '9'); };
			if (!first(static_cast<unsigned char>(value.front())))
				return false;
			return std::ranges::all_of(value.substr(1), [&](char ch) { return rest(static_cast<unsigned char>(ch)); });
		}

		bool IsWithin(const std::filesystem::path& file, const std::filesystem::path& root)
		{
			auto file_part = file.begin();
			for (auto root_part = root.begin(); root_part != root.end(); ++root_part, ++file_part)
				if (file_part == file.end() || *file_part != *root_part)
					return false;
			return true;
		}
	}

	bool ReadProject(std::istream& input, Project& project, Diagnostic& diagnostic)
	{
		diagnostic = {};
		detail::Reader reader{input, diagnostic};
		unsigned version;
		if (!reader.Header("bitforge-project", version, 2))
			return false;

		Project result;
		std::vector<std::string> roots;
		std::vector<std::string> content_roots;
		std::string text;
		while (reader.Next(text))
		{
			detail::Record record(text);
			const auto tag = record.Word();
			if (tag.empty())
				continue;
			bool valid = false;
			std::string value;
			if (tag == "name")
				valid = result.name.empty() && record.Text(result.name) && !result.name.empty() && record.Done();
			else if (tag == "source-root")
				valid = ReadUniqueText(record, roots);
			else if (tag == "content-root")
				valid = ReadUniqueText(record, content_roots);
			else if (tag == "module")
				valid = ReadUniqueText(record, result.modules);
			else if (tag == "native-module")
			{
				std::string name;
				valid = record.Text(name) && IsNativeModuleName(name) && record.Text(value) &&
					!value.empty() && record.Done() && std::ranges::none_of(result.native_modules,
						[&](const NativeModuleSource& module) { return module.name == name; });
				if (valid)
					result.native_modules.push_back({std::move(name), PathFromUtf8(value)});
			}
			else if (tag == "asset")
			{
				Id id = 0;
				valid = version >= 2 && record.Number(id) && id != 0 && record.Text(value) &&
					!value.empty() && !PathFromUtf8(value).is_absolute() && record.Done() && std::ranges::none_of(result.assets,
						[&](const ProjectAssetReference& asset) { return asset.id == id; });
				if (valid)
					result.assets.push_back({id, PathFromUtf8(value)});
			}
			else if (tag == "toolchain" || tag == "game-source" || tag == "output")
			{
				auto& path = tag == "toolchain" ? result.toolchain :
					tag == "game-source" ? result.game_source : result.output;
				valid = path.empty() && record.Text(value) && !value.empty() && record.Done();
				if (valid)
					path = PathFromUtf8(value);
			}
			else if (tag == "target")
				valid = result.target.empty() && record.Text(result.target) && !result.target.empty() && record.Done();
			else if (tag == "build-setting")
			{
				std::string key;
				valid = record.Text(key) && !key.empty() && record.Text(value) && record.Done() &&
					result.build_settings.emplace(std::move(key), std::move(value)).second;
			}
			if (!valid)
				return reader.Fail("invalid or repeated project record: " + std::string(tag));
		}
		if (!diagnostic.message.empty())
			return false;
		if (result.name.empty() || roots.empty())
			return reader.Fail("project requires a name and at least one source root");
		for (const auto& root : roots)
			result.source_roots.emplace_back(PathFromUtf8(root));
		for (const auto& root : content_roots)
			result.content_roots.emplace_back(PathFromUtf8(root));
		project = std::move(result);
		return true;
	}

	void WriteProject(std::ostream& output, const Project& project)
	{
		const auto write_path = [&output](std::string_view field, const std::filesystem::path& path)
		{
			const auto bytes = path.generic_u8string();
			const std::string_view utf8(reinterpret_cast<const char*>(bytes.data()), bytes.size());
			output << field << ' ' << std::quoted(utf8) << '\n';
		};
		output << "bitforge-project 2\nname " << std::quoted(project.name) << '\n';
		for (const auto& root : project.source_roots)
			write_path("source-root", root);
		for (const auto& root : project.content_roots)
			write_path("content-root", root);
		for (const auto& module : project.modules)
			output << "module " << std::quoted(module) << '\n';
		for (const auto& module : project.native_modules)
		{
			const auto bytes = module.source.generic_u8string();
			const std::string_view utf8(reinterpret_cast<const char*>(bytes.data()), bytes.size());
			output << "native-module " << std::quoted(module.name) << ' ' << std::quoted(utf8) << '\n';
		}
		for (const auto& asset : project.assets)
		{
			const auto bytes = asset.path.generic_u8string();
			const std::string_view utf8(reinterpret_cast<const char*>(bytes.data()), bytes.size());
			output << "asset " << asset.id << ' ' << std::quoted(utf8) << '\n';
		}
		if (!project.toolchain.empty())
			write_path("toolchain", project.toolchain);
		if (!project.target.empty())
			output << "target " << std::quoted(project.target) << '\n';
		if (!project.game_source.empty())
			write_path("game-source", project.game_source);
		if (!project.output.empty())
			write_path("output", project.output);
		for (const auto& [key, value] : project.build_settings)
			output << "build-setting " << std::quoted(key) << ' ' << std::quoted(value) << '\n';
	}

	bool MoveProjectAsset(const std::filesystem::path& project_file, Id asset_id,
		const std::filesystem::path& destination, std::filesystem::path& problem_file, Diagnostic& diagnostic)
	{
		problem_file = project_file;
		diagnostic = {};
		const auto fail = [&](const std::filesystem::path& path, std::string message)
		{
			problem_file = path;
			diagnostic = {0, std::move(message)};
			return false;
		};
		if (asset_id == 0 || destination.empty() || destination.is_absolute() ||
			destination.has_root_name() || std::ranges::any_of(destination,
				[](const auto& part) { return part == ".."; }))
			return fail(destination, "asset destination must be a project-relative path without '..'");

		std::error_code error;
		const auto project = std::filesystem::canonical(project_file, error);
		if (error)
			return fail(project_file, "could not resolve project file: " + error.message());
		std::ifstream input(project, std::ios::binary);
		Project configuration;
		if (!input || !ReadProject(input, configuration, diagnostic))
		{
			problem_file = project;
			return false;
		}
		const auto reference = std::ranges::find(configuration.assets, asset_id, &ProjectAssetReference::id);
		if (reference == configuration.assets.end())
			return fail(project, "project does not reference asset ID " + std::to_string(asset_id));

		const auto source_requested = project.parent_path() / reference->path;
		const auto source = std::filesystem::canonical(source_requested, error);
		if (error || !std::filesystem::is_regular_file(source, error) || error)
			return fail(source_requested, "referenced asset is not a regular file");
		std::vector<std::filesystem::path> content_roots;
		for (const auto& relative_root : configuration.content_roots)
		{
			const auto root = std::filesystem::canonical(project.parent_path() / relative_root, error);
			if (error || !std::filesystem::is_directory(root, error) || error)
				return fail(project.parent_path() / relative_root, "could not resolve configured content root");
			content_roots.push_back(root);
		}
		const auto root = std::ranges::find_if(content_roots,
			[&](const auto& candidate) { return IsWithin(source, candidate); });
		if (root == content_roots.end())
			return fail(source, "referenced asset is outside configured content roots");

		const auto destination_requested = project.parent_path() / destination;
		const auto destination_parent = std::filesystem::canonical(destination_requested.parent_path(), error);
		if (error || !std::filesystem::is_directory(destination_parent, error) || error)
			return fail(destination_requested.parent_path(), "asset destination parent must already exist");
		const auto destination_file = destination_parent / destination_requested.filename();
		if (!IsWithin(destination_file, *root))
			return fail(destination_file, "asset destination must remain inside the same configured content root");
		if (std::filesystem::exists(destination_file, error) || error)
			return fail(destination_file, "asset destination already exists or cannot be checked");
		if (destination_file == source)
			return fail(destination_file, "asset is already at the requested path");

		const auto temp = project.string() + ".bitforge-tmp-" +
			std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
		const auto backup = project.string() + ".bitforge-backup";
		if (std::filesystem::exists(temp, error) || error || std::filesystem::exists(backup, error) || error)
			return fail(project, "temporary project update path is unavailable");
		std::filesystem::rename(source, destination_file, error);
		if (error)
			return fail(source, "could not move asset: " + error.message());
		const auto rollback_asset = [&]() { std::error_code ignored; std::filesystem::rename(destination_file, source, ignored); };
		reference->path = std::filesystem::relative(destination_file, project.parent_path(), error);
		if (error)
		{
			rollback_asset();
			return fail(destination_file, "could not record the moved asset path: " + error.message());
		}
		{
			std::ofstream output(temp, std::ios::binary | std::ios::trunc);
			if (!output)
			{
				rollback_asset();
				return fail(project, "could not create temporary project update");
			}
			WriteProject(output, configuration);
			output.flush();
			if (!output)
			{
				output.close();
				std::filesystem::remove(temp, error);
				rollback_asset();
				return fail(project, "could not write temporary project update");
			}
		}
		std::filesystem::rename(project, backup, error);
		if (error)
		{
			const auto update_error = error.message();
			std::filesystem::remove(temp, error);
			rollback_asset();
			return fail(project, "could not stage project update: " + update_error);
		}
		std::filesystem::rename(temp, project, error);
		if (error)
		{
			const auto update_error = error.message();
			std::error_code ignored;
			std::filesystem::rename(backup, project, ignored);
			std::filesystem::remove(temp, ignored);
			rollback_asset();
			return fail(project, "could not publish project update: " + update_error);
		}
		std::filesystem::remove(backup, error);
		problem_file.clear();
		diagnostic = {};
		return true;
	}

	bool DuplicateProjectAsset(const std::filesystem::path& project_file, Id asset_id,
		const std::filesystem::path& destination, Id& duplicate_id,
		std::filesystem::path& problem_file, Diagnostic& diagnostic)
	{
		duplicate_id = 0;
		problem_file = project_file;
		diagnostic = {};
		const auto fail = [&](const std::filesystem::path& path, std::string message)
		{
			problem_file = path;
			diagnostic = {0, std::move(message)};
			return false;
		};
		if (asset_id == 0 || destination.empty() || destination.is_absolute() || destination.has_root_name() ||
			std::ranges::any_of(destination, [](const auto& part) { return part == ".."; }))
			return fail(destination, "asset destination must be a project-relative path without '..'");

		std::error_code error;
		const auto project = std::filesystem::canonical(project_file, error);
		if (error)
			return fail(project_file, "could not resolve project file: " + error.message());
		std::ifstream input(project, std::ios::binary);
		Project configuration;
		if (!input || !ReadProject(input, configuration, diagnostic))
		{
			problem_file = project;
			return false;
		}
		const auto reference = std::ranges::find(configuration.assets, asset_id, &ProjectAssetReference::id);
		if (reference == configuration.assets.end())
			return fail(project, "project does not reference asset ID " + std::to_string(asset_id));
		const auto source_requested = project.parent_path() / reference->path;
		const auto source = std::filesystem::canonical(source_requested, error);
		if (error || !std::filesystem::is_regular_file(source, error) || error)
			return fail(source_requested, "referenced asset is not a regular file");
		const auto destination_requested = project.parent_path() / destination;
		const auto destination_parent = std::filesystem::canonical(destination_requested.parent_path(), error);
		if (error || !std::filesystem::is_directory(destination_parent, error) || error)
			return fail(destination_requested.parent_path(), "asset destination parent must already exist");
		const auto destination_file = destination_parent / destination_requested.filename();
		if (destination_file.extension() != source.extension())
			return fail(destination_file, "duplicated asset must keep its original file extension");
		if (std::filesystem::exists(destination_file, error) || error)
			return fail(destination_file, "asset destination already exists or cannot be checked");

		std::vector<std::filesystem::path> content_roots;
		for (const auto& relative_root : configuration.content_roots)
		{
			const auto root = std::filesystem::canonical(project.parent_path() / relative_root, error);
			if (error || !std::filesystem::is_directory(root, error) || error)
				return fail(project.parent_path() / relative_root, "could not resolve configured content root");
			content_roots.push_back(root);
		}
		const auto content_root = std::ranges::find_if(content_roots,
			[&](const auto& root) { return IsWithin(source, root) && IsWithin(destination_file, root); });
		if (content_root == content_roots.end())
			return fail(destination_file, "duplicated asset must remain inside the same configured content root");

		Id highest = 0;
		for (const auto& item : configuration.assets)
			highest = std::max(highest, item.id);
		for (const auto& relative_root : configuration.source_roots)
		{
			const auto root = std::filesystem::canonical(project.parent_path() / relative_root, error);
			if (error || !std::filesystem::is_directory(root, error) || error)
				return fail(project.parent_path() / relative_root, "could not resolve configured source root");
			std::filesystem::recursive_directory_iterator it(root,
				std::filesystem::directory_options::skip_permission_denied, error);
			const std::filesystem::recursive_directory_iterator end;
			for (; !error && it != end; it.increment(error))
			{
				if (!it->is_regular_file(error) || error || it->path().extension() != ".bf")
					continue;
				const auto file = std::filesystem::canonical(it->path(), error);
				if (error || !IsWithin(file, root))
					return fail(it->path(), "source graph resolves outside its configured source root");
				std::ifstream source_input(file, std::ios::binary);
				Source source_asset;
				Diagnostic source_diagnostic;
				if (!source_input || !ReadSource(source_input, source_asset, source_diagnostic))
					return fail(file, source_diagnostic.message.empty() ? "could not read graph source ID" : source_diagnostic.message);
				highest = std::max(highest, source_asset.id);
			}
			if (error)
				return fail(root, "could not enumerate source root: " + error.message());
		}
		if (highest == std::numeric_limits<Id>::max())
			return fail(project, "no stable asset IDs remain for a duplicate");
		const Id new_id = highest + 1;

		const auto temp = project.string() + ".bitforge-tmp-" +
			std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
		const auto backup = project.string() + ".bitforge-backup";
		if (std::filesystem::exists(temp, error) || error || std::filesystem::exists(backup, error) || error)
			return fail(project, "temporary project update path is unavailable");
		std::filesystem::copy_file(source, destination_file, std::filesystem::copy_options::none, error);
		if (error)
			return fail(destination_file, "could not duplicate asset: " + error.message());
		const auto remove_duplicate = [&]() { std::error_code ignored; std::filesystem::remove(destination_file, ignored); };
		configuration.assets.push_back({new_id, std::filesystem::relative(destination_file, project.parent_path(), error)});
		if (error)
		{
			remove_duplicate();
			return fail(destination_file, "could not record duplicate asset path: " + error.message());
		}
		{
			std::ofstream output(temp, std::ios::binary | std::ios::trunc);
			if (!output)
			{
				remove_duplicate();
				return fail(project, "could not create temporary project update");
			}
			WriteProject(output, configuration);
			output.flush();
			if (!output)
			{
				output.close();
				std::filesystem::remove(temp, error);
				remove_duplicate();
				return fail(project, "could not write temporary project update");
			}
		}
		std::filesystem::rename(project, backup, error);
		if (error)
		{
			const auto update_error = error.message();
			std::filesystem::remove(temp, error);
			remove_duplicate();
			return fail(project, "could not stage project update: " + update_error);
		}
		std::filesystem::rename(temp, project, error);
		if (error)
		{
			const auto update_error = error.message();
			std::error_code ignored;
			std::filesystem::rename(backup, project, ignored);
			std::filesystem::remove(temp, ignored);
			remove_duplicate();
			return fail(project, "could not publish project update: " + update_error);
		}
		std::filesystem::remove(backup, error);
		duplicate_id = new_id;
		problem_file.clear();
		diagnostic = {};
		return true;
	}

	bool DeleteProjectAsset(const std::filesystem::path& project_file, Id asset_id,
		std::filesystem::path& problem_file, Diagnostic& diagnostic)
	{
		problem_file = project_file;
		diagnostic = {};
		const auto fail = [&](const std::filesystem::path& path, std::string message)
		{
			problem_file = path;
			diagnostic = {0, std::move(message)};
			return false;
		};
		if (asset_id == 0)
			return fail(project_file, "asset ID must be nonzero");
		std::error_code error;
		const auto project = std::filesystem::canonical(project_file, error);
		if (error)
			return fail(project_file, "could not resolve project file: " + error.message());
		std::ifstream input(project, std::ios::binary);
		Project configuration;
		if (!input || !ReadProject(input, configuration, diagnostic))
		{
			problem_file = project;
			return false;
		}
		const auto reference = std::ranges::find(configuration.assets, asset_id, &ProjectAssetReference::id);
		if (reference == configuration.assets.end())
			return fail(project, "project does not reference asset ID " + std::to_string(asset_id));
		const auto source_requested = project.parent_path() / reference->path;
		const auto source = std::filesystem::canonical(source_requested, error);
		if (error || !std::filesystem::is_regular_file(source, error) || error)
			return fail(source_requested, "referenced asset is not a regular file");
		bool inside_content_root = false;
		for (const auto& relative_root : configuration.content_roots)
		{
			const auto root = std::filesystem::canonical(project.parent_path() / relative_root, error);
			if (error || !std::filesystem::is_directory(root, error) || error)
				return fail(project.parent_path() / relative_root, "could not resolve configured content root");
			inside_content_root = inside_content_root || IsWithin(source, root);
		}
		if (!inside_content_root)
			return fail(source, "referenced asset is outside configured content roots");

		const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
		const auto temp = project.string() + ".bitforge-tmp-" + suffix;
		const auto backup = project.string() + ".bitforge-backup";
		const auto quarantine = source.string() + ".bitforge-delete-" + suffix;
		if (std::filesystem::exists(temp, error) || error || std::filesystem::exists(backup, error) || error ||
			std::filesystem::exists(quarantine, error) || error)
			return fail(project, "temporary project or asset update path is unavailable");
		configuration.assets.erase(reference);
		std::filesystem::rename(source, quarantine, error);
		if (error)
			return fail(source, "could not stage asset deletion: " + error.message());
		const auto restore_asset = [&]() { std::error_code ignored; std::filesystem::rename(quarantine, source, ignored); };
		{
			std::ofstream output(temp, std::ios::binary | std::ios::trunc);
			if (!output)
			{
				restore_asset();
				return fail(project, "could not create temporary project update");
			}
			WriteProject(output, configuration);
			output.flush();
			if (!output)
			{
				output.close();
				std::filesystem::remove(temp, error);
				restore_asset();
				return fail(project, "could not write temporary project update");
			}
		}
		std::filesystem::rename(project, backup, error);
		if (error)
		{
			const auto update_error = error.message();
			std::filesystem::remove(temp, error);
			restore_asset();
			return fail(project, "could not stage project update: " + update_error);
		}
		std::filesystem::rename(temp, project, error);
		if (error)
		{
			const auto update_error = error.message();
			std::error_code ignored;
			std::filesystem::rename(backup, project, ignored);
			std::filesystem::remove(temp, ignored);
			restore_asset();
			return fail(project, "could not publish project update: " + update_error);
		}
		std::filesystem::remove(quarantine, error);
		if (error)
		{
			const auto remove_error = error.message();
			std::error_code ignored;
			std::filesystem::rename(project, temp, ignored);
			std::filesystem::rename(backup, project, ignored);
			std::filesystem::rename(quarantine, source, ignored);
			std::filesystem::remove(temp, ignored);
			return fail(source, "could not remove staged asset: " + remove_error);
		}
		std::filesystem::remove(backup, error);
		problem_file.clear();
		diagnostic = {};
		return true;
	}

	std::vector<std::string_view> RequiredProjectModules(const Project& project)
	{
		std::vector<std::string_view> result;
		if (!project.modules.empty())
		{
			result.reserve(project.modules.size());
			for (const auto& module : project.modules)
				result.push_back(module);
		}
		else
		{
			result.reserve(project.native_modules.size());
			for (const auto& module : project.native_modules)
				result.push_back(module.name);
		}
		return result;
	}

	bool LoadProjectAssets(const std::filesystem::path& file, const Project& project,
		std::map<Id, SourceAsset>& assets, std::filesystem::path& problem_file, Diagnostic& diagnostic)
	{
		std::set<std::filesystem::path> paths;
		std::error_code error;
		const auto fail = [&](const std::filesystem::path& path, std::string message)
		{
			problem_file = path;
			diagnostic = {0, std::move(message)};
			return false;
		};
		for (const auto& relative_root : project.source_roots)
		{
			const auto root = file.parent_path() / relative_root;
			std::filesystem::recursive_directory_iterator it(root, error);
			const std::filesystem::recursive_directory_iterator end;
			for (; !error && it != end; it.increment(error))
			{
				if (it->path().extension() != ".bf" || !it->is_regular_file(error))
					continue;
				const auto canonical = std::filesystem::canonical(it->path(), error);
				if (!error)
					paths.insert(canonical);
			}
			if (error)
				return fail(root, "could not enumerate source root: " + error.message());
		}

		std::map<Id, SourceAsset> result;
		for (const auto& path : paths)
		{
			std::ifstream input(path, std::ios::binary);
			if (!input)
				return fail(path, "could not open graph source");
			Source source;
			if (!ReadSource(input, source, diagnostic))
			{
				problem_file = path;
				return false;
			}
			const auto id = source.id;
			if (const auto previous = result.find(id); previous != result.end())
				return fail(path, "duplicate asset ID " + std::to_string(id) + " also used in " +
					previous->second.file.string());
			result.emplace(id, SourceAsset{path, std::move(source)});
		}

		std::set<std::filesystem::path> content_root_paths;
		for (const auto& relative_root : project.content_roots)
		{
			const auto requested_root = file.parent_path() / relative_root;
			const auto root = std::filesystem::canonical(requested_root, error);
			if (error || !std::filesystem::is_directory(root, error) || error)
				return fail(requested_root, "could not resolve project content root");
			content_root_paths.insert(root);
		}
		std::set<std::filesystem::path> content_files;
		for (const auto& reference : project.assets)
		{
			if (result.contains(reference.id))
				return fail(file, "project asset ID collides with a graph asset ID: " + std::to_string(reference.id));
			const auto requested_file = file.parent_path() / reference.path;
			const auto asset_file = std::filesystem::canonical(requested_file, error);
			if (error || !std::filesystem::is_regular_file(asset_file, error) || error)
				return fail(requested_file, "project asset does not resolve to a regular file");
			if (std::ranges::none_of(content_root_paths,
				[&](const std::filesystem::path& root) { return IsWithin(asset_file, root); }))
				return fail(asset_file, "project asset must be inside a configured content-root");
			if (!content_files.insert(asset_file).second)
				return fail(asset_file, "project asset path is referenced more than once");
		}
		assets = std::move(result);
		problem_file.clear();
		diagnostic = {};
		return true;
	}
}
