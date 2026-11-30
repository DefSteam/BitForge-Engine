#include "internal.hpp"

namespace veyra {

Result<void> UIContext::set_text(WidgetHandle handle, std::string_view text) {
    if (!valid_utf8(text)) return UIError::InvalidGeometry;
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (checked.value()->type != WidgetType::TextBox && checked.value()->type != WidgetType::RichTextBlock &&
        checked.value()->type != WidgetType::ExpandableArea && checked.value()->type != WidgetType::Button &&
        checked.value()->type != WidgetType::EditableText && checked.value()->type != WidgetType::CheckBox &&
        checked.value()->type != WidgetType::RadioButton)
        return UIError::InvalidParent;
    checked.value()->text.assign(text);
    checked.value()->authored_text.assign(text);
    checked.value()->cursor = checked.value()->text.size();
    checked.value()->selection_anchor = checked.value()->cursor;
    impl_->layout_dirty = true;
    impl_->paint_dirty = true;
    return {};
}

Result<void> UIContext::set_checked(WidgetHandle handle, bool checked) {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    Widget& widget = *result.value();
    if (widget.type != WidgetType::CheckBox && widget.type != WidgetType::RadioButton) return UIError::InvalidParent;
    if (widget.type == WidgetType::RadioButton && checked) {
        for (Widget& other : impl_->widgets)
            if (other.alive && other.type == WidgetType::RadioButton && other.group == widget.group) other.checked = false;
    }
    widget.checked = checked;
    impl_->paint_dirty = true;
    return {};
}

Result<bool> UIContext::is_checked(WidgetHandle handle) const {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    if (result.value()->type != WidgetType::CheckBox && result.value()->type != WidgetType::RadioButton) return UIError::InvalidParent;
    return result.value()->checked;
}

Result<void> UIContext::set_value(WidgetHandle handle, float value) {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    Widget& widget = *result.value();
    if (widget.type != WidgetType::Slider && widget.type != WidgetType::ProgressBar &&
        widget.type != WidgetType::SpinBox && widget.type != WidgetType::RadialProgressBar) return UIError::InvalidParent;
    if (!std::isfinite(value) || value < widget.minimum || value > widget.maximum) return UIError::InvalidGeometry;
    if (widget.value == value) return {};
    const float previous_intrinsic_width = impl_->intrinsic_width(widget);
    widget.value = value;
    if (impl_->intrinsic_width(widget) != previous_intrinsic_width) impl_->layout_dirty = true;
    impl_->paint_dirty = true;
    return {};
}

Result<float> UIContext::value(WidgetHandle handle) const {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    if (result.value()->type != WidgetType::Slider && result.value()->type != WidgetType::ProgressBar &&
        result.value()->type != WidgetType::SpinBox && result.value()->type != WidgetType::RadialProgressBar) return UIError::InvalidParent;
    return result.value()->value;
}

Result<void> UIContext::set_progress_fill_style(WidgetHandle handle, ProgressFillStyle style) {
    auto widget = impl_->lookup(handle);
    if (!widget) return widget.error();
    if (widget.value()->type != WidgetType::ProgressBar && widget.value()->type != WidgetType::RadialProgressBar)
        return UIError::InvalidParent;
    if (style > ProgressFillStyle::Dotted) return UIError::InvalidGeometry;
    widget.value()->progress_fill_style = style;
    impl_->paint_dirty = true;
    return {};
}

Result<ProgressFillStyle> UIContext::progress_fill_style(WidgetHandle handle) const {
    auto widget = impl_->lookup(handle);
    if (!widget) return widget.error();
    if (widget.value()->type != WidgetType::ProgressBar && widget.value()->type != WidgetType::RadialProgressBar)
        return UIError::InvalidParent;
    return widget.value()->progress_fill_style;
}

Result<void> UIContext::set_throbber_options(WidgetHandle handle, ThrobberOptions options) {
    auto widget = impl_->lookup(handle);
    if (!widget) return widget.error();
    if (widget.value()->type != WidgetType::Throbber && widget.value()->type != WidgetType::CircularThrobber)
        return UIError::InvalidParent;
    if (options.dot_count < 1 || options.dot_count > 64 || !std::isfinite(options.speed) ||
        options.speed < 0 || options.speed > 100 || !std::isfinite(options.dot_size) ||
        options.dot_size < 1 || options.dot_size > 64 || !valid_utf8(options.image_resource) ||
        options.image_resource.size() > 1024u * 1024u) return UIError::InvalidGeometry;
    const float previous_intrinsic_width = impl_->intrinsic_width(*widget.value());
    widget.value()->throbber_dot_count = options.dot_count;
    widget.value()->throbber_speed = options.speed;
    widget.value()->throbber_dot_size = options.dot_size;
    widget.value()->image_source = std::move(options.image_resource);
    if (impl_->intrinsic_width(*widget.value()) != previous_intrinsic_width) impl_->layout_dirty = true;
    impl_->paint_dirty = true;
    return {};
}

Result<ThrobberOptions> UIContext::throbber_options(WidgetHandle handle) const {
    auto widget = impl_->lookup(handle);
    if (!widget) return widget.error();
    if (widget.value()->type != WidgetType::Throbber && widget.value()->type != WidgetType::CircularThrobber)
        return UIError::InvalidParent;
    return ThrobberOptions{widget.value()->throbber_dot_count, widget.value()->throbber_speed,
        widget.value()->throbber_dot_size, widget.value()->image_source};
}

Result<void> UIContext::set_expanded(WidgetHandle handle, bool expanded) {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    if (result.value()->type != WidgetType::ExpandableArea) return UIError::InvalidParent;
    if (result.value()->expanded != expanded) {
        result.value()->expanded = expanded;
        impl_->layout_dirty = impl_->paint_dirty = true;
    }
    return {};
}

Result<bool> UIContext::is_expanded(WidgetHandle handle) const {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    if (result.value()->type != WidgetType::ExpandableArea) return UIError::InvalidParent;
    return result.value()->expanded;
}

Result<void> UIContext::set_options(WidgetHandle handle, std::vector<std::string> options, std::size_t selected) {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    Widget& widget = *result.value();
    if (widget.type != WidgetType::DropDown && widget.type != WidgetType::ComboBox) return UIError::InvalidParent;
    if (options.empty() || selected >= options.size() ||
        !std::all_of(options.begin(), options.end(), [](const auto& option) { return valid_utf8(option); }))
        return UIError::InvalidGeometry;
    const float previous_intrinsic_width = impl_->intrinsic_width(widget);
    widget.options = std::move(options);
    widget.selected = selected;
    if (widget.type == WidgetType::ComboBox) widget.selected_options = {selected};
    widget.selected_options.erase(std::remove_if(widget.selected_options.begin(), widget.selected_options.end(),
        [&](std::size_t index) { return index >= widget.options.size(); }), widget.selected_options.end());
    if (impl_->intrinsic_width(widget) != previous_intrinsic_width) impl_->layout_dirty = true;
    impl_->paint_dirty = true;
    return {};
}

Result<void> UIContext::set_selected_options(WidgetHandle handle, std::vector<std::size_t> selected) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    Widget& widget = *checked.value();
    if (widget.type != WidgetType::ComboBox) return UIError::InvalidParent;
    for (const std::size_t index : selected) if (index >= widget.options.size()) return UIError::InvalidGeometry;
    std::sort(selected.begin(), selected.end());
    selected.erase(std::unique(selected.begin(), selected.end()), selected.end());
    const float previous_intrinsic_width = impl_->intrinsic_width(widget);
    widget.selected_options = std::move(selected);
    if (impl_->intrinsic_width(widget) != previous_intrinsic_width) impl_->layout_dirty = true;
    impl_->paint_dirty = true;
    return {};
}

