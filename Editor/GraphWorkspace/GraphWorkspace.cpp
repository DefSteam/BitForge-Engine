#include "GraphWorkspace.h"

#include "GraphCanvas.h"
#include "DockLayout.h"
#include "../ActorScriptValues.h"
#include "ClassInheritance.h"
#include "Compiler.h"
#include "EngineBindingSignatures.h"
#include "GraphAssetRegistry.h"
#include "GraphDiff.h"
#include "GraphMerge.h"
#include "GraphSearch.h"
#include "NativeModule.h"
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
#include "DebugSession.h"
#include "ScriptWorld.h"
#endif
#include "wiBacklog.h"
#include "wiFont.h"
#include "wiGraphicsDevice.h"
#include "wiGUI.h"
#include "wiImage.h"
#include "wiHelper.h"
#include "wiInput.h"
#include "wiScene.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iterator>
#include <limits>
#include <map>
#include <ranges>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace bitforge::editor
{
	using namespace scripting;
	namespace
	{
		namespace fs = std::filesystem;
		bool IsWithin(const fs::path& path, const fs::path& root)
		{
			auto path_part = path.begin();
			auto root_part = root.begin();
			for (; root_part != root.end(); ++root_part, ++path_part)
				if (path_part == path.end() || *path_part != *root_part)
					return false;
			return true;
		}
		constexpr float rail = 254, toolbar = 50, footer = 36;
		constexpr std::size_t workspace_settings_limit = 1024 * 1024;
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
		constexpr float find_button_x = 1106;
		constexpr std::array debug_modes{DebugMode::Hybrid, DebugMode::Interpreted, DebugMode::NativeOnly};
#else
		constexpr float find_button_x = 938;
#endif
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
		constexpr float profile_button_x = find_button_x + 72;
		constexpr float toolbar_end = profile_button_x + 82;
#else
		constexpr float toolbar_end = find_button_x + 66;
#endif
		constexpr float search_height = 42;
		constexpr float sidebar_content_height = 648;
		constexpr std::size_t search_limit = 100;

		fs::path WorkspaceSettingsPath()
		{
#ifdef PLATFORM_LINUX
			if (const char* xdg = std::getenv("XDG_CONFIG_HOME"); xdg && *xdg && fs::path(xdg).is_absolute())
				return fs::path(xdg) / "Bitmark Systems" / "BitForge Editor" / "workspaces" / "graph.bfdock";
			if (const char* home = std::getenv("HOME"); home && *home)
				return fs::path(home) / ".config" / "Bitmark Systems" / "BitForge Editor" / "workspaces" / "graph.bfdock";
			return {};
#else
			const auto base = wi::helper::GetSaveDataPath();
			return base.empty() ? fs::path{} : fs::path(base) / "Bitmark Systems" / "BitForge Editor" / "workspaces" / "graph.bfdock";
#endif
		}

		bool ReadWorkspaceSettings(const fs::path& file, std::string& contents)
		{
			std::error_code error;
			const auto size = fs::file_size(file, error);
			if (error || size > workspace_settings_limit)
				return false;
			std::ifstream input(file, std::ios::binary);
			if (!input) return false;
			contents.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
			return !input.bad() && contents.size() == size;
		}

		bool WriteWorkspaceSettings(const fs::path& file, std::string_view contents)
		{
			std::error_code error;
			fs::create_directories(file.parent_path(), error);
			if (error) return false;
			fs::path temporary = file;
			temporary += ".tmp";
			{
				std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
				if (!output) return false;
				output.write(contents.data(), std::streamsize(contents.size()));
				output.flush();
				if (!output)
				{
					output.close();
					fs::remove(temporary, error);
					return false;
				}
			}
#ifdef _WIN32
			if (!MoveFileExW(temporary.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
			{
				fs::remove(temporary, error);
				return false;
			}
#else
			fs::rename(temporary, file, error);
			if (error)
			{
				fs::remove(temporary, error);
				return false;
			}
#endif
			return true;
		}

		constexpr std::array palette{
			"entry", "return", "branch", "local", "store", "add", "subtract",
			"multiply", "divide", "equal", "less", "native", "try_native", "property_get", "property_set", "member_get", "member_set",
			"convert to i32", "convert to u32", "convert to f32", "convert to f64", "convert to i64", "convert to u64",
			"try convert", "bit_and", "bit_or", "bit_xor", "bit_not", "shift_left", "shift_right",
			"not_equal", "less_equal", "greater", "greater_equal", "bool_and", "bool_or", "bool_xor", "bool_not",
			"remainder", "negate", "string_concat", "string_byte_length"
		};
	constexpr std::array scalar_types{"i32", "u32", "f32", "f64", "i64", "u64", "bool", "string", "object", "strong_object"};

		void Require(bool valid)
		{
			if (!valid)
				throw std::runtime_error("Native editor UI could not construct the graph workspace");
		}

		class NativeWorkspaceUI
		{
		public:
			using Handle = std::uint32_t;
			struct Slot { float x = 0, y = 0, width = 0, height = 0; };

			template<typename T>
			struct ValueResult
			{
				bool valid = false;
				T result{};
				explicit operator bool() const { return valid; }
				T value() const { return result; }
			};
			struct VoidResult
			{
				bool valid = false;
				explicit operator bool() const { return valid; }
			};

			static constexpr Handle root_handle = 1;
			static constexpr Handle controls_handle = 2;

			NativeWorkspaceUI() : entries(3) {}

			ValueResult<Handle> create_root(float, float) { return {true, root_handle}; }
			ValueResult<Handle> create_canvas(Handle) { return {true, controls_handle}; }

			ValueResult<Handle> create_button(Handle, std::string_view text, std::function<void()> callback)
			{
				auto widget = std::make_unique<wi::gui::Button>();
				widget->Create(std::string(text));
				widget->SetColor(wi::Color(39, 51, 70, 245), wi::gui::IDLE);
				widget->SetColor(wi::Color(50, 72, 101, 255), wi::gui::FOCUS);
				widget->SetColor(wi::Color(74, 124, 193, 255), wi::gui::ACTIVE);
				widget->font.params.color = wi::Color(218, 230, 243, 255);
				widget->OnClick([callback = std::move(callback)](const wi::gui::EventArgs&) {
					if (callback) callback();
				});
				return Add(std::move(widget));
			}

			ValueResult<Handle> create_text_box(Handle, std::string_view text)
			{
				auto widget = std::make_unique<wi::gui::Label>();
				widget->Create(std::string(text));
				widget->font.params.color = wi::Color(186, 204, 224, 255);
				return Add(std::move(widget));
			}

			ValueResult<Handle> create_editable_text(Handle, std::string_view text,
				std::string_view description = {})
			{
				auto widget = std::make_unique<wi::gui::TextInputField>();
				widget->Create(std::string(text));
				widget->SetValue(std::string(text));
				if (!description.empty())
					widget->SetTooltip(std::string(description));
				widget->SetColor(wi::Color(18, 23, 32, 255), wi::gui::IDLE);
				widget->SetColor(wi::Color(29, 41, 59, 255), wi::gui::WIDGET_ID_TEXTINPUTFIELD_FOCUS);
				widget->SetColor(wi::Color(95, 161, 255, 255), wi::gui::WIDGET_ID_TEXTINPUTFIELD_ACTIVE);
				widget->font.params.color = wi::Color(224, 234, 246, 255);
				return Add(std::move(widget));
			}

			ValueResult<Handle> create_dropdown(Handle, std::vector<std::string> options,
				std::size_t selected = 0, std::function<void()> callback = {})
			{
				auto widget = std::make_unique<wi::gui::ComboBox>();
				widget->Create("Select");
				widget->SetMaxVisibleItemCount(8);
				widget->SetColor(wi::Color(39, 51, 70, 245), wi::gui::IDLE);
				widget->SetColor(wi::Color(50, 72, 101, 255), wi::gui::FOCUS);
				widget->SetColor(wi::Color(74, 124, 193, 255), wi::gui::ACTIVE);
				widget->font.params.color = wi::Color(218, 230, 243, 255);
				for (const auto& option : options)
					widget->AddItem(option);
				if (!options.empty())
					widget->SetSelectedWithoutCallback(int(std::min(selected, options.size() - 1)));
				widget->OnSelect([callback = std::move(callback)](const wi::gui::EventArgs&) {
					if (callback) callback();
				});
				return Add(std::move(widget));
			}

			ValueResult<Handle> create_tree_list(Handle, std::function<void(const wi::gui::EventArgs&)> on_select)
			{
				auto widget = std::make_unique<wi::gui::TreeList>();
				widget->Create("Scene hierarchy");
				widget->font.params.color = wi::Color(218, 230, 243, 255);
				widget->SetColor(wi::Color(39, 51, 70, 245), wi::gui::IDLE);
				widget->SetColor(wi::Color(50, 72, 101, 255), wi::gui::FOCUS);
				widget->SetColor(wi::Color(74, 124, 193, 255), wi::gui::ACTIVE);
				widget->OnSelect(std::move(on_select));
				return Add(std::move(widget));
			}

			VoidResult set_text(Handle handle, std::string_view text)
			{
				auto* target = Get(handle);
				if (!target) return {};
				if (auto* input = dynamic_cast<wi::gui::TextInputField*>(target))
					input->SetValue(std::string(text));
				else
					target->SetText(std::string(text));
				return {true};
			}

			VoidResult set_options(Handle handle, std::vector<std::string> options, std::size_t selected = 0)
			{
				auto* combo = GetAs<wi::gui::ComboBox>(handle);
				if (!combo) return {};
				if (options.empty()) options.emplace_back("(none)");
				combo->ClearItems();
				for (const auto& option : options) combo->AddItem(option);
				combo->SetSelectedWithoutCallback(int(std::min(selected, options.size() - 1)));
				return {true};
			}

			ValueResult<std::size_t> selected_index(Handle handle) const
			{
				const auto* combo = GetAs<wi::gui::ComboBox>(handle);
				if (!combo || combo->GetSelected() < 0) return {};
				return {true, std::size_t(combo->GetSelected())};
			}

			ValueResult<std::string> text(Handle handle) const
			{
				const auto* target = Get(handle);
				if (!target) return {};
				if (const auto* input = dynamic_cast<const wi::gui::TextInputField*>(target))
					return {true, const_cast<wi::gui::TextInputField*>(input)->GetCurrentInputValue()};
				if (const auto* combo = dynamic_cast<const wi::gui::ComboBox*>(target))
					return {true, combo->GetSelected() < 0 ? std::string{} : combo->GetItemText(combo->GetSelected())};
				return {true, target->GetText()};
			}

			VoidResult set_visible(Handle handle, bool visible)
			{
				auto* target = Get(handle);
				if (!target) return {};
				target->SetVisible(visible);
				return {true};
			}
			VoidResult set_enabled(Handle handle, bool enabled)
			{
				auto* target = Get(handle);
				if (!target) return {};
				target->SetEnabled(enabled);
				return {true};
			}
			VoidResult set_slot(Handle handle, Slot slot)
			{
				auto* target = Get(handle);
				if (!target) return {};
				target->SetPos(XMFLOAT2(slot.x, slot.y));
				target->SetSize(XMFLOAT2(slot.width, slot.height));
				return {true};
			}
			VoidResult focus(Handle handle)
			{
				auto* target = Get(handle);
				if (!target) return {};
				if (auto* input = dynamic_cast<wi::gui::TextInputField*>(target))
					input->SetAsActive(true);
				else
					target->Activate();
				return {true};
			}
			ValueResult<bool> is_focused(Handle handle) const
			{
				const auto* target = Get(handle);
				return target ? ValueResult<bool>{true, target->GetState() == wi::gui::ACTIVE} : ValueResult<bool>{};
			}
			VoidResult set_tree_items(Handle handle, const std::vector<wi::gui::TreeList::Item>& items)
			{
				auto* tree = GetAs<wi::gui::TreeList>(handle);
				if (!tree) return {};
				tree->ClearItems();
				for (const auto& item : items) tree->AddItem(item);
				return {true};
			}
			VoidResult set_tree_item_selected(Handle handle, int index, bool selected)
			{
				auto* tree = GetAs<wi::gui::TreeList>(handle);
				if (!tree || index < 0 || index >= tree->GetItemCount()) return {};
				tree->SetItemSelected(index, selected);
				return {true};
			}
			VoidResult destroy(Handle handle)
			{
				if (auto* target = Get(handle))
				{
					gui.RemoveWidget(target);
					entries[handle].widget.reset();
				}
				return {true};
			}
			VoidResult resize(Handle, float, float) { return {true}; }
			VoidResult set_scale_factor(float) { return {true}; }
			VoidResult flush() { return {true}; }

			void Update(const wi::Canvas& canvas, float dt)
			{
				for (auto& entry : entries)
				{
					auto* input = dynamic_cast<wi::gui::TextInputField*>(entry.widget.get());
					entry.was_active = input && input->GetState() == wi::gui::ACTIVE;
					if (entry.was_active)
						entry.text_before_blur = input->GetCurrentInputValue();
				}
				gui.Update(canvas, dt);
				const bool cancelled = wi::input::Press(wi::input::KEYBOARD_BUTTON_ESCAPE);
				for (auto& entry : entries)
				{
					if (entry.was_active)
					{
						if (auto* input = dynamic_cast<wi::gui::TextInputField*>(entry.widget.get());
							input && input->GetState() != wi::gui::ACTIVE && !cancelled)
							input->SetValue(entry.text_before_blur);
					}
					entry.was_active = false;
				}
			}
			void Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const { gui.Render(canvas, cmd); }
			bool HasFocus() const { return gui.HasFocus(); }
			bool IsTyping() const { return gui.IsTyping(); }

		private:
			struct Entry
			{
				std::unique_ptr<wi::gui::Widget> widget;
				std::string text_before_blur;
				bool was_active = false;
			};
			std::vector<Entry> entries;
			Handle next_handle = 3;
			wi::gui::GUI gui;

			template<typename T>
			ValueResult<Handle> Add(std::unique_ptr<T> widget)
			{
				const auto handle = next_handle++;
				if (entries.size() <= handle) entries.resize(handle + 1);
				auto* raw = widget.get();
				entries[handle].widget = std::move(widget);
				gui.AddWidget(raw);
				return {true, handle};
			}
			wi::gui::Widget* Get(Handle handle)
			{
				return handle >= 3 && handle < entries.size() ? entries[handle].widget.get() : nullptr;
			}
			const wi::gui::Widget* Get(Handle handle) const
			{
				return handle >= 3 && handle < entries.size() ? entries[handle].widget.get() : nullptr;
			}
			template<typename T>
			T* GetAs(Handle handle)
			{
				return dynamic_cast<T*>(Get(handle));
			}
			template<typename T>
			const T* GetAs(Handle handle) const
			{
				return dynamic_cast<const T*>(Get(handle));
			}
		};

		NativeWorkspaceUI::Slot Position(float x, float y, float width, float height)
		{
			return {x, y, width, height};
		}

		bool IsOutput(PinKind kind)
		{
			return kind == PinKind::DataOut || kind == PinKind::ExecOut;
		}

	}

	struct GraphWorkspace::State
	{
		enum class RailPanel : std::uint8_t { Scene, Project, Graph, Details, Play };
		enum class Action { None, Open, New, OpenAsset, Save, Undo, Redo, AddGraph, AddFunction, AddMacro, DeleteGraph, AddNode, DeleteNode,
			ApplyDefault, ApplyVariable, Compile, Attach, SelectSceneEntity, Play, Preview, Stop, Close,
			ResetLayout, ClosePanel, OpenPanel,
			ShowSearch, SearchText, SearchGraph, SearchMember, OpenSearchHit, ToggleProfile, ApplyCondition, CloseCondition,
			AddWatch, RemoveWatch, CloseWatches, InspectActor, InspectObject, GoToChange, CloseDiff,
			PreviewMerge, GoToConflict, UseOurs, UseTheirs, DropConnection, ApplyMerge, CloseMerge,
			ApplyRenames, CancelRenames, GoToDefaultDraft, RemoveDefaultDraft, ApplyDefaults, CancelDefaults,
			ToggleFunctions, CloseFunctions, AddParameter, AddCall, AddTryCall, RefreshMacroCall, SetMacroPinType };
		NativeWorkspaceUI ui;
		NativeWorkspaceUI::Handle root, controls, path_field, asset_list, graph_list, node_list, default_field, window_menu,
			status_label, inspector, role_list, play_stats, member_list, member_spec, search_field, search_list, scalar_type_list,
			native_member_list;
		std::array<NativeWorkspaceUI::Handle, 5> rail_tabs{};
		std::array<std::vector<NativeWorkspaceUI::Handle>, 5> rail_contents;
		static constexpr std::array<std::string_view, 5> panel_ids{"scene", "project", "graph", "details", "play"};
		DockLayout rail_layout;
		DockLayout::Geometry rail_geometry;
		RailPanel rail_panel = RailPanel::Project;
		std::size_t window_menu_panel = 0;
		fs::path workspace_settings_file;
		NativeWorkspaceUI::Handle hierarchy_search, hierarchy_list;
		std::vector<wi::ecs::Entity> hierarchy_entities;
		std::vector<std::string> hierarchy_names;
		std::vector<int> hierarchy_depths;
		std::vector<bool> hierarchy_selection;
		std::vector<std::size_t> hierarchy_visible_indices;
		std::string hierarchy_filter;
		wi::scene::Scene* hierarchy_scene = nullptr;
		float hierarchy_refresh_time = 0;
		wi::ecs::Entity selected_hierarchy_entity = wi::ecs::INVALID_ENTITY;
		std::array<NativeWorkspaceUI::Handle, 6> search_controls;
		NativeWorkspaceUI::Handle parameter_spec, call_target_list, macro_pin_type_field;
		std::array<NativeWorkspaceUI::Handle, 7> function_controls;
		std::array<NativeWorkspaceUI::Handle, 2> macro_pin_type_controls;
		std::vector<FunctionId> call_targets;
		bool functions_open = false;
		bool macro_pin_type_open = false;
		std::vector<GraphHit> search_hits;
		bool search_open = false;
		NativeWorkspaceUI::Handle diff_list;
		std::array<NativeWorkspaceUI::Handle,3> diff_controls;
		std::vector<GraphChange> changes;
		const GraphRevision* diff_revision = nullptr;
		const GraphRevision* diff_saved = nullptr;
		Id diff_graph = 0;
		bool diff_open = false;
		NativeWorkspaceUI::Handle merge_base, merge_incoming, merge_list;
		std::array<NativeWorkspaceUI::Handle,6> merge_inputs;
		std::array<NativeWorkspaceUI::Handle,6> merge_actions;
		struct StagedMerge
		{
			std::shared_ptr<const GraphRevision> working;
			GraphRevision base;
			GraphRevision incoming;
			std::string base_path, incoming_path;
			struct Choice
			{
				GraphMergeConflict conflict;
				GraphMergePreference preference = GraphMergePreference::None;
			};
			std::vector<Choice> choices;
			std::vector<GraphMergeConflict> structural;
			std::optional<GraphRevision> candidate;
		};
		std::optional<StagedMerge> staged_merge;
		bool merge_open = false;
		NativeWorkspaceUI::Handle rename_field, rename_title;
		std::array<NativeWorkspaceUI::Handle,4> rename_controls;
		std::map<Id,std::string> rename_drafts;
		std::string rename_shown;
		Id rename_graph = 0;
		bool rename_open = false;
		NativeWorkspaceUI::Handle default_button, default_batch_list;
		std::array<NativeWorkspaceUI::Handle,5> default_batch_controls;
		std::map<GraphPinAddress,std::string> default_drafts;
		bool default_batch_open = false;
		struct Control
		{
			NativeWorkspaceUI::Handle widget;
			float x,y,w,h;
			bool side = false;
			bool bottom = false;
		};
		std::vector<Control> layout;
		GraphCanvas canvas;
		std::optional<GraphDocument> document;
		fs::path project_file;
		GraphAssetRegistry project_assets;
		std::vector<std::pair<std::string, std::string>> declared_pin_options;
		struct StructNodeOption
		{
			ValueType type;
			std::vector<StructField> pins;
			enum class Kind { Make, Read, Replace } kind;
		};
		std::vector<StructNodeOption> struct_node_options;
		std::vector<Id> assets_in_ui, graphs_in_ui, members_in_ui;
		struct NativeMemberOption
		{
			enum class Kind { Function, Property } kind = Kind::Function;
			wi::gameplay::TypeId type = 0;
			wi::gameplay::MemberId member = 0;
		};
		std::vector<NativeMemberOption> native_member_options;
		std::map<Id,std::string> debug_instance_values;
		Id selected_member = 0;
		Id graph = 0;
		GraphCanvas::Hit selected;
		Id wire = 0;
		Action action = Action::None;
		bool active = false;
		bool built = false;
		bool was_left = false;
		bool was_pan = false;
		bool canvas_click = false;
		bool resizing_rail = false;
		float rail_width = rail, rail_width_before_resize = rail;
		std::optional<DockLayout::SplitBounds> resizing_split;
		DockLayout layout_before_split_resize;
		std::optional<std::size_t> dragging_tab;
		GraphCanvas::Point tab_drag_start{};
		bool tab_moved = false, tab_cancelled = false;
		DockLayout::Rect tab_drop_preview{};
		std::optional<DockLayout> tab_proposal;
		bool preview = false;
		float layout_x = -1, layout_y = -1, layout_width = 0, layout_height = 0, layout_dpi = 0, top_height = toolbar;
		float origin_x = 0, origin_y = 0;
		GraphCanvas::Point pointer, last;
		std::string status = "Open a .bf or .bfproj file";
		std::string unbuilt_path;
		wi::gameplay::TypeRegistry registry;
		std::unique_ptr<wi::scene::Scene> play_scene;
		std::optional<std::uint64_t> compiled_source;
		std::string play_indicator;
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
		NativeWorkspaceUI::Handle debug_mode_list, profile_button;
		bool profile_requested = false;
		using BreakpointKey = std::pair<FunctionId,Id>;
		struct BreakpointSetting
		{
			std::optional<DebugCondition> condition;
			std::string expression;
		};
		std::map<BreakpointKey,BreakpointSetting> breakpoints;
		NativeWorkspaceUI::Handle condition_title, condition_field;
		std::array<NativeWorkspaceUI::Handle,4> condition_controls;
		std::optional<BreakpointKey> editing_breakpoint;
		NativeWorkspaceUI::Handle watch_field, watch_list;
		std::array<NativeWorkspaceUI::Handle,7> watch_controls;
		std::vector<DebugWatch> watches;
		bool watches_open = false;
		bool breakpoint_marks_dirty = true;
		FunctionId breakpoint_mark_graph;
		DebugResume resume_action = DebugResume::Wait;
		using ExecutionClock = std::chrono::steady_clock;
		struct RecentNode
		{
			ExecutionClock::time_point expires;
			bool bytecode, native;
		};
		FunctionId visible_execution;
		std::map<Id,RecentNode> recent_nodes;
		std::vector<DebugExecutedNode> completed_nodes;
		std::vector<GraphCanvas::ExecutionMark> execution_marks;
		DebugMode debug_mode = DebugMode::Hybrid;
		std::unique_ptr<DebugSession> debug;
		std::unique_ptr<ScriptWorld> world;
#endif

		State()
		{
			Require(wi::gameplay::RegisterExampleActorType(registry) &&
				RegisterAllProjectNativeModules(registry) && registry.Freeze());
		}

		void Status(std::string message)
		{
			status = std::move(message);
			wi::backlog::post("[BitForge Scripting] " + status);
			if (built)
				(void)ui.set_text(status_label,status);
		}

		NativeWorkspaceUI::Handle Place(NativeWorkspaceUI::ValueResult<NativeWorkspaceUI::Handle> widget,
			float x,float y,float w,float h,bool side = false,bool bottom = false)
		{
			Require(bool(widget));
			return Place(widget.value(),x,y,w,h,side,bottom);
		}

		NativeWorkspaceUI::Handle Place(NativeWorkspaceUI::Handle handle,
			float x,float y,float w,float h,bool side = false,bool bottom = false)
		{
			layout.push_back({handle,x,y,w,h,side,bottom});
			return handle;
		}

		NativeWorkspaceUI::Handle Button(const char* text, Action cmd, float x,float y,float w,bool side = false)
		{
			return Place(ui.create_button(controls,text,[this,cmd] { action = cmd; }),x,y,w,32,side);
		}

		const DockLayout::Node* RailStack(std::string_view panel) const
		{
			auto find = [&](auto&& self, const DockLayout::Node& node) -> const DockLayout::Node* {
				if (node.kind == DockLayout::Kind::Tabs)
					return std::find(node.tabs.begin(), node.tabs.end(), panel) != node.tabs.end() ? &node : nullptr;
				for (const auto& child : node.children)
					if (const auto* found = self(self, child)) return found;
				return nullptr;
			};
			return find(find, rail_layout.Root());
		}

		static DockLayout::Size RailMinimum(std::string_view panel)
		{
			if (panel == "details") return {150,426};
			if (panel == "graph") return {150,200};
			if (panel == "project") return {150,120};
			return {150,150};
		}

		void SyncRailVisibility()
		{
			for (std::size_t group = 0; group < rail_contents.size(); ++group)
			{
				const auto* stack = RailStack(panel_ids[group]);
				const bool panel_open = stack != nullptr;
				const bool visible = panel_open && stack->active == panel_ids[group];
				(void)ui.set_visible(rail_tabs[group], panel_open);
				for (const auto widget : rail_contents[group])
					(void)ui.set_visible(widget, visible);
				(void)ui.set_text(rail_tabs[group], visible ?
					std::array<std::string_view, 5>{"Scene ·", "Project ·", "Graph ·", "Details ·", "Play ·"}[group] :
					std::array<std::string_view, 5>{"Scene", "Project", "Graph", "Details", "Play"}[group]);
			}
		}

		static bool IsKnownPanel(std::string_view panel)
		{
			return std::find(panel_ids.begin(), panel_ids.end(), panel) != panel_ids.end();
		}

		static bool PruneUnknownPanels(DockLayout::Node& node)
		{
			if (node.kind == DockLayout::Kind::Tabs)
			{
				std::erase_if(node.tabs, [](const auto& panel) { return !IsKnownPanel(panel); });
				if (node.tabs.empty())
				{
					node.active.clear();
					return false;
				}
				if (std::find(node.tabs.begin(), node.tabs.end(), node.active) == node.tabs.end())
					node.active = node.tabs.front();
				return true;
			}
			const bool first = PruneUnknownPanels(node.children[0]);
			const bool second = PruneUnknownPanels(node.children[1]);
			if (!first && !second)
			{
				node = {};
				return false;
			}
			if (!first)
				node = std::move(node.children[1]);
			else if (!second)
				node = std::move(node.children[0]);
			return true;
		}

		static std::size_t KnownPanelCount(const DockLayout::Node& node)
		{
			if (node.kind == DockLayout::Kind::Tabs)
				return std::size_t(std::count_if(node.tabs.begin(), node.tabs.end(),
					[](const auto& panel) { return IsKnownPanel(panel); }));
			return KnownPanelCount(node.children[0]) + KnownPanelCount(node.children[1]);
		}

		static std::size_t PanelCount(const DockLayout::Node& node)
		{
			if (node.kind == DockLayout::Kind::Tabs) return node.tabs.size();
			return PanelCount(node.children[0]) + PanelCount(node.children[1]);
		}

		static std::string FirstPanel(const DockLayout::Node& node)
		{
			if (node.kind == DockLayout::Kind::Tabs)
				return node.tabs.empty() ? std::string{} : node.tabs.front();
			if (auto panel = FirstPanel(node.children[0]); !panel.empty()) return panel;
			return FirstPanel(node.children[1]);
		}

		static std::string FirstActivePanel(const DockLayout::Node& node)
		{
			if (node.kind == DockLayout::Kind::Tabs) return node.active;
			if (auto panel = FirstActivePanel(node.children[0]); !panel.empty()) return panel;
			return FirstActivePanel(node.children[1]);
		}

		void SetDefaultDockLayout()
		{
			DockLayout::Node initial;
			initial.tabs = {"scene", "project", "graph", "details", "play"};
			initial.active = "project";
			Require(rail_layout.Reset(std::move(initial)));
			rail_width = rail;
			rail_panel = RailPanel::Project;
			layout_width = -1;
		}

		void LoadWorkspaceLayout()
		{
			workspace_settings_file = WorkspaceSettingsPath();
			if (workspace_settings_file.empty()) return;
			std::error_code error;
			if (!fs::exists(workspace_settings_file, error) || error) return;
			std::string contents;
			constexpr std::string_view header = "BITFORGE_GRAPH_WORKSPACE 1\n";
			if (!ReadWorkspaceSettings(workspace_settings_file, contents) || !contents.starts_with(header))
			{
				status = "Saved workspace layout is invalid · default layout restored";
				wi::backlog::post("[BitForge Editor] " + status);
				return;
			}
			const auto width_end = contents.find('\n', header.size());
			if (width_end == std::string::npos || width_end - header.size() > 32)
			{
				status = "Saved workspace layout is invalid · default layout restored";
				wi::backlog::post("[BitForge Editor] " + status);
				return;
			}
			double saved_width = 0;
			const auto first = contents.data() + header.size();
			const auto last = contents.data() + width_end;
			const auto parsed = std::from_chars(first, last, saved_width, std::chars_format::general);
			DockLayout saved_layout;
			if (parsed.ec != std::errc{} || parsed.ptr != last || !std::isfinite(saved_width) ||
				saved_width < 80 || saved_width > 4096 ||
				!DockLayout::Deserialize(std::string_view(contents).substr(width_end + 1), saved_layout))
			{
				status = "Saved workspace layout is invalid · default layout restored";
				wi::backlog::post("[BitForge Editor] " + status);
				return;
			}
			auto saved_root = saved_layout.Root();
			const auto panel_count = PanelCount(saved_root);
			if (PruneUnknownPanels(saved_root) || panel_count == 0)
			{
				DockLayout compatible;
				if (compatible.Reset(std::move(saved_root)))
				{
					rail_layout = std::move(compatible);
					rail_width = float(saved_width);
					if (panel_count != KnownPanelCount(rail_layout.Root()))
						status = "Unknown panels were removed from the saved workspace layout";
					else
						status = "Workspace layout restored";
					wi::backlog::post("[BitForge Editor] " + status);
					const auto active = FirstActivePanel(rail_layout.Root());
					for (std::size_t index = 0; index < panel_ids.size(); ++index)
						if (active == panel_ids[index])
							rail_panel = static_cast<RailPanel>(index);
				}
				else
				{
					status = "Saved workspace layout is invalid · default layout restored";
					wi::backlog::post("[BitForge Editor] " + status);
				}
			}
			else
			{
				status = "Saved workspace layout has no supported panels · default layout restored";
				wi::backlog::post("[BitForge Editor] " + status);
			}
		}

		void SaveWorkspaceLayout()
		{
			if (workspace_settings_file.empty()) return;
			try
			{
				char width_text[64]{};
				const auto encoded = std::to_chars(width_text, width_text + sizeof(width_text), rail_width,
					std::chars_format::general, std::numeric_limits<float>::max_digits10);
				if (encoded.ec != std::errc{})
				{
					Status("Could not save workspace layout");
					return;
				}
				std::string contents = "BITFORGE_GRAPH_WORKSPACE 1\n";
				contents.append(width_text, encoded.ptr);
				contents.push_back('\n');
				contents += rail_layout.Serialize();
				if (contents.size() > workspace_settings_limit || !WriteWorkspaceSettings(workspace_settings_file, contents))
					Status("Could not save workspace layout");
			}
			catch (...)
			{
				Status("Could not save workspace layout");
			}
		}

		void ResetWorkspaceLayout()
		{
			SetDefaultDockLayout();
			if (built) SyncRailVisibility();
			SaveWorkspaceLayout();
			Status("Workspace layout reset to default");
		}

		void OpenRailPanel(std::size_t index)
		{
			if (index >= panel_ids.size()) return;
			const auto panel = panel_ids[index];
			bool changed = false;
			if (rail_layout.Activate(panel))
				changed = true;
			else
			{
				const auto target = FirstPanel(rail_layout.Root());
				changed = rail_layout.Open(std::string(panel), target);
			}
			if (!changed) return;
			rail_panel = static_cast<RailPanel>(index);
			SyncRailVisibility();
			layout_width = -1;
			SaveWorkspaceLayout();
			Status(std::string(panel_ids[index]) + " panel opened");
		}

		void CloseActiveRailPanel()
		{
			const auto panel = panel_ids[static_cast<std::size_t>(rail_panel)];
			if (!rail_layout.Close(panel))
			{
				Status("No active panel to close");
				return;
			}
			SyncRailVisibility();
			const auto next = FirstPanel(rail_layout.Root());
			for (std::size_t index = 0; index < panel_ids.size(); ++index)
				if (next == panel_ids[index]) rail_panel = static_cast<RailPanel>(index);
			layout_width = -1;
			SaveWorkspaceLayout();
			Status(std::string(panel) + " panel closed");
		}

		void SelectRailPanel(RailPanel panel)
		{
			if (!built)
			{
				rail_panel = panel;
				return;
			}
			if (!rail_layout.Activate(panel_ids[static_cast<std::size_t>(panel)]))
				return;
			rail_panel = panel;
			SyncRailVisibility();
			layout_width = -1;
			SaveWorkspaceLayout();
			if (built)
				Status(std::string(std::array<std::string_view, 5>{"Scene", "Project", "Graph", "Details", "Play"}[
					static_cast<std::size_t>(panel)]) + " panel selected");
		}

		void Build()
		{
			SetDefaultDockLayout();
			LoadWorkspaceLayout();
			auto r = ui.create_root(960,600);
			Require(bool(r));
			root = r.value();
			controls = ui.create_canvas(root).value();
			const std::array<std::string_view, 5> panel_names{"Scene", "Project", "Graph", "Details", "Play"};
			for (std::size_t index = 0; index < rail_tabs.size(); ++index)
			{
				auto tab = ui.create_button(controls, panel_names[index], [this, index] {
					SelectRailPanel(static_cast<RailPanel>(index));
				});
				Require(bool(tab));
				rail_tabs[index] = tab.value();
			}
			rail_contents[static_cast<std::size_t>(RailPanel::Scene)].push_back(
				Place(ui.create_text_box(controls,"Search"),10,10,46,30,true));
			hierarchy_search = Place(ui.create_editable_text(controls,"","Filter scene entities by name"),
				58,10,rail-68,30,true);
			auto hierarchy = ui.create_tree_list(controls, [this](const wi::gui::EventArgs& args) {
				if (args.userdata != 0)
				{
					selected_hierarchy_entity = wi::ecs::Entity(args.userdata);
					action = Action::SelectSceneEntity;
				}
			});
			Require(bool(hierarchy));
			hierarchy_list = hierarchy.value();
			Place(hierarchy_list,10,48,rail-20,560,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Scene)].push_back(hierarchy_search);
			rail_contents[static_cast<std::size_t>(RailPanel::Scene)].push_back(hierarchy_list);
			path_field = Place(ui.create_editable_text(controls,unbuilt_path),12,9,292,32);
			Button("Open",Action::Open,312,9,63);
			Button("New actor",Action::New,381,9,92);
			Button("Save",Action::Save,479,9,60);
			Button("Compile",Action::Compile,545,9,82);
			Button("Play",Action::Play,633,9,55);
			Button("Stop",Action::Stop,694,9,55);
			Button("Close",Action::Close,755,9,65);
			window_menu = Place(ui.create_dropdown(controls,
				{"Window", "Scene / Graph", "Reset layout", "Close active", "Show Scene", "Show Project",
					"Show Graph", "Show Details", "Show Play"}, 0, [this] {
					auto selected = ui.selected_index(window_menu);
					if (!selected) return;
					switch (selected.value())
					{
					case 1: action = Action::Preview; break;
					case 2: action = Action::ResetLayout; break;
					case 3: action = Action::ClosePanel; break;
					case 4: case 5: case 6: case 7: case 8:
						window_menu_panel = selected.value() - 4;
						action = Action::OpenPanel;
						break;
					default: break;
					}
				}),832,9,100,32);
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			debug_mode_list = Place(ui.create_dropdown(controls,
				{"Debug: Hybrid", "Debug: Interpreted only", "Debug: Native only"}, 0,
				[this] { SelectDebugMode(); }),938,9,162,32);
#endif
			Button("Find",Action::ShowSearch,find_button_x,9,66);
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			profile_button = Place(ui.create_button(controls,"Profile",[this] { action = Action::ToggleProfile; }),
				profile_button_x,9,82,32);
#endif
			const auto row_button = [&](const char* text, Action command)
			{
				return ui.create_button(controls,text,[this,command] { action = command; }).value();
			};
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			condition_title = ui.create_text_box(controls,"Breakpoint").value();
			condition_field = ui.create_editable_text(controls,"").value();
			condition_controls = {condition_title,condition_field,
				row_button("Apply condition",Action::ApplyCondition),row_button("Close",Action::CloseCondition)};
			for (const auto control : condition_controls)
				(void)ui.set_visible(control,false);
			watch_field = ui.create_editable_text(controls,"").value();
			watch_list = ui.create_dropdown(controls,{"No watches"}).value();
			watch_controls = {watch_field,row_button("Add watch",Action::AddWatch),
				row_button("Inspect actor",Action::InspectActor),row_button("Inspect object",Action::InspectObject),watch_list,
				row_button("Remove",Action::RemoveWatch),row_button("Close",Action::CloseWatches)};
			for (const auto control : watch_controls)
				(void)ui.set_visible(control,false);
#endif
			search_field = ui.create_editable_text(controls,"").value();
			search_list = ui.create_dropdown(controls,{"Search results"}).value();
			search_controls = {search_field, row_button("Search",Action::SearchText),
				row_button("Graph refs",Action::SearchGraph), row_button("Member refs",Action::SearchMember),
				search_list, row_button("Go",Action::OpenSearchHit)};
			for (const auto control : search_controls)
				(void)ui.set_visible(control,false);
			diff_list = ui.create_dropdown(controls,{"Graph changes"}).value();
			diff_controls = {diff_list,row_button("Go to change",Action::GoToChange),row_button("Close",Action::CloseDiff)};
			for (const auto control : diff_controls)
				(void)ui.set_visible(control,false);
			merge_base = ui.create_editable_text(controls,"").value();
			merge_incoming = ui.create_editable_text(controls,"").value();
			merge_list = ui.create_dropdown(controls,{"Preview a merge"}).value();
			merge_inputs = {ui.create_text_box(controls,"Base .bf").value(),merge_base,
				ui.create_text_box(controls,"Incoming .bf").value(),merge_incoming,
				row_button("Preview merge",Action::PreviewMerge),row_button("Close",Action::CloseMerge)};
			merge_actions = {merge_list,row_button("Go to conflict",Action::GoToConflict),
				row_button("Use ours",Action::UseOurs),row_button("Use incoming",Action::UseTheirs),
				row_button("Drop / restore wire",Action::DropConnection),
				row_button("Apply merge",Action::ApplyMerge)};
			for (const auto control : merge_inputs)
				(void)ui.set_visible(control,false);
			for (const auto control : merge_actions)
				(void)ui.set_visible(control,false);
			rename_field = ui.create_editable_text(controls,"").value();
			rename_title = ui.create_text_box(controls,"Rename graph").value();
			rename_controls = {rename_title,rename_field,row_button("Apply renames",Action::ApplyRenames),
				row_button("Cancel",Action::CancelRenames)};
			for (const auto control : rename_controls)
				(void)ui.set_visible(control,false);
			default_batch_list = ui.create_dropdown(controls,{"No staged defaults"}).value();
			default_batch_controls = {default_batch_list,row_button("Go to pin",Action::GoToDefaultDraft),
				row_button("Remove",Action::RemoveDefaultDraft),row_button("Apply batch",Action::ApplyDefaults),
				row_button("Cancel",Action::CancelDefaults)};
			for (const auto control : default_batch_controls)
				(void)ui.set_visible(control,false);
			parameter_spec = ui.create_editable_text(controls,"value:i32").value();
			call_target_list = ui.create_dropdown(controls,{"Call target"}).value();
			function_controls = {parameter_spec,row_button("Add parameter",Action::AddParameter),call_target_list,
				row_button("Add call",Action::AddCall),row_button("Try call",Action::AddTryCall),
				row_button("Refresh macro",Action::RefreshMacroCall),row_button("Close",Action::CloseFunctions)};
			for (const auto control : function_controls)
				(void)ui.set_visible(control,false);
			macro_pin_type_field = ui.create_editable_text(controls,"i32").value();
			macro_pin_type_controls = {macro_pin_type_field,row_button("Set pin type",Action::SetMacroPinType)};
			for (const auto control : macro_pin_type_controls)
				(void)ui.set_visible(control,false);
			asset_list = Place(ui.create_dropdown(controls,{"Asset"}),10,12,rail-20,29,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Project)].push_back(asset_list);
			rail_contents[static_cast<std::size_t>(RailPanel::Project)].push_back(
				Button("Open asset",Action::OpenAsset,10,47,rail-20,true));
			graph_list = Place(ui.create_dropdown(controls,{"Graph"},0,[this] { ChooseGraph(); }),
				10,99,160,29,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Graph)].push_back(graph_list);
			rail_contents[static_cast<std::size_t>(RailPanel::Graph)].push_back(
				Button("Delete",Action::DeleteGraph,174,99,70,true));
			rail_contents[static_cast<std::size_t>(RailPanel::Graph)].push_back(
				Button("Add event",Action::AddGraph,10,134,112,true));
			rail_contents[static_cast<std::size_t>(RailPanel::Graph)].push_back(
				Button("Add function",Action::AddFunction,128,134,116,true));
			rail_contents[static_cast<std::size_t>(RailPanel::Graph)].push_back(
				Place(ui.create_button(controls,"Parameters and calls",[this] { action = Action::ToggleFunctions; }),
					10,165,142,20,true));
			rail_contents[static_cast<std::size_t>(RailPanel::Graph)].push_back(
				Place(ui.create_button(controls,"Add macro",[this] { action = Action::AddMacro; }),
					158,165,86,20,true));
			std::vector<std::string> node_names(palette.begin(),palette.end());
			node_list = Place(ui.create_dropdown(controls,std::move(node_names)),10,187,156,29,true);
			scalar_type_list = Place(ui.create_dropdown(controls,
				std::vector<std::string>(scalar_types.begin(),scalar_types.end())),172,187,72,29,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Graph)].push_back(node_list);
			rail_contents[static_cast<std::size_t>(RailPanel::Graph)].push_back(scalar_type_list);
			rail_contents[static_cast<std::size_t>(RailPanel::Graph)].push_back(
				Button("Add node",Action::AddNode,10,222,112,true));
			rail_contents[static_cast<std::size_t>(RailPanel::Graph)].push_back(
				Button("Delete node",Action::DeleteNode,128,222,116,true));
			native_member_list = Place(ui.create_dropdown(controls,{"Registered native member"}),
				10,255,rail-20,29,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Details)].push_back(native_member_list);
			inspector = Place(ui.create_text_box(controls,"Select a pin"),10,287,rail-20,26,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Details)].push_back(inspector);
			default_field = Place(ui.create_editable_text(controls,""),10,317,rail-20,29,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Details)].push_back(default_field);
			default_button = Place(ui.create_button(controls,"Apply default",[this] { action = Action::ApplyDefault; }),
				10,349,rail-20,32,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Details)].push_back(default_button);
			rail_contents[static_cast<std::size_t>(RailPanel::Details)].push_back(
				Button("Undo",Action::Undo,10,389,112,true));
			rail_contents[static_cast<std::size_t>(RailPanel::Details)].push_back(
				Button("Redo",Action::Redo,128,389,116,true));
			role_list = Place(ui.create_dropdown(controls,{"Start", "Update", "Stop"}),
				10,431,rail-20,29,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Play)].push_back(role_list);
			rail_contents[static_cast<std::size_t>(RailPanel::Play)].push_back(
				Button("Place script actor",Action::Attach,10,467,rail-20,true));
			play_stats = Place(ui.create_text_box(controls,""),10,506,rail-20,30,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Play)].push_back(play_stats);
			member_list = Place(ui.create_dropdown(controls,{"New variable"},0,[this] { SelectMember(); }),
				10,543,rail-20,29,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Details)].push_back(member_list);
			member_spec = Place(ui.create_editable_text(controls,
				"variable:i32=0, base:<class name/ID>, native:<registered type name/ID>"),
				10,577,rail-20,29,true);
			rail_contents[static_cast<std::size_t>(RailPanel::Details)].push_back(member_spec);
			rail_contents[static_cast<std::size_t>(RailPanel::Details)].push_back(
				Button("Apply variable / base type",Action::ApplyVariable,10,611,rail-20,true));
			status_label = Place(ui.create_text_box(controls,status),12,2,765,32,false,true);
			built = true;
			SyncRailVisibility();
			RefreshAssets();
			RefreshGraphs();
			RefreshMembers();
		}

		void RefreshHierarchy(wi::scene::Scene& scene, void* editor,
			IsEntitySelected is_entity_selected, float dt)
		{
			const auto* scene_stack = RailStack(panel_ids[static_cast<std::size_t>(RailPanel::Scene)]);
			if (!built || !scene_stack || scene_stack->active != "scene")
				return;
			const auto current_filter = wi::helper::toUpper(ui.text(hierarchy_search).value());
			const bool filter_changed = current_filter != hierarchy_filter;
			const bool scene_changed = hierarchy_scene != &scene;
			hierarchy_refresh_time -= std::max(0.0f, dt);
			bool hierarchy_changed = scene_changed;
			if (scene_changed || hierarchy_refresh_time <= 0)
			{
				hierarchy_scene = &scene;
				hierarchy_refresh_time = 0.25f;
				wi::unordered_set<wi::ecs::Entity> entities;
				scene.FindAllEntities(entities);
				std::map<wi::ecs::Entity, std::vector<wi::ecs::Entity>> children;
				std::vector<wi::ecs::Entity> roots;
				for (const auto entity : entities)
				{
					const auto* hierarchy = scene.hierarchy.GetComponent(entity);
					if (hierarchy && hierarchy->parentID != wi::ecs::INVALID_ENTITY &&
						entities.find(hierarchy->parentID) != entities.end())
						children[hierarchy->parentID].push_back(entity);
					else
						roots.push_back(entity);
				}
				auto name_of = [&](wi::ecs::Entity entity) -> std::string_view {
					const auto* name = scene.names.GetComponent(entity);
					return name && !name->name.empty() ? std::string_view(name->name) : std::string_view{};
				};
				auto sort_entities = [&](std::vector<wi::ecs::Entity>& values) {
					std::ranges::sort(values, [&](auto left, auto right) {
						const auto left_name = name_of(left), right_name = name_of(right);
						return left_name != right_name ? left_name < right_name : left < right;
					});
				};
				sort_entities(roots);
				for (auto& [parent, values] : children)
					sort_entities(values);
				std::vector<std::pair<wi::ecs::Entity, std::size_t>> ordered;
				wi::unordered_set<wi::ecs::Entity> visited;
				auto visit = [&](wi::ecs::Entity root_entity) {
					std::vector<std::pair<wi::ecs::Entity, std::size_t>> pending{{root_entity, 0}};
					while (!pending.empty())
					{
						const auto [entity, depth] = pending.back();
						pending.pop_back();
						if (!visited.insert(entity).second)
							continue;
						ordered.emplace_back(entity, depth);
						if (const auto found = children.find(entity); found != children.end())
							for (auto child = found->second.rbegin(); child != found->second.rend(); ++child)
								pending.emplace_back(*child, depth + 1);
					}
				};
				for (const auto root_entity : roots)
					visit(root_entity);
				std::vector<wi::ecs::Entity> remaining(entities.begin(), entities.end());
				sort_entities(remaining);
				for (const auto entity : remaining)
					visit(entity);

				std::vector<wi::ecs::Entity> next_entities;
				std::vector<std::string> next_names;
				std::vector<int> next_depths;
				next_entities.reserve(ordered.size());
				next_names.reserve(ordered.size());
				next_depths.reserve(ordered.size());
				for (const auto& [entity, depth] : ordered)
				{
					next_entities.push_back(entity);
					const auto name = name_of(entity);
					next_names.push_back(name.empty() ? "Entity " + std::to_string(entity) : std::string(name));
					next_depths.push_back(int(std::min<std::size_t>(depth, 20)));
				}
				if (next_entities != hierarchy_entities || next_names != hierarchy_names || next_depths != hierarchy_depths)
				{
					hierarchy_entities = std::move(next_entities);
					hierarchy_names = std::move(next_names);
					hierarchy_depths = std::move(next_depths);
					hierarchy_selection.assign(hierarchy_entities.size(), false);
					hierarchy_changed = true;
				}
			}
			if (hierarchy_changed || filter_changed)
			{
				hierarchy_filter = current_filter;
				std::vector<bool> visible(hierarchy_entities.size(), hierarchy_filter.empty());
				std::vector<std::size_t> ancestors;
				if (!hierarchy_filter.empty())
				{
					for (std::size_t index = 0; index < hierarchy_entities.size(); ++index)
					{
						const int depth = hierarchy_depths[index];
						while (!ancestors.empty() && hierarchy_depths[ancestors.back()] >= depth)
							ancestors.pop_back();
						if (wi::helper::toUpper(hierarchy_names[index]).find(hierarchy_filter) != std::string::npos)
						{
							visible[index] = true;
							for (const auto ancestor : ancestors)
								visible[ancestor] = true;
						}
						ancestors.push_back(index);
					}
				}
				std::vector<wi::gui::TreeList::Item> items;
				items.reserve(hierarchy_entities.size());
				hierarchy_visible_indices.clear();
				hierarchy_visible_indices.reserve(hierarchy_entities.size());
				for (std::size_t index = 0; index < hierarchy_entities.size(); ++index)
				{
					if (!visible[index])
						continue;
					wi::gui::TreeList::Item item;
					item.name = hierarchy_names[index];
					item.level = hierarchy_depths[index];
					item.userdata = hierarchy_entities[index];
					item.open = true;
					item.selected = is_entity_selected && is_entity_selected(editor, hierarchy_entities[index]);
					hierarchy_selection[index] = item.selected;
					hierarchy_visible_indices.push_back(index);
					items.push_back(std::move(item));
				}
				Require(bool(ui.set_tree_items(hierarchy_list, items)));
			}
			for (std::size_t visible_index = 0; visible_index < hierarchy_visible_indices.size(); ++visible_index)
			{
				const std::size_t index = hierarchy_visible_indices[visible_index];
				const bool selected = is_entity_selected && is_entity_selected(editor, hierarchy_entities[index]);
				if (selected != hierarchy_selection[index])
				{
					hierarchy_selection[index] = selected;
					(void)ui.set_tree_item_selected(hierarchy_list, int(visible_index), selected);
				}
			}
		}

		void SetPath(std::string path)
		{
			unbuilt_path = std::move(path);
			if (built)
				(void)ui.set_text(path_field,unbuilt_path);
		}

		void RefreshAssets()
		{
			if (!built)
				return;
			assets_in_ui.clear();
			std::vector<std::string> choices;
			std::size_t index = 0;
			for (const auto& [id,asset] : project_assets.Assets())
			{
				if (document && document->Current().logic.id == id)
					index = choices.size();
				assets_in_ui.push_back(id);
				choices.push_back(asset.source.name);
			}
			if (choices.empty())
				choices.emplace_back("No project open");
			(void)ui.set_options(asset_list,std::move(choices),index);
		}

		void RefreshGraphs()
		{
			if (!built)
				return;
			graphs_in_ui.clear();
			std::vector<std::string> labels;
			std::size_t index = 0;
			if (document)
				for (const auto& [id,g] : document->Current().logic.graphs)
				{
					if (graph == id)
						index = labels.size();
					graphs_in_ui.push_back(id);
					labels.push_back(g.name);
				}
			if (labels.empty())
				labels.emplace_back("No graph");
			(void)ui.set_options(graph_list,std::move(labels),index);
			ChooseGraph();
		}

		std::vector<const Source*> ClassSources(const Source* replacement = nullptr) const
		{
			std::vector<const Source*> sources;
			const Id current_id = document ? document->Current().logic.id : 0;
			if (replacement)
				sources.push_back(replacement);
			else if (document)
				sources.push_back(&document->Current().logic);
			for (const auto& [id, asset] : project_assets.Assets())
				if (id != current_id && (!replacement || id != replacement->id))
					sources.push_back(&asset.source);
			return sources;
		}

		bool CurrentClassMembers(std::map<Id, std::vector<ClassVariableMember>>& members,
			ClassInheritanceError& error) const
		{
			const auto sources = ClassSources();
			return ResolveClassInheritance(sources, members, error);
		}

		const Member* FindClassVariable(Id member_id) const
		{
			if (!document || member_id == 0)
				return nullptr;
			std::map<Id, std::vector<ClassVariableMember>> members;
			ClassInheritanceError error;
			if (CurrentClassMembers(members, error))
			{
				const auto asset = members.find(document->Current().logic.id);
				if (asset != members.end())
					if (const auto found = std::ranges::find(asset->second, member_id, &ClassVariableMember::id);
						found != asset->second.end())
						return found->member;
			}
			const auto direct = document->Current().logic.members.find(member_id);
			return direct != document->Current().logic.members.end() && direct->second.kind == MemberKind::Variable ?
				&direct->second : nullptr;
		}

		void SelectMember()
		{
			const auto index = ui.selected_index(member_list);
			selected_member = index && index.value() < members_in_ui.size() ? members_in_ui[index.value()] : 0;
			std::string value = "variable:i32=0";
			if (document && selected_member != 0)
			{
				if (const Member* member = FindClassVariable(selected_member))
					value = member->name + ":" + member->type + "=" + member->default_value;
			}
			(void)ui.set_text(member_spec,std::move(value));
		}

		void RefreshPinTypes()
		{
			const auto selection = ui.selected_index(scalar_type_list);
			const auto selected = selection ? selection.value() : 0;
			const auto old_index = selected >= scalar_types.size() ? selected - scalar_types.size() : declared_pin_options.size();
			const std::string old_type = old_index < declared_pin_options.size() ? declared_pin_options[old_index].first : "";
			declared_pin_options.clear();
			std::vector<std::string> labels(scalar_types.begin(), scalar_types.end());
			std::size_t index = selected < scalar_types.size() ? selected : 0;
			const auto old_node = ui.selected_index(node_list);
			auto selected_node = old_node && old_node.value() < palette.size() ? old_node.value() : 0;
			std::optional<std::tuple<ValueType, Id, StructNodeOption::Kind>> old_struct_node;
			if (old_node && old_node.value() >= palette.size())
			{
				const auto row = old_node.value() - palette.size();
				if (row < struct_node_options.size())
				{
					const auto& option = struct_node_options[row];
					old_struct_node.emplace(option.type, option.kind == StructNodeOption::Kind::Make ? 0 : option.pins.front().id, option.kind);
				}
			}
			struct_node_options.clear();
			std::set<ValueType> seen;
			std::vector<std::pair<ValueType, const Member*>> structs;
			const auto add = [&](const Source& source) {
				for (const auto& [id, member] : source.members)
				{
					if (id == 0 || member.metadata.empty())
						continue;
					ValueType type;
					std::string first;
					if (member.kind == MemberKind::Enum && id < EnumTypeBit)
					{
						type = EnumType(id);
						for (const auto& [key, label] : member.metadata)
							if (ValidPinLiteral(type, key) &&
								(first.empty() || key.size() < first.size() || (key.size() == first.size() && key < first)))
								first = key;
						if (first.empty())
							continue;
					}
					else if (member.kind == MemberKind::Struct && id < StructTypeBit)
						type = StructType(id);
					else
						continue;
					if (!seen.insert(type).second)
						continue;
					if (IsStructType(type))
						structs.emplace_back(type, &member);
					auto type_name = TypeName(type);
					if (type_name == old_type)
						index = labels.size();
					labels.push_back(member.name);
					declared_pin_options.emplace_back(std::move(type_name), std::move(first));
				}
			};
			if (document)
				add(document->Current().logic);
			for (const auto& [id, asset] : project_assets.Assets())
				if (!document || id != document->Current().logic.id)
					add(asset.source);
			if (const auto* current = GraphSource(); current && current->kind == GraphKind::Macro)
			{
				std::set<std::string> parameters;
				for (const auto& [id, node] : current->nodes)
					if (node.operation == "macro_entry" || node.operation == "macro_exit")
						for (const auto& [pin_id, pin] : node.pins)
							if (IsMacroTypeParameter(pin.type))
								parameters.insert(pin.type);
				for (const auto& parameter : parameters)
				{
					if (parameter == old_type)
						index = labels.size();
					labels.push_back(parameter);
					declared_pin_options.emplace_back(parameter, "");
				}
			}
			(void)ui.set_options(scalar_type_list, std::move(labels), index);

			std::vector<std::string> node_names(palette.begin(), palette.end());
			const auto preserve_node = [&](ValueType type, Id field, StructNodeOption::Kind kind) {
				if (old_struct_node == std::tuple{type, field, kind})
					selected_node = node_names.size();
			};
			for (const auto& [type, member] : structs)
			{
				std::map<Id, StructFieldDeclaration> fields;
				for (const auto& [id, spec] : member->metadata)
					if (const auto field = ParseStructField(id, spec))
						fields.emplace(field->id, *field);
				if (fields.size() != member->metadata.size() || fields.size() > MaxStructFields)
					continue;
				preserve_node(type, 0, StructNodeOption::Kind::Make);
				node_names.push_back("Make " + member->name);
				StructNodeOption constructor{type, {}, StructNodeOption::Kind::Make};
				for (const auto& [id, field] : fields)
					constructor.pins.push_back({id, field.type, 0});
				struct_node_options.push_back(std::move(constructor));
				for (const auto& [id, field] : fields)
				{
					preserve_node(type, id, StructNodeOption::Kind::Read);
					node_names.push_back("Read " + member->name + "." + std::string(field.name));
					struct_node_options.push_back({type, {{id, field.type, 0}}, StructNodeOption::Kind::Read});
				}
				for (const auto& [id, field] : fields)
				{
					preserve_node(type, id, StructNodeOption::Kind::Replace);
					node_names.push_back("Replace " + member->name + "." + std::string(field.name));
					struct_node_options.push_back({type, {{id, field.type, 0}}, StructNodeOption::Kind::Replace});
				}
			}
			(void)ui.set_options(node_list, std::move(node_names), selected_node);
		}

		void RefreshNativeMembers()
		{
			if (!built)
				return;
			std::optional<std::tuple<NativeMemberOption::Kind, wi::gameplay::TypeId,
				wi::gameplay::MemberId>> previous;
			if (const auto selected = ui.selected_index(native_member_list);
				selected && selected.value() < native_member_options.size())
			{
				const auto& option = native_member_options[selected.value()];
				previous = std::tuple{option.kind, option.type, option.member};
			}

			std::set<wi::gameplay::TypeId> receiver_types{wi::gameplay::ACTOR_COMPONENT_TYPE};
			const auto sources = ClassSources();
			std::map<Id, std::vector<ClassVariableMember>> inherited_variables;
			ClassNativeTypes class_native_types;
			ClassInheritanceError inheritance_error;
			if (ResolveClassInheritance(sources, inherited_variables, inheritance_error, nullptr, &class_native_types))
			{
				for (const auto& [asset, type] : class_native_types)
					for (auto current = type; current != 0;)
					{
						const auto* descriptor = registry.FindType(current);
						if (!descriptor)
							break;
						receiver_types.insert(current);
						current = descriptor->base_type;
					}
			}

			native_member_options.clear();
			std::vector<std::string> labels;
			std::size_t selected_index = 0;
			for (const auto type : receiver_types)
			{
				const auto* receiver = registry.FindType(type);
				if (!receiver)
					continue;
			std::set<wi::gameplay::MemberId> seen_functions, seen_properties;
				for (auto owner = receiver; owner != nullptr;
					owner = owner->base_type != 0 ? registry.FindType(owner->base_type) : nullptr)
				{
					for (const auto& function : owner->functions)
					{
						if (!seen_functions.insert(function.id).second)
							continue;
						std::string label = function.name + "(";
						bool supported = true;
						for (std::size_t i = 0; i < function.parameters.size(); ++i)
						{
							const auto type_name = ScriptPropertyValueType(function.parameters[i]);
							if (!type_name)
							{
								supported = false;
								break;
							}
							if (i != 0)
								label += ", ";
							label += TypeName(*type_name);
						}
						const auto result_type = function.has_result ? ScriptPropertyValueType(function.result_type) :
							std::optional<ValueType>{ValueType::Void};
						if (!supported || !result_type)
							continue;
						label += ") -> ";
						label += *result_type == ValueType::Void ? "void" : TypeName(*result_type);
						label += " · " + receiver->name + " [" + std::to_string(function.id) + "]";
						const auto option_index = native_member_options.size();
						native_member_options.push_back({NativeMemberOption::Kind::Function, type, function.id});
						labels.push_back(std::move(label));
						if (previous == std::tuple{NativeMemberOption::Kind::Function, type, function.id})
							selected_index = option_index;
					}
					for (const auto& property : owner->properties)
					{
						if (!seen_properties.insert(property.id).second)
							continue;
						const auto value_type = ScriptPropertyValueType(property.type);
						if (!value_type)
							continue;
						std::string label = "Property " + property.name + ": " + TypeName(*value_type);
						label += " · " + receiver->name + " [" + std::to_string(property.id) + "]";
						const auto option_index = native_member_options.size();
						native_member_options.push_back({NativeMemberOption::Kind::Property, type, property.id});
						labels.push_back(std::move(label));
						if (previous == std::tuple{NativeMemberOption::Kind::Property, type, property.id})
							selected_index = option_index;
					}
				}
			}
			if (labels.empty())
				labels.emplace_back("No registered native members");
			(void)ui.set_options(native_member_list, std::move(labels), selected_index);
			(void)ui.set_enabled(native_member_list, !native_member_options.empty());
		}

		void RefreshMembers()
		{
			if (!built)
				return;
			RefreshPinTypes();
			RefreshNativeMembers();
			members_in_ui.clear();
			members_in_ui.push_back(0);
			std::vector<std::string> labels{"New variable"};
			std::size_t index = 0;
			bool selection_found = selected_member == 0;
			if (document)
			{
				std::map<Id, std::vector<ClassVariableMember>> class_members;
				ClassInheritanceError inheritance_error;
				if (CurrentClassMembers(class_members, inheritance_error))
				{
					if (const auto asset = class_members.find(document->Current().logic.id); asset != class_members.end())
					for (const auto& inherited : asset->second)
					{
						if (inherited.id == selected_member)
						{
							index = labels.size();
							selection_found = true;
						}
						members_in_ui.push_back(inherited.id);
						const bool is_inherited = inherited.declaring_asset != document->Current().logic.id;
						labels.push_back((is_inherited ? "[inherited] " : "") + inherited.member->name);
					}
				}
			}
			if (!selection_found)
				selected_member = 0;
			if (selected_member == 0 && members_in_ui.size() > 1)
			{
				selected_member = members_in_ui[1];
				index = 1;
			}
			(void)ui.set_options(member_list,std::move(labels),index);
			SelectMember();
		}

		bool ParseVariableSpec(std::string_view text, std::string& name, std::string& type,
			std::string& default_value, bool optional_default = false, bool macro_port = false) const
		{
			const auto colon = text.find(':');
			const auto equals = colon == std::string_view::npos ? std::string_view::npos : text.find('=',colon+1);
			if (colon == 0 || colon == std::string_view::npos ||
				(!optional_default && equals == std::string_view::npos) || equals == colon+1)
				return false;
			for (std::size_t i = 0; i < colon; ++i)
			{
				const auto character = static_cast<unsigned char>(text[i]);
				if (!(std::isalpha(character) || character == '_' || (i != 0 && std::isdigit(character))))
					return false;
			}
			name.assign(text.substr(0,colon));
			const auto value_end = equals == std::string_view::npos ? text.size() : equals;
			type.assign(text.substr(colon+1,value_end-colon-1));
			default_value = equals == std::string_view::npos ? "" : std::string(text.substr(equals+1));
			if (macro_port && type == "exec")
				return default_value.empty();
			if (macro_port && IsMacroTypeParameter(std::string_view(type).substr(0,type.find('.'))))
				return true;
			const auto parsed = ParsePinType(type);
			return parsed && (!IsStructType(*parsed) || default_value.empty());
		}

		bool ApplyBaseClassSpec(std::string_view text, Diagnostic& diagnostic)
		{
			if (!text.starts_with("base:"))
				return false;
			if (!document || document->Current().logic.kind != AssetKind::Class)
			{
				diagnostic.message = "only class assets can inherit from a base class";
				return true;
			}
			const std::string_view target = text.substr(5);
			Id base_class = 0;
			if (target != "none" && target != "0")
			{
				Id numeric_id = 0;
				const auto parsed = std::from_chars(target.data(), target.data() + target.size(), numeric_id);
				if (!target.empty() && parsed.ec == std::errc{} && parsed.ptr == target.data() + target.size() &&
					std::to_string(numeric_id) == target)
				{
					base_class = numeric_id;
				}
				else
				{
					for (const Source* source : ClassSources())
					{
						if (source->kind != AssetKind::Class || source->name != target)
							continue;
						if (base_class != 0)
						{
							diagnostic.message = "base class name is ambiguous; use its stable asset ID";
							return true;
						}
						base_class = source->id;
					}
				}
				if (base_class == 0)
				{
					diagnostic.message = "base class must be a project class name or stable asset ID";
					return true;
				}
			}

			Source candidate = document->Current().logic;
			if (base_class == 0)
				candidate.metadata.erase(BaseClassMetadataKey);
			else
				candidate.metadata[BaseClassMetadataKey] = std::to_string(base_class);
			const auto sources = ClassSources(&candidate);
			std::map<Id, std::vector<ClassVariableMember>> members;
			ClassInheritanceError inheritance_error;
			if (!ResolveClassInheritance(sources, members, inheritance_error))
			{
				diagnostic.message = std::move(inheritance_error.message);
				return true;
			}
			(void)document->SetBaseClass(base_class, diagnostic);
			return true;
		}

		bool ApplyNativeBaseSpec(std::string_view text, Diagnostic& diagnostic)
		{
			if (!text.starts_with("native:"))
				return false;
			diagnostic = {};
			if (!document || document->Current().logic.kind != AssetKind::Class)
			{
				diagnostic.message = "only class assets can declare a native base type";
				return true;
			}

			const std::string_view target = text.substr(7);
			wi::gameplay::TypeId native_type = 0;
			if (target != "none" && target != "0")
			{
				const auto parsed = std::from_chars(target.data(), target.data() + target.size(), native_type);
				if (target.empty() || parsed.ec != std::errc{} || parsed.ptr != target.data() + target.size() ||
					std::to_string(native_type) != target)
				{
					native_type = wi::gameplay::StableId(target);
					const auto* descriptor = registry.FindType(native_type);
					if (target.empty() || descriptor == nullptr || descriptor->name != target)
					{
						diagnostic.message = "native base must be a registered type name or stable type ID";
						return true;
					}
				}
				if (registry.FindType(native_type) == nullptr)
				{
					diagnostic.message = "native base type is not registered";
					return true;
				}
			}

			Source candidate = document->Current().logic;
			if (native_type == 0)
				candidate.metadata.erase(NativeBaseClassMetadataKey);
			else
				candidate.metadata[NativeBaseClassMetadataKey] = std::to_string(native_type);
			const auto sources = ClassSources(&candidate);
			std::map<Id, std::vector<ClassVariableMember>> members;
			ClassBaseAssets bases;
			ClassNativeTypes native_types;
			ClassInheritanceError inheritance_error;
			if (!ResolveClassInheritance(sources, members, inheritance_error, &bases, &native_types))
			{
				diagnostic.message = std::move(inheritance_error.message);
				return true;
			}
			if (native_type != 0 && candidate.metadata.contains(NativeBaseClassMetadataKey))
			{
				const auto visual_bases = bases.find(candidate.id);
				if (visual_bases != bases.end() && !visual_bases->second.empty())
				{
					const auto inherited = native_types.find(visual_bases->second.front());
					if (inherited != native_types.end() && inherited->second != 0 &&
						!registry.IsA(native_type, inherited->second))
					{
						diagnostic.message = "native base must derive from the visual base class native type";
						return true;
					}
				}
			}
			(void)document->SetNativeBaseType(native_type, diagnostic);
			return true;
		}

		void ChooseGraph()
		{
			const auto index = ui.selected_index(graph_list);
			const Id next = index && index.value() < graphs_in_ui.size() ? graphs_in_ui[index.value()] : 0;
			if (next != graph)
			{
				graph = next;
				wire = 0;
				canvas.Reset();
			}
			SetSelection({});
			RefreshPinTypes();
			SyncCanvas();
			RefreshRename();
			if (functions_open)
				RefreshFunctionTargets();
		}

		void RefreshFunctionTargets()
		{
			const auto index = ui.selected_index(call_target_list);
			const auto prior = index && index.value() < call_targets.size() ? call_targets[index.value()] : FunctionId{};
			call_targets.clear();
			std::vector<std::string> labels;
			std::size_t selected_target = 0;
			const auto append = [&](const Source& source) {
				for (const auto& [id,candidate] : source.graphs)
				{
					if (candidate.kind != GraphKind::Function && candidate.kind != GraphKind::Macro)
						continue;
					const FunctionId target{source.id,id};
					if (target == prior)
						selected_target = labels.size();
					call_targets.push_back(target);
					labels.push_back(source.name + " / " + candidate.name + " #" + std::to_string(id) +
						(candidate.kind == GraphKind::Macro ? " (macro)" : ""));
				}
			};
			if (document)
			{
				append(document->Current().logic);
				for (const auto& [id,asset] : project_assets.Assets())
					if (id != document->Current().logic.id)
						append(asset.source);
			}
			if (labels.empty())
				labels.emplace_back("No function or macro");
			(void)ui.set_options(call_target_list,std::move(labels),selected_target);
			(void)ui.set_enabled(function_controls[3],!call_targets.empty() && GraphSource());
			(void)ui.set_enabled(function_controls[4],!call_targets.empty() && GraphSource());
			const auto* current = GraphSource();
			const bool macro = current && current->kind == GraphKind::Macro;
			(void)ui.set_text(function_controls[1],macro ? "Add port" : "Add parameter");
			(void)ui.set_enabled(function_controls[1],current && (macro || current->kind == GraphKind::Function));
			(void)ui.set_enabled(function_controls[5],false);
		}

		void ShowFunctions(bool visible)
		{
			if (functions_open == visible)
				return;
			if (visible)
			{
				if (!GraphSource())
				{
					Status("Open a graph to add parameters or calls.");
					return;
				}
				ShowSearch(false);
				ShowDiff(false);
				ShowMerge(false);
				ShowRename(false);
				ShowDefaultBatch(false);
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				CloseCondition();
				ShowWatches(false);
#endif
			}
			functions_open = visible;
			layout_width = -1;
			for (const auto control : function_controls)
				(void)ui.set_visible(control,visible);
			if (visible)
			{
				RefreshFunctionTargets();
				const auto* current = GraphSource();
				Status(current && current->kind == GraphKind::Macro ?
					"Select a macro boundary and add a port with name:exec or name:type=default." :
					"Add a parameter with name:type or name:type=default, or choose a call target.");
			}
			SetSelection(selected);
		}

		void AddFunctionParameter()
		{
			const auto* current = GraphSource();
			if (!current)
				return;
			const bool macro = current->kind == GraphKind::Macro;
			const auto spec = ui.text(parameter_spec);
			std::string name,type,default_value;
			if (!spec || !ParseVariableSpec(spec.value(),name,type,default_value,true,macro))
			{
				Status(macro ? "Use name:exec, name:type or name:type=default." : "Use name:type or name:type=default.");
				return;
			}
			Diagnostic diagnostic;
			const auto pin = macro ? document->AddMacroPort(graph,selected.node,
				std::move(name),std::move(type),std::move(default_value),diagnostic) :
				document->AddParameter(graph,std::move(name),std::move(type),std::move(default_value),diagnostic);
			if (!pin)
			{
				Status(diagnostic.message);
				return;
			}
			SetSelection({pin->node,pin->pin});
			if (macro)
				RefreshPinTypes();
			Status(macro ? "Macro port added" : "Parameter added");
		}

		void AddFunctionCall(bool recoverable = false)
		{
			const auto* current = GraphSource();
			const auto index = ui.selected_index(call_target_list);
			if (!current)
			{
				Status("Open a graph before adding a call.");
				return;
			}
			if (!index || index.value() >= call_targets.size())
			{
				Status("Choose a function or macro target before adding a call.");
				return;
			}
			const auto target = call_targets[index.value()];
			const auto* project_asset = project_assets.Find(target.asset);
			const auto* source = target.asset == document->Current().logic.id ? &document->Current().logic :
				project_asset ? &project_asset->source : nullptr;
			if (!source)
			{
				Status("The selected call target is unavailable.");
				return;
			}
			const float x = 60 + float(current->nodes.size()%4)*224;
			const float y = 150 + float(current->nodes.size()/4)*140;
			const auto at = [&](float offset) {
				const auto point = canvas.ToGraph({x+offset,y});
				return NodePosition{std::llround(point.x*1024),std::llround(point.y*1024)};
			};
			Diagnostic diagnostic;
			const auto call = document->AddCall(graph,*source,target.graph,at(0),at(224),diagnostic,recoverable);
			if (!call)
			{
				Status(diagnostic.message);
				return;
			}
			SetSelection({*call,0});
			Status(recoverable ? "Try call added" : "Call added");
		}

		void RefreshSelectedMacroCall()
		{
			if (!document || !selected.node)
				return;
			const auto* current = GraphSource();
			const auto node = current ? current->nodes.find(selected.node) : std::map<Id, Node>::const_iterator{};
			if (!current || node == current->nodes.end() || node->second.operation != "macro")
			{
				Status("Select a macro call before refreshing its ports.");
				return;
			}
			const auto target = ReadGraphCall(node->second, document->Current().logic.id);
			const Source* asset = target.asset == document->Current().logic.id ? &document->Current().logic :
				project_assets.Find(target.asset) ? &project_assets.Find(target.asset)->source : nullptr;
			if (!asset)
			{
				Status("The macro definition is unavailable.");
				return;
			}
			Diagnostic diagnostic;
			if (!document->RefreshMacroCall(graph, selected.node, *asset, diagnostic))
			{
				Status(diagnostic.message);
				return;
			}
			SetSelection(selected);
			Status("Macro call refreshed");
		}

		void SetSelectedMacroPinType()
		{
			if (!document || !selected.node || !selected.pin)
			{
				Status("Select a generic data pin on a macro call.");
				return;
			}
			const auto* source = GraphSource();
			const auto node = source ? source->nodes.find(selected.node) : std::map<Id, Node>::const_iterator{};
			if (!source || node == source->nodes.end() || node->second.operation != "macro")
			{
				Status("Select a generic data pin on a macro call.");
				return;
			}
			const auto target = ReadGraphCall(node->second, document->Current().logic.id);
			const Source* asset = target.asset == document->Current().logic.id ? &document->Current().logic :
				project_assets.Find(target.asset) ? &project_assets.Find(target.asset)->source : nullptr;
			if (!asset)
			{
				Status("The macro definition is unavailable.");
				return;
			}
			const auto type = ui.text(macro_pin_type_field);
			if (!type)
				return;
			Diagnostic diagnostic;
			if (!document->SetMacroCallPinType(graph, selected.node, selected.pin, type.value(), *asset, diagnostic))
			{
				Status(diagnostic.message);
				return;
			}
			SetSelection(selected);
			Status(type.value() == "?" ? "Macro pin inference restored" : "Macro pin type set");
		}

		void CaptureRename()
		{
			if (!document || rename_graph == 0)
				return;
			const auto& graphs = document->Current().logic.graphs;
			const auto previous = graphs.find(rename_graph);
			const auto text = ui.text(rename_field);
			if (previous == graphs.end())
				rename_drafts.erase(rename_graph);
			else if (text && text.value() != rename_shown)
			{
				if (text.value() == previous->second.name)
					rename_drafts.erase(rename_graph);
				else
					rename_drafts.insert_or_assign(rename_graph,text.value());
			}
		}

		void RefreshRename()
		{
			if (!rename_open || rename_graph == graph)
				return;
			CaptureRename();
			rename_graph = graph;
			const auto* source = GraphSource();
			const auto draft = rename_drafts.find(graph);
			(void)ui.set_enabled(rename_field,source != nullptr);
			(void)ui.set_text(rename_title,source ? "Rename graph #" + std::to_string(graph) : "No graph selected");
			rename_shown = draft != rename_drafts.end() ? draft->second : source ? source->name : "";
			(void)ui.set_text(rename_field,rename_shown);
		}

		void ShowRename(bool visible)
		{
			if (visible && !GraphSource())
			{
				Status("Select a graph to rename.");
				return;
			}
			if (rename_open != visible)
			{
				if (visible)
				{
					ShowSearch(false);
					ShowDiff(false);
					ShowMerge(false);
					ShowFunctions(false);
					ShowDefaultBatch(false);
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
					CloseCondition();
					ShowWatches(false);
#endif
				}
				rename_open = visible;
				rename_graph = 0;
				rename_drafts.clear();
				layout_width = -1;
				for (const auto control : rename_controls)
					(void)ui.set_visible(control,visible);
				RefreshRename();
				if (visible)
					Status("Rename graphs · select other graphs to stage more names, then apply together.");
			}
			if (visible)
				(void)ui.focus(rename_field);
		}

		void ApplyGraphRenames()
		{
			if (!rename_open || !document)
				return;
			CaptureRename();
			const auto& graphs = document->Current().logic.graphs;
			std::erase_if(rename_drafts,[&](const auto& item) {
				const auto found = graphs.find(item.first);
				return found != graphs.end() && found->second.name == item.second;
			});
			Diagnostic diagnostic;
			if (!document->RenameGraphs(rename_drafts,diagnostic))
			{
				Status(diagnostic.message);
				return;
			}
			const auto count = rename_drafts.size();
			ShowRename(false);
			RefreshGraphs();
			ResetSearchResults();
			Status(count ? "Graphs renamed · " + std::to_string(count) : "No graph names changed");
		}

		void SyncCanvas()
		{
			if (document)
				canvas.SetGraph(document->Current(),graph);
			SyncDiff();
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			RefreshBreakpointMarks();
#endif
		}

		const Graph* GraphSource() const
		{
			if (!document)
				return nullptr;
			const auto& graphs = document->Current().logic.graphs;
			const auto found = graphs.find(graph);
			return found == graphs.end() ? nullptr : &found->second;
		}

		const Pin* FindPin(Id pin) const
		{
			if (const auto* source = GraphSource())
				for (const auto& [node_id,node] : source->nodes)
					if (const auto it = node.pins.find(pin); it != node.pins.end())
						return &it->second;
			return nullptr;
		}

		std::optional<std::string_view> SelectedPinDefault(GraphCanvas::Hit hit) const
		{
			if (const auto* source = GraphSource())
				if (const auto node = source->nodes.find(hit.node); node != source->nodes.end())
					if (const auto pin = node->second.pins.find(hit.pin); pin != node->second.pins.end())
					{
						const auto type = ParsePinType(pin->second.type);
						if (!type || !IsStructType(*type))
							return EditablePinDefault(source->kind,node->second,pin->second);
					}
			return std::nullopt;
		}

		const char* StructPinAction(GraphCanvas::Hit hit) const
		{
			if (const auto* source = GraphSource())
				if (const auto node = source->nodes.find(hit.node); node != source->nodes.end())
					if (const auto pin = node->second.pins.find(hit.pin); pin != node->second.pins.end())
					{
						if (HasExpandedStructPin(node->second, hit.pin))
							return "Collapse struct pin";
						const auto type = ParsePinType(pin->second.type);
						if (type && IsStructType(*type) &&
							!(node->second.operation == "local" && pin->second.name == "initial") &&
							node->second.operation != "macro_entry" && node->second.operation != "macro_exit")
							return "Expand struct pin";
					}
			return nullptr;
		}

		void ToggleStructPin()
		{
			const auto& node = GraphSource()->nodes.at(selected.node);
			const GraphPinAddress address{graph, selected.node, selected.pin};
			Diagnostic diagnostic;
			if (HasExpandedStructPin(node, selected.pin))
			{
				Status(document->CollapseStructPin(address, diagnostic) ? "Struct pin collapsed" : diagnostic.message);
				SetSelection(selected);
				return;
			}
			const auto type = *ParsePinType(node.pins.at(selected.pin).type);
			const auto id = StructTypeId(type);
			const auto lookup = [id](const Source& source) -> const Member* {
				const auto found = source.members.find(id);
				return found != source.members.end() && found->second.kind == MemberKind::Struct ? &found->second : nullptr;
			};
			const auto* declaration = lookup(document->Current().logic);
			for (const auto& [asset_id, asset] : project_assets.Assets())
				if (!declaration && asset_id != document->Current().logic.id)
					declaration = lookup(asset.source);
			if (!declaration)
			{
				Status("The struct declaration is missing from this project.");
				return;
			}
			const std::map<std::string, std::string> defaults(declared_pin_options.begin(), declared_pin_options.end());
			Status(document->ExpandStructPin(address, id, *declaration, defaults, diagnostic) ?
				"Struct pin expanded" : diagnostic.message);
			SetSelection(selected);
		}

		void SetSelection(GraphCanvas::Hit hit)
		{
			selected = hit;
			canvas.Select(hit);
			if (!built)
				return;
			const auto* pin = FindPin(hit.pin);
			const auto default_value = SelectedPinDefault(hit);
			(void)ui.set_text(inspector,pin ? pin->name + " · " + pin->type : "Select a pin");
			const auto draft = default_drafts.find({graph,hit.node,hit.pin});
			(void)ui.set_text(default_field,default_value ?
				(draft != default_drafts.end() ? draft->second : std::string(*default_value)) : "");
			(void)ui.set_enabled(default_field,default_value.has_value());
			const auto struct_action = StructPinAction(hit);
			(void)ui.set_text(default_button,struct_action ? struct_action :
				default_batch_open ? "Stage default" : "Apply default");
			(void)ui.set_enabled(default_button, struct_action || default_value.has_value());
			const auto* source = GraphSource();
			const auto node = source ? source->nodes.find(hit.node) : std::map<Id, Node>::const_iterator{};
			(void)ui.set_enabled(function_controls[5], functions_open && source &&
				node != source->nodes.end() && node->second.operation == "macro");
			bool show_macro_type = false;
			if (functions_open && pin && hit.pin && source && node != source->nodes.end() &&
				node->second.operation == "macro")
			{
				const auto stable_port = ReadPinReference(*pin, MacroPortKey);
				if (stable_port)
				{
					const auto target = ReadGraphCall(node->second, document->Current().logic.id);
					const Source* asset = target.asset == document->Current().logic.id ? &document->Current().logic :
						project_assets.Find(target.asset) ? &project_assets.Find(target.asset)->source : nullptr;
					std::map<Id, Pin> ports;
					CompileError error;
					if (asset && DescribeMacro(*asset,target.graph,ports,error))
					{
						const auto declaration = ports.find(stable_port);
						show_macro_type = declaration != ports.end() &&
							IsMacroTypeParameter(declaration->second.type) && declaration->second.kind == pin->kind;
					}
				}
			}
			if (macro_pin_type_open != show_macro_type)
			{
				macro_pin_type_open = show_macro_type;
				layout_width = -1;
			}
			for (const auto control : macro_pin_type_controls)
				(void)ui.set_visible(control,show_macro_type);
			if (show_macro_type)
				(void)ui.set_text(macro_pin_type_field,pin->type);
		}

		void RefreshDefaultBatch()
		{
			std::vector<std::string> labels;
			for (const auto& [address,value] : default_drafts)
				labels.push_back("Graph " + std::to_string(address.graph) + " · pin #" + std::to_string(address.pin) +
					" = " + (value.empty() ? "\"\"" : value.substr(0,100)));
			if (labels.empty())
				labels.emplace_back("No staged defaults");
			const auto index = ui.selected_index(default_batch_list);
			const auto next = std::min(index ? index.value() : 0,labels.size()-1);
			(void)ui.set_options(default_batch_list,std::move(labels),next);
			(void)ui.set_enabled(default_batch_controls[3],!default_drafts.empty());
		}

		void ShowDefaultBatch(bool visible)
		{
			if (default_batch_open == visible)
				return;
			if (visible)
			{
				if (!document)
				{
					Status("Open a graph before staging defaults.");
					return;
				}
				ShowFunctions(false);
				ShowSearch(false);
				ShowDiff(false);
				ShowMerge(false);
				ShowRename(false);
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				CloseCondition();
				ShowWatches(false);
#endif
			}
			default_batch_open = visible;
			default_drafts.clear();
			layout_width = -1;
			for (const auto control : default_batch_controls)
				(void)ui.set_visible(control,visible);
			SetSelection(selected);
			if (visible)
			{
				RefreshDefaultBatch();
				Status("Batch defaults · stage each value, then apply the batch.");
			}
			else
				SetSelection(selected);
		}

		void StagePinDefault(std::string value)
		{
			const auto prior = SelectedPinDefault(selected);
			if (!prior)
				return;
			const GraphPinAddress address{graph,selected.node,selected.pin};
			if (value == *prior)
				default_drafts.erase(address);
			else
				default_drafts.insert_or_assign(address,std::move(value));
			RefreshDefaultBatch();
			Status("Staged defaults · " + std::to_string(default_drafts.size()));
		}

		void SelectDefaultDraft(bool remove)
		{
			const auto index = ui.selected_index(default_batch_list);
			if (!document || !index || index.value() >= default_drafts.size())
				return;
			const auto draft = std::next(default_drafts.begin(),index.value());
			const auto address = draft->first;
			if (remove)
			{
				default_drafts.erase(draft);
				RefreshDefaultBatch();
				SetSelection(selected);
				Status("Staged defaults · " + std::to_string(default_drafts.size()));
				return;
			}
			NavigateGraphRecord({{document->Current().logic.id,address.graph},address.node,address.pin},0,{});
			Status("Staged pin #" + std::to_string(address.pin));
		}

		void ApplyDefaultBatch()
		{
			if (!document || default_drafts.empty())
				return;
			Diagnostic diagnostic;
			if (!document->SetDefaults(default_drafts,diagnostic))
			{
				Status(diagnostic.message);
				return;
			}
			const auto count = default_drafts.size();
			ShowDefaultBatch(false);
			Status("Defaults updated · " + std::to_string(count));
		}

		bool CanReplace()
		{
			if (document && document->IsDirty())
			{
				Status("Save your graph or undo your edits before switching files.");
				return false;
			}
			if (play_scene)
			{
				Status("Stop play before switching files.");
				return false;
			}
			return true;
		}

		bool SaveDocument()
		{
			if (!document)
				return false;
			const auto path = ui.text(path_field);
			const fs::path destination = path && !path.value().empty() ?
				fs::path(path.value()) : document->Path();
			if (destination.empty())
			{
				Status("Choose a graph file path before saving.");
				return false;
			}
			Diagnostic diagnostic;
			if (!document->Save(destination, diagnostic))
			{
				Status(diagnostic.message);
				return false;
			}
			Status("Graph saved");
			return true;
		}

		bool CloseDocument(bool discard_changes = false)
		{
			if (!discard_changes && document && document->IsDirty())
			{
				Status("Save or discard graph changes before closing.");
				return false;
			}
			ShowRename(false);
			ShowDefaultBatch(false);
			ShowDiff(false);
			ShowMerge(false);
			ResetSearchResults();
			Stop();
			document.reset();
			project_file.clear();
			project_assets = GraphAssetRegistry{};
			graph = 0;
			selected_member = 0;
			selected = {};
			wire = 0;
			staged_merge.reset();
			canvas.Reset();
			SetPath({});
			RefreshAssets();
			RefreshGraphs();
			RefreshMembers();
			active = false;
			Status("Graph closed");
			return true;
		}

		bool ReadProjectFile(const fs::path& file, GraphAssetRegistry& result)
		{
			Diagnostic diag;
			fs::path problem;
			if (!result.LoadProject(file,problem,diag))
			{
				Status((problem.empty() ? file : problem).filename().string() + " · " +
					(diag.message.empty() ? "Could not open project" : diag.message));
				return false;
			}
			return true;
		}

		bool OpenFile(const fs::path& file)
		{
			if (file.extension() == ".bf" && !project_file.empty())
			{
				std::error_code error;
				const fs::path canonical_file = fs::canonical(file, error);
				if (!error)
				{
					for (const auto& [id, asset] : project_assets.Assets())
					{
						if (asset.file == canonical_file)
							return OpenProjectAsset(id);
					}
				}
			}
			if (!CanReplace())
				return false;
			GraphAssetRegistry index;
			auto logic = file;
			if (file.extension() == ".bfproj")
			{
				if (!ReadProjectFile(file,index))
					return false;
				if (index.Size() != 0)
					logic = index.Assets().begin()->second.file;
			}
			Diagnostic diag;
			std::optional<GraphDocument> opened;
			if (logic.extension() != ".bfproj")
			{
				opened = GraphDocument::Open(logic,diag);
				if (!opened)
				{
					Status(diag.message);
					return false;
				}
			}
			Stop();
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			breakpoints.clear();
			breakpoint_marks_dirty = true;
			CloseCondition();
			ShowWatches(false);
			watches.clear();
			(void)ui.set_text(watch_field,"");
#endif
			project_file = file.extension() == ".bfproj" ? file : fs::path{};
			project_assets = std::move(index);
			ShowDefaultBatch(false);
			ShowRename(false);
			ShowDiff(false);
			ShowMerge(false);
			ResetSearchResults();
			document = std::move(opened);
			graph = 0;
			canvas.Reset();
			SetPath(logic.string());
			RefreshAssets();
			RefreshGraphs();
			RefreshMembers();
			SelectRailPanel(document ? RailPanel::Graph : RailPanel::Project);
			Status(document ? "Opened " + logic.filename().string() : "Project is empty. Create an actor asset.");
			return true;
		}

		bool OpenProjectAsset(Id id)
		{
			const auto* asset = project_assets.Find(id);
			if (!asset || !CanReplace())
				return false;
			Diagnostic diag;
			auto opened = GraphDocument::Open(asset->file,diag);
			if (!opened)
			{
				Status(diag.message);
				return false;
			}
			if (opened->Current().logic.id != id)
			{
				Status("Asset ID changed on disk. Search or open the project again.");
				return false;
			}
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			CloseCondition();
#endif
			ShowDiff(false);
			ShowMerge(false);
			ShowRename(false);
			ShowDefaultBatch(false);
			document = std::move(opened);
			graph = 0;
			canvas.Reset();
			SetPath(asset->file.string());
			RefreshAssets();
			RefreshGraphs();
			RefreshMembers();
			SelectRailPanel(RailPanel::Graph);
			Status("Opened " + document->Current().logic.name);
			return true;
		}

		void OpenAsset()
		{
			const auto choice = ui.selected_index(asset_list);
			if (choice && choice.value() < assets_in_ui.size())
				OpenProjectAsset(assets_in_ui[choice.value()]);
		}

		void ShowSearch(bool visible)
		{
			if (visible)
			{
				ShowDiff(false);
				ShowMerge(false);
				ShowRename(false);
				ShowFunctions(false);
				ShowDefaultBatch(false);
			}
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			if (visible)
			{
				CloseCondition();
				ShowWatches(false);
			}
#endif
			if (search_open != visible)
			{
				search_open = visible;
				layout_width = -1;
				for (const auto control : search_controls)
					(void)ui.set_visible(control,visible);
			}
			if (visible)
				(void)ui.focus(search_field);
		}

		static std::string DescribeChange(const GraphChange& change)
		{
			std::string label(GraphChangeName(change.kind));
			label += " " + std::string(GraphChangeName(change.record));
			const auto& location = change.location;
			const Id subject = change.member ? change.member : location.pin ? location.pin :
				location.node ? location.node : location.function.graph ? location.function.graph : location.function.asset;
			if (change.record == GraphChangeRecord::Edge)
				label += " " + std::to_string(change.edge.source) + " → " + std::to_string(change.edge.destination);
			else
				label += " #" + std::to_string(subject);
			if (change.field != "record")
				label += " · " + change.field;
			if (change.before || change.after)
			{
				label += " · ";
				if (change.before)
					label += change.before->empty() ? "\"\"" : change.before->substr(0,80);
				if (change.before && change.after)
					label += " → ";
				if (change.after)
					label += change.after->empty() ? "\"\"" : change.after->substr(0,80);
			}
			return label;
		}

		void SyncDiff()
		{
			if (!diff_open || !document || !document->Saved())
				return;
			const auto* revision = &document->Current();
			const auto* saved = document->Saved();
			const bool revision_changed = diff_revision != revision || diff_saved != saved;
			if (revision_changed)
			{
				diff_revision = revision;
				diff_saved = saved;
				changes = revision == saved ? std::vector<GraphChange>{} : DiffGraphSources(saved->logic,revision->logic);
				std::vector<std::string> labels;
				for (const auto& change : changes | std::views::take(search_limit))
					labels.push_back(DescribeChange(change));
				if (labels.empty())
					labels.emplace_back("No logic changes");
				(void)ui.set_options(diff_list,std::move(labels));
			}
			if (!revision_changed && diff_graph == graph)
				return;
			diff_graph = graph;
			std::map<Id, bool> nodes;
			if (const auto* active_graph = GraphSource(); active_graph && !changes.empty())
			{
				std::map<Id,Id> pins;
				if (std::ranges::any_of(changes,[&](const auto& change) {
					return change.location.function.graph == graph && change.record == GraphChangeRecord::Edge;
				}))
					for (const auto& [node_id,node] : active_graph->nodes)
						for (const auto& [pin_id,pin] : node.pins)
							pins.emplace(pin_id,node_id);
				for (const auto& change : changes)
				{
					if (change.location.function.graph != graph)
						continue;
					if (change.record == GraphChangeRecord::Graph && change.kind == GraphChangeKind::Added)
					{
						for (const auto& [node_id,node] : active_graph->nodes)
							nodes.insert_or_assign(node_id,true);
					}
					else if (change.record == GraphChangeRecord::Edge)
					{
						for (const auto pin : {change.edge.source,change.edge.destination})
							if (const auto found = pins.find(pin); found != pins.end())
								nodes.try_emplace(found->second,false);
					}
					else if (const auto node = change.location.node; node && active_graph->nodes.contains(node))
					{
						if (change.record == GraphChangeRecord::Node && change.kind == GraphChangeKind::Added)
							nodes.insert_or_assign(node,true);
						else
							nodes.try_emplace(node,false);
					}
				}
			}
			std::vector<GraphCanvas::ChangeMark> marks;
			for (const auto [node,added] : nodes)
				marks.push_back({node,added});
			canvas.SetChanges(marks);
		}

		void ShowDiff(bool visible)
		{
			if (diff_open == visible)
				return;
			if (visible)
			{
				if (!document || !document->Saved())
				{
					Status("Open or save a graph before comparing changes.");
					return;
				}
				ShowSearch(false);
				ShowMerge(false);
				ShowRename(false);
				ShowFunctions(false);
				ShowDefaultBatch(false);
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				ShowWatches(false);
				CloseCondition();
#endif
			}
			diff_open = visible;
			diff_revision = diff_saved = nullptr;
			layout_width = -1;
			for (const auto control : diff_controls)
				(void)ui.set_visible(control,visible);
			if (visible)
			{
				SyncDiff();
				Status("Graph changes · " + std::to_string(changes.size()) +
					(changes.size() > search_limit ? " · showing first " + std::to_string(search_limit) : ""));
			}
			else
			{
				changes.clear();
				canvas.SetChanges({});
			}
		}

		void NavigateGraphRecord(SourceLocation location, Id member, Edge edge)
		{
			if (!document)
				return;
			const auto& source = document->Current().logic;
			if (const auto entry = source.graphs.find(location.function.graph); entry != source.graphs.end())
			{
				const auto& nodes = entry->second.nodes;
				if (edge.source)
				{
					for (const Id pin : {edge.destination,edge.source})
					{
						const auto endpoint = std::ranges::find_if(nodes,[&](const auto& item) { return item.second.pins.contains(pin); });
						if (endpoint != nodes.end())
						{
							location.node = endpoint->first;
							location.pin = pin;
							break;
						}
					}
				}
				else if (location.node)
				{
					const auto node = nodes.find(location.node);
					if (node == nodes.end())
						location.node = location.pin = 0;
					else if (location.pin && !node->second.pins.contains(location.pin))
						location.pin = 0;
				}
				preview = false;
				FocusLocation(location);
			}
			else if (member && source.members.contains(member))
			{
				selected_member = member;
				RefreshMembers();
			}
		}

		void GoToChange()
		{
			const auto index = ui.selected_index(diff_list);
			if (!index || index.value() >= changes.size())
				return;
			const auto change = changes[index.value()];
			NavigateGraphRecord(change.location,change.member,change.edge);
			Status(DescribeChange(change));
		}

		void ResetMerge()
		{
			staged_merge.reset();
			(void)ui.set_options(merge_list,{"Preview a merge"});
			(void)ui.set_enabled(merge_actions.back(),false);
		}

		void ShowMerge(bool visible)
		{
			if (merge_open == visible)
				return;
			if (visible)
			{
				if (!document)
				{
					Status("Open the working graph before merging.");
					return;
				}
				ShowSearch(false);
				ShowDiff(false);
				ShowRename(false);
				ShowFunctions(false);
				ShowDefaultBatch(false);
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				CloseCondition();
				ShowWatches(false);
#endif
			}
			merge_open = visible;
			layout_width = -1;
			ResetMerge();
			for (const auto control : merge_inputs)
				(void)ui.set_visible(control,visible);
			for (const auto control : merge_actions)
				(void)ui.set_visible(control,visible);
			if (visible)
			{
				(void)ui.focus(merge_base);
				Status("Enter the common base and incoming graph paths.");
			}
		}

		static std::string DescribeConflict(const GraphMergeConflict& conflict)
		{
			const auto& where = conflict.location;
			std::string text(GraphChangeName(conflict.record));
			if (conflict.edge.source)
				text += " " + std::to_string(conflict.edge.source) + " → " + std::to_string(conflict.edge.destination);
			else
			{
				const Id id = conflict.member ? conflict.member : where.pin ? where.pin : where.node ? where.node :
					where.function.graph ? where.function.graph : where.function.asset;
				text += " #" + std::to_string(id);
			}
			text += " · " + conflict.field;
			if (conflict.can_choose_side)
			{
				const auto value = [](const std::optional<std::string>& item) {
					return item ? (item->empty() ? std::string("\"\"") : item->substr(0,64)) : std::string("absent");
				};
				text += " · base " + value(conflict.base) + " | ours " + value(conflict.ours) +
					" | incoming " + value(conflict.theirs);
			}
			else
				text += " · " + conflict.reason;
			return text;
		}

		void EvaluateMerge(std::size_t selected_index = 0)
		{
			auto& stage = *staged_merge;
			std::vector<StagedMerge::Choice> choices;
			const auto resolve = [&](const GraphMergeConflict& conflict) {
				const auto found = std::ranges::find_if(stage.choices,[&](const auto& choice) {
					return choice.conflict.SameField(conflict);
				});
				const auto preference = found == stage.choices.end() ? GraphMergePreference::None : found->preference;
				choices.push_back({conflict,preference});
				return preference;
			};
			auto result = MergeGraphSources(stage.base.logic,stage.working->logic,stage.incoming.logic,
				GraphMergePreference::None,resolve);
			stage.candidate.reset();
			if (result.source)
			{
				auto positions = MergeGraphLayouts(*result.source,{stage.base.logic,stage.base.layout},
					{stage.working->logic,stage.working->layout},{stage.incoming.logic,stage.incoming.layout},resolve);
				if (positions.layout)
					stage.candidate.emplace(GraphRevision{std::move(*result.source),std::move(*positions.layout)});
				result.conflicts = std::move(positions.conflicts);
			}
			stage.choices = std::move(choices);
			stage.structural.clear();
			for (auto& item : result.conflicts)
				if (!item.can_choose_side && !item.can_drop_connection)
					stage.structural.push_back(std::move(item));
			std::vector<std::string> labels;
			for (const auto& choice : stage.choices)
			{
				const char* prefix = choice.preference == GraphMergePreference::Ours ? "Ours · " :
					choice.preference == GraphMergePreference::Theirs ? "Incoming · " :
					choice.preference == GraphMergePreference::DropConnection ? "Dropped · " : "Unresolved · ";
				labels.push_back(prefix + DescribeConflict(choice.conflict));
			}
			for (const auto& item : stage.structural)
				labels.push_back(DescribeConflict(item));
			if (labels.empty())
				labels.emplace_back("No conflicts");
			const auto index = std::min(selected_index, labels.size()-1);
			(void)ui.set_options(merge_list,std::move(labels),index);
			(void)ui.set_enabled(merge_actions.back(),stage.candidate.has_value());
			Status(stage.candidate ? "Merge ready · Apply merge to update the working graph" :
				"Merge conflicts · " + std::to_string(result.conflicts.size()));
		}

		void PreviewGraphMerge()
		{
			ResetMerge();
			const auto base_path = ui.text(merge_base);
			const auto incoming_path = ui.text(merge_incoming);
			if (!document || !base_path || !incoming_path || base_path.value().empty() || incoming_path.value().empty())
			{
				Status("Enter both the base and incoming graph paths.");
				return;
			}
			Diagnostic diagnostic;
			const auto base = GraphDocument::Open(base_path.value(),diagnostic);
			if (!base)
			{
				Status("Base graph · " + diagnostic.message);
				return;
			}
			const auto incoming = GraphDocument::Open(incoming_path.value(),diagnostic);
			if (!incoming)
			{
				Status("Incoming graph · " + diagnostic.message);
				return;
			}
			staged_merge.emplace(StagedMerge{document->Snapshot(),base->Current(),incoming->Current(),
				base_path.value(),incoming_path.value()});
			EvaluateMerge();
		}

		bool CheckMergePreview()
		{
			if (!staged_merge || !document)
				return false;
			const auto base = ui.text(merge_base);
			const auto incoming = ui.text(merge_incoming);
			if (document->Snapshot() != staged_merge->working || !base || !incoming ||
				base.value() != staged_merge->base_path || incoming.value() != staged_merge->incoming_path)
			{
				ResetMerge();
				Status("Merge inputs changed · preview again.");
				return false;
			}
			return true;
		}

		void ChooseMergeResolution(GraphMergePreference preference)
		{
			if (!CheckMergePreview())
				return;
			const auto index = ui.selected_index(merge_list);
			auto& stage = *staged_merge;
			const bool drop = preference == GraphMergePreference::DropConnection;
			if (!index || index.value() >= stage.choices.size() ||
				!(drop ? stage.choices[index.value()].conflict.can_drop_connection : stage.choices[index.value()].conflict.can_choose_side))
			{
				Status(drop ? "Select a wire with invalid endpoints." : "Select a conflict that offers a choice of sides.");
				return;
			}
			auto& choice = stage.choices[index.value()];
			choice.preference = drop && choice.preference == preference ? GraphMergePreference::None : preference;
			EvaluateMerge(index.value());
		}

		void GoToMergeConflict()
		{
			if (!CheckMergePreview())
				return;
			const auto index = ui.selected_index(merge_list);
			if (!index)
				return;
			const auto& stage = *staged_merge;
			const auto selected_index = index.value();
			const GraphMergeConflict* conflict = nullptr;
			if (selected_index < stage.choices.size())
				conflict = &stage.choices[selected_index].conflict;
			else if (selected_index - stage.choices.size() < stage.structural.size())
				conflict = &stage.structural[selected_index-stage.choices.size()];
			if (conflict)
			{
				NavigateGraphRecord(conflict->location,conflict->member,conflict->edge);
				Status(DescribeConflict(*conflict));
			}
		}

		void ApplyGraphMerge()
		{
			if (!CheckMergePreview() || !staged_merge->candidate)
				return;
			Diagnostic diagnostic;
			if (!document->ApplyMergedRevision(*staged_merge->candidate,diagnostic))
			{
				Status(diagnostic.message);
				return;
			}
			const bool changed = document->Snapshot() != staged_merge->working;
			ShowMerge(false);
			RefreshGraphs();
			RefreshMembers();
			Status(changed ? "Merge applied · save to write the working asset" : "Merge matches the working graph");
		}

		void ResetSearchResults()
		{
			search_hits.clear();
			if (built)
				(void)ui.set_options(search_list,{"Search results"});
		}

		void Search(Action command)
		{
			ResetSearchResults();
			std::optional<GraphSymbol> symbol;
			if (command == Action::SearchText)
			{
				const auto text = ui.text(search_field);
				if (!text || text.value().empty())
				{
					Status("Enter text to search.");
					return;
				}
				// The UI returns an owned string. Keep it through the search.
				RunSearch(text.value(), {});
				return;
			}
			if (!document)
			{
				Status("Open a graph asset before looking up references.");
				return;
			}
			const Id asset = document->Current().logic.id;
			if (command == Action::SearchMember && selected_member)
				symbol = GraphSymbol{GraphSymbolKind::Member,asset,selected_member};
			if (command == Action::SearchGraph && graph)
			{
				FunctionId target{asset,graph};
				if (const auto* source = GraphSource())
					if (const auto node = source->nodes.find(selected.node);
						node != source->nodes.end() &&
						(node->second.operation == "call" || node->second.operation == "try_call"))
						target = ReadGraphCall(node->second,asset);
				if (target.asset && target.graph)
					symbol = GraphSymbol{GraphSymbolKind::Graph,target.asset,target.graph};
			}
			if (!symbol)
			{
				Status("Select a graph, a valid call, or a class member first.");
				return;
			}
			RunSearch({},symbol);
		}

		void RunSearch(std::string_view query, std::optional<GraphSymbol> symbol)
		{
			if (!project_file.empty())
			{
				GraphAssetRegistry refreshed;
				if (!ReadProjectFile(project_file,refreshed))
					return;
				project_assets = std::move(refreshed);
				RefreshAssets();
			}
			std::vector<std::string> labels;
			const auto collect = [&](const Source& source)
			{
				for (auto& hit : symbol ? FindGraphReferences(source,*symbol,search_limit - search_hits.size()) :
					FindGraphText(source,query,search_limit - search_hits.size()))
				{
					const auto scope = source.graphs.find(hit.location.function.graph);
					std::string label = source.name;
					if (scope != source.graphs.end())
						label += " / " + scope->second.name;
					if (hit.kind != GraphHitKind::Asset && hit.kind != GraphHitKind::Graph)
						label += " · " + hit.label;
					if (hit.location.node)
						label += " #" + std::to_string(hit.location.node);
					if (hit.location.pin)
						label += "/" + std::to_string(hit.location.pin);
					labels.push_back(std::move(label));
					search_hits.push_back(std::move(hit));
				}
			};
			if (document)
				collect(document->Current().logic);
			for (const auto& [id, asset] : project_assets.Assets())
			{
				if (search_hits.size() == search_limit)
					break;
				if (!document || id != document->Current().logic.id)
					collect(asset.source);
			}
			if (labels.empty())
				labels.emplace_back("No matches");
			(void)ui.set_options(search_list,std::move(labels));
			Status("Search results · " + std::to_string(search_hits.size()) +
				(search_hits.size() == search_limit ? " shown · narrow the search for more" : ""));
		}

		void OpenSearchHit()
		{
			const auto choice = ui.selected_index(search_list);
			if (!choice || choice.value() >= search_hits.size())
				return;
			const auto& hit = search_hits[choice.value()];
			const auto& location = hit.location;
			if ((!document || document->Current().logic.id != location.function.asset) &&
				!OpenProjectAsset(location.function.asset))
				return;
			const auto& source = document->Current().logic;
			if (location.function.graph)
			{
				const auto graph_match = source.graphs.find(location.function.graph);
				bool exists = graph_match != source.graphs.end();
				if (exists && location.node)
				{
					const auto node = graph_match->second.nodes.find(location.node);
					exists = node != graph_match->second.nodes.end() &&
						(!location.pin || node->second.pins.contains(location.pin));
				}
				if (!exists)
				{
					Status("Search result changed · search again.");
					return;
				}
				preview = false;
				FocusLocation(location);
			}
			else if (hit.member)
			{
				if (std::find(members_in_ui.begin(),members_in_ui.end(),hit.member) == members_in_ui.end())
				{
					Status("Search result is not an editable class variable.");
					return;
				}
				selected_member = hit.member;
				RefreshMembers();
			}
			Status("Opened search result · " + hit.label);
		}

		void CreateFile(const fs::path& file)
		{
			if (!CanReplace())
				return;
			if (file.extension() != ".bf")
			{
				Status("Enter a .bf path for the new actor asset.");
				return;
			}
			Diagnostic diag;
			Source source;
			source.id = wi::gameplay::StableId(fs::absolute(file).lexically_normal().string());
			source.name = file.stem().string();
			auto created = GraphDocument::Create(std::move(source),diag);
			if (!created || !created->AddGraph(created->NewId(),GraphKind::Event,"Start",diag) ||
				!created->Save(file,diag))
			{
				Status(diag.message);
				return;
			}
			Stop();
			ShowDiff(false);
			ShowMerge(false);
			ShowRename(false);
			ShowDefaultBatch(false);
			ResetSearchResults();
			document = std::move(created);
			if (!project_file.empty())
				ReadProjectFile(project_file,project_assets);
			RefreshAssets();
			RefreshGraphs();
			RefreshMembers();
			Status("Actor asset created. Add entry and return nodes.");
		}

		const Member* SelectedVariable(Id& id) const
		{
			id = 0;
			if (!document)
				return nullptr;
			const auto& members = document->Current().logic.members;
			if (selected_member != 0)
			{
				const auto found = members.find(selected_member);
				if (found != members.end() && found->second.kind == MemberKind::Variable)
				{
					id = found->first;
					return &found->second;
				}
			}
			const auto found = std::find_if(members.begin(),members.end(),
				[](const auto& entry) { return entry.second.kind == MemberKind::Variable; });
			if (found == members.end())
				return nullptr;
			id = found->first;
			return &found->second;
		}

		void AddNode()
		{
			const auto choice = ui.selected_index(node_list);
			const auto* current = GraphSource();
			if (!choice || choice.value() >= palette.size() + struct_node_options.size() || !current)
				return;
			Node node;
			const auto* struct_node = choice.value() < palette.size() ? nullptr :
				&struct_node_options[choice.value() - palette.size()];
			node.operation = struct_node ? (struct_node->kind == StructNodeOption::Kind::Make ? "make_struct" :
				struct_node->kind == StructNodeOption::Kind::Replace ? "struct_with" : "struct_get") :
				palette[choice.value()];
			const auto id = document->NewId();
			const auto add = [&](PinKind kind,const char* name,const char* type = "",const char* value = "")
			{
				node.pins.emplace(document->NewId(), Pin{kind,name,type,value,{}});
			};
			using enum PinKind;
			const auto selection = ui.selected_index(scalar_type_list);
			const auto selected_type = selection ? selection.value() : 0;
			const auto declared_index = selected_type >= scalar_types.size() ? selected_type - scalar_types.size() :
				declared_pin_options.size();
			const auto* type_option = declared_index < declared_pin_options.size() ? &declared_pin_options[declared_index] : nullptr;
			const char* scalar_type = type_option ? type_option->first.c_str() :
				selected_type < scalar_types.size() ? scalar_types[selected_type] : scalar_types.front();
			const bool wildcard = IsMacroTypeParameter(scalar_type);
			const auto selected_scalar = ParsePinType(scalar_type).value_or(ValueType::I32);
			const char* zero = type_option ? type_option->second.c_str() :
				selected_scalar == ValueType::String ? "" : selected_scalar == ValueType::Bool ? "false" :
				IsObjectType(selected_scalar) ? "null" : "0";
			const auto exec = [&] { add(ExecIn,"in"); add(ExecOut,"then"); };
			const auto& op = node.operation;
			if (struct_node)
			{
				const auto type = TypeName(struct_node->type);
				const auto field_input = [&](const std::string& name, ValueType value_type) {
					const auto field_type = TypeName(value_type);
					const auto declared_default = std::ranges::find_if(declared_pin_options, [&](const auto& option) {
						return option.first == field_type;
					});
					const char* initial = declared_default != declared_pin_options.end() ?
						declared_default->second.c_str() : value_type == ValueType::String ? "" :
						value_type == ValueType::Bool ? "false" : IsObjectType(value_type) ? "null" : "0";
					add(DataIn, name.c_str(), field_type.c_str(), initial);
				};
				if (struct_node->kind == StructNodeOption::Kind::Make)
				{
					for (const auto& field : struct_node->pins)
						field_input("field_" + std::to_string(field.id), field.type);
					add(DataOut, "value", type.c_str());
				}
				else
				{
					const auto& field = struct_node->pins.front();
					node.metadata["field"] = std::to_string(field.id);
					add(DataIn, "input", type.c_str());
					if (struct_node->kind == StructNodeOption::Kind::Replace)
					{
						field_input("replacement", field.type);
						add(DataOut, "value", type.c_str());
					}
					else
						add(DataOut, "value", TypeName(field.type).c_str());
				}
			}
			else if (op == "entry") add(ExecOut,"then");
			else if (op == "return")
			{
				add(ExecIn,"in");
				if (current->kind == GraphKind::Function)
					add(DataIn,"value",scalar_type,zero);
			}
			else if (op == "branch")
			{
				add(ExecIn,"in"); add(DataIn,"condition","bool","true");
				add(ExecOut,"true"); add(ExecOut,"false");
			}
			else if (op == "local")
			{
				std::string type = scalar_type, initial = zero;
				Id member_id = 0;
				if (const auto* member = SelectedVariable(member_id))
				{
					if (ParsePinType(member->type))
					{
						type = member->type;
						initial = member->default_value;
					}
				}
				add(DataIn,"initial",type.c_str(),initial.c_str());
				add(DataOut,"value",type.c_str());
			}
			else if (op == "try convert")
			{
				const auto target = current->nodes.find(selected.node);
				if (target == current->nodes.end() || target->second.operation != "local")
				{
					Status("Select a result local before adding try convert.");
					return;
				}
				const auto result = std::ranges::find_if(target->second.pins,[](const auto& item) {
					return item.second.kind == DataOut && item.second.name == "value";
				});
				const auto destination = result == target->second.pins.end() ? std::nullopt :
					ParseScalarType(result->second.type);
				if (!destination || wildcard || !CanConvertNumeric(selected_scalar, *destination))
				{
					Status("Choose an input type different from the numeric result local.");
					return;
				}
				node.operation = "try_convert";
				node.metadata["result"] = std::to_string(target->first);
				add(ExecIn,"in");
				add(DataIn,"input",scalar_type,"0");
				add(ExecOut,"success");
				add(ExecOut,"failure");
			}
			else if (std::string_view destination = palette[choice.value()]; destination.starts_with("convert to "))
			{
				destination.remove_prefix(std::string_view("convert to ").size());
				if (wildcard || !CanConvertNumeric(selected_scalar, *ParseScalarType(destination)))
				{
					Status("Choose a source type different from the conversion output.");
					return;
				}
				node.operation = "convert";
				add(DataIn,"input",scalar_type,"0");
				add(DataOut,"value",destination.data());
			}
			else if (op == "store")
			{
				const auto local = std::find_if(current->nodes.begin(),current->nodes.end(),[](const auto& entry)
				{
					return entry.second.operation == "local";
				});
				if (local == current->nodes.end())
				{
					Status("Add a local before creating a store.");
					return;
				}
				const auto output = std::ranges::find_if(local->second.pins,[](const auto& item) {
					return item.second.kind == DataOut;
				});
				if (output == local->second.pins.end() ||
					(!ParsePinType(output->second.type) && !IsMacroTypeParameter(output->second.type)))
				{
					Status("The referenced local needs a supported data output.");
					return;
				}
				const auto& type = output->second.type;
				const auto declared_default = std::ranges::find_if(declared_pin_options, [&](const auto& option) {
					return option.first == type;
				});
				exec();
				add(DataIn,"value",type.c_str(), declared_default != declared_pin_options.end() ? declared_default->second.c_str() :
						type == "string" ? "" : type == "bool" ? "false" :
						(type == "object" || type == "strong_object") ? "null" : "0");
				node.metadata["local"] = std::to_string(local->first);
			}
			else if (op == "native" || op == "try_native" || op == "property_get" || op == "property_set")
			{
				const auto native_choice = ui.selected_index(native_member_list);
				if (!native_choice || native_choice.value() >= native_member_options.size())
				{
					Status("Select a registered native function or property first.");
					return;
				}
				const auto& option = native_member_options[native_choice.value()];
				const bool function_option = option.kind == NativeMemberOption::Kind::Function;
				if ((op == "native" || op == "try_native") != function_option)
				{
					Status((op == "native" || op == "try_native") ? "Choose a registered function for a native call." :
						"Choose a registered property for property access.");
					return;
				}
				const auto find_result_local = [&](std::string_view result_type) {
					return std::ranges::find_if(current->nodes, [&](const auto& entry) {
						if (entry.second.operation != "local")
							return false;
						return std::ranges::any_of(entry.second.pins, [&](const auto& pin) {
							return pin.second.kind == DataOut && pin.second.name == "value" &&
								pin.second.type == result_type;
						});
					});
				};
				if (op == "native" || op == "try_native")
				{
					const auto* function = registry.FindFunction(option.type, option.member);
					if (!function)
					{
						Status("The selected native function is no longer registered.");
						RefreshNativeMembers();
						return;
					}
					for (std::size_t i = 0; i < function->parameters.size(); ++i)
					{
						const auto value_type = ScriptPropertyValueType(function->parameters[i]);
						if (!value_type)
						{
							Status("The selected native function has an unsupported argument type.");
							return;
						}
						const std::string pin_type = TypeName(*value_type);
						const std::string pin_name = "arg" + std::to_string(i);
						const std::string default_value = *value_type == ValueType::Bool ? "false" :
							*value_type == ValueType::String ? "" : IsObjectType(*value_type) ? "null" : "0";
						add(DataIn, pin_name.c_str(), pin_type.c_str(), default_value.c_str());
					}
					if (function->has_result)
					{
						const auto value_type = ScriptPropertyValueType(function->result_type);
						if (!value_type || *value_type == ValueType::Void)
						{
							Status("The selected native function has an unsupported result type.");
							return;
						}
						const std::string result_type = TypeName(*value_type);
					const auto local = find_result_local(result_type);
					if (local == current->nodes.end())
					{
						Status("Add a local of type " + result_type + " before adding this native call.");
						return;
					}
						node.metadata["result"] = std::to_string(local->first);
				}
			}
				else
				{
					const auto* property = registry.FindProperty(option.type, option.member);
					if (!property)
					{
						Status("The selected native property is no longer registered.");
						RefreshNativeMembers();
						return;
					}
					const auto value_type = ScriptPropertyValueType(property->type);
					if (!value_type || *value_type == ValueType::Void)
					{
						Status("The selected native property has an unsupported value type.");
						return;
					}
					const std::string pin_type = TypeName(*value_type);
					if (op == "property_get")
					{
						const auto local = find_result_local(pin_type);
						if (local == current->nodes.end())
						{
							Status("Add a local of type " + pin_type + " before reading this property.");
							return;
						}
						node.metadata["result"] = std::to_string(local->first);
					}
					else
					{
						const std::string default_value = *value_type == ValueType::Bool ? "false" : "0";
						add(DataIn, "arg0", pin_type.c_str(), default_value.c_str());
					}
				}
				if (op == "try_native")
				{
					add(ExecIn, "in");
					add(ExecOut, "success");
					add(ExecOut, "failure");
				}
				else
					exec();
				node.metadata["type"] = std::to_string(option.type);
				node.metadata["member"] = std::to_string(option.member);
			}
			else if (op == "member_get" || op == "member_set")
			{
				Id member_id = 0;
				const auto* value = SelectedVariable(member_id);
				if (value == nullptr)
				{
					Status("Declare a class variable in the source asset before adding member access.");
					return;
				}
				if (op == "member_get")
				{
					const auto result = std::find_if(current->nodes.begin(),current->nodes.end(),
						[&](const auto& entry)
						{
							if (entry.second.operation != "local") return false;
							return std::any_of(entry.second.pins.begin(),entry.second.pins.end(),
								[&](const auto& pin) { return pin.second.kind == DataOut && pin.second.type == value->type; });
						});
					if (result == current->nodes.end())
					{
						Status("Add a local matching the class variable type before adding a read node.");
						return;
					}
					node.metadata["result"] = std::to_string(result->first);
				}
				else
				{
					add(ExecIn,"in");
					add(DataIn,"arg0",value->type.c_str(),value->default_value.c_str());
					add(ExecOut,"then");
				}
				if (op == "member_get")
					exec();
				node.metadata["member"] = std::to_string(member_id);
			}
			else if (op == "string_concat")
			{
				add(DataIn,"left","string");
				add(DataIn,"right","string");
				add(DataOut,"value","string");
			}
			else if (op == "string_byte_length")
			{
				add(DataIn,"input","string");
				add(DataOut,"value","i32");
			}
			else
			{
				const bool shift = op == "shift_left" || op == "shift_right";
				const bool bits = shift || op.starts_with("bit_");
				const bool logical = op.starts_with("bool_");
				const bool equality = op == "equal" || op == "not_equal";
				const bool ordered = op == "less" || op == "less_equal" || op == "greater" || op == "greater_equal";
				if (bits && !IsInteger(selected_scalar))
				{
					Status("Choose an integer type for the bitwise node.");
					return;
				}
				if (op == "remainder" && !IsInteger(selected_scalar))
				{
					Status("Choose an integer type for remainder.");
					return;
				}
				if (op == "negate" && !CanNegate(selected_scalar))
				{
					Status("Choose a signed integer or floating-point type for negate.");
					return;
				}
				if (IsStructType(selected_scalar) || (!IsNumeric(selected_scalar) && !logical && !equality))
				{
					Status("Choose a numeric type for this node.");
					return;
				}
				const char* operand_type = logical ? "bool" : scalar_type;
				const bool boolean_operand = logical || selected_scalar == ValueType::Bool;
				const char* left = boolean_operand ? "false" : zero;
				const char* right = boolean_operand ? "true" : type_option ? type_option->second.c_str() :
					selected_scalar == ValueType::String ? "" : "1";
				if (op == "bit_not" || op == "bool_not" || op == "negate")
					add(DataIn,"input",operand_type,left);
				else
				{
					add(DataIn,"left",operand_type,left);
					add(DataIn,"right",shift ? "i32" : operand_type,right);
				}
				add(DataOut,"value",equality || ordered || logical ? "bool" : operand_type);
			}
			const auto point = canvas.ToGraph({60+float(current->nodes.size()%4)*224,115+float(current->nodes.size()/4)*140});
			Diagnostic diag;
			if (document->AddNode(graph,id,std::move(node),{std::llround(point.x*1024),std::llround(point.y*1024)},diag))
				SetSelection({id,0});
			else
				Status(diag.message);
		}

		void ApplyWire(Id a,Id b)
		{
			const auto* from = FindPin(a);
			const auto* to = FindPin(b);
			if (!from || !to || a == b)
				return;
			if (!IsOutput(from->kind))
			{
				std::swap(a,b);
				std::swap(from,to);
			}
			if (!CanConnectPinTypes(from->type,to->type))
			{
				Status("Pins have incompatible types.");
				return;
			}
			Diagnostic diag;
			const auto* source = GraphSource();
			const auto attached = std::find_if(source->edges.begin(),source->edges.end(),
				[&](auto e) { return e.source == a && e.destination == b; });
			const bool ok = attached == source->edges.end() ? document->Connect(graph,a,b,diag) :
				document->Disconnect(graph,{a,b},diag);
			Status(ok ? "Wire updated" : diag.message);
		}

