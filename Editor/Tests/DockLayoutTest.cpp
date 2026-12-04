#include "DockLayout.h"
#include <cstdlib>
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
	std::cout << "dock layout checks passed\n";
}
