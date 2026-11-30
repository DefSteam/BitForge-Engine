#include "../runtime/internal.hpp"
#include "radial_progress_bar.hpp"

namespace veyra {
namespace module = detail::widgets::radial_progress_bar;

Result<WidgetHandle> UIContext::create_radial_progress_bar(WidgetHandle parent, float minimum, float maximum, float value,
    ProgressFillStyle fill_style) {
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || !std::isfinite(value) ||
        maximum <= minimum || value < minimum || value > maximum) return UIError::InvalidGeometry;
    if (fill_style > ProgressFillStyle::Dotted) return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (result) { auto& widget = impl_->widgets[result.value().index]; widget.minimum = minimum; widget.maximum = maximum; widget.value = value; widget.progress_fill_style = fill_style; }
    return result;
}

} // namespace veyra
