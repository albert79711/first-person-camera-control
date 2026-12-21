// VISE plugin: the title's hidden first-person view with the camera/FOV menu.
//
// Lifecycle, logging, keyboard events, HUD drawing and function-entry hooks use VISE's public
// ABI 1.6+ surface. The two low-level sites are hooked at their function entries:
//   - the camera component's per-frame update (captures the component in rcx)
//   - the camera frame copy routine (rewrites the final rendered frame after the copy)
// This keeps the plugin a normal .asi, coexists with VISE Menu's own first-person controller,
// and needs no manual thread suspension or trampoline allocation.

#include <vise.hpp>

#include "camera.hpp"
#include "follow.hpp"
#include "fov.hpp"
#include "frame.hpp"
#include "game_offsets.hpp"
#include "head.hpp"
#include "input_guard.hpp"
#include "logging.hpp"
#include "look.hpp"
#include "memory.hpp"
#include "menu.hpp"
#include "platform.hpp"
#include "settings.hpp"

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

namespace {

constexpr const char* kPluginName = "first-person-camera-control";
constexpr const char* kPluginVersion = "0.8.0";

using ComponentUpdateFn = void* (*)(void*);
using FrameCopyFn = void (*)(void*, void*);

ComponentUpdateFn g_original_component_update = nullptr;
FrameCopyFn g_original_frame_copy = nullptr;

struct KeyEvent {
    std::uint32_t vk = 0;
    bool down = false;
    bool repeat = false;
};

struct App {
    fp::Settings settings;
    fp::Fov fov;
    fp::Look look;
    fp::Frame frame;
    fp::Follow follow;
    fp::CameraLoop camera{settings, fov, look, follow, frame};
    fp::Menu menu;

    vise::Host api{nullptr};
    const vise_host_api_v1* raw_host = nullptr;
    vise_handle_t hud_handle{};
    vise_handle_t key_handle{};
    vise_handle_t update_hook{};
    vise_handle_t frame_hook{};
    std::uintptr_t target_base = 0u;
    std::thread camera_thread;

    std::mutex key_mutex;
    std::array<KeyEvent, 256> key_queue{};
    std::uint64_t key_head = 0u;
    std::uint64_t key_tail = 0u;

    bool toggle_key_down = false;
    bool toggle_handled = false;
    std::chrono::steady_clock::time_point toggle_pressed_at{};
    bool input_guard_installed = false;

    void push_key(std::uint32_t vk, bool down, bool repeat) noexcept
    {
        std::lock_guard<std::mutex> lock(key_mutex);
        if (key_tail - key_head >= key_queue.size())
            return;
        key_queue[key_tail % key_queue.size()] = KeyEvent{vk, down, repeat};
        ++key_tail;
    }

    bool pop_key(KeyEvent& out) noexcept
    {
        std::lock_guard<std::mutex> lock(key_mutex);
        if (key_head == key_tail)
            return false;
        out = key_queue[key_head % key_queue.size()];
        ++key_head;
        return true;
    }

    static void dump_callback(void* user) noexcept
    {
        auto* app = static_cast<App*>(user);
        if (app != nullptr)
            app->camera.request_dump();
    }

    void process_key_event(const KeyEvent& event) noexcept
    {
        if (event.vk == settings.toggle_key()) {
            if (event.down) {
                if (!event.repeat && !toggle_key_down) {
                    toggle_key_down = true;
                    toggle_pressed_at = std::chrono::steady_clock::now();
                    toggle_handled = false;
                }
            } else if (toggle_key_down) {
                if (!toggle_handled) {
                    if (menu.is_open()) {
                        menu.close();
                        fp::logging::writef(VISE_LOG_INFO, "%s: the camera menu is closed",
                                            settings.key_name().c_str());
                    } else {
                        const bool on = !camera.first_person_on();
                        camera.first_person_state().store(on, std::memory_order_release);
                        fp::logging::writef(VISE_LOG_INFO, "%s: first-person view %s",
                                            settings.key_name().c_str(), on ? "ON" : "OFF");
                    }
                }
                toggle_key_down = false;
                toggle_handled = false;
            }
            return;
        }
        menu.process_key(event.vk, event.down, event.repeat, settings, fov,
                         camera.first_person_state(), &App::dump_callback, this);
    }

