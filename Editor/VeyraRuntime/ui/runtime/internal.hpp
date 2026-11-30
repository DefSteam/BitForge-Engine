#pragma once
#include <veyra/ui.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <utility>
#include "../widgets/widget_type.hpp"

namespace veyra {
inline std::atomic<std::uint32_t> next_context_id{1};
namespace detail {

constexpr std::uint32_t no_index = std::numeric_limits<std::uint32_t>::max();

// Only inputs that affect a widget's own drawing are snapshotted. Children
// retain independent command lists, so changing a parent need not rebuild them.
struct WidgetPaintState {
    WidgetType type = WidgetType::Panel;
    bool hovered = false, pressed = false, focused = false;
    Layout layout = Layout::Overlay;
    // Cached commands use absolute coordinates, so arranged geometry is part
    // of the paint cache key as well as authored visual properties.
    Rect rect{};
    Style style{};
    RenderTransform render_transform{};
    std::string text, stable_id, image_source;
    std::vector<std::string> options;
    std::size_t selected = 0;
    std::vector<std::size_t> selected_options;
    float minimum = 0, maximum = 1, value = 0;
    float animation_phase = 0;
    ProgressFillStyle progress_fill_style = ProgressFillStyle::Solid;
    std::uint32_t throbber_dot_count = 8;
    float throbber_speed = 1, throbber_dot_size = 5;
    bool checked = false, multiline = false, enabled = true;
    bool expanded = true;
    std::size_t cursor = 0, selection_anchor = 0;
    friend bool operator==(const WidgetPaintState&, const WidgetPaintState&) = default;
};

struct Widget : WidgetPaintState {
    std::uint32_t generation = 1, parent = no_index;
    bool alive = false;
    Visibility visibility = Visibility::Visible;
    ScrollDirection scroll_direction = ScrollDirection::Vertical;
    std::size_t active_child = 0;
    float step = 1;
    double animation_seconds = 0;
    Slot slot{};
    Style authored_style{};
    Slot authored_slot{};
    RenderTransform authored_transform{};
    std::string authored_text;
    std::string group;
    float scroll_x = 0, scroll_y = 0;
    UIContext::ClickCallback on_click;
    std::vector<std::uint32_t> children;
    std::optional<WidgetPaintState> paint_state;
    std::vector<DrawCommand> paint_commands;
    std::size_t paint_epoch = 0, paint_revision = 0;
    bool paint_keyboard_focus = false, paint_has_children = false;
    Rect previous_paint_bounds{};
    std::size_t previous_paint_revision = 0, previous_paint_order = 0, paint_seen = 0;
};

inline std::string spin_box_display_text(float value) {
    std::string text = std::to_string(value);
    while (!text.empty() && text.back() == '0') text.pop_back();
    if (!text.empty() && text.back() == '.') text.pop_back();
    return text;
}

inline bool finite_nonnegative(float value) {
    return std::isfinite(value) && value >= 0;
}

inline bool valid_utf8(std::string_view text) {
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i]);
        if (first <= 0x7f) { ++i; continue; }
        std::size_t count = 0;
        std::uint32_t codepoint = 0;
        if (first >= 0xc2 && first <= 0xdf) { count = 2; codepoint = first & 0x1f; }
        else if (first >= 0xe0 && first <= 0xef) { count = 3; codepoint = first & 0x0f; }
        else if (first >= 0xf0 && first <= 0xf4) { count = 4; codepoint = first & 0x07; }
        else return false;
        if (i + count > text.size()) return false;
        for (std::size_t n = 1; n < count; ++n) {
            const auto next = static_cast<unsigned char>(text[i + n]);
            if ((next & 0xc0) != 0x80) return false;
            codepoint = (codepoint << 6) | (next & 0x3f);
        }
        if ((count == 3 && codepoint < 0x800) || (count == 4 && codepoint < 0x10000) ||
            (codepoint >= 0xd800 && codepoint <= 0xdfff) || codepoint > 0x10ffff) return false;
        i += count;
    }
    return true;
}

inline bool valid_padding(const Insets& padding) {
    for (float side : {padding.left, padding.top, padding.right, padding.bottom})
        if (!finite_nonnegative(side) || side > 1'000'000) return false;
    return true;
}

inline bool contains(const Rect& rect, float x, float y) {
    return x >= rect.x && y >= rect.y && x < rect.x + rect.width && y < rect.y + rect.height;
}

inline std::size_t previous_utf8_boundary(std::string_view text, std::size_t offset) {
    if (offset == 0) return 0;
    --offset;
    while (offset > 0 && (static_cast<unsigned char>(text[offset]) & 0xc0) == 0x80) --offset;
    return offset;
}

inline std::size_t next_utf8_boundary(std::string_view text, std::size_t offset) {
    if (offset >= text.size()) return text.size();
    ++offset;
    while (offset < text.size() && (static_cast<unsigned char>(text[offset]) & 0xc0) == 0x80) ++offset;
    return offset;
}

inline float estimated_codepoint_width(std::uint32_t codepoint, float font_size) {
    if (codepoint == '\t') return font_size * 1.32f;
    if (codepoint == ' ' || codepoint == '\r') return font_size * 0.34f;
    if (codepoint < 0x80) {
        if (std::string_view("ilI.,:;!'|`").find(static_cast<char>(codepoint)) != std::string_view::npos)
            return font_size * 0.30f;
        if (std::string_view("MW@#%&").find(static_cast<char>(codepoint)) != std::string_view::npos)
            return font_size * 0.82f;
        return font_size * 0.55f;
    }
    return font_size * (codepoint >= 0x2e80 ? 1.0f : 0.62f);
}

inline std::pair<std::uint32_t, std::size_t> read_codepoint(std::string_view text, std::size_t offset) {
    const unsigned char first = static_cast<unsigned char>(text[offset]);
    if (first < 0x80) return {first, offset + 1};
    if ((first & 0xe0) == 0xc0 && offset + 1 < text.size())
        return {static_cast<std::uint32_t>(first & 0x1f) << 6 |
            static_cast<unsigned char>(text[offset + 1]) & 0x3f, offset + 2};
    if ((first & 0xf0) == 0xe0 && offset + 2 < text.size())
        return {static_cast<std::uint32_t>(first & 0x0f) << 12 |
            static_cast<std::uint32_t>(static_cast<unsigned char>(text[offset + 1]) & 0x3f) << 6 |
            static_cast<unsigned char>(text[offset + 2]) & 0x3f, offset + 3};
    if ((first & 0xf8) == 0xf0 && offset + 3 < text.size())
        return {static_cast<std::uint32_t>(first & 0x07) << 18 |
            static_cast<std::uint32_t>(static_cast<unsigned char>(text[offset + 1]) & 0x3f) << 12 |
            static_cast<std::uint32_t>(static_cast<unsigned char>(text[offset + 2]) & 0x3f) << 6 |
            static_cast<unsigned char>(text[offset + 3]) & 0x3f, offset + 4};
    return {first, offset + 1};
}

struct TextLine { std::size_t begin = 0, end = 0; };

inline float estimated_text_width(std::string_view text, float font_size);

inline float measured_text_width(std::string_view text, float font_size,
                          const UIContext::TextMeasureCallback& measure) {
    if (measure) {
        const float width = measure(text, font_size);
        if (std::isfinite(width) && width >= 0) return width;
    }
    return estimated_text_width(text, font_size);
}

inline std::vector<TextLine> text_lines(std::string_view text, float max_width, float font_size, bool wrap,
                                 const UIContext::TextMeasureCallback& measure) {
    std::vector<TextLine> result;
    const bool bounded = wrap && std::isfinite(max_width);
    std::size_t paragraph = 0;
    do {
        const std::size_t newline = text.find('\n', paragraph);
        const std::size_t paragraph_end = newline == std::string_view::npos ? text.size() : newline;
        if (!bounded || paragraph == paragraph_end) {
            result.push_back({paragraph, paragraph_end});
        } else {
            std::size_t start = paragraph;
            while (start < paragraph_end) {
                std::size_t offset = start;
                std::size_t last_space_end = std::string_view::npos;
                float estimated_width = 0;
                std::size_t cut = paragraph_end;
                while (offset < paragraph_end) {
                    const auto [codepoint, next] = read_codepoint(text, offset);
                    estimated_width += estimated_codepoint_width(codepoint, font_size);
                    const float width = measure
                        ? measured_text_width(text.substr(start, next - start), font_size, measure)
                        : estimated_width;
                    if (width > max_width && offset > start) {
                        cut = last_space_end != std::string_view::npos && last_space_end > start
                            ? last_space_end : offset;
                        break;
                    }
                    if (codepoint == ' ' || codepoint == '\t') last_space_end = next;
                    offset = next;
                }
                if (cut <= start) cut = next_utf8_boundary(text, start);
                result.push_back({start, cut});
                start = cut;
            }
        }
        if (newline == std::string_view::npos) break;
        paragraph = newline + 1;
    } while (paragraph <= text.size());
    return result;
}

struct RichTextSpan { std::size_t begin = 0, end = 0; Color color{}; };
struct ParsedRichText { std::string text; std::vector<RichTextSpan> spans; };

inline ParsedRichText parse_rich_text(std::string_view markup) {
    ParsedRichText parsed;
    std::optional<Color> active;
    std::size_t active_begin = 0;
    const auto flush = [&] {
        if (active && active_begin < parsed.text.size())
            parsed.spans.push_back({active_begin, parsed.text.size(), *active});
    };
    const auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (std::size_t i = 0; i < markup.size();) {
        constexpr std::string_view close = "[/color]";
        constexpr std::string_view open = "[color=#";
        if (markup.substr(i, close.size()) == close && active) {
            flush(); active.reset(); i += close.size(); continue;
        }
        if (markup.substr(i, open.size()) == open) {
            const std::size_t end = markup.find(']', i + open.size());
            const std::size_t digits = end == std::string_view::npos ? 0 : end - (i + open.size());
            if (end != std::string_view::npos && (digits == 6 || digits == 8)) {
                std::uint8_t channels[4]{0, 0, 0, 255};
                bool valid = true;
                for (std::size_t n = 0; n < digits; n += 2) {
                    const int high = hex(markup[i + open.size() + n]);
                    const int low = hex(markup[i + open.size() + n + 1]);
                    if (high < 0 || low < 0) { valid = false; break; }
                    channels[n / 2] = static_cast<std::uint8_t>(high * 16 + low);
                }
                if (valid) {
                    flush();
                    active = Color{channels[0], channels[1], channels[2], channels[3]};
                    active_begin = parsed.text.size();
                    i = end + 1;
                    continue;
                }
            }
        }
        parsed.text.push_back(markup[i++]);
    }
    flush();
    return parsed;
}

inline float estimated_text_width(std::string_view text, float font_size) {
    float width = 0, maximum = 0;
    for (std::size_t offset = 0; offset < text.size();) {
        if (text[offset] == '\n') { maximum = std::max(maximum, width); width = 0; ++offset; continue; }
        const auto [codepoint, next] = read_codepoint(text, offset);
        width += estimated_codepoint_width(codepoint, font_size);
        offset = next;
    }
    return std::max(maximum, width);
}

