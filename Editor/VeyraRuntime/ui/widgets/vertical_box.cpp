#include "../runtime/internal.hpp"
#include "vertical_box.hpp"

namespace veyra {
namespace module = detail::widgets::vertical_box;

Result<WidgetHandle> UIContext::create_vertical_box(WidgetHandle parent) { return impl_->create_child(parent, module::widget_type, module::default_layout); }

} // namespace veyra
