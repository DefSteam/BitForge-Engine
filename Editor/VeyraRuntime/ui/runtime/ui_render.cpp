#include "internal.hpp"

namespace veyra {

void UIContext::update() {
    ++impl_->update_count;
    const auto animation_now = std::chrono::steady_clock::now();
    const double animation_delta = std::clamp(std::chrono::duration<double>(
        animation_now - impl_->last_animation_update).count(), 0.0, 0.25);
    impl_->last_animation_update = animation_now;
    impl_->apply_animations(animation_delta);
    // A changed layout always changes cached paint geometry or its position.
    // Keep rendering coupled to layout invalidation even if a future setter
    // forgets to set both flags explicitly.
    if (impl_->layout_dirty) impl_->paint_dirty = true;
    for (std::uint32_t i = 0; i < impl_->widgets.size(); ++i) {
        Widget& widget = impl_->widgets[i];
        if (!widget.alive || (widget.type != WidgetType::Throbber && widget.type != WidgetType::CircularThrobber) ||
            !impl_->effectively_visible(i)) continue;
        widget.animation_seconds += animation_delta;
        widget.animation_phase = static_cast<float>(std::fmod(widget.animation_seconds * widget.throbber_speed, 1.0));
        impl_->paint_dirty = true;
    }
    impl_->last_layout_ms = 0;
    impl_->last_draw_prep_ms = 0;
    if (impl_->root == no_index) {
        if (impl_->paint_dirty) {
            impl_->draw_commands.clear();
            impl_->dirty_regions.clear();
            impl_->damage({0, 0, impl_->viewport_width, impl_->viewport_height});
            impl_->paint_dirty = false;
            ++impl_->draw_builds;
        }
        return;
    }
    if (impl_->layout_dirty) {
        const auto start = std::chrono::steady_clock::now();
        impl_->arrange(impl_->root);
        impl_->layout_dirty = false;
        ++impl_->layout_passes;
        impl_->last_layout_ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
    }
    if (impl_->paint_dirty) {
        impl_->widget_paint_rebuilds = impl_->widget_paint_cache_hits = 0;
        const auto start = std::chrono::steady_clock::now();
        impl_->dirty_regions.clear();
        impl_->paint_order = 0;
        impl_->draw_commands.clear();
        impl_->emit(impl_->root);
        for (Widget& widget : impl_->widgets) {
            if (widget.paint_seen != impl_->draw_builds + 1 && widget.previous_paint_bounds.width > 0) {
                impl_->damage(widget.previous_paint_bounds);
                widget.previous_paint_bounds = {};
            }
        }
        const std::size_t popup_begin = impl_->draw_commands.size();
        impl_->choice_rows.clear();
        if (impl_->open_choice != no_index && impl_->open_choice < impl_->widgets.size()) {
            const Widget& widget = impl_->widgets[impl_->open_choice];
            if (widget.alive && impl_->effectively_hit_testable(impl_->open_choice) && !widget.options.empty()) {
                constexpr float row_height = 28.0f;
                constexpr std::size_t visible_options = 8;
                const Widget& root = impl_->widgets[impl_->root];
                const float space_below = std::max(0.0f, root.rect.y + root.rect.height -
                    (widget.rect.y + widget.rect.height));
                const float space_above = std::max(0.0f, widget.rect.y - root.rect.y);
                const float available_space = std::max(space_below, space_above);
                const std::size_t screen_rows = std::max<std::size_t>(1,
                    static_cast<std::size_t>(available_space / row_height));
                const std::size_t max_visible = std::min(visible_options, screen_rows);
                impl_->choice_scroll = std::min(impl_->choice_scroll,
                    widget.options.size() > max_visible ? widget.options.size() - max_visible : 0);
                const std::size_t visible_count = std::min(max_visible, widget.options.size() - impl_->choice_scroll);
                const float popup_height = row_height * static_cast<float>(visible_count);
                float popup_y = widget.rect.y + widget.rect.height;
                if (popup_y + popup_height > root.rect.y + root.rect.height && space_above >= popup_height)
                    popup_y = widget.rect.y - popup_height;
                const Rect popup{widget.rect.x, popup_y, widget.rect.width, popup_height};
                const float radius = widget.style.corner_radius < 0 ? impl_->theme.corner_radius : widget.style.corner_radius;
                DrawCommand surface;
                surface.kind = DrawKind::FillRoundedRect;
                surface.rect = popup;
                surface.color = impl_->theme.panel_background;
                surface.corner_radius = radius;
                surface.widget_id = widget.stable_id;
                impl_->draw_commands.push_back(std::move(surface));
                impl_->draw_commands.push_back({DrawKind::ClipPush, popup, {}, {}, widget.stable_id});
                for (std::size_t visible = 0; visible < visible_count; ++visible) {
                    const std::size_t i = visible + impl_->choice_scroll;
                    Rect row{widget.rect.x, popup_y + row_height * static_cast<float>(visible), widget.rect.width, row_height};
                    impl_->choice_rows.push_back(row);
                    const bool selected = widget.type == WidgetType::DropDown ? widget.selected == i :
                        std::find(widget.selected_options.begin(), widget.selected_options.end(), i) != widget.selected_options.end();
                    if (selected || i == impl_->hovered_choice) {
                        DrawCommand background;
                        background.kind = DrawKind::FillRoundedRect;
                        background.rect = {row.x + 4, row.y + 2, std::max(0.0f, row.width - 8), row.height - 4};
                        background.color = i == impl_->hovered_choice ? impl_->theme.button_hovered : impl_->theme.button_focused;
                        background.corner_radius = std::min(radius, 4.0f);
                        background.widget_id = widget.stable_id;
                        impl_->draw_commands.push_back(std::move(background));
                    }
                    if (selected) {
                        DrawCommand mark;
                        mark.kind = DrawKind::FillCircle;
                        mark.rect = {row.x + 10, row.y + 12, 4, 4};
                        mark.color = impl_->theme.control_accent;
                        mark.widget_id = widget.stable_id;
                        impl_->draw_commands.push_back(std::move(mark));
                    }
                    DrawCommand label;
                    label.kind = DrawKind::Text;
                    label.rect = {row.x + 10, row.y, std::max(0.0f, row.width - 16), row.height};
                    label.color = widget.style.foreground.value_or(impl_->theme.text);
                    label.text = widget.options[i];
                    label.widget_id = widget.stable_id;
                    label.font_size = widget.style.font_size;
                    impl_->draw_commands.push_back({DrawKind::ClipPush, row, {}, {}, widget.stable_id});
                    impl_->draw_commands.push_back(std::move(label));
                    impl_->draw_commands.push_back({DrawKind::ClipPop, {}, {}, {}, widget.stable_id});
                }
                impl_->draw_commands.push_back({DrawKind::ClipPop, {}, {}, {}, widget.stable_id});
                DrawCommand border;
                border.kind = DrawKind::StrokeRoundedRect;
                border.rect = {widget.rect.x, popup_y, widget.rect.width, popup_height};
                border.color = widget.style.outline_color.value_or(impl_->theme.control_border);
                border.thickness = widget.style.outline_thickness < 0 ? impl_->theme.outline_thickness : widget.style.outline_thickness;
                border.widget_id = widget.stable_id;
                border.corner_radius = widget.style.corner_radius < 0 ? impl_->theme.corner_radius : widget.style.corner_radius;
                if (border.thickness > 0) impl_->draw_commands.push_back(std::move(border));
            }
        }
        const std::vector<DrawCommand> popup(impl_->draw_commands.begin() + static_cast<std::ptrdiff_t>(popup_begin),
                                              impl_->draw_commands.end());
        if (popup != impl_->popup_commands) {
            for (const auto* commands : {static_cast<const std::vector<DrawCommand>*>(&impl_->popup_commands), &popup}) {
                for (const DrawCommand& command : *commands) {
                    if (command.kind == DrawKind::ClipPush || command.kind == DrawKind::ClipPop) continue;
                    impl_->damage({std::floor(command.rect.x * impl_->scale) - 1,
                        std::floor(command.rect.y * impl_->scale) - 1,
                        std::ceil(command.rect.width * impl_->scale) + 3,
                        std::ceil(command.rect.height * impl_->scale) + 3});
                }
            }
            impl_->popup_commands = popup;
        }
        if (impl_->full_damage) {
            impl_->dirty_regions = {{0, 0, impl_->viewport_width, impl_->viewport_height}};
            impl_->full_damage = false;
        }
        if (impl_->scale != 1.0f) {
            for (DrawCommand& command : impl_->draw_commands) {
                command.rect.x *= impl_->scale;
                command.rect.y *= impl_->scale;
                command.rect.width *= impl_->scale;
                command.rect.height *= impl_->scale;
                command.font_size *= impl_->scale;
                command.corner_radius *= impl_->scale;
                command.thickness *= impl_->scale;
                command.offset_x *= impl_->scale;
                command.offset_y *= impl_->scale;
                command.blur_radius *= impl_->scale;
                command.text_inset *= impl_->scale;
                command.transform.tx *= impl_->scale;
                command.transform.ty *= impl_->scale;
                command.transform_pivot_x *= impl_->scale;
                command.transform_pivot_y *= impl_->scale;
            }
        }
        impl_->paint_dirty = false;
        ++impl_->draw_builds;
        impl_->last_draw_prep_ms = std::chrono::duration<double, std::milli>(
            std::chrono::steady_clock::now() - start).count();
    }
}

const std::vector<DrawCommand>& UIContext::draw_commands() const noexcept { return impl_->draw_commands; }

std::size_t UIContext::layout_revision() const noexcept { return impl_->layout_passes; }

std::size_t UIContext::draw_revision() const noexcept { return impl_->draw_builds; }

const std::vector<Rect>& UIContext::dirty_regions() const noexcept { return impl_->dirty_regions; }

Result<void> UIContext::invalidate_paint(WidgetHandle handle) {
    auto widget = impl_->lookup(handle);
    if (!widget) return widget.error();
    widget.value()->paint_state.reset();
    impl_->paint_dirty = true;
    return {};
}

std::vector<std::pair<std::string, Rect>> UIContext::widget_bounds() const {
    std::vector<std::pair<std::string, Rect>> result;
    result.reserve(impl_->widgets.size());
    for (std::uint32_t index = 0; index < impl_->widgets.size(); ++index) {
        const Widget& widget = impl_->widgets[index];
        if (widget.alive && impl_->effectively_visible(index) && !widget.stable_id.empty())
            result.emplace_back(widget.stable_id, Rect{widget.rect.x * impl_->scale, widget.rect.y * impl_->scale,
                widget.rect.width * impl_->scale, widget.rect.height * impl_->scale});
    }
    return result;
}

Diagnostics UIContext::diagnostics() const noexcept {
    Diagnostics result{};
    for (const Widget& widget : impl_->widgets) if (widget.alive) ++result.widget_count;
    result.layout_passes = impl_->layout_passes;
    result.draw_builds = impl_->draw_builds;
    result.draw_commands = impl_->draw_commands.size();
    result.widget_paint_rebuilds = impl_->widget_paint_rebuilds;
    result.widget_paint_cache_hits = impl_->widget_paint_cache_hits;
    result.dirty_region_count = impl_->dirty_regions.size();
    result.layout_ms = impl_->last_layout_ms;
    result.draw_prep_ms = impl_->last_draw_prep_ms;
    result.context_storage_bytes = sizeof(Impl) +
        impl_->free_slots.capacity() * sizeof(std::uint32_t) +
        impl_->choice_rows.capacity() * sizeof(Rect) + impl_->dirty_regions.capacity() * sizeof(Rect) +
        impl_->popup_commands.capacity() * sizeof(DrawCommand);
    result.widget_storage_bytes = impl_->widgets.capacity() * sizeof(Widget);
    result.style_storage_bytes = impl_->widgets.capacity() * sizeof(Style);
    result.draw_command_storage_bytes = impl_->draw_commands.capacity() * sizeof(DrawCommand);
    const auto extra_string_bytes = [](const std::string& value) {
        // Exclude common small-string storage, which is already part of the
        // containing Widget or DrawCommand object.
        return value.size() > 15 ? value.capacity() + 1 : std::size_t{0};
    };
    for (const Widget& widget : impl_->widgets) {
        result.widget_storage_bytes += widget.children.capacity() * sizeof(std::uint32_t) +
            widget.options.capacity() * sizeof(std::string) +
            widget.selected_options.capacity() * sizeof(std::size_t) +
            extra_string_bytes(widget.text) + extra_string_bytes(widget.stable_id) +
            extra_string_bytes(widget.group) + extra_string_bytes(widget.image_source);
        for (const std::string& option : widget.options)
            result.widget_storage_bytes += extra_string_bytes(option);
    }
    for (const DrawCommand& command : impl_->draw_commands)
        result.draw_command_storage_bytes += extra_string_bytes(command.text) +
            extra_string_bytes(command.widget_id) + extra_string_bytes(command.resource_id);
    for (const Widget& widget : impl_->widgets) {
        result.widget_paint_cache_bytes += widget.paint_commands.capacity() * sizeof(DrawCommand);
        for (const auto& command : widget.paint_commands)
            result.widget_paint_cache_bytes += extra_string_bytes(command.text) +
                extra_string_bytes(command.widget_id) + extra_string_bytes(command.resource_id);
        if (widget.paint_state) {
            const auto& state = *widget.paint_state;
            result.widget_paint_cache_bytes += extra_string_bytes(state.text) + extra_string_bytes(state.stable_id) +
                extra_string_bytes(state.image_source) + state.options.capacity() * sizeof(std::string) +
                state.selected_options.capacity() * sizeof(std::size_t);
            for (const auto& option : state.options) result.widget_paint_cache_bytes += extra_string_bytes(option);
        }
    }
    // Include the backing record array once; style_storage is an explanatory
    // subset of these inline widget records and is not added to the total.
    result.estimated_memory_bytes = result.context_storage_bytes + result.widget_storage_bytes +
        result.draw_command_storage_bytes + result.widget_paint_cache_bytes;
    return result;
}

} // namespace veyra