inline std::size_t text_offset_at_advance(std::string_view text, float x, float font_size,
                                   const UIContext::TextMeasureCallback& measure) {
    float pen = 0;
    for (std::size_t offset = 0; offset < text.size();) {
        const auto next = next_utf8_boundary(text, offset);
        const float next_pen = measured_text_width(text.substr(0, next), font_size, measure);
        const float advance = next_pen - pen;
        if (x < pen + advance * 0.5f) return offset;
        pen = next_pen;
        offset = next;
    }
    return text.size();
}

inline Rect intersect(const Rect& a, const Rect& b) {
    const float left = std::max(a.x, b.x);
    const float top = std::max(a.y, b.y);
    const float right = std::min(a.x + a.width, b.x + b.width);
    const float bottom = std::min(a.y + a.height, b.y + b.height);
    return {left, top, std::max(0.0f, right - left), std::max(0.0f, bottom - top)};
}

inline std::array<float, 4> sample_track(const AnimationTrack& track, double time) {
    if (track.keyframes.empty()) return {};
    const auto& keys = track.keyframes;
    if (time <= keys.front().time_seconds) return keys.front().value;
    if (time >= keys.back().time_seconds) return keys.back().value;
    const auto upper = std::upper_bound(keys.begin(), keys.end(), time,
        [](double at, const AnimationKeyframe& key) { return at < key.time_seconds; });
    const auto& a = *(upper - 1);
    const auto& b = *upper;
    if (a.interpolation == KeyframeInterpolation::Step) return a.value;
    const double span = b.time_seconds - a.time_seconds;
    if (span <= 0) return b.value;
    const double u = std::clamp((time - a.time_seconds) / span, 0.0, 1.0);
    double t = u;
    if (a.interpolation == KeyframeInterpolation::Bezier) {
        const double x0 = a.time_seconds;
        const double x1 = std::clamp(x0 + a.out_handle_time, x0, b.time_seconds);
        const double x2 = std::clamp(b.time_seconds + b.in_handle_time, x1, b.time_seconds);
        const auto cubic = [](double p0, double p1, double p2, double p3, double t) {
            const double q = 1.0 - t;
            return q*q*q*p0 + 3*q*q*t*p1 + 3*q*t*t*p2 + t*t*t*p3;
        };
        double low = 0, high = 1;
        for (int i = 0; i < 20; ++i) {
            t = (low + high) * .5;
            if (cubic(x0, x1, x2, b.time_seconds, t) < time) low = t;
            else high = t;
        }
        t = (low + high) * .5;
        std::array<float, 4> result{};
        for (std::size_t i = 0; i < result.size(); ++i) {
            const double y0 = a.value[i];
            const double y1 = y0 + a.out_handle_value;
            const double y2 = b.value[i] + b.in_handle_value;
            result[i] = static_cast<float>(cubic(y0, y1, y2, b.value[i], t));
        }
        return result;
    }
    std::array<float, 4> result{};
    for (std::size_t i = 0; i < result.size(); ++i)
        result[i] = static_cast<float>(a.value[i] + (b.value[i] - a.value[i]) * u);
    return result;
}

inline float alpha_multiply(float value, float opacity) {
    return static_cast<float>(std::clamp(std::lround(value * opacity), 0l, 255l));
}

inline AffineTransform compose(AffineTransform a, AffineTransform b) {
    return {a.m00*b.m00 + a.m01*b.m10, a.m00*b.m01 + a.m01*b.m11,
        a.m10*b.m00 + a.m11*b.m10, a.m10*b.m01 + a.m11*b.m11,
        a.m00*b.tx + a.m01*b.ty + a.tx, a.m10*b.tx + a.m11*b.ty + a.ty};
}

inline AffineTransform local_transform(Rect rect, const RenderTransform& value) {
    const float angle = value.rotation_degrees * 0.01745329251994329577f;
    const float cosine = std::cos(angle), sine = std::sin(angle);
    const float a = cosine * value.scale_x, b = -sine * value.scale_y;
    const float c = sine * value.scale_x, d = cosine * value.scale_y;
    const float px = rect.x + rect.width * value.pivot_x;
    const float py = rect.y + rect.height * value.pivot_y;
    return {a,b,c,d,px + value.translation_x - a*px - b*py,
        py + value.translation_y - c*px - d*py};
}

inline Rect transformed_bounds(Rect rect, AffineTransform t) {
    const std::array<std::pair<float,float>,4> points{{
        {rect.x, rect.y}, {rect.x + rect.width, rect.y},
        {rect.x, rect.y + rect.height}, {rect.x + rect.width, rect.y + rect.height}}};
    float left = std::numeric_limits<float>::max(), top = left;
    float right = std::numeric_limits<float>::lowest(), bottom = right;
    for (const auto& [x,y] : points) {
        const float tx = t.m00*x + t.m01*y + t.tx;
        const float ty = t.m10*x + t.m11*y + t.ty;
        left=std::min(left,tx); right=std::max(right,tx);
        top=std::min(top,ty); bottom=std::max(bottom,ty);
    }
    return {left,top,right-left,bottom-top};
}

} // namespace detail
using namespace detail;

struct UIContext::Impl {
    explicit Impl() : id(next_context_id.fetch_add(1, std::memory_order_relaxed)) {}

    struct PlayingAnimation {
        std::uint64_t id = 0;
        std::size_t clip = 0;
        double time = 0;
        float speed = 1;
        bool loop = false, reverse = false, playing = true, paused = false, stopped = false;
    };

    std::uint32_t id;
    float scale = 1.0f;
    float viewport_width = 0;
    float viewport_height = 0;
    bool root_content_width = false, root_content_height = false;
    UIContext::ClipboardReadCallback clipboard_read;
    UIContext::TextMeasureCallback text_measure;
    UIContext::ClipboardWriteCallback clipboard_write;
    std::vector<Widget> widgets;
    std::vector<AnimationClip> animation_clips;
    std::vector<PlayingAnimation> playing_animations;
    std::unordered_map<std::string, double> animation_playheads;
    std::uint64_t next_animation_id = 1;
    bool animation_reset_pending = false;
    std::chrono::steady_clock::time_point last_animation_update = std::chrono::steady_clock::now();
    std::vector<std::uint32_t> free_slots;
    std::uint32_t root = no_index;
    std::uint32_t hovered = no_index;
    std::uint32_t pressed = no_index;
    std::uint32_t focused = no_index;
    bool keyboard_navigation = false;
    Theme theme{};
    std::vector<DrawCommand> draw_commands;
    bool layout_dirty = true;
    bool paint_dirty = true;
    bool full_damage = true;
    std::size_t paint_epoch = 1, paint_order = 0;
    std::size_t widget_paint_rebuilds = 0, widget_paint_cache_hits = 0;
    std::vector<Rect> dirty_regions;
    std::vector<DrawCommand> popup_commands;
    std::size_t layout_passes = 0;
    std::size_t draw_builds = 0;
    std::size_t update_count = 0;
    double last_layout_ms = 0;
    double last_draw_prep_ms = 0;
    std::uint32_t open_choice = no_index;
    std::size_t hovered_choice = no_index;
    std::size_t choice_scroll = 0;
    std::vector<Rect> choice_rows;

    void apply_animations(double delta_seconds) {
        const bool any_live = std::any_of(playing_animations.begin(), playing_animations.end(),
            [](const PlayingAnimation& item) { return !item.stopped; });
        if (!any_live && !animation_reset_pending) return;
    for (auto& widget : widgets) {
            if (!widget.alive) continue;
            if (widget.style.padding != widget.authored_style.padding ||
                widget.style.width != widget.authored_style.width || widget.style.height != widget.authored_style.height ||
                widget.slot != widget.authored_slot || widget.text != widget.authored_text)
                layout_dirty = true;
            if (widget.style != widget.authored_style || widget.render_transform != widget.authored_transform ||
                widget.text != widget.authored_text) paint_dirty = true;
            widget.style = widget.authored_style;
            widget.slot = widget.authored_slot;
            widget.render_transform = widget.authored_transform;
            widget.text = widget.authored_text;
        }
        for (auto& animation : playing_animations) {
            if (!animation.playing || animation.paused || animation.clip >= animation_clips.size()) continue;
            const auto& clip = animation_clips[animation.clip];
            animation.time += delta_seconds * animation.speed * (animation.reverse ? -1.0 : 1.0);
            if (animation.loop && clip.duration_seconds > 0) {
                animation.time = std::fmod(animation.time, clip.duration_seconds);
                if (animation.time < 0) animation.time += clip.duration_seconds;
            } else if (animation.reverse && animation.time <= 0) {
                animation.time = 0;
                animation.playing = false;
            } else if (!animation.reverse && animation.time >= clip.duration_seconds) {
                animation.time = clip.duration_seconds;
                animation.playing = false;
            }
            animation_playheads[clip.name] = animation.time;
        }
        for (const auto& animation : playing_animations) {
            if (animation.stopped || animation.clip >= animation_clips.size()) continue;
            const auto& clip = animation_clips[animation.clip];
            for (const auto& track : clip.tracks) {
                auto widget_it = std::find_if(widgets.begin(), widgets.end(), [&](const Widget& widget) {
                    return widget.alive && widget.stable_id == track.widget_id;
                });
                if (widget_it == widgets.end() || track.keyframes.empty()) continue;
                Widget& widget = *widget_it;
                const auto values = sample_track(track, animation.time);
                switch (track.property) {
                case AnimationProperty::Padding:
                    widget.style.padding = Insets(std::max(0.0f, values[0]), std::max(0.0f, values[1]),
                        std::max(0.0f, values[2]), std::max(0.0f, values[3]));
                    layout_dirty = true;
                    break;
                case AnimationProperty::SlotPadding:
                    widget.slot.padding = Insets(std::max(0.0f, values[0]), std::max(0.0f, values[1]),
                        std::max(0.0f, values[2]), std::max(0.0f, values[3]));
                    layout_dirty = true;
                    break;
                case AnimationProperty::Size:
                    if (widget.parent != no_index && widgets[widget.parent].layout == Layout::Canvas) {
                        Widget& parent = widgets[widget.parent];
                        const float inner_width = std::max(0.0f, parent.rect.width - parent.style.padding.horizontal());
                        const float inner_height = std::max(0.0f, parent.rect.height - parent.style.padding.vertical());
                        const float span_x = inner_width * (widget.slot.anchor_max_x - widget.slot.anchor_min_x);
                        const float span_y = inner_height * (widget.slot.anchor_max_y - widget.slot.anchor_min_y);
                        const float desired_width = std::max(0.0f, values[0]);
                        const float desired_height = std::max(0.0f, values[1]);
                        widget.slot.auto_size = false;
                        widget.slot.offset_width = span_x > 0
                            ? span_x - widget.slot.offset_x - desired_width : desired_width;
                        widget.slot.offset_height = span_y > 0
                            ? span_y - widget.slot.offset_y - desired_height : desired_height;
                    } else {
                        widget.style.width = std::clamp(values[0], -1.0f, 1'000'000.0f);
                        widget.style.height = std::clamp(values[1], -1.0f, 1'000'000.0f);
                    }
                    layout_dirty = true;
                    break;
                case AnimationProperty::Opacity:
                    widget.style.opacity = std::clamp(values[0], 0.0f, 1.0f);
                    paint_dirty = true;
                    break;
                case AnimationProperty::BackgroundColor:
                case AnimationProperty::TextColor:
                case AnimationProperty::OutlineColor:
                case AnimationProperty::ShadowColor: {
                    Color value{static_cast<std::uint8_t>(std::clamp(std::lround(values[0]), 0l, 255l)),
                        static_cast<std::uint8_t>(std::clamp(std::lround(values[1]), 0l, 255l)),
                        static_cast<std::uint8_t>(std::clamp(std::lround(values[2]), 0l, 255l)),
                        static_cast<std::uint8_t>(std::clamp(std::lround(values[3]), 0l, 255l))};
                    if (track.property == AnimationProperty::BackgroundColor) widget.style.background = value;
                    else if (track.property == AnimationProperty::TextColor) widget.style.foreground = value;
                    else if (track.property == AnimationProperty::OutlineColor) widget.style.outline_color = value;
                    else widget.style.shadow_color = value;
                    paint_dirty = true;
                    break;
                }
                case AnimationProperty::Text: {
                    const auto& keys = track.keyframes;
                    auto it = std::upper_bound(keys.begin(), keys.end(), animation.time,
                        [](double at, const AnimationKeyframe& key) { return at < key.time_seconds; });
                    widget.text = it == keys.begin() ? keys.front().text : (it - 1)->text;
                    widget.cursor = widget.text.size();
                    widget.selection_anchor = widget.cursor;
                    layout_dirty = paint_dirty = true;
                    break;
                }
                case AnimationProperty::Translation:
                    widget.render_transform.translation_x = values[0];
                    widget.render_transform.translation_y = values[1];
                    paint_dirty = true;
                    break;
                case AnimationProperty::Rotation:
                    widget.render_transform.rotation_degrees = values[0];
                    paint_dirty = true;
                    break;
                case AnimationProperty::Scale:
                    widget.render_transform.scale_x = values[0];
                    widget.render_transform.scale_y = values[1];
                    paint_dirty = true;
                    break;
                case AnimationProperty::Pivot:
                    widget.render_transform.pivot_x = std::clamp(values[0], 0.0f, 1.0f);
                    widget.render_transform.pivot_y = std::clamp(values[1], 0.0f, 1.0f);
                    paint_dirty = true;
                    break;
                }
            }
        }
        animation_reset_pending = false;
    }

