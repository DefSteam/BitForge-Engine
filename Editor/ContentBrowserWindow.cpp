#include "stdafx.h"
#include "ContentBrowserWindow.h"

#include <set>

using namespace wi::ecs;
using namespace wi::scene;

namespace
{
	bool IsPathWithin(const std::filesystem::path& file, const std::filesystem::path& root)
	{
		auto file_part = file.begin();
		for (auto root_part = root.begin(); root_part != root.end(); ++root_part, ++file_part)
			if (file_part == file.end() || *file_part != *root_part)
				return false;
		return true;
	}

	std::filesystem::path PathFromUtf8(std::string_view text)
	{
		std::u8string encoded;
		encoded.reserve(text.size());
		for (const auto ch : text)
			encoded.push_back(static_cast<char8_t>(static_cast<unsigned char>(ch)));
		return std::filesystem::path(encoded);
	}
}

void ContentBrowserWindow::Create(EditorComponent* _editor)
{
	editor = _editor;
	control_size = 30;

	wi::gui::Window::Create("Content Browser",
		wi::gui::Window::WindowControls::CLOSE | wi::gui::Window::WindowControls::COLLAPSE |
		wi::gui::Window::WindowControls::RESIZE_TOP);
	OnClose([this](wi::gui::EventArgs) {
		if (editor != nullptr)
			editor->SetContentBrowserVisible(false);
	});
	OnResize([this] {
		if (editor != nullptr && !IsCollapsed())
		{
			editor->content_browser_dock_height = GetSize().y;
			editor->main->config.GetSection("layout").Set("content_browser.height", GetSize().y);
		}
	});

	RemoveWidget(&scrollbar_horizontal);

	sortingComboBox.Create("");
	sortingComboBox.AddItem("By recent", SORTING_RECENT);
	sortingComboBox.AddItem("By name", SORTING_NAME);
	sortingComboBox.AddItem("By path", SORTING_PATH);
	sortingComboBox.AddItem("By size", SORTING_SIZE);
	sortingComboBox.SetTooltip("Choose how items are sorted in the content browser.\nBy recent: Most recently used items first\nBy name: Alphabetically by file name\nBy path: Alphabetically by full path\nBy size: Largest files first");
	sortingComboBox.SetLocalizationEnabled(false);
	if (editor->main->config.GetSection("options").Has("content_browser_sorting"))
	{
		current_sorting = (SORTING)editor->main->config.GetSection("options").GetInt("content_browser_sorting");
	}
	sortingComboBox.SetSelected((int)current_sorting);
	sortingComboBox.OnSelect([this](wi::gui::EventArgs args) {
		current_sorting = (SORTING)args.iValue;
		editor->main->config.GetSection("options").Set("content_browser_sorting", args.iValue);
		editor->main->config.Commit();
		if (current_selection != SELECTION_COUNT)
		{
			SetSelection(current_selection);
		}
	});
	AddWidget(&sortingComboBox);
	searchField.Create("");
	searchField.SetDescription("Search files: ");
	searchField.SetTooltip("Filter the current content view by file name or path. Press Enter to apply.");
	searchField.SetLocalizationEnabled(false);
	searchField.OnInputAccepted([this](wi::gui::EventArgs args) {
		search_filter = wi::helper::toUpper(args.sValue);
		if (current_selection != SELECTION_COUNT)
			SetSelection(current_selection);
	});
	AddWidget(&searchField);

	SetVisible(false);
}

static constexpr float separator = 140; // width of the left selection folder buttons and sorting combobox
void ContentBrowserWindow::Render(const wi::Canvas& canvas, wi::graphics::CommandList cmd) const
{
	wi::gui::Window::Render(canvas, cmd);

	if (IsVisible() && !IsCollapsed())
	{
		ApplyScissor(canvas, scissorRect, cmd);
		wi::image::Params params;
		params.pos = XMFLOAT3(translation.x + separator, translation.y + control_size, 0);
		params.siz = XMFLOAT2(2, scale.y - control_size);
		params.color = shadow_color;
		wi::image::Draw(nullptr, params, cmd);
	}
}

void ContentBrowserWindow::Update(const wi::Canvas& canvas, float dt)
{
	wi::gui::Window::Update(canvas, dt);

	SetShadowRadius(6);

	const bool gui_round_enabled = !editor->generalWnd.disableRoundCornersCheckBox.GetCheck();
	constexpr float radius = 15;

	for (int i = 0; i < arraysize(wi::gui::Widget::sprites); ++i)
	{
		if (gui_round_enabled)
		{
			sprites[i].params.enableCornerRounding();
			sprites[i].params.corners_rounding[0].radius = radius;
			sprites[i].params.corners_rounding[1].radius = radius;
			sprites[i].params.corners_rounding[2].radius = radius;
			sprites[i].params.corners_rounding[3].radius = radius;

			openFolderButton.sprites[i].params.enableCornerRounding();
			openFolderButton.sprites[i].params.corners_rounding[0].radius = radius;
			openFolderButton.sprites[i].params.corners_rounding[1].radius = radius;
			openFolderButton.sprites[i].params.corners_rounding[2].radius = radius;
			openFolderButton.sprites[i].params.corners_rounding[3].radius = radius;
			createFolderButton.sprites[i].params.enableCornerRounding();
			createFolderButton.sprites[i].params.corners_rounding[0].radius = radius;
			createFolderButton.sprites[i].params.corners_rounding[1].radius = radius;
			createFolderButton.sprites[i].params.corners_rounding[2].radius = radius;
			createFolderButton.sprites[i].params.corners_rounding[3].radius = radius;
		}
		else
		{
			sprites[i].params.disableCornerRounding();
			openFolderButton.sprites[i].params.disableCornerRounding();
			createFolderButton.sprites[i].params.disableCornerRounding();
		}
	}

	for (auto& x : folderButtons)
	{
		x.font.params.h_align = wi::font::WIFALIGN_LEFT;
		for (auto& y : x.sprites)
		{
			if (gui_round_enabled)
			{
				y.params.enableCornerRounding();
				y.params.corners_rounding[3].radius = radius;
			}
			else
			{
				y.params.disableCornerRounding();
			}
		}
		x.SetShadowRadius(0);
	}
	for (auto& x : itemButtons)
	{
		if (x.sprites[wi::gui::IDLE].textureResource.IsValid())
		{
			x.sprites[wi::gui::IDLE].params.color = wi::Color::White();
		}
		for (auto& y : x.sprites)
		{
			if (gui_round_enabled)
			{
				y.params.enableCornerRounding();
				y.params.corners_rounding[0].radius = radius;
				y.params.corners_rounding[1].radius = radius;
				y.params.corners_rounding[2].radius = radius;
				y.params.corners_rounding[3].radius = radius;
			}
			else
			{
				y.params.disableCornerRounding();
			}
		}
		x.SetShadowRadius(4);
	}

	openFolderButton.SetShadowRadius(0);

	const XMFLOAT4 color_on = sprites[wi::gui::FOCUS].params.color;
	const XMFLOAT4 color_off = sprites[wi::gui::IDLE].params.color;

	for (auto& x : folderButtons)
	{
		x.sprites[wi::gui::IDLE].params.color = color_off;
	}
	if (current_selection < SELECTION_COUNT)
	{
		folderButtons[current_selection].sprites[wi::gui::IDLE].params.color = color_on;
	}

	if (IsVisible() && !IsCollapsed() && current_selection == SELECTION_PROJECT_CONTENT)
	{
		project_content_refresh_timer += dt;
		if (project_content_refresh_timer >= 0.5f)
		{
			project_content_refresh_timer = 0;
			auto snapshot = SnapshotProjectContent();
			if (snapshot != project_content_snapshot)
			{
				project_content_snapshot = std::move(snapshot);
				SetSelection(SELECTION_PROJECT_CONTENT);
			}
		}
	}
	else
	{
		project_content_refresh_timer = 0;
	}
}