Result<std::vector<std::size_t>> UIContext::selected_options(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (checked.value()->type != WidgetType::ComboBox) return UIError::InvalidParent;
    return checked.value()->selected_options;
}

Result<std::size_t> UIContext::selected_index(WidgetHandle handle) const {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    if (result.value()->type != WidgetType::DropDown && result.value()->type != WidgetType::ComboBox) return UIError::InvalidParent;
    return result.value()->selected;
}

Result<void> UIContext::set_image_source(WidgetHandle handle, std::string_view resource_id) {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    if (result.value()->type != WidgetType::Image) return UIError::InvalidParent;
    if (resource_id.empty()) return UIError::InvalidGeometry;
    result.value()->image_source.assign(resource_id);
    impl_->paint_dirty = true;
    return {};
}

Result<void> UIContext::set_scroll_direction(WidgetHandle handle, ScrollDirection direction) {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    if (result.value()->layout != Layout::ScrollBox) return UIError::InvalidParent;
    if (direction > ScrollDirection::Both) return UIError::InvalidGeometry;
    result.value()->scroll_direction = direction;
    result.value()->scroll_x = result.value()->scroll_y = 0;
    impl_->layout_dirty = impl_->paint_dirty = true;
    return {};
}

Result<ScrollDirection> UIContext::scroll_direction(WidgetHandle handle) const {
    auto result = impl_->lookup(handle);
    if (!result) return result.error();
    if (result.value()->layout != Layout::ScrollBox) return UIError::InvalidParent;
    return result.value()->scroll_direction;
}