#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
		void SelectDebugMode()
		{
			const auto index = ui.selected_index(debug_mode_list);
			if (play_scene || !index || index.value() >= debug_modes.size() || debug_mode == debug_modes[index.value()])
				return;
			debug_mode = debug_modes[index.value()];
			breakpoint_marks_dirty = true;
			CloseCondition();
			debug.reset();
			compiled_source.reset();
			Status("Debug mode changed · compile before playing");
		}
#endif

#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
		std::optional<BreakpointKey> SelectedBreakpoint()
		{
			if (debug_mode == DebugMode::NativeOnly)
			{
				Status("Select Hybrid or Interpreted only to use breakpoints.");
				return std::nullopt;
			}
			const auto* source = GraphSource();
			if (!source || !source->nodes.contains(selected.node))
			{
				Status("Select a graph node before setting a breakpoint.");
				return std::nullopt;
			}
			return BreakpointKey{{document->Current().logic.id,graph},selected.node};
		}

		void SaveBreakpoint(BreakpointKey key, std::optional<DebugCondition> condition, std::string expression)
		{
			breakpoints.insert_or_assign(key,BreakpointSetting{condition,std::move(expression)});
			breakpoint_marks_dirty = true;
			if (debug)
				debug->SetBreakpoint(key.first,key.second,true,condition);
		}

		void ToggleBreakpoint()
		{
			const auto key = SelectedBreakpoint();
			if (!key)
				return;
			const bool enabled = !breakpoints.erase(*key);
			if (enabled)
				SaveBreakpoint(*key,{},{});
			else
			{
				breakpoint_marks_dirty = true;
				if (debug)
					debug->SetBreakpoint(key->first,key->second,false);
			}
			Status(std::string(enabled ? "Breakpoint set · " : "Breakpoint removed · ") +
				std::to_string(graph) + "/" + std::to_string(selected.node));
		}

		void ShowCondition()
		{
			const auto key = SelectedBreakpoint();
			if (!key)
				return;
			ShowSearch(false);
			ShowDiff(false);
			ShowMerge(false);
			ShowRename(false);
			ShowFunctions(false);
			ShowDefaultBatch(false);
			ShowWatches(false);
			editing_breakpoint = *key;
			layout_width = -1;
			const auto found = breakpoints.find(*key);
			(void)ui.set_text(condition_title,"Breakpoint " + std::to_string(graph) + "/" + std::to_string(selected.node));
			(void)ui.set_text(condition_field,found == breakpoints.end() ? "" : found->second.expression);
			for (const auto control : condition_controls)
				(void)ui.set_visible(control,true);
			(void)ui.focus(condition_field);
			Status("Condition: arg0:i32=3 or local0:f32=0. Leave empty for an unconditional breakpoint.");
		}

		void CloseCondition()
		{
			if (!editing_breakpoint)
				return;
			editing_breakpoint.reset();
			layout_width = -1;
			for (const auto control : condition_controls)
				(void)ui.set_visible(control,false);
		}

		void ApplyCondition()
		{
			const auto text = ui.text(condition_field);
			if (!editing_breakpoint || !text)
				return;
			const auto& [id,node] = *editing_breakpoint;
			if (!document || document->Current().logic.id != id.asset)
			{
				CloseCondition();
				Status("Open the breakpoint's asset before applying the condition.");
				return;
			}
			const auto source = document->Current().logic.graphs.find(id.graph);
			if (source == document->Current().logic.graphs.end() || !source->second.nodes.contains(node))
			{
				CloseCondition();
				Status("Breakpoint node no longer exists.");
				return;
			}
			const auto condition = ParseBreakpointCondition(text.value());
			if (!text.value().empty() && !condition)
			{
				Status("Invalid condition. Use arg0:i32=3 or local0:f32=0.");
				return;
			}
			SaveBreakpoint(*editing_breakpoint,condition,text.value());
			CloseCondition();
			Status(condition ? "Conditional breakpoint set" : "Unconditional breakpoint set");
		}

		void RefreshBreakpointMarks()
		{
			const FunctionId visible = document && debug_mode != DebugMode::NativeOnly ?
				FunctionId{document->Current().logic.id,graph} : FunctionId{};
			if (!breakpoint_marks_dirty && breakpoint_mark_graph == visible)
				return;
			breakpoint_mark_graph = visible;
			breakpoint_marks_dirty = false;
			std::vector<GraphCanvas::BreakpointMark> marks;
			for (auto it = breakpoints.lower_bound({visible,0}); it != breakpoints.end() && it->first.first == visible; ++it)
				marks.push_back({it->first.second,it->second.condition.has_value()});
			canvas.SetBreakpoints(marks);
		}

		static std::string WatchName(DebugWatch watch)
		{
			if (const auto* frame = std::get_if<DebugFrameWatch>(&watch))
			{
				auto name = frame->frame_from_top == 0 ? std::string{} : std::to_string(frame->frame_from_top) + ".";
				name += frame->slot.kind == DebugSlot::Kind::Parameter ? "arg" : "local";
				return name + std::to_string(frame->slot.index);
			}
			const auto actor = std::get<DebugActorWatch>(watch);
			return std::string(actor.kind == DebugActorWatch::Kind::ScriptField ? "self.field." : "self.native.") +
				std::to_string(actor.member);
		}

		void WriteDebugValue(std::ostream& output, ValueType type, Scalar value,
			const std::optional<std::string>& owned_text = {}, std::span<const DebugStructField> owned_fields = {}) const
		{
			if (type == ValueType::Bool)
				output << (value ? "true" : "false");
			else if (type == ValueType::F32)
				output << DecodeF32(value);
			else if (type == ValueType::F64)
				output << std::setprecision(std::numeric_limits<double>::max_digits10) << DecodeF64(value);
			else if (type == ValueType::U32)
				output << DecodeU32(value);
			else if (type == ValueType::U64 || IsEnumType(type))
				output << DecodeU64(value);
			else if (type == ValueType::String)
			{
				if (owned_text)
					output << std::quoted(*owned_text);
				else if (const auto text = debug->ReadPausedString(value))
					output << std::quoted(*text);
				else
					output << "(unavailable)";
			}
			else if (IsObjectType(type))
			{
				if (owned_text)
					output << *owned_text;
				else if (value == 0)
					output << "null";
				else
					output << "object token " << DecodeU64(value);
			}
			else if (IsStructType(type))
			{
				output << TypeName(type) << " {";
				const auto field = [&](bool first, Id id, ValueType leaf_type, Scalar leaf_value,
					const std::optional<std::string>& text = {}, std::span<const DebugStructField> children = {}) {
					output << (first ? "" : ", ") << '#' << id << ' ' << TypeName(leaf_type) << " = ";
					WriteDebugValue(output, leaf_type, leaf_value, text, children);
				};
				if (!owned_fields.empty())
				{
					for (const auto& leaf : owned_fields)
						field(&leaf == owned_fields.data(), leaf.id, leaf.type, leaf.value, leaf.text, leaf.fields);
				}
				else
				{
					const auto borrowed = debug->ReadPausedStruct(type, value);
					if (borrowed.empty())
						output << "unavailable";
					for (const auto& leaf : borrowed)
						field(&leaf == borrowed.data(), leaf.id, leaf.type, leaf.value);
				}
				output << '}';
			}
			else
				output << value;
		}

		void RefreshWatches(std::optional<std::size_t> selection = std::nullopt)
		{
			if (!watches_open)
				return;
			const auto previous = ui.selected_index(watch_list);
			const auto selected_watch = selection.value_or(previous ? previous.value() : 0);
			std::vector<std::string> rows;
			const bool paused = debug && debug->Paused();
			for (const auto watch : watches)
			{
				std::ostringstream row;
				row << WatchName(watch) << " = ";
				const auto value = paused ? debug->InspectWatch(watch,world.get()) : std::nullopt;
				if (value)
					WriteDebugValue(row,value->type,value->value,value->text,value->fields);
				else
					row << (paused ? "unavailable" : "pause to inspect");
				rows.push_back(row.str());
			}
			if (rows.empty())
				rows.emplace_back("No watches");
			else if (paused)
			{
				std::string report = "[BitForge Scripting] Watches";
				for (const auto& row : rows)
					report += "\n  " + row;
				wi::backlog::post(report);
			}
			const auto choice = std::min(selected_watch,rows.size()-1);
			(void)ui.set_options(watch_list,std::move(rows),choice);
		}

		void ShowWatches(bool visible)
		{
			if (watches_open == visible)
				return;
			if (visible)
			{
				CloseCondition();
				ShowSearch(false);
				ShowDiff(false);
				ShowMerge(false);
				ShowRename(false);
				ShowFunctions(false);
				ShowDefaultBatch(false);
			}
			watches_open = visible;
			layout_width = -1;
			for (const auto control : watch_controls)
				(void)ui.set_visible(control,visible);
			if (visible)
			{
				RefreshWatches();
				(void)ui.focus(watch_field);
				Status("Watches · enter local0, arg0, or 1.local0 for a caller.");
			}
		}

		void AddWatch()
		{
			const auto text = ui.text(watch_field);
			const auto watch = text ? ParseDebugWatch(text.value()) : std::nullopt;
			if (!watch)
			{
				Status("Invalid watch. Use a frame slot or an actor field from Inspect actor.");
				return;
			}
			const auto found = std::ranges::find(watches,*watch);
			if (found != watches.end())
			{
				RefreshWatches(std::size_t(found-watches.begin()));
				Status("Watch already exists · " + WatchName(*watch));
				return;
			}
			watches.push_back(*watch);
			(void)ui.set_text(watch_field,"");
			RefreshWatches(watches.size()-1);
			Status("Watch added · " + WatchName(*watch));
		}

		void RemoveWatch()
		{
			const auto choice = ui.selected_index(watch_list);
			if (!choice || choice.value() >= watches.size())
				return;
			const auto name = WatchName(watches[choice.value()]);
			watches.erase(watches.begin() + choice.value());
			RefreshWatches(choice.value());
			Status("Watch removed · " + name);
		}

		void InspectActor()
		{
			const auto actor = debug && world ? debug->InspectActor(*world) : std::nullopt;
			if (!actor)
			{
				Status("Pause a scripted actor to inspect it.");
				return;
			}
			std::ostringstream report;
			report << "[BitForge Scripting] Paused actor " << actor->entity << " · asset " << actor->asset;
			if (!actor->name.empty())
				report << " · " << actor->name;
			if (!actor->native_type.empty())
				report << " · " << actor->native_type;
			for (const auto& property : actor->properties)
			{
				const auto name = property.name.empty() ? MemberName(actor->asset,property.watch.member) :
					std::string_view(property.name);
				report << "\n  " << WatchName(property.watch);
				if (!name.empty())
					report << " (" << name << ')';
				report << " = ";
				if (property.value)
					WriteDebugValue(report,property.value->type,property.value->value,property.value->text,property.value->fields);
				else
					report << "unavailable";
			}
			wi::backlog::post(report.str());
			Status("Actor inspected · see engine backlog");
		}

		void InspectObject()
		{
			const auto choice = ui.selected_index(watch_list);
			if (!debug || !world || !debug->Paused() || !choice || choice.value() >= watches.size())
			{
				Status("Pause and select a watch with an object value.");
				return;
			}
			const auto value = debug->InspectWatch(watches[choice.value()], world.get());
			const auto object = value && IsObjectType(value->type) ?
				debug->InspectObject(*world, value->type, value->value) : std::nullopt;
			if (!object)
			{
				Status(value && IsObjectType(value->type) && value->value == 0 ?
					"The selected object value is null." : "The selected watch is not a live object value.");
				return;
			}
			std::ostringstream report;
			report << "[BitForge Scripting] Object " << object->entity;
			if (!object->name.empty())
				report << " · " << object->name;
			if (!object->native_type.empty())
				report << " · " << object->native_type;
			for (const auto& property : object->properties)
			{
				const auto name = property.name.empty() ? MemberName(object->asset,property.watch.member) :
					std::string_view(property.name);
				report << "\n  " << WatchName(property.watch);
				if (!name.empty())
					report << " (" << name << ')';
				report << " = ";
				if (property.value)
					WriteDebugValue(report,property.value->type,property.value->value,property.value->text,property.value->fields);
				else
					report << "unavailable";
			}
			wi::backlog::post(report.str());
			Status("Object inspected · see engine backlog");
		}

		void ReportPause()
		{
			const auto frame = debug->InspectPaused();
			if (!frame)
				return;
			preview = false;
			FocusLocation(frame->location);
			Status("Script paused · graph " + std::to_string(frame->location.function.graph) + " node " +
				std::to_string(frame->location.node) + " · F10 step · F5 continue · Ctrl+Shift+F9 watches");
			RefreshWatches();
			std::ostringstream report;
			report << "[BitForge Scripting] Paused script frames";
			for (std::size_t level = 0; const auto item = debug->InspectPaused(level); ++level)
			{
				report << "\n  " << item->location.function.asset << '/' << item->location.function.graph
					<< '/' << item->location.node;
				for (std::size_t index = 0; index < item->parameters.size(); ++index)
				{
					report << "  arg" << index << '=';
					WriteDebugValue(report,item->parameter_types[index],item->parameters[index]);
				}
				for (std::size_t index = 0; index < item->locals.size(); ++index)
				{
					report << "  local" << index << '=';
					WriteDebugValue(report,item->local_slots[index].type,item->locals[index]);
				}
			}
			wi::backlog::post(report.str());
		}

		void WatchVisibleExecution()
		{
			const FunctionId current = world && document && !preview ?
				FunctionId{document->Current().logic.id,graph} : FunctionId{};
			if (visible_execution != current)
			{
				visible_execution = current;
				recent_nodes.clear();
				canvas.SetExecution({});
			}
			if (debug)
				debug->WatchExecution(current);
		}

		void RefreshExecution()
		{
			if (!debug || visible_execution.graph == 0)
				return;
			debug->DrainExecution(completed_nodes);
			const auto now = ExecutionClock::now();
			for (const auto& node : completed_nodes)
				recent_nodes.insert_or_assign(node.node,
					RecentNode{now + std::chrono::milliseconds(275),node.bytecode,node.native});
			std::erase_if(recent_nodes,[&](const auto& entry) { return entry.second.expires <= now; });
			execution_marks.clear();
			for (const auto& [id, node] : recent_nodes)
				execution_marks.push_back({id,node.bytecode,node.native});
			canvas.SetExecution(execution_marks);
		}

		void FinishProfile()
		{
			profile_requested = false;
			(void)ui.set_text(profile_button,"Profile");
			std::vector<DebugNodeProfile> nodes;
			auto rows = debug ? debug->FinishProfiling(&nodes) : std::vector<DebugFunctionProfile>{};
			std::ranges::stable_sort(rows,std::greater{},&DebugFunctionProfile::self_wall_ns);
			std::ostringstream output;
			output << "[BitForge Scripting] Profile summary · " << rows.size() << " graph/backend rows";
			output << std::fixed << std::setprecision(3);
			for (const auto& row : rows | std::views::take(20))
			{
				output << "\n  " << row.function.asset << '/' << row.function.graph
					<< (row.backend == TargetKind::Native ? " native" : " bytecode")
					<< " · " << row.calls << " calls · " << row.faults << " faults · "
					<< row.wall_ns / 1e6 << " ms wall · " << row.self_wall_ns / 1e6 << " ms self wall";
			}
			if (rows.size() > 20)
				output << "\n  Showing the 20 rows with the highest self wall time.";
			std::ranges::stable_sort(nodes,std::greater{},&DebugNodeProfile::self_wall_ns);
			output << "\n  Node profile · " << nodes.size() << " node/backend rows";
			for (const auto& node : nodes | std::views::take(20))
			{
				output << "\n    " << node.function.asset << '/' << node.function.graph << '/' << node.node
					<< (node.backend == TargetKind::Native ? " native" : " bytecode")
					<< " · " << node.operations << " operations · " << node.self_wall_ns / 1e6 << " ms self wall";
			}
			if (nodes.size() > 20)
				output << "\n  Showing the 20 nodes with the highest self wall time.";
			wi::backlog::post(output.str());
		}

		void ToggleProfile()
		{
			if (profile_requested)
			{
				FinishProfile();
				Status("Profile stopped · see engine backlog");
				return;
			}
			profile_requested = true;
			(void)ui.set_text(profile_button,"Profile on");
			if (world)
				debug->StartProfiling(true);
			Status(world ? "Script profiling started" : "Script profiling armed for play");
		}
