#pragma once

#include <cstdint>
#include <cstddef>
#include <array>
#include <functional>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace veyra {

enum class UIError {
    InvalidHandle,
    WrongContext,
    InvalidParent,
    ParentingCycle,
    InvalidGeometry,
    AlreadyHasRoot,
    DuplicateId,
};

template <typename T>
class Result {
public:
    Result(T value) : value_(std::move(value)) {}
    Result(UIError error) : value_(error) {}

    [[nodiscard]] bool has_value() const noexcept { return std::holds_alternative<T>(value_); }
    explicit operator bool() const noexcept { return has_value(); }
    [[nodiscard]] T& value() & { return std::get<T>(value_); }
    [[nodiscard]] const T& value() const& { return std::get<T>(value_); }
    [[nodiscard]] T&& value() && { return std::get<T>(std::move(value_)); }
    [[nodiscard]] UIError error() const { return std::get<UIError>(value_); }

private:
    std::variant<T, UIError> value_;
};

template <>
class Result<void> {
public:
    Result() = default;
    Result(UIError error) : error_(error) {}

    [[nodiscard]] bool has_value() const noexcept { return !error_.has_value(); }
    explicit operator bool() const noexcept { return has_value(); }
    [[nodiscard]] UIError error() const { return *error_; }

private:
    std::optional<UIError> error_;
};

struct WidgetHandle {
    std::uint32_t context = 0;
    std::uint32_t index = 0;
    std::uint32_t generation = 0;

    [[nodiscard]] explicit operator bool() const noexcept { return context != 0 && generation != 0; }
    friend bool operator==(WidgetHandle, WidgetHandle) = default;
};

struct Color {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;
    friend bool operator==(Color, Color) = default;
};

struct Rect {
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
    friend bool operator==(const Rect&, const Rect&) = default;
};

enum class Layout { Overlay, HorizontalBox, VerticalBox, Canvas, GridBox, SizeBox, Border, ScrollBox, WidgetSwitcher };
enum class ScrollDirection : std::uint8_t { Vertical, Horizontal, Both };
enum class Visibility : std::uint8_t { Visible, Collapsed, Hidden, HitTestInvisible, SelfHitTestInvisible };
enum class Alignment : std::uint8_t { Fill, Start, Center, End };
enum class TextAlignment : std::uint8_t { Left, Center, Right };
enum class ProgressFillStyle : std::uint8_t { Solid, Dotted };
enum class DrawKind { FillRect, FillCircle, FillRoundedRect, StrokeRoundedRect, ShadowRoundedRect,
                      Text, ClipPush, ClipPop, Image };

struct ThrobberOptions {
    std::uint32_t dot_count = 8;
    float speed = 1;
    float dot_size = 5;
    std::string image_resource;
    friend bool operator==(const ThrobberOptions&, const ThrobberOptions&) = default;
};

// Insets are ordered left, top, right, bottom. Assigning one number sets all sides.
struct Insets {
    float left = 0, top = 0, right = 0, bottom = 0;
    constexpr Insets(float all = 0) : left(all), top(all), right(all), bottom(all) {}
    constexpr Insets(float left, float top, float right, float bottom)
        : left(left), top(top), right(right), bottom(bottom) {}
    [[nodiscard]] constexpr float horizontal() const { return left + right; }
    [[nodiscard]] constexpr float vertical() const { return top + bottom; }
    [[nodiscard]] constexpr bool uniform() const { return left == top && left == right && left == bottom; }
    friend bool operator==(const Insets&, const Insets&) = default;
};

enum class AnimationProperty : std::uint8_t {
    Padding, Size, Opacity, BackgroundColor, TextColor, OutlineColor, ShadowColor,
    Text, Translation, Rotation, Scale, Pivot, SlotPadding
};
enum class KeyframeInterpolation : std::uint8_t { Step, Linear, Bezier };