void ContentBrowserWindow::ResizeLayout()
{
	wi::gui::Window::ResizeLayout();
	constexpr float padding = 4;
	const float width = GetWidgetAreaSize().x;
	float y = padding;

	sortingComboBox.Detach();
	sortingComboBox.SetPos(XMFLOAT2(translation.x + separator + 10, translation.y + control_size + padding));
	sortingComboBox.SetSize(XMFLOAT2(separator, 25));
	sortingComboBox.AttachTo(this);

	searchField.Detach();
	searchField.SetPos(XMFLOAT2(translation.x + separator * 2 + 105, translation.y + control_size + padding));
	searchField.SetSize(XMFLOAT2(std::max(160.0f, width - separator * 2 - 115), 25));
	searchField.AttachTo(this);

	openFolderButton.Detach();
	openFolderButton.SetPos(XMFLOAT2(translation.x + padding, translation.y + scale.y - openFolderButton.GetSize().y - padding));
	openFolderButton.SetSize(XMFLOAT2(separator - padding * 2, openFolderButton.GetSize().y));
	openFolderButton.AttachTo(this);

	importButton.Detach();
	importButton.SetPos(XMFLOAT2(translation.x + width - separator + padding, translation.y + scale.y - importButton.GetSize().y - padding));
	importButton.SetSize(XMFLOAT2(separator - padding * 2, importButton.GetSize().y));
	importButton.AttachTo(this);

	createFolderField.Detach();
	createFolderField.SetPos(XMFLOAT2(translation.x + separator + 10, translation.y + scale.y - 35));
	createFolderField.SetSize(XMFLOAT2(100, 25));
	createFolderField.AttachTo(this);

	createFolderButton.Detach();
	createFolderButton.SetPos(XMFLOAT2(translation.x + separator + 115, translation.y + scale.y - 35));
	createFolderButton.SetSize(XMFLOAT2(90, 25));
	createFolderButton.AttachTo(this);

	renameFileField.Detach();
	renameFileField.SetPos(XMFLOAT2(translation.x + separator + 210, translation.y + scale.y - 35));
	renameFileField.SetSize(XMFLOAT2(130, 25));
	renameFileField.AttachTo(this);

	renameFileButton.Detach();
	renameFileButton.SetPos(XMFLOAT2(translation.x + separator + 345, translation.y + scale.y - 35));
	renameFileButton.SetSize(XMFLOAT2(85, 25));
	renameFileButton.AttachTo(this);

	duplicateFileButton.Detach();
	duplicateFileButton.SetPos(XMFLOAT2(translation.x + separator + 435, translation.y + scale.y - 35));
	duplicateFileButton.SetSize(XMFLOAT2(85, 25));
	duplicateFileButton.AttachTo(this);

	deleteFileButton.Detach();
	deleteFileButton.SetPos(XMFLOAT2(translation.x + separator + 435, translation.y + scale.y - 65));
	deleteFileButton.SetSize(XMFLOAT2(85, 25));
	deleteFileButton.AttachTo(this);

	revealFileButton.Detach();
	revealFileButton.SetPos(XMFLOAT2(translation.x + separator + 435, translation.y + scale.y - 95));
	revealFileButton.SetSize(XMFLOAT2(85, 25));
	revealFileButton.AttachTo(this);

	size_t seli = 0;
	for (auto& x : folderButtons)
	{
		x.Detach();
		x.SetPos(XMFLOAT2(translation.x + padding, translation.y + control_size + y));
		x.SetSize(XMFLOAT2(separator - padding * 2, x.GetSize().y));
		y += x.GetSize().y + padding;
		x.AttachTo(this);
		seli++;
		if (seli == SELECTION_RECENTFOLDER_BEGIN)
			y += x.GetSize().y + padding;
	}

	y = padding + 10 + 35;

	float sep = separator + 10;
	float hoffset = sep;
	for (auto& x : itemButtons)
	{
		x.SetPos(XMFLOAT2(hoffset, y));
		hoffset += x.GetSize().x + 15;
		if (hoffset + x.GetSize().x >= width)
		{
			hoffset = sep;
			y += x.GetSize().y + 40;
		}
	}
}

