#include "../runtime/internal.hpp"
#include "overlay.hpp"

namespace veyra {
namespace module = detail::widgets::overlay;

Result<WidgetHandle> UIContext::create_overlay(WidgetHandle parent) { return impl_->create_child(parent, module::widget_type); }

} // namespace veyra