struct AnimationKeyframe {
    double time_seconds = 0;
    std::array<float, 4> value{};
    std::string text;
    KeyframeInterpolation interpolation = KeyframeInterpolation::Linear;
    // Control point offsets relative to this key and the next key. Time is in
    // seconds; values use the same units as the animated property.
    float out_handle_time = 0, out_handle_value = 0;
    float in_handle_time = 0, in_handle_value = 0;
};

struct AnimationTrack {
    std::string widget_id;
    AnimationProperty property = AnimationProperty::Opacity;
    std::vector<AnimationKeyframe> keyframes;
};

struct AnimationClip {
    std::string name;
    double duration_seconds = 1;
    std::vector<AnimationTrack> tracks;
};

struct AnimationPlaybackOptions {
    bool loop = false;
    bool reverse = false;
    bool from_current_time = false;
    float speed = 1;
};

struct AnimationPlaybackInfo {
    double time_seconds = 0;
    double time_remaining_seconds = 0;
    float speed = 1;
    bool playing = false;
    bool paused = false;
    bool loop = false;
    bool reverse = false;
};

struct RenderTransform {
    float translation_x = 0, translation_y = 0;
    float rotation_degrees = 0;
    float scale_x = 1, scale_y = 1;
    float pivot_x = .5f, pivot_y = .5f;
    friend bool operator==(const RenderTransform&, const RenderTransform&) = default;
};

struct AffineTransform {
    float m00 = 1, m01 = 0, m10 = 0, m11 = 1, tx = 0, ty = 0;
    friend bool operator==(const AffineTransform&, const AffineTransform&) = default;
};

// A slot describes how a child is arranged by its parent panel.
struct Slot {
    Alignment horizontal = Alignment::Fill;
    Alignment vertical = Alignment::Fill;
    Insets padding{};
    float anchor_min_x = 0, anchor_min_y = 0;
    float anchor_max_x = 0, anchor_max_y = 0;
    float offset_x = 0, offset_y = 0, offset_width = 100, offset_height = 30;
    float pivot_x = 0, pivot_y = 0;
    bool auto_size = false;
    std::uint32_t row = 0, column = 0, row_span = 1, column_span = 1;
    // HorizontalBox/VerticalBox: -1 preserves the default sizing behavior,
    // 0 uses desired size, and a positive value shares remaining space by weight.
    float fill_weight = -1;
    friend bool operator==(const Slot&, const Slot&) = default;
};

struct Style {
    std::optional<Color> background;
    std::optional<Color> background_hovered;
    std::optional<Color> background_pressed;
    std::optional<Color> background_focused;
    std::optional<Color> background_disabled;
    std::optional<Color> foreground;
    Insets padding{};
    float width = -1;
    float height = -1;
    // Negative means no minimum constraint; zero remains a valid enabled minimum.
    float min_width = -1;
    float min_height = -1;
    float max_width = -1;
    float max_height = -1;
    bool clip_children = false;
    TextAlignment text_alignment = TextAlignment::Left;
    float font_size = 16;
    std::optional<Color> outline_color;
    float outline_thickness = -1;
    float corner_radius = -1;
    std::optional<Color> shadow_color;
    float shadow_blur = 0;
    float shadow_offset_x = 0;
    float shadow_offset_y = 0;
    float opacity = 1;
    friend bool operator==(const Style&, const Style&) = default;
};

// Runtime-wide design tokens. Widgets can override individual colors and dimensions
// with Style; changing a theme invalidates paint while preserving widget state.
struct Theme {
    Color panel_background{27, 32, 42, 255};
    Color text{232, 237, 245, 255};
    Color button{42, 50, 64, 255};
    Color button_hovered{53, 64, 82, 255};
    Color button_focused{38, 54, 79, 255};
    Color button_pressed{31, 40, 55, 255};
    Color control_background{19, 24, 33, 255};
    Color control_accent{121, 167, 255, 255};
    Color control_border{61, 72, 90, 255};
    Color outline{47, 57, 73, 255};
    float outline_thickness = 1;
    float corner_radius = 6;
    float button_height = 36;
    float row_gap = 0;
    float column_gap = 0;
    Color control_hovered{25, 33, 46, 255};
    Color control_border_hovered{101, 125, 160, 255};
    Color on_accent{14, 24, 42, 255};
};

