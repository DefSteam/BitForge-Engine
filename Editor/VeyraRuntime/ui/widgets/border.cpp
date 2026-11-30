#include "../runtime/internal.hpp"
#include "border.hpp"

namespace veyra {
namespace module = detail::widgets::border;

Result<WidgetHandle> UIContext::create_border(WidgetHandle parent) { return impl_->create_child(parent, module::widget_type, module::default_layout); }

} // namespace veyra
