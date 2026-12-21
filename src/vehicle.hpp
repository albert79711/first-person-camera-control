#pragma once

#include <cstdint>
#include <optional>

namespace fp::vehicle {

// Whether the local ped is in a vehicle, read from the ped's vehicle component.
// std::nullopt means the state could not be read this tick.
[[nodiscard]] std::optional<bool> in_vehicle(std::uintptr_t base) noexcept;

} // namespace fp::vehicle
