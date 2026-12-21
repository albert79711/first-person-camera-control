#include "follow.hpp"

#include "frame.hpp"
#include "head.hpp"
#include "logging.hpp"

#include <cmath>

namespace fp {

void Follow::reset(Frame& frame) noexcept
{
    offset_.reset();
    frame.publish(std::nullopt);
}

void Follow::tick(std::uintptr_t base, float dt, const Settings& settings, const Look& look,
                  Frame& frame) noexcept
{
    if (!settings.head_follow()) {
        offset_.reset();
        frame.publish(std::nullopt);
        return;
    }
    const auto player_ptr = head::player(base);
    if (!player_ptr) {
        offset_.reset();
        frame.publish(std::nullopt);
        return;
    }
    const auto pose = head::pose(base);
    const auto camera = head::camera_position(*player_ptr);
    const auto axes = head::camera_axes(base, *player_ptr);
    if (!pose || !camera || !axes) {
        offset_.reset();
        frame.publish(std::nullopt);
        return;
    }

    const float pitch = axes->down;
    const float down = std::fmin(std::fmax(pitch, 0.0f), kHalfPi);
    const float view_down =
        std::fmin(std::fmax(Look::scaled_down(down, look.context(), settings), 0.0f), kHalfPi);
    const float down_degrees = view_down * 180.0f / kPi;
    const float down_factor = std::fmin(std::fmax((down_degrees - 20.0f) / 60.0f, 0.0f), 1.0f);

    const bool vehicle = look.context().value_or(false);
    const float forward_offset = settings.head_forward_for(vehicle);
    const float up_offset = settings.head_up_for(vehicle);

    Vec3 target = add(scale(pose->forward, forward_offset * down_factor),
                      Vec3{0.0f, 0.0f, up_offset * (1.0f - 0.5f * down_factor)});

    const Vec3 native_offset = sub(*camera, pose->pos);
    const Vec3 native = length(native_offset) <= 1.0f ? native_offset : target;
    const float visible_pitch = pitch >= 0.0f ? view_down : pitch;
    const float visible_degrees = visible_pitch * 180.0f / kPi;
    const float leniency = settings.head_leniency(vehicle) * horizon_weight(visible_degrees);
    target = lerp(target, native, leniency);

    const float swing = settings.head_swing(vehicle);
    if (swing > 0.0f && axes->heading)
        target = add(target, swing_offset(pose->forward, *axes->heading, swing));

    if (!offset_) {
        const Vec3 current = sub(*camera, pose->pos);
        const Vec3 start = length(current) <= 1.0f ? current : target;
        offset_ = start;
        logging::writef(
            VISE_LOG_INFO,
            "head follow: position active from %.3f m (down %.0f deg; fwd %.2f, up %.2f m; leniency %.0f%%, swing %.2f m)",
            static_cast<double>(length(start)), static_cast<double>(down_degrees),
            static_cast<double>(forward_offset), static_cast<double>(up_offset),
            static_cast<double>(leniency * 100.0f), static_cast<double>(swing));
    }

    const float alpha = std::fmin(std::fmax(1.0f - std::exp(-settings.head_rate() * dt), 0.0f),
                                  1.0f);
    const Vec3 offset = lerp(*offset_, target, alpha);
    offset_ = offset;
    frame.publish(add(pose->pos, offset));
}

} // namespace fp
