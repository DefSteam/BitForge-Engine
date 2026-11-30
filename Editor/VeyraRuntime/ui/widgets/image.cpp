#include "../runtime/internal.hpp"
#include "image.hpp"

namespace veyra {
namespace module = detail::widgets::image;

Result<WidgetHandle> UIContext::create_image(WidgetHandle parent, std::string_view resource_id) {
    if (resource_id.empty()) return UIError::InvalidGeometry;
    auto result = impl_->create_child(parent, module::widget_type);
    if (result) impl_->widgets[result.value().index].image_source = resource_id;
    return result;
}

} // namespace veyra
