#include "DockLayout.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace bitforge::editor
{
	namespace
	{
		using Node = DockLayout::Node;
		using Kind = DockLayout::Kind;
		using Drop = DockLayout::Drop;
		constexpr std::size_t max_depth = 64, max_panels = 4096;

		bool Valid(const Node& node, std::set<std::string>& seen, std::size_t depth, bool root)
		{
			if (depth > max_depth) return false;
			if (node.kind == Kind::Tabs)
			{
				if (!node.children.empty() || (node.tabs.empty() && (!root || !node.active.empty()))) return false;
				bool active = node.tabs.empty();
				for (const auto& tab : node.tabs)
				{
					if (tab.empty() || !seen.insert(tab).second || seen.size() > max_panels) return false;
					active |= tab == node.active;
				}
				return active;
			}
			if ((node.kind != Kind::Horizontal && node.kind != Kind::Vertical) || !node.tabs.empty() ||
				!node.active.empty() || node.children.size() != 2 || !std::isfinite(node.fraction) ||
				node.fraction <= 0 || node.fraction >= 1) return false;
			return Valid(node.children[0], seen, depth + 1, false) && Valid(node.children[1], seen, depth + 1, false);
		}

		Node* Find(Node& node, std::string_view panel)
		{
			if (node.kind == Kind::Tabs)
				return std::find(node.tabs.begin(), node.tabs.end(), panel) != node.tabs.end() ? &node : nullptr;
			for (auto& child : node.children)
				if (auto* found = Find(child, panel)) return found;
			return nullptr;
		}

		bool Remove(Node& node, std::string_view panel)
		{
			if (node.kind == Kind::Tabs)
			{
				const auto it = std::find(node.tabs.begin(), node.tabs.end(), panel);
				if (it == node.tabs.end()) return false;
				const auto index = std::size_t(it - node.tabs.begin());
				const bool active = node.active == panel;
				node.tabs.erase(it);
				if (active) node.active = node.tabs.empty() ? "" : node.tabs[std::min(index, node.tabs.size() - 1)];
				return true;
			}
			for (std::size_t i = 0; i < 2; ++i)
				if (Remove(node.children[i], panel))
				{
					if (node.children[i].kind == Kind::Tabs && node.children[i].tabs.empty())
					{
						Node survivor = std::move(node.children[1-i]);
						node = std::move(survivor);
					}
					return true;
				}
			return false;
		}

		bool Insert(Node& root, std::string panel, std::string_view target, Drop drop, std::size_t index)
		{
			Node* stack = Find(root, target);
			if (!stack) return false;
			if (drop == Drop::Center)
			{
				index = std::min(index, stack->tabs.size());
				stack->tabs.insert(stack->tabs.begin() + index, panel);
				stack->active = std::move(panel);
				return true;
			}
			if (drop != Drop::Left && drop != Drop::Right && drop != Drop::Top && drop != Drop::Bottom) return false;
			Node old = std::move(*stack);
			Node added;
			added.tabs.push_back(panel);
			added.active = std::move(panel);
			Node split;
			split.kind = drop == Drop::Left || drop == Drop::Right ? Kind::Horizontal : Kind::Vertical;
			if (drop == Drop::Left || drop == Drop::Top)
				split.children = {std::move(added), std::move(old)};
			else
				split.children = {std::move(old), std::move(added)};
			*stack = std::move(split);
			return true;
		}
	}

	bool DockLayout::Reset(Node candidate)
	{
		std::set<std::string> seen;
		if (!Valid(candidate, seen, 0, true)) return false;
		root = std::move(candidate);
		return true;
	}
	bool DockLayout::Activate(std::string_view panel)
	{
		auto* stack = Find(root, panel);
		if (!stack) return false;
		stack->active = panel;
		return true;
	}
	bool DockLayout::Close(std::string_view panel) { return Remove(root, panel); }
	bool DockLayout::Move(std::string_view panel, std::string_view target, Drop drop, std::size_t index)
	{
		if (panel == target || !Find(root, panel) || !Find(root, target)) return false;
		Node candidate = root;
		if (!Remove(candidate, panel) || !Insert(candidate, std::string(panel), target, drop, index)) return false;
		return Reset(std::move(candidate));
	}
	bool DockLayout::Open(std::string panel, std::string_view target, Drop drop)
	{
		if (panel.empty() || Find(root, panel) || (drop != Drop::Center && drop != Drop::Left &&
			drop != Drop::Right && drop != Drop::Top && drop != Drop::Bottom)) return false;
		Node candidate = root;
		if (candidate.kind == Kind::Tabs && candidate.tabs.empty())
		{
			if (!target.empty()) return false;
			candidate.tabs.push_back(panel);
			candidate.active = std::move(panel);
		}
		else if (!Insert(candidate, std::move(panel), target, drop, SIZE_MAX)) return false;
		return Reset(std::move(candidate));
	}
	bool DockLayout::Resize(std::string_view descendant, float fraction)
	{
		if (!std::isfinite(fraction) || fraction <= 0 || fraction >= 1 || root.kind == Kind::Tabs) return false;
		Node* split = &root;
		while (split->kind != Kind::Tabs)
		{
			Node* child = Find(split->children[0], descendant) ? &split->children[0] :
				Find(split->children[1], descendant) ? &split->children[1] : nullptr;
			if (!child) return false;
			if (child->kind == Kind::Tabs) { split->fraction = fraction; return true; }
			split = child;
		}
		return false;
	}
}
