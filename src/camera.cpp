#include "camera.hpp"

#include "game_offsets.hpp"
#include "head.hpp"
#include "logging.hpp"
#include "memory.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <thread>

namespace fp {
namespace {

constexpr std::uint32_t kWaitWarnTicks = 2500u;
constexpr std::uint32_t kRequestWarnTicks = 2500u;
constexpr std::uint32_t kReleaseWarnTicks = 2500u;
constexpr std::uint32_t kProbePeriodTicks = 2000u;
constexpr std::uint32_t kFovReadPeriodTicks = 16u;

void pause() noexcept
{
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
}

std::optional<std::int32_t> read_i32(std::uintptr_t address) noexcept
{
    const auto value = mem::read_u32(address);
    if (!value)
        return std::nullopt;
    return static_cast<std::int32_t>(*value);
}

} // namespace

const char* CameraLoop::phase_name(Phase phase) noexcept
{
    switch (phase) {
    case Phase::Requesting: return "requesting";
    case Phase::Held: return "held";
    case Phase::Releasing: return "releasing";
    default: return "off";
    }
}

bool CameraLoop::is_component(std::uintptr_t base, std::uintptr_t obj) noexcept
{
    const auto vtable = mem::read_u64(obj);
    return vtable && *vtable == static_cast<std::uint64_t>(base + game::kComponentVtableRva);
}

void CameraLoop::request_stop() noexcept
{
    stop_.store(true, std::memory_order_relaxed);
}

void CameraLoop::request_dump() noexcept
{
    dump_now_.store(true, std::memory_order_relaxed);
}

void CameraLoop::capture_component(void* object) noexcept
{
    const std::uintptr_t value = reinterpret_cast<std::uintptr_t>(object);
    if (value > 0x10000u)
        component_.store(value, std::memory_order_relaxed);
}

void CameraLoop::dump(std::uintptr_t base, std::uintptr_t obj, const char* why) noexcept
{
    std::array<std::uint8_t, 0x60> raw{};
    std::string hex = "<unreadable>";
    if (mem::read_bytes(obj + 0x90u, raw.data(), raw.size())) {
        hex.clear();
        hex.reserve(raw.size() * 3u);
        char part[4];
        for (std::size_t i = 0; i < raw.size(); ++i) {
            std::snprintf(part, sizeof(part), "%02X", static_cast<unsigned>(raw[i]));
            if (i != 0u)
                hex.push_back(' ');
            hex.append(part);
        }
    }
    const auto field = [&](std::size_t offset) noexcept {
        const auto value = read_i32(obj + offset);
        return value ? std::to_string(*value) : std::string("?");
    };
    const auto vtable = mem::read_u64(obj).value_or(0u);
    const std::uint64_t expected = static_cast<std::uint64_t>(base + game::kComponentVtableRva);
    logging::writef(
        VISE_LOG_INFO,
        "%s: camera %llx vtable %llx (%s), mode %s prev %s override %s request %s | +0x90: %s",
        why, static_cast<unsigned long long>(obj), static_cast<unsigned long long>(vtable),
        vtable == expected ? "this build's" : "NOT this build's",
        field(game::kOffMode).c_str(), field(game::kOffPrev).c_str(),
        field(game::kOffOverride).c_str(), field(game::kOffRequest).c_str(), hex.c_str());
}

CameraSnapshot CameraLoop::snapshot() const noexcept
{
    CameraSnapshot out{};
    out.component = snap_component_.load(std::memory_order_relaxed);
    out.valid = snap_valid_.load(std::memory_order_relaxed);
    out.mode = snap_mode_.load(std::memory_order_relaxed);
    out.prev = snap_prev_.load(std::memory_order_relaxed);
    out.over = snap_over_.load(std::memory_order_relaxed);
    out.request = snap_request_.load(std::memory_order_relaxed);
    out.want = snap_want_.load(std::memory_order_relaxed);
    out.phase = snap_phase_.load(std::memory_order_relaxed);
    out.final_fov = snap_final_fov_.load(std::memory_order_relaxed);
    out.raw_fov = snap_raw_fov_.load(std::memory_order_relaxed);
    return out;
}

void CameraLoop::run(std::uintptr_t base) noexcept
{
    std::uintptr_t last_obj = 0u;
    std::int32_t last_mode = -1000;
    std::int32_t last_prev = -1000;
    std::int32_t last_over = -1000;
    std::int32_t last_request = -1000;
    Phase phase = Phase::Off;
    std::int32_t saved_request = -1;
    std::uint32_t tick = 0u;
    std::uint32_t wait_since = 0u;
    bool warned_wait = false;
    std::uint32_t request_since = 0u;
    bool warned_request = false;
    std::uint32_t release_since = 0u;
    bool warned_release = false;
    auto last_tick = std::chrono::steady_clock::now();

    logging::writef(VISE_LOG_INFO, "first person: %s taps the view; holding it opens the camera menu",
                    settings_.key_name().c_str());
    if (fov_.installed()) {
        logging::writef(VISE_LOG_INFO, "camera: the final frame object is %llx",
                        static_cast<unsigned long long>(frame_.final_frame()));
    } else {
        logging::info("camera: the FOV hook did not go in; camera diagnostics still run");
    }

    while (!stop_.load(std::memory_order_relaxed)) {
        const auto now = std::chrono::steady_clock::now();
        float dt = std::chrono::duration<float>(now - last_tick).count();
        last_tick = now;
        if (!(dt >= 0.0f))
            dt = 0.0f;
        if (dt > 0.1f)
            dt = 0.1f;
        ++tick;
        fov_.tick(tick);
        if (extra_tick_ != nullptr)
            extra_tick_(extra_user_);

        const std::uintptr_t obj = component_.load(std::memory_order_relaxed);
        if (obj != last_obj) {
            if (obj == 0u) {
                if (last_obj != 0u) {
                    logging::info("camera: the component is gone; waiting for the update to bring another one");
                }
                wait_since = tick;
                warned_wait = false;
                fov_.set_active(false);
                snap_component_.store(0u, std::memory_order_relaxed);
                snap_valid_.store(false, std::memory_order_relaxed);
            } else {
                phase = Phase::Off;
                saved_request = -1;
                last_mode = last_prev = last_over = last_request = -1000;
                snap_component_.store(obj, std::memory_order_relaxed);
                snap_valid_.store(true, std::memory_order_relaxed);
                snap_phase_.store(static_cast<std::uint8_t>(phase), std::memory_order_relaxed);
                dump(base, obj, "camera component");
            }
            last_obj = obj;
        }

        if (obj == 0u) {
            if (tick - wait_since > kWaitWarnTicks && !warned_wait) {
                warned_wait = true;
                logging::info("camera: the update has not run for 5 s (menu, loading, cutscene?); still waiting");
            }
            pause();
            continue;
        }

        if (!is_component(base, obj)) {
            logging::writef(VISE_LOG_WARN,
                            "camera: %llx is no longer the camera component; catching the next one",
                            static_cast<unsigned long long>(obj));
            component_.store(0u, std::memory_order_relaxed);
            fov_.set_active(false);
            snap_valid_.store(false, std::memory_order_relaxed);
            pause();
            continue;
        }

        const auto mode = read_i32(obj + game::kOffMode);
        const auto prev = read_i32(obj + game::kOffPrev);
        const auto over = read_i32(obj + game::kOffOverride);
        const auto request = read_i32(obj + game::kOffRequest);
        if (!mode || !prev || !over || !request) {
            pause();
            continue;
        }

        const bool want = first_person_on();
        const bool first = *mode == game::kFirstPersonMode;
        fov_.set_active(first);
        snap_component_.store(obj, std::memory_order_relaxed);
        snap_valid_.store(true, std::memory_order_relaxed);
        snap_mode_.store(*mode, std::memory_order_relaxed);
        snap_prev_.store(*prev, std::memory_order_relaxed);
        snap_over_.store(*over, std::memory_order_relaxed);
        snap_request_.store(*request, std::memory_order_relaxed);
        snap_want_.store(want, std::memory_order_relaxed);
        snap_phase_.store(static_cast<std::uint8_t>(phase), std::memory_order_relaxed);
        snap_raw_fov_.store(first ? fov_.raw_fov() : 0.0f, std::memory_order_relaxed);
        if (tick % kFovReadPeriodTicks == 0u) {
            if (const auto shown = mem::read_f32(base + game::kFinalFovGlobalRva))
                snap_final_fov_.store(*shown, std::memory_order_relaxed);
        }

        if (*mode != last_mode || *prev != last_prev || *over != last_over ||
            *request != last_request) {
            logging::writef(
                VISE_LOG_INFO,
                "camera: mode %d (prev %d, override %d, request %d) | want %s, phase %s", *mode,
                *prev, *over, *request, want ? "on" : "off", phase_name(phase));
            last_mode = *mode;
            last_prev = *prev;
            last_over = *over;
            last_request = *request;
        }

        if (dump_now_.exchange(false, std::memory_order_relaxed))
            dump(base, obj, "camera (menu)");

        switch (phase) {
        case Phase::Off:
            if (want) {
                // Normalise the title's own 2: putting 2 back on release would ask for first
                // person again. The title's "no request" is -1, and that is what goes back.
                saved_request = *request == game::kFirstPersonMode ? -1 : *request;
                phase = Phase::Requesting;
                request_since = tick;
                warned_request = false;
                logging::writef(VISE_LOG_INFO, "requested-mode: on; saved the title's request %d",
                                saved_request);
                if (*request != game::kFirstPersonMode &&
                    !mem::write_i32(obj + game::kOffRequest, game::kFirstPersonMode)) {
                    logging::error("requested-mode: could not write +0xA8");
                }
            }
            break;
        case Phase::Requesting:
            if (!want) {
                phase = Phase::Releasing;
                release_since = tick;
                warned_release = false;
                logging::info("requested-mode: cancelled before the title switched");
            } else if (*mode == game::kFirstPersonMode) {
                phase = Phase::Held;
                logging::info("requested-mode: the title switched to first person");
                dump(base, obj, "first person");
            } else if (*request != game::kFirstPersonMode) {
                mem::write_i32(obj + game::kOffRequest, game::kFirstPersonMode);
            }
            if (phase == Phase::Requesting && tick - request_since > kRequestWarnTicks &&
                !warned_request) {
                warned_request = true;
                logging::writef(
                    VISE_LOG_WARN,
                    "requested-mode: still asking after 5 s (mode %d, override %d, request %d); the title may be holding another view",
                    *mode, *over, *request);
            }
            break;
        case Phase::Held:
            if (!want) {
                phase = Phase::Releasing;
                release_since = tick;
                warned_release = false;
                logging::info("requested-mode: off; asking the title for third person");
                if (*request != game::kThirdPersonMode)
                    mem::write_i32(obj + game::kOffRequest, game::kThirdPersonMode);
            } else if (*request != game::kFirstPersonMode) {
                mem::write_i32(obj + game::kOffRequest, game::kFirstPersonMode);
            }
            break;
        case Phase::Releasing:
            if (want) {
                phase = Phase::Requesting;
                request_since = tick;
                warned_request = false;
                logging::info("requested-mode: on again while the release was in progress");
            } else if (*request != game::kThirdPersonMode) {
                mem::write_i32(obj + game::kOffRequest, game::kThirdPersonMode);
            }
            if (phase == Phase::Releasing && *mode == game::kThirdPersonMode) {
                const std::int32_t restore = saved_request;
                if (*request != restore)
                    mem::write_i32(obj + game::kOffRequest, restore);
                phase = Phase::Off;
                logging::writef(
                    VISE_LOG_INFO,
                    "requested-mode: the title switched back; request restored to %d (saved %d)",
                    restore, saved_request);
                saved_request = -1;
                dump(base, obj, "third person");
            } else if (phase == Phase::Releasing && !want &&
                       tick - release_since > kReleaseWarnTicks && !warned_release) {
                warned_release = true;
                logging::writef(
                    VISE_LOG_WARN,
                    "requested-mode: still releasing after 5 s (mode %d, override %d, request %d); the title may be holding the view",
                    *mode, *over, *request);
            }
            break;
        }

        if (first && phase == Phase::Held && want) {
            look_.tick(base, settings_);
            follow_.tick(base, dt, settings_, look_, frame_);
        } else {
            look_.reset();
            follow_.reset(frame_);
        }

        snap_want_.store(want, std::memory_order_relaxed);
        snap_phase_.store(static_cast<std::uint8_t>(phase), std::memory_order_relaxed);

        if (tick % kProbePeriodTicks == 0u && settings_.probe() && first) {
            const char* context = "off";
            if (const auto active = look_.context())
                context = *active ? "vehicle" : "on foot";
            head::log_probe(base, "probe", frame_.final_frame(), context, frame_.target());
        }

        pause();
    }

    // Bounded cleanup: release the view if this plugin owns the request and put the title's own
    // request back once the switch happens.
    if (phase != Phase::Off && last_obj != 0u && is_component(base, last_obj)) {
        if (const auto request = read_i32(last_obj + game::kOffRequest)) {
            if (*request != game::kThirdPersonMode)
                mem::write_i32(last_obj + game::kOffRequest, game::kThirdPersonMode);
            for (int i = 0; i < 100; ++i) {
                const auto mode = read_i32(last_obj + game::kOffMode);
                if (!mode || *mode == game::kThirdPersonMode)
                    break;
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
            if (const auto after = read_i32(last_obj + game::kOffRequest)) {
                if (*after != saved_request)
                    mem::write_i32(last_obj + game::kOffRequest, saved_request);
            }
        }
    }
    fov_.set_active(false);
    look_.reset();
    follow_.reset(frame_);
    frame_.publish(std::nullopt);
}

} // namespace fp