void ContentBrowserWindow::RefreshContent()
{
	content_folder = wi::helper::GetCurrentPath() + "/Content/";
	wi::helper::MakePathAbsolute(content_folder);
	if (!wi::helper::DirectoryExists(content_folder))
	{
		content_folder = wi::helper::GetCurrentPath() + "/../Content/";
		wi::helper::MakePathAbsolute(content_folder);
	}

	float hei = 25;
	float wid = 120;

	for (auto& x : folderButtons)
	{
		RemoveWidget(&x);
	}

	if (!editor->recentFilenames.empty())
	{
		wi::gui::Button& button = folderButtons[SELECTION_ALL];
		button.Create("All");
		button.SetTooltip("List all recently used files, not grouped by folders.");
		button.SetLocalizationEnabled(false);
		button.SetSize(XMFLOAT2(wid, hei));
		button.OnClick([this](wi::gui::EventArgs args) {
			SetSelection(SELECTION_ALL);
			});
		AddWidget(&button, wi::gui::Window::AttachmentOptions::NONE);
		if (current_selection == SELECTION_COUNT)
		{
			current_selection = SELECTION_ALL;
		}
	}
	if (wi::helper::DirectoryExists(content_folder + "models"))
	{
		wi::gui::Button& button = folderButtons[SELECTION_MODELS];
		button.Create("Models");
		button.SetTooltip(content_folder + "models");
		button.SetLocalizationEnabled(false);
		button.SetSize(XMFLOAT2(wid, hei));
		button.OnClick([this](wi::gui::EventArgs args) {
			SetSelection(SELECTION_MODELS);
			});
		AddWidget(&button, wi::gui::Window::AttachmentOptions::NONE);
		if (current_selection == SELECTION_COUNT)
		{
			current_selection = SELECTION_MODELS;
		}
	}
	if (wi::helper::DirectoryExists(content_folder + "scripts"))
	{
		wi::gui::Button& button = folderButtons[SELECTION_SCRIPTS];
		button.Create("Scripts");
		button.SetTooltip(content_folder + "scripts");
		button.SetLocalizationEnabled(false);
		button.SetSize(XMFLOAT2(wid, hei));
		button.OnClick([this](wi::gui::EventArgs args) {
			SetSelection(SELECTION_SCRIPTS);
		});
		AddWidget(&button, wi::gui::Window::AttachmentOptions::NONE);
		if (current_selection == SELECTION_COUNT)
		{
			current_selection = SELECTION_SCRIPTS;
		}
	}
	if (editor->graphWorkspace.ProjectAssetCount() != 0)
	{
		wi::gui::Button& button = folderButtons[SELECTION_GRAPHS];
		button.Create("Graphs");
		button.SetTooltip("Graph assets in the open BitForge project");
		button.SetLocalizationEnabled(false);
		button.SetSize(XMFLOAT2(wid, hei));
		button.OnClick([this](wi::gui::EventArgs args) {
			SetSelection(SELECTION_GRAPHS);
		});
		AddWidget(&button, wi::gui::Window::AttachmentOptions::NONE);
		if (current_selection == SELECTION_COUNT)
		{
			current_selection = SELECTION_GRAPHS;
		}
	}
	if (editor->graphWorkspace.ProjectBrowserRootCount() != 0)
	{
		wi::gui::Button& button = folderButtons[SELECTION_PROJECT_CONTENT];
		button.Create("Project Content");
		button.SetTooltip("Supported files under the open project's source and content roots");
		button.SetLocalizationEnabled(false);
		button.SetSize(XMFLOAT2(wid, hei));
		button.OnClick([this](wi::gui::EventArgs args) {
			SetSelection(SELECTION_PROJECT_CONTENT);
		});
		AddWidget(&button, wi::gui::Window::AttachmentOptions::NONE);
		if (current_selection == SELECTION_COUNT)
			current_selection = SELECTION_PROJECT_CONTENT;
	}

	for (size_t i = 0; i < editor->recentFolders.size(); ++i)
	{
		wi::gui::Button& button = folderButtons[SELECTION_RECENTFOLDER_BEGIN + i];
		std::string folder = editor->recentFolders[editor->recentFolders.size() - 1 - i];
		while (!folder.empty() && (folder.back() == '/' || folder.back() == '\\'))
		{
			folder.pop_back();
		}

		const auto last_slash = folder.find_last_of("/\\");
		if (last_slash != folder.npos) {
			folder = folder.substr(last_slash);
		}
		button.Create(folder);
		button.SetTooltip(editor->recentFolders[editor->recentFolders.size() - 1 - i]); // full folder name!
		button.SetLocalizationEnabled(false);
		button.SetSize(XMFLOAT2(wid, hei));
		button.OnClick([this, i](wi::gui::EventArgs args) {
			SetSelection((SELECTION)(SELECTION_RECENTFOLDER_BEGIN + i));
		});
		AddWidget(&button, wi::gui::Window::AttachmentOptions::NONE);
		if (current_selection == SELECTION_COUNT)
		{
			current_selection = (SELECTION)(SELECTION_RECENTFOLDER_BEGIN + i);
		}
	}

	if (current_selection != SELECTION_COUNT)
	{
		SetSelection(current_selection);
	}
}

