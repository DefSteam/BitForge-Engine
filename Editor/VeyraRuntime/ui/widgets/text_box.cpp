#include "../runtime/internal.hpp"
#include "text_box.hpp"

namespace veyra {
namespace module = detail::widgets::text_box;

Result<WidgetHandle> UIContext::create_text_box(WidgetHandle parent, std::string_view text, bool multiline) {
    if (!valid_utf8(text)) return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (result) { auto& widget = impl_->widgets[result.value().index]; widget.text = widget.authored_text = text; widget.multiline = multiline; }
    return result;
}

} // namespace veyra