Result<void> UIContext::set_id(WidgetHandle handle, std::string_view id) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (id.empty()) return UIError::InvalidGeometry;
    for (const Widget& widget : impl_->widgets)
        if (widget.alive && widget.stable_id == id && &widget != checked.value()) return UIError::DuplicateId;
    checked.value()->stable_id.assign(id);
    impl_->paint_dirty = true;
    return {};
}

Result<std::string> UIContext::text(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (checked.value()->type != WidgetType::TextBox && checked.value()->type != WidgetType::RichTextBlock &&
        checked.value()->type != WidgetType::ExpandableArea && checked.value()->type != WidgetType::Button &&
        checked.value()->type != WidgetType::EditableText && checked.value()->type != WidgetType::CheckBox &&
        checked.value()->type != WidgetType::RadioButton)
        return UIError::InvalidParent;
    return checked.value()->text;
}

Result<TextSelection> UIContext::text_selection(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (checked.value()->type != WidgetType::EditableText) return UIError::InvalidParent;
    return TextSelection{checked.value()->selection_anchor, checked.value()->cursor};
}

Result<std::string> UIContext::selected_text(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    const Widget& widget = *checked.value();
    if (widget.type != WidgetType::EditableText) return UIError::InvalidParent;
    const std::size_t begin = std::min(widget.selection_anchor, widget.cursor);
    const std::size_t end = std::max(widget.selection_anchor, widget.cursor);
    return widget.text.substr(begin, end - begin);
}

Result<void> UIContext::set_text_selection(WidgetHandle handle, std::size_t anchor, std::size_t caret) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    Widget& widget = *checked.value();
    if (widget.type != WidgetType::EditableText) return UIError::InvalidParent;
    auto is_boundary = [&](std::size_t offset) {
        return offset <= widget.text.size() &&
            (offset == 0 || offset == widget.text.size() ||
             (static_cast<unsigned char>(widget.text[offset]) & 0xc0) != 0x80);
    };
    if (!is_boundary(anchor) || !is_boundary(caret)) return UIError::InvalidGeometry;
    widget.selection_anchor = anchor;
    widget.cursor = caret;
    impl_->paint_dirty = true;
    return {};
}

void UIContext::set_clipboard_callbacks(ClipboardReadCallback read, ClipboardWriteCallback write) {
    impl_->clipboard_read = std::move(read);
    impl_->clipboard_write = std::move(write);
}

void UIContext::set_text_measure_callback(TextMeasureCallback measure) {
    impl_->text_measure = std::move(measure);
    ++impl_->paint_epoch;
    impl_->layout_dirty = impl_->paint_dirty = true;
}

