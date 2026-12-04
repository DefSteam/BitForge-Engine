#include "DockLayout.h"

#include <algorithm>
#include <cmath>
#include <map>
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
	bool DockLayout::ResizeAt(const std::vector<std::size_t>& path, float fraction)
	{
		if (!std::isfinite(fraction) || fraction <= 0 || fraction >= 1 || path.size() > max_depth)
			return false;
		Node* node = &root;
		for (const auto child : path)
		{
			if (node->kind == Kind::Tabs || child >= node->children.size()) return false;
			node = &node->children[child];
		}
		if (node->kind == Kind::Tabs) return false;
		node->fraction = fraction;
		return true;
	}
	bool DockLayout::Measure(Rect bounds, float divider, const MinimumSize& minimum, Geometry& output) const
	{
		const auto finite = [](float value) { return std::isfinite(value); };
		if (!minimum || !finite(bounds.x) || !finite(bounds.y) || !finite(bounds.width) ||
			!finite(bounds.height) || bounds.width < 0 || bounds.height < 0 ||
			!finite(divider) || divider < 0 || !finite(bounds.x + bounds.width) ||
			!finite(bounds.y + bounds.height)) return false;
		std::map<const Node*, Size> minima;
		auto required = [&](auto&& self, const Node& node, Size& size) -> bool {
			if (node.kind == Kind::Tabs)
			{
				size = {};
				for (const auto& panel : node.tabs)
				{
					const auto panel_size = minimum(panel);
					if (!finite(panel_size.width) || !finite(panel_size.height) ||
						panel_size.width < 0 || panel_size.height < 0) return false;
					size.width = std::max(size.width, panel_size.width);
					size.height = std::max(size.height, panel_size.height);
				}
				minima.emplace(&node, size);
				return true;
			}
			Size first, second;
			if (!self(self, node.children[0], first) || !self(self, node.children[1], second)) return false;
			size = node.kind == Kind::Horizontal ? Size{first.width + divider + second.width,
				std::max(first.height, second.height)} : Size{std::max(first.width, second.width),
				first.height + divider + second.height};
			if (!finite(size.width) || !finite(size.height)) return false;
			minima.emplace(&node, size);
			return true;
		};
		Size min_root;
		if (!required(required, root, min_root) || bounds.width < min_root.width || bounds.height < min_root.height)
			return false;
		Geometry result;
		std::vector<std::size_t> path;
		auto place = [&](auto&& self, const Node& node, Rect rect) -> bool {
			if (node.kind == Kind::Tabs)
			{
				result.stacks.push_back({node.tabs.empty() ? "" : node.tabs.front(), rect});
				return true;
			}
			const Size first = minima.at(&node.children[0]), second = minima.at(&node.children[1]);
			const bool horizontal = node.kind == Kind::Horizontal;
			const float available = (horizontal ? rect.width : rect.height) - divider;
			const float first_min = horizontal ? first.width : first.height;
			const float second_min = horizontal ? second.width : second.height;
			if (available < first_min + second_min || available <= 0) return false;
			const float lower = first_min / available, upper = std::max(lower, 1 - second_min / available);
			const float first_length = std::clamp(node.fraction, lower, upper) * available;
			Rect a = rect, b = rect, bar = rect;
			if (horizontal)
			{
				a.width = first_length; bar.x += first_length; bar.width = divider;
				b.x += first_length + divider; b.width = available - first_length;
			}
			else
			{
				a.height = first_length; bar.y += first_length; bar.height = divider;
				b.y += first_length + divider; b.height = available - first_length;
			}
			result.splits.push_back({path, node.kind, bar, lower, upper});
			path.push_back(0);
			if (!self(self, node.children[0], a)) return false;
			path.back() = 1;
			if (!self(self, node.children[1], b)) return false;
			path.pop_back();
			return true;
		};
		if (!place(place, root, bounds)) return false;
		output = std::move(result);
		return true;
	}
}
