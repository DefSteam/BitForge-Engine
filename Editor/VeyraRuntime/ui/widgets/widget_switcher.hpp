#pragma once

#include "widget_type.hpp"
#include <veyra/ui.hpp>

namespace veyra::detail::widgets::widget_switcher {
inline constexpr WidgetType widget_type = WidgetType::Panel;
inline constexpr Layout default_layout = Layout::WidgetSwitcher;
}
