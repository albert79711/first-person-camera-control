#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace fp {

// Scales the final rendered frame's vertical FOV and guards against feedback from its own output.
class Fov {
public:
    static constexpr float kMinScale = 1.00f;
    static constexpr float kMaxScale = 2.00f;
    static constexpr float kStep = 0.05f;
    static constexpr float kRawCeiling = 75.0f;

    Fov() = default;

    void reset() noexcept;
    float set_scale(float value) noexcept;
    float add_scale(float delta) noexcept;
    [[nodiscard]] float scale() const noexcept;
    [[nodiscard]] float effective_scale(float view_delta) const noexcept;
    [[nodiscard]] float raw_fov() const noexcept;
    [[nodiscard]] bool installed() const noexcept;
    void set_installed(bool installed) noexcept;
    void set_active(bool active) noexcept;
    void tick(std::uint32_t now) noexcept;

    // Called by the frame-copy hook for every destination frame. Returns the angle to store.
    [[nodiscard]] float filter(float fov, std::uintptr_t dst, std::uintptr_t final_frame,
                               float effective_scale) noexcept;

private:
    static constexpr std::size_t kRecent = 64;
    static constexpr std::uint32_t kRecentAge = 128; // camera loop ticks, about 0.25 s at 2 ms
    static constexpr float kRecentSlack = 0.25f;

    std::atomic<float> scale_{1.0f};
    std::atomic<bool> active_{false};
    std::atomic<bool> installed_{false};
    std::atomic<std::uint32_t> tick_{0};
    std::atomic<float> raw_{0.0f};
    std::array<std::atomic<std::uint64_t>, kRecent> recent_{};
    std::atomic<std::uint32_t> recent_at_{0};
};

} // namespace fp
