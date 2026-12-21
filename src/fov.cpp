#include "fov.hpp"

#include <first_person/math.hpp>

#include <cmath>
#include <cstring>

namespace fp {

void Fov::reset() noexcept
{
    scale_.store(1.0f, std::memory_order_relaxed);
    active_.store(false, std::memory_order_relaxed);
    installed_.store(false, std::memory_order_relaxed);
    tick_.store(0u, std::memory_order_relaxed);
    raw_.store(0.0f, std::memory_order_relaxed);
    recent_at_.store(0u, std::memory_order_relaxed);
    for (auto& entry : recent_)
        entry.store(0u, std::memory_order_relaxed);
}

float Fov::set_scale(float value) noexcept
{
    const float next = std::fmin(std::fmax(value, kMinScale), kMaxScale);
    scale_.store(next, std::memory_order_relaxed);
    if (std::fabs(next - 1.0f) < 0.0001f)
        raw_.store(0.0f, std::memory_order_relaxed);
    return next;
}

float Fov::add_scale(float delta) noexcept
{
    const float next = std::round((scale() + delta) / kStep) * kStep;
    return set_scale(next);
}

float Fov::scale() const noexcept
{
    return scale_.load(std::memory_order_relaxed);
}

float Fov::effective_scale(float view_delta) const noexcept
{
    return std::fmin(std::fmax(scale() + view_delta, kMinScale), kMaxScale);
}

float Fov::raw_fov() const noexcept
{
    return raw_.load(std::memory_order_relaxed);
}

bool Fov::installed() const noexcept
{
    return installed_.load(std::memory_order_relaxed);
}

void Fov::set_installed(bool installed) noexcept
{
    installed_.store(installed, std::memory_order_relaxed);
}

void Fov::set_active(bool active) noexcept
{
    active_.store(active, std::memory_order_relaxed);
}

void Fov::tick(std::uint32_t now) noexcept
{
    tick_.store(now, std::memory_order_relaxed);
}

float Fov::filter(float fov, std::uintptr_t dst, std::uintptr_t final_frame,
                  float effective_scale) noexcept
{
    if (dst != final_frame)
        return fov;
    if (std::fabs(effective_scale - 1.0f) < 0.0001f || !(fov >= 1.0f && fov < 170.0f))
        return fov;
    if (!active_.load(std::memory_order_relaxed))
        return fov;
    if (fov > kRawCeiling)
        return fov;

    const std::uint32_t now = tick_.load(std::memory_order_relaxed);
    for (const auto& entry : recent_) {
        const std::uint64_t packed = entry.load(std::memory_order_relaxed);
        if (packed == 0u)
            continue;
        std::uint32_t bits = static_cast<std::uint32_t>(packed);
        float previous = 0.0f;
        std::memcpy(&previous, &bits, sizeof(previous));
        const std::uint32_t when = static_cast<std::uint32_t>(packed >> 32u);
        if (now - when > kRecentAge)
            continue;
        if (std::fabs(previous - fov) <= kRecentSlack)
            return fov; // our own widened angle coming back through the copy
    }

    raw_.store(fov, std::memory_order_relaxed);
    const float out = widen_fov(fov, effective_scale);
    std::uint32_t bits = 0;
    std::memcpy(&bits, &out, sizeof(bits));
    const std::uint32_t at = recent_at_.fetch_add(1u, std::memory_order_relaxed) % kRecent;
    recent_[at].store((static_cast<std::uint64_t>(now) << 32u) | bits, std::memory_order_relaxed);
    return out;
}

} // namespace fp
