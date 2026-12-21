#pragma once

#include <filesystem>

namespace fp::platform {

// Directory of the module containing `address` (the plugin's own .asi/.so).
[[nodiscard]] std::filesystem::path module_directory(const void* address) noexcept;

} // namespace fp::platform