    Result<Widget*> lookup(WidgetHandle handle) {
        if (handle.context != id) return UIError::WrongContext;
        if (handle.index >= widgets.size()) return UIError::InvalidHandle;
        Widget& widget = widgets[handle.index];
        if (!widget.alive || widget.generation != handle.generation) return UIError::InvalidHandle;
        return &widget;
    }

    Result<const Widget*> lookup(WidgetHandle handle) const {
        if (handle.context != id) return UIError::WrongContext;
        if (handle.index >= widgets.size()) return UIError::InvalidHandle;
        const Widget& widget = widgets[handle.index];
        if (!widget.alive || widget.generation != handle.generation) return UIError::InvalidHandle;
        return &widget;
    }

    WidgetHandle handle(std::uint32_t index) const {
        return {id, index, widgets[index].generation};
    }

    Result<WidgetHandle> create_child(WidgetHandle parent_handle, WidgetType type,
                                      Layout layout = Layout::Overlay) {
        auto checked_parent = lookup(parent_handle);
        if (!checked_parent) return checked_parent.error();
        if (!can_add_child(*checked_parent.value())) return UIError::InvalidParent;
        const std::uint32_t index = allocate(type, parent_handle.index, layout);
        layout_dirty = paint_dirty = true;
        return handle(index);
    }

    bool effectively_layout_participating(std::uint32_t index) const {
        for (std::uint32_t current = index; current != no_index; current = widgets[current].parent) {
            if (!widgets[current].alive || widgets[current].visibility == Visibility::Collapsed) return false;
            const std::uint32_t parent = widgets[current].parent;
            if (parent != no_index && widgets[parent].type == WidgetType::ExpandableArea && !widgets[parent].expanded)
                return false;
            if (parent != no_index && widgets[parent].layout == Layout::WidgetSwitcher) {
                const auto& children = widgets[parent].children;
                const auto found = std::find(children.begin(), children.end(), current);
                if (found == children.end() || static_cast<std::size_t>(found - children.begin()) != widgets[parent].active_child)
                    return false;
            }
        }
        return true;
    }

    bool effectively_visible(std::uint32_t index) const {
        if (!effectively_layout_participating(index)) return false;
        for (std::uint32_t current = index; current != no_index; current = widgets[current].parent)
            if (!widgets[current].alive || widgets[current].visibility == Visibility::Hidden) return false;
        return true;
    }

    bool effectively_hit_testable(std::uint32_t index) const {
        if (!effectively_layout_participating(index) || !effectively_enabled(index)) return false;
        for (std::uint32_t current = index; current != no_index; current = widgets[current].parent) {
            const Visibility mode = widgets[current].visibility;
            if (!widgets[current].alive || mode == Visibility::Collapsed || mode == Visibility::Hidden ||
                mode == Visibility::HitTestInvisible ||
                (current == index && mode == Visibility::SelfHitTestInvisible)) return false;
        }
        return true;
    }

    bool effectively_enabled(std::uint32_t index) const {
        for (std::uint32_t current = index; current != no_index; current = widgets[current].parent)
            if (!widgets[current].alive || !widgets[current].enabled) return false;
        return true;
    }

    std::uint32_t allocate(WidgetType type, std::uint32_t parent, Layout layout = Layout::Overlay) {
        std::uint32_t index;
        if (free_slots.empty()) {
            index = static_cast<std::uint32_t>(widgets.size());
            widgets.emplace_back();
        } else {
            index = free_slots.back();
            free_slots.pop_back();
        }
        Widget& widget = widgets[index];
        widget.type = type;
        widget.parent = parent;
        widget.alive = true;
        widget.visibility = Visibility::Visible;
        widget.enabled = true;
        widget.hovered = false;
        widget.pressed = false;
        widget.focused = false;
        widget.layout = layout;
        widget.scroll_direction = ScrollDirection::Vertical;
        widget.active_child = 0;
        widget.expanded = true;
        widget.step = 1;
        widget.animation_seconds = 0;
        widget.rect = {};
        widget.style = {};
        widget.authored_style = {};
        widget.slot = {};
        widget.authored_slot = {};
        widget.render_transform = {};
        widget.authored_transform = {};
        if (parent != no_index) {
            if (widgets[parent].type == WidgetType::Button) widget.slot.padding = {4, 2, 4, 2};
            else if (widgets[parent].type == WidgetType::Panel && widgets[parent].layout == Layout::Border)
                widget.slot.padding = 2;
        }
        widget.text.clear();
        widget.authored_text.clear();
        widget.stable_id.clear();
        widget.group.clear();
        widget.image_source.clear();
        widget.options.clear();
        widget.selected = 0;
        widget.selected_options.clear();
        widget.minimum = 0;
        widget.maximum = 1;
        widget.value = 0;
        widget.progress_fill_style = ProgressFillStyle::Solid;
        widget.throbber_dot_count = 8;
        widget.throbber_speed = 1;
        widget.throbber_dot_size = 5;
        widget.scroll_x = widget.scroll_y = 0;
        widget.checked = false;
        widget.multiline = false;
        widget.cursor = 0;
        widget.selection_anchor = 0;
        widget.on_click = {};
        widget.paint_state.reset();
        widget.children.clear();
        if (parent != no_index) widgets[parent].children.push_back(index);
        return index;
    }

    static float clamp_style_dimension(float value, float minimum, float maximum) {
        const float upper = maximum >= 0 ? maximum : 1'000'000.0f;
        return std::clamp(value, minimum >= 0 ? minimum : 0.0f, upper);
    }

    float intrinsic_height(const Widget& widget, float available_width = std::numeric_limits<float>::infinity()) const {
        return clamp_style_dimension(intrinsic_height_unconstrained(widget, available_width),
            widget.style.min_height, widget.style.max_height);
    }

    float intrinsic_height_unconstrained(const Widget& widget, float available_width) const {
        if (widget.style.height >= 0 && !(widget.type == WidgetType::Root && root_content_height)) return widget.style.height;
        switch (widget.type) {
        case WidgetType::TextBox: case WidgetType::RichTextBlock:
        case WidgetType::EditableText: {
            const float line_height = std::max(20.0f, widget.style.font_size + 2.0f);
            if (!widget.multiline && widget.type != WidgetType::RichTextBlock) return widget.type == WidgetType::EditableText ?
                std::max(36.0f, line_height + widget.style.padding.vertical()) :
                line_height + widget.style.padding.vertical();
            const float inset = widget.type == WidgetType::EditableText ? 24.0f : 0.0f;
            const float content_width = std::max(0.0f, available_width - widget.style.padding.horizontal() - inset);
            const auto lines = text_lines(widget.text, content_width, widget.style.font_size, true, text_measure);
            return line_height * static_cast<float>(lines.size()) +
                   widget.style.padding.vertical();
        }
        case WidgetType::Button:
            return widget.children.empty() ? std::max(theme.button_height, widget.style.font_size + 8.0f) :
                std::max({theme.button_height, widget.style.font_size + 8.0f,
                    intrinsic_height(widgets[widget.children.front()], available_width) + widgets[widget.children.front()].slot.padding.vertical() + widget.style.padding.vertical()});
        case WidgetType::Root: {
            float extent = 0;
            for (auto index : widget.children) {
                const Widget& child = widgets[index];
                if (!child.alive || child.visibility == Visibility::Collapsed || !effectively_layout_participating(index)) continue;
                extent = std::max(extent, intrinsic_height(child, available_width) + child.slot.padding.vertical());
            }
            return extent + widget.style.padding.vertical();
        }
        case WidgetType::ExpandableArea: {
            if (!widget.expanded || widget.children.empty()) return 32;
            float content_height = 0;
            for (const auto index : widget.children) {
                const Widget& child = widgets[index];
                if (!child.alive || child.visibility == Visibility::Collapsed) continue;
                content_height += intrinsic_height(child, available_width) + child.slot.padding.vertical();
            }
            if (widget.children.size() > 1) content_height += theme.column_gap * (widget.children.size() - 1);
            return 32 + content_height + widget.style.padding.vertical();
        }
        case WidgetType::Panel: {
            if (widget.children.empty()) return widget.layout == Layout::SizeBox || widget.layout == Layout::Canvas ?
                widget.style.padding.vertical() : 64;
            if (widget.layout == Layout::Canvas) {
                float extent = 0;
                for (auto index : widget.children) {
                    const Widget& child = widgets[index];
                    if (!child.alive || child.visibility == Visibility::Collapsed || !effectively_layout_participating(index)) continue;
                    const float anchor_span = child.slot.anchor_max_y - child.slot.anchor_min_y;
                    if (anchor_span > 0 && !child.slot.auto_size) {
                        // Stretched slots store edge offsets, not a height. Their
                        // desired extent must come from the child; otherwise a
                        // content-sized root with zero offsets collapses to zero.
                        const float desired = intrinsic_height(child, available_width);
                        extent = std::max(extent, (desired + child.slot.offset_y + child.slot.offset_height) / anchor_span);
                        continue;
                    }
                    const float height = child.slot.auto_size || (child.layout == Layout::SizeBox && child.style.height < 0) ?
                        intrinsic_height(child, available_width) : child.slot.offset_height;
                    extent = std::max(extent, child.slot.offset_y + height * (1.0f - child.slot.pivot_y));
                }
                return std::max(0.0f, extent) + widget.style.padding.vertical();
            }
            float result = 0;
            std::size_t count = 0;
            for (auto index : widget.children) {
                const Widget& child = widgets[index];
                if (!child.alive || child.visibility == Visibility::Collapsed || !effectively_layout_participating(index)) continue;
                const float child_width = std::isfinite(available_width)
                    ? std::max(0.0f, available_width - widget.style.padding.horizontal())
                    : std::numeric_limits<float>::infinity();
                const float child_height = intrinsic_height(child, child_width) + child.slot.padding.vertical();
                result = widget.layout == Layout::VerticalBox || widget.layout == Layout::ScrollBox
                    ? result + child_height : std::max(result, child_height);
                ++count;
            }
            if ((widget.layout == Layout::VerticalBox || widget.layout == Layout::ScrollBox) && count > 1)
                result += theme.column_gap * (count - 1);
            return result + widget.style.padding.vertical();
        }
        case WidgetType::Spacer: return 20;
        case WidgetType::CheckBox: case WidgetType::RadioButton: return std::max(32.0f, widget.style.font_size + 8.0f);
        case WidgetType::Slider: return 32;
        case WidgetType::ProgressBar: return 24;
        case WidgetType::DropDown: case WidgetType::ComboBox: return std::max(36.0f, widget.style.font_size + 8.0f);
        case WidgetType::Image: return 64;
        case WidgetType::Throbber: case WidgetType::CircularThrobber: return 32;
        case WidgetType::SpinBox: return std::max(36.0f, widget.style.font_size + 8.0f) + widget.style.padding.vertical();
        case WidgetType::Separator: return 2;
        case WidgetType::RadialProgressBar: return 80;
        }
        return 24;
    }

