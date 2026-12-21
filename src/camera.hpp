#pragma once

#include "follow.hpp"
#include "fov.hpp"
#include "frame.hpp"
#include "look.hpp"
#include "menu.hpp"
#include "settings.hpp"

#include <atomic>
#include <cstdint>

namespace fp {

// Owns the camera component state machine. Runs on a 2 ms worker thread, holds the title's
// requested-mode field, and publishes a snapshot for the menu.
class CameraLoop {
public:
    CameraLoop(Settings& settings, Fov& fov, Look& look, Follow& follow, Frame& frame) noexcept
        : settings_(settings), fov_(fov), look_(look), follow_(follow), frame_(frame)
    {
    }

    void run(std::uintptr_t base) noexcept;
    void request_stop() noexcept;
    void request_dump() noexcept;
    using ExtraTickFn = void (*)(void*);
    void set_extra_tick(ExtraTickFn fn, void* user) noexcept
    {
        extra_tick_ = fn;
        extra_user_ = user;
    }

    // Called from the camera update detour.
    void capture_component(void* object) noexcept;

    [[nodiscard]] CameraSnapshot snapshot() const noexcept;
    [[nodiscard]] std::atomic<bool>& first_person_state() noexcept { return first_person_; }
    [[nodiscard]] bool first_person_on() const noexcept
    {
        return first_person_.load(std::memory_order_acquire);
    }

private:
    enum class Phase : std::uint8_t { Off = 0, Requesting = 1, Held = 2, Releasing = 3 };

    [[nodiscard]] static const char* phase_name(Phase phase) noexcept;
    [[nodiscard]] static bool is_component(std::uintptr_t base, std::uintptr_t obj) noexcept;
    static void dump(std::uintptr_t base, std::uintptr_t obj, const char* why) noexcept;

    Settings& settings_;
    Fov& fov_;
    Look& look_;
    Follow& follow_;
    Frame& frame_;

    std::atomic<bool> stop_{false};
    std::atomic<bool> dump_now_{false};
    ExtraTickFn extra_tick_ = nullptr;
    void* extra_user_ = nullptr;
    std::atomic<bool> first_person_{false};
    std::atomic<std::uintptr_t> component_{0u};

    std::atomic<std::uintptr_t> snap_component_{0u};
    std::atomic<bool> snap_valid_{false};
    std::atomic<std::int32_t> snap_mode_{-1};
    std::atomic<std::int32_t> snap_prev_{-1};
    std::atomic<std::int32_t> snap_over_{-1};
    std::atomic<std::int32_t> snap_request_{-1};
    std::atomic<bool> snap_want_{false};
    std::atomic<std::uint8_t> snap_phase_{0u};
    std::atomic<float> snap_final_fov_{0.0f};
    std::atomic<float> snap_raw_fov_{0.0f};
};

} // namespace fp
