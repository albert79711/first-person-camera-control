#include "head.hpp"

#include "game_offsets.hpp"
#include "logging.hpp"
#include "memory.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>

namespace fp::head {
namespace {

constexpr std::uintptr_t kImageSize = game::kTitleSizeOfImage;

struct Ref {
    std::uint64_t a = 0;
    std::uint64_t b = 0;
};

struct Bone {
    Vec3 pos;
    Quat quat;
};

struct View {
    std::array<std::array<float, 4>, 3> rows{};
};

bool in_image(std::uintptr_t base, std::uintptr_t p) noexcept
{
    return p >= base && p < base + kImageSize;
}

std::optional<std::uintptr_t> readable_ptr(std::uintptr_t p) noexcept
{
    if (p < 0x10000u)
        return std::nullopt;
    if (!mem::read_u64(p))
        return std::nullopt;
    return p;
}

bool check_bytes(std::uintptr_t address, const std::uint8_t* expected, std::size_t length) noexcept
{
    std::array<std::uint8_t, 32> buffer{};
    if (length > buffer.size())
        return false;
    if (!mem::read_bytes(address, buffer.data(), length))
        return false;
    return std::memcmp(buffer.data(), expected, length) == 0;
}

struct Skeleton {
    std::uintptr_t obj = 0;
    std::uintptr_t buf = 0;
    std::int32_t n = 0;
    std::uint32_t count = 0;
    std::uintptr_t vtable = 0;
};

std::optional<Skeleton> load_skeleton(std::uintptr_t base, std::uintptr_t ped) noexcept
{
    const auto vtable_value = mem::read_u64(ped);
    if (!vtable_value)
        return std::nullopt;
    const std::uintptr_t vtable = static_cast<std::uintptr_t>(*vtable_value);
    if (!in_image(base, vtable))
        return std::nullopt;
    const auto getter_value = mem::read_u64(vtable + game::kSkelGetterSlot);
    if (!getter_value)
        return std::nullopt;
    const std::uintptr_t getter = static_cast<std::uintptr_t>(*getter_value);
    if (!in_image(base, getter))
        return std::nullopt;

    using GetterFn = std::uintptr_t (*)(std::uintptr_t);
    const std::uintptr_t obj = reinterpret_cast<GetterFn>(getter)(ped);
    const auto buf_value = mem::read_u64(obj + game::kSkelBuf);
    const auto n_value = mem::read_u32(obj + game::kSkelSlots);
    const auto n0_value = mem::read_u32(obj + game::kSkelN0);
    const auto count_value = mem::read_u32(obj + game::kSkelCount);
    if (!buf_value || !n_value || !n0_value || !count_value)
        return std::nullopt;
    const std::uintptr_t buf = static_cast<std::uintptr_t>(*buf_value);
    const std::int32_t n = static_cast<std::int32_t>(*n_value);
    const std::uint32_t n0 = *n0_value;
    const std::uint32_t count = *count_value;
    if (!readable_ptr(obj) || buf < 0x10000u || n < 1 || n > 2048 || count == 0u ||
        count > 4096u || n0 > count) {
        return std::nullopt;
    }
    return Skeleton{obj, buf, n, count, vtable};
}

std::optional<std::uintptr_t> ped_of(std::uintptr_t base) noexcept
{
    static constexpr std::array<std::uint8_t, 5> kPedHelper = {0xC5, 0xF8, 0x57, 0xC0, 0x48};
    const std::uintptr_t at = base + game::kPlayerPedHelperRva;
    if (!check_bytes(at, kPedHelper.data(), kPedHelper.size()))
        return std::nullopt;
    using HelperFn = void (*)(Ref*);
    Ref ref{};
    reinterpret_cast<HelperFn>(at)(&ref);
    if (ref.a == 0u && ref.b == 0u)
        return std::nullopt;

    static constexpr std::array<std::uint8_t, 6> kResolver = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8};
    const std::uintptr_t resolve_at = base + game::kEntityResolveRva;
    if (!check_bytes(resolve_at, kResolver.data(), kResolver.size()))
        return std::nullopt;
    using ResolveFn = std::uintptr_t (*)(const Ref*);
    const std::uintptr_t result = reinterpret_cast<ResolveFn>(resolve_at)(&ref);
    return readable_ptr(result);
}

std::optional<Bone> bone_world(std::uintptr_t base, const Skeleton& skel,
                               const char* name) noexcept
{
    static constexpr std::array<std::uint8_t, 7> kIndexSig = {0x41, 0x57, 0x41, 0x56,
                                                               0x41, 0x55, 0x41};
    const std::uintptr_t lookup_at = base + game::kBoneIndexRva;
    if (!check_bytes(lookup_at, kIndexSig.data(), kIndexSig.size()))
        return std::nullopt;
    using IndexFn = std::uint8_t (*)(std::uintptr_t, std::uint32_t, std::int32_t*);
    std::int32_t bone = -1;
    if (reinterpret_cast<IndexFn>(lookup_at)(skel.obj, joaat(name), &bone) == 0u || bone < 0 ||
        static_cast<std::uint32_t>(bone) >= skel.count) {
        return std::nullopt;
    }
    const std::uintptr_t slot_at =
        skel.buf + (2u * static_cast<std::uintptr_t>(skel.n) + 1u) * game::kTransformSize +
        static_cast<std::uintptr_t>(bone) * 2u;
    const auto slot_value = mem::read_u16(slot_at);
    if (!slot_value)
        return std::nullopt;
    const std::int32_t slot = static_cast<std::int16_t>(*slot_value);
    if (slot < 0 || slot >= skel.n)
        return std::nullopt;

    static constexpr std::array<std::uint8_t, 16> kWorldPosSig = {
        0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0xF8,
        0x29, 0x74, 0x24, 0x50, 0x41, 0x83, 0xF8, 0xFF,
    };
    static constexpr std::array<std::uint8_t, 16> kWorldRotSig = {
        0x56, 0x57, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00,
        0x00, 0xC5, 0x78, 0x29, 0x8C, 0x24, 0x80, 0x00,
    };
    const std::uintptr_t pos_at = base + game::kWorldPosRva;
    const std::uintptr_t rot_at = base + game::kWorldRotRva;
    if (!check_bytes(pos_at, kWorldPosSig.data(), kWorldPosSig.size()) ||
        !check_bytes(rot_at, kWorldRotSig.data(), kWorldRotSig.size())) {
        return std::nullopt;
    }
    using WorldPosFn = void (*)(std::uintptr_t, float*, std::int32_t);
    using WorldRotFn = void (*)(std::uintptr_t, float*, std::int32_t);
    float pos[4] = {};
    float quat[4] = {};
    reinterpret_cast<WorldPosFn>(pos_at)(skel.obj, pos, bone);
    reinterpret_cast<WorldRotFn>(rot_at)(skel.obj, quat, bone);
    for (float value : pos) {
        if (!std::isfinite(value))
            return std::nullopt;
    }
    for (float value : quat) {
        if (!std::isfinite(value))
            return std::nullopt;
    }
    return Bone{Vec3{pos[0], pos[1], pos[2]}, Quat{quat[0], quat[1], quat[2], quat[3]}};
}

struct CameraView {
    std::uintptr_t camera = 0;
    std::optional<View> view;
};

CameraView camera_view(std::uintptr_t base, std::uintptr_t player_ptr) noexcept
{
    (void)base;
    const auto camera_value = mem::read_u64(player_ptr + game::kPlayerCamera);
    if (!camera_value)
        return {0, std::nullopt};
    const std::uintptr_t camera = static_cast<std::uintptr_t>(*camera_value);
    if (!readable_ptr(camera))
        return {camera, std::nullopt};
    const auto flags = mem::read_u32(camera + game::kCameraFlags);
    if (!flags)
        return {camera, std::nullopt};
    const std::uintptr_t at =
        camera + ((*flags & 2u) != 0u ? game::kCameraViewB : game::kCameraViewA);
    std::array<std::uint8_t, 0x40> raw{};
    if (!mem::read_bytes(at, raw.data(), raw.size()))
        return {camera, std::nullopt};
    View view{};
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t lane = 0; lane < 4; ++lane) {
            const std::size_t i = row * 16u + lane * 4u;
            std::uint32_t bits = static_cast<std::uint32_t>(raw[i]) |
                                 (static_cast<std::uint32_t>(raw[i + 1]) << 8u) |
                                 (static_cast<std::uint32_t>(raw[i + 2]) << 16u) |
                                 (static_cast<std::uint32_t>(raw[i + 3]) << 24u);
            float value = 0.0f;
            std::memcpy(&value, &bits, sizeof(value));
            view.rows[row][lane] = value;
        }
    }
    return {camera, view};
}