    bool can_add_child(const Widget& widget) const {
        if (widget.type == WidgetType::TextBox || widget.type == WidgetType::RichTextBlock || widget.type == WidgetType::Spacer ||
            widget.type == WidgetType::CheckBox || widget.type == WidgetType::RadioButton ||
            widget.type == WidgetType::Slider || widget.type == WidgetType::ProgressBar ||
            widget.type == WidgetType::EditableText || widget.type == WidgetType::DropDown ||
            widget.type == WidgetType::ComboBox || widget.type == WidgetType::Image ||
            widget.type == WidgetType::Throbber || widget.type == WidgetType::CircularThrobber ||
            widget.type == WidgetType::SpinBox || widget.type == WidgetType::Separator ||
            widget.type == WidgetType::RadialProgressBar) return false;
        if (widget.type == WidgetType::Button || widget.layout == Layout::SizeBox || widget.layout == Layout::Border)
            return widget.children.empty();
        return true;
    }

    float intrinsic_width(const Widget& widget) const {
        return clamp_style_dimension(intrinsic_width_unconstrained(widget), widget.style.min_width, widget.style.max_width);
    }

    std::string choice_display_text(const Widget& widget) const {
        if (widget.type == WidgetType::DropDown)
            return widget.selected < widget.options.size() ? widget.options[widget.selected] : std::string{};
        std::string display;
        for (const std::size_t selected : widget.selected_options) {
            if (selected >= widget.options.size()) continue;
            if (!display.empty()) display += ", ";
            display += widget.options[selected];
        }
        return display.empty() ? "Select..." : display;
    }

    float intrinsic_width_unconstrained(const Widget& widget) const {
        if (widget.style.width >= 0 && !(widget.type == WidgetType::Root && root_content_width)) return widget.style.width;
        if (widget.type == WidgetType::Button && !widget.children.empty())
            return intrinsic_width(widgets[widget.children.front()]) + widgets[widget.children.front()].slot.padding.horizontal() + widget.style.padding.horizontal();
        if (widget.type == WidgetType::CheckBox || widget.type == WidgetType::RadioButton)
            return std::max(44.0f, measured_text_width(widget.text, widget.style.font_size, text_measure) + 36.0f);
        if (widget.type == WidgetType::TextBox || widget.type == WidgetType::RichTextBlock || widget.type == WidgetType::Button ||
            widget.type == WidgetType::EditableText)
            return std::max(40.0f, measured_text_width(widget.text, widget.style.font_size, text_measure) +
                (widget.type == WidgetType::TextBox ? widget.style.padding.horizontal() : 24.0f));
        if (widget.type == WidgetType::DropDown || widget.type == WidgetType::ComboBox)
            return std::max(40.0f, measured_text_width(choice_display_text(widget), widget.style.font_size, text_measure) + 34.0f);
        if (widget.type == WidgetType::SpinBox)
            return std::max(40.0f, measured_text_width(spin_box_display_text(widget.value), widget.style.font_size, text_measure) +
                widget.style.padding.horizontal() + 40.0f);
        if (widget.type == WidgetType::Spacer) return 20;
        if (widget.type == WidgetType::Throbber)
            return std::max(32.0f, widget.throbber_dot_count * widget.throbber_dot_size * 2.0f);
        if (widget.type == WidgetType::CircularThrobber) return 32;
        if (widget.type == WidgetType::Separator) return 1;
        if (widget.type == WidgetType::RadialProgressBar) return 80;
        if (widget.type == WidgetType::Panel && widget.layout == Layout::SizeBox && widget.children.empty())
            return widget.style.padding.horizontal();
        if (widget.type == WidgetType::Root) {
            float extent = 0;
            for (auto index : widget.children) {
                const Widget& child = widgets[index];
                if (!child.alive || child.visibility == Visibility::Collapsed || !effectively_layout_participating(index)) continue;
                extent = std::max(extent, intrinsic_width(child) + child.slot.padding.horizontal());
            }
            return extent + widget.style.padding.horizontal();
        }
        if (widget.type == WidgetType::Panel && widget.layout == Layout::Canvas) {
            float extent = 0;
            for (auto index : widget.children) {
                const Widget& child = widgets[index];
                if (!child.alive || child.visibility == Visibility::Collapsed || !effectively_layout_participating(index)) continue;
                const float anchor_span = child.slot.anchor_max_x - child.slot.anchor_min_x;
                if (anchor_span > 0 && !child.slot.auto_size) {
                    const float desired = intrinsic_width(child);
                    extent = std::max(extent, (desired + child.slot.offset_x + child.slot.offset_width) / anchor_span);
                    continue;
                }
                const float width = child.slot.auto_size || (child.layout == Layout::SizeBox && child.style.width < 0) ?
                    intrinsic_width(child) : child.slot.offset_width;
                extent = std::max(extent, child.slot.offset_x + width * (1.0f - child.slot.pivot_x));
            }
            return std::max(0.0f, extent) + widget.style.padding.horizontal();
        }
        if ((widget.type == WidgetType::Panel || widget.type == WidgetType::ExpandableArea) &&
            !widget.children.empty() && widget.layout != Layout::Canvas) {
            float result = 0;
            std::size_t count = 0;
            for (auto index : widget.children) {
                const Widget& child = widgets[index];
                if (!child.alive || child.visibility == Visibility::Collapsed || !effectively_layout_participating(index)) continue;
                const float child_width = intrinsic_width(child) + child.slot.padding.horizontal();
                result = widget.layout == Layout::HorizontalBox
                    ? result + child_width : std::max(result, child_width);
                ++count;
            }
            if (widget.layout == Layout::HorizontalBox && count > 1)
                result += theme.row_gap * (count - 1);
            if (widget.type == WidgetType::ExpandableArea)
                result = std::max(result, measured_text_width(widget.text, widget.style.font_size, text_measure) + 40.0f);
            return result + widget.style.padding.horizontal();
        }
        return 100;
    }

