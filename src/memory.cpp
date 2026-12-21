#include "memory.hpp"

#include <cstring>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <Windows.h>
#endif

namespace fp::mem {

#ifdef _WIN32
namespace {

bool writable_range(std::uintptr_t address, std::size_t length) noexcept
{
    if (address < 0x10000u || length == 0u)
        return length == 0u;
    if (address > (UINTPTR_MAX - length))
        return false;
    const std::uintptr_t end = address + length;
    std::uintptr_t cursor = address;
    while (cursor < end) {
        MEMORY_BASIC_INFORMATION info{};
        if (::VirtualQuery(reinterpret_cast<const void*>(cursor), &info, sizeof(info)) == 0)
            return false;
        if (info.State != MEM_COMMIT)
            return false;
        if ((info.Protect & (PAGE_NOACCESS | PAGE_GUARD)) != 0u)
            return false;
        const DWORD writable =
            PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
        if ((info.Protect & writable) == 0u)
            return false;
        const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
        const std::uintptr_t region_end =
            info.RegionSize > (UINTPTR_MAX - base) ? UINTPTR_MAX : base + info.RegionSize;
        if (region_end <= cursor)
            return false;
        cursor = region_end;
    }
    return true;
}

} // namespace
#endif

bool read_bytes(std::uintptr_t address, void* out, std::size_t length) noexcept
{
    if (address < 0x10000u || out == nullptr || length == 0u)
        return false;
#ifdef _WIN32
    SIZE_T read = 0;
    const BOOL ok = ::ReadProcessMemory(::GetCurrentProcess(),
                                        reinterpret_cast<const void*>(address), out, length, &read);
    return ok != FALSE && read == length;
#else
    (void)out;
    (void)length;
    return false;
#endif
}

bool write_bytes(std::uintptr_t address, const void* data, std::size_t length) noexcept
{
    if (address < 0x10000u || (data == nullptr && length != 0u))
        return false;
    if (length == 0u)
        return true;
#ifdef _WIN32
    if (!writable_range(address, length))
        return false;
    std::memcpy(reinterpret_cast<void*>(address), data, length);
    return true;
#else
    (void)data;
    return false;
#endif
}

std::optional<std::uint8_t> read_u8(std::uintptr_t address) noexcept
{
    std::uint8_t value = 0;
    if (!read_bytes(address, &value, sizeof(value)))
        return std::nullopt;
    return value;
}

std::optional<std::uint16_t> read_u16(std::uintptr_t address) noexcept
{
    std::uint16_t value = 0;
    if (!read_bytes(address, &value, sizeof(value)))
        return std::nullopt;
    return value;
}

std::optional<std::uint32_t> read_u32(std::uintptr_t address) noexcept
{
    std::uint32_t value = 0;
    if (!read_bytes(address, &value, sizeof(value)))
        return std::nullopt;
    return value;
}

std::optional<std::uint64_t> read_u64(std::uintptr_t address) noexcept
{
    std::uint64_t value = 0;
    if (!read_bytes(address, &value, sizeof(value)))
        return std::nullopt;
    return value;
}

std::optional<float> read_f32(std::uintptr_t address) noexcept
{
    std::uint32_t bits = 0;
    if (!read_bytes(address, &bits, sizeof(bits)))
        return std::nullopt;
    float value = 0.0f;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

bool write_u32(std::uintptr_t address, std::uint32_t value) noexcept
{
    return write_bytes(address, &value, sizeof(value));
}

bool write_i32(std::uintptr_t address, std::int32_t value) noexcept
{
    return write_bytes(address, &value, sizeof(value));
}

bool write_f32(std::uintptr_t address, float value) noexcept
{
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    return write_u32(address, bits);
}

} // namespace fp::mem
