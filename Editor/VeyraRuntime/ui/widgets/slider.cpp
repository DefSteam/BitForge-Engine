#include "../runtime/internal.hpp"
#include "slider.hpp"

namespace veyra {
namespace module = detail::widgets::slider;

Result<WidgetHandle> UIContext::create_slider(WidgetHandle parent, float minimum, float maximum, float value, ValueCallback on_change) {
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || !std::isfinite(value) || maximum <= minimum || value < minimum || value > maximum)
        return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (result) { auto& widget = impl_->widgets[result.value().index]; widget.minimum = minimum; widget.maximum = maximum; widget.value = value; widget.on_click = std::move(on_change); }
    return result;
}

} // namespace veyra