    void arrange(std::uint32_t index) {
        Widget& parent = widgets[index];
        if (index == root && parent.alive) {
            if (root_content_width) parent.rect.width = intrinsic_width(parent);
            if (root_content_height) parent.rect.height = intrinsic_height(parent, parent.rect.width);
        }
        if (!parent.alive || parent.visibility == Visibility::Collapsed || parent.children.empty() ||
            (parent.type == WidgetType::ExpandableArea && !parent.expanded)) return;
        const Insets& padding = parent.style.padding;
        const float left = parent.rect.x + padding.left;
        const float top = parent.rect.y + padding.top + (parent.type == WidgetType::ExpandableArea ? 32.0f : 0.0f);
        const float inner_width = std::max(0.0f, parent.rect.width - padding.horizontal());
        const float inner_height = std::max(0.0f, parent.rect.height - padding.vertical() -
            (parent.type == WidgetType::ExpandableArea ? 32.0f : 0.0f));
        const Layout layout = parent.type == WidgetType::Button ? Layout::Overlay : parent.layout;
        auto place = [&](std::uint32_t child_index, Rect area) {
            Widget& child = widgets[child_index];
            const Slot& slot = child.slot;
            area.x += slot.padding.left; area.y += slot.padding.top;
            area.width = std::max(0.0f, area.width - slot.padding.horizontal());
            area.height = std::max(0.0f, area.height - slot.padding.vertical());
            const auto dimension = [](float available, float desired, Alignment alignment) {
                return alignment == Alignment::Fill ? available : std::min(available, std::max(0.0f, desired));
            };
            const bool wrap_box = child.layout == Layout::SizeBox;
            const float width = clamp_style_dimension(child.style.width >= 0 ? std::min(area.width, child.style.width) :
                wrap_box ? std::min(area.width, intrinsic_width(child)) :
                dimension(area.width, intrinsic_width(child), slot.horizontal), child.style.min_width, child.style.max_width);
            const float height = clamp_style_dimension(child.style.height >= 0 ? std::min(area.height, child.style.height) :
                wrap_box ? std::min(area.height, intrinsic_height(child, width)) :
                dimension(area.height, intrinsic_height(child, width), slot.vertical), child.style.min_height, child.style.max_height);
            const auto offset = [](float available, float size, Alignment alignment) {
                return alignment == Alignment::Center ? (available - size) * 0.5f :
                    alignment == Alignment::End ? available - size : 0.0f;
            };
            child.rect = {area.x + offset(area.width, width, slot.horizontal),
                          area.y + offset(area.height, height, slot.vertical), width, height};
            arrange(child_index);
        };
        if (layout == Layout::WidgetSwitcher) {
            if (parent.active_child < parent.children.size()) {
                const std::uint32_t child = parent.children[parent.active_child];
                if (widgets[child].alive && widgets[child].visibility != Visibility::Collapsed)
                    place(child, {left, top, inner_width, inner_height});
            }
            return;
        }
        if (layout == Layout::Canvas) {
            for (auto child_index : parent.children) {
                Widget& child = widgets[child_index];
                if (!child.alive || child.visibility == Visibility::Collapsed) continue;
                const Slot& slot = child.slot;
                const float anchor_x = left + inner_width * slot.anchor_min_x;
                const float anchor_y = top + inner_height * slot.anchor_min_y;
                const float span_x = inner_width * (slot.anchor_max_x - slot.anchor_min_x);
                const float span_y = inner_height * (slot.anchor_max_y - slot.anchor_min_y);
                const float width = clamp_style_dimension(std::max(0.0f, (slot.auto_size || (child.layout == Layout::SizeBox && child.style.width < 0)) ? intrinsic_width(child) :
                    span_x > 0 ? span_x - slot.offset_x - slot.offset_width : slot.offset_width),
                    child.style.min_width, child.style.max_width);
                const float height = clamp_style_dimension(std::max(0.0f, (slot.auto_size || (child.layout == Layout::SizeBox && child.style.height < 0)) ? intrinsic_height(child, width) :
                    span_y > 0 ? span_y - slot.offset_y - slot.offset_height : slot.offset_height),
                    child.style.min_height, child.style.max_height);
                child.rect = {anchor_x + slot.offset_x - width * slot.pivot_x,
                              anchor_y + slot.offset_y - height * slot.pivot_y, width, height};
                arrange(child_index);
            }
            return;
        }
        if (layout == Layout::GridBox) {
            std::uint32_t rows = 1, columns = 1;
            for (auto child_index : parent.children) {
                const Widget& child = widgets[child_index];
                if (!child.alive || child.visibility == Visibility::Collapsed) continue;
                rows = std::max(rows, child.slot.row + child.slot.row_span);
                columns = std::max(columns, child.slot.column + child.slot.column_span);
            }
            const float cell_width = inner_width / columns, cell_height = inner_height / rows;
            for (auto child_index : parent.children) {
                const Widget& child = widgets[child_index];
                if (!child.alive || child.visibility == Visibility::Collapsed) continue;
                const Slot slot = child.slot;
                place(child_index, {left + cell_width * slot.column, top + cell_height * slot.row,
                                    cell_width * slot.column_span, cell_height * slot.row_span});
            }
            return;
        }
        if (layout == Layout::Overlay || layout == Layout::SizeBox || layout == Layout::Border ||
            (layout == Layout::ScrollBox && parent.scroll_direction == ScrollDirection::Both)) {
            for (auto child_index : parent.children)
                if (widgets[child_index].alive && widgets[child_index].visibility != Visibility::Collapsed)
                    place(child_index, {left - parent.scroll_x, top - parent.scroll_y, inner_width, inner_height});
            return;
        }
        if (layout == Layout::HorizontalBox || layout == Layout::VerticalBox) {
            const bool horizontal = layout == Layout::HorizontalBox;
            const float available = horizontal ? inner_width : inner_height;
            const float gap = horizontal ? theme.row_gap : theme.column_gap;
            auto weight = [&](const Widget& child) {
                if (child.slot.fill_weight >= 0) return child.slot.fill_weight;
                return horizontal && child.style.width < 0 ? 1.0f : 0.0f;
            };
            auto desired = [&](const Widget& child) {
                if (horizontal) return intrinsic_width(child) + child.slot.padding.horizontal();
                const float child_width = child.style.width >= 0 ? std::min(inner_width, child.style.width) : inner_width;
                return intrinsic_height(child, child_width) + child.slot.padding.vertical();
            };
            std::size_t count = 0;
            double fixed = 0, total_weight = 0;
            for (auto child_index : parent.children) {
                const Widget& child = widgets[child_index];
                if (!child.alive || child.visibility == Visibility::Collapsed) continue;
                ++count;
                const float child_weight = weight(child);
                if (child_weight > 0) total_weight += child_weight;
                else fixed += desired(child);
            }
            const double gaps = count > 1 ? static_cast<double>(gap) * (count - 1) : 0;
            const double remaining = std::max(0.0, static_cast<double>(available) - fixed - gaps);
            float position = horizontal ? left : top;
            const float end = position + available;
            bool first = true;
            for (auto child_index : parent.children) {
                const Widget& child = widgets[child_index];
                if (!child.alive || child.visibility == Visibility::Collapsed) continue;
                if (!first) position += gap;
                first = false;
                const float child_weight = weight(child);
                const float requested = child_weight > 0 && total_weight > 0 ?
                    static_cast<float>(remaining * child_weight / total_weight) : desired(child);
                const float extent = std::min(requested, std::max(0.0f, end - position));
                if (horizontal) place(child_index, {position, top, extent, inner_height});
                else place(child_index, {left, position, inner_width, extent});
                position += extent;
            }
            return;
        }
        if (layout == Layout::VerticalBox ||
            (layout == Layout::ScrollBox && parent.scroll_direction == ScrollDirection::Vertical)) {
            float y = top;
            bool first = true;
            for (auto child_index : parent.children) {
                const Widget& child = widgets[child_index];
                if (!child.alive || child.visibility == Visibility::Collapsed) continue;
                if (!first) y += theme.column_gap;
                first = false;
                const float child_width = child.style.width >= 0 ? std::min(inner_width, child.style.width) : inner_width;
                const float natural_height = intrinsic_height(child, child_width) + child.slot.padding.vertical();
                const float height = layout == Layout::ScrollBox ? natural_height :
                    std::min(natural_height, std::max(0.0f, top + inner_height - y));
                place(child_index, {left, y - parent.scroll_y, inner_width, height});
                y += height;
            }
            return;
        }
        if (layout == Layout::ScrollBox && parent.scroll_direction == ScrollDirection::Horizontal) {
            float x = left;
            for (auto child_index : parent.children) {
                const Widget& child = widgets[child_index];
                if (!child.alive || child.visibility == Visibility::Collapsed) continue;
                const float width = intrinsic_width(child) + child.slot.padding.horizontal();
                place(child_index, {x - parent.scroll_x, top, width, inner_height});
                x += width;
            }
            return;
        }
        std::size_t automatic_widths = 0, visible_children = 0;
        float fixed_widths = 0;
        for (auto child_index : parent.children) {
            const Widget& child = widgets[child_index];
            if (!child.alive || child.visibility == Visibility::Collapsed) continue;
            ++visible_children;
            if (child.style.width >= 0) fixed_widths += child.style.width + child.slot.padding.horizontal();
            else ++automatic_widths;
        }
        const float gap = theme.row_gap;
        const float gaps = visible_children > 1 ? gap * static_cast<float>(visible_children - 1) : 0;
        const float automatic_width = automatic_widths ? std::max(0.0f, inner_width - fixed_widths - gaps) / automatic_widths : 0;
        float x = left;
        bool first = true;
        for (auto child_index : parent.children) {
            const Widget& child = widgets[child_index];
            if (!child.alive || child.visibility == Visibility::Collapsed) continue;
            if (!first) x += gap;
            first = false;
            const float width = child.style.width >= 0 ? std::min(child.style.width + child.slot.padding.horizontal(), inner_width) : automatic_width;
            place(child_index, {x, top, width, inner_height});
            x += width;
        }
    }

    std::uint32_t hit_test(std::uint32_t index, float x, float y, std::optional<Rect> clip,
                           bool include_scroll = false, AffineTransform parent_transform = {}) const {
        const Widget& widget = widgets[index];
        if (!widget.alive || !effectively_visible(index) || !effectively_enabled(index) ||
            (clip && !contains(*clip, x, y))) return no_index;
        const AffineTransform transform = compose(parent_transform, local_transform(widget.rect, widget.render_transform));
        const float determinant = transform.m00 * transform.m11 - transform.m01 * transform.m10;
        if (std::abs(determinant) < 0.000001f) return no_index;
        const float dx = x - transform.tx, dy = y - transform.ty;
        const float local_x = (transform.m11 * dx - transform.m01 * dy) / determinant;
        const float local_y = (-transform.m10 * dx + transform.m00 * dy) / determinant;
        std::optional<Rect> child_clip = clip;
        if (widget.style.clip_children || widget.type == WidgetType::Root || widget.layout == Layout::ScrollBox) {
            const Rect transformed = transformed_bounds(widget.rect, transform);
            child_clip = child_clip ? intersect(*child_clip, transformed) : transformed;
        }
        if (widget.visibility != Visibility::HitTestInvisible) {
            for (auto it = widget.children.rbegin(); it != widget.children.rend(); ++it) {
                const std::uint32_t hit = hit_test(*it, x, y, child_clip, include_scroll, transform);
                if (hit != no_index) return hit;
            }
        }
        const bool interactive = widget.type == WidgetType::Button || widget.type == WidgetType::CheckBox ||
            widget.type == WidgetType::RadioButton || widget.type == WidgetType::Slider ||
            widget.type == WidgetType::EditableText || widget.type == WidgetType::DropDown ||
            widget.type == WidgetType::ComboBox || widget.type == WidgetType::SpinBox ||
            (widget.type == WidgetType::ExpandableArea && local_y < widget.rect.y + 32.0f) ||
            (include_scroll && widget.layout == Layout::ScrollBox);
        const bool inside = widget.type == WidgetType::ExpandableArea
            ? local_y < widget.rect.y + 32.0f && contains(widget.rect, local_x, local_y)
            : contains(widget.rect, local_x, local_y);
        return interactive && effectively_hit_testable(index) && inside ? index : no_index;
    }

    Color foreground(const Widget& widget) const {
        return widget.style.foreground.value_or(theme.text);
    }

    Color outline(const Widget& widget, Color fallback) const {
        if (widget.style.outline_color) return *widget.style.outline_color;
        if (widget.focused && keyboard_navigation) return theme.control_accent;
        if (widget.hovered) return theme.control_border_hovered;
        return fallback;
    }

    Color control_background(const Widget& widget) const {
        return widget.style.background.value_or(widget.hovered ? theme.control_hovered : theme.control_background);
    }

    void emit_surface(const Widget& widget, Rect rect, std::optional<Color> background,
                      bool default_surface, bool defer_outline = false) {
        const float radius = widget.style.corner_radius < 0 ? theme.corner_radius : widget.style.corner_radius;
        const float outline_width = widget.style.outline_thickness < 0
            ? theme.outline_thickness : widget.style.outline_thickness;
        auto command = [&](DrawKind kind, Color color) -> DrawCommand& {
            DrawCommand item;
            item.kind = kind;
            item.rect = rect;
            item.color = color;
            item.widget_id = widget.stable_id;
            item.corner_radius = radius;
            draw_commands.push_back(std::move(item));
            return draw_commands.back();
        };
        if (widget.style.shadow_color && widget.style.shadow_color->a != 0) {
            DrawCommand& shadow = command(DrawKind::ShadowRoundedRect, *widget.style.shadow_color);
            shadow.offset_x = widget.style.shadow_offset_x;
            shadow.offset_y = widget.style.shadow_offset_y;
            shadow.blur_radius = widget.style.shadow_blur;
        }
        if (background && background->a != 0) {
            command(radius > 0 ? DrawKind::FillRoundedRect : DrawKind::FillRect, *background);
        }
        const bool explicit_outline = widget.style.outline_color.has_value() || widget.style.outline_thickness >= 0;
        if (!defer_outline && outline_width > 0 && (default_surface || background.has_value() || explicit_outline)) {
            DrawCommand& border = command(DrawKind::StrokeRoundedRect, outline(widget, theme.outline));
            border.thickness = outline_width;
        }
    }

