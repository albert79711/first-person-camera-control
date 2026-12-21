#pragma once

#include "fov.hpp"
#include "look.hpp"
#include "settings.hpp"

#include <vise.hpp>

#include <atomic>
#include <cstdint>
#include <optional>

namespace fp {

struct CameraSnapshot {
    std::uintptr_t component = 0;
    bool valid = false;
    std::int32_t mode = -1;
    std::int32_t prev = -1;
    std::int32_t over = -1;
    std::int32_t request = -1;
    bool want = false;
    std::uint8_t phase = 0;
    float final_fov = 0.0f;
    float raw_fov = 0.0f;
};

// Hold-key camera menu: pure state and rendering, shared between the VISE key callback, the camera
// worker and the VISE HUD draw callback.
class Menu {
public:
    using DumpCallback = void (*)(void*);

    [[nodiscard]] bool is_open() const noexcept;
    void open() noexcept;
    void close() noexcept;

    // Handles a navigation/action key while the menu is open.
    void process_key(std::uint32_t vk, bool down, bool repeat, Settings& settings, Fov& fov,
                     std::atomic<bool>& first_person, DumpCallback dump, void* dump_user) noexcept;

    // Draws the menu in the VISE HUD overlay when open.
    void draw(const vise_draw_api_v1* draw, const Settings& settings, const Fov& fov,
              const Look& look, const CameraSnapshot& snap, bool first_person_on) const noexcept;

private:
    enum class CameraRow : std::uint8_t {
        Mode,
        FootDown,
        FootUp,
        VehicleDown,
        VehicleUp,
        VehicleFov,
        FovDelta,
        ForwardDelta,
        UpDelta,
        Leniency,
        Swing,
        Reset,
    };

    static std::size_t camera_row_count(bool vehicle) noexcept;
    static CameraRow camera_row_at(bool vehicle, std::size_t index) noexcept;
    static const char* screen_mode_name(bool vehicle) noexcept;

    void change(std::int32_t direction, Settings& settings, Fov& fov,
                std::atomic<bool>& first_person, DumpCallback dump, void* dump_user) noexcept;
    void enter(Settings& settings, Fov& fov, std::atomic<bool>& first_person,
               DumpCallback dump, void* dump_user) noexcept;
    void change_camera(std::int32_t direction, Settings& settings, Fov& fov) noexcept;
    void enter_camera(Settings& settings, Fov& fov) noexcept;
    void switch_mode(std::int32_t delta) noexcept;
    [[nodiscard]] std::size_t row_count() const noexcept;
    [[nodiscard]] bool on_camera_page() const noexcept;
    [[nodiscard]] bool vehicle_page() const noexcept;

    std::atomic<bool> open_{false};
    std::atomic<std::uint32_t> row_{0};
    std::atomic<std::uint32_t> screen_{0}; // 0 main, 1 camera modes
    std::atomic<std::uint32_t> mode_{0};   // 0 on foot, 1 vehicle
};

} // namespace fp
