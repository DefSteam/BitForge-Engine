#include "../runtime/internal.hpp"
#include "editable_text.hpp"

namespace veyra {
namespace module = detail::widgets::editable_text;

Result<WidgetHandle> UIContext::create_editable_text(WidgetHandle parent, std::string_view text, bool multiline, ValueCallback on_change) {
    if (!valid_utf8(text)) return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (result) { auto& widget = impl_->widgets[result.value().index]; widget.text = widget.authored_text = text; widget.cursor = widget.text.size(); widget.selection_anchor = widget.cursor; widget.multiline = multiline; widget.on_click = std::move(on_change); }
    return result;
}

} // namespace veyra