Result<void> UIContext::focus(WidgetHandle handle) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    const WidgetType type = checked.value()->type;
    if ((type != WidgetType::Button && type != WidgetType::CheckBox && type != WidgetType::RadioButton &&
         type != WidgetType::Slider && type != WidgetType::EditableText && type != WidgetType::DropDown &&
         type != WidgetType::ComboBox) || !impl_->effectively_hit_testable(handle.index)) return UIError::InvalidParent;
    if (impl_->focused != no_index && impl_->widgets[impl_->focused].alive)
        impl_->widgets[impl_->focused].focused = false;
    impl_->focused = handle.index;
    checked.value()->focused = true;
    impl_->paint_dirty = true;
    return {};
}

Result<bool> UIContext::is_focused(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    return checked.value()->focused;
}

Result<void> UIContext::set_style(WidgetHandle handle, const Style& style) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (!valid_padding(style.padding) || !std::isfinite(style.width) || !std::isfinite(style.height) ||
        !std::isfinite(style.min_width) || !std::isfinite(style.min_height) ||
        !std::isfinite(style.max_width) || !std::isfinite(style.max_height) ||
        style.width < -1 || style.height < -1 || style.width > 1'000'000 || style.height > 1'000'000 ||
        style.min_width < -1 || style.min_height < -1 || style.min_width > 1'000'000 || style.min_height > 1'000'000 ||
        style.max_width < -1 || style.max_height < -1 || style.max_width > 1'000'000 || style.max_height > 1'000'000 ||
        (style.max_width >= 0 && style.max_width < style.min_width) ||
        (style.max_height >= 0 && style.max_height < style.min_height) ||
        !std::isfinite(style.font_size) || style.font_size < 1 || style.font_size > 256 ||
        !std::isfinite(style.corner_radius) || style.corner_radius < -1 || style.corner_radius > 4096 ||
        !std::isfinite(style.outline_thickness) || style.outline_thickness < -1 || style.outline_thickness > 256 ||
        !finite_nonnegative(style.shadow_blur) || style.shadow_blur > 64 ||
        !std::isfinite(style.shadow_offset_x) || !std::isfinite(style.shadow_offset_y) ||
        std::abs(style.shadow_offset_x) > 1'000'000 || std::abs(style.shadow_offset_y) > 1'000'000 ||
        !std::isfinite(style.opacity) || style.opacity < 0 || style.opacity > 1 ||
        style.text_alignment > TextAlignment::Right) return UIError::InvalidGeometry;
    const Widget& old = *checked.value();
    const bool changes_layout = old.style.padding != style.padding || old.style.width != style.width ||
        old.style.height != style.height || old.style.min_width != style.min_width || old.style.min_height != style.min_height ||
        old.style.max_width != style.max_width || old.style.max_height != style.max_height ||
        old.style.font_size != style.font_size || old.style.clip_children != style.clip_children;
    checked.value()->style = style;
    checked.value()->authored_style = style;
    impl_->layout_dirty = impl_->layout_dirty || changes_layout;
    impl_->paint_dirty = true;
    return {};
}

Result<Style> UIContext::style(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    return checked.value()->style;
}

