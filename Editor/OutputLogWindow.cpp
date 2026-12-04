#include "stdafx.h"
#include "OutputLogWindow.h"

#include <ctime>
#include <iomanip>
#include <sstream>

namespace
{
	std::wstring Utf8ToWide(std::string_view text)
	{
		std::wstring result;
		result.reserve(text.size());
		for (std::size_t i = 0; i < text.size();)
		{
			const auto lead = static_cast<unsigned char>(text[i++]);
			uint32_t codepoint = 0xFFFD;
			std::size_t continuation_count = 0;
			if (lead < 0x80)
			{
				codepoint = lead;
			}
			else if ((lead & 0xE0) == 0xC0)
			{
				codepoint = lead & 0x1F;
				continuation_count = 1;
			}
			else if ((lead & 0xF0) == 0xE0)
			{
				codepoint = lead & 0x0F;
				continuation_count = 2;
			}
			else if ((lead & 0xF8) == 0xF0)
			{
				codepoint = lead & 0x07;
				continuation_count = 3;
			}

			bool valid = i + continuation_count <= text.size();
			for (std::size_t j = 0; valid && j < continuation_count; ++j)
			{
				const auto next = static_cast<unsigned char>(text[i + j]);
				valid = (next & 0xC0) == 0x80;
				if (valid)
					codepoint = (codepoint << 6) | (next & 0x3F);
			}
			if (valid)
			{
				i += continuation_count;
				const bool overlong = (continuation_count == 1 && codepoint < 0x80) ||
					(continuation_count == 2 && codepoint < 0x800) ||
					(continuation_count == 3 && codepoint < 0x10000);
				if (overlong || codepoint > 0x10FFFF || (codepoint >= 0xD800 && codepoint <= 0xDFFF))
					codepoint = 0xFFFD;
			}
			else
			{
				codepoint = 0xFFFD;
			}

			if constexpr (sizeof(wchar_t) == 2)
			{
				if (codepoint > 0xFFFF)
				{
					codepoint -= 0x10000;
					result.push_back(static_cast<wchar_t>(0xD800 + (codepoint >> 10)));
					result.push_back(static_cast<wchar_t>(0xDC00 + (codepoint & 0x3FF)));
				}
				else
				{
					result.push_back(static_cast<wchar_t>(codepoint));
				}
			}
			else
			{
				result.push_back(static_cast<wchar_t>(codepoint));
			}
		}
		return result;
	}

	std::string TimestampText(std::chrono::system_clock::time_point timestamp)
	{
		if (timestamp == std::chrono::system_clock::time_point{})
			return "--:--:--";
		const std::time_t time = std::chrono::system_clock::to_time_t(timestamp);
		std::tm local{};
#if defined(_WIN32)
		localtime_s(&local, &time);
#else
		localtime_r(&time, &local);
#endif
		std::ostringstream stream;
		stream << std::put_time(&local, "%H:%M:%S");
		return stream.str();
	}
}

void OutputLogWindow::Create(EditorComponent* _editor)
{
	editor = _editor;
	control_size = 28;
	Window::Create("Output Log",
		wi::gui::Window::WindowControls::CLOSE | wi::gui::Window::WindowControls::COLLAPSE |
		wi::gui::Window::WindowControls::RESIZE_TOP);
	OnClose([this](wi::gui::EventArgs) {
		if (editor != nullptr)
			editor->SetOutputLogVisible(false);
	});
	OnResize([this] {
		if (editor != nullptr && !IsCollapsed())
		{
			editor->output_log_dock_height = GetSize().y;
			editor->main->config.GetSection("layout").Set("output_log.height", GetSize().y);
		}
	});
	RemoveWidget(&scrollbar_horizontal);

	auto make_filter = [this](wi::gui::CheckBox& box, const std::string& text) {
		box.Create("");
		box.SetCheck(true);
		box.SetTooltip("Show " + text + " log entries");
		box.SetLocalizationEnabled(false);
		AddWidget(&box);
	};
	auto make_filter_label = [this](wi::gui::Label& label, const std::string& text, wi::Color color) {
		label.Create(text);
		label.SetColor(wi::Color::Transparent());
		label.font.params.color = color;
		label.font.params.h_align = wi::font::WIFALIGN_LEFT;
		label.font.params.v_align = wi::font::WIFALIGN_CENTER;
		label.SetLocalizationEnabled(false);
		AddWidget(&label);
	};
	make_filter(infoCheckBox, "Info");
	make_filter_label(infoLabel, "Info", wi::Color(205, 218, 236, 255));
	infoCheckBox.OnClick([this](wi::gui::EventArgs) { show_info = !show_info; RefreshLog(); });
	make_filter(successCheckBox, "Success");
	make_filter_label(successLabel, "Success", wi::Color(95, 214, 157, 255));
	successCheckBox.OnClick([this](wi::gui::EventArgs) { show_success = !show_success; RefreshLog(); });
	make_filter(warningCheckBox, "Warnings");
	make_filter_label(warningLabel, "Warnings", wi::Color(255, 204, 102, 255));
	warningCheckBox.OnClick([this](wi::gui::EventArgs) { show_warnings = !show_warnings; RefreshLog(); });
	make_filter(errorCheckBox, "Errors");
	make_filter_label(errorLabel, "Errors", wi::Color(255, 130, 130, 255));
	errorCheckBox.OnClick([this](wi::gui::EventArgs) { show_errors = !show_errors; RefreshLog(); });

	searchField.Create("");
	searchField.SetDescription("Search");
	searchField.SetTooltip("Filter output log entries by message text");
	searchField.SetLocalizationEnabled(false);
	searchField.OnInput([this](wi::gui::EventArgs args) {
		search_filter = wi::helper::toUpper(args.sValue);
		RefreshLog();
	});
	AddWidget(&searchField);

	copyButton.Create("Copy");
	copyButton.SetTooltip("Copy the visible filtered log entries to the clipboard");
	copyButton.SetLocalizationEnabled(false);
	copyButton.OnClick([this](wi::gui::EventArgs) {
		wi::helper::SetClipboardText(Utf8ToWide(displayed_text));
	});
	AddWidget(&copyButton);

	clearButton.Create("Clear");
	clearButton.SetTooltip("Clear the in-memory output log");
	clearButton.SetLocalizationEnabled(false);
	clearButton.OnClick([this](wi::gui::EventArgs) {
		wi::backlog::clear();
		RefreshLog();
	});
	AddWidget(&clearButton);

	logLabel.Create("");
	logLabel.SetWrapEnabled(false);
	logLabel.font.params.size = 13;
	logLabel.font.params.h_align = wi::font::WIFALIGN_LEFT;
	logLabel.font.params.v_align = wi::font::WIFALIGN_TOP;
	logLabel.font.params.color = wi::Color(220, 228, 240, 255);
	logLabel.SetColor(wi::Color(17, 24, 35, 235), wi::gui::IDLE);
	logLabel.scrollbar.SetEnabled(true);
	AddWidget(&logLabel);

	SetSize(XMFLOAT2(800, 250));
	SetVisible(false);
	RefreshLog();
}

