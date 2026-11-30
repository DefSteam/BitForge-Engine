#include "../runtime/internal.hpp"
#include "root.hpp"
namespace veyra {
namespace module = detail::widgets::root;
Result<WidgetHandle> UIContext::create_root(float width, float height) {
    if (impl_->root != no_index) return UIError::AlreadyHasRoot;
    if (!finite_nonnegative(width) || !finite_nonnegative(height)) return UIError::InvalidGeometry;
    const auto index = impl_->allocate(module::widget_type, no_index);
    impl_->root = index;
    impl_->full_damage = true;
    impl_->viewport_width = width;
    impl_->viewport_height = height;
    impl_->widgets[index].rect = {0, 0, width / impl_->scale, height / impl_->scale};
    impl_->layout_dirty = true;
    impl_->paint_dirty = true;
    return impl_->handle(index);
}
}