    void emit_self(std::uint32_t index) {
        const Widget& widget = widgets[index];
        if (!widget.alive || !effectively_visible(index)) return;
        const float outline_width = widget.style.outline_thickness < 0
            ? theme.outline_thickness : widget.style.outline_thickness;
        const Color control_outline = outline(widget, theme.control_border);
        const float requested_corner_radius = widget.style.corner_radius < 0
            ? theme.corner_radius : widget.style.corner_radius;
        if (widget.type == WidgetType::Root) {
            emit_surface(widget, widget.rect, widget.style.background, false);
        } else if (widget.type == WidgetType::Panel) {
            const bool panel_surface = widget.layout == Layout::Border;
            emit_surface(widget, widget.rect,
                widget.style.background ? widget.style.background :
                    (panel_surface ? std::optional<Color>(theme.panel_background) : std::nullopt), panel_surface);
        } else if (widget.type == WidgetType::ExpandableArea) {
            emit_surface(widget, widget.rect, widget.style.background.value_or(theme.panel_background), true);
            const Rect header{widget.rect.x, widget.rect.y, widget.rect.width,
                std::min(32.0f, widget.rect.height)};
            DrawCommand header_fill{DrawKind::FillRoundedRect, header,
                widget.hovered ? theme.button_hovered : theme.button, {}, widget.stable_id};
            header_fill.corner_radius = requested_corner_radius;
            draw_commands.push_back(std::move(header_fill));
            DrawCommand divider{DrawKind::FillRect,
                {header.x + 1, header.y + header.height - 1, std::max(0.0f, header.width - 2), 1},
                control_outline, {}, widget.stable_id};
            draw_commands.push_back(std::move(divider));
            const float arrow_x = header.x + 12, arrow_y = header.y + 12;
            for (int line = 0; line < 5; ++line) {
                DrawCommand arrow{DrawKind::FillRect,
                    widget.expanded ? Rect{arrow_x + line, arrow_y + 2 + line * .55f, 1.5f, 7 - line * 1.1f} :
                        Rect{arrow_x + line * .55f, arrow_y + line, 7 - line * 1.1f, 1.5f},
                    foreground(widget), {}, widget.stable_id};
                draw_commands.push_back(std::move(arrow));
            }
            draw_commands.push_back({DrawKind::Text,
                {header.x + 28, header.y, std::max(0.0f, header.width - 34), header.height},
                foreground(widget), widget.text, widget.stable_id, widget.style.text_alignment, {}, widget.style.font_size});
        } else if (widget.type == WidgetType::Spacer) {
            emit_surface(widget, widget.rect, widget.style.background, false);
        } else if (widget.type == WidgetType::Button) {
            Color background = theme.button;
            std::optional<Color> state_background;
            if (!effectively_enabled(index)) {
                background = theme.control_background;
                state_background = widget.style.background_disabled;
            } else if (widget.pressed) {
                background = theme.button_pressed;
                state_background = widget.style.background_pressed;
            } else if (widget.hovered) {
                background = theme.button_hovered;
                state_background = widget.style.background_hovered;
            } else if (widget.focused) {
                background = theme.button_focused;
                state_background = widget.style.background_focused;
            }
            emit_surface(widget, widget.rect,
                state_background.value_or(widget.style.background.value_or(background)), true);
            if (widget.children.empty()) {
                draw_commands.push_back({DrawKind::ClipPush, widget.rect, {}, {}, widget.stable_id});
                draw_commands.push_back({DrawKind::Text, widget.rect, foreground(widget), widget.text, widget.stable_id,
                    widget.style.text_alignment, {}, widget.style.font_size});
                draw_commands.push_back({DrawKind::ClipPop, {}, {}, {}, widget.stable_id});
            }
        } else if (widget.type == WidgetType::TextBox || widget.type == WidgetType::RichTextBlock) {
            emit_surface(widget, widget.rect, widget.style.background, false);
            const float line_height = std::max(20.0f, widget.style.font_size + 2.0f);
            const float content_width = std::max(0.0f, widget.rect.width - widget.style.padding.horizontal());
            const ParsedRichText rich = widget.type == WidgetType::RichTextBlock ?
                parse_rich_text(widget.text) : ParsedRichText{widget.text, {}};
            const auto lines = text_lines(rich.text, content_width,
                widget.style.font_size, widget.multiline || widget.type == WidgetType::RichTextBlock, text_measure);
            draw_commands.push_back({DrawKind::ClipPush, widget.rect, {}, {}, widget.stable_id});
            for (std::size_t i = 0; i < lines.size(); ++i) {
                const TextLine line = lines[i];
                const std::string_view line_text(rich.text.data() + line.begin, line.end - line.begin);
                if (widget.type == WidgetType::TextBox) {
                    const Rect line_rect{widget.rect.x + widget.style.padding.left,
                        widget.rect.y + widget.style.padding.top + line_height * static_cast<float>(i),
                        content_width, line_height};
                    draw_commands.push_back({DrawKind::Text, line_rect, foreground(widget),
                        rich.text.substr(line.begin, line.end - line.begin), widget.stable_id,
                        widget.style.text_alignment, {}, widget.style.font_size});
                    draw_commands.back().text_inset = 0;
                    continue;
                }
                const float line_width = measured_text_width(line_text, widget.style.font_size, text_measure);
                const float align_offset = widget.style.text_alignment == TextAlignment::Center ?
                    std::max(0.0f, (content_width - line_width) * .5f) :
                    widget.style.text_alignment == TextAlignment::Right ? std::max(0.0f, content_width - line_width) : 0.0f;
                const float line_y = widget.rect.y + widget.style.padding.top + line_height * static_cast<float>(i);
                if (line.begin == line.end) {
                    draw_commands.push_back({DrawKind::Text,
                        {widget.rect.x + widget.style.padding.left + align_offset, line_y, content_width, line_height},
                        foreground(widget), {}, widget.stable_id, TextAlignment::Left, {}, widget.style.font_size});
                    draw_commands.back().text_inset = 0;
                    continue;
                }
                std::size_t cursor = line.begin;
                while (cursor < line.end) {
                    const RichTextSpan* span = nullptr;
                    std::size_t run_end = line.end;
                    for (const RichTextSpan& candidate : rich.spans) {
                        if (candidate.begin <= cursor && cursor < candidate.end) {
                            span = &candidate;
                            run_end = std::min(line.end, candidate.end);
                            break;
                        }
                        if (candidate.begin > cursor) run_end = std::min(run_end, candidate.begin);
                    }
                    const std::size_t prefix_size = cursor - line.begin;
                    const float prefix_width = measured_text_width(line_text.substr(0, prefix_size),
                        widget.style.font_size, text_measure);
                    const float run_width = measured_text_width(
                        std::string_view(rich.text.data() + cursor, run_end - cursor), widget.style.font_size, text_measure);
                    DrawCommand run{DrawKind::Text,
                        {widget.rect.x + widget.style.padding.left + align_offset + prefix_width, line_y,
                            std::max(1.0f, run_width + 1.0f), line_height},
                        span ? span->color : foreground(widget), rich.text.substr(cursor, run_end - cursor),
                        widget.stable_id, TextAlignment::Left, {}, widget.style.font_size};
                    run.text_inset = 0;
                    draw_commands.push_back(std::move(run));
                    cursor = run_end;
                }
            }
            draw_commands.push_back({DrawKind::ClipPop, {}, {}, {}, widget.stable_id});
        } else if (widget.type == WidgetType::CheckBox || widget.type == WidgetType::RadioButton) {
            emit_surface(widget, widget.rect, widget.style.background, false);
            const float size = 18;
            Rect indicator{widget.rect.x + 2, widget.rect.y + (widget.rect.height - size) * 0.5f, size, size};
            if (widget.type == WidgetType::RadioButton) {
                draw_commands.push_back({DrawKind::FillCircle, indicator,
                    outline_width > 0 ? (widget.checked && !widget.style.outline_color ? theme.control_accent : control_outline) :
                        theme.control_background, {}, widget.stable_id});
                const float inset = outline_width > 0 ? std::min(outline_width, size * 0.5f) : 0.0f;
                indicator.x += inset; indicator.y += inset; indicator.width -= inset * 2; indicator.height -= inset * 2;
                draw_commands.push_back({DrawKind::FillCircle, indicator,
                    widget.hovered ? theme.control_hovered : theme.control_background, {}, widget.stable_id});
                if (widget.checked) {
                    const Rect dot{widget.rect.x + 2 + size * .25f,
                        widget.rect.y + (widget.rect.height - size * .5f) * .5f, size * .5f, size * .5f};
                    draw_commands.push_back({DrawKind::FillCircle, dot, theme.control_accent, {}, widget.stable_id});
                }
            } else {
                const float radius = std::min(requested_corner_radius, size * 0.5f);
                draw_commands.push_back({DrawKind::FillRoundedRect, indicator,
                    widget.checked ? theme.control_accent : (widget.hovered ? theme.control_hovered : theme.control_background),
                    {}, widget.stable_id, TextAlignment::Left, {}, 18, radius});
                if (outline_width > 0) {
                    DrawCommand border;
                    border.kind = DrawKind::StrokeRoundedRect;
                    border.rect = indicator;
                    border.color = widget.checked && !widget.style.outline_color ? theme.control_accent : control_outline;
                    border.widget_id = widget.stable_id;
                    border.corner_radius = radius;
                    border.thickness = outline_width;
                    draw_commands.push_back(std::move(border));
                }
                if (widget.checked) {
                    // Two connected strokes form a check without depending on
                    // a font's symbol coverage or adding a renderer primitive.
                    for (int i = 0; i < 12; ++i) {
                        const float t = static_cast<float>(i) / 11;
                        const float x = t < .35f ? 4 + t / .35f * 3 : 7 + (t - .35f) / .65f * 6;
                        const float y = t < .35f ? 8 + t / .35f * 3 : 11 - (t - .35f) / .65f * 6;
                        DrawCommand check;
                        check.kind = DrawKind::FillRect;
                        check.rect = {indicator.x + x - 1, indicator.y + y - 1, 2.5f, 2.5f};
                        check.color = theme.on_accent;
                        check.widget_id = widget.stable_id;
                        draw_commands.push_back(std::move(check));
                    }
                }
            }
            draw_commands.push_back({DrawKind::ClipPush, widget.rect, {}, {}, widget.stable_id});
            draw_commands.push_back({DrawKind::Text,
                {widget.rect.x + 30, widget.rect.y, std::max(0.0f, widget.rect.width - 30), widget.rect.height},
                foreground(widget), widget.text, widget.stable_id, widget.style.text_alignment, {}, widget.style.font_size});
            draw_commands.back().text_inset = 0;
            draw_commands.push_back({DrawKind::ClipPop, {}, {}, {}, widget.stable_id});
        } else if (widget.type == WidgetType::Slider || widget.type == WidgetType::ProgressBar) {
            emit_surface(widget, widget.rect, widget.style.background, false);
            const float ratio = widget.maximum > widget.minimum
                ? std::clamp((widget.value - widget.minimum) / (widget.maximum - widget.minimum), 0.0f, 1.0f) : 0.0f;
            const float track_height = widget.type == WidgetType::Slider ? 4.0f : 8.0f;
            const Rect track{widget.rect.x + 2, widget.rect.y + (widget.rect.height - track_height) * 0.5f,
                             std::max(0.0f, widget.rect.width - 4), track_height};
            DrawCommand track_command;
            track_command.kind = DrawKind::FillRoundedRect;
            track_command.rect = track;
            track_command.color = theme.control_background;
            track_command.widget_id = widget.stable_id;
            track_command.corner_radius = std::min(track_height * 0.5f, requested_corner_radius);
            draw_commands.push_back(track_command);
            if (widget.type == WidgetType::ProgressBar && widget.progress_fill_style == ProgressFillStyle::Dotted) {
                constexpr int dot_count = 16;
                const float dot_size = std::min(track.height, std::max(2.0f, track.height * .82f));
                const int filled_dots = static_cast<int>(std::ceil(ratio * dot_count));
                for (int dot = 0; dot < dot_count; ++dot) {
                    const float x = track.x + (dot_count == 1 ? track.width * .5f :
                        (track.width - dot_size) * static_cast<float>(dot) / (dot_count - 1));
                    draw_commands.push_back({DrawKind::FillRoundedRect,
                        {x, track.y + (track.height - dot_size) * .5f, dot_size, dot_size},
                        dot < filled_dots ? widget.style.foreground.value_or(theme.control_accent) : theme.control_background,
                        {}, widget.stable_id, TextAlignment::Left, {}, 16, dot_size * .5f});
                }
            } else {
                track_command.rect.width = widget.type == WidgetType::Slider ?
                    std::min(track.width, 7 + std::max(0.0f, track.width - 14) * ratio) : track.width * ratio;
                track_command.color = widget.style.foreground.value_or(theme.control_accent);
                draw_commands.push_back(track_command);
            }
            track_command.kind = DrawKind::StrokeRoundedRect;
            track_command.rect = track;
            track_command.color = control_outline;
            track_command.thickness = outline_width;
            if (outline_width > 0) draw_commands.push_back(track_command);
            if (widget.type == WidgetType::Slider) {
                const float knob = 14;
                DrawCommand knob_command;
                knob_command.kind = DrawKind::FillRoundedRect;
                knob_command.rect = {track.x + std::max(0.0f, (track.width - knob) * ratio),
                    widget.rect.y + (widget.rect.height - knob) * 0.5f, knob, knob};
                knob_command.color = widget.pressed || widget.hovered ? theme.text : theme.control_accent;
                knob_command.widget_id = widget.stable_id;
                knob_command.corner_radius = std::min(knob * 0.5f, requested_corner_radius);
                draw_commands.push_back(std::move(knob_command));
            }
        } else if (widget.type == WidgetType::RadialProgressBar) {
            emit_surface(widget, widget.rect, widget.style.background, false);
            const float ratio = std::clamp((widget.value - widget.minimum) /
                (widget.maximum - widget.minimum), 0.0f, 1.0f);
            constexpr int segments = 64;
            const int filled = static_cast<int>(std::ceil(ratio * segments));
            const float radius = std::max(0.0f, std::min(widget.rect.width, widget.rect.height) * .5f - 6.0f);
            const float thickness = std::clamp(radius * .16f, 3.0f, 12.0f);
            const float cx = widget.rect.x + widget.rect.width * .5f;
            const float cy = widget.rect.y + widget.rect.height * .5f;
            if (widget.progress_fill_style == ProgressFillStyle::Dotted) {
                const float dot_size = std::max(2.0f, thickness * .72f);
                for (int i = 0; i < segments; ++i) {
                    const float angle = -1.57079632679f + 6.28318530718f * i / segments;
                    const Rect dot{cx + std::cos(angle) * radius - dot_size * .5f,
                        cy + std::sin(angle) * radius - dot_size * .5f, dot_size, dot_size};
                    draw_commands.push_back({DrawKind::FillCircle, dot,
                        i < filled ? widget.style.foreground.value_or(theme.control_accent) : theme.control_background, {}, widget.stable_id});
                }
            } else {
                const float segment_length = 6.28318530718f * radius / segments * 1.18f;
                for (int i = 0; i < segments; ++i) {
                    const float angle = -1.57079632679f + 6.28318530718f * (i + .5f) / segments;
                    DrawCommand segment{DrawKind::FillRoundedRect,
                        {cx + std::cos(angle) * radius - segment_length * .5f,
                         cy + std::sin(angle) * radius - thickness * .5f,
                         segment_length, thickness}, i < filled ? widget.style.foreground.value_or(theme.control_accent) : theme.control_background, {}, widget.stable_id,
                        TextAlignment::Left, {}, 16, thickness * .5f};
                    segment.rotation_degrees = angle * 57.2957795131f + 90.0f;
                    segment.transform_pivot_x = cx;
                    segment.transform_pivot_y = cy;
                    draw_commands.push_back(std::move(segment));
                }
            }
            draw_commands.push_back({DrawKind::Text, widget.rect, foreground(widget),
                std::to_string(static_cast<int>(std::lround(ratio * 100))) + "%", widget.stable_id,
                TextAlignment::Center, {}, widget.style.font_size});
        } else if (widget.type == WidgetType::SpinBox) {
            emit_surface(widget, widget.rect, control_background(widget), true);
            const std::string value_text = spin_box_display_text(widget.value);
            draw_commands.push_back({DrawKind::ClipPush, widget.rect, {}, {}, widget.stable_id});
            draw_commands.push_back({DrawKind::Text,
                {widget.rect.x + widget.style.padding.left, widget.rect.y + widget.style.padding.top,
                    std::max(0.0f, widget.rect.width - widget.style.padding.horizontal() - 28.0f),
                    std::max(0.0f, widget.rect.height - widget.style.padding.vertical())},
                foreground(widget), value_text, widget.stable_id, TextAlignment::Left, {}, widget.style.font_size});
            draw_commands.push_back({DrawKind::ClipPop, {}, {}, {}, widget.stable_id});
            const float buttons_x = widget.rect.x + widget.rect.width - 25;
            DrawCommand separator{DrawKind::FillRect,
                {buttons_x, widget.rect.y + 4, 1, std::max(0.0f, widget.rect.height - 8)}, control_outline, {}, widget.stable_id};
            draw_commands.push_back(std::move(separator));
            for (int step = 0; step < 2; ++step) {
                const float cy = widget.rect.y + (step == 0 ? widget.rect.height * .3f : widget.rect.height * .7f);
                for (int line = 0; line < 4; ++line) {
                    const float x = buttons_x + 8 + line * 2;
                    const float y = cy + (step == 0 ? line : -line);
                    draw_commands.push_back({DrawKind::FillRect, {x, y, 2, 1.5f}, foreground(widget), {}, widget.stable_id});
                }
            }
        } else if (widget.type == WidgetType::Separator) {
            if (widget.rect.width >= widget.rect.height)
                draw_commands.push_back({DrawKind::FillRect,
                    {widget.rect.x, widget.rect.y + widget.rect.height * .5f,
                        widget.rect.width, std::max(1.0f, widget.rect.height)},
                    widget.style.foreground.value_or(theme.control_border), {}, widget.stable_id});
            else draw_commands.push_back({DrawKind::FillRect,
                {widget.rect.x + widget.rect.width * .5f, widget.rect.y,
                    std::max(1.0f, widget.rect.width), widget.rect.height},
                widget.style.foreground.value_or(theme.control_border), {}, widget.stable_id});
        } else if (widget.type == WidgetType::Throbber || widget.type == WidgetType::CircularThrobber) {
            emit_surface(widget, widget.rect, widget.style.background, false);
            const int pieces = static_cast<int>(std::clamp(widget.throbber_dot_count, 1u, 64u));
            const float radius = std::max(2.0f, std::min(widget.rect.width, widget.rect.height) * .36f);
            const float cx = widget.rect.x + widget.rect.width * .5f;
            const float cy = widget.rect.y + widget.rect.height * .5f;
            const int active = static_cast<int>(widget.animation_phase * pieces) % pieces;
            const Color dot_color = widget.style.foreground.value_or(theme.control_accent);
            for (int i = 0; i < pieces; ++i) {
                const float strength = 1.0f - static_cast<float>((i - active + pieces) % pieces) / pieces * .78f;
                const float size = std::min(widget.throbber_dot_size,
                    std::max(1.0f, std::min(widget.rect.width, widget.rect.height)));
                float dot_x = 0, dot_y = 0;
                if (widget.type == WidgetType::Throbber) {
                    const float usable = std::max(0.0f, widget.rect.width - size);
                    dot_x = widget.rect.x + size * .5f + (pieces == 1 ? usable * .5f : usable * i / (pieces - 1));
                    dot_y = cy;
                } else {
                    const float angle = -1.57079632679f + 6.28318530718f * i / pieces;
                    dot_x = cx + std::cos(angle) * radius;
                    dot_y = cy + std::sin(angle) * radius;
                }
                DrawCommand dot;
                dot.kind = widget.image_source.empty() ?
                    (widget.type == WidgetType::CircularThrobber ? DrawKind::FillRoundedRect : DrawKind::FillCircle) : DrawKind::Image;
                dot.rect = {dot_x - size * .5f, dot_y - size * .5f, size, size};
                dot.color = {dot_color.r, dot_color.g, dot_color.b,
                    static_cast<std::uint8_t>(std::lround(80 + strength * 175))};
                dot.widget_id = widget.stable_id;
                dot.corner_radius = size * .5f;
                if (dot.kind == DrawKind::Image) dot.resource_id = widget.image_source;
                draw_commands.push_back(std::move(dot));
            }
        } else if (widget.type == WidgetType::EditableText) {
            emit_surface(widget, widget.rect, control_background(widget), true);
            const Rect label_rect{widget.rect.x + widget.style.padding.left,
                widget.rect.y + widget.style.padding.top,
                std::max(0.0f, widget.rect.width - widget.style.padding.horizontal()),
                std::max(0.0f, widget.rect.height - widget.style.padding.vertical())};
            const float line_height = std::max(20.0f, widget.style.font_size + 2.0f);
            const auto lines = text_lines(widget.text, std::max(0.0f, label_rect.width - 24.0f),
                                          widget.style.font_size, widget.multiline, text_measure);
            const std::size_t selection_begin = std::min(widget.selection_anchor, widget.cursor);
            const std::size_t selection_end = std::max(widget.selection_anchor, widget.cursor);
            bool cursor_emitted = false;
            draw_commands.push_back({DrawKind::ClipPush, widget.rect, {}, {}, widget.stable_id});
            for (std::size_t i = 0; i < lines.size(); ++i) {
                const TextLine line = lines[i];
                DrawCommand text_command{DrawKind::Text,
                    {label_rect.x, label_rect.y + (widget.multiline ? line_height * static_cast<float>(i) : 0),
                        label_rect.width, widget.multiline ? line_height : label_rect.height},
                    foreground(widget), widget.text.substr(line.begin, line.end - line.begin), widget.stable_id,
                    TextAlignment::Left, {}, widget.style.font_size};
                if (selection_begin < line.end && selection_end > line.begin) {
                    text_command.selection_start = std::max(selection_begin, line.begin) - line.begin;
                    text_command.selection_end = std::min(selection_end, line.end) - line.begin;
                }
                if (widget.focused && !cursor_emitted && widget.cursor >= line.begin && widget.cursor <= line.end) {
                    text_command.text_cursor = widget.cursor - line.begin;
                    text_command.selection_color = theme.control_accent;
                    text_command.selection_color.a = 150;
                    cursor_emitted = true;
                }
                draw_commands.push_back(std::move(text_command));
            }
            draw_commands.push_back({DrawKind::ClipPop, {}, {}, {}, widget.stable_id});
        } else if (widget.type == WidgetType::DropDown || widget.type == WidgetType::ComboBox) {
            emit_surface(widget, widget.rect, control_background(widget), true);
            const std::string display = choice_display_text(widget);
            Rect label_rect = widget.rect;
            if (widget.type == WidgetType::DropDown || widget.type == WidgetType::ComboBox)
                label_rect.width = std::max(0.0f, label_rect.width - 22.0f);
            const bool choice_control = widget.type == WidgetType::DropDown || widget.type == WidgetType::ComboBox;
            if (choice_control)
                draw_commands.push_back({DrawKind::ClipPush, label_rect, {}, {}, widget.stable_id});
            draw_commands.push_back({DrawKind::Text, label_rect, foreground(widget), display,
                                     widget.stable_id, widget.style.text_alignment, {}, widget.style.font_size});
            if (choice_control) {
                draw_commands.push_back({DrawKind::ClipPop, {}, {}, {}, widget.stable_id});
                const float center_x = widget.rect.x + widget.rect.width - 12.0f;
                const float center_y = widget.rect.y + widget.rect.height * 0.5f;
                for (int step = 0; step < 3; ++step) {
                    DrawCommand caret;
                    caret.kind = DrawKind::FillRect;
                    caret.rect = {center_x - 3.0f + step, center_y - 1.0f + step, 7.0f - step * 2.0f, 1.5f};
                    caret.color = foreground(widget);
                    caret.widget_id = widget.stable_id;
                    draw_commands.push_back(std::move(caret));
                }
            }
        } else if (widget.type == WidgetType::Image) {
            emit_surface(widget, widget.rect, widget.style.background, false, true);
            draw_commands.push_back({DrawKind::Image, widget.rect, Color{255, 255, 255, 255}, {},
                                     widget.stable_id, TextAlignment::Left, widget.image_source});
            const bool explicit_outline = widget.style.outline_color.has_value() || widget.style.outline_thickness >= 0;
            if (outline_width > 0 && (widget.style.background.has_value() || explicit_outline)) {
                DrawCommand border;
                border.kind = DrawKind::StrokeRoundedRect;
                border.rect = widget.rect;
                border.color = widget.style.outline_color.value_or(theme.outline);
                border.widget_id = widget.stable_id;
                border.corner_radius = requested_corner_radius;
                border.thickness = outline_width;
                draw_commands.push_back(std::move(border));
            }
        }

        const bool focusable = widget.type == WidgetType::Button || widget.type == WidgetType::CheckBox ||
            widget.type == WidgetType::RadioButton || widget.type == WidgetType::Slider ||
            widget.type == WidgetType::EditableText || widget.type == WidgetType::DropDown ||
            widget.type == WidgetType::ComboBox || widget.type == WidgetType::SpinBox ||
            widget.type == WidgetType::ExpandableArea;
        if (widget.focused && keyboard_navigation && focusable && outline_width > 0) {
            DrawCommand focus_ring;
            focus_ring.kind = DrawKind::StrokeRoundedRect;
            focus_ring.rect = widget.rect;
            if (widget.type == WidgetType::CheckBox || widget.type == WidgetType::RadioButton)
                focus_ring.rect = {widget.rect.x, widget.rect.y + (widget.rect.height - 22) * .5f, 22, 22};
            focus_ring.color = theme.control_accent;
            focus_ring.widget_id = widget.stable_id;
            focus_ring.corner_radius = requested_corner_radius;
            if (widget.type == WidgetType::RadioButton && requested_corner_radius > 0) focus_ring.corner_radius = 11;
            focus_ring.thickness = std::max(2.0f, outline_width + 1.0f);
            draw_commands.push_back(std::move(focus_ring));
        }
    }

