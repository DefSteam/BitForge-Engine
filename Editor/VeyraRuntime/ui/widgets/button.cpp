#include "../runtime/internal.hpp"
#include "button.hpp"

namespace veyra {
namespace module = detail::widgets::button;

Result<WidgetHandle> UIContext::create_button(WidgetHandle parent, std::string_view text, ClickCallback on_click) {
    if (!valid_utf8(text)) return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (result) { auto& widget = impl_->widgets[result.value().index]; widget.text = widget.authored_text = text; widget.on_click = std::move(on_click); }
    return result;
}

} // namespace veyra