Result<void> UIContext::set_slot(WidgetHandle handle, const Slot& slot) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (!valid_padding(slot.padding) || !std::isfinite(slot.anchor_min_x) || !std::isfinite(slot.anchor_min_y) ||
        !std::isfinite(slot.anchor_max_x) || !std::isfinite(slot.anchor_max_y) ||
        slot.anchor_min_x < 0 || slot.anchor_min_y < 0 || slot.anchor_max_x > 1 || slot.anchor_max_y > 1 ||
        slot.anchor_min_x > slot.anchor_max_x || slot.anchor_min_y > slot.anchor_max_y ||
        !std::isfinite(slot.offset_x) || !std::isfinite(slot.offset_y) ||
        !std::isfinite(slot.offset_width) || !std::isfinite(slot.offset_height) ||
        (slot.anchor_min_x == slot.anchor_max_x && slot.offset_width < 0) ||
        (slot.anchor_min_y == slot.anchor_max_y && slot.offset_height < 0) ||
        std::abs(slot.offset_x) > 1'000'000 || std::abs(slot.offset_y) > 1'000'000 ||
        std::abs(slot.offset_width) > 1'000'000 || std::abs(slot.offset_height) > 1'000'000 ||
        !std::isfinite(slot.pivot_x) || !std::isfinite(slot.pivot_y) ||
        slot.pivot_x < 0 || slot.pivot_x > 1 || slot.pivot_y < 0 || slot.pivot_y > 1 ||
        slot.row > 1023 || slot.column > 1023 || slot.row_span == 0 || slot.column_span == 0 ||
        slot.row_span > 1024 - slot.row || slot.column_span > 1024 - slot.column ||
        !std::isfinite(slot.fill_weight) || (slot.fill_weight < 0 && slot.fill_weight != -1) || slot.fill_weight > 1'000'000 ||
        slot.horizontal > Alignment::End || slot.vertical > Alignment::End) return UIError::InvalidGeometry;
    checked.value()->slot = slot;
    checked.value()->authored_slot = slot;
    impl_->layout_dirty = true;
    impl_->paint_dirty = true;
    return {};
}

Result<Slot> UIContext::slot(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    return checked.value()->slot;
}

Result<void> UIContext::set_render_transform(WidgetHandle handle, const RenderTransform& transform) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (!std::isfinite(transform.translation_x) || !std::isfinite(transform.translation_y) ||
        !std::isfinite(transform.rotation_degrees) || !std::isfinite(transform.scale_x) ||
        !std::isfinite(transform.scale_y) || !std::isfinite(transform.pivot_x) ||
        !std::isfinite(transform.pivot_y) || std::abs(transform.translation_x) > 1'000'000 ||
        std::abs(transform.translation_y) > 1'000'000 || std::abs(transform.rotation_degrees) > 1'000'000 ||
        transform.scale_x < -1000 || transform.scale_x > 1000 || transform.scale_y < -1000 ||
        transform.scale_y > 1000 || transform.pivot_x < 0 || transform.pivot_x > 1 ||
        transform.pivot_y < 0 || transform.pivot_y > 1) return UIError::InvalidGeometry;
    checked.value()->render_transform = transform;
    checked.value()->authored_transform = transform;
    impl_->paint_dirty = true;
    return {};
}

Result<RenderTransform> UIContext::render_transform(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    return checked.value()->render_transform;
}

Result<void> UIContext::set_visibility(WidgetHandle handle, Visibility visibility) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (visibility > Visibility::SelfHitTestInvisible) return UIError::InvalidGeometry;
    Widget& target = *checked.value();
    if (target.visibility == visibility) return {};
    const bool was_collapsed = target.visibility == Visibility::Collapsed;
    const bool now_collapsed = visibility == Visibility::Collapsed;
    target.visibility = visibility;
    impl_->layout_dirty = impl_->layout_dirty || was_collapsed != now_collapsed;
    impl_->paint_dirty = true;
    for (std::uint32_t i = 0; i < impl_->widgets.size(); ++i) {
        Widget& widget = impl_->widgets[i];
        if (!widget.alive || impl_->effectively_hit_testable(i)) continue;
        widget.hovered = widget.pressed = widget.focused = false;
        if (impl_->hovered == i) impl_->hovered = no_index;
        if (impl_->pressed == i) impl_->pressed = no_index;
        if (impl_->focused == i) impl_->focused = no_index;
    }
    if (impl_->open_choice != no_index && !impl_->effectively_hit_testable(impl_->open_choice)) {
        impl_->open_choice = no_index;
        impl_->hovered_choice = no_index;
        impl_->choice_rows.clear();
    }
    return {};
}

Result<Visibility> UIContext::visibility(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    return checked.value()->visibility;
}

