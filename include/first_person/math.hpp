#pragma once

// Pure geometry, camera math and packed-position helpers shared by the plugin
// and its offline tests. No VISE or Windows headers belong here.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>

namespace fp {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kHalfPi = 1.57079632679489661923f;

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;
};

[[nodiscard]] constexpr Vec3 add(Vec3 a, Vec3 b) noexcept
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

[[nodiscard]] constexpr Vec3 sub(Vec3 a, Vec3 b) noexcept
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

[[nodiscard]] constexpr Vec3 scale(Vec3 v, float by) noexcept
{
    return {v.x * by, v.y * by, v.z * by};
}

[[nodiscard]] constexpr Vec3 lerp(Vec3 a, Vec3 b, float t) noexcept
{
    return {
        a.x + (b.x - a.x) * t,
        a.y + (b.y - a.y) * t,
        a.z + (b.z - a.z) * t,
    };
}

[[nodiscard]] inline float length(Vec3 v) noexcept
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

[[nodiscard]] inline std::optional<Vec3> normalize(Vec3 v) noexcept
{
    const float len = length(v);
    if (!(len > 1e-6f) || !std::isfinite(len))
        return std::nullopt;
    return Vec3{v.x / len, v.y / len, v.z / len};
}

// Rotates `v` by quaternion `q` (x, y, z, w).
[[nodiscard]] constexpr Vec3 qrot(Quat q, Vec3 v) noexcept
{
    const float tx = 2.0f * (q.y * v.z - q.z * v.y);
    const float ty = 2.0f * (q.z * v.x - q.x * v.z);
    const float tz = 2.0f * (q.x * v.y - q.y * v.x);
    return {
        v.x + q.w * tx + q.y * tz - q.z * ty,
        v.y + q.w * ty + q.z * tx - q.x * tz,
        v.z + q.w * tz + q.x * ty - q.y * tx,
    };
}

// Standard case-insensitive JOAAT hash, as the title's bone lookup takes.
[[nodiscard]] constexpr std::uint32_t joaat(const char* text) noexcept
{
    std::uint32_t h = 0;
    for (; text != nullptr && *text != '\0'; ++text) {
        unsigned char c = static_cast<unsigned char>(*text);
        if (c >= 'A' && c <= 'Z')
            c = static_cast<unsigned char>(c + ('a' - 'A'));
        h = h + c;
        h = h + (h << 10);
        h ^= h >> 6;
    }
    h = h + (h << 3);
    h ^= h >> 11;
    h = h + (h << 15);
    return h;
}

// A field of view is an angle: scale its tangent so the picture zooms evenly.
[[nodiscard]] inline float widen_fov(float degrees, float multiplier) noexcept
{
    const double half = static_cast<double>(degrees) * 3.14159265358979323846 / 360.0;
    return static_cast<float>(
        std::atan(std::tan(half) * static_cast<double>(multiplier)) * 360.0 /
        3.14159265358979323846);
}

// 1 at a level view, falling smoothly to 0 by about 35 degrees away from the horizon (up or down).
[[nodiscard]] inline float horizon_weight(float pitch_degrees) noexcept
{
    const float abs_pitch = std::fabs(pitch_degrees);
    const float t = std::fmin(std::fmax((abs_pitch - 5.0f) / 30.0f, 0.0f), 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

// How far the eye moves as it swings around the neck's vertical axis by the view's yaw
// relative to the body. Zero when the view looks along the body.
[[nodiscard]] inline Vec3 swing_offset(Vec3 body, Vec3 heading, float swing) noexcept
{
    const Vec3 right{body.y, -body.x, 0.0f};
    const float along = heading.x * body.x + heading.y * body.y;
    const float across = heading.x * right.x + heading.y * right.y;
    const float yaw = std::atan2(across, along);
    const float lateral = swing * std::sin(yaw);
    const float pull = swing * (std::cos(yaw) - 1.0f);
    return {
        right.x * lateral + body.x * pull,
        right.y * lateral + body.y * pull,
        0.0f,
    };
}

// The packed position row: three f32 remainders, then the X and Y cell indices as two i16.
// The title computes `(x + cell_x * 32, y + cell_y * 32, z)`. A cell is the truncated quotient,
// so the remainder can have either sign.
[[nodiscard]] inline std::optional<Vec3> decode_position(const std::array<std::uint8_t, 16>& raw) noexcept
{
    auto read_f32 = [&](std::size_t offset) noexcept {
        std::uint32_t bits = static_cast<std::uint32_t>(raw[offset]) |
                             (static_cast<std::uint32_t>(raw[offset + 1]) << 8u) |
                             (static_cast<std::uint32_t>(raw[offset + 2]) << 16u) |
                             (static_cast<std::uint32_t>(raw[offset + 3]) << 24u);
        float value = 0.0f;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    };
    auto read_i16 = [&](std::size_t offset) noexcept {
        const std::uint16_t bits = static_cast<std::uint16_t>(raw[offset]) |
                                   (static_cast<std::uint16_t>(raw[offset + 1]) << 8u);
        return static_cast<std::int16_t>(bits);
    };
    const float x = read_f32(0) + static_cast<float>(read_i16(12)) * 32.0f;
    const float y = read_f32(4) + static_cast<float>(read_i16(14)) * 32.0f;
    const float z = read_f32(8);
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z))
        return std::nullopt;
    return Vec3{x, y, z};
}

[[nodiscard]] inline std::optional<std::array<std::uint8_t, 16>> encode_position(Vec3 pos) noexcept
{
    if (!std::isfinite(pos.x) || !std::isfinite(pos.y) || !std::isfinite(pos.z))
        return std::nullopt;
    const std::int32_t cx = static_cast<std::int32_t>(pos.x / 32.0f);
    const std::int32_t cy = static_cast<std::int32_t>(pos.y / 32.0f);
    if (cx < std::numeric_limits<std::int16_t>::min() || cx > std::numeric_limits<std::int16_t>::max() ||
        cy < std::numeric_limits<std::int16_t>::min() || cy > std::numeric_limits<std::int16_t>::max()) {
        return std::nullopt;
    }
    const float remainder[3] = {
        pos.x - static_cast<float>(cx) * 32.0f,
        pos.y - static_cast<float>(cy) * 32.0f,
        pos.z,
    };
    std::array<std::uint8_t, 16> raw{};
    for (std::size_t i = 0; i < 3; ++i) {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &remainder[i], sizeof(bits));
        raw[i * 4] = static_cast<std::uint8_t>(bits);
        raw[i * 4 + 1] = static_cast<std::uint8_t>(bits >> 8u);
        raw[i * 4 + 2] = static_cast<std::uint8_t>(bits >> 16u);
        raw[i * 4 + 3] = static_cast<std::uint8_t>(bits >> 24u);
    }
    const std::uint16_t ux = static_cast<std::uint16_t>(static_cast<std::int16_t>(cx));
    const std::uint16_t uy = static_cast<std::uint16_t>(static_cast<std::int16_t>(cy));
    raw[12] = static_cast<std::uint8_t>(ux);
    raw[13] = static_cast<std::uint8_t>(ux >> 8u);
    raw[14] = static_cast<std::uint8_t>(uy);
    raw[15] = static_cast<std::uint8_t>(uy >> 8u);
    return raw;
}

} // namespace fp