void ContentBrowserWindow::SetSelection(SELECTION selection)
{
	wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT, [this, selection](uint64_t userdata) {
		current_selection = selection;
		for (auto& x : itemButtons)
		{
			RemoveWidget(&x);
		}
		itemButtons.clear();
		added_items.clear();

		RemoveWidget(&openFolderButton);
		RemoveWidget(&importButton);
		RemoveWidget(&createFolderField);
		RemoveWidget(&createFolderButton);
		RemoveWidget(&renameFileField);
		RemoveWidget(&renameFileButton);
		RemoveWidget(&duplicateFileButton);
		RemoveWidget(&deleteFileButton);
		RemoveWidget(&revealFileButton);
		rename_file_target.clear();
		rename_file_selecting = false;
		duplicate_file_target.clear();
		duplicate_file_selecting = false;
		delete_file_target.clear();
		delete_file_selecting = false;
		reveal_file_selecting = false;
		openFolderButton.Create(ICON_OPEN " Go to location");
		openFolderButton.SetSize(XMFLOAT2(60, 60));

		switch (selection)
		{
		case SELECTION_SCRIPTS:
			AddItems(content_folder + "scripts/", "lua", ICON_SCRIPT);
			AddItems(content_folder + "scripts/", "bf", ICON_SCRIPT);
			AddItems(content_folder + "scripts/", "bfproj", ICON_SCRIPT);
			openFolderButton.OnClick([this](wi::gui::EventArgs args) {
				wi::helper::OpenUrl(content_folder + "scripts/");
				});
			AddWidget(&openFolderButton, wi::gui::Window::AttachmentOptions::NONE);
			break;
		case SELECTION_MODELS:
			AddItems(content_folder + "models/", "wiscene", ICON_OBJECT);
			AddItems(content_folder + "models/", "vrma", ICON_ANIMATION);
			AddItems(content_folder + "models/", "vrm", ICON_HUMANOID);
			AddItems(content_folder + "models/", "gltf", ICON_OBJECT);
			AddItems(content_folder + "models/", "glb", ICON_OBJECT);
			AddItems(content_folder + "models/", "fbx", ICON_OBJECT);
			AddItems(content_folder + "models/", "obj", ICON_OBJECT);
			AddItems(content_folder + "models/", "ply", ICON_OBJECT);
			openFolderButton.OnClick([this](wi::gui::EventArgs args) {
				wi::helper::OpenUrl(content_folder + "models/");
				});
			AddWidget(&openFolderButton, wi::gui::Window::AttachmentOptions::NONE);
			break;
		case SELECTION_GRAPHS:
			for (size_t i = 0; i < editor->graphWorkspace.ProjectAssetCount(); ++i)
			{
				const std::filesystem::path path = editor->graphWorkspace.ProjectAssetPath(i);
				if (!path.empty())
					AddItem(path.string(), ICON_SCRIPT);
			}
			break;
		case SELECTION_PROJECT_CONTENT:
			{
				static const std::set<std::string> supported_extensions{
					"LUA", "BF", "BFPROJ", "WISCENE", "OBJ", "GLTF", "GLB", "VRM", "VRMA", "FBX", "PLY",
					"H", "CPP", "TXT", "MP4", "WEBM", "OGV", "WAV", "OGG", "MP3",
					"FLAC", "PNG", "JPG", "JPEG", "BMP", "TGA", "DDS", "HDR", "EXR"
				};
				const auto root_count = editor->graphWorkspace.ProjectBrowserRootCount();
				if (project_content_root != SIZE_MAX && project_content_root >= root_count)
				{
					project_content_root = SIZE_MAX;
					project_content_folder.clear();
				}
				if (project_content_root == SIZE_MAX && root_count == 1)
					project_content_root = 0;
				if (project_content_root == SIZE_MAX)
				{
					for (std::size_t root_index = 0; root_index < root_count; ++root_index)
					{
						AddFolder(editor->graphWorkspace.ProjectBrowserRootPath(root_index));
					}
				}
				else
				{
					const auto root = editor->graphWorkspace.ProjectBrowserRootPath(project_content_root);
					const auto current = (root / project_content_folder).lexically_normal();
					std::error_code error;
					std::filesystem::directory_iterator it(current, error);
					const std::filesystem::directory_iterator end;
					for (; !error && it != end; it.increment(error))
					{
						if (it->is_directory(error) && !error)
						{
							const auto canonical_root = std::filesystem::canonical(root, error);
							const auto canonical_entry = std::filesystem::canonical(it->path(), error);
							if (!error && IsPathWithin(canonical_entry, canonical_root))
								AddFolder(it->path());
							continue;
						}
						if (error || !it->is_regular_file(error) || error)
							continue;
						const auto canonical_root = std::filesystem::canonical(root, error);
						const auto canonical_entry = std::filesystem::canonical(it->path(), error);
						if (error || !IsPathWithin(canonical_entry, canonical_root))
						{
							error.clear();
							continue;
						}
						const auto extension = wi::helper::toUpper(it->path().extension().string().substr(1));
						if (!supported_extensions.contains(extension))
							continue;
						const std::string icon = extension == "LUA" || extension == "BF" || extension == "BFPROJ" ? ICON_SCRIPT :
							(extension == "WISCENE" || extension == "OBJ" || extension == "GLTF" ||
							 extension == "GLB" || extension == "VRM" || extension == "FBX" || extension == "PLY") ? ICON_OBJECT :
							extension == "VRMA" ? ICON_ANIMATION : ICON_OBJECT;
						AddItem(canonical_entry.string(), icon);
					}
					openFolderButton.Create(project_content_folder.empty() && root_count > 1 ?
						ICON_OPEN " All roots" : project_content_folder.empty() ?
						ICON_OPEN " Open folder" : ICON_OPEN " Up one folder");
					openFolderButton.SetSize(XMFLOAT2(60, 60));
					openFolderButton.OnClick([this, root, root_count, current](wi::gui::EventArgs args) {
						if (!project_content_folder.empty())
						{
							project_content_folder = project_content_folder.parent_path();
							if (project_content_folder == ".")
								project_content_folder.clear();
						}
						else if (root_count > 1)
							project_content_root = SIZE_MAX;
						else
							wi::helper::OpenUrl(current.string());
						if (project_content_root != SIZE_MAX)
						{
							std::error_code error;
							const auto root_real = std::filesystem::canonical(root, error);
							const auto current_real = std::filesystem::canonical(root / project_content_folder, error);
							if (error || !IsPathWithin(current_real, root_real))
							{
								project_content_root = SIZE_MAX;
								project_content_folder.clear();
							}
						}
						SetSelection(SELECTION_PROJECT_CONTENT);
					});
					AddWidget(&openFolderButton, wi::gui::Window::AttachmentOptions::NONE);
					const bool writable_content_root = editor->graphWorkspace.ProjectBrowserRootIsContent(project_content_root);
					if (writable_content_root)
					{
						createFolderField.Create("");
						createFolderField.SetTooltip("New folder name. Use one path component.");
						createFolderField.SetLocalizationEnabled(false);
						createFolderField.SetCancelInputEnabled(false);
						AddWidget(&createFolderField, wi::gui::Window::AttachmentOptions::NONE);
						createFolderButton.Create("Create folder");
						createFolderButton.SetTooltip("Create a folder inside the current project content folder");
						createFolderButton.SetLocalizationEnabled(false);
						createFolderButton.OnClick([this, current](wi::gui::EventArgs args) {
							const auto name = createFolderField.GetValue();
							const auto relative_name = PathFromUtf8(name);
							if (name.empty() || name.find_first_of("/\\:") != std::string::npos ||
								relative_name.has_root_path() || relative_name.has_parent_path() ||
								relative_name == "." || relative_name == "..")
							{
								wi::backlog::post("BitForge Content Browser: enter a single folder name", wi::backlog::LogLevel::Error);
								return;
							}
							wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
								[this, current, relative_name](uint64_t userdata) {
									if (!editor->graphWorkspace.ProjectBrowserRootIsContent(project_content_root))
										return;
									std::error_code error;
									const auto root = std::filesystem::canonical(
										editor->graphWorkspace.ProjectBrowserRootPath(project_content_root), error);
									if (error)
										return;
									const auto active = std::filesystem::canonical(root / project_content_folder, error);
									if (error)
										return;
									const auto selected = std::filesystem::canonical(current, error);
									if (error || active != selected || !IsPathWithin(active, root))
									{
										wi::backlog::post("BitForge Content Browser: active project folder changed", wi::backlog::LogLevel::Error);
										return;
									}
									if (!std::filesystem::create_directory(active / relative_name, error) || error)
									{
										wi::backlog::post("BitForge Content Browser: could not create folder" +
											(error ? ": " + error.message() : ": folder already exists"), wi::backlog::LogLevel::Error);
										return;
									}
									createFolderField.SetValue("");
									SetSelection(SELECTION_PROJECT_CONTENT);
								});
						});
						AddWidget(&createFolderButton, wi::gui::Window::AttachmentOptions::NONE);
					}
					renameFileField.Create("");
					renameFileField.SetTooltip("Select a project file with Rename file, then enter its new filename.");
					renameFileField.SetLocalizationEnabled(false);
					renameFileField.SetCancelInputEnabled(false);
					AddWidget(&renameFileField, wi::gui::Window::AttachmentOptions::NONE);
					renameFileButton.Create("Rename file");
					renameFileButton.SetTooltip("Rename a graph or stable-ID referenced project asset.");
					renameFileButton.SetLocalizationEnabled(false);
					renameFileButton.OnClick([this](wi::gui::EventArgs args) {
						if (rename_file_target.empty())
						{
							rename_file_selecting = true;
							duplicate_file_selecting = false;
							delete_file_selecting = false;
							delete_file_target.clear();
							duplicate_file_target.clear();
							wi::backlog::post("BitForge Content Browser: select a project file to rename");
							return;
						}
						const auto name = renameFileField.GetValue();
						const auto relative_name = PathFromUtf8(name);
						if (name.empty() || name.find_first_of("/\\:") != std::string::npos ||
							relative_name.has_root_path() || relative_name.has_parent_path() ||
							relative_name == "." || relative_name == "..")
						{
							wi::backlog::post("BitForge Content Browser: select one filename", wi::backlog::LogLevel::Error);
							return;
						}
						wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
							[this, destination_name = relative_name](uint64_t userdata) {
								if (!editor->graphWorkspace.RenameProjectContentFile(rename_file_target,
									rename_file_target.parent_path() / destination_name))
								{
									wi::backlog::post("BitForge Content Browser: could not rename this file; only indexed project graphs and referenced assets can be renamed", wi::backlog::LogLevel::Error);
									return;
								}
								rename_file_target.clear();
								renameFileField.SetValue("");
								SetSelection(SELECTION_PROJECT_CONTENT);
							});
					});
					AddWidget(&renameFileButton, wi::gui::Window::AttachmentOptions::NONE);
					if (writable_content_root)
					{
						duplicateFileButton.Create("Duplicate");
						duplicateFileButton.SetTooltip("Duplicate a stable-ID referenced project asset.");
						duplicateFileButton.SetLocalizationEnabled(false);
						duplicateFileButton.OnClick([this](wi::gui::EventArgs args) {
							if (duplicate_file_target.empty())
							{
								duplicate_file_selecting = true;
								rename_file_selecting = false;
								rename_file_target.clear();
								delete_file_selecting = false;
								delete_file_target.clear();
								wi::backlog::post("BitForge Content Browser: select a referenced project asset to duplicate");
								return;
							}
							wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
								[this](uint64_t userdata) {
									std::filesystem::path duplicate;
									if (!editor->graphWorkspace.DuplicateProjectContentAsset(duplicate_file_target, duplicate))
									{
										wi::backlog::post("BitForge Content Browser: only indexed project assets can be duplicated", wi::backlog::LogLevel::Error);
										return;
									}
									duplicate_file_target.clear();
									SetSelection(SELECTION_PROJECT_CONTENT);
								});
						});
						AddWidget(&duplicateFileButton, wi::gui::Window::AttachmentOptions::NONE);
						deleteFileButton.Create("Delete");
						deleteFileButton.SetTooltip("Delete a referenced project asset and remove its stable project reference.");
						deleteFileButton.SetLocalizationEnabled(false);
						deleteFileButton.OnClick([this](wi::gui::EventArgs args) {
							if (delete_file_target.empty())
							{
								delete_file_selecting = true;
								rename_file_selecting = false;
								duplicate_file_selecting = false;
								rename_file_target.clear();
								duplicate_file_target.clear();
								wi::backlog::post("BitForge Content Browser: select a referenced asset, then click Delete again");
								return;
							}
							wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
								[this](uint64_t userdata) {
									if (!editor->graphWorkspace.DeleteProjectContentAsset(delete_file_target))
									{
										wi::backlog::post("BitForge Content Browser: only indexed project assets can be deleted", wi::backlog::LogLevel::Error);
										return;
									}
									delete_file_target.clear();
									SetSelection(SELECTION_PROJECT_CONTENT);
								});
						});
						AddWidget(&deleteFileButton, wi::gui::Window::AttachmentOptions::NONE);
					}
					revealFileButton.Create("Reveal");
					revealFileButton.SetTooltip("Open the selected project file's containing folder on disk");
					revealFileButton.SetLocalizationEnabled(false);
					revealFileButton.OnClick([this](wi::gui::EventArgs args) {
						reveal_file_selecting = true;
						rename_file_selecting = duplicate_file_selecting = delete_file_selecting = false;
						rename_file_target.clear();
						duplicate_file_target.clear();
						delete_file_target.clear();
						wi::backlog::post("BitForge Content Browser: select a project file or folder to reveal on disk");
					});
					AddWidget(&revealFileButton, wi::gui::Window::AttachmentOptions::NONE);
					if (writable_content_root)
					{
						importButton.Create("Import file");
						importButton.SetSize(XMFLOAT2(60, 60));
						importButton.SetTooltip("Copy a file from disk into the current project content folder");
						importButton.OnClick([this, current](wi::gui::EventArgs args) {
							wi::helper::FileDialogParams params;
							params.type = wi::helper::FileDialogParams::OPEN;
							params.description = "Import file";
							params.multiselect = false;
							wi::helper::FileDialog(params, [this, current](std::string file_name) {
								wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT,
									[this, current, file_name = std::move(file_name)](uint64_t userdata) {
										std::error_code error;
										if (!editor->graphWorkspace.ProjectBrowserRootIsContent(project_content_root))
										{
											wi::backlog::post("BitForge Content Browser: project content selection changed before import", wi::backlog::LogLevel::Error);
											return;
										}
										const auto active_root = std::filesystem::canonical(
											editor->graphWorkspace.ProjectBrowserRootPath(project_content_root), error);
										if (error)
										{
											wi::backlog::post("BitForge Content Browser: active project content root is unavailable", wi::backlog::LogLevel::Error);
											return;
										}
										const auto active_folder = std::filesystem::canonical(active_root / project_content_folder, error);
										if (error)
										{
											wi::backlog::post("BitForge Content Browser: active project content folder is unavailable", wi::backlog::LogLevel::Error);
											return;
										}
										const auto selected_folder = std::filesystem::canonical(current, error);
										if (error || !IsPathWithin(active_folder, active_root) || active_folder != selected_folder)
									{
										wi::backlog::post("BitForge Content Browser: import folder changed before the file dialog completed", wi::backlog::LogLevel::Error);
										return;
									}
									const auto source = std::filesystem::canonical(file_name, error);
									if (error || !std::filesystem::is_regular_file(source, error) || error)
									{
										wi::backlog::post("BitForge Content Browser: selected import is not a regular file", wi::backlog::LogLevel::Error);
										return;
									}
									const auto destination = current / source.filename();
									if (std::filesystem::exists(destination, error) || error)
									{
										wi::backlog::post("BitForge Content Browser: import destination already exists or cannot be checked", wi::backlog::LogLevel::Error);
										return;
									}
									std::filesystem::copy_file(source, destination, std::filesystem::copy_options::none, error);
									if (error)
									{
										wi::backlog::post("BitForge Content Browser: could not import file: " + error.message(), wi::backlog::LogLevel::Error);
										return;
									}
									SetSelection(SELECTION_PROJECT_CONTENT);
									});
							});
						});
						AddWidget(&importButton, wi::gui::Window::AttachmentOptions::NONE);
					}
				}
			}
			break;
		case SELECTION_ALL:
			for (size_t i = 0; i < editor->recentFilenames.size(); ++i)
			{
				const std::string& fileName = editor->recentFilenames[editor->recentFilenames.size() - 1 - i];
				std::string ext = wi::helper::toUpper(wi::helper::GetExtensionFromFileName(fileName));
				if (!ext.compare("LUA"))
				{
					AddItem(fileName, ICON_SCRIPT);
				}
				else if (!ext.compare("BF") || !ext.compare("BFPROJ"))
				{
					AddItem(fileName, ICON_SCRIPT);
				}
				else if (!ext.compare("WISCENE"))
				{
					AddItem(fileName, ICON_OBJECT);
				}
				else if (!ext.compare("VRMA"))
				{
					AddItem(fileName, ICON_ANIMATION);
				}
				else if (!ext.compare("VRM"))
				{
					AddItem(fileName, ICON_HUMANOID);
				}
				else if (!ext.compare("GLTF"))
				{
					AddItem(fileName, ICON_OBJECT);
				}
				else if (!ext.compare("GLB"))
				{
					AddItem(fileName, ICON_OBJECT);
				}
				else if (!ext.compare("FBX"))
				{
					AddItem(fileName, ICON_OBJECT);
				}
				else if (!ext.compare("OBJ"))
				{
					AddItem(fileName, ICON_OBJECT);
				}
				else if (!ext.compare("PLY"))
				{
					AddItem(fileName, ICON_OBJECT);
				}
			}
			break;
		default:
			{
				size_t i = selection - SELECTION_RECENTFOLDER_BEGIN;
				i = std::min(i, editor->recentFolders.size() - 1);
				const std::string& folder = editor->recentFolders[editor->recentFolders.size() - 1 - i];
				AddItems(folder, "wiscene", ICON_OBJECT);
				AddItems(folder, "vrma", ICON_ANIMATION);
				AddItems(folder, "vrm", ICON_HUMANOID);
				AddItems(folder, "gltf", ICON_OBJECT);
				AddItems(folder, "glb", ICON_OBJECT);
				AddItems(folder, "fbx", ICON_OBJECT);
				AddItems(folder, "obj", ICON_OBJECT);
				AddItems(folder, "ply", ICON_OBJECT);
				AddItems(folder, "lua", ICON_SCRIPT);
				AddItems(folder, "bf", ICON_SCRIPT);
				AddItems(folder, "bfproj", ICON_SCRIPT);
				openFolderButton.OnClick([folder](wi::gui::EventArgs args) {
					wi::helper::OpenUrl(folder);
				});
				AddWidget(&openFolderButton, wi::gui::Window::AttachmentOptions::NONE);
			}
			break;
		}

		SortAndCreateItemButtons();
		if (selection == SELECTION_PROJECT_CONTENT)
			project_content_snapshot = SnapshotProjectContent();

		for (auto& x : itemButtons)
		{
			AddWidget(&x);
		}

		editor->generalWnd.RefreshTheme();

	});
}