#endif

		void Stop()
		{
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			if (debug)
				debug->DiscardPausedUpdate();
			world.reset();
			RefreshWatches();
			resume_action = DebugResume::Wait;
			WatchVisibleExecution();
			if (profile_requested)
				FinishProfile();
			debug.reset();
			if (built)
				(void)ui.set_enabled(debug_mode_list,true);
#endif
			play_scene.reset();
			compiled_source.reset();
			play_indicator.clear();
			debug_instance_values.clear();
			preview = false;
		}

		std::string_view MemberName(Id asset_id, Id member_id) const noexcept
		{
			if (asset_id == 0 || member_id == 0)
				return {};
			const Source* source = nullptr;
			if (document && document->Current().logic.id == asset_id)
				source = &document->Current().logic;
			else if (const auto* asset = project_assets.Find(asset_id))
				source = &asset->source;
			if (source == nullptr)
				return {};
			const auto found = source->members.find(member_id);
			return found != source->members.end() && found->second.kind == MemberKind::Variable ?
				std::string_view(found->second.name) : std::string_view{};
		}

		void RefreshDebugInstanceValues()
		{
			debug_instance_values.clear();
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			if (!world || !play_scene)
				return;
			for (std::size_t i = 0; i < play_scene->actor_scripts.GetCount(); ++i)
			{
				const auto& instance = play_scene->actor_scripts[i];
				auto& description = debug_instance_values[instance.asset];
				if (description.empty())
					description = "Live Debug play values:";
				std::ostringstream actor_text;
				actor_text << "\n  Actor " << (i + 1);
				if (instance.variables.empty())
					actor_text << " · no instance values";
				for (const auto& variable : instance.variables)
				{
					const auto name = MemberName(instance.asset, variable.id);
					actor_text << "\n    " << (name.empty() ? "member" : name) << " (#" << variable.id << ") ";
					WriteActorScriptValue(actor_text, variable);
				}
				description += actor_text.str();
			}
#endif
		}

		void FocusLocation(const SourceLocation& location)
		{
			if (!document || document->Current().logic.id != location.function.asset)
				return;
			const auto it = std::find(graphs_in_ui.begin(),graphs_in_ui.end(),location.function.graph);
			if (it != graphs_in_ui.end())
			{
				std::vector<std::string> labels;
				for (auto id : graphs_in_ui)
					labels.push_back(document->Current().logic.graphs.at(id).name);
				(void)ui.set_options(graph_list,std::move(labels),std::size_t(it-graphs_in_ui.begin()));
				ChooseGraph();
				SetSelection({location.node,location.pin});
				canvas.Center(location.node);
			}
		}

		void Report(const CompileError& error)
		{
			Status("Compile error · " + error.message + " [" + std::to_string(error.location.function.graph) +
				"/" + std::to_string(error.location.node) + "/" + std::to_string(error.location.pin) + "]");
			FocusLocation(error.location);
		}

