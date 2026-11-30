#include "../runtime/internal.hpp"
#include "checkbox.hpp"

namespace veyra {
namespace module = detail::widgets::checkbox;

Result<WidgetHandle> UIContext::create_checkbox(WidgetHandle parent, std::string_view text, bool checked, ValueCallback on_change) {
    if (!valid_utf8(text)) return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (result) { auto& widget = impl_->widgets[result.value().index]; widget.text = widget.authored_text = text; widget.checked = checked; widget.on_click = std::move(on_change); }
    return result;
}

} // namespace veyra
