#include "DockLayout.h"
#include <cstdlib>
#include <cmath>
#include <iostream>
#include <limits>

using bitforge::editor::DockLayout;
static void Check(bool value, const char* message)
{
	if (!value) { std::cerr << message << '\n'; std::exit(1); }
}
static const DockLayout::Node* Stack(const DockLayout::Node& node, std::string_view panel)
{
	for (const auto& tab : node.tabs) if (tab == panel) return &node;
	for (const auto& child : node.children) if (const auto* found = Stack(child, panel)) return found;
	return nullptr;
}
int main()
{
	using D = DockLayout::Drop;
	DockLayout layout;
	Check(!layout.Open("bad", "", static_cast<D>(99)) && layout.Empty(), "invalid drop rejected in empty workspace");
	Check(layout.Open("viewport", ""), "open initial viewport");
	Check(layout.Open("outliner", "viewport", D::Right), "split right");
	Check(layout.Open("details", "outliner", D::Bottom), "nested split");
	Check(layout.Open("content", "viewport", D::Bottom), "content split");
	Check(layout.Open("output", "content"), "add tab");
	Check(layout.Open("assets", "content"), "add third tab");
	DockLayout indexed_open;
	Check(indexed_open.Open("content", "") &&
		indexed_open.Open("output", "content", D::Center, 0), "open tab at a requested position");
	Check(Stack(indexed_open.Root(), "content")->tabs == std::vector<std::string>{"output", "content"},
		"indexed open restores saved tab order");
	Check(layout.Move("content", "output", D::Center, 2), "reorder first tab to end");
	Check(Stack(layout.Root(), "content")->tabs == std::vector<std::string>{"output", "assets", "content"}, "order after move to end");
	Check(layout.Move("content", "output", D::Center, 0), "reorder tab back to start");
	Check(Stack(layout.Root(), "content")->tabs == std::vector<std::string>{"content", "output", "assets"}, "order after move to start");
	Check(layout.Activate("content"), "activate tab");
	Check(layout.Move("output", "viewport", D::Center, 0), "move tab to viewport");
	Check(layout.Move("outliner", "content", D::Left), "move single panel and collapse empty split");
	Check(layout.Resize("content", .3f), "resize containing split");
	const auto saved = layout.Root();
	Check(!layout.Move("content", "missing", D::Left) && layout.Root() == saved, "invalid target is atomic");
	Check(!layout.Move("content", "content", D::Center) && layout.Root() == saved, "self drop rejected");
	Check(!layout.Open("content", "viewport") && layout.Root() == saved, "duplicate rejected");
	Check(!layout.Resize("content", std::numeric_limits<float>::quiet_NaN()) && layout.Root() == saved, "invalid split rejected");
	auto invalid = saved;
	invalid.children[0] = invalid.children[1];
	Check(!layout.Reset(invalid) && layout.Root() == saved, "duplicate panels rejected without mutation");
	invalid = saved;
	invalid.fraction = std::numeric_limits<float>::infinity();
	Check(!layout.Reset(invalid) && layout.Root() == saved, "invalid split tree rejected without mutation");
	Check(layout.Close("content") && !layout.Close("content"), "close panel once");
	Check(layout.Open("content", "viewport", D::Center), "reopen panel");
	for (const char* panel : {"viewport", "outliner", "details", "output", "content", "assets"})
		Check(layout.Close(panel), "close remaining panel");
	Check(layout.Empty() && layout.Open("viewport", ""), "empty workspace can reopen");

	DockLayout geometry_layout;
	Check(geometry_layout.Open("scene", "") && geometry_layout.Open("details", "scene", D::Right) &&
		geometry_layout.Open("content", "scene", D::Bottom), "create geometry fixture");
	DockLayout::Geometry geometry;
	const auto minimum = [](std::string_view panel) -> DockLayout::Size {
		return panel == "details" ? DockLayout::Size{200, 100} : DockLayout::Size{100, 100};
	};
	Check(geometry_layout.Measure({10, 20, 610, 410}, 10, minimum, geometry), "measure nested geometry");
	Check(geometry.stacks.size() == 3 && geometry.splits.size() == 2 && geometry.splits[0].path.empty() &&
		geometry.splits[1].path == std::vector<std::size_t>{0}, "split paths and stack count");
	Check(geometry.stacks[0].anchor == "scene" && geometry.stacks[0].bounds.x == 10 &&
		geometry.stacks[0].bounds.width == 300 && geometry.stacks[0].bounds.height == 200 &&
		geometry.stacks[1].bounds.y == 230 && geometry.stacks[2].bounds.x == 320,
		"nested rectangles and dividers are adjacent");
	Check(geometry_layout.ResizeAt({}, .99f) && geometry_layout.Measure({10,20,610,410}, 10, minimum, geometry) &&
		std::abs(geometry.stacks[2].bounds.width - 200) < .001f, "split clamps to panel minimum");
	const auto count_before = geometry.stacks.size();
	Check(!geometry_layout.Measure({0,0,299,100}, 10, minimum, geometry) && geometry.stacks.size() == count_before,
		"insufficient bounds preserve output");
	Check(!geometry_layout.ResizeAt({1}, .5f) && !geometry_layout.ResizeAt({3}, .5f) &&
		!geometry_layout.ResizeAt({}, std::numeric_limits<float>::infinity()), "invalid split paths and fractions rejected");
	Check(!geometry_layout.Measure({0,0,610,410}, -1, minimum, geometry), "negative divider rejected");
	const auto encoded = geometry_layout.Serialize();
	DockLayout restored;
	Check(DockLayout::Deserialize(encoded, restored) && restored.Root() == geometry_layout.Root(),
		"nested layout round trips with active tabs and split sizes");
	Check(restored.Serialize() == encoded, "layout serialization is canonical");
	const auto saved_root = restored.Root();
	Check(!DockLayout::Deserialize(encoded.substr(0, encoded.size() - 2), restored) && restored.Root() == saved_root,
		"truncated layout is rejected without changing output");
	Check(!DockLayout::Deserialize(encoded + "unexpected", restored) && restored.Root() == saved_root,
		"trailing layout data is rejected without changing output");
	DockLayout empty_layout, restored_empty;
	Check(DockLayout::Deserialize(empty_layout.Serialize(), restored_empty) && restored_empty.Empty(),
		"empty workspace layout round trips");
	std::cout << "dock layout checks passed\n";
}
