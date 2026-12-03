#pragma once

#include "wiResourceManager.h"

#include <filesystem>
#include <map>
#include <string>
#include <cstdint>

namespace bitforge::scripting
{
	class ProjectContentRegistry
	{
	public:
		struct Asset
		{
			std::filesystem::path file;
			wi::Resource resource;
		};

		// LoadManifest mutates the index on the caller's thread. Returned Asset
		// pointers remain valid until a successful reload or registry destruction.
		bool LoadManifest(const std::filesystem::path& manifest_file, std::string& error);
		const Asset* Find(std::uint64_t stable_id) const noexcept;
		const std::map<std::uint64_t, Asset>& Assets() const noexcept { return assets; }

	private:
		std::map<std::uint64_t, Asset> assets;
	};
}
