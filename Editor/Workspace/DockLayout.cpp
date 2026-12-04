#include "DockLayout.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace bitforge::editor
{
	namespace
	{
		using Node = DockLayout::Node;
		using Kind = DockLayout::Kind;
		using Drop = DockLayout::Drop;
		constexpr std::size_t max_depth = 64, max_panels = 4096, max_panel_id = 1024;
		constexpr std::size_t max_serialized_size = 1024 * 1024;

		bool Valid(const Node& node, std::set<std::string>& seen, std::size_t depth, bool root)
		{
			if (depth > max_depth) return false;
			if (node.kind == Kind::Tabs)
			{
				if (!node.children.empty() || (node.tabs.empty() && (!root || !node.active.empty()))) return false;
				bool active = node.tabs.empty();
				for (const auto& tab : node.tabs)
				{
					if (tab.empty() || tab.size() > max_panel_id || !seen.insert(tab).second || seen.size() > max_panels) return false;
					active |= tab == node.active;
				}
				return active;
			}
			if ((node.kind != Kind::Horizontal && node.kind != Kind::Vertical) || !node.tabs.empty() ||
				!node.active.empty() || node.children.size() != 2 || !std::isfinite(node.fraction) ||
				node.fraction <= 0 || node.fraction >= 1) return false;
			return Valid(node.children[0], seen, depth + 1, false) && Valid(node.children[1], seen, depth + 1, false);
		}

		void WriteString(std::string& output, std::string_view value)
		{
			output += std::to_string(value.size());
			output.push_back(':');
			output.append(value);
			output.push_back('\n');
		}

		void WriteNode(std::string& output, const Node& node)
		{
			if (node.kind == Kind::Tabs)
			{
				output += "T ";
				output += std::to_string(node.tabs.size());
				output.push_back('\n');
				WriteString(output, node.active);
				for (const auto& tab : node.tabs)
					WriteString(output, tab);
				return;
			}
			output.push_back(node.kind == Kind::Horizontal ? 'H' : 'V');
			output.push_back(' ');
			char fraction[64]{};
			const auto encoded = std::to_chars(fraction, fraction + sizeof(fraction), node.fraction,
				std::chars_format::general, std::numeric_limits<float>::max_digits10);
			if (encoded.ec == std::errc{})
				output.append(fraction, encoded.ptr);
			else
				output += "0.5"; // A validated finite float always has a standard representation.
			output.push_back('\n');
			WriteNode(output, node.children[0]);
			WriteNode(output, node.children[1]);
		}

		bool ReadLine(std::string_view text, std::size_t& position, std::string_view& line)
		{
			if (position >= text.size()) return false;
			const auto end = text.find('\n', position);
			if (end == std::string_view::npos || end - position > 128) return false;
			line = text.substr(position, end - position);
			position = end + 1;
			return true;
		}

		bool ReadString(std::string_view text, std::size_t& position, std::string& value)
		{
			const auto separator = text.find(':', position);
			if (separator == std::string_view::npos || separator - position > 10) return false;
			std::size_t length = 0;
			const auto parsed = std::from_chars(text.data() + position, text.data() + separator, length);
			if (parsed.ec != std::errc{} || parsed.ptr != text.data() + separator || length > max_panel_id)
				return false;
			position = separator + 1;
			if (length > text.size() - position || text.size() - position - length < 1 || text[position + length] != '\n')
				return false;
			value.assign(text.substr(position, length));
			position += length + 1;
			return true;
		}

		bool ReadNode(std::string_view text, std::size_t& position, Node& output,
			std::size_t depth, std::size_t& panel_count)
		{
			if (depth > max_depth) return false;
			std::string_view line;
			if (!ReadLine(text, position, line)) return false;
			if (line.starts_with("T "))
			{
				std::size_t count = 0;
				const auto first = line.data() + 2;
				const auto last = line.data() + line.size();
				const auto parsed = std::from_chars(first, last, count);
				if (parsed.ec != std::errc{} || parsed.ptr != last || count > max_panels - panel_count)
					return false;
				Node node;
				if (!ReadString(text, position, node.active)) return false;
				node.tabs.reserve(count);
				for (std::size_t index = 0; index < count; ++index)
				{
					std::string tab;
					if (!ReadString(text, position, tab)) return false;
					node.tabs.push_back(std::move(tab));
				}
				panel_count += count;
				output = std::move(node);
				return true;
			}
			if (line.size() < 3 || (line[0] != 'H' && line[0] != 'V') || line[1] != ' ')
				return false;
			double fraction = 0;
			const auto first = line.data() + 2;
			const auto last = line.data() + line.size();
			const auto parsed = std::from_chars(first, last, fraction, std::chars_format::general);
			if (parsed.ec != std::errc{} || parsed.ptr != last || !std::isfinite(fraction) ||
				fraction <= 0 || fraction >= 1)
				return false;
			Node node;
			node.kind = line[0] == 'H' ? Kind::Horizontal : Kind::Vertical;
			node.fraction = static_cast<float>(fraction);
			if (!std::isfinite(node.fraction) || node.fraction <= 0 || node.fraction >= 1)
				return false;
			node.children.resize(2);
			if (!ReadNode(text, position, node.children[0], depth + 1, panel_count) ||
				!ReadNode(text, position, node.children[1], depth + 1, panel_count))
				return false;
			output = std::move(node);
			return true;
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
	bool DockLayout::Open(std::string panel, std::string_view target, Drop drop, std::size_t index)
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
		else if (!Insert(candidate, std::move(panel), target, drop, index)) return false;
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
	std::string DockLayout::Serialize() const
	{
		std::string result = "BFDOCK 1\n";
		WriteNode(result, root);
		return result;
	}
	bool DockLayout::Deserialize(std::string_view text, DockLayout& output)
	{
		if (text.size() > max_serialized_size) return false;
		std::size_t position = 0, panel_count = 0;
		std::string_view header;
		Node candidate;
		if (!ReadLine(text, position, header) || header != "BFDOCK 1" ||
			!ReadNode(text, position, candidate, 0, panel_count) || position != text.size())
			return false;
		DockLayout layout;
		if (!layout.Reset(std::move(candidate))) return false;
		output = std::move(layout);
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
			if (available < first_min + second_min || available < 0) return false;
			const float lower = available > 0 ? first_min / available : 0;
			const float upper = available > 0 ? std::max(lower, 1 - second_min / available) : 1;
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
			result.splits.push_back({path, node.kind, rect, bar, lower, upper});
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