    // Runs on the camera worker every ~2 ms.
    void extra_tick() noexcept
    {
        if (api.is_menu_open()) {
            toggle_key_down = false;
            toggle_handled = false;
            return;
        }
        KeyEvent event{};
        while (pop_key(event))
            process_key_event(event);
        if (toggle_key_down && !toggle_handled && !menu.is_open()) {
            const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - toggle_pressed_at);
            if (elapsed.count() >= 500) {
                toggle_handled = true;
                menu.open();
                fp::logging::writef(VISE_LOG_INFO, "%s held: the camera menu is open",
                                    settings.key_name().c_str());
            }
        }
        fp::input_guard::set_menu_open(menu.is_open());
    }
};

App g_app{};
std::atomic<App*> g_active_app{nullptr};
const vise_host_api_v1* g_owner_host = nullptr;

void VISE_CALL on_key(void* /*user*/, std::uint32_t vk_code, std::int32_t down,
                      std::uint32_t modifiers)
{
    try {
        App* app = g_active_app.load(std::memory_order_acquire);
        if (app == nullptr)
            return;
        if (app->api.is_menu_open()) {
            app->toggle_key_down = false;
            app->toggle_handled = false;
            return;
        }
        app->push_key(vk_code, down != 0, (modifiers & VISE_KEY_MOD_REPEAT) != 0u);
    } catch (...) {
    }
}

void VISE_CALL on_hud(void* /*user*/, const vise_draw_api_v1* draw)
{
    try {
        App* app = g_active_app.load(std::memory_order_acquire);
        if (app == nullptr || app->api.is_menu_open())
            return;
        app->menu.draw(draw, app->settings, app->fov, app->look, app->camera.snapshot(),
                       app->camera.first_person_on());
    } catch (...) {
    }
}

void* on_component_update(void* self)
{
    if (App* app = g_active_app.load(std::memory_order_acquire))
        app->camera.capture_component(self);
    const auto original = g_original_component_update;
    if (original != nullptr)
        return original(self);
    return nullptr;
}

void on_frame_copy(void* dst, void* src)
{
    App* app = g_active_app.load(std::memory_order_acquire);
    const bool final_frame =
        app != nullptr && app->frame.final_frame() != 0u &&
        reinterpret_cast<std::uintptr_t>(dst) == app->frame.final_frame();
    alignas(16) std::array<std::uint8_t, 0x30> before_rows{};
    if (final_frame)
        std::memcpy(before_rows.data(), dst, before_rows.size());

    const auto original = g_original_frame_copy;
    if (original != nullptr)
        original(dst, src);

    if (final_frame && app != nullptr) {
        app->frame.apply_after_copy(reinterpret_cast<std::uintptr_t>(dst), before_rows, app->fov,
                                    app->look, app->settings);
    }
}

bool verify_target_image(const vise_target_image_info_v1& info, std::uintptr_t& base_out) noexcept
{
    if (info.base_address == 0u) {
        fp::logging::error("no game image is mapped yet");
        return false;
    }
    if (info.image_size != fp::game::kTitleSizeOfImage ||
        info.coff_timestamp != fp::game::kTitleTimestamp) {
        fp::logging::writef(
            VISE_LOG_WARN,
            "game image is not build 1.0.2.1 (size 0x%llx, timestamp 0x%08x); staying off",
            static_cast<unsigned long long>(info.image_size),
            static_cast<unsigned>(info.coff_timestamp));
        return false;
    }
    const std::uintptr_t base = static_cast<std::uintptr_t>(info.base_address);

    std::array<std::uint8_t, fp::game::kFinalFovGetterExpected.size()> getter{};
    if (!fp::mem::read_bytes(base + fp::game::kFinalFovGetterRva, getter.data(), getter.size()) ||
        getter != fp::game::kFinalFovGetterExpected) {
        fp::logging::error(
            "the final-FOV getter is not this build's; FOV and frame hooks left off");
        return false;
    }
    const auto slot5 =
        fp::mem::read_u64(base + fp::game::kComponentVtableRva + 5u * sizeof(std::uint64_t));
    if (!slot5 || *slot5 != static_cast<std::uint64_t>(base + fp::game::kComponentUpdateRva)) {
        fp::logging::error(
            "the camera component's vtable is not this build's; staying off");
        return false;
    }
    base_out = base;
    return true;
}