struct DrawCommand {
    DrawKind kind = DrawKind::FillRect;
    Rect rect{};
    Color color{};
    std::string text;
    std::string widget_id;
    TextAlignment text_alignment = TextAlignment::Left;
    std::string resource_id;
    float font_size = 16;
    float corner_radius = 0;
    float thickness = 0;
    float offset_x = 0;
    float offset_y = 0;
    float blur_radius = 0;
    std::size_t selection_start = std::numeric_limits<std::size_t>::max();
    std::size_t selection_end = std::numeric_limits<std::size_t>::max();
    std::size_t text_cursor = std::numeric_limits<std::size_t>::max();
    Color selection_color{75, 132, 214, 150};
    float text_inset = 12;
    AffineTransform transform{};
    float rotation_degrees = 0;
    float transform_pivot_x = 0, transform_pivot_y = 0;
    friend bool operator==(const DrawCommand&, const DrawCommand&) = default;
};

enum class InputKind { PointerMove, PointerDown, PointerUp, KeyDown, TextInput, PointerWheel };
enum class Key { Enter, Space, Tab, Escape, Backspace, Delete, Left, Right, Up, Down, Home, End,
                 SelectAll, Copy, Cut, Paste, Other };

struct InputEvent {
    InputKind kind = InputKind::PointerMove;
    float x = 0;
    float y = 0;
    Key key = Key::Other;
    bool shift = false;
    std::string text;
    float wheel_x = 0;
    float wheel_y = 0;
};

struct TextSelection {
    std::size_t anchor = 0;
    std::size_t caret = 0;
    friend bool operator==(const TextSelection&, const TextSelection&) = default;
};

struct Diagnostics {
    std::size_t widget_count = 0;
    std::size_t layout_passes = 0;
    std::size_t draw_builds = 0;
    std::size_t draw_commands = 0;
    std::size_t widget_paint_rebuilds = 0;
    std::size_t widget_paint_cache_hits = 0;
    std::size_t widget_paint_cache_bytes = 0;
    std::size_t dirty_region_count = 0;
    double layout_ms = 0;
    double draw_prep_ms = 0;
    std::size_t widget_storage_bytes = 0;
    std::size_t style_storage_bytes = 0;
    std::size_t draw_command_storage_bytes = 0;
    std::size_t context_storage_bytes = 0;
    std::size_t estimated_memory_bytes = 0;
};

// Sizes are in window logical units and framebuffer pixels respectively.
// viewport is in framebuffer pixels, measured from the framebuffer's top left.
struct ViewportConfig {
    float window_width = 0, window_height = 0;
    float framebuffer_width = 0, framebuffer_height = 0;
    float ui_scale = 1;
    Rect viewport{};
};

struct ViewportMapping {
    ViewportConfig config{};
    // Convert window-logical input into the viewport-local physical coordinates
    // accepted by UIContext::dispatch(). Non-pointer event fields are unchanged.
    [[nodiscard]] InputEvent map_input(InputEvent event) const;
};

enum class FrameIssueKind { InvalidViewport, InvalidClip, EmptyClip, ClipOutsideViewport,
    UnmatchedClipPop, UnmatchedClipPush, InvalidCommandBounds, CommandOutsideViewport,
    WidgetOutsideViewport, ZeroSizeWidget };
struct FrameIssue {
    FrameIssueKind kind{};
    std::size_t command_index = 0;
    std::string widget_id;
    Rect rect{};
};
struct FrameReport {
    Rect viewport{};
    Rect active_clip{};
    std::size_t command_count = 0, widget_count = 0, clip_pushes = 0, clip_pops = 0;
    std::size_t update_count = 0, draw_revision = 0;
    std::array<std::size_t, 9> commands_by_kind{};
    // Effective clip after each push/pop, or at submission for draw commands.
    std::vector<Rect> command_clips;
    std::vector<FrameIssue> issues;
    [[nodiscard]] bool clip_stack_valid() const;
};
[[nodiscard]] FrameReport validate_frame(const std::vector<DrawCommand>& commands, Rect viewport,
    const std::vector<std::pair<std::string, Rect>>& widgets = {});

