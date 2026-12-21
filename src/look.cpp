#include "look.hpp"

#include "head.hpp"
#include "logging.hpp"
#include "vehicle.hpp"

#include <cmath>

namespace fp {

void Look::tick(std::uintptr_t base, const Settings& settings) noexcept
{
    const auto player_ptr = head::player(base);
    if (!player_ptr)
        return;
    const auto fov_value = head::camera_fov(*player_ptr);
    if (!fov_value)
        return;
    const float fov = *fov_value;
    if (!(fov >= 1.0f && fov < 170.0f))
        return;

    // A FOV that moved is not trusted until it has settled; the context already in force is kept.
    if (std::fabs(fov - pending_fov_) > 0.25f) {
        pending_fov_ = fov;
        stable_ = 0u;
    } else if (stable_ < 0xFFFFFFFFu) {
        ++stable_;
    }

    if (poll_ % kPollTicks == 0u)
        seat_ = vehicle::in_vehicle(base);
    ++poll_;

    const float split = settings.look_vehicle_fov();
    const bool by_fov = [&]() noexcept {
        if (vehicle_)
            return *vehicle_ ? fov < split + 2.0f : fov < split - 2.0f;
        return fov < split;
    }();

    bool context = false;
    const char* source = "seat";
    if (seat_) {
        context = *seat_;
    } else {
        if (vehicle_ && stable_ < kStableTicks) {
            context = *vehicle_;
            source = "FOV fallback, held";
        } else if (!vehicle_ && stable_ < kStableTicks) {
            return;
        } else {
            context = by_fov;
            source = "FOV fallback";
        }
    }

    active_.store(true, std::memory_order_relaxed);
    vehicle_flag_.store(context, std::memory_order_relaxed);
    if (vehicle_ != std::optional<bool>{context}) {
        vehicle_ = context;
        const auto [base_down, base_up, down, up] = limits(context, settings);
        (void)base_down;
        (void)base_up;
        logging::writef(VISE_LOG_INFO,
                        "look: %s view (raw FOV %.1f, %s); down %.1f deg, up %.1f deg",
                        context ? "vehicle" : "on foot", static_cast<double>(fov), source,
                        static_cast<double>(down), static_cast<double>(up));
    }
}

void Look::reset() noexcept
{
    vehicle_.reset();
    pending_fov_ = 0.0f;
    stable_ = 0u;
    seat_.reset();
    poll_ = 0u;
    active_.store(false, std::memory_order_relaxed);
}

std::optional<bool> Look::context() const noexcept
{
    if (!active_.load(std::memory_order_relaxed))
        return std::nullopt;
    return vehicle_flag_.load(std::memory_order_relaxed);
}

std::tuple<float, float, float, float> Look::limits(bool vehicle,
                                                    const Settings& settings) noexcept
{
    if (vehicle) {
        return {
            Settings::kLookVehicleBaseDown,
            Settings::kLookVehicleBaseUp,
            settings.look_vehicle_down(),
            settings.look_vehicle_up(),
        };
    }
    return {
        Settings::kLookFootBaseDown,
        Settings::kLookFootBaseUp,
        settings.look_foot_down(),
        settings.look_foot_up(),
    };
}

float Look::scaled_down(float down, std::optional<bool> context,
                        const Settings& settings) noexcept
{
    if (!context)
        return down;
    const auto [base_down, base_up, wanted_down, wanted_up] = limits(*context, settings);
    const float base_down_rad = base_down * kPi / 180.0f;
    const float base_up_rad = base_up * kPi / 180.0f;
    const float clamped =
        std::fmin(std::fmax(down, -base_up_rad), base_down_rad);
    if (clamped >= 0.0f) {
        return base_down > 0.0f ? clamped * wanted_down / base_down : clamped;
    }
    return base_up > 0.0f ? clamped * wanted_up / base_up : clamped;
}

} // namespace fp
