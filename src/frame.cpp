#include "frame.hpp"

#include "game_offsets.hpp"
#include "memory.hpp"

#include <cmath>
#include <cstring>

namespace fp {
namespace {

bool normalize3(float* v) noexcept
{
    const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!(len > 1e-6f) || !std::isfinite(len))
        return false;
    v[0] /= len;
    v[1] /= len;
    v[2] /= len;
    return true;
}

void rotate_rows(std::uintptr_t dst, bool vehicle, const Settings& settings) noexcept
{
    const auto [base_down, base_up, wanted_down, wanted_up] = Look::limits(vehicle, settings);
    if (std::fabs(wanted_down - base_down) < 1e-4f &&
        std::fabs(wanted_up - base_up) < 1e-4f) {
        return;
    }

    std::array<std::uint8_t, 0x30> raw{};
    if (!mem::read_bytes(dst, raw.data(), raw.size()))
        return;
    auto lane = [&](std::size_t row, std::size_t lane_index) noexcept {
        const std::size_t at = row * 16u + lane_index * 4u;
        std::uint32_t bits = static_cast<std::uint32_t>(raw[at]) |
                             (static_cast<std::uint32_t>(raw[at + 1]) << 8u) |
                             (static_cast<std::uint32_t>(raw[at + 2]) << 16u) |
                             (static_cast<std::uint32_t>(raw[at + 3]) << 24u);
        float value = 0.0f;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    };
    float forward[3] = {lane(1, 0), lane(1, 1), lane(1, 2)};
    float up[3] = {lane(2, 0), lane(2, 1), lane(2, 2)};
    const float f4 = lane(1, 3);
    const float u4 = lane(2, 3);

    const float down = static_cast<float>(
        std::asin(std::fmin(std::fmax(-static_cast<double>(forward[2]), -1.0), 1.0)));
    const float base_down_rad = base_down * kPi / 180.0f;
    const float base_up_rad = base_up * kPi / 180.0f;
    const float clamped_down = std::fmin(std::fmax(down, -base_up_rad), base_down_rad);
    const float base_rad = clamped_down >= 0.0f ? base_down_rad : base_up_rad;
    const float wanted_rad = clamped_down >= 0.0f ? wanted_down * kPi / 180.0f
                                                  : wanted_up * kPi / 180.0f;
    const float extra =
        base_rad > 0.0f ? clamped_down * (wanted_rad / base_rad - 1.0f) : 0.0f;
    if (std::fabs(extra) < 1e-5f || !std::isfinite(extra))
        return;

    const float sin_v = std::sin(extra);
    const float cos_v = std::cos(extra);
    for (int i = 0; i < 3; ++i) {
        const float f = forward[i];
        const float u = up[i];
        forward[i] = f * cos_v - u * sin_v;
        up[i] = u * cos_v + f * sin_v;
    }
    if (!normalize3(forward) || !normalize3(up))
        return;

    std::array<std::uint8_t, 0x20> out{};
    auto put = [&](std::size_t offset, float value) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        out[offset] = static_cast<std::uint8_t>(bits);
        out[offset + 1] = static_cast<std::uint8_t>(bits >> 8u);
        out[offset + 2] = static_cast<std::uint8_t>(bits >> 16u);
        out[offset + 3] = static_cast<std::uint8_t>(bits >> 24u);
    };
    for (int i = 0; i < 3; ++i) {
        put(static_cast<std::size_t>(i) * 4u, forward[i]);
        put(0x10u + static_cast<std::size_t>(i) * 4u, up[i]);
    }
    put(0x0Cu, f4);
    put(0x1Cu, u4);
    mem::write_bytes(dst + 0x10u, out.data(), out.size());
}

} // namespace

void Frame::configure(std::uintptr_t base) noexcept
{
    final_frame_ = base == 0u ? 0u : base + game::kFinalFrameRva;
}

void Frame::publish(std::optional<Vec3> pos) noexcept
{
    if (!pos) {
        active_.store(false, std::memory_order_relaxed);
        return;
    }
    pos_x_.store(pos->x, std::memory_order_relaxed);
    pos_y_.store(pos->y, std::memory_order_relaxed);
    pos_z_.store(pos->z, std::memory_order_relaxed);
    active_.store(true, std::memory_order_relaxed);
}

std::optional<Vec3> Frame::target() const noexcept
{
    if (!active_.load(std::memory_order_relaxed))
        return std::nullopt;
    return Vec3{
        pos_x_.load(std::memory_order_relaxed),
        pos_y_.load(std::memory_order_relaxed),
        pos_z_.load(std::memory_order_relaxed),
    };
}

void Frame::apply_after_copy(std::uintptr_t dst,
                             const std::array<std::uint8_t, 0x30>& before_rows, Fov& fov,
                             const Look& look, const Settings& settings) noexcept
{
    if (dst == 0u || final_frame_ == 0u || dst != final_frame_)
        return;

    if (const auto target_pos = target()) {
        if (const auto raw = encode_position(*target_pos)) {
            mem::write_bytes(dst + game::kFramePositionOffset, raw->data(), raw->size());
        }
    }

    std::array<std::uint8_t, 0x30> after_rows{};
    if (mem::read_bytes(dst, after_rows.data(), after_rows.size()) &&
        std::memcmp(before_rows.data(), after_rows.data(), after_rows.size()) != 0) {
        if (const auto context = look.context())
            rotate_rows(dst, *context, settings);
    }

    if (const auto current_fov = mem::read_f32(dst + game::kFrameFovOffset)) {
        const float scale = fov.effective_scale(settings.fov_delta_for(look.context()));
        const float out = fov.filter(*current_fov, dst, final_frame_, scale);
        if (out != *current_fov)
            mem::write_f32(dst + game::kFrameFovOffset, out);
    }
}

} // namespace fp