#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
		void ReportRuntimeFault(const RunResult& result, const char* message)
		{
			const auto location_text = [](SourceLocation location)
			{
				return "asset " + std::to_string(location.function.asset) + " · graph " +
					std::to_string(location.function.graph) + " · node " + std::to_string(location.node) +
					" · pin " + std::to_string(location.pin);
			};
			Status(std::string(message) + " · " + location_text(result.location));
			const auto& trace = debug->LifecycleFaultTrace();
			if (trace.count != 0 && trace.fault == result.fault && trace.location == result.location)
			{
				std::string stack = "[BitForge Scripting] Fault call stack\n  " + location_text(result.location);
				for (auto index = trace.count; index != 0; --index)
					stack += "\n  called from " + location_text(trace.callers[index - 1]);
				wi::backlog::post(stack);
			}
			FocusLocation(result.location);
		}
#endif

		void CompileProject()
		{
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			if (debug && debug->Paused())
			{
				Status("Continue or stop play before compiling a paused script.");
				return;
			}
#endif
			if (!document)
				return;
			GraphAssetRegistry files;
			if (!project_file.empty() && !ReadProjectFile(project_file,files))
			{
				Stop();
				return;
			}
			const auto& source = document->Current().logic;
			std::vector<std::string_view> native_modules;
			if (!project_file.empty())
			{
				native_modules = RequiredProjectModules(files.Configuration());
				if (!HasProjectNativeModules(registry, native_modules))
				{
					Report({{}, "This project uses native modules that are not linked into this BitForge Editor build. Configure CMake with this .bfproj and reopen it."});
					return;
				}
			}
			const auto* previous = files.Find(source.id);
			if (previous && !fs::equivalent(previous->file,document->Path()))
			{
				Stop();
				Status("Another project file uses this asset ID.");
				return;
			}
			std::vector<const Source*> sources{&source};
			for (const auto& [id,asset] : files.Assets())
				if (id != source.id)
					sources.push_back(&asset.source);
			const wi::gameplay::TypeId types[]{wi::gameplay::ACTOR_COMPONENT_TYPE};
			BindingSignatures engine_signatures;
			ClassInheritanceError binding_error;
			if (!ExportProjectActorBindings(registry,sources,types,engine_signatures,nullptr,&binding_error))
			{
				Report({{},binding_error.message.empty() ? "could not initialize project actor bindings" :
					std::move(binding_error.message)});
				return;
			}
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			if (!debug)
			{
				debug = std::make_unique<DebugSession>(NativePatch::Toolchain{BITFORGE_PATCH_CXX,
					BITFORGE_PATCH_RUNTIME,BITFORGE_PATCH_HEADERS},engine_signatures,debug_mode);
				for (const auto& [key,setting] : breakpoints)
					debug->SetBreakpoint(key.first,key.second,true,setting.condition);
			}
			if (!debug->ManualCompile(sources, world.get()))
			{
				const auto error = debug->Diagnostic();
				Stop();
				Report(error);
				return;
			}
			if (debug_mode == DebugMode::Interpreted)
				Status("Bytecode active · interpreted only");
			else if (debug->WaitingForStructuralReload())
				Status("Building native patch · waiting to publish schema");
			else if (debug->WaitingForNative())
				Status(debug_mode == DebugMode::NativeOnly ? "Building native patch · native only" :
					"Bytecode active · building native patch");
			else
				Status("Compile succeeded");
#else
			auto signatures = engine_signatures;
			if (!ExtendScriptVariableBindings(sources,signatures))
			{
				Report({{}, "script variable binding IDs collide or use unsupported declarations"});
				return;
			}
			ProgramIR program;
			CompileError error;
			if (!Compile(sources,signatures,program,error))
			{
				Report(error);
				return;
			}
			Status("Compile succeeded · play requires Linux Debug");
#endif
			compiled_source = SemanticFingerprint(source);
		}

		void Attach(void* editor,PlaceActor place)
		{
			if (!document || !GraphSource() || GraphSource()->kind != GraphKind::Event || play_scene)
			{
				Status("Select an event graph and stop play before placing an actor.");
				return;
			}
			const auto& source = document->Current().logic;
			const auto role = ui.selected_index(role_list);
			Status(place(editor,{source.id,graph,role ? unsigned(role.value()) : 0,source.name}) ?
				"Event assigned to scene actor. Save the scene from the editor." :
				"Select an actor that uses this asset, or clear the scene selection.");
		}

		void Play(wi::scene::Scene& authored)
		{
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			if (play_scene)
				return;
			if (!document || !debug || !compiled_source || *compiled_source != SemanticFingerprint(document->Current().logic))
			{
				Status("Compile the current graph before starting play.");
				return;
			}
			if (debug_mode == DebugMode::NativeOnly && debug->WaitingForNative())
			{
				Status("Wait for the native patch before playing.");
				return;
			}
			if (!authored.actor_scripts.GetCount())
			{
				Status("Place a script actor in this scene before playing.");
				return;
			}
			wi::Archive archive;
			archive.SetReadModeAndResetPos(false);
			authored.Serialize(archive);
			archive.SetReadModeAndResetPos(true);
			play_scene = std::make_unique<wi::scene::Scene>();
			play_scene->Serialize(archive);
			world = std::make_unique<ScriptWorld>(*play_scene,registry);
			WatchVisibleExecution();
			if (profile_requested)
				debug->StartProfiling(true);
			if (!world->Start(debug->Lifecycle()))
			{
				const auto fault = world->FaultResult();
				ReportRuntimeFault(fault,"Play could not start");
				Stop();
				return;
			}
			(void)ui.set_enabled(debug_mode_list,false);
			Status("Playing isolated scene");
#else
			(void)authored;
			Status("Play requires Linux Debug");
#endif
		}

		void Apply(wi::scene::Scene& authored,void* editor,PlaceActor place,SelectEntity select_entity)
		{
			const auto cmd = std::exchange(action,Action::None);
			Diagnostic diag;
			const auto path = ui.text(path_field);
			switch (cmd)
			{
			case Action::None: break;
			case Action::Open: if (path) OpenFile(path.value()); break;
			case Action::New: if (path) CreateFile(path.value()); break;
			case Action::OpenAsset: OpenAsset(); break;
			case Action::Save: (void)SaveDocument(); break;
			case Action::Undo:
				if (document && document->Undo())
				{
					RefreshGraphs();
					RefreshMembers();
				}
				break;
			case Action::Redo:
				if (document && document->Redo())
				{
					RefreshGraphs();
					RefreshMembers();
				}
				break;
			case Action::AddGraph:
			case Action::AddFunction:
			case Action::AddMacro:
				if (document)
				{
					const Id id = document->NewId();
					const auto kind = cmd == Action::AddGraph ? GraphKind::Event :
						cmd == Action::AddMacro ? GraphKind::Macro : GraphKind::Function;
					const auto label = kind == GraphKind::Event ? "Event " : kind == GraphKind::Macro ? "Macro " : "Function ";
					const auto name = label + std::to_string(document->Current().logic.graphs.size()+1);
					if (!document->AddGraph(id,kind,name,diag))
						Status(diag.message);
					else
					{
						graph = id;
						canvas.Reset();
						if (kind == GraphKind::Macro)
							Status("Macro created. Select a boundary and open Parameters and calls to add ports.");
					}
					RefreshGraphs();
				}
				break;
			case Action::DeleteGraph:
				if (!document)
					break;
				if (project_file.empty())
				{
					Status("Open this graph through a project before deleting it, so references can be checked.");
					break;
				}
				if (play_scene)
				{
					Status("Stop play before deleting a graph.");
					break;
				}
				{
					GraphAssetRegistry refreshed;
					if (!ReadProjectFile(project_file, refreshed))
						break;
					project_assets = std::move(refreshed);
					std::vector<const Source*> references;
					const auto asset_id = document->Current().logic.id;
					for (const auto& [id, asset] : project_assets.Assets())
						if (id != asset_id)
							references.push_back(&asset.source);
					if (!document->RemoveGraph(graph, references, diag))
						Status(diag.message);
					else
					{
						graph = document->Current().logic.graphs.begin()->first;
						canvas.Reset();
						SetSelection({});
						RefreshGraphs();
						RefreshMembers();
						Status("Unreferenced graph deleted. Save to persist the change.");
					}
				}
				break;
			case Action::AddNode: AddNode(); break;
			case Action::DeleteNode:
				if (document && selected.node)
				{
					if (!document->RemoveNode(graph,selected.node,diag))
						Status(diag.message);
					SetSelection({});
				}
				break;
			case Action::ApplyDefault:
			if (document && StructPinAction(selected))
				ToggleStructPin();
			else if (document && SelectedPinDefault(selected))
				{
					auto value = ui.text(default_field);
					if (value)
					{
						if (default_batch_open)
							StagePinDefault(std::move(value.value()));
						else
							Status(document->SetDefault(graph,selected.node,selected.pin,value.value(),diag) ?
								"Default updated" : diag.message);
					}
				}
				break;
			case Action::ApplyVariable:
				if (!document)
				{
					Status("Open a class asset before editing variables.");
					break;
				}
				if (document->Current().logic.kind != AssetKind::Class)
				{
					Status("Only class assets support instance variables.");
					break;
				}
				if (const auto value = ui.text(member_spec))
				{
					if (ApplyBaseClassSpec(value.value(),diag))
					{
						if (diag.message.empty())
						{
							selected_member = 0;
							RefreshMembers();
							Status("Base class updated");
						}
						else
							Status(diag.message);
						break;
					}
					if (ApplyNativeBaseSpec(value.value(),diag))
					{
						if (diag.message.empty())
							Status("Native base updated");
						else
							Status(diag.message);
						break;
					}
					std::string name, type, default_value;
					if (!ParseVariableSpec(value.value(),name,type,default_value))
					{
						Status("Use name:type=value, base:<class name/ID>, or native:<registered type name/ID> (use none to clear).");
						break;
					}
					if (selected_member != 0)
					{
						if (!document->Current().logic.members.contains(selected_member))
						{
							Status("Inherited variables are read-only here; edit them in the base class.");
							break;
						}
						if (document->UpdateVariable(selected_member,std::move(name),std::move(type),
							std::move(default_value),diag))
						{
							RefreshMembers();
							Status("Class variable updated");
							break;
						}
					}
					else
					{
						std::map<Id, std::vector<ClassVariableMember>> class_members;
						ClassInheritanceError inheritance_error;
						if (!CurrentClassMembers(class_members, inheritance_error))
						{
							Status(inheritance_error.message);
							break;
						}
						const auto asset = class_members.find(document->Current().logic.id);
						if (asset != class_members.end())
						{
							if (std::ranges::any_of(asset->second,
								[&](const ClassVariableMember& member) { return member.member->name == name; }))
							{
								Status("A class cannot reuse an existing or inherited variable name.");
								break;
							}
						}
						Id id = document->NewId();
						while (id != 0 && asset != class_members.end() &&
							std::ranges::any_of(asset->second,
								[&](const ClassVariableMember& member) { return member.id == id; }))
							id = document->NewId();
						if (id == 0)
						{
							Status("No unused stable ID is available for this variable.");
							break;
						}
						if (document->AddVariable(id,std::move(name),std::move(type),
							std::move(default_value),diag))
						{
							selected_member = id;
							RefreshMembers();
							Status("Class variable added");
							break;
						}
					}
					Status(diag.message);
				}
				break;
			case Action::ShowSearch: ShowSearch(!search_open); break;
			case Action::SearchText:
			case Action::SearchGraph:
			case Action::SearchMember: Search(cmd); break;
			case Action::OpenSearchHit: OpenSearchHit(); break;
			case Action::GoToChange: GoToChange(); break;
			case Action::CloseDiff: ShowDiff(false); break;
			case Action::PreviewMerge: PreviewGraphMerge(); break;
			case Action::GoToConflict: GoToMergeConflict(); break;
			case Action::UseOurs: ChooseMergeResolution(GraphMergePreference::Ours); break;
			case Action::UseTheirs: ChooseMergeResolution(GraphMergePreference::Theirs); break;
			case Action::DropConnection: ChooseMergeResolution(GraphMergePreference::DropConnection); break;
			case Action::ApplyMerge: ApplyGraphMerge(); break;
			case Action::CloseMerge: ShowMerge(false); break;
			case Action::ApplyRenames: ApplyGraphRenames(); break;
			case Action::CancelRenames: ShowRename(false); break;
			case Action::GoToDefaultDraft: SelectDefaultDraft(false); break;
			case Action::RemoveDefaultDraft: SelectDefaultDraft(true); break;
			case Action::ApplyDefaults: ApplyDefaultBatch(); break;
			case Action::CancelDefaults: ShowDefaultBatch(false); break;
			case Action::ToggleFunctions: ShowFunctions(!functions_open); break;
			case Action::CloseFunctions: ShowFunctions(false); break;
			case Action::AddParameter: AddFunctionParameter(); break;
			case Action::AddCall: AddFunctionCall(); break;
			case Action::AddTryCall: AddFunctionCall(true); break;
			case Action::RefreshMacroCall: RefreshSelectedMacroCall(); break;
			case Action::SetMacroPinType: SetSelectedMacroPinType(); break;
			case Action::ToggleProfile:
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				ToggleProfile();
#endif
				break;
			case Action::ApplyCondition:
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				ApplyCondition();
#endif
				break;
			case Action::CloseCondition:
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				CloseCondition();
#endif
				break;
			case Action::AddWatch:
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				AddWatch();
#endif
				break;
			case Action::RemoveWatch:
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				RemoveWatch();
#endif
				break;
			case Action::CloseWatches:
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				ShowWatches(false);
#endif
				break;
			case Action::InspectActor:
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				InspectActor();
#endif
				break;
			case Action::InspectObject:
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				InspectObject();
#endif
				break;
			case Action::Compile: CompileProject(); break;
			case Action::Attach: Attach(editor,place); break;
			case Action::SelectSceneEntity:
				if (select_entity && select_entity(editor, selected_hierarchy_entity))
					Status("Scene entity selected · " + std::to_string(selected_hierarchy_entity));
				else
					Status("Scene entity no longer exists");
				break;
			case Action::Play: Play(authored); break;
			case Action::ResetLayout: ResetWorkspaceLayout(); break;
			case Action::ClosePanel: CloseActiveRailPanel(); break;
			case Action::OpenPanel: OpenRailPanel(window_menu_panel); break;
			case Action::Preview:
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				if (debug && debug->Paused())
					break;
#endif
				preview = !preview;
				break;
			case Action::Stop: Stop(); Status("Play stopped"); break;
			case Action::Close: (void)CloseDocument(); break;
			}
			if (cmd != Action::None)
			{
				const auto selected = ui.selected_index(window_menu);
				if (selected && selected.value() != 0)
					(void)ui.set_options(window_menu,
						{"Window", "Scene / Graph", "Reset layout", "Close active", "Show Scene", "Show Project",
							"Show Graph", "Show Details", "Show Play"}, 0);
			}
		}

		bool Pointer()
		{
			using namespace wi::input;
			const auto mouse = GetPointer();
			const GraphCanvas::Point screen_pointer{mouse.x,mouse.y};
			pointer = {mouse.x-origin_x,mouse.y-origin_y};
			const float width = layout_width, height = layout_height;
			const float panel = std::min(rail_width, width * 0.45f);
			const bool left = Down(MOUSE_BUTTON_LEFT);
			if (left && !was_left)
			{
				for (const auto& measured : rail_geometry.stacks)
				{
					const auto* group = RailStack(measured.anchor);
					if (!group || group->tabs.empty()) continue;
					const auto& rect = measured.bounds;
					const float tab_x = rect.x + 10, tab_y = rect.y + rect.height - 30;
					const float tab_width = std::max(0.0f, (rect.width - 20) / float(group->tabs.size()));
					if (tab_width <= 0 || pointer.y < tab_y || pointer.y >= tab_y + 26 ||
						pointer.x < tab_x || pointer.x >= tab_x + tab_width * group->tabs.size()) continue;
					const auto position = std::size_t((pointer.x - tab_x) / tab_width);
					const auto id = std::find(panel_ids.begin(), panel_ids.end(), group->tabs[position]);
					if (id == panel_ids.end()) continue;
					dragging_tab = std::size_t(id - panel_ids.begin());
					tab_drag_start = pointer;
					tab_moved = tab_cancelled = false;
					tab_proposal.reset();
					(void)ui.focus(rail_tabs[*dragging_tab]);
					break;
				}
			}
			if (dragging_tab)
			{
				if (Press(KEYBOARD_BUTTON_ESCAPE))
				{
					tab_cancelled = true;
					tab_proposal.reset();
					Status("Tab move cancelled");
				}
				if (!tab_cancelled && left)
				{
					tab_moved |= std::hypot(pointer.x - tab_drag_start.x, pointer.y - tab_drag_start.y) > 6;
					tab_proposal.reset();
					if (tab_moved)
					{
						for (const auto& measured : rail_geometry.stacks)
						{
							const auto& rect = measured.bounds;
							if (pointer.x < rect.x || pointer.x >= rect.x + rect.width ||
								pointer.y < rect.y || pointer.y >= rect.y + rect.height) continue;
							const auto* group = RailStack(measured.anchor);
							if (!group || group->tabs.empty()) break;
							const auto source_id = panel_ids[*dragging_tab];
							auto anchor = std::find_if(group->tabs.begin(), group->tabs.end(),
								[&](const auto& id) { return id != source_id; });
							if (anchor == group->tabs.end()) break;
							DockLayout::Drop kind = DockLayout::Drop::Center;
							std::size_t destination = SIZE_MAX;
							const float tab_x = rect.x + 10, tab_y = rect.y + rect.height - 30;
							const float tab_width = std::max(0.0f,(rect.width-20)/float(group->tabs.size()));
							DockLayout::Rect marker = rect;
							if (pointer.y >= tab_y-12 && pointer.x >= tab_x && pointer.x <= rect.x+rect.width-10 && tab_width > 0)
							{
								const auto slot = std::min(group->tabs.size(), std::size_t((pointer.x-tab_x)/tab_width+0.5f));
								const auto source = std::find(group->tabs.begin(), group->tabs.end(), source_id);
								const auto source_pos = std::size_t(source-group->tabs.begin());
								destination = slot - (source != group->tabs.end() && slot > source_pos ? 1 : 0);
								if (source != group->tabs.end() && destination == source_pos) break;
								marker = {tab_x+tab_width*slot-1, tab_y, 2, 26};
							}
							else if (pointer.y < rect.y+rect.height*.25f)
							{ kind = DockLayout::Drop::Top; marker.height *= .5f; }
							else if (pointer.y > rect.y+rect.height*.75f)
							{ kind = DockLayout::Drop::Bottom; marker.y += rect.height*.5f; marker.height *= .5f; }
							else if (pointer.x < rect.x+rect.width*.25f)
							{ kind = DockLayout::Drop::Left; marker.width *= .5f; }
							else if (pointer.x > rect.x+rect.width*.75f)
							{ kind = DockLayout::Drop::Right; marker.x += rect.width*.5f; marker.width *= .5f; }
							DockLayout candidate = rail_layout;
							DockLayout::Geometry check;
							const DockLayout::Rect available{width-panel,top_height,panel,std::max(0.0f,height-top_height-footer)};
							if (candidate.Move(source_id, *anchor, kind, destination) &&
								candidate.Measure(available,4,RailMinimum,check))
							{
								tab_proposal = std::move(candidate);
								tab_drop_preview = marker;
							}
							break;
						}
					}
				}
				if (!left)
				{
					const auto index = *dragging_tab;
					if (!tab_cancelled && !tab_moved)
						SelectRailPanel(static_cast<RailPanel>(index));
					else if (!tab_cancelled && tab_proposal)
					{
						rail_layout = std::move(*tab_proposal);
						SelectRailPanel(static_cast<RailPanel>(index));
						Status("Tab moved");
					}
					dragging_tab.reset();
					tab_proposal.reset();
				}
				was_left = left;
				was_pan = false;
				last = pointer;
				return true;
			}
			if (left && !was_left)
				for (const auto& split : rail_geometry.splits)
				{
					const auto& r = split.bounds;
					if (pointer.x >= r.x-3 && pointer.x <= r.x+r.width+3 &&
						pointer.y >= r.y-3 && pointer.y <= r.y+r.height+3)
					{
						resizing_split = split;
						layout_before_split_resize = rail_layout;
						break;
					}
				}
			if (resizing_split)
			{
				if (Press(KEYBOARD_BUTTON_ESCAPE))
				{
					rail_layout = layout_before_split_resize;
					resizing_split.reset();
					layout_width = -1;
					Status("Dock resize cancelled");
				}
				else if (left)
				{
					const auto& split = *resizing_split;
					const bool horizontal = split.kind == DockLayout::Kind::Horizontal;
					const float available = horizontal ? split.container.width-split.bounds.width :
						split.container.height-split.bounds.height;
					if (available > 0)
					{
						const float offset = horizontal ? pointer.x-split.container.x : pointer.y-split.container.y;
						const float fraction = std::clamp(offset/available,split.minimum_fraction,split.maximum_fraction);
						if (rail_layout.ResizeAt(split.path, std::clamp(fraction,0.001f,0.999f))) layout_width = -1;
					}
				}
				else
				{
					resizing_split.reset();
					Status("Dock divider resized");
					SaveWorkspaceLayout();
				}
				was_left = left;
				was_pan = false;
				last = pointer;
				return true;
			}
			const bool on_splitter = std::abs(pointer.x - (width - panel)) <= 5 &&
				pointer.y >= top_height && pointer.y < height - footer;
			if (left && !was_left && on_splitter)
			{
				resizing_rail = true;
				rail_width_before_resize = rail_width;
			}
			if (resizing_rail)
			{
				const bool cancelled = Press(KEYBOARD_BUTTON_ESCAPE);
				if (cancelled)
				{
					rail_width = rail_width_before_resize;
					resizing_rail = false;
					layout_width = -1;
					Status("Panel resize cancelled");
				}
				else if (left)
				{
					const float maximum = std::max(0.0f, width * 0.45f);
					rail_width = std::clamp(width - pointer.x, std::min(180.0f, maximum), maximum);
					layout_width = -1;
				}
				else
				{
					resizing_rail = false;
					Status("Panel resized");
					SaveWorkspaceLayout();
				}
				was_left = left;
				was_pan = false;
				last = pointer;
				return true;
			}
			if (left != was_left)
			{
				if (left)
				{
					canvas_click = !preview && canvas.Contains(screen_pointer) && !ui.HasFocus();
					if (canvas_click)
					{
						const auto hit = canvas.Pick(screen_pointer);
						SetSelection(hit);
						if (hit.pin)
							wire = hit.pin;
						else if (hit.node)
							canvas.BeginDrag(hit.node,screen_pointer);
					}
				}
				else if (canvas_click)
				{
					const auto hit = canvas.Pick(screen_pointer);
					if (wire && hit.pin)
						ApplyWire(wire,hit.pin);
					else if (const auto moved = canvas.EndDrag(); moved && document)
					{
						Diagnostic diag;
						if (!document->MoveNode(graph,selected.node,*moved,diag))
							Status(diag.message);
					}
					wire = 0;
					canvas.SetWire(0,screen_pointer);
					canvas_click = false;
				}
			}
			if (left && canvas_click)
			{
				if (wire) canvas.SetWire(wire,screen_pointer);
				else canvas.Drag(screen_pointer);
			}
			const bool pan = Down(MOUSE_BUTTON_MIDDLE) || Down(MOUSE_BUTTON_RIGHT);
			if (!preview && pan && was_pan && canvas.Contains(screen_pointer))
				canvas.Pan({pointer.x-last.x,pointer.y-last.y});
			if (!preview && mouse.z && canvas.Contains(screen_pointer))
				canvas.Zoom(screen_pointer,mouse.z);
			was_left = left;
			was_pan = pan;
			last = pointer;
			return false;
		}

		void Keys()
		{
			using namespace wi::input;
			if (Press(KEYBOARD_BUTTON_F2))
				ShowRename(true);
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			if (Press(KEYBOARD_BUTTON_F9))
			{
				if (Down(KEYBOARD_BUTTON_LCONTROL) || Down(KEYBOARD_BUTTON_RCONTROL))
				{
					if (Down(KEYBOARD_BUTTON_LSHIFT) || Down(KEYBOARD_BUTTON_RSHIFT))
						ShowWatches(!watches_open);
					else
						ShowCondition();
				}
				else
					ToggleBreakpoint();
			}
			if (debug && debug->Paused())
			{
				if (Press(KEYBOARD_BUTTON_F5))
					resume_action = DebugResume::Continue;
				if (Press(KEYBOARD_BUTTON_F10))
					resume_action = DebugResume::StepNode;
			}
#endif
			if (ui.IsTyping())
				return;
			if (Down(KEYBOARD_BUTTON_ALT))
			{
				for (std::size_t index = 0; index < rail_tabs.size(); ++index)
					if (Press(static_cast<BUTTON>('1' + index)))
					{
						SelectRailPanel(static_cast<RailPanel>(index));
						return;
					}
			}
			if (Press(KEYBOARD_BUTTON_ENTER))
			{
				if (rename_open && ui.is_focused(rename_field).value())
					action = Action::ApplyRenames;
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				else if (watches_open && ui.is_focused(watch_field).value())
					action = Action::AddWatch;
				else if (editing_breakpoint && ui.is_focused(condition_field).value())
					action = Action::ApplyCondition;
#endif
				else if (search_open && ui.is_focused(search_field).value())
					action = Action::SearchText;
			}
			if (Press(KEYBOARD_BUTTON_ESCAPE))
			{
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				if (editing_breakpoint)
				{
					CloseCondition();
					return;
				}
#endif
				if (ui.HasFocus())
					return;
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
				if (watches_open)
				{
					ShowWatches(false);
					return;
				}
#endif
				if (search_open) ShowSearch(false);
				else if (diff_open) ShowDiff(false);
				else if (merge_open) ShowMerge(false);
				else if (rename_open) ShowRename(false);
				else if (default_batch_open) ShowDefaultBatch(false);
				else if (functions_open) ShowFunctions(false);
				else action = Action::Close;
				return;
			}
			if (ui.HasFocus())
				return;
			if (Down(KEYBOARD_BUTTON_LCONTROL) || Down(KEYBOARD_BUTTON_RCONTROL))
			{
				if (Press(static_cast<BUTTON>('F'))) ShowSearch(true);
				if ((Down(KEYBOARD_BUTTON_LSHIFT) || Down(KEYBOARD_BUTTON_RSHIFT)) && Press(static_cast<BUTTON>('D')))
					ShowDiff(!diff_open);
				if ((Down(KEYBOARD_BUTTON_LSHIFT) || Down(KEYBOARD_BUTTON_RSHIFT)) && Press(static_cast<BUTTON>('M')))
					ShowMerge(!merge_open);
				if ((Down(KEYBOARD_BUTTON_LSHIFT) || Down(KEYBOARD_BUTTON_RSHIFT)) && Press(static_cast<BUTTON>('E')))
					ShowDefaultBatch(!default_batch_open);
				if (Press(static_cast<BUTTON>('S'))) action = Action::Save;
				if (Press(static_cast<BUTTON>('Z'))) action = Action::Undo;
				if (Press(static_cast<BUTTON>('Y'))) action = Action::Redo;
				return;
			}
			if (Press(KEYBOARD_BUTTON_DELETE))
				action = Action::DeleteNode;
			if (Press(KEYBOARD_BUTTON_UP) || Press(KEYBOARD_BUTTON_DOWN))
			{
				const bool down = Press(KEYBOARD_BUTTON_DOWN);
				const auto* source = GraphSource();
				if (source && !source->nodes.empty())
				{
					auto next = source->nodes.lower_bound(selected.node);
					if (down && next != source->nodes.end() && next->first == selected.node)
						++next;
					if (!down && next != source->nodes.begin())
						--next;
					if (next == source->nodes.end())
						next = source->nodes.begin();
					SetSelection({next->first,0});
					canvas.Center(next->first);
				}
				}
		}

		void RefreshGeometry(const wi::Canvas& view, GraphWorkspace::Bounds workspace)
		{
			if (workspace.width <= 0 || workspace.height <= 0)
				workspace = {0, 0, view.GetLogicalWidth(), view.GetLogicalHeight()};
			const float width = workspace.width, height = workspace.height;
			const auto dpi = view.GetDPIScaling();
			if (workspace.x == layout_x && workspace.y == layout_y &&
				width == layout_width && height == layout_height && dpi == layout_dpi)
				return;
			origin_x = layout_x = workspace.x;
			origin_y = layout_y = workspace.y;
			layout_width = width;
			layout_height = height;
			layout_dpi = dpi;
			const float panel = std::min(rail_width,width*0.45f);
			const bool narrow = width < toolbar_end + 12;
			const float primary_height = narrow ? 90 : toolbar;
			bool show_extra_row = search_open || diff_open || rename_open || default_batch_open || functions_open;
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			show_extra_row = show_extra_row || editing_breakpoint.has_value() || watches_open;
#endif
			top_height = primary_height + (merge_open ? 2*search_height :
				(show_extra_row ? search_height : 0) + (macro_pin_type_open ? search_height : 0));
			const DockLayout::Rect rail_bounds{width-panel,top_height,panel,std::max(0.0f,height-top_height-footer)};
			if (!rail_layout.Measure(rail_bounds,4,RailMinimum,rail_geometry))
				Require(rail_layout.Measure(rail_bounds,0,[](std::string_view) { return DockLayout::Size{}; },rail_geometry));
			(void)ui.set_scale_factor(dpi);
			(void)ui.resize(root,float(view.GetPhysicalWidth()),float(view.GetPhysicalHeight()));
			std::array<DockLayout::Rect,5> panel_bounds{};
			for (const auto& measured : rail_geometry.stacks)
			{
				const auto* group = RailStack(measured.anchor);
				if (!group || group->tabs.empty()) continue;
				const auto& stack = measured.bounds;
				const float tab_width = std::max(0.0f,(stack.width-20)/float(group->tabs.size()));
				for (std::size_t position = 0; position < group->tabs.size(); ++position)
				{
					const auto id = std::find(panel_ids.begin(), panel_ids.end(), group->tabs[position]);
					if (id == panel_ids.end()) continue;
					const auto index = std::size_t(id-panel_ids.begin());
					panel_bounds[index] = stack;
					(void)ui.set_slot(rail_tabs[index],Position(origin_x+stack.x+10+tab_width*position,
						origin_y+stack.y+stack.height-30,std::max(0.0f,tab_width-2),26));
				}
			}
			for (const auto& item : layout)
			{
				float x = item.x, y = item.y, w = item.w, h = item.h;
				if (item.side)
				{
					std::size_t group = 0;
					while (group < rail_contents.size() &&
						std::find(rail_contents[group].begin(), rail_contents[group].end(), item.widget) == rail_contents[group].end()) ++group;
					if (group == rail_contents.size()) continue;
					const auto& stack = panel_bounds[group];
					const float sidebar_scale = stack.width / rail;
					const bool split = rail_geometry.stacks.size() > 1;
					const std::array<float,5> offsets{10,12,99,255,431};
					const std::array<float,5> extents{600,67,155,388,105};
					const float sidebar_height_scale = std::clamp((stack.height-38)/
						(split ? extents[group] : sidebar_content_height),0.0f,1.0f);
					x = stack.x+item.x*sidebar_scale;
					y = stack.y + (split ? 6 + (y-offsets[group])*sidebar_height_scale : y*sidebar_height_scale);
					w *= sidebar_scale;
					h = split && group == static_cast<std::size_t>(RailPanel::Scene) ?
						std::max(0.0f,stack.height-50) : h*sidebar_height_scale;
				}
				else if (item.bottom)
				{
					y += height-footer;
					w = std::min(w,width-24);
				}
				else if (narrow)
				{
					if (item.widget == path_field)
						w = width-24;
					else
					{
						const float shrink = std::min(1.0f,(width-24)/(toolbar_end-312));
						x = 12 + (x-312)*shrink;
						y += 39;
						w *= shrink;
					}
				}
				(void)ui.set_slot(item.widget,Position(origin_x+x,origin_y+y,std::max(0.0f,w),h));
			}
			const auto place_row = [&](const auto& widgets, const auto& fractions, float offset = 0.0f)
			{
				const float usable = std::max(0.0f,width-24);
				float x = 12;
				for (std::size_t index = 0; index < widgets.size(); ++index)
				{
					const float column = usable * fractions[index];
					(void)ui.set_slot(widgets[index],Position(origin_x+x,origin_y+primary_height+2+offset,
						std::max(0.0f,column-5),32));
					x += column;
				}
			};
			if (search_open)
				place_row(search_controls,std::array{0.24f,0.09f,0.11f,0.12f,0.36f,0.08f});
			if (diff_open)
				place_row(diff_controls,std::array{0.80f,0.12f,0.08f});
			if (rename_open)
				place_row(rename_controls,std::array{0.18f,0.56f,0.16f,0.10f});
			if (default_batch_open)
				place_row(default_batch_controls,std::array{0.53f,0.12f,0.10f,0.15f,0.10f});
			if (functions_open)
				place_row(function_controls,std::array{0.20f,0.12f,0.32f,0.08f,0.09f,0.11f,0.08f});
			if (macro_pin_type_open)
				place_row(macro_pin_type_controls,std::array{0.78f,0.22f},search_height);
			if (merge_open)
			{
				place_row(merge_inputs,std::array{0.09f,0.30f,0.10f,0.30f,0.13f,0.08f});
				place_row(merge_actions,std::array{0.42f,0.12f,0.12f,0.12f,0.11f,0.11f},search_height);
			}
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			if (editing_breakpoint)
				place_row(condition_controls,std::array{0.18f,0.55f,0.14f,0.13f});
			if (watches_open)
				place_row(watch_controls,std::array{0.18f,0.09f,0.12f,0.13f,0.33f,0.08f,0.07f});
#endif
			canvas.SetBounds({origin_x,origin_y+top_height,width-panel,std::max(0.0f,height-top_height-footer)});
		}

		void Tick(const wi::Canvas& view,GraphWorkspace::Bounds workspace,wi::scene::Scene& authored,
			wi::scene::Scene*& rendered,float dt,
			void* editor,PlaceActor place,SelectEntity select_entity,IsEntitySelected is_entity_selected)
		{
			rendered = &authored;
			if (!built)
				Build();
			RefreshGeometry(view,workspace);
			ui.Update(view, dt);
			if (!Pointer())
				Keys();
			RefreshHierarchy(authored,editor,is_entity_selected,dt);
			Apply(authored,editor,place,select_entity);
			if (staged_merge && document && &document->Current() != staged_merge->working.get())
			{
				ResetMerge();
				Status("Working graph changed · preview the merge again.");
			}
			SyncCanvas();
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
			if (debug)
			{
				const bool pending = debug->WaitingForNative();
				debug->Publish(world.get());
				if (!debug->Running())
				{
					const auto error = debug->Diagnostic();
					Stop();
					Report(error);
				}
				else if (pending && !debug->WaitingForNative())
					Status(debug->LastNativeBuildReusedObject() ? "Native patch active · cached object" : "Native patch active");
			}
			WatchVisibleExecution();
			if (world)
			{
				const bool was_paused = debug->Paused();
				const auto request = std::exchange(resume_action,DebugResume::Wait);
				if (!debug->UpdateWorld(*world,dt,request))
				{
					const auto fault = world->FaultResult();
					ReportRuntimeFault(fault,"Play stopped · runtime fault");
					Stop();
				}
				else if (debug->Paused() && (!was_paused || request != DebugResume::Wait))
					ReportPause();
				else if (was_paused && !debug->Paused())
				{
					RefreshWatches();
					Status("Script continued");
				}
			}
			RefreshExecution();
			if (play_scene)
			{
				rendered = play_scene.get();
				if (play_scene->gameplay_actors.GetCount())
				{
					const auto speed = play_scene->gameplay_actors[0].move_speed;
					const std::string target = debug->Paused() ? "Paused in bytecode" :
						document && debug->Target({document->Current().logic.id,graph}) == TargetKind::Native ?
						"Native" : "Bytecode";
					const auto next = target + " · speed " + std::to_string(speed);
					if (next != play_indicator)
					{
						play_indicator = next;
						(void)ui.set_text(play_stats,play_indicator);
					}
				}
			}
			else
				(void)ui.set_text(play_stats,"");
			RefreshDebugInstanceValues();
#else
			(void)dt;
#endif
			(void)ui.flush();
		}

		void Draw(const wi::Canvas& view,wi::graphics::CommandList cmd) const
		{
			wi::image::SetCanvas(view);
			const float width = layout_width, height = layout_height;
			const float x = origin_x, y = origin_y;
			const float panel = std::min(rail_width,width*0.45f);
			auto* device = wi::graphics::GetDevice();
			const wi::graphics::Rect clip{
				int(view.LogicalToPhysical(x)), int(view.LogicalToPhysical(y)),
				int(view.LogicalToPhysical(x+width)), int(view.LogicalToPhysical(y+height))};
			device->BindScissorRects(1, &clip, cmd);
			const auto fill = [&](float x,float y,float w,float h,wi::Color color)
			{
				wi::image::Draw(nullptr,wi::image::Params(x,y,w,h,color),cmd);
			};
			if (!preview)
				fill(x,y,width,height,wi::Color(14,19,28,255));
			fill(x,y,width,top_height,wi::Color(25,33,47,255));
			fill(x+width-panel,y+top_height,panel,height-top_height,wi::Color(21,27,38,255));
			fill(x+width-panel-1,y+top_height,2,std::max(0.0f,height-top_height-footer),
				resizing_rail ? wi::Color(95,161,255,255) : wi::Color(54,70,91,255));
			fill(x,y+height-footer,width,footer,wi::Color(24,32,45,255));
			if (!preview)
				canvas.Draw(view,cmd);
			device->BindScissorRects(1, &clip, cmd);
			for (const auto& divider : rail_geometry.splits)
				fill(x+divider.bounds.x,y+divider.bounds.y,divider.bounds.width,divider.bounds.height,wi::Color(54,70,91,255));
			ui.Render(view,cmd);
			if (dragging_tab && tab_proposal)
				fill(x+tab_drop_preview.x,y+tab_drop_preview.y,tab_drop_preview.width,tab_drop_preview.height,
					wi::Color(95,161,255,120));
			const wi::graphics::Rect full{0,0,int(view.GetPhysicalWidth()),int(view.GetPhysicalHeight())};
			device->BindScissorRects(1, &full, cmd);
		}
	};

	GraphWorkspace::GraphWorkspace() = default;
	GraphWorkspace::~GraphWorkspace() = default;

	std::string_view GraphWorkspace::MemberName(std::uint64_t asset_id, std::uint64_t member_id) const noexcept
	{
		return state ? state->MemberName(asset_id, member_id) : std::string_view{};
	}

	std::string_view GraphWorkspace::DebugInstanceValues(std::uint64_t asset_id) const noexcept
	{
		if (!state)
			return {};
		const auto found = state->debug_instance_values.find(asset_id);
		return found == state->debug_instance_values.end() ? std::string_view{} :
			std::string_view(found->second);
	}

	bool GraphWorkspace::Open(std::string_view file) noexcept
	{
		try
		{
			if (!state)
				state = std::make_unique<State>();
			state->active = true;
			return file.empty() || state->OpenFile(std::filesystem::path(file));
		}
		catch (const std::exception& e)
		{
			wi::backlog::post(e.what());
			return false;
		}
	}

	bool GraphWorkspace::HasDocument() const noexcept
	{
		return state && (state->document.has_value() || !state->project_file.empty());
	}

	bool GraphWorkspace::IsDirty() const noexcept
	{
		return state && state->document && state->document->IsDirty();
	}

	std::string GraphWorkspace::DocumentTitle() const
	{
		if (!state)
			return {};
		if (state->document)
		{
			const auto& name = state->document->Current().logic.name;
			return name.empty() ? state->document->Path().filename().string() : name;
		}
		return state->project_file.empty() ? std::string{} : state->project_file.stem().string();
	}

	bool GraphWorkspace::SaveDocument() noexcept
	{
		if (!state)
			return false;
		try
		{
			return state->SaveDocument();
		}
		catch (const std::exception& e)
		{
			wi::backlog::post(e.what());
		}
		return false;
	}

	bool GraphWorkspace::CloseDocument(bool discard_changes) noexcept
	{
		if (!state)
			return true;
		try
		{
			return state->CloseDocument(discard_changes);
		}
		catch (const std::exception& e)
		{
			wi::backlog::post(e.what());
		}
		return false;
	}

	bool GraphWorkspace::Active() const noexcept { return state && state->active; }
	bool GraphWorkspace::ShowsScene() const noexcept { return Active() && state->preview; }
	bool GraphWorkspace::IsTyping() const noexcept { return Active() && state->ui.IsTyping(); }
	void GraphWorkspace::Deactivate() noexcept
	{
		if (!state)
			return;
		try
		{
			state->Stop();
			state->active = false;
		}
		catch (...)
		{
			state->active = false;
		}
	}
	bool GraphWorkspace::UpdatesScene() const noexcept
	{
#ifdef BITFORGE_EDITOR_SCRIPT_DEBUG
		if (Active() && state->debug && state->debug->Paused())
			return false;
#endif
		return Active() && (state->preview || state->play_scene);
	}

	bool GraphWorkspace::Text(std::string_view utf8) noexcept
	{
		if (!Active())
			return false;
		try
		{
			if (state->built)
			{
				if (state->ui.IsTyping())
				{
					std::wstring text;
					wi::helper::StringConvert(std::string(utf8), text);
					for (const wchar_t character : text)
						wi::gui::TextInputField::AddInput(character);
					return true;
				}
			}
		}
		catch (const std::exception& e)
		{
			wi::backlog::post(e.what());
		}
		return false;
	}

	bool GraphWorkspace::CanExit() noexcept
	{
		if (!state || !state->document || !state->document->IsDirty())
			return true;
		try
		{
			state->active = true;
			state->Status("Save your graph or undo your edits before exiting.");
		}
		catch (...)
		{
		}
		return false;
	}

	std::size_t GraphWorkspace::ProjectAssetCount() const noexcept
	{
		return state ? state->project_assets.Size() : 0;
	}

	std::filesystem::path GraphWorkspace::ProjectAssetPath(std::size_t index) const
	{
		if (!state || index >= state->project_assets.Size())
			return {};
		auto asset = state->project_assets.Assets().begin();
		std::advance(asset, index);
		return asset->second.file;
	}

	bool GraphWorkspace::RenameProjectContentFile(const std::filesystem::path& source,
		const std::filesystem::path& destination) noexcept
	{
		try
		{
			if (!state || state->project_file.empty() || !state->CanReplace())
				return false;
			std::error_code error;
			const auto source_file = std::filesystem::canonical(source, error);
			if (error || !std::filesystem::is_regular_file(source_file, error) || error)
				return false;
			const auto destination_parent = std::filesystem::canonical(destination.parent_path(), error);
			if (error || !std::filesystem::is_directory(destination_parent, error) || error ||
				destination.filename().empty())
				return false;
			const auto destination_file = destination_parent / destination.filename();
			if (std::filesystem::exists(destination_file, error) || error || destination_file == source_file)
				return false;

			const auto content_asset = std::ranges::find_if(state->project_assets.ContentAssets(),
				[&](const auto& entry) { return entry.second.file == source_file; });
			if (content_asset != state->project_assets.ContentAssets().end())
			{
				bool allowed = false;
				for (const auto& relative_root : state->project_assets.Configuration().content_roots)
				{
					const auto root = std::filesystem::canonical(state->project_file.parent_path() / relative_root, error);
					if (!error && std::filesystem::is_directory(root, error) && !error &&
						IsWithin(source_file, root) && IsWithin(destination_file, root))
					{
						allowed = true;
						break;
					}
					error.clear();
				}
				if (!allowed || destination_file.extension() != source_file.extension())
					return false;
				Diagnostic diagnostic;
				std::filesystem::path problem_file;
				const auto relative_destination = std::filesystem::relative(destination_file,
					state->project_file.parent_path(), error);
				if (error || !MoveProjectAsset(state->project_file, content_asset->first,
					relative_destination, problem_file, diagnostic))
				{
					state->Status(diagnostic.message.empty() ? "Could not rename project asset." : diagnostic.message);
					return false;
				}
				GraphAssetRegistry refreshed;
				if (!state->ReadProjectFile(state->project_file, refreshed))
					return false;
				state->project_assets = std::move(refreshed);
				state->RefreshAssets();
				return true;
			}

			const auto graph = std::ranges::find_if(state->project_assets.Assets(),
				[&](const auto& entry) { return entry.second.file == source_file; });
			if (graph == state->project_assets.Assets().end() || source_file.extension() != ".bf" ||
				destination_file.extension() != source_file.extension())
				return false;
			bool allowed = false;
			for (const auto& relative_root : state->project_assets.Configuration().source_roots)
			{
				const auto root = std::filesystem::canonical(state->project_file.parent_path() / relative_root, error);
				if (!error && std::filesystem::is_directory(root, error) && !error &&
					IsWithin(source_file, root) && IsWithin(destination_file, root))
				{
					allowed = true;
					break;
				}
				error.clear();
			}
			if (!allowed)
				return false;
			std::filesystem::rename(source_file, destination_file, error);
			if (error)
				return false;
			GraphAssetRegistry refreshed;
			if (!state->ReadProjectFile(state->project_file, refreshed))
			{
				std::error_code rollback_error;
				std::filesystem::rename(destination_file, source_file, rollback_error);
				return false;
			}
			state->project_assets = std::move(refreshed);
			state->RefreshAssets();
			return true;
		}
		catch (const std::exception& e)
		{
			if (state)
				state->Status(e.what());
			return false;
		}
		catch (...)
		{
			if (state)
				state->Status("Could not rename project content file.");
			return false;
		}
	}

	bool GraphWorkspace::DuplicateProjectContentAsset(const std::filesystem::path& source,
		std::filesystem::path& duplicate) noexcept
	{
		duplicate.clear();
		try
		{
			if (!state || state->project_file.empty() || !state->CanReplace())
				return false;
			std::error_code error;
			const auto source_file = std::filesystem::canonical(source, error);
			if (error || !std::filesystem::is_regular_file(source_file, error) || error)
				return false;
			const auto asset = std::ranges::find_if(state->project_assets.ContentAssets(),
				[&](const auto& entry) { return entry.second.file == source_file; });
			if (asset == state->project_assets.ContentAssets().end())
				return false;
			const auto parent = source_file.parent_path();
			std::filesystem::path destination;
			for (std::uint32_t suffix = 1; suffix != 10000; ++suffix)
			{
				const auto stem = source_file.stem().string() + " Copy" +
					(suffix == 1 ? std::string{} : " " + std::to_string(suffix));
				destination = parent / (stem + source_file.extension().string());
				if (!std::filesystem::exists(destination, error) && !error)
					break;
				if (error)
					return false;
				destination.clear();
			}
			if (destination.empty())
				return false;
			const auto relative_destination = std::filesystem::relative(destination,
				state->project_file.parent_path(), error);
			if (error)
				return false;
			Diagnostic diagnostic;
			std::filesystem::path problem_file;
			Id duplicate_id = 0;
			if (!DuplicateProjectAsset(state->project_file, asset->first, relative_destination,
				duplicate_id, problem_file, diagnostic))
			{
				state->Status(diagnostic.message.empty() ? "Could not duplicate project asset." : diagnostic.message);
				return false;
			}
			GraphAssetRegistry refreshed;
			if (!state->ReadProjectFile(state->project_file, refreshed))
				return false;
			state->project_assets = std::move(refreshed);
			state->RefreshAssets();
			duplicate = std::move(destination);
			return true;
		}
		catch (const std::exception& e)
		{
			if (state)
				state->Status(e.what());
			return false;
		}
		catch (...)
		{
			if (state)
				state->Status("Could not duplicate project asset.");
			return false;
		}
	}

	bool GraphWorkspace::DeleteProjectContentAsset(const std::filesystem::path& source) noexcept
	{
		try
		{
			if (!state || state->project_file.empty() || !state->CanReplace())
				return false;
			std::error_code error;
			const auto source_file = std::filesystem::canonical(source, error);
			if (error || !std::filesystem::is_regular_file(source_file, error) || error)
				return false;
			const auto asset = std::ranges::find_if(state->project_assets.ContentAssets(),
				[&](const auto& entry) { return entry.second.file == source_file; });
			if (asset == state->project_assets.ContentAssets().end())
				return false;
			Diagnostic diagnostic;
			std::filesystem::path problem_file;
			if (!DeleteProjectAsset(state->project_file, asset->first, problem_file, diagnostic))
			{
				state->Status(diagnostic.message.empty() ? "Could not delete project asset." : diagnostic.message);
				return false;
			}
			GraphAssetRegistry refreshed;
			if (!state->ReadProjectFile(state->project_file, refreshed))
				return false;
			state->project_assets = std::move(refreshed);
			state->RefreshAssets();
			return true;
		}
		catch (const std::exception& e)
		{
			if (state)
				state->Status(e.what());
			return false;
		}
		catch (...)
		{
			if (state)
				state->Status("Could not delete project asset.");
			return false;
		}
	}

	std::size_t GraphWorkspace::ProjectContentRootCount() const noexcept
	{
		return state ? state->project_assets.Configuration().content_roots.size() : 0;
	}

	std::filesystem::path GraphWorkspace::ProjectContentRootPath(std::size_t index) const
	{
		if (!state || index >= state->project_assets.Configuration().content_roots.size())
			return {};
		return (state->project_file.parent_path() /
			state->project_assets.Configuration().content_roots[index]).lexically_normal();
	}

	std::size_t GraphWorkspace::ProjectBrowserRootCount() const noexcept
	{
		return state ? state->project_assets.Configuration().source_roots.size() +
			state->project_assets.Configuration().content_roots.size() : 0;
	}

	std::filesystem::path GraphWorkspace::ProjectBrowserRootPath(std::size_t index) const
	{
		if (!state)
			return {};
		const auto& configuration = state->project_assets.Configuration();
		if (index < configuration.source_roots.size())
			return (state->project_file.parent_path() / configuration.source_roots[index]).lexically_normal();
		index -= configuration.source_roots.size();
		if (index >= configuration.content_roots.size())
			return {};
		return (state->project_file.parent_path() / configuration.content_roots[index]).lexically_normal();
	}

	std::size_t GraphWorkspace::ProjectBrowserRootForPath(const std::filesystem::path& path) const noexcept
	{
		try
		{
			if (!state)
				return SIZE_MAX;
			std::error_code error;
			const auto candidate = std::filesystem::canonical(path, error);
			if (error)
				return SIZE_MAX;
			std::size_t best = SIZE_MAX;
			std::size_t best_depth = 0;
			for (std::size_t index = 0; index < ProjectBrowserRootCount(); ++index)
			{
				const auto root = std::filesystem::canonical(ProjectBrowserRootPath(index), error);
				if (error || !IsWithin(candidate, root))
				{
					error.clear();
					continue;
				}
				const auto depth = static_cast<std::size_t>(std::distance(root.begin(), root.end()));
				if (best == SIZE_MAX || depth > best_depth ||
					(depth == best_depth && ProjectBrowserRootIsContent(index)))
				{
					best = index;
					best_depth = depth;
				}
			}
			return best;
		}
		catch (...)
		{
			return SIZE_MAX;
		}
	}

	bool GraphWorkspace::ProjectBrowserRootIsContent(std::size_t index) const noexcept
	{
		return state && index >= state->project_assets.Configuration().source_roots.size() &&
			index < ProjectBrowserRootCount();
	}

	void GraphWorkspace::Release() noexcept { state.reset(); }

	void GraphWorkspace::Update(const wi::Canvas& view,Bounds workspace,wi::scene::Scene& authored,
		wi::scene::Scene*& rendered,float dt,void* editor,PlaceActor place,
		SelectEntity select_entity,IsEntitySelected is_entity_selected) noexcept
	{
		try
		{
			state->Tick(view,workspace,authored,rendered,dt,editor,place,select_entity,is_entity_selected);
		}
		catch (const std::exception& e)
		{
			rendered = &authored;
			state->Stop();
			state->Status(e.what());
		}
	}

	void GraphWorkspace::Draw(const wi::Canvas& view,Bounds workspace,wi::graphics::CommandList cmd) const noexcept
	{
		try
		{
			if (state->built)
			{
				state->RefreshGeometry(view,workspace);
				state->Draw(view,cmd);
			}
		}
		catch (const std::exception& e)
		{
			wi::backlog::post(e.what());
		}
	}
}
