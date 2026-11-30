#include "../runtime/internal.hpp"
#include "radio_button.hpp"

namespace veyra {
namespace module = detail::widgets::radio_button;

Result<WidgetHandle> UIContext::create_radio_button(WidgetHandle parent, std::string_view text, std::string_view group, bool checked, ValueCallback on_change) {
    if (group.empty() || !valid_utf8(text)) return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (!result) return result;
    auto& widget = impl_->widgets[result.value().index];
    widget.text = widget.authored_text = text; widget.group = group; widget.checked = checked; widget.on_click = std::move(on_change);
    if (checked) for (Widget& other : impl_->widgets)
        if (&other != &widget && other.alive && other.type == WidgetType::RadioButton && other.group == group) other.checked = false;
    return result;
}

} // namespace veyra