void ContentBrowserWindow::AddItems(const std::string& folder, const std::string& extension, const std::string& icon)
{
	// Folders parse:
	wi::helper::GetFolderNamesInDirectory(folder, [&](const std::string& folderName) {
		const std::string itemName = folderName.substr(folder.size()) + "." + extension;
		const std::string fileName = folderName + "/" + itemName;
		if (wi::helper::FileExists(fileName))
		{
			AddItem(fileName, icon);
		}
	});

	// Individual items:
	wi::helper::GetFileNamesInDirectory(folder, [&](const std::string& fileName) {
		AddItem(fileName, icon);
		}, extension);
}

void ContentBrowserWindow::AddItem(const std::string& fileName, const std::string& icon)
{
	if (!wi::helper::FileExists(fileName))
		return;

	for (const auto& item : added_items)
	{
		if (item.fileName == fileName)
			return;
	}

	ItemInfo info;
	info.fileName = fileName;
	info.icon = icon;
	info.file_size = wi::helper::FileSize(fileName);

	// Find index in recent filenames list (lower - more recent)
	info.recent_index = SIZE_MAX;
	for (size_t i = 0; i < editor->recentFilenames.size(); ++i)
	{
		// Check from the end (most recent) to beginning
		const size_t idx = editor->recentFilenames.size() - 1 - i;
		if (editor->recentFilenames[idx] == fileName)
		{
			info.recent_index = i;
			break;
		}
	}

	added_items.push_back(info);
}

