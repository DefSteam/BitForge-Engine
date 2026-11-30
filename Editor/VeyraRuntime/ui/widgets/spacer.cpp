#include "../runtime/internal.hpp"
#include "spacer.hpp"

namespace veyra {
namespace module = detail::widgets::spacer;

Result<WidgetHandle> UIContext::create_spacer(WidgetHandle parent) {
    return impl_->create_child(parent, module::widget_type);
}

} // namespace veyra
