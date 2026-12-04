#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace bitforge::editor
{
	// Editor-thread model only. Panel identities are stable strings owned by the
	// caller's panel registry; this model never owns or destroys panel content.
	class DockLayout
	{
	public:
		enum class Kind { Tabs, Horizontal, Vertical };
		enum class Drop { Center, Left, Right, Top, Bottom };
		struct Node
		{
			Kind kind = Kind::Tabs;
			std::vector<std::string> tabs;
			std::string active;
			float fraction = 0.5f; // First child's share of a split.
			std::vector<Node> children; // Exactly two for a split; none for tabs.
			bool operator==(const Node&) const = default;
		};
		struct Size { float width = 0, height = 0; };
		struct Rect { float x = 0, y = 0, width = 0, height = 0; };
		struct StackBounds
		{
			std::string anchor; // First tab identifies the stack while the layout is unchanged.
			Rect bounds;
		};
		struct SplitBounds
		{
			std::vector<std::size_t> path; // Child indices from root; invalidated by a tree edit.
			Kind kind;
			Rect container;
			Rect bounds;
			float minimum_fraction, maximum_fraction;
		};
		struct Geometry
		{
			std::vector<StackBounds> stacks;
			std::vector<SplitBounds> splits;
		};
		using MinimumSize = std::function<Size(std::string_view)>;

		// Rejects malformed trees, duplicate/empty panel IDs, invalid active tabs,
		// excessive nesting and invalid split fractions. On failure no state changes.
		bool Reset(Node root);
		const Node& Root() const noexcept { return root; }
		bool Empty() const noexcept { return root.kind == Kind::Tabs && root.tabs.empty(); }
		bool Activate(std::string_view panel);
		bool Close(std::string_view panel);
		// The target names a panel in the destination stack. Center moves/opens before
		// the requested index (clamped to its length); edge creates a 50/50 split.
		// Failed operations leave the entire tree unchanged.
		bool Move(std::string_view panel, std::string_view target, Drop drop, std::size_t index = SIZE_MAX);
		bool Open(std::string panel, std::string_view target, Drop drop = Drop::Center, std::size_t index = SIZE_MAX);
		bool Resize(std::string_view descendant, float fraction);
		// Calculates non-overlapping rectangles in logical units. Returns false and
		// leaves output unchanged when bounds cannot satisfy all minimum sizes.
		bool Measure(Rect bounds, float divider, const MinimumSize& minimum, Geometry& output) const;
		// A path identifies the exact split, unlike Resize's nearest-split shortcut.
		bool ResizeAt(const std::vector<std::size_t>& path, float fraction);
		// Versioned, bounded text representation for per-user workspace settings.
		// Deserialization is transactional and rejects malformed or excessive input.
		std::string Serialize() const;
		static bool Deserialize(std::string_view text, DockLayout& output);
	private:
		Node root;
	};
}
