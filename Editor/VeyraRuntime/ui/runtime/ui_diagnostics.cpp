#include "internal.hpp"

#include <sstream>

namespace veyra {
namespace {
bool valid_rect(Rect r) {
    return std::isfinite(r.x) && std::isfinite(r.y) && std::isfinite(r.width) &&
        std::isfinite(r.height) && r.width >= 0 && r.height >= 0 &&
        std::isfinite(r.x + r.width) && std::isfinite(r.y + r.height);
}
bool outside(Rect r, Rect viewport) {
    return r.x < viewport.x || r.y < viewport.y || r.x + r.width > viewport.x + viewport.width ||
        r.y + r.height > viewport.y + viewport.height;
}
Rect transformed_rect(const DrawCommand& c) {
    const auto& t = c.transform;
    const auto x = [&](float px, float py) { return t.m00 * px + t.m01 * py + t.tx; };
    const auto y = [&](float px, float py) { return t.m10 * px + t.m11 * py + t.ty; };
    const float x0 = c.rect.x, y0 = c.rect.y, x1 = x0 + c.rect.width, y1 = y0 + c.rect.height;
    const float left = std::min({x(x0,y0), x(x1,y0), x(x0,y1), x(x1,y1)});
    const float right = std::max({x(x0,y0), x(x1,y0), x(x0,y1), x(x1,y1)});
    const float top = std::min({y(x0,y0), y(x1,y0), y(x0,y1), y(x1,y1)});
    const float bottom = std::max({y(x0,y0), y(x1,y0), y(x0,y1), y(x1,y1)});
    return {left, top, right-left, bottom-top};
}
bool valid_geometry(const DrawCommand& c) {
    const auto& m = c.transform;
    return valid_rect(c.rect) && std::isfinite(m.m00) && std::isfinite(m.m01) &&
        std::isfinite(m.m10) && std::isfinite(m.m11) && std::isfinite(m.tx) && std::isfinite(m.ty);
}
const char* draw_kind_name(DrawKind kind) {
    switch (kind) {
    case DrawKind::FillRect: return "FillRect";
    case DrawKind::FillCircle: return "FillCircle";
    case DrawKind::FillRoundedRect: return "FillRoundedRect";
    case DrawKind::StrokeRoundedRect: return "StrokeRoundedRect";
    case DrawKind::ShadowRoundedRect: return "ShadowRoundedRect";
    case DrawKind::Text: return "Text";
    case DrawKind::ClipPush: return "ClipPush";
    case DrawKind::ClipPop: return "ClipPop";
    case DrawKind::Image: return "Image";
    }
    return "Unknown";
}
template <typename ImplType>
AffineTransform widget_transform(const ImplType& impl, std::uint32_t index) {
    std::vector<std::uint32_t> chain;
    for (auto current = index; current != no_index; current = impl.widgets[current].parent)
        chain.push_back(current);
    AffineTransform result;
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        const auto& widget = impl.widgets[*it];
        result = compose(result, local_transform(widget.rect, widget.render_transform));
    }
    result.tx *= impl.scale; result.ty *= impl.scale;
    return result;
}
template <typename ImplType>
Rect widget_draw_bounds(const ImplType& impl, std::uint32_t index) {
    const auto& widget = impl.widgets[index];
    DrawCommand c;
    c.rect = {widget.rect.x * impl.scale, widget.rect.y * impl.scale,
        widget.rect.width * impl.scale, widget.rect.height * impl.scale};
    c.transform = widget_transform(impl, index);
    return transformed_rect(c);
}
}

InputEvent ViewportMapping::map_input(InputEvent event) const {
    if (event.kind == InputKind::PointerMove || event.kind == InputKind::PointerDown ||
        event.kind == InputKind::PointerUp || event.kind == InputKind::PointerWheel) {
        if (config.window_width <= 0 || config.window_height <= 0) return event;
        event.x = event.x * config.framebuffer_width / config.window_width - config.viewport.x;
        event.y = event.y * config.framebuffer_height / config.window_height - config.viewport.y;
    }
    return event;
}

