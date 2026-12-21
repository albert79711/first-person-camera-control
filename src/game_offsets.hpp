#pragma once

// Game build 1.0.2.1 (Xbox Series, PC runtime image) offsets and signatures.
// Every site is verified against expected bytes before a hook is installed.

#include <array>
#include <cstddef>
#include <cstdint>

namespace fp::game {

constexpr std::uint64_t kImageBaseExpected = 0x140000000ull; // preferred; runtimes may relocate
constexpr std::uint16_t kTitleMachine = 0x8664u;
constexpr std::uint32_t kTitleTimestamp = 0x6AF783D4u; // 1794606036
constexpr std::uint32_t kTitleSizeOfImage = 0x0B06D000u;

// Camera component update (vtable slot 5) and its view-mode switch fields.
constexpr std::uintptr_t kComponentUpdateRva = 0x042240E0u;
constexpr std::uintptr_t kComponentVtableRva = 0x065B7D70u;
constexpr std::uintptr_t kViewSwitchRva = 0x00AA00F0u;
constexpr std::uintptr_t kViewSwitchCallSiteRva = 0x04224457u;

constexpr std::size_t kOffMode = 0x98;
constexpr std::size_t kOffPrev = 0x9C;
constexpr std::size_t kOffOverride = 0xA4;
constexpr std::size_t kOffRequest = 0xA8;
constexpr std::int32_t kFirstPersonMode = 2;
constexpr std::int32_t kThirdPersonMode = 0;

// First bytes of the component update entry. The first 8 bytes cover the
// instructions VISE relocates when it patches the function entry.
constexpr std::array<std::uint8_t, 16> kComponentUpdateExpected = {
    0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x68,
    0x8A, 0x05, 0x15, 0x10, 0x72, 0x06, 0x48, 0x89,
};

// Camera frame copy routine (final rendered frame): copy(dst /*rcx*/, src /*rdx*/).
constexpr std::uintptr_t kFrameCopyRva = 0x053AF8B0u;
constexpr std::array<std::uint8_t, 16> kFrameCopyExpected = {
    0x48, 0x83, 0xEC, 0x78, 0xC5, 0x78, 0x29, 0x64,
    0x24, 0x60, 0xC5, 0x78, 0x29, 0x5C, 0x24, 0x50,
};

// Final rendered frame object: the FOV getter reads its +0x50 field.
constexpr std::uintptr_t kFinalFovGetterRva = 0x053D3CD0u;
constexpr std::array<std::uint8_t, 9> kFinalFovGetterExpected = {
    0xC5, 0xFA, 0x10, 0x05, 0xB8, 0x92, 0xC5, 0x04, 0xC3,
};
constexpr std::uintptr_t kFinalFovGlobalRva = 0x0A02CF90u;
constexpr std::size_t kFrameFovOffset = 0x50;
constexpr std::size_t kFramePositionOffset = 0x30;
constexpr std::uintptr_t kFinalFrameRva = kFinalFovGlobalRva - kFrameFovOffset;

// Player, skeleton and camera read-only helpers used by the follow correction.
constexpr std::uintptr_t kPlayerGetterRva = 0x05073C10u;
constexpr std::uintptr_t kPlayerPedHelperRva = 0x05172940u;
constexpr std::uintptr_t kEntityResolveRva = 0x0526E340u;
constexpr std::uintptr_t kBoneIndexRva = 0x000746E0u;
constexpr std::uintptr_t kWorldPosRva = 0x04FB4F10u;
constexpr std::uintptr_t kWorldRotRva = 0x05129280u;
constexpr std::uintptr_t kGameplayCamCoordRva = 0x05DAD6B0u;
constexpr std::uintptr_t kGameplayCamFovRva = 0x03CE2080u;
constexpr std::uintptr_t kGameplayCamRotRva = 0x03CE1FF0u;

constexpr std::size_t kPlayerCamera = 0x238;
constexpr std::size_t kPlayerCamMatrix = 0x180;
constexpr std::size_t kPlayerCamFov = 0x1D0;
constexpr std::size_t kCameraFlags = 0x29C;
constexpr std::size_t kCameraViewA = 0x20;
constexpr std::size_t kCameraViewB = 0xD0;

constexpr std::size_t kSkelGetterSlot = 0xA8;
constexpr std::size_t kSkelBuf = 0x00;
constexpr std::size_t kSkelN0 = 0x1D0;
constexpr std::size_t kSkelCount = 0x1D4;
constexpr std::size_t kSkelSlots = 0x1D8;
constexpr std::size_t kTransformSize = 48;

// Ped component table (the seat the title records for the local ped).
constexpr std::uintptr_t kLocalPlayerRva = 0x0AB56E38u;
constexpr std::uintptr_t kPedCompStrideRva = 0x0ABBEECCu;
constexpr std::uintptr_t kPedCompMapRva = 0x0ABBEED8u;
constexpr std::uintptr_t kPedCompPoolsRva = 0x0ABBEEE8u;
constexpr std::uintptr_t kPedCompVehicleId = 0x47u;
constexpr std::uintptr_t kPedCompVehicleAltId = 0x46u;
constexpr std::uint32_t kPedInVehicleBit = 0x20u;
constexpr std::uint8_t kEntityTypePed = 3u;
constexpr std::uint8_t kEntityTypeVehicle = 2u;
constexpr std::uint32_t kInvalidHandleIdx = 0x0001FFFFu;
constexpr std::uint32_t kPedHandleType = 0x003E0000u;
constexpr std::uint32_t kPedHandlePed = 0x00060000u;

} // namespace fp::game
