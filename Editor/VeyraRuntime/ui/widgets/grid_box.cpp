#include "../runtime/internal.hpp"
#include "grid_box.hpp"

namespace veyra {
namespace module = detail::widgets::grid_box;

Result<WidgetHandle> UIContext::create_grid_box(WidgetHandle parent) { return impl_->create_child(parent, module::widget_type, module::default_layout); }

} // namespace veyra
