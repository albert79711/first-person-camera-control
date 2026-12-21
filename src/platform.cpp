#include "platform.hpp"

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <Windows.h>
#endif

#include <array>

namespace fp::platform {

std::filesystem::path module_directory(const void* address) noexcept
{
#ifdef _WIN32
    HMODULE module = nullptr;
    if (::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                 GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                             reinterpret_cast<LPCWSTR>(address), &module) == 0 ||
        module == nullptr) {
        return {};
    }
    std::array<wchar_t, 4096> path{};
    const DWORD len = ::GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    if (len == 0 || len >= path.size())
        return {};
    return std::filesystem::path(std::wstring_view(path.data(), len)).parent_path();
#else
    (void)address;
    return {};
#endif
}

} // namespace fp::platform
