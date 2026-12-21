#pragma once

#include "settings.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <tuple>

namespace fp {

// Chooses the on-foot or vehicle look range from the ped's seat, falling back to raw FOV when the
// seat cannot be read, and publishes it to the final-frame hook.
class Look {
public:
    static constexpr std::uint32_t kStableTicks = 120;
    static constexpr std::uint32_t kPollTicks = 16;

    void tick(std::uintptr_t base, const Settings& settings) noexcept;
    void reset() noexcept;

    [[nodiscard]] std::optional<bool> context() const noexcept;
    [[nodiscard]] static std::tuple<float, float, float, float> limits(
        bool vehicle, const Settings& settings) noexcept;
    [[nodiscard]] static float scaled_down(float down, std::optional<bool> context,
                                           const Settings& settings) noexcept;

private:
    std::atomic<bool> active_{false};
    std::atomic<bool> vehicle_flag_{false};
    std::optional<bool> vehicle_;
    float pending_fov_ = 0.0f;
    std::uint32_t stable_ = 0u;
    std::optional<bool> seat_;
    std::uint32_t poll_ = 0u;
};

} // namespace fp
