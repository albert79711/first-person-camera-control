#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace fp::mem {

bool read_bytes(std::uintptr_t address, void* out, std::size_t length) noexcept;
bool write_bytes(std::uintptr_t address, const void* data, std::size_t length) noexcept;

std::optional<std::uint8_t> read_u8(std::uintptr_t address) noexcept;
std::optional<std::uint16_t> read_u16(std::uintptr_t address) noexcept;
std::optional<std::uint32_t> read_u32(std::uintptr_t address) noexcept;
std::optional<std::uint64_t> read_u64(std::uintptr_t address) noexcept;
std::optional<float> read_f32(std::uintptr_t address) noexcept;

bool write_u32(std::uintptr_t address, std::uint32_t value) noexcept;
bool write_i32(std::uintptr_t address, std::int32_t value) noexcept;
bool write_f32(std::uintptr_t address, float value) noexcept;

template <std::size_t N>
bool read_array(std::uintptr_t address, std::array<std::uint8_t, N>& out) noexcept
{
    return read_bytes(address, out.data(), out.size());
}

} // namespace fp::mem