// A batch is ordered and non-atomic: successful operations remain applied.
class UIContext;
struct Mutation {
    std::string name;
    std::function<Result<void>(UIContext&)> apply;
};
struct MutationError {
    std::size_t index = 0;
    std::string name;
    UIError error = UIError::InvalidHandle;
};
struct FlushResult {
    std::size_t revision = 0;
    bool commands_changed = false;
};

class UIContext {
public:
    using ClickCallback = std::function<void()>;
    using ValueCallback = std::function<void()>;
    using ClipboardReadCallback = std::function<std::string()>;
    using ClipboardWriteCallback = std::function<void(std::string_view)>;
    // Return the shaped width in logical units for the supplied logical font size.
    using TextMeasureCallback = std::function<float(std::string_view, float)>;

    UIContext();
    ~UIContext();
    UIContext(UIContext&&) noexcept;
    UIContext& operator=(UIContext&&) noexcept;
    UIContext(const UIContext&) = delete;
    UIContext& operator=(const UIContext&) = delete;

    [[nodiscard]] Result<WidgetHandle> create_root(float width, float height);
    [[nodiscard]] Result<WidgetHandle> create_overlay(WidgetHandle parent);
    [[nodiscard]] Result<WidgetHandle> create_horizontal_box(WidgetHandle parent);
    [[nodiscard]] Result<WidgetHandle> create_vertical_box(WidgetHandle parent);
    [[nodiscard]] Result<WidgetHandle> create_canvas(WidgetHandle parent);
    [[nodiscard]] Result<WidgetHandle> create_grid_box(WidgetHandle parent);
    [[nodiscard]] Result<WidgetHandle> create_size_box(WidgetHandle parent);
    [[nodiscard]] Result<WidgetHandle> create_border(WidgetHandle parent);
    [[nodiscard]] Result<WidgetHandle> create_scroll_box(WidgetHandle parent, ScrollDirection direction = ScrollDirection::Vertical);
    [[nodiscard]] Result<WidgetHandle> create_widget_switcher(WidgetHandle parent);
    [[nodiscard]] Result<void> set_active_widget_index(WidgetHandle switcher, std::size_t index);
    [[nodiscard]] Result<std::size_t> active_widget_index(WidgetHandle switcher) const;
    [[nodiscard]] Result<WidgetHandle> create_text_box(WidgetHandle parent, std::string_view text, bool multiline = false);
    [[nodiscard]] Result<WidgetHandle> create_button(WidgetHandle parent, std::string_view text, ClickCallback on_click);
    [[nodiscard]] Result<WidgetHandle> create_checkbox(WidgetHandle parent, std::string_view text, bool checked = false, ValueCallback on_change = {});
    [[nodiscard]] Result<WidgetHandle> create_radio_button(WidgetHandle parent, std::string_view text, std::string_view group, bool checked = false, ValueCallback on_change = {});
    [[nodiscard]] Result<WidgetHandle> create_slider(WidgetHandle parent, float minimum, float maximum, float value, ValueCallback on_change = {});
    [[nodiscard]] Result<WidgetHandle> create_progress_bar(WidgetHandle parent, float minimum, float maximum, float value,
        ProgressFillStyle fill_style = ProgressFillStyle::Solid);
    [[nodiscard]] Result<WidgetHandle> create_radial_progress_bar(WidgetHandle parent, float minimum, float maximum, float value,
        ProgressFillStyle fill_style = ProgressFillStyle::Solid);
    [[nodiscard]] Result<WidgetHandle> create_spin_box(WidgetHandle parent, float minimum, float maximum,
        float value, float step = 1, ValueCallback on_change = {});
    [[nodiscard]] Result<WidgetHandle> create_expandable_area(WidgetHandle parent, std::string_view title,
        bool expanded = true, ValueCallback on_toggle = {});
    [[nodiscard]] Result<WidgetHandle> create_throbber(WidgetHandle parent, ThrobberOptions options = {});
    [[nodiscard]] Result<WidgetHandle> create_circular_throbber(WidgetHandle parent, ThrobberOptions options = {10, 1, 3, {}});
    [[nodiscard]] Result<WidgetHandle> create_separator(WidgetHandle parent);
    [[nodiscard]] Result<WidgetHandle> create_rich_text_block(WidgetHandle parent, std::string_view markup);
    [[nodiscard]] Result<WidgetHandle> create_editable_text(WidgetHandle parent, std::string_view text = {}, bool multiline = false, ValueCallback on_change = {});
    [[nodiscard]] Result<WidgetHandle> create_dropdown(WidgetHandle parent, std::vector<std::string> options, std::size_t selected = 0, ValueCallback on_change = {});
    [[nodiscard]] Result<WidgetHandle> create_combo_box(WidgetHandle parent, std::vector<std::string> options, std::size_t selected = 0, ValueCallback on_change = {});
    [[nodiscard]] Result<WidgetHandle> create_image(WidgetHandle parent, std::string_view resource_id);
    [[nodiscard]] Result<WidgetHandle> create_spacer(WidgetHandle parent);
    [[nodiscard]] Result<void> reparent(WidgetHandle widget, WidgetHandle new_parent);
    [[nodiscard]] Result<void> destroy(WidgetHandle widget);
    [[nodiscard]] Result<void> set_text(WidgetHandle widget, std::string_view text);
    [[nodiscard]] Result<void> set_checked(WidgetHandle widget, bool checked);
    [[nodiscard]] Result<bool> is_checked(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_value(WidgetHandle widget, float value);
    [[nodiscard]] Result<float> value(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_progress_fill_style(WidgetHandle widget, ProgressFillStyle style);
    [[nodiscard]] Result<ProgressFillStyle> progress_fill_style(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_throbber_options(WidgetHandle widget, ThrobberOptions options);
    [[nodiscard]] Result<ThrobberOptions> throbber_options(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_expanded(WidgetHandle widget, bool expanded);
    [[nodiscard]] Result<bool> is_expanded(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_options(WidgetHandle widget, std::vector<std::string> options, std::size_t selected = 0);
    [[nodiscard]] Result<std::size_t> selected_index(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_selected_options(WidgetHandle widget, std::vector<std::size_t> selected);
    [[nodiscard]] Result<std::vector<std::size_t>> selected_options(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_image_source(WidgetHandle widget, std::string_view resource_id);
    [[nodiscard]] Result<void> set_scroll_direction(WidgetHandle widget, ScrollDirection direction);
    [[nodiscard]] Result<ScrollDirection> scroll_direction(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_id(WidgetHandle widget, std::string_view id);
    [[nodiscard]] Result<std::string> text(WidgetHandle widget) const;
    [[nodiscard]] Result<TextSelection> text_selection(WidgetHandle widget) const;
    [[nodiscard]] Result<std::string> selected_text(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_text_selection(WidgetHandle widget, std::size_t anchor, std::size_t caret);
    // Clipboard access remains host-owned. Unset hooks make copy/paste no-ops.
    void set_clipboard_callbacks(ClipboardReadCallback read, ClipboardWriteCallback write);
    // An empty callback restores the renderer-independent width estimate.
    void set_text_measure_callback(TextMeasureCallback measure);
    [[nodiscard]] Result<void> focus(WidgetHandle widget);
    [[nodiscard]] Result<bool> is_focused(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_style(WidgetHandle widget, const Style& style);
    [[nodiscard]] Result<Style> style(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_slot(WidgetHandle widget, const Slot& slot);
    [[nodiscard]] Result<Slot> slot(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_render_transform(WidgetHandle widget, const RenderTransform& transform);
    [[nodiscard]] Result<RenderTransform> render_transform(WidgetHandle widget) const;
    [[nodiscard]] Result<void> set_visibility(WidgetHandle widget, Visibility visibility);
    [[nodiscard]] Result<Visibility> visibility(WidgetHandle widget) const;
    // Enabled state is inherited by descendants. Disabled widgets still render,
    // but cannot hover, receive focus, or activate from pointer/keyboard input.
    [[nodiscard]] Result<void> set_enabled(WidgetHandle widget, bool enabled);
    [[nodiscard]] Result<bool> is_enabled(WidgetHandle widget) const;
    // Compatibility helper: false maps to Collapsed, true maps to Visible.
    [[nodiscard]] Result<void> set_visible(WidgetHandle widget, bool visible);
    [[nodiscard]] Result<void> set_theme(const Theme& theme);
    [[nodiscard]] Result<void> resize(WidgetHandle root, float width, float height);
    // Independently size either root axis from its children instead of the viewport.
    [[nodiscard]] Result<void> set_root_content_sizing(WidgetHandle root, bool width, bool height);
    // Window dimensions and pointer coordinates are physical pixels. Widget
    // properties use logical units; draw commands and widget_bounds use pixels.
    [[nodiscard]] Result<void> set_scale_factor(float scale);
    [[nodiscard]] float scale_factor() const noexcept;

    // Uses viewport-local framebuffer pixels for layout and draw commands.
    // The host places the viewport and applies its matching scissor at submit.
    // This selects viewport-sized root layout, overriding root content sizing.
    [[nodiscard]] Result<ViewportMapping> sync_viewport(WidgetHandle root, const ViewportConfig& config);

    // Returns true when the UI consumed the event.
    [[nodiscard]] Result<bool> dispatch(const InputEvent& event);
    void update();
    // Applies pending layout and paint updates, including animation progression.
    [[nodiscard]] FlushResult flush();
    [[nodiscard]] std::vector<MutationError> apply_batch(const std::vector<Mutation>& mutations);

    [[nodiscard]] Result<void> set_animation_clips(std::vector<AnimationClip> clips);
    [[nodiscard]] std::vector<AnimationClip> animation_clips() const;
    [[nodiscard]] Result<std::uint64_t> play_animation(std::string_view clip_name,
        const AnimationPlaybackOptions& options = {});
    [[nodiscard]] Result<void> pause_animation(std::uint64_t playback_id);
    [[nodiscard]] Result<void> resume_animation(std::uint64_t playback_id);
    [[nodiscard]] Result<void> stop_animation(std::uint64_t playback_id);
    [[nodiscard]] Result<void> set_animation_time(std::uint64_t playback_id, double time_seconds);
    [[nodiscard]] Result<void> set_animation_speed(std::uint64_t playback_id, float speed);
    [[nodiscard]] Result<AnimationPlaybackInfo> animation_playback(std::uint64_t playback_id) const;
    [[nodiscard]] Result<void> set_animation_loop(std::uint64_t playback_id, bool loop);

    [[nodiscard]] const std::vector<DrawCommand>& draw_commands() const noexcept;
    // Monotonically increasing counters for hosts that cache a submitted UI
    // surface or derived renderer data. Revisions advance only when layout or
    // the draw-command stream is rebuilt.
    [[nodiscard]] std::size_t layout_revision() const noexcept;
    [[nodiscard]] std::size_t draw_revision() const noexcept;
    // Physical-pixel damage for the latest draw revision. Includes old and new
    // bounds, shadows, clipping changes, removed widgets, and popup overlays.
    // A renderer that missed a revision must repaint its whole retained surface.
    [[nodiscard]] const std::vector<Rect>& dirty_regions() const noexcept;
    // Request repaint after changing an external resource behind a widget ID.
    [[nodiscard]] Result<void> invalidate_paint(WidgetHandle widget);
    [[nodiscard]] std::vector<std::pair<std::string, Rect>> widget_bounds() const;
    [[nodiscard]] Diagnostics diagnostics() const noexcept;
    // Diagnostics and overlay are opt-in and do not modify the UI command stream.
    [[nodiscard]] FrameReport frame_report(Rect viewport) const;
    [[nodiscard]] std::vector<DrawCommand> debug_overlay(Rect viewport) const;
    [[nodiscard]] std::string command_dump() const;

private:
    struct Impl;
    Impl* impl_;
};

} // namespace veyra
