#include "../runtime/internal.hpp"
#include "spin_box.hpp"

namespace veyra {
namespace module = detail::widgets::spin_box;

Result<WidgetHandle> UIContext::create_spin_box(WidgetHandle parent, float minimum, float maximum,
    float value, float step, ValueCallback on_change) {
    if (!std::isfinite(minimum) || !std::isfinite(maximum) || !std::isfinite(value) ||
        !std::isfinite(step) || maximum <= minimum || value < minimum || value > maximum || step <= 0)
        return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (result) {
        auto& widget = impl_->widgets[result.value().index];
        widget.minimum = minimum; widget.maximum = maximum; widget.value = value;
        widget.step = step; widget.on_click = std::move(on_change);
    }
    return result;
}

} // namespace veyra
