#include "runtime/internal.hpp"

namespace veyra {

UIContext::UIContext() : impl_(new Impl()) {}

UIContext::~UIContext() { delete impl_; }

UIContext::UIContext(UIContext&& other) noexcept : impl_(std::exchange(other.impl_, nullptr)) {}

UIContext& UIContext::operator=(UIContext&& other) noexcept {
    if (this != &other) {
        delete impl_;
        impl_ = std::exchange(other.impl_, nullptr);
    }
    return *this;
}





























































Result<void> UIContext::reparent(WidgetHandle handle, WidgetHandle new_parent_handle) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    auto new_parent = impl_->lookup(new_parent_handle);
    if (!new_parent) return new_parent.error();
    if (checked.value()->type == WidgetType::Root) return UIError::InvalidParent;
    if (checked.value()->parent == new_parent_handle.index) return {};
    if (!impl_->can_add_child(*new_parent.value())) return UIError::InvalidParent;

    for (std::uint32_t ancestor = new_parent_handle.index; ancestor != no_index;
         ancestor = impl_->widgets[ancestor].parent) {
        if (ancestor == handle.index) return UIError::ParentingCycle;
    }
    if (checked.value()->parent == new_parent_handle.index) return {};

    const std::uint32_t old_parent = checked.value()->parent;
    if (old_parent != no_index) {
        auto& old_children = impl_->widgets[old_parent].children;
        old_children.erase(std::remove(old_children.begin(), old_children.end(), handle.index), old_children.end());
    }
    checked.value()->parent = new_parent_handle.index;
    impl_->widgets[new_parent_handle.index].children.push_back(handle.index);
    for (std::uint32_t i = 0; i < impl_->widgets.size(); ++i) {
        Widget& widget = impl_->widgets[i];
        if (!widget.alive || impl_->effectively_hit_testable(i)) continue;
        widget.hovered = widget.pressed = widget.focused = false;
        if (impl_->hovered == i) impl_->hovered = no_index;
        if (impl_->pressed == i) impl_->pressed = no_index;
        if (impl_->focused == i) impl_->focused = no_index;
    }
    impl_->layout_dirty = true;
    impl_->paint_dirty = true;
    return {};
}

Result<void> UIContext::destroy(WidgetHandle handle) {
    auto checked = impl_->lookup(handle);
    if (!checked) return checked.error();
    impl_->destroy_index(handle.index);
    impl_->layout_dirty = true;
    impl_->paint_dirty = true;
    return {};
}

} // namespace veyra
