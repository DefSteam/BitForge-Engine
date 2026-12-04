#pragma once

class EditorComponent;

class OutputLogWindow : public wi::gui::Window
{
public:
	void Create(EditorComponent* editor);
	void Update(const wi::Canvas& canvas, float dt) override;
	void ResizeLayout() override;

	EditorComponent* editor = nullptr;
	wi::gui::CheckBox infoCheckBox;
	wi::gui::CheckBox successCheckBox;
	wi::gui::CheckBox warningCheckBox;
	wi::gui::CheckBox errorCheckBox;
	wi::gui::Label infoLabel;
	wi::gui::Label successLabel;
	wi::gui::Label warningLabel;
	wi::gui::Label errorLabel;
	wi::gui::TextInputField searchField;
	wi::gui::Button copyButton;
	wi::gui::Button clearButton;
	wi::gui::Label logLabel;

	bool show_info = true;
	bool show_success = true;
	bool show_warnings = true;
	bool show_errors = true;
	std::string search_filter;
	std::string displayed_text;
	float refresh_timer = 0;

	void RefreshLog();
};