void ContentBrowserWindow::AddFolder(const std::filesystem::path& path)
{
	std::error_code error;
	const auto canonical_path = std::filesystem::canonical(path, error);
	if (error || !std::filesystem::is_directory(canonical_path, error) || error)
		return;
	for (std::size_t i = 0; i < editor->graphWorkspace.ProjectBrowserRootCount(); ++i)
	{
		const auto root = std::filesystem::canonical(editor->graphWorkspace.ProjectBrowserRootPath(i), error);
		if (error)
			continue;
		if (!IsPathWithin(canonical_path, root))
			continue;
		ItemInfo info;
		info.fileName = canonical_path.string();
		info.icon = ICON_OPEN;
		info.is_folder = true;
		info.recent_index = SIZE_MAX;
		info.file_size = 0;
		if (std::ranges::none_of(added_items, [&](const ItemInfo& item) { return item.fileName == info.fileName; }))
			added_items.push_back(std::move(info));
		return;
	}
}

ContentBrowserWindow::ContentSnapshot ContentBrowserWindow::SnapshotProjectContent() const
{
	ContentSnapshot snapshot;
	std::vector<std::filesystem::path> directories;
	if (project_content_root == SIZE_MAX)
	{
		for (std::size_t i = 0; i < editor->graphWorkspace.ProjectBrowserRootCount(); ++i)
			directories.push_back(editor->graphWorkspace.ProjectBrowserRootPath(i));
	}
	else
	{
		directories.push_back((editor->graphWorkspace.ProjectBrowserRootPath(project_content_root) /
			project_content_folder).lexically_normal());
	}
	for (const auto& directory : directories)
	{
		std::error_code error;
		const auto directory_time = std::filesystem::last_write_time(directory, error);
		if (!error)
			snapshot.emplace_back(directory, directory_time);
		std::filesystem::directory_iterator it(directory, error);
		const std::filesystem::directory_iterator end;
		for (; !error && it != end; it.increment(error))
		{
			const auto modified = it->last_write_time(error);
			if (!error)
				snapshot.emplace_back(it->path(), modified);
		}
	}
	std::sort(snapshot.begin(), snapshot.end(), [](const auto& a, const auto& b) {
		return a.first.generic_string() < b.first.generic_string();
	});
	return snapshot;
}