const char* hook_error(vise_status_t status) noexcept
{
    switch (status) {
    case VISE_ERR_NOT_FOUND:
        return "the function starts with other bytes (another build or already hooked)";
    case VISE_ERR_NOT_SUPPORTED:
        return "the function cannot be hooked (see the VISE log)";
    case VISE_ERR_ALREADY_REGISTERED:
        return "another plugin already hooks it";
    case VISE_ERR_UNAVAILABLE:
        return "the function is in use right now";
    case VISE_ERR_OUT_OF_MEMORY:
        return "no free hook slot or memory near the function";
    default:
        return "see the VISE log";
    }
}

void cleanup_plugin() noexcept
{
    g_active_app.store(nullptr, std::memory_order_release);
    g_app.camera.request_stop();
    if (g_app.camera_thread.joinable()) {
        try {
            g_app.camera_thread.join();
        } catch (...) {
        }
    }
    if (g_app.raw_host != nullptr) {
        if (vise_handle_valid(g_app.hud_handle))
            (void)g_app.api.unregister_hud(g_app.hud_handle);
        if (vise_handle_valid(g_app.key_handle))
            (void)g_app.api.unregister_key(g_app.key_handle);
    }
    g_app.hud_handle = {};
    g_app.key_handle = {};
    g_app.update_hook = {};
    g_app.frame_hook = {};
    g_app.menu.close();
    fp::input_guard::uninstall();
    g_app.input_guard_installed = false;
    g_app.toggle_key_down = false;
    g_app.toggle_handled = false;
    g_app.raw_host = nullptr;
    g_owner_host = nullptr;
    g_active_app.store(nullptr, std::memory_order_release);
}

