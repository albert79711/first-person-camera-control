#include "input_guard.hpp"

#include <atomic>
#include <cstdint>
#include <cstring>
#include <optional>
#include <string>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <Windows.h>
#endif

namespace fp::input_guard {
namespace {

std::atomic<std::uint16_t> g_toggle_key{0u};
std::atomic<bool> g_menu_open{false};

#ifdef _WIN32
constexpr int kVkUp = 0x26;
constexpr int kVkDown = 0x28;
constexpr int kVkLeft = 0x25;
constexpr int kVkRight = 0x27;
constexpr int kVkReturn = 0x0D;
constexpr int kVkEscape = 0x1B;
constexpr int kVkBack = 0x08;
constexpr int kVkPrior = 0x21;
constexpr int kVkNext = 0x22;
std::atomic<std::uintptr_t> g_real_async{0u};
std::atomic<std::uintptr_t> g_real_raw{0u};

struct Patch {
    std::uintptr_t slot = 0;
    std::uintptr_t original = 0;
    std::uintptr_t replacement = 0;
    bool patched = false;
};
Patch g_async_patch{};
Patch g_raw_patch{};

bool is_mod_key(int vk) noexcept
{
    const std::uint16_t toggle = g_toggle_key.load(std::memory_order_relaxed);
    if (toggle != 0u && vk == static_cast<int>(toggle))
        return true;
    if (!g_menu_open.load(std::memory_order_relaxed))
        return false;
    switch (vk) {
    case kVkUp:
    case kVkDown:
    case kVkLeft:
    case kVkRight:
    case kVkReturn:
    case kVkEscape:
    case kVkBack:
    case kVkPrior:
    case kVkNext:
        return true;
    default:
        return false;
    }
}

short WINAPI async_key_state(int vk)
{
    if (is_mod_key(vk))
        return 0;
    const std::uintptr_t real = g_real_async.load(std::memory_order_relaxed);
    if (real == 0u)
        return 0;
    using Fn = short(WINAPI*)(int);
    return reinterpret_cast<Fn>(real)(vk);
}

std::uint32_t WINAPI raw_input_data(void* input, std::uint32_t command, void* data,
                                    std::uint32_t* size, std::uint32_t header)
{
    const std::uintptr_t real = g_real_raw.load(std::memory_order_relaxed);
    if (real == 0u)
        return static_cast<std::uint32_t>(-1);
    using Fn = std::uint32_t(WINAPI*)(void*, std::uint32_t, void*, std::uint32_t*, std::uint32_t);
    const std::uint32_t result =
        reinterpret_cast<Fn>(real)(input, command, data, size, header);
    constexpr std::uint32_t kRidInput = 0x10000003u;
    if (command == kRidInput && data != nullptr && result != static_cast<std::uint32_t>(-1) &&
        result >= 24u + 16u) {
        auto* bytes = static_cast<std::uint8_t*>(data);
        std::uint32_t kind = 0;
        std::memcpy(&kind, bytes, sizeof(kind));
        if (kind == 1u) {
            std::uint16_t vkey = 0;
            std::memcpy(&vkey, bytes + 24 + 6, sizeof(vkey));
            if (is_mod_key(static_cast<int>(vkey))) {
                const std::uint16_t none = 0xFFFFu;
                std::memcpy(bytes + 24 + 6, &none, sizeof(none));
                const std::uint16_t zero = 0u;
                std::memcpy(bytes + 24, &zero, sizeof(zero));
            }
        }
    }
    return result;
}

std::uintptr_t read_u32(std::uintptr_t at) noexcept
{
    std::uint32_t value = 0;
    std::memcpy(&value, reinterpret_cast<const void*>(at), sizeof(value));
    return value;
}

std::uintptr_t read_u64(std::uintptr_t at) noexcept
{
    std::uint64_t value = 0;
    std::memcpy(&value, reinterpret_cast<const void*>(at), sizeof(value));
    return static_cast<std::uintptr_t>(value);
}

std::string read_cstr(std::uintptr_t at)
{
    std::string out;
    for (std::size_t i = 0; i < 256; ++i) {
        char c = 0;
        std::memcpy(&c, reinterpret_cast<const void*>(at + i), 1);
        if (c == '\0')
            break;
        out.push_back(c);
    }
    return out;
}

bool iequals_ascii(const std::string& a, const char* b)
{
    if (b == nullptr)
        return false;
    std::size_t len = 0;
    while (b[len] != '\0')
        ++len;
    if (a.size() != len)
        return false;
    for (std::size_t i = 0; i < len; ++i) {
        unsigned char ca = static_cast<unsigned char>(a[i]);
        unsigned char cb = static_cast<unsigned char>(b[i]);
        if (ca >= 'A' && ca <= 'Z')
            ca = static_cast<unsigned char>(ca + ('a' - 'A'));
        if (cb >= 'A' && cb <= 'Z')
            cb = static_cast<unsigned char>(cb + ('a' - 'A'));
        if (ca != cb)
            return false;
    }
    return true;
}

std::optional<std::uintptr_t> import_slot(std::uintptr_t base, const char* dll,
                                          const char* name)
{
    const std::uintptr_t pe = base + read_u32(base + 0x3C);
    const std::uintptr_t imports = read_u32(pe + 24 + 112 + 8);
    if (imports == 0u)
        return std::nullopt;
    std::uintptr_t descriptor = base + imports;
    for (;;) {
        const std::uintptr_t names = read_u32(descriptor);
        const std::uintptr_t dll_name = read_u32(descriptor + 12);
        const std::uintptr_t iat = read_u32(descriptor + 16);
        if (dll_name == 0u)
            return std::nullopt;
        std::string module = read_cstr(base + dll_name);
        if (iequals_ascii(module, dll)) {
            const std::uintptr_t lookup = names != 0u ? names : iat;
            for (std::size_t i = 0;; ++i) {
                const std::uintptr_t entry = read_u64(base + lookup + i * 8u);
                if (entry == 0u)
                    break;
                if ((entry >> 63u) == 0u) {
                    if (read_cstr(base + entry + 2u) == name)
                        return base + iat + i * 8u;
                }
            }
        }
        descriptor += 20u;
    }
}

bool patch_slot(Patch& patch, const char* name, std::uintptr_t replacement)
{
    const std::uintptr_t module = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    if (module == 0u)
        return false;
    const auto slot = import_slot(module, "user32.dll", name);
    if (!slot)
        return false;
    const std::uintptr_t old = read_u64(*slot);
    if (old == 0u)
        return false;
    DWORD old_protect = 0;
    if (::VirtualProtect(reinterpret_cast<void*>(*slot), sizeof(void*), PAGE_READWRITE,
                         &old_protect) == 0) {
        return false;
    }
    std::memcpy(reinterpret_cast<void*>(*slot), &replacement, sizeof(replacement));
    DWORD ignored = 0;
    ::VirtualProtect(reinterpret_cast<void*>(*slot), sizeof(void*), old_protect, &ignored);
    patch.slot = *slot;
    patch.original = old;
    patch.replacement = replacement;
    patch.patched = true;
    return true;
}

void restore_slot(Patch& patch) noexcept
{
    if (!patch.patched || patch.slot == 0u)
        return;
    if (read_u64(patch.slot) == patch.replacement) {
        DWORD old_protect = 0;
        if (::VirtualProtect(reinterpret_cast<void*>(patch.slot), sizeof(void*), PAGE_READWRITE,
                             &old_protect) != 0) {
            std::memcpy(reinterpret_cast<void*>(patch.slot), &patch.original,
                        sizeof(patch.original));
            DWORD ignored = 0;
            ::VirtualProtect(reinterpret_cast<void*>(patch.slot), sizeof(void*), old_protect,
                             &ignored);
        }
    }
    patch = Patch{};
}
#endif

} // namespace

std::string install(std::uint16_t toggle_key)
{
    g_toggle_key.store(toggle_key, std::memory_order_relaxed);
    g_menu_open.store(false, std::memory_order_relaxed);
#ifdef _WIN32
    g_real_async.store(0u, std::memory_order_relaxed);
    g_real_raw.store(0u, std::memory_order_relaxed);
    // Capture the previous pointers before pointing the slots at ours.
    const std::uintptr_t module = reinterpret_cast<std::uintptr_t>(::GetModuleHandleW(nullptr));
    std::string done;
    // The wrappers read g_real_*; fill them from the real slots first.
    if (module != 0u) {
        if (const auto slot = import_slot(module, "user32.dll", "GetAsyncKeyState")) {
            g_real_async.store(read_u64(*slot), std::memory_order_relaxed);
            if (patch_slot(g_async_patch, "GetAsyncKeyState",
                           reinterpret_cast<std::uintptr_t>(&async_key_state))) {
                done = "GetAsyncKeyState";
            }
        }
        if (const auto slot = import_slot(module, "user32.dll", "GetRawInputData")) {
            g_real_raw.store(read_u64(*slot), std::memory_order_relaxed);
            if (patch_slot(g_raw_patch, "GetRawInputData",
                           reinterpret_cast<std::uintptr_t>(&raw_input_data))) {
                if (!done.empty())
                    done += ", ";
                done += "GetRawInputData";
            }
        }
    }
    if (done.empty())
        return "no keyboard imports found";
    return done;
#else
    (void)toggle_key;
    return "not Windows";
#endif
}

void set_menu_open(bool open) noexcept
{
    g_menu_open.store(open, std::memory_order_relaxed);
}

void uninstall() noexcept
{
#ifdef _WIN32
    restore_slot(g_async_patch);
    restore_slot(g_raw_patch);
    g_real_async.store(0u, std::memory_order_relaxed);
    g_real_raw.store(0u, std::memory_order_relaxed);
#endif
}

} // namespace fp::input_guard
