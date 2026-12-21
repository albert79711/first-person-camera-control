#pragma once

#include "look.hpp"
#include "settings.hpp"

#include <first_person/math.hpp>

#include <cstdint>
#include <optional>

namespace fp {

class Frame;

// Optional head-follow camera position. Keeps its own head-relative offset so the title's
// per-frame recompute cannot undo the lerp.
class Follow {
public:
    void reset(Frame& frame) noexcept;
    void tick(std::uintptr_t base, float dt, const Settings& settings, const Look& look,
              Frame& frame) noexcept;

private:
    std::optional<Vec3> offset_;
};

} // namespace fp