void ContentBrowserWindow::SortAndCreateItemButtons()
{
	if (!search_filter.empty())
	{
		std::erase_if(added_items, [this](const ItemInfo& item) {
			return wi::helper::toUpper(item.fileName).find(search_filter) == std::string::npos;
		});
	}
	switch (current_sorting)
	{
	case SORTING_RECENT:
		std::stable_sort(added_items.begin(), added_items.end(), [](const ItemInfo& a, const ItemInfo& b) {
			if (a.is_folder != b.is_folder)
				return a.is_folder;
			return a.recent_index < b.recent_index;
		});
		break;
	case SORTING_NAME:
		std::sort(added_items.begin(), added_items.end(), [](const ItemInfo& a, const ItemInfo& b) {
			if (a.is_folder != b.is_folder)
				return a.is_folder;
			return wi::helper::toUpper(wi::helper::GetFileNameFromPath(a.fileName)) < wi::helper::toUpper(wi::helper::GetFileNameFromPath(b.fileName));
		});
		break;
	case SORTING_PATH:
		std::sort(added_items.begin(), added_items.end(), [](const ItemInfo& a, const ItemInfo& b) {
			if (a.is_folder != b.is_folder)
				return a.is_folder;
			return wi::helper::toUpper(a.fileName) < wi::helper::toUpper(b.fileName);
		});
		break;
	case SORTING_SIZE:
		std::sort(added_items.begin(), added_items.end(), [](const ItemInfo& a, const ItemInfo& b) {
			if (a.is_folder != b.is_folder)
				return a.is_folder;
			return a.file_size > b.file_size;
		});
		break;
	default:
		break;
	}

	for (const auto& item : added_items)
	{
		CreateItemButton(item.fileName, item.icon, item.is_folder);
	}
}

