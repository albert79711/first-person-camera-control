#include "vehicle.hpp"

#include "game_offsets.hpp"
#include "memory.hpp"

#include <cstdint>
#include <optional>

namespace fp::vehicle {
namespace {

bool ptr_ok(std::uintptr_t at) noexcept
{
    return at >= 0x10000u && (at >> 47u) == 0u && (at & 3u) == 0u;
}

bool ptr_ok_u16(std::uintptr_t at) noexcept
{
    return at >= 0x10000u && (at >> 47u) == 0u && (at & 1u) == 0u;
}

struct CompLookup {
    enum class State { Error, None, Found };
    State state = State::Error;
    std::uintptr_t comp = 0;
};

CompLookup ped_comp(std::uintptr_t base, std::uint32_t handle, std::size_t comp_id) noexcept
{
    using game::kInvalidHandleIdx;
    using game::kPedHandlePed;
    using game::kPedHandleType;
    if ((handle & kPedHandleType) != kPedHandlePed)
        return {CompLookup::State::None, 0};
    const std::uint32_t idx = handle & kInvalidHandleIdx;
    if (idx == kInvalidHandleIdx)
        return {CompLookup::State::None, 0};

    const auto stride_value = mem::read_u32(base + game::kPedCompStrideRva);
    if (!stride_value)
        return {};
    const std::size_t stride = static_cast<std::size_t>(*stride_value);
    const auto map_value = mem::read_u64(base + game::kPedCompMapRva);
    const auto pools_value = mem::read_u64(base + game::kPedCompPoolsRva);
    if (!map_value || !pools_value)
        return {};
    const std::uintptr_t map = static_cast<std::uintptr_t>(*map_value);
    const std::uintptr_t pools = static_cast<std::uintptr_t>(*pools_value);
    if (stride < 1u || stride > 512u || comp_id >= stride || !ptr_ok_u16(map) || !ptr_ok(pools))
        return {};

    const std::uintptr_t idx_u = static_cast<std::uintptr_t>(idx);
    // All AddressSanitizer-safe overflow checks matching the returned failure path.
    if (idx_u > (UINTPTR_MAX / 2u) / stride)
        return {};
    const std::uintptr_t at =
        map + (idx_u * stride + comp_id) * static_cast<std::uintptr_t>(2u);
    const auto slot = mem::read_u16(at);
    if (!slot)
        return {};
    if (*slot == 0xFFFFu)
        return {CompLookup::State::None, 0};

    const std::uintptr_t pair = pools + comp_id * 16u;
    const auto pool_base_value = mem::read_u64(pair);
    const auto elem_size_value = mem::read_u64(pair + 8u);
    if (!pool_base_value || !elem_size_value)
        return {};
    const std::uintptr_t pool_base = static_cast<std::uintptr_t>(*pool_base_value);
    const std::uintptr_t elem_size = static_cast<std::uintptr_t>(*elem_size_value);
    if (!ptr_ok(pool_base) || elem_size < 1u || elem_size > 0x40000u)
        return {};
    if (static_cast<std::uintptr_t>(*slot) > (UINTPTR_MAX - pool_base) / elem_size)
        return {};
    const std::uintptr_t comp = pool_base + static_cast<std::uintptr_t>(*slot) * elem_size;
    if (!ptr_ok(comp))
        return {};
    return {CompLookup::State::Found, comp};
}

std::optional<bool> vehicle_at(std::uintptr_t comp, std::size_t flags_at, std::size_t veh_at,
                               std::uint32_t flags_mask) noexcept
{
    const auto flags = mem::read_u32(comp + flags_at);
    if (!flags)
        return std::nullopt;
    if ((*flags & flags_mask) == 0u)
        return false;
    const auto veh_value = mem::read_u64(comp + veh_at);
    if (!veh_value)
        return std::nullopt;
    const std::uintptr_t veh = static_cast<std::uintptr_t>(*veh_value);
    const auto type = ptr_ok(veh) ? mem::read_u8(veh + 0x30u) : std::nullopt;
    return ptr_ok(veh) && type && *type == game::kEntityTypeVehicle;
}

} // namespace

std::optional<bool> in_vehicle(std::uintptr_t base) noexcept
{
    const auto player_value = mem::read_u64(base + game::kLocalPlayerRva);
    if (!player_value)
        return std::nullopt;
    const std::uintptr_t player = static_cast<std::uintptr_t>(*player_value);
    if (!ptr_ok(player))
        return std::nullopt;
    const auto type = mem::read_u8(player + 0x30u);
    if (!type || *type != game::kEntityTypePed)
        return std::nullopt;
    const auto handle_value = mem::read_u32(player + 0x9Cu);
    if (!handle_value)
        return std::nullopt;
    const std::uint32_t handle = *handle_value;

    const CompLookup primary = ped_comp(base, handle, game::kPedCompVehicleId);
    if (primary.state == CompLookup::State::Found) {
        const auto result = vehicle_at(primary.comp, 0x10u, 0x898u, game::kPedInVehicleBit);
        if (!result)
            return std::nullopt;
        if (*result)
            return true;
    }
    const CompLookup alternate = ped_comp(base, handle, game::kPedCompVehicleAltId);
    if (alternate.state == CompLookup::State::Found) {
        const auto result = vehicle_at(alternate.comp, 0xDB2u, 0xDA0u, 1u);
        if (!result)
            return std::nullopt;
        if (*result)
            return true;
    }
    if (primary.state != CompLookup::State::Error &&
        alternate.state != CompLookup::State::Error) {
        return false;
    }
    return std::nullopt;
}

} // namespace fp::vehicle
