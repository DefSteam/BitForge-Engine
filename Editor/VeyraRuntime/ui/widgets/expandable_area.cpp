#include "../runtime/internal.hpp"
#include "expandable_area.hpp"

namespace veyra {
namespace module = detail::widgets::expandable_area;

Result<WidgetHandle> UIContext::create_expandable_area(WidgetHandle parent, std::string_view title,
    bool expanded, ValueCallback on_toggle) {
    if (!valid_utf8(title)) return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type, Layout::VerticalBox);
    if (result) {
        auto& widget = impl_->widgets[result.value().index];
        widget.text = widget.authored_text = title;
        widget.expanded = expanded;
        widget.on_click = std::move(on_toggle);
    }
    return result;
}

} // namespace veyra
