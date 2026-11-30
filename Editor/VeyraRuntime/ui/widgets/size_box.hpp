#pragma once

#include "widget_type.hpp"
#include <veyra/ui.hpp>

namespace veyra::detail::widgets::size_box {
inline constexpr WidgetType widget_type = WidgetType::Panel;
inline constexpr Layout default_layout = Layout::SizeBox;
}