    void damage(Rect area) {
        area = intersect(area, {0, 0, viewport_width, viewport_height});
        if (area.width <= 0 || area.height <= 0) return;
        // Keep regions disjoint: translucent pixels must never be repainted twice.
        for (std::size_t i = 0; i < dirty_regions.size();) {
            const Rect& other = dirty_regions[i];
            if (area.x <= other.x + other.width && other.x <= area.x + area.width &&
                area.y <= other.y + other.height && other.y <= area.y + area.height) {
                const float right = std::max(area.x + area.width, other.x + other.width);
                const float bottom = std::max(area.y + area.height, other.y + other.height);
                area.x = std::min(area.x, other.x); area.y = std::min(area.y, other.y);
                area.width = right - area.x; area.height = bottom - area.y;
                dirty_regions.erase(dirty_regions.begin() + static_cast<std::ptrdiff_t>(i));
                i = 0;
            } else ++i;
        }
        dirty_regions.push_back(area);
        if (dirty_regions.size() > 32) {
            dirty_regions = {{0, 0, viewport_width, viewport_height}};
        }
    }

    Rect paint_bounds(const Widget& widget, std::optional<Rect> clip, AffineTransform transform) const {
        if (widget.paint_commands.empty()) return {};
        Rect bounds = transformed_bounds(widget.rect, transform);
        if (widget.style.shadow_color && widget.style.shadow_color->a) {
            const float blur = widget.style.shadow_blur;
            const float left = std::min(bounds.x, bounds.x + widget.style.shadow_offset_x - blur);
            const float top = std::min(bounds.y, bounds.y + widget.style.shadow_offset_y - blur);
            const float right = std::max(bounds.x + bounds.width,
                bounds.x + bounds.width + widget.style.shadow_offset_x + blur);
            const float bottom = std::max(bounds.y + bounds.height,
                bounds.y + bounds.height + widget.style.shadow_offset_y + blur);
            bounds = {left, top, right - left, bottom - top};
        }
        if (clip) bounds = intersect(bounds, *clip);
        if (bounds.width <= 0 || bounds.height <= 0) return {};
        // Expand to cover physical pixel rounding at fractional DPI scales.
        return {std::floor(bounds.x * scale) - 1, std::floor(bounds.y * scale) - 1,
            std::ceil((bounds.x + bounds.width) * scale) - std::floor(bounds.x * scale) + 2,
            std::ceil((bounds.y + bounds.height) * scale) - std::floor(bounds.y * scale) + 2};
    }

