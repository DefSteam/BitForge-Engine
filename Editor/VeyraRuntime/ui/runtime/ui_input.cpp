#include "internal.hpp"

namespace veyra {

Result<bool> UIContext::dispatch(const InputEvent& input_event) {
    if (impl_->root == no_index) return false;
    InputEvent event = input_event;
    event.x /= impl_->scale;
    event.y /= impl_->scale;
    // Pointer handling can arrange immediately for hit testing, before the
    // next update pass. Preserve the corresponding redraw request in that path.
    if (impl_->layout_dirty) impl_->paint_dirty = true;
    const bool pointer_event = event.kind == InputKind::PointerMove || event.kind == InputKind::PointerDown ||
        event.kind == InputKind::PointerUp || event.kind == InputKind::PointerWheel;
    auto set_widget_value = [&](Widget& widget, float next) {
        if (widget.value == next) return false;
        const float previous_intrinsic_width = impl_->intrinsic_width(widget);
        widget.value = next;
        if (impl_->intrinsic_width(widget) != previous_intrinsic_width) impl_->layout_dirty = true;
        impl_->paint_dirty = true;
        return true;
    };
    auto invalidate_choice_size_if_changed = [&](Widget& widget, float previous_intrinsic_width) {
        if (impl_->intrinsic_width(widget) != previous_intrinsic_width) impl_->layout_dirty = true;
    };
    if (pointer_event && impl_->keyboard_navigation) {
        impl_->keyboard_navigation = false;
        impl_->paint_dirty = true;
    } else if (event.kind == InputKind::KeyDown && !impl_->keyboard_navigation) {
        impl_->keyboard_navigation = true;
        impl_->paint_dirty = true;
    }
    bool consumed = false;
    if (event.kind == InputKind::PointerWheel) {
        if (impl_->layout_dirty) {
            impl_->arrange(impl_->root);
            impl_->layout_dirty = false;
        }
        if (impl_->open_choice != no_index && !impl_->choice_rows.empty() &&
            contains({impl_->choice_rows.front().x, impl_->choice_rows.front().y,
                impl_->choice_rows.front().width,
                impl_->choice_rows.back().y + impl_->choice_rows.back().height - impl_->choice_rows.front().y}, event.x, event.y)) {
            const Widget& widget = impl_->widgets[impl_->open_choice];
            const std::size_t visible_rows = impl_->choice_rows.size();
            const std::size_t max_scroll = widget.options.size() > visible_rows ? widget.options.size() - visible_rows : 0;
            const float direction = event.wheel_y == 0 ? event.wheel_x : event.wheel_y;
            if (direction < 0 && impl_->choice_scroll < max_scroll) ++impl_->choice_scroll;
            else if (direction > 0 && impl_->choice_scroll > 0) --impl_->choice_scroll;
            impl_->paint_dirty = true;
            return true;
        }
        const std::uint32_t hit = impl_->hit_test(impl_->root, event.x, event.y, std::nullopt, true);
        for (std::uint32_t current = hit; current != no_index; current = impl_->widgets[current].parent) {
            Widget& scroll = impl_->widgets[current];
            if (scroll.layout != Layout::ScrollBox) continue;
            float content_width = 0, content_height = 0;
            std::size_t children = 0;
            const float available_width = std::max(0.0f, scroll.rect.width - scroll.style.padding.horizontal());
            for (const std::uint32_t child_index : scroll.children) {
                const Widget& child = impl_->widgets[child_index];
                if (!child.alive || child.visibility == Visibility::Collapsed) continue;
                content_width += impl_->intrinsic_width(child) + child.slot.padding.horizontal();
                content_height += impl_->intrinsic_height(child,
                    std::max(0.0f, available_width - child.slot.padding.horizontal())) + child.slot.padding.vertical();
                ++children;
            }
            if (children > 1 && scroll.scroll_direction == ScrollDirection::Vertical)
                content_height += impl_->theme.column_gap * (children - 1);
            const float max_x = std::max(0.0f, content_width -
                std::max(0.0f, scroll.rect.width - scroll.style.padding.horizontal()));
            const float max_y = std::max(0.0f, content_height -
                std::max(0.0f, scroll.rect.height - scroll.style.padding.vertical()));
            const float dx = scroll.scroll_direction == ScrollDirection::Vertical ? 0.0f : event.wheel_x;
            const float dy = scroll.scroll_direction == ScrollDirection::Horizontal ? 0.0f : event.wheel_y;
            const float next_x = std::clamp(scroll.scroll_x - dx * 40.0f, 0.0f, max_x);
            const float next_y = std::clamp(scroll.scroll_y - dy * 40.0f, 0.0f, max_y);
            if (next_x != scroll.scroll_x || next_y != scroll.scroll_y) {
                scroll.scroll_x = next_x; scroll.scroll_y = next_y;
                impl_->layout_dirty = impl_->paint_dirty = true;
            }
            return true;
        }
        return false;
    }
    auto set_slider_from_pointer = [&](std::uint32_t index, float x) {
        Widget& widget = impl_->widgets[index];
        if (widget.type != WidgetType::Slider) return false;
        const float left = widget.rect.x + 2.0f;
        const float width = std::max(1.0f, widget.rect.width - 4.0f);
        const float ratio = std::clamp((x - left) / width, 0.0f, 1.0f);
        const float next = widget.minimum + (widget.maximum - widget.minimum) * ratio;
        return set_widget_value(widget, next);
    };
    auto activate = [&](std::uint32_t index) {
        Widget& widget = impl_->widgets[index];
        bool changed = false;
        if (widget.type == WidgetType::CheckBox) {
            widget.checked = !widget.checked; changed = true;
        } else if (widget.type == WidgetType::ExpandableArea) {
            widget.expanded = !widget.expanded;
            impl_->layout_dirty = true;
            changed = true;
        } else if (widget.type == WidgetType::RadioButton) {
            for (Widget& other : impl_->widgets) {
                if (!other.alive || other.type != WidgetType::RadioButton || other.group != widget.group) continue;
                if (&other != &widget && other.checked) { other.checked = false; changed = true; }
            }
            changed = changed || !widget.checked;
            widget.checked = true;
        } else if ((widget.type == WidgetType::DropDown || widget.type == WidgetType::ComboBox) && !widget.options.empty()) {
            if (impl_->open_choice == index) impl_->open_choice = no_index;
            else { impl_->open_choice = index; impl_->hovered_choice = no_index; impl_->choice_scroll = 0; }
            impl_->paint_dirty = true;
            return UIContext::ClickCallback{};
        }
        if (changed) impl_->paint_dirty = true;
        return widget.on_click;
    };
    if (event.kind == InputKind::PointerMove || event.kind == InputKind::PointerDown || event.kind == InputKind::PointerUp) {
        if (impl_->layout_dirty) {
            impl_->arrange(impl_->root);
            impl_->layout_dirty = false;
        }
        std::size_t popup_option = no_index;
        bool popup_hit = false;
        if (impl_->open_choice != no_index && impl_->open_choice < impl_->widgets.size() &&
            impl_->widgets[impl_->open_choice].alive) {
            for (std::size_t i = 0; i < impl_->choice_rows.size(); ++i) {
                if (contains(impl_->choice_rows[i], event.x, event.y)) {
                    popup_option = i + impl_->choice_scroll;
                    popup_hit = true;
                    break;
                }
            }
        }
        if (event.kind == InputKind::PointerMove && popup_hit) {
            if (impl_->hovered_choice != popup_option) {
                impl_->hovered_choice = popup_option;
                impl_->paint_dirty = true;
            }
            return true;
        }
        if (event.kind == InputKind::PointerMove && impl_->open_choice != no_index &&
            impl_->hovered_choice != no_index) {
            impl_->hovered_choice = no_index;
            impl_->paint_dirty = true;
        }
        if (event.kind == InputKind::PointerDown && impl_->open_choice != no_index) {
            const std::uint32_t choice = impl_->open_choice;
            if (popup_hit && choice < impl_->widgets.size() && impl_->widgets[choice].alive) {
                Widget& widget = impl_->widgets[choice];
                if (widget.type == WidgetType::DropDown) {
                    const float previous_intrinsic_width = impl_->intrinsic_width(widget);
                    widget.selected = popup_option;
                    invalidate_choice_size_if_changed(widget, previous_intrinsic_width);
                    impl_->open_choice = no_index;
                    auto callback = widget.on_click;
                    impl_->paint_dirty = true;
                    if (callback) callback();
                } else if (widget.type == WidgetType::ComboBox) {
                    const float previous_intrinsic_width = impl_->intrinsic_width(widget);
                    auto found = std::find(widget.selected_options.begin(), widget.selected_options.end(), popup_option);
                    if (found == widget.selected_options.end()) widget.selected_options.push_back(popup_option);
                    else widget.selected_options.erase(found);
                    invalidate_choice_size_if_changed(widget, previous_intrinsic_width);
                    impl_->hovered_choice = popup_option;
                    impl_->paint_dirty = true;
                    auto callback = widget.on_click;
                    if (callback) callback();
                }
                return true;
            }
            // Consume a click on the owning control while its popup is open.
            // If it falls through, PointerUp activates the control and opens
            // the popup again before the user can close it.
            const std::uint32_t control_hit = impl_->hit_test(impl_->root, event.x, event.y, std::nullopt);
            if (control_hit == choice) {
                impl_->open_choice = no_index;
                impl_->hovered_choice = no_index;
                impl_->choice_rows.clear();
                impl_->pressed = no_index;
                impl_->paint_dirty = true;
                return true;
            }
            impl_->open_choice = no_index;
            impl_->hovered_choice = no_index;
            impl_->choice_rows.clear();
            impl_->paint_dirty = true;
        }
        const std::uint32_t hit = popup_hit && impl_->open_choice != no_index
            ? impl_->open_choice : impl_->hit_test(impl_->root, event.x, event.y, std::nullopt);
        if (hit != impl_->hovered) {
            if (impl_->hovered != no_index && impl_->widgets[impl_->hovered].alive)
                impl_->widgets[impl_->hovered].hovered = false;
            impl_->hovered = hit;
            if (hit != no_index) impl_->widgets[hit].hovered = true;
            impl_->paint_dirty = true;
        }
        if (event.kind == InputKind::PointerMove) {
            if (impl_->pressed != no_index && impl_->widgets[impl_->pressed].alive &&
                impl_->widgets[impl_->pressed].type == WidgetType::Slider) {
                set_slider_from_pointer(impl_->pressed, event.x);
                return true;
            }
            return hit != no_index;
        }
        if (event.kind == InputKind::PointerDown) {
            if (impl_->pressed != no_index && impl_->widgets[impl_->pressed].alive)
                impl_->widgets[impl_->pressed].pressed = false;
            if (hit != no_index) {
                if (impl_->focused != no_index && impl_->widgets[impl_->focused].alive)
                    impl_->widgets[impl_->focused].focused = false;
                impl_->focused = hit;
                impl_->widgets[hit].focused = true;
                impl_->widgets[hit].pressed = true;
                impl_->pressed = hit;
                Widget& focused_widget = impl_->widgets[hit];
                if (focused_widget.type == WidgetType::EditableText) {
                    const float content_width = std::max(0.0f,
                        focused_widget.rect.width - focused_widget.style.padding.horizontal() - 24.0f);
                    const auto lines = text_lines(focused_widget.text, content_width,
                        focused_widget.style.font_size, focused_widget.multiline, impl_->text_measure);
                    std::size_t line_index = 0;
                    if (focused_widget.multiline && !lines.empty()) {
                        const float line_height = std::max(20.0f, focused_widget.style.font_size + 2.0f);
                        const float relative_y = event.y - focused_widget.rect.y - focused_widget.style.padding.top;
                        line_index = static_cast<std::size_t>(std::max(0.0f, std::floor(relative_y / line_height)));
                        line_index = std::min(line_index, lines.size() - 1);
                    }
                    const TextLine line = lines.empty() ? TextLine{} : lines[line_index];
                    const std::string_view line_text(focused_widget.text.data() + line.begin, line.end - line.begin);
                    focused_widget.cursor = line.begin + text_offset_at_advance(line_text,
                        event.x - focused_widget.rect.x - focused_widget.style.padding.left - 12.0f,
                        focused_widget.style.font_size, impl_->text_measure);
                    focused_widget.selection_anchor = focused_widget.cursor;
                }
                set_slider_from_pointer(hit, event.x);
                impl_->paint_dirty = true;
                consumed = true;
            } else {
                if (impl_->focused != no_index && impl_->widgets[impl_->focused].alive)
                    impl_->widgets[impl_->focused].focused = false;
                impl_->focused = no_index;
                impl_->pressed = no_index;
                impl_->paint_dirty = true;
            }
            return consumed;
        }
        const std::uint32_t pressed = impl_->pressed;
        if (pressed != no_index && impl_->widgets[pressed].alive) {
            impl_->widgets[pressed].pressed = false;
            if (pressed == hit) {
                Widget& widget = impl_->widgets[pressed];
                if (widget.type == WidgetType::Slider) set_slider_from_pointer(pressed, event.x);
                if (widget.type == WidgetType::SpinBox && event.x >= widget.rect.x + widget.rect.width - 26.0f) {
                    const float direction = event.y < widget.rect.y + widget.rect.height * 0.5f ? 1.0f : -1.0f;
                    const float next = std::clamp(widget.value + direction * widget.step, widget.minimum, widget.maximum);
                    if (set_widget_value(widget, next)) {
                        auto callback = widget.on_click;
                        impl_->pressed = no_index;
                        if (callback) callback();
                        return true;
                    }
                }
                auto callback = (widget.type == WidgetType::Button || widget.type == WidgetType::CheckBox ||
                    widget.type == WidgetType::RadioButton || widget.type == WidgetType::DropDown ||
                    widget.type == WidgetType::ComboBox || widget.type == WidgetType::ExpandableArea) ?
                    activate(pressed) : (widget.type == WidgetType::SpinBox ? UIContext::ClickCallback{} : widget.on_click);
                consumed = true;
                impl_->paint_dirty = true;
                impl_->pressed = no_index;
                if (callback) callback();
                return consumed;
            }
            impl_->paint_dirty = true;
        }
        impl_->pressed = no_index;
        return hit != no_index;
    }

    if (event.kind == InputKind::TextInput && impl_->focused != no_index &&
        impl_->widgets[impl_->focused].alive && impl_->widgets[impl_->focused].type == WidgetType::EditableText) {
        if (!valid_utf8(event.text)) return false;
        Widget& widget = impl_->widgets[impl_->focused];
        std::string inserted = event.text;
        if (!widget.multiline) {
            inserted.erase(std::remove(inserted.begin(), inserted.end(), '\n'), inserted.end());
            inserted.erase(std::remove(inserted.begin(), inserted.end(), '\r'), inserted.end());
        }
        if (inserted.empty()) return false;
        const std::size_t begin = std::min(widget.selection_anchor, widget.cursor);
        const std::size_t end = std::max(widget.selection_anchor, widget.cursor);
        widget.text.replace(begin, end - begin, inserted);
        widget.authored_text = widget.text;
        widget.cursor = widget.selection_anchor = begin + inserted.size();
        impl_->layout_dirty = impl_->paint_dirty = true;
        auto callback = widget.on_click;
        if (callback) callback();
        return !inserted.empty();
    }

    if (event.kind == InputKind::KeyDown && event.key == Key::Tab) {
        std::vector<std::uint32_t> focusable;
        auto collect_focusable = [&](auto&& self, std::uint32_t index) -> void {
            const Widget& widget = impl_->widgets[index];
            if (!widget.alive || !impl_->effectively_visible(index) ||
                widget.visibility == Visibility::HitTestInvisible) return;
            if (widget.type == WidgetType::Button || widget.type == WidgetType::CheckBox ||
                widget.type == WidgetType::RadioButton || widget.type == WidgetType::Slider ||
                widget.type == WidgetType::EditableText || widget.type == WidgetType::DropDown ||
                widget.type == WidgetType::ComboBox || widget.type == WidgetType::SpinBox ||
                widget.type == WidgetType::ExpandableArea) {
                if (impl_->effectively_hit_testable(index)) focusable.push_back(index);
            }
            for (const std::uint32_t child : widget.children) self(self, child);
        };
        if (impl_->root != no_index) collect_focusable(collect_focusable, impl_->root);
        if (focusable.empty()) return false;
        auto current = std::find(focusable.begin(), focusable.end(), impl_->focused);
        std::size_t next = current == focusable.end() ? 0 : static_cast<std::size_t>(current - focusable.begin());
        if (event.shift) next = next == 0 ? focusable.size() - 1 : next - 1;
        else next = (next + 1) % focusable.size();
        if (impl_->focused != no_index && impl_->widgets[impl_->focused].alive)
            impl_->widgets[impl_->focused].focused = false;
        impl_->focused = focusable[next];
        impl_->widgets[impl_->focused].focused = true;
        impl_->paint_dirty = true;
        return true;
    }


    if (event.kind == InputKind::KeyDown && impl_->focused != no_index &&
        impl_->widgets[impl_->focused].alive && impl_->widgets[impl_->focused].type != WidgetType::EditableText) {
        Widget& widget = impl_->widgets[impl_->focused];
        const bool decrement = event.key == Key::Left || event.key == Key::Down;
        const bool increment = event.key == Key::Right || event.key == Key::Up;
        if (widget.type == WidgetType::Slider && (decrement || increment)) {
            const float step = (widget.maximum - widget.minimum) / 100.0f;
            set_widget_value(widget,
                std::clamp(widget.value + (increment ? step : -step), widget.minimum, widget.maximum));
            auto callback = widget.on_click; if (callback) callback();
            return true;
        }
        if (widget.type == WidgetType::SpinBox && (decrement || increment)) {
            const float next = std::clamp(widget.value + (increment ? widget.step : -widget.step),
                widget.minimum, widget.maximum);
            if (set_widget_value(widget, next)) {
                auto callback = widget.on_click; if (callback) callback();
            }
            return true;
        }
        if ((widget.type == WidgetType::DropDown || widget.type == WidgetType::ComboBox) &&
            (event.key == Key::Escape || event.key == Key::Enter || event.key == Key::Space ||
             event.key == Key::Up || event.key == Key::Down)) {
            const bool is_open = impl_->open_choice == impl_->focused;
            if (event.key == Key::Escape) {
                impl_->open_choice = no_index;
                impl_->hovered_choice = no_index;
            } else if (event.key == Key::Up || event.key == Key::Down) {
                if (!is_open) {
                    impl_->open_choice = impl_->focused;
                    impl_->hovered_choice = widget.type == WidgetType::DropDown ? widget.selected :
                        (widget.selected_options.empty() ? 0 : widget.selected_options.front());
                    impl_->choice_scroll = 0;
                }
                const std::size_t current = impl_->hovered_choice == no_index ? 0 : impl_->hovered_choice;
                impl_->hovered_choice = event.key == Key::Down
                    ? std::min(current + 1, widget.options.size() - 1)
                    : (current == 0 ? 0 : current - 1);
                constexpr float row_height = 28.0f;
                const Widget& root = impl_->widgets[impl_->root];
                const float below = std::max(0.0f, root.rect.y + root.rect.height -
                    (widget.rect.y + widget.rect.height));
                const float above = std::max(0.0f, widget.rect.y - root.rect.y);
                const std::size_t visible_rows = std::min<std::size_t>(8, std::max<std::size_t>(1,
                    static_cast<std::size_t>(std::max(below, above) / row_height)));
                if (impl_->hovered_choice < impl_->choice_scroll) impl_->choice_scroll = impl_->hovered_choice;
                if (impl_->hovered_choice >= impl_->choice_scroll + visible_rows)
                    impl_->choice_scroll = impl_->hovered_choice - visible_rows + 1;
            } else if (!is_open) {
                impl_->open_choice = impl_->focused;
                impl_->hovered_choice = widget.type == WidgetType::DropDown ? widget.selected :
                    (widget.selected_options.empty() ? 0 : widget.selected_options.front());
                impl_->choice_scroll = 0;
            } else {
                const std::size_t selected = impl_->hovered_choice == no_index ? 0 : impl_->hovered_choice;
                bool changed = false;
                const float previous_intrinsic_width = impl_->intrinsic_width(widget);
                if (widget.type == WidgetType::DropDown) {
                    changed = widget.selected != selected;
                    widget.selected = selected;
                } else {
                    auto found = std::find(widget.selected_options.begin(), widget.selected_options.end(), selected);
                    if (found == widget.selected_options.end()) widget.selected_options.push_back(selected);
                    else widget.selected_options.erase(found);
                    changed = true;
                }
                invalidate_choice_size_if_changed(widget, previous_intrinsic_width);
                impl_->open_choice = no_index;
                impl_->hovered_choice = no_index;
                if (changed) { impl_->paint_dirty = true; auto callback = widget.on_click; if (callback) callback(); }
            }
            impl_->paint_dirty = true;
            return true;
        }
        if ((widget.type == WidgetType::CheckBox || widget.type == WidgetType::RadioButton ||
             widget.type == WidgetType::ExpandableArea) &&
            (event.key == Key::Space || event.key == Key::Enter)) {
            auto callback = activate(impl_->focused); if (callback) callback();
            return true;
        }
    }

    if (event.kind == InputKind::KeyDown && impl_->focused != no_index && impl_->widgets[impl_->focused].alive &&
        impl_->widgets[impl_->focused].type == WidgetType::EditableText) {
        Widget& widget = impl_->widgets[impl_->focused];
        const std::size_t selection_begin = std::min(widget.selection_anchor, widget.cursor);
        const std::size_t selection_end = std::max(widget.selection_anchor, widget.cursor);
        const bool has_selection = selection_begin != selection_end;
        bool changed = false;
        auto erase_selection = [&] {
            if (!has_selection) return false;
            widget.text.erase(selection_begin, selection_end - selection_begin);
            widget.cursor = widget.selection_anchor = selection_begin;
            return true;
        };
        if (event.key == Key::SelectAll) {
            widget.selection_anchor = 0;
            widget.cursor = widget.text.size();
            impl_->paint_dirty = true;
            return true;
        }
        if (event.key == Key::Copy || event.key == Key::Cut) {
            if (has_selection && impl_->clipboard_write)
                impl_->clipboard_write(std::string_view(widget.text).substr(selection_begin, selection_end - selection_begin));
            if (event.key == Key::Cut && erase_selection()) {
                changed = true;
            } else {
                impl_->paint_dirty = true;
                return event.key == Key::Copy || has_selection;
            }
        } else if (event.key == Key::Paste) {
            if (!impl_->clipboard_read) return false;
            std::string pasted = impl_->clipboard_read();
            if (!valid_utf8(pasted)) return false;
            if (!widget.multiline) {
                pasted.erase(std::remove(pasted.begin(), pasted.end(), '\n'), pasted.end());
                pasted.erase(std::remove(pasted.begin(), pasted.end(), '\r'), pasted.end());
            }
            if (pasted.empty()) return false;
            widget.text.replace(selection_begin, selection_end - selection_begin, pasted);
            widget.cursor = widget.selection_anchor = selection_begin + pasted.size();
            changed = true;
        } else if (event.key == Key::Backspace) {
            if (!erase_selection() && widget.cursor > 0) {
                const std::size_t begin = previous_utf8_boundary(widget.text, widget.cursor);
                widget.text.erase(begin, widget.cursor - begin);
                widget.cursor = widget.selection_anchor = begin;
                changed = true;
            } else changed = has_selection;
        } else if (event.key == Key::Delete) {
            if (!erase_selection() && widget.cursor < widget.text.size()) {
                const std::size_t end = next_utf8_boundary(widget.text, widget.cursor);
                widget.text.erase(widget.cursor, end - widget.cursor);
                widget.selection_anchor = widget.cursor;
                changed = true;
            } else changed = has_selection;
        } else if (event.key == Key::Left || event.key == Key::Right) {
            std::size_t next = widget.cursor;
            if (!event.shift && has_selection)
                next = event.key == Key::Left ? selection_begin : selection_end;
            else if (event.key == Key::Left) next = previous_utf8_boundary(widget.text, widget.cursor);
            else next = next_utf8_boundary(widget.text, widget.cursor);
            if (!event.shift) widget.selection_anchor = next;
            widget.cursor = next;
            impl_->paint_dirty = true;
        } else if (event.key == Key::Home || event.key == Key::End) {
            std::size_t next = event.key == Key::Home ? 0 : widget.text.size();
            if (widget.multiline) {
                if (event.key == Key::Home) {
                    const std::size_t previous_line = widget.cursor == 0 ? std::string::npos : widget.text.rfind('\n', widget.cursor - 1);
                    next = previous_line == std::string::npos ? 0 : previous_line + 1;
                } else {
                    const std::size_t next_line = widget.text.find('\n', widget.cursor);
                    if (next_line != std::string::npos) next = next_line;
                }
            }
            if (!event.shift) widget.selection_anchor = next;
            widget.cursor = next;
            impl_->paint_dirty = true;
        }
        else if (event.key == Key::Enter && widget.multiline) {
            widget.text.replace(selection_begin, selection_end - selection_begin, "\n");
            widget.cursor = widget.selection_anchor = selection_begin + 1;
            changed = true;
        }
        if (changed) {
            widget.authored_text = widget.text;
            impl_->layout_dirty = impl_->paint_dirty = true;
            auto callback = widget.on_click; if (callback) callback();
        }
        return changed || event.key == Key::Left || event.key == Key::Right || event.key == Key::Home ||
            event.key == Key::End || event.key == Key::SelectAll;
    }


    if (event.kind == InputKind::KeyDown && (event.key == Key::Enter || event.key == Key::Space) &&
        impl_->focused != no_index && impl_->widgets[impl_->focused].alive &&
        impl_->effectively_hit_testable(impl_->focused)) {
        const WidgetType type = impl_->widgets[impl_->focused].type;
        auto callback = (type == WidgetType::Button || type == WidgetType::CheckBox || type == WidgetType::RadioButton ||
            type == WidgetType::DropDown || type == WidgetType::ComboBox) ? activate(impl_->focused) : impl_->widgets[impl_->focused].on_click;
        consumed = true;
        if (callback) callback();
    }
    return consumed;
}

} // namespace veyra
