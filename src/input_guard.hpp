#pragma once

#include <cstdint>
#include <string>

namespace fp::input_guard {

// Hides the mod's toggle/menu keys from the title's keyboard reads (the host exe's IAT for
// user32!GetAsyncKeyState and user32!GetRawInputData), chaining to the previous pointers.
std::string install(std::uint16_t toggle_key);
void set_menu_open(bool open) noexcept;
void uninstall() noexcept;

} // namespace fp::input_guard