vise_status_t initialise(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    const vise::Host api(host);
    if (const auto status = api.check(); status != VISE_OK)
        return status;
    if (const auto status = vise::fill_info(info, kPluginName, kPluginVersion,
                                            "first-person-camera-control contributors");
        status != VISE_OK) {
        return status;
    }
    if (g_app.raw_host != nullptr)
        return VISE_ERR_ALREADY_REGISTERED;

    fp::logging::set_host(host);
    fp::logging::writef(VISE_LOG_INFO, "%s loaded", kPluginVersion);

    g_app.api = api;
    g_app.raw_host = host;
    g_owner_host = host;
    g_app.target_base = 0u;
    g_app.frame.configure(0u);
    g_app.fov.reset();

    const auto module_dir = fp::platform::module_directory(reinterpret_cast<const void*>(&initialise));
    if (!module_dir.empty())
        g_app.settings.set_path(fp::prepare_settings_path(module_dir));
    (void)g_app.settings.load();
    g_app.fov.set_scale(g_app.settings.initial_fov());

    // Offline/unsupported hosts get a clean no-op plugin.
    vise_target_image_info_v1 image{};
    image.size = sizeof(image);
    if (api.target_image(&image) != VISE_OK) {
        fp::logging::info("this host has no matched game image; staying off");
        cleanup_plugin();
        return VISE_OK;
    }
    if (!verify_target_image(image, g_app.target_base)) {
        cleanup_plugin();
        return VISE_OK;
    }
    fp::logging::writef(VISE_LOG_INFO, "title found at 0x%llx (build 1.0.2.1)",
                        static_cast<unsigned long long>(g_app.target_base));
    g_app.frame.configure(g_app.target_base);

    if (!api.has_hooks()) {
        fp::logging::info("this host has no function hooks; staying off");
        cleanup_plugin();
        return VISE_OK;
    }

    // Hide the toggle key and the menu's keys from the title's own keyboard reads.
    {
        const std::string hidden = fp::input_guard::install(g_app.settings.toggle_key());
        g_app.input_guard_installed = true;
        fp::logging::writef(
            VISE_LOG_INFO, "%s and the open menu's keys hidden from the title: %s",
            g_app.settings.key_name().c_str(), hidden.c_str());
    }

    g_app.camera.set_extra_tick([](void* user) noexcept {
        static_cast<App*>(user)->extra_tick();
    }, &g_app);
    g_active_app.store(&g_app, std::memory_order_release);

    // 1. Capture the camera component from the component update entry (rcx = this).
    {
        const auto status = api.register_hook(
            fp::game::kComponentUpdateRva, &on_component_update, &g_original_component_update,
            &g_app.update_hook,
            std::span<const std::uint8_t>(fp::game::kComponentUpdateExpected.data(),
                                          fp::game::kComponentUpdateExpected.size()));
        if (status != VISE_OK) {
            fp::logging::writef(VISE_LOG_ERROR,
                                "camera component hook failed: %s",
                                hook_error(status));
            cleanup_plugin();
            return VISE_OK;
        }
        fp::logging::writef(
            VISE_LOG_INFO,
            "camera capture installed on the component update at 0x%llx",
            static_cast<unsigned long long>(g_app.target_base + fp::game::kComponentUpdateRva));
    }

    // 2. Post-process the final rendered frame after the title's copy routine returns.
    {
        const auto status = api.register_hook(
            fp::game::kFrameCopyRva, &on_frame_copy, &g_original_frame_copy,
            &g_app.frame_hook,
            std::span<const std::uint8_t>(fp::game::kFrameCopyExpected.data(),
                                          fp::game::kFrameCopyExpected.size()));
        if (status == VISE_OK) {
            g_app.fov.set_installed(true);
            fp::logging::writef(
                VISE_LOG_INFO,
                "final-frame hook installed on the frame copy at 0x%llx (final frame 0x%llx)",
                static_cast<unsigned long long>(g_app.target_base + fp::game::kFrameCopyRva),
                static_cast<unsigned long long>(g_app.frame.final_frame()));
        } else {
            fp::logging::writef(VISE_LOG_WARN,
                                "frame/FOV hook not installed: %s",
                                hook_error(status));
        }
    }

    // 3. VISE keyboard events and per-frame HUD menu.
    {
        const auto key_status = api.register_key(&on_key, nullptr, &g_app.key_handle);
        if (key_status != VISE_OK) {
            fp::logging::writef(VISE_LOG_WARN, "keyboard callback unavailable (%s)",
                                vise_status_name(key_status));
        }
    }
    if (api.has_overlay_draw()) {
        const auto hud_status = api.register_hud(&on_hud, nullptr, &g_app.hud_handle);
        if (hud_status != VISE_OK) {
            fp::logging::writef(VISE_LOG_WARN, "HUD menu draw unavailable (%s)",
                                vise_status_name(hud_status));
        }
    } else {
        fp::logging::warn(
            "overlay draw is unavailable on this host; the menu will not be drawn");
    }

    try {
        g_app.camera_thread = std::thread([app = &g_app]() noexcept { app->camera.run(app->target_base); });
    } catch (...) {
        fp::logging::error("could not start the camera worker thread");
        cleanup_plugin();
        return VISE_ERR_INTERNAL;
    }
    fp::logging::writef(
        VISE_LOG_INFO,
        "ready: %s tap toggles the view, hold opens the camera menu",
        g_app.settings.key_name().c_str());
    return VISE_OK;
}

} // namespace

VISE_PLUGIN_ENTRY(const vise_host_api_v1* host, vise_plugin_info_v1* info)
{
    try {
        return initialise(host, info);
    } catch (...) {
        cleanup_plugin();
        return VISE_ERR_INTERNAL;
    }
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* host)
{
    try {
        if (host == nullptr || host != g_owner_host)
            return;
        fp::logging::info("shutdown");
        cleanup_plugin();
    } catch (...) {
        cleanup_plugin();
    }
}