void camera_pose(std::uintptr_t base, bool camera_ok, float* coord_out, float* rot_out,
                 float* fov_out) noexcept
{
    float coord[4] = {};
    float rot[4] = {};
    float fov = 0.0f;
    static constexpr std::array<std::uint8_t, 3> kCoordSig = {0x56, 0x48, 0x83};
    static constexpr std::array<std::uint8_t, 3> kFovSig = {0x48, 0x83, 0xEC};
    static constexpr std::array<std::uint8_t, 3> kRotSig = {0x56, 0x57, 0x48};
    const std::uintptr_t coord_at = base + game::kGameplayCamCoordRva;
    const std::uintptr_t rot_at = base + game::kGameplayCamRotRva;
    const std::uintptr_t fov_at = base + game::kGameplayCamFovRva;
    if (check_bytes(coord_at, kCoordSig.data(), kCoordSig.size())) {
        using CoordFn = void (*)(float*);
        reinterpret_cast<CoordFn>(coord_at)(coord);
    }
    if (check_bytes(fov_at, kFovSig.data(), kFovSig.size())) {
        using FovFn = float (*)();
        fov = reinterpret_cast<FovFn>(fov_at)();
    }
    if (camera_ok && check_bytes(rot_at, kRotSig.data(), kRotSig.size())) {
        using RotFn = void (*)(float*, std::int32_t);
        reinterpret_cast<RotFn>(rot_at)(rot, 2);
    }
    for (int i = 0; i < 4; ++i) {
        coord_out[i] = coord[i];
        rot_out[i] = rot[i];
    }
    *fov_out = fov;
}

