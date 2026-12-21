#pragma once

#include "fov.hpp"
#include "look.hpp"
#include "settings.hpp"

#include <first_person/math.hpp>

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>

namespace fp {

// The final rendered camera frame's position, look range and FOV. The title copies its camera
// view into the final frame every tick; this module rewrites that copy after the copy routine
// returns, never an intermediate working frame.
class Frame {
public:
    void configure(std::uintptr_t base) noexcept;

    [[nodiscard]] std::uintptr_t final_frame() const noexcept { return final_frame_; }

    void publish(std::optional<Vec3> pos) noexcept;
    [[nodiscard]] std::optional<Vec3> target() const noexcept;

    // Called by the frame-copy detour after the title's own copy has finished. `before_rows` is
    // the destination frame's 0x30-row block before the copy, used to know whether the title's
    // invalid-source branch skipped writing fresh rows.
    void apply_after_copy(std::uintptr_t dst, const std::array<std::uint8_t, 0x30>& before_rows,
                          Fov& fov, const Look& look, const Settings& settings) noexcept;

private:
    std::uintptr_t final_frame_ = 0u;
    std::atomic<bool> active_{false};
    std::atomic<float> pos_x_{0.0f};
    std::atomic<float> pos_y_{0.0f};
    std::atomic<float> pos_z_{0.0f};
};

} // namespace fp
