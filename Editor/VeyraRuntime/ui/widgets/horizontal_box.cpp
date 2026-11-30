#include "../runtime/internal.hpp"
#include "horizontal_box.hpp"

namespace veyra {
namespace module = detail::widgets::horizontal_box;

Result<WidgetHandle> UIContext::create_horizontal_box(WidgetHandle parent) { return impl_->create_child(parent, module::widget_type, module::default_layout); }

} // namespace veyra
