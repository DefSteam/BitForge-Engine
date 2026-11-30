#include "../runtime/internal.hpp"
#include "scroll_box.hpp"

namespace veyra {
namespace module = detail::widgets::scroll_box;

Result<WidgetHandle> UIContext::create_scroll_box(WidgetHandle parent, ScrollDirection direction) {
    if (direction > ScrollDirection::Both) return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type, module::default_layout);
    if (result) impl_->widgets[result.value().index].scroll_direction = direction;
    return result;
}

} // namespace veyra
