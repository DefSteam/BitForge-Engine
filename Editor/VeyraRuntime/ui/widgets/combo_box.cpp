#include "../runtime/internal.hpp"
#include "combo_box.hpp"

namespace veyra {
namespace module = detail::widgets::combo_box;

Result<WidgetHandle> UIContext::create_combo_box(WidgetHandle parent, std::vector<std::string> options, std::size_t selected, ValueCallback on_change) {
    if (options.empty() || selected >= options.size() ||
        !std::all_of(options.begin(), options.end(), [](const auto& option) { return valid_utf8(option); }))
        return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (result) { auto& widget = impl_->widgets[result.value().index]; widget.options = std::move(options); widget.selected = selected; widget.selected_options = {selected}; widget.on_click = std::move(on_change); }
    return result;
}

} // namespace veyra
