#include "../runtime/internal.hpp"
#include "separator.hpp"

namespace veyra {
namespace module = detail::widgets::separator;

Result<WidgetHandle> UIContext::create_separator(WidgetHandle parent) {
    return impl_->create_child(parent, module::widget_type);
}

} // namespace veyra
