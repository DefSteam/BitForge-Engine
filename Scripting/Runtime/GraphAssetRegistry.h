#pragma once

#include "Project.h"
#include "wiResourceManager.h"

#include <filesystem>
#include <map>

namespace bitforge::scripting
{
	// Project-scoped stable graph IDs mapped to source models and engine-managed
	// text resources. Mutate on the owning thread; returned Asset pointers remain
	// valid until a successful LoadProject() or registry destruction.
	class GraphAssetRegistry
	{
	public:
		struct Asset
		{
			std::filesystem::path file;
			Source source;
			wi::Resource resource;
		};
		struct ContentAsset
		{
			std::filesystem::path file;
			wi::Resource resource;
		};

		bool LoadProject(const std::filesystem::path& project_file,
			std::filesystem::path& problem_file, Diagnostic& diagnostic);
		const Asset* Find(Id asset_id) const noexcept;
		const std::map<Id, Asset>& Assets() const noexcept { return assets; }
		const ContentAsset* FindContentAsset(Id asset_id) const noexcept;
		const std::map<Id, ContentAsset>& ContentAssets() const noexcept { return content_assets; }
		const Project& Configuration() const noexcept { return configuration; }
		std::size_t Size() const noexcept { return assets.size(); }
		const wi::Resource& ProjectResource() const noexcept { return project_resource; }

	private:
		wi::Resource project_resource;
		Project configuration;
		std::map<Id, Asset> assets;
		std::map<Id, ContentAsset> content_assets;
	};
}
