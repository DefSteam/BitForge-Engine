#pragma once

#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

namespace wi
{
	struct Canvas;
	namespace scene { struct Scene; }
	namespace graphics { struct CommandList; }
}

namespace bitforge::editor
{
	// Editor owns this workspace. Its methods catch authoring failures before
	// returning to the legacy engine and editor targets.
	class GraphWorkspace
	{
	public:
		GraphWorkspace();
		~GraphWorkspace();
		bool Open(std::string_view path = {}) noexcept;
		bool HasDocument() const noexcept;
		bool IsDirty() const noexcept;
		std::string DocumentTitle() const;
		bool SaveDocument() noexcept;
		bool CloseDocument(bool discard_changes = false) noexcept;
		std::string_view MemberName(std::uint64_t asset, std::uint64_t member) const noexcept;
		std::string_view DebugInstanceValues(std::uint64_t asset) const noexcept;
		bool Active() const noexcept;
		bool ShowsScene() const noexcept;
		bool UpdatesScene() const noexcept;
		bool IsTyping() const noexcept;
		bool Text(std::string_view utf8) noexcept;
		bool CanExit() noexcept;
		std::size_t ProjectAssetCount() const noexcept;
		std::filesystem::path ProjectAssetPath(std::size_t index) const;
		bool RenameProjectContentFile(const std::filesystem::path& source,
			const std::filesystem::path& destination) noexcept;
		bool DuplicateProjectContentAsset(const std::filesystem::path& source,
			std::filesystem::path& duplicate) noexcept;
		bool DeleteProjectContentAsset(const std::filesystem::path& source) noexcept;
		std::size_t ProjectContentRootCount() const noexcept;
		std::filesystem::path ProjectContentRootPath(std::size_t index) const;
		std::size_t ProjectBrowserRootCount() const noexcept;
		std::filesystem::path ProjectBrowserRootPath(std::size_t index) const;
		std::size_t ProjectBrowserRootForPath(const std::filesystem::path& path) const noexcept;
		bool ProjectBrowserRootIsContent(std::size_t index) const noexcept;
		void Release() noexcept;
		struct Placement
		{
			std::uint64_t asset, graph;
			unsigned role;
			const std::string& name;
		};
		struct Bounds
		{
			float x = 0, y = 0, width = 0, height = 0;
		};
		using PlaceActor = bool (*)(void*, const Placement&) noexcept;
		using SelectEntity = bool (*)(void*, std::uint64_t) noexcept;
		using IsEntitySelected = bool (*)(void*, std::uint64_t) noexcept;
		void Deactivate() noexcept;
		void Update(const wi::Canvas& canvas, Bounds workspace, wi::scene::Scene& authored,
			wi::scene::Scene*& rendered, float dt, void* editor, PlaceActor place,
			SelectEntity select_entity, IsEntitySelected is_entity_selected) noexcept;
		void Draw(const wi::Canvas& canvas, Bounds workspace, wi::graphics::CommandList cmd) const noexcept;

	private:
		struct State;
		std::unique_ptr<State> state;
	};
}