void OutputLogWindow::Update(const wi::Canvas& canvas, float dt)
{
	Window::Update(canvas, dt);
	if (IsVisible() && !IsCollapsed())
	{
		refresh_timer += dt;
		if (refresh_timer >= 0.25f)
		{
			refresh_timer = 0;
			RefreshLog();
		}
	}
}

void OutputLogWindow::ResizeLayout()
{
	Window::ResizeLayout();
	const float x = translation.x + 6;
	const float controls_y = translation.y + control_size + 4;
	const float width = GetWidgetAreaSize().x;
	const float filter_group_width = 88;
	const float button_width = 58;
	const float search_x = x + filter_group_width * 4 + 10;
	const float search_width = std::max(80.0f, width - filter_group_width * 4 - button_width * 2 - 28);

	wi::gui::CheckBox* filters[] = { &infoCheckBox, &successCheckBox, &warningCheckBox, &errorCheckBox };
	wi::gui::Label* labels[] = { &infoLabel, &successLabel, &warningLabel, &errorLabel };
	for (std::size_t i = 0; i < std::size(filters); ++i)
	{
		filters[i]->Detach();
		filters[i]->SetPos(XMFLOAT2(x + filter_group_width * i, controls_y));
		filters[i]->SetSize(XMFLOAT2(22, 24));
		filters[i]->AttachTo(this);
		labels[i]->Detach();
		labels[i]->SetPos(XMFLOAT2(x + filter_group_width * i + 26, controls_y));
		labels[i]->SetSize(XMFLOAT2(filter_group_width - 28, 24));
		labels[i]->AttachTo(this);
	}
	searchField.Detach();
	searchField.SetPos(XMFLOAT2(search_x, controls_y));
	searchField.SetSize(XMFLOAT2(search_width, 24));
	searchField.AttachTo(this);
	copyButton.Detach();
	copyButton.SetPos(XMFLOAT2(translation.x + scale.x - button_width * 2 - 10, controls_y));
	copyButton.SetSize(XMFLOAT2(button_width, 24));
	copyButton.AttachTo(this);
	clearButton.Detach();
	clearButton.SetPos(XMFLOAT2(translation.x + scale.x - button_width - 6, controls_y));
	clearButton.SetSize(XMFLOAT2(button_width, 24));
	clearButton.AttachTo(this);
	logLabel.Detach();
	logLabel.SetPos(XMFLOAT2(x, controls_y + 28));
	logLabel.SetSize(XMFLOAT2(std::max(0.0f, width - 12), std::max(0.0f, scale.y - control_size - 38)));
	logLabel.AttachTo(this);
}

void OutputLogWindow::RefreshLog()
{
	const std::string search = search_filter.empty() ? wi::helper::toUpper(searchField.GetCurrentInputValue()) : search_filter;
	const auto entries = wi::backlog::GetEntries();
	std::vector<std::string> lines;
	lines.reserve(entries.size());
	for (const auto& entry : entries)
	{
		bool visible = false;
		switch (entry.level)
		{
		case wi::backlog::LogLevel::Success: visible = show_success; break;
		case wi::backlog::LogLevel::Warning: visible = show_warnings; break;
		case wi::backlog::LogLevel::Error: visible = show_errors; break;
		default: visible = show_info; break;
		}
		if (!visible || (!search.empty() && wi::helper::toUpper(entry.text).find(search) == std::string::npos))
			continue;
		lines.push_back("[" + TimestampText(entry.timestamp) + "] " + entry.text);
	}
	if (lines.size() > 300)
		lines.erase(lines.begin(), lines.end() - 300);
	displayed_text.clear();
	constexpr std::size_t max_display_bytes = 128 * 1024;
	for (const auto& line : lines)
	{
		if (displayed_text.size() + line.size() > max_display_bytes)
			break;
		displayed_text += line;
	}
	logLabel.SetText(displayed_text.empty() ? "No output matches the current filters." : displayed_text);
}