void ContentBrowserWindow::CreateItemButton(const std::string& fileName, const std::string& icon, bool is_folder)
{
	static constexpr auto siz = XMFLOAT2(240, 120);

	std::error_code file_error;
	if (is_folder ? !std::filesystem::is_directory(fileName, file_error) || file_error :
		!wi::helper::FileExists(fileName))
		return;

	const std::string itemName = wi::helper::GetFileNameFromPath(fileName);
	const std::string folderName = wi::helper::GetDirectoryFromPath(fileName);
	const std::string extension = wi::helper::toUpper(wi::helper::GetExtensionFromFileName(fileName));

	wi::gui::Button& button = itemButtons.emplace_back();
	button.Create(icon);
	button.SetSize(siz);
	button.SetLocalizationEnabled(false);
	button.SetDescription(itemName);
	button.OnClick([this, fileName, is_folder](wi::gui::EventArgs args) {
		if (reveal_file_selecting)
		{
			std::error_code error;
			const auto path = std::filesystem::canonical(fileName, error);
			if (error || (!std::filesystem::is_regular_file(path, error) &&
				!std::filesystem::is_directory(path, error)) || error)
			{
				reveal_file_selecting = false;
				wi::backlog::post("BitForge Content Browser: selected path is unavailable", wi::backlog::LogLevel::Error);
				return;
			}
			bool project_owned = false;
			for (std::size_t i = 0; i < editor->graphWorkspace.ProjectBrowserRootCount(); ++i)
			{
				const auto root = std::filesystem::canonical(editor->graphWorkspace.ProjectBrowserRootPath(i), error);
				if (!error && IsPathWithin(path, root))
				{
					project_owned = true;
					break;
				}
				error.clear();
			}
			reveal_file_selecting = false;
			if (!project_owned)
			{
				wi::backlog::post("BitForge Content Browser: reveal is limited to configured project roots", wi::backlog::LogLevel::Error);
				return;
			}
			wi::helper::OpenUrl((std::filesystem::is_directory(path) ? path : path.parent_path()).string());
			return;
		}
		if (delete_file_selecting && !is_folder)
		{
			std::error_code error;
			const auto file = std::filesystem::canonical(fileName, error);
			if (!error)
			{
				for (std::size_t i = 0; i < editor->graphWorkspace.ProjectContentRootCount(); ++i)
				{
					const auto root = std::filesystem::canonical(editor->graphWorkspace.ProjectContentRootPath(i), error);
					if (!error && IsPathWithin(file, root))
					{
						delete_file_target = file;
						delete_file_selecting = false;
						return;
					}
					error.clear();
				}
			}
			delete_file_selecting = false;
			wi::backlog::post("BitForge Content Browser: selected file is outside project content", wi::backlog::LogLevel::Error);
			return;
		}
		if (duplicate_file_selecting && !is_folder)
		{
			std::error_code error;
			const auto file = std::filesystem::canonical(fileName, error);
			if (!error)
			{
				for (std::size_t i = 0; i < editor->graphWorkspace.ProjectContentRootCount(); ++i)
				{
					const auto root = std::filesystem::canonical(editor->graphWorkspace.ProjectContentRootPath(i), error);
					if (!error && IsPathWithin(file, root))
					{
						duplicate_file_target = file;
						duplicate_file_selecting = false;
						return;
					}
					error.clear();
				}
			}
			duplicate_file_selecting = false;
			wi::backlog::post("BitForge Content Browser: selected file is outside project content", wi::backlog::LogLevel::Error);
			return;
		}
		if (rename_file_selecting && !is_folder)
		{
			std::error_code error;
			const auto file = std::filesystem::canonical(fileName, error);
			if (!error)
			{
				if (editor->graphWorkspace.ProjectBrowserRootForPath(file) != SIZE_MAX)
				{
					rename_file_target = file;
					renameFileField.SetValue(wi::helper::GetFileNameFromPath(fileName));
					rename_file_selecting = false;
					return;
				}
			}
			rename_file_selecting = false;
			wi::backlog::post("BitForge Content Browser: selected file is outside project content", wi::backlog::LogLevel::Error);
			return;
		}
		wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT, [this, fileName, is_folder](uint64_t userdata) {
			if (is_folder)
			{
				const auto folder = std::filesystem::path(fileName);
				const auto root_index = editor->graphWorkspace.ProjectBrowserRootForPath(folder);
				if (root_index != SIZE_MAX)
				{
					std::error_code error;
					const auto root = std::filesystem::canonical(
						editor->graphWorkspace.ProjectBrowserRootPath(root_index), error);
					project_content_root = root_index;
					project_content_folder = std::filesystem::relative(folder, root, error);
					if (error)
					{
						project_content_root = SIZE_MAX;
						project_content_folder.clear();
						return;
					}
					if (project_content_folder == ".")
						project_content_folder.clear();
					SetSelection(SELECTION_PROJECT_CONTENT);
				}
				else
				{
					wi::backlog::post("BitForge Content Browser: selected folder is outside configured project roots: " + folder.string(),
						wi::backlog::LogLevel::Error);
				}
				return;
			}
			editor->Open(fileName);
			editor->SetContentBrowserVisible(false);
			});
		});
	button.OnRightClick([this, fileName, extension, is_folder](wi::gui::EventArgs args) {
		wi::eventhandler::Subscribe_Once(wi::eventhandler::EVENT_THREAD_SAFE_POINT, [this, fileName, extension, is_folder](uint64_t userdata) {
			if (is_folder)
			{
				wi::helper::OpenUrl(fileName);
				return;
			}
			if (extension != "BF" && extension != "BFPROJ")
				editor->NewScene();
			editor->Open(fileName);
			});
		if (!is_folder)
			editor->SetContentBrowserVisible(false);
		});
	button.font_description.params.h_align = wi::font::WIFALIGN_CENTER;
	button.font_description.params.v_align = wi::font::WIFALIGN_TOP;
	button.font.params.size = 42;
	button.SetTooltip(fileName + "\nSize: " + wi::helper::GetMemorySizeText(wi::helper::FileSize(fileName)));
	if (extension.compare("WISCENE") == 0)
	{
		wi::Archive::Header archive_header;
		wi::graphics::Texture archiveThumbnail = wi::Archive::PeekThumbnail(fileName, &archive_header);
		if (archiveThumbnail.IsValid())
		{
			for (int i = 0; i < arraysize(sprites); ++i)
			{
				button.sprites[i].textureResource.SetTexture(archiveThumbnail);
			}
			button.SetText("");
		}
		button.SetTooltip(button.GetTooltip() + "\nVersion: " + std::to_string(archive_header.version) + (archive_header.properties.bits.compressed ? "\nCompressed : true" : "\nCompressed : false"));
	}
	else
	{
		std::string thumbnailName = folderName + "/thumbnail.png";
		if (wi::helper::FileExists(thumbnailName))
		{
			wi::Resource thumbnail = wi::resourcemanager::Load(thumbnailName);
			if (thumbnail.IsValid())
			{
				for (int i = 0; i < arraysize(sprites); ++i)
				{
					button.sprites[i].textureResource = thumbnail;
				}
				button.SetText("");
			}
		}
	}
	if (extension == "BF" || extension == "BFPROJ")
		button.SetTooltip(button.GetTooltip() + "\n\nLeft-click: Open graph workspace\nRight-click: Open graph workspace");
	else
		button.SetTooltip(button.GetTooltip() + "\n\nLeft-click: Merge into current scene\nRight-click: Open in new scene tab");
}