float distance(Vec3 a, Vec3 b) noexcept
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

const char* look_name(std::string_view context) noexcept
{
    if (context == "vehicle")
        return "vehicle";
    if (context == "on foot")
        return "on foot";
    return "off";
}

} // namespace

std::optional<std::uintptr_t> player(std::uintptr_t base) noexcept
{
    static constexpr std::array<std::uint8_t, 3> kGetterSig = {0x48, 0x8B, 0x05};
    const std::uintptr_t at = base + game::kPlayerGetterRva;
    if (!check_bytes(at, kGetterSig.data(), kGetterSig.size()))
        return std::nullopt;
    using GetterFn = std::uintptr_t (*)();
    return readable_ptr(reinterpret_cast<GetterFn>(at)());
}

std::optional<Pose> pose(std::uintptr_t base) noexcept
{
    if (!player(base))
        return std::nullopt;
    const auto ped = ped_of(base);
    if (!ped)
        return std::nullopt;
    const auto skel = load_skeleton(base, *ped);
    if (!skel)
        return std::nullopt;
    const auto head_bone = bone_world(base, *skel, "skel_head");
    if (!head_bone)
        return std::nullopt;
    const auto root_bone = bone_world(base, *skel, "skel_root");
    if (!root_bone)
        return std::nullopt;
    const Vec3 root_forward = qrot(root_bone->quat, Vec3{0.0f, 1.0f, 0.0f});
    const auto forward = normalize(Vec3{root_forward.x, root_forward.y, 0.0f});
    if (!forward)
        return std::nullopt;
    return Pose{head_bone->pos, *forward};
}

std::optional<Vec3> camera_position(std::uintptr_t player_ptr) noexcept
{
    std::array<std::uint8_t, 16> raw{};
    if (!mem::read_bytes(player_ptr + game::kPlayerCamMatrix + game::kFramePositionOffset,
                         raw.data(), raw.size())) {
        return std::nullopt;
    }
    return decode_position(raw);
}

std::optional<float> camera_fov(std::uintptr_t player_ptr) noexcept
{
    return mem::read_f32(player_ptr + game::kPlayerCamFov);
}

std::optional<CameraAxes> camera_axes(std::uintptr_t base, std::uintptr_t player_ptr) noexcept
{
    const auto camera = camera_view(base, player_ptr);
    if (!camera.view)
        return std::nullopt;
    const auto& forward = camera.view->rows[1];
    const float down =
        static_cast<float>(std::asin(std::fmin(std::fmax(-static_cast<double>(forward[2]), -1.0),
                                              1.0)));
    const float horizontal = std::hypot(forward[0], forward[1]);
    std::optional<Vec3> heading;
    if (horizontal > 0.1f)
        heading = Vec3{forward[0] / horizontal, forward[1] / horizontal, 0.0f};
    return CameraAxes{heading, down};
}

