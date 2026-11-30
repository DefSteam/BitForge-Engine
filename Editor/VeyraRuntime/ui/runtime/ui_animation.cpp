#include "internal.hpp"

namespace veyra {

Result<void> UIContext::set_animation_clips(std::vector<AnimationClip> clips) {
    if (clips.size() > 1024) return UIError::InvalidGeometry;
    std::unordered_map<std::string, bool> names;
    for (const auto& clip : clips) {
        if (clip.name.empty() || clip.name.size() > 256 || !std::isfinite(clip.duration_seconds) ||
            clip.duration_seconds <= 0 || clip.duration_seconds > 1'000'000 ||
            !names.emplace(clip.name, true).second || clip.tracks.size() > 100'000)
            return UIError::InvalidGeometry;
        std::unordered_map<std::string, bool> track_keys;
        for (const auto& track : clip.tracks) {
            const std::string key_name = track.widget_id + "\n" + std::to_string(static_cast<unsigned>(track.property));
            if (track.widget_id.empty() || track.keyframes.empty() ||
                static_cast<std::uint8_t>(track.property) > static_cast<std::uint8_t>(AnimationProperty::SlotPadding) ||
                !track_keys.emplace(key_name, true).second) return UIError::InvalidGeometry;
            const bool target_exists = std::any_of(impl_->widgets.begin(), impl_->widgets.end(), [&](const Widget& widget) {
                return widget.alive && widget.stable_id == track.widget_id;
            });
            if (!target_exists) return UIError::InvalidHandle;
            double previous = -1;
            for (const auto& key : track.keyframes) {
                if (!std::isfinite(key.time_seconds) || key.time_seconds < 0 || key.time_seconds > clip.duration_seconds ||
                    key.time_seconds <= previous ||
                    static_cast<std::uint8_t>(key.interpolation) > static_cast<std::uint8_t>(KeyframeInterpolation::Bezier) ||
                    !std::isfinite(key.out_handle_time) || !std::isfinite(key.out_handle_value) ||
                    !std::isfinite(key.in_handle_time) || !std::isfinite(key.in_handle_value) ||
                    key.text.size() > 1'048'576) return UIError::InvalidGeometry;
                for (float value : key.value)
                    if (!std::isfinite(value) || std::abs(value) > 1'000'000) return UIError::InvalidGeometry;
                if (track.property == AnimationProperty::Opacity && (key.value[0] < 0 || key.value[0] > 1))
                    return UIError::InvalidGeometry;
                if ((track.property == AnimationProperty::Padding || track.property == AnimationProperty::SlotPadding) &&
                    std::any_of(key.value.begin(), key.value.end(), [](float value) { return value < 0; }))
                    return UIError::InvalidGeometry;
                if (track.property == AnimationProperty::Size && (key.value[0] < 0 || key.value[1] < 0))
                    return UIError::InvalidGeometry;
                if ((track.property == AnimationProperty::BackgroundColor || track.property == AnimationProperty::TextColor ||
                     track.property == AnimationProperty::OutlineColor || track.property == AnimationProperty::ShadowColor) &&
                    std::any_of(key.value.begin(), key.value.end(), [](float value) { return value < 0 || value > 255; }))
                    return UIError::InvalidGeometry;
                if (track.property == AnimationProperty::Text && key.interpolation != KeyframeInterpolation::Step)
                    return UIError::InvalidGeometry;
                if (track.property == AnimationProperty::Scale &&
                    (std::abs(key.value[0]) > 1000 || std::abs(key.value[1]) > 1000)) return UIError::InvalidGeometry;
                if (track.property == AnimationProperty::Pivot &&
                    (key.value[0] < 0 || key.value[0] > 1 || key.value[1] < 0 || key.value[1] > 1))
                    return UIError::InvalidGeometry;
                previous = key.time_seconds;
            }
        }
    }
    impl_->animation_clips = std::move(clips);
    impl_->playing_animations.clear();
    impl_->animation_playheads.clear();
    impl_->animation_reset_pending = true;
    impl_->layout_dirty = impl_->paint_dirty = true;
    return {};
}

std::vector<AnimationClip> UIContext::animation_clips() const { return impl_->animation_clips; }

Result<std::uint64_t> UIContext::play_animation(std::string_view clip_name,
    const AnimationPlaybackOptions& options) {
    if (!std::isfinite(options.speed) || options.speed <= 0 || options.speed > 1000)
        return UIError::InvalidGeometry;
    const auto clip = std::find_if(impl_->animation_clips.begin(), impl_->animation_clips.end(),
        [&](const AnimationClip& item) { return item.name == clip_name; });
    if (clip == impl_->animation_clips.end()) return UIError::InvalidHandle;
    const std::size_t index = static_cast<std::size_t>(clip - impl_->animation_clips.begin());
    double time = options.reverse ? clip->duration_seconds : 0.0;
    if (options.from_current_time) {
        if (const auto existing = impl_->animation_playheads.find(clip->name); existing != impl_->animation_playheads.end())
            time = existing->second;
    }
    Impl::PlayingAnimation playback;
    playback.id = impl_->next_animation_id++;
    if (playback.id == 0) playback.id = impl_->next_animation_id++;
    playback.clip = index;
    playback.time = std::clamp(time, 0.0, clip->duration_seconds);
    playback.speed = options.speed;
    playback.loop = options.loop;
    playback.reverse = options.reverse;
    impl_->animation_playheads[clip->name] = playback.time;
    impl_->playing_animations.push_back(playback);
    impl_->last_animation_update = std::chrono::steady_clock::now();
    impl_->paint_dirty = true;
    return playback.id;
}

Result<void> UIContext::pause_animation(std::uint64_t id) {
    const auto found = std::find_if(impl_->playing_animations.begin(), impl_->playing_animations.end(),
        [&](const auto& item) { return item.id == id && !item.stopped; });
    if (found == impl_->playing_animations.end()) return UIError::InvalidHandle;
    found->paused = true; found->playing = false; return {};
}

Result<void> UIContext::resume_animation(std::uint64_t id) {
    const auto found = std::find_if(impl_->playing_animations.begin(), impl_->playing_animations.end(),
        [&](const auto& item) { return item.id == id && !item.stopped; });
    if (found == impl_->playing_animations.end()) return UIError::InvalidHandle;
    found->paused = false; found->playing = true;
    impl_->last_animation_update = std::chrono::steady_clock::now();
    return {};
}

Result<void> UIContext::stop_animation(std::uint64_t id) {
    const auto found = std::find_if(impl_->playing_animations.begin(), impl_->playing_animations.end(),
        [&](const auto& item) { return item.id == id && !item.stopped; });
    if (found == impl_->playing_animations.end()) return UIError::InvalidHandle;
    found->playing = found->paused = false; found->stopped = true; found->time = 0;
    if (found->clip < impl_->animation_clips.size()) impl_->animation_playheads[impl_->animation_clips[found->clip].name] = 0;
    impl_->animation_reset_pending = impl_->layout_dirty = impl_->paint_dirty = true;
    return {};
}

Result<void> UIContext::set_animation_time(std::uint64_t id, double time) {
    const auto found = std::find_if(impl_->playing_animations.begin(), impl_->playing_animations.end(),
        [&](const auto& item) { return item.id == id && !item.stopped; });
    if (found == impl_->playing_animations.end() || found->clip >= impl_->animation_clips.size()) return UIError::InvalidHandle;
    if (!std::isfinite(time)) return UIError::InvalidGeometry;
    const auto& clip = impl_->animation_clips[found->clip];
    found->time = std::clamp(time, 0.0, clip.duration_seconds);
    impl_->animation_playheads[clip.name] = found->time;
    impl_->paint_dirty = true;
    return {};
}

Result<void> UIContext::set_animation_speed(std::uint64_t id, float speed) {
    const auto found = std::find_if(impl_->playing_animations.begin(), impl_->playing_animations.end(),
        [&](const auto& item) { return item.id == id && !item.stopped; });
    if (found == impl_->playing_animations.end()) return UIError::InvalidHandle;
    if (!std::isfinite(speed) || speed <= 0 || speed > 1000) return UIError::InvalidGeometry;
    found->speed = speed; return {};
}

Result<void> UIContext::set_animation_loop(std::uint64_t id, bool loop) {
    const auto found = std::find_if(impl_->playing_animations.begin(), impl_->playing_animations.end(),
        [&](const auto& item) { return item.id == id && !item.stopped; });
    if (found == impl_->playing_animations.end()) return UIError::InvalidHandle;
    found->loop = loop; return {};
}

Result<AnimationPlaybackInfo> UIContext::animation_playback(std::uint64_t id) const {
    const auto found = std::find_if(impl_->playing_animations.begin(), impl_->playing_animations.end(),
        [&](const auto& item) { return item.id == id; });
    if (found == impl_->playing_animations.end() || found->clip >= impl_->animation_clips.size()) return UIError::InvalidHandle;
    const auto& clip = impl_->animation_clips[found->clip];
    return AnimationPlaybackInfo{found->time, found->reverse ? found->time : clip.duration_seconds - found->time,
        found->speed, found->playing, found->paused, found->loop, found->reverse};
}

} // namespace veyra