Result<void> UIContext::set_enabled(WidgetHandle handle, bool enabled) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (checked.value()->enabled == enabled) return {};
    checked.value()->enabled = enabled;
    impl_->paint_dirty = true;
    if (!enabled) {
        for (std::uint32_t i = 0; i < impl_->widgets.size(); ++i) {
            Widget& widget = impl_->widgets[i];
            if (!widget.alive || impl_->effectively_enabled(i)) continue;
            widget.hovered = widget.pressed = widget.focused = false;
            if (impl_->hovered == i) impl_->hovered = no_index;
            if (impl_->pressed == i) impl_->pressed = no_index;
            if (impl_->focused == i) impl_->focused = no_index;
        }
        if (impl_->open_choice != no_index && !impl_->effectively_enabled(impl_->open_choice)) {
            impl_->open_choice = no_index;
            impl_->hovered_choice = no_index;
            impl_->choice_rows.clear();
        }
    }
    return {};
}

Result<bool> UIContext::is_enabled(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    return impl_->effectively_enabled(handle.index);
}

Result<void> UIContext::set_visible(WidgetHandle handle, bool visible) {
    return set_visibility(handle, visible ? Visibility::Visible : Visibility::Collapsed);
}

Result<void> UIContext::set_theme(const Theme& theme) {
    if (!finite_nonnegative(theme.button_height) || !finite_nonnegative(theme.row_gap) ||
        !finite_nonnegative(theme.column_gap) || !finite_nonnegative(theme.corner_radius) ||
        theme.corner_radius > 4096 || !finite_nonnegative(theme.outline_thickness) ||
        theme.outline_thickness > 256) return UIError::InvalidGeometry;
    const bool changes_layout = impl_->theme.button_height != theme.button_height ||
        impl_->theme.row_gap != theme.row_gap || impl_->theme.column_gap != theme.column_gap;
    impl_->theme = theme;
    ++impl_->paint_epoch;
    impl_->layout_dirty = impl_->layout_dirty || changes_layout;
    impl_->paint_dirty = true;
    return {};
}

Result<void> UIContext::resize(WidgetHandle root, float width, float height) {
    auto checked = impl_->lookup(root);
    if (!checked) return checked.error();
    if (checked.value()->type != WidgetType::Root) return UIError::InvalidParent;
    if (!finite_nonnegative(width) || !finite_nonnegative(height)) return UIError::InvalidGeometry;
    const float logical_width = width / impl_->scale;
    const float logical_height = height / impl_->scale;
    if (impl_->viewport_width != width || impl_->viewport_height != height) {
        impl_->viewport_width = width;
        impl_->viewport_height = height;
        impl_->full_damage = true;
        checked.value()->rect.width = logical_width;
        checked.value()->rect.height = logical_height;
        impl_->layout_dirty = true;
        impl_->paint_dirty = true;
    }
    return {};
}

Result<void> UIContext::set_root_content_sizing(WidgetHandle root, bool width, bool height) {
    auto checked = impl_->lookup(root);
    if (!checked) return checked.error();
    if (checked.value()->type != WidgetType::Root) return UIError::InvalidParent;
    if (impl_->root_content_width != width || impl_->root_content_height != height) {
        impl_->root_content_width = width; impl_->root_content_height = height;
        checked.value()->rect.width = impl_->viewport_width / impl_->scale;
        checked.value()->rect.height = impl_->viewport_height / impl_->scale;
        impl_->layout_dirty = impl_->paint_dirty = true;
        impl_->full_damage = true;
    }
    return {};
}

Result<void> UIContext::set_scale_factor(float scale) {
    if (!std::isfinite(scale) || scale < 0.25f || scale > 8.0f) return UIError::InvalidGeometry;
    if (impl_->scale == scale) return {};
    impl_->scale = scale;
    impl_->full_damage = true;
    if (impl_->root != no_index) {
        Widget& root = impl_->widgets[impl_->root];
        root.rect.width = impl_->viewport_width / scale;
        root.rect.height = impl_->viewport_height / scale;
    }
    impl_->layout_dirty = true;
    impl_->paint_dirty = true;
    return {};
}

float UIContext::scale_factor() const noexcept { return impl_->scale; }

} // namespace veyra
