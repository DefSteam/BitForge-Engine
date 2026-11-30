#include "../runtime/internal.hpp"
#include "rich_text_block.hpp"

namespace veyra {
namespace module = detail::widgets::rich_text_block;

Result<WidgetHandle> UIContext::create_rich_text_block(WidgetHandle parent, std::string_view markup) {
    if (!valid_utf8(markup)) return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (result) { auto& widget = impl_->widgets[result.value().index]; widget.text = widget.authored_text = markup; }
    return result;
}

} // namespace veyra