Result<ViewportMapping> UIContext::sync_viewport(WidgetHandle root, const ViewportConfig& c) {
    auto checked = impl_->lookup(root);
    if (!checked) return checked.error();
    if (checked.value()->type != WidgetType::Root) return UIError::InvalidParent;
    if (!std::isfinite(c.window_width) || !std::isfinite(c.window_height) ||
        !std::isfinite(c.framebuffer_width) || !std::isfinite(c.framebuffer_height) ||
        c.window_width <= 0 || c.window_height <= 0 || c.framebuffer_width <= 0 || c.framebuffer_height <= 0 ||
        !std::isfinite(c.ui_scale) || c.ui_scale < .25f || c.ui_scale > 8 ||
        !valid_rect(c.viewport) || c.viewport.width <= 0 || c.viewport.height <= 0 ||
        outside(c.viewport, {0, 0, c.framebuffer_width, c.framebuffer_height})) return UIError::InvalidGeometry;
    (void)set_root_content_sizing(root, false, false);
    (void)set_scale_factor(c.ui_scale);
    (void)resize(root, c.viewport.width, c.viewport.height);
    return ViewportMapping{c};
}

FlushResult UIContext::flush() {
    const auto previous = impl_->draw_commands;
    update();
    return {impl_->draw_builds, previous != impl_->draw_commands};
}

std::vector<MutationError> UIContext::apply_batch(const std::vector<Mutation>& mutations) {
    std::vector<MutationError> errors;
    for (std::size_t i = 0; i < mutations.size(); ++i) {
        if (!mutations[i].apply) { errors.push_back({i, mutations[i].name, UIError::InvalidHandle}); continue; }
        const auto result = mutations[i].apply(*this);
        if (!result) errors.push_back({i, mutations[i].name, result.error()});
    }
    return errors;
}

bool FrameReport::clip_stack_valid() const {
    return std::none_of(issues.begin(), issues.end(), [](const FrameIssue& issue) {
        return issue.kind == FrameIssueKind::InvalidViewport || issue.kind == FrameIssueKind::InvalidClip ||
            issue.kind == FrameIssueKind::UnmatchedClipPop || issue.kind == FrameIssueKind::UnmatchedClipPush;
    });
}

FrameReport validate_frame(const std::vector<DrawCommand>& commands, Rect viewport,
    const std::vector<std::pair<std::string, Rect>>& widgets) {
    FrameReport report;
    report.viewport = report.active_clip = viewport;
    report.command_count = commands.size(); report.widget_count = widgets.size();
    if (!valid_rect(viewport)) {
        report.issues.push_back({FrameIssueKind::InvalidViewport, 0, {}, viewport});
        return report;
    }
    struct Entry { Rect clip; std::size_t index; std::string id; };
    std::vector<Entry> stack;
    report.command_clips.resize(commands.size());
    for (std::size_t i = 0; i < commands.size(); ++i) {
        const auto& c = commands[i];
        const auto kind_index = static_cast<std::size_t>(c.kind);
        if (kind_index < report.commands_by_kind.size()) ++report.commands_by_kind[kind_index];
        if (c.kind == DrawKind::ClipPop) {
            ++report.clip_pops;
            if (stack.empty()) report.issues.push_back({FrameIssueKind::UnmatchedClipPop, i, c.widget_id, {}});
            else { stack.pop_back(); report.active_clip = stack.empty() ? viewport : stack.back().clip; }
            report.command_clips[i] = report.active_clip;
            continue;
        }
        const bool geometry_valid = valid_geometry(c);
        const Rect r = geometry_valid ? transformed_rect(c) : c.rect;
        if (c.kind == DrawKind::ClipPush) {
            ++report.clip_pushes;
            if (!geometry_valid || !valid_rect(r)) report.issues.push_back({FrameIssueKind::InvalidClip, i, c.widget_id, r});
            else if (r.width == 0 || r.height == 0) report.issues.push_back({FrameIssueKind::EmptyClip, i, c.widget_id, r});
            else if (outside(r, viewport)) report.issues.push_back({FrameIssueKind::ClipOutsideViewport, i, c.widget_id, r});
            report.active_clip = geometry_valid && valid_rect(r) ? intersect(report.active_clip, r) : Rect{};
            stack.push_back({report.active_clip, i, c.widget_id});
        } else if (!geometry_valid || !valid_rect(r)) report.issues.push_back({FrameIssueKind::InvalidCommandBounds, i, c.widget_id, r});
        else if (outside(r, viewport)) report.issues.push_back({FrameIssueKind::CommandOutsideViewport, i, c.widget_id, r});
        report.command_clips[i] = report.active_clip;
    }
    for (const auto& entry : stack)
        report.issues.push_back({FrameIssueKind::UnmatchedClipPush, entry.index, entry.id, entry.clip});
    for (const auto& [id, rect] : widgets) {
        if (valid_rect(rect) && (rect.width == 0 || rect.height == 0))
            report.issues.push_back({FrameIssueKind::ZeroSizeWidget, commands.size(), id, rect});
        else if (!valid_rect(rect) || outside(rect, viewport))
            report.issues.push_back({FrameIssueKind::WidgetOutsideViewport, commands.size(), id, rect});
    }
    return report;
}

