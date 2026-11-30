#include "../runtime/internal.hpp"
#include "size_box.hpp"

namespace veyra {
namespace module = detail::widgets::size_box;

Result<WidgetHandle> UIContext::create_size_box(WidgetHandle parent) { return impl_->create_child(parent, module::widget_type, module::default_layout); }

} // namespace veyra
