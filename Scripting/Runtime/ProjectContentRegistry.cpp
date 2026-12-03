#include "ProjectContentRegistry.h"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <ranges>
#include <set>
#include <sstream>

namespace bitforge::scripting
{
	namespace
	{
		std::filesystem::path FromUtf8(std::string_view text)
		{
			std::u8string encoded;
			encoded.reserve(text.size());
			for (const auto ch : text)
				encoded.push_back(static_cast<char8_t>(static_cast<unsigned char>(ch)));
			return std::filesystem::path(encoded);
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

	bool ProjectContentRegistry::LoadManifest(const std::filesystem::path& manifest_file, std::string& error)
	{
		error.clear();
		std::error_code ec;
		const auto manifest = std::filesystem::canonical(manifest_file, ec);
		if (ec)
		{
			error = "could not resolve content manifest: " + ec.message();
			return false;
		}
		std::ifstream input(manifest, std::ios::binary);
		std::string header;
		if (!input || !std::getline(input, header))
		{
			error = "invalid or unreadable content manifest header";
			return false;
		}
		if (!header.empty() && header.back() == '\r')
			header.pop_back();
		if (header != "bitforge-content-manifest 1")
		{
			error = "invalid or unreadable content manifest header";
			return false;
		}

		std::map<std::uint64_t, Asset> next;
		std::set<std::filesystem::path> paths;
		std::string line;
		std::size_t line_number = 1;
		while (std::getline(input, line))
		{
			++line_number;
			if (!line.empty() && line.back() == '\r')
				line.pop_back();
			std::istringstream record(line);
			std::string tag;
			std::uint64_t id = 0;
			std::string encoded_path;
			std::string trailing;
			if (!(record >> tag >> id >> std::quoted(encoded_path)) || (record >> trailing) ||
				tag != "asset" || id == 0 || encoded_path.empty())
			{
				error = "invalid content manifest record at line " + std::to_string(line_number);
				return false;
			}
			const auto relative_path = FromUtf8(encoded_path);
			if (relative_path.is_absolute() || relative_path.has_root_name() ||
				std::ranges::any_of(relative_path, [](const auto& part) { return part == ".."; }))
			{
				error = "content manifest path escapes its content directory at line " + std::to_string(line_number);
				return false;
			}
			const auto requested = manifest.parent_path() / relative_path;
			const auto asset_file = std::filesystem::canonical(requested, ec);
			if (ec || !std::filesystem::is_regular_file(asset_file, ec) || ec ||
				!IsWithin(asset_file, manifest.parent_path()))
			{
				error = "content manifest asset is missing or outside its content directory at line " +
					std::to_string(line_number);
				return false;
			}
			if (!paths.insert(asset_file).second || next.contains(id))
			{
				error = "duplicate stable asset ID or path in content manifest at line " + std::to_string(line_number);
				return false;
			}
			auto resource = wi::resourcemanager::Load(asset_file.string());
			if (!resource.IsValid())
			{
				error = "could not load content manifest asset at line " + std::to_string(line_number);
				return false;
			}
			next.emplace(id, Asset{asset_file, std::move(resource)});
		}
		if (!input.eof())
		{
			error = "could not read content manifest";
			return false;
		}
		assets = std::move(next);
		return true;
	}

	const ProjectContentRegistry::Asset* ProjectContentRegistry::Find(std::uint64_t stable_id) const noexcept
	{
		const auto it = assets.find(stable_id);
		return it != assets.end() ? &it->second : nullptr;
	}
}
