#include "../runtime/internal.hpp"
#include "throbber.hpp"

namespace veyra {
namespace module = detail::widgets::throbber;

Result<WidgetHandle> UIContext::create_throbber(WidgetHandle parent, ThrobberOptions options) {
    auto result = impl_->create_child(parent, module::widget_type);
    if (!result) return result;
    auto updated = set_throbber_options(result.value(), std::move(options));
    if (!updated) { (void)destroy(result.value()); return updated.error(); }
    return result;
}

} // namespace veyra
