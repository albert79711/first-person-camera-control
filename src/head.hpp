#pragma once

#include <first_person/math.hpp>

#include <cstdint>
#include <optional>
#include <string_view>

namespace fp::head {

struct Pose {
    Vec3 pos;
    Vec3 forward;
};

struct CameraAxes {
    std::optional<Vec3> heading;
    float down = 0.0f; // radians, positive down
};

[[nodiscard]] std::optional<std::uintptr_t> player(std::uintptr_t base) noexcept;
[[nodiscard]] std::optional<Pose> pose(std::uintptr_t base) noexcept;
[[nodiscard]] std::optional<Vec3> camera_position(std::uintptr_t player_ptr) noexcept;
[[nodiscard]] std::optional<float> camera_fov(std::uintptr_t player_ptr) noexcept;
[[nodiscard]] std::optional<CameraAxes> camera_axes(std::uintptr_t base,
                                                    std::uintptr_t player_ptr) noexcept;

// Writes the compact read-only probe lines to VISE's log.
void log_probe(std::uintptr_t base, std::string_view why, std::uintptr_t final_frame,
               std::string_view look_context, std::optional<Vec3> override_pos) noexcept;

} // namespace fp::head
