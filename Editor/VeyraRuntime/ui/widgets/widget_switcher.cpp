#include "../runtime/internal.hpp"
#include "widget_switcher.hpp"

namespace veyra {
namespace module = detail::widgets::widget_switcher;

Result<WidgetHandle> UIContext::create_widget_switcher(WidgetHandle parent) {
    return impl_->create_child(parent, module::widget_type, module::default_layout);
}

} // namespace veyra

namespace veyra {
namespace module = detail::widgets::widget_switcher;
Result<void> UIContext::set_active_widget_index(WidgetHandle handle, std::size_t index) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    Widget& switcher = *checked.value();
    if (switcher.layout != Layout::WidgetSwitcher ||
        (index >= switcher.children.size() && !(switcher.children.empty() && index == 0)))
        return UIError::InvalidGeometry;
    if (switcher.active_child == index) return {};
    switcher.active_child = index;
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
    impl_->layout_dirty = impl_->paint_dirty = true;
    return {};
}
Result<std::size_t> UIContext::active_widget_index(WidgetHandle handle) const {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    if (checked.value()->layout != Layout::WidgetSwitcher) return UIError::InvalidParent;
    return checked.value()->active_child;
}
}