void log_probe(std::uintptr_t base, std::string_view why, std::uintptr_t final_frame,
               std::string_view look_context, std::optional<Vec3> override_pos) noexcept
{
    const auto player_ptr = player(base);
    if (!player_ptr) {
        logging::writef(VISE_LOG_INFO, "head probe (%.*s): no player object",
                        static_cast<int>(why.size()), why.data());
        return;
    }
    const auto ped = ped_of(base);
    if (!ped) {
        logging::writef(VISE_LOG_INFO, "head probe (%.*s): player %llx; no player ped",
                        static_cast<int>(why.size()), why.data(),
                        static_cast<unsigned long long>(*player_ptr));
        return;
    }
    const auto skel = load_skeleton(base, *ped);
    if (!skel) {
        logging::writef(VISE_LOG_INFO, "head probe (%.*s): player %llx ped %llx; no skeleton",
                        static_cast<int>(why.size()), why.data(),
                        static_cast<unsigned long long>(*player_ptr),
                        static_cast<unsigned long long>(*ped));
        return;
    }
    const auto head_bone = bone_world(base, *skel, "skel_head");
    if (!head_bone) {
        logging::writef(VISE_LOG_INFO,
                        "head probe (%.*s): skel %llx (%u bones); no head bone",
                        static_cast<int>(why.size()), why.data(),
                        static_cast<unsigned long long>(skel->obj), skel->count);
        return;
    }
    const auto camera = camera_view(base, *player_ptr);
    float coord[4] = {};
    float rot[4] = {};
    float fov = 0.0f;
    camera_pose(base, camera.view.has_value(), coord, rot, &fov);
    const Vec3 cam{coord[0], coord[1], coord[2]};
    const float dist = distance(head_bone->pos, cam);
    if (camera.view) {
        const auto& forward = camera.view->rows[1];
        const double down =
            std::asin(std::fmin(std::fmax(-static_cast<double>(forward[2]), -1.0), 1.0)) *
            180.0 / 3.14159265358979323846;
        logging::writef(
            VISE_LOG_INFO,
            "head probe (%.*s): head (%.3f, %.3f, %.3f); camera (%.3f, %.3f, %.3f) forward (%.3f, %.3f, %.3f) down %+.1f fov %.1f; head->cam %.3f",
            static_cast<int>(why.size()), why.data(), static_cast<double>(head_bone->pos.x),
            static_cast<double>(head_bone->pos.y), static_cast<double>(head_bone->pos.z),
            static_cast<double>(cam.x), static_cast<double>(cam.y), static_cast<double>(cam.z),
            static_cast<double>(forward[0]), static_cast<double>(forward[1]),
            static_cast<double>(forward[2]), down, static_cast<double>(fov),
            static_cast<double>(dist));
    } else {
        logging::writef(
            VISE_LOG_INFO,
            "head probe (%.*s): head (%.3f, %.3f, %.3f); camera %llx not readable; coord (%.3f, %.3f, %.3f) fov %.1f; head->cam %.3f",
            static_cast<int>(why.size()), why.data(), static_cast<double>(head_bone->pos.x),
            static_cast<double>(head_bone->pos.y), static_cast<double>(head_bone->pos.z),
            static_cast<unsigned long long>(camera.camera), static_cast<double>(cam.x),
            static_cast<double>(cam.y), static_cast<double>(cam.z), static_cast<double>(fov),
            static_cast<double>(dist));
    }

    if (final_frame == 0u)
        return;
    std::array<std::uint8_t, 0x40> raw{};
    if (!mem::read_bytes(final_frame, raw.data(), raw.size())) {
        logging::write(VISE_LOG_INFO, "head probe: final frame unreadable");
        return;
    }
    auto read_f = [&](std::size_t offset) noexcept {
        std::uint32_t bits = static_cast<std::uint32_t>(raw[offset]) |
                             (static_cast<std::uint32_t>(raw[offset + 1]) << 8u) |
                             (static_cast<std::uint32_t>(raw[offset + 2]) << 16u) |
                             (static_cast<std::uint32_t>(raw[offset + 3]) << 24u);
        float value = 0.0f;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    };
    const Vec3 forward{read_f(0x10), read_f(0x14), read_f(0x18)};
    const double down =
        std::asin(std::fmin(std::fmax(-static_cast<double>(forward.z), -1.0), 1.0)) * 180.0 /
        3.14159265358979323846;
    std::array<std::uint8_t, 16> packed{};
    std::memcpy(packed.data(), raw.data() + 0x30, packed.size());
    const auto shown_pos = decode_position(packed);
    char shown[96];
    if (shown_pos) {
        std::snprintf(shown, sizeof(shown), "(%.3f, %.3f, %.3f)", static_cast<double>(shown_pos->x),
                      static_cast<double>(shown_pos->y), static_cast<double>(shown_pos->z));
    } else {
        std::snprintf(shown, sizeof(shown), "<bad>");
    }
    if (override_pos) {
        logging::writef(
            VISE_LOG_INFO,
            "head probe: final frame pos %s override (%.3f, %.3f, %.3f) forward (%.3f, %.3f, %.3f) down %.1f; look %s",
            shown, static_cast<double>(override_pos->x), static_cast<double>(override_pos->y),
            static_cast<double>(override_pos->z), static_cast<double>(forward.x),
            static_cast<double>(forward.y), static_cast<double>(forward.z), down,
            look_name(look_context));
    } else {
        logging::writef(
            VISE_LOG_INFO,
            "head probe: final frame pos %s override off forward (%.3f, %.3f, %.3f) down %.1f; look %s",
            shown, static_cast<double>(forward.x), static_cast<double>(forward.y),
            static_cast<double>(forward.z), down, look_name(look_context));
    }
}

} // namespace fp::head
