#pragma once

#include <cstddef>
#include <cstdint>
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

		// Rejects malformed trees, duplicate/empty panel IDs, invalid active tabs,
		// excessive nesting and invalid split fractions. On failure no state changes.
		bool Reset(Node root);
		const Node& Root() const noexcept { return root; }
		bool Empty() const noexcept { return root.kind == Kind::Tabs && root.tabs.empty(); }
		bool Activate(std::string_view panel);
		bool Close(std::string_view panel);
		// The target names a panel in the destination stack. Center inserts before
		// the requested index (clamped to its length); edge creates a 50/50 split.
		// Failed drops leave the entire tree unchanged.
		bool Move(std::string_view panel, std::string_view target, Drop drop, std::size_t index = SIZE_MAX);
		bool Open(std::string panel, std::string_view target, Drop drop = Drop::Center);
		bool Resize(std::string_view descendant, float fraction);
	private:
		Node root;
	};
}