    void emit(std::uint32_t index, std::optional<Rect> clip = std::nullopt,
              AffineTransform parent_transform = {}, float parent_opacity = 1) {
        Widget& widget = widgets[index];
        if (!widget.alive || !effectively_visible(index)) return;
        const AffineTransform transform = compose(parent_transform, local_transform(widget.rect, widget.render_transform));
        const float opacity = parent_opacity * widget.style.opacity;
        const float local_pivot_x = widget.rect.x + widget.rect.width * widget.render_transform.pivot_x;
        const float local_pivot_y = widget.rect.y + widget.rect.height * widget.render_transform.pivot_y;
        const float pivot_x = transform.m00 * local_pivot_x + transform.m01 * local_pivot_y + transform.tx;
        const float pivot_y = transform.m10 * local_pivot_x + transform.m11 * local_pivot_y + transform.ty;
        const float rotation = std::atan2(transform.m10, transform.m00) * 57.29577951308232f;
        WidgetPaintState state = static_cast<const WidgetPaintState&>(widget);
        state.enabled = effectively_enabled(index);
        const bool keyboard_focus = widget.focused && keyboard_navigation;
        if (!widget.paint_state || *widget.paint_state != state || widget.paint_epoch != paint_epoch ||
            widget.paint_keyboard_focus != keyboard_focus || widget.paint_has_children != !widget.children.empty()) {
            // emit_self writes into the widget's reusable buffer. Keep the
            // assembled command stream intact while rebuilding just this widget.
            draw_commands.swap(widget.paint_commands);
            draw_commands.clear();
            emit_self(index);
            draw_commands.swap(widget.paint_commands);
            widget.paint_state = state;
            widget.paint_epoch = paint_epoch;
            widget.paint_keyboard_focus = keyboard_focus;
            widget.paint_has_children = !widget.children.empty();
            ++widget.paint_revision;
            ++widget_paint_rebuilds;
        } else ++widget_paint_cache_hits;
        const Rect bounds = paint_bounds(widget, clip, transform);
        const std::size_t order = paint_order++;
        if (widget.previous_paint_revision != widget.paint_revision ||
            widget.previous_paint_bounds != bounds || widget.previous_paint_order != order) {
            damage(widget.previous_paint_bounds);
            damage(bounds);
        }
        widget.previous_paint_bounds = bounds;
        widget.previous_paint_revision = widget.paint_revision;
        widget.previous_paint_order = order;
        widget.paint_seen = draw_builds + 1;
        const std::size_t first_command = draw_commands.size();
        draw_commands.insert(draw_commands.end(), widget.paint_commands.begin(), widget.paint_commands.end());
        for (std::size_t i = first_command; i < draw_commands.size(); ++i) {
            draw_commands[i].transform = transform;
            draw_commands[i].rotation_degrees = rotation;
            draw_commands[i].transform_pivot_x = pivot_x;
            draw_commands[i].transform_pivot_y = pivot_y;
            draw_commands[i].color.a = static_cast<std::uint8_t>(alpha_multiply(draw_commands[i].color.a, opacity));
            draw_commands[i].selection_color.a = static_cast<std::uint8_t>(
                alpha_multiply(draw_commands[i].selection_color.a, opacity));
        }
        const bool clips = widget.style.clip_children || widget.type == WidgetType::Root || widget.layout == Layout::ScrollBox;
        if (clips) {
            DrawCommand clip_command{DrawKind::ClipPush, widget.rect, {}, {}, widget.stable_id};
            clip_command.transform = transform;
            clip_command.rotation_degrees = rotation;
            clip_command.transform_pivot_x = pivot_x;
            clip_command.transform_pivot_y = pivot_y;
            draw_commands.push_back(std::move(clip_command));
            clip = clip ? intersect(*clip, widget.rect) : widget.rect;
        }
        for (std::uint32_t child : widget.children) emit(child, clip, transform, opacity);
        if (clips) {
            DrawCommand clip_command{DrawKind::ClipPop, {}, {}, {}, widget.stable_id};
            clip_command.transform = transform;
            clip_command.rotation_degrees = rotation;
            clip_command.transform_pivot_x = pivot_x;
            clip_command.transform_pivot_y = pivot_y;
            draw_commands.push_back(std::move(clip_command));
        }
    }

    void destroy_index(std::uint32_t index) {
        Widget& widget = widgets[index];
        if (open_choice == index) {
            open_choice = no_index;
            hovered_choice = no_index;
            choice_rows.clear();
        }
        const auto children = widget.children;
        for (std::uint32_t child : children) destroy_index(child);
        if (widget.parent != no_index) {
            auto& siblings = widgets[widget.parent].children;
            siblings.erase(std::remove(siblings.begin(), siblings.end(), index), siblings.end());
        }
        if (root == index) root = no_index;
        if (hovered == index) hovered = no_index;
        if (pressed == index) pressed = no_index;
        if (focused == index) focused = no_index;
        widget.alive = false;
        widget.children.clear();
        widget.on_click = {};
        ++widget.generation;
        if (widget.generation == 0) ++widget.generation;
        free_slots.push_back(index);
    }
};


} // namespace veyra
