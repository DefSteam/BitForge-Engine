#include "../runtime/internal.hpp"
#include "canvas.hpp"

namespace veyra {
namespace module = detail::widgets::canvas;

Result<WidgetHandle> UIContext::create_canvas(WidgetHandle parent) { return impl_->create_child(parent, module::widget_type, module::default_layout); }

} // namespace veyra