FrameReport UIContext::frame_report(Rect viewport) const {
    std::vector<std::pair<std::string, Rect>> bounds;
    for (std::uint32_t i = 0; i < impl_->widgets.size(); ++i) {
        const auto& widget = impl_->widgets[i];
        if (widget.alive && impl_->effectively_visible(i))
            bounds.emplace_back(widget.stable_id, widget_draw_bounds(*impl_, i));
    }
    auto report = validate_frame(impl_->draw_commands, viewport, bounds);
    report.update_count = impl_->update_count;
    report.draw_revision = impl_->draw_builds;
    return report;
}

std::vector<DrawCommand> UIContext::debug_overlay(Rect viewport) const {
    std::vector<DrawCommand> result;
    for (std::uint32_t i = 0; i < impl_->widgets.size(); ++i) {
        const Widget& w = impl_->widgets[i];
        if (!w.alive || !impl_->effectively_visible(i)) continue;
        const Rect r = widget_draw_bounds(*impl_, i);
        const bool problem = r.width <= 0 || r.height <= 0 || outside(r, viewport);
        DrawCommand outline; outline.kind = DrawKind::StrokeRoundedRect; outline.rect = r;
        if (outline.rect.width <= 0) outline.rect.width = 4;
        if (outline.rect.height <= 0) outline.rect.height = 4;
        outline.color = problem ? Color{255,80,75,230} : Color{70,190,255,190};
        outline.thickness = 1; outline.widget_id = w.stable_id;
        result.push_back(outline);
        DrawCommand label; label.kind = DrawKind::Text; label.rect = {r.x, r.y, 300, 16};
        label.color = outline.color; label.font_size = 11; label.text_inset = 0;
        label.widget_id = w.stable_id; label.text = w.stable_id.empty() ? "<unnamed>" : w.stable_id;
        label.text += " #" + std::to_string(w.previous_paint_order);
        result.push_back(std::move(label));
        if (w.parent != no_index) {
            const Widget& p = impl_->widgets[w.parent];
            if (p.layout == Layout::Canvas) {
                const auto transform = widget_transform(*impl_, w.parent);
                for (const auto [x, y] : {std::pair{w.slot.anchor_min_x, w.slot.anchor_min_y},
                                           std::pair{w.slot.anchor_max_x, w.slot.anchor_max_y}}) {
                    const float px = (p.rect.x + p.rect.width * x) * impl_->scale;
                    const float py = (p.rect.y + p.rect.height * y) * impl_->scale;
                    const float ax = transform.m00 * px + transform.m01 * py + transform.tx;
                    const float ay = transform.m10 * px + transform.m11 * py + transform.ty;
                    DrawCommand anchor; anchor.kind = DrawKind::FillRect; anchor.rect = {ax-2, ay-2, 5, 5};
                    anchor.color = {255, 205, 60, 220}; anchor.widget_id = w.stable_id;
                    result.push_back(std::move(anchor));
                }
            }
        }
        Rect clip = viewport;
        for (std::uint32_t parent = w.parent; parent != no_index; parent = impl_->widgets[parent].parent) {
            const Widget& p = impl_->widgets[parent];
            if (p.style.clip_children || p.type == WidgetType::Root || p.layout == Layout::ScrollBox)
                clip = intersect(clip, widget_draw_bounds(*impl_, parent));
        }
        DrawCommand clip_line; clip_line.kind = DrawKind::StrokeRoundedRect; clip_line.rect = clip;
        clip_line.color = {255,180,55,120}; clip_line.thickness = 1; clip_line.widget_id = w.stable_id;
        result.push_back(std::move(clip_line));
    }
    return result;
}

std::string UIContext::command_dump() const {
    std::ostringstream out;
    std::string current;
    for (std::size_t i = 0; i < impl_->draw_commands.size(); ++i) {
        const auto& c = impl_->draw_commands[i];
        if (i == 0 || c.widget_id != current) {
            current = c.widget_id;
            out << "widget " << (current.empty() ? "<unnamed>" : current) << ":\n";
        }
        out << "  " << i << " kind=" << draw_kind_name(c.kind) << " rect=" << c.rect.x << ','
            << c.rect.y << ',' << c.rect.width << ',' << c.rect.height << '\n';
    }
    return out.str();
}
} // namespace veyra
