#pragma once

// Three-tone shading and the ink, shared by the art.

#include <cstdint>

#include "gfx/image.h"

namespace kara::art {

constexpr uint32_t kInk = opaque(0x1E1619);  // outlines
constexpr uint32_t kWhite = opaque(0xFFFFFF);
const Vec kLight{-0.45f, -0.89f};  // toward the light: up and to the left

struct Ramp {
    uint32_t hi = 0, base = 0, lo = 0;
};

inline Ramp rampOf(uint32_t base, float hi = 1.16f, float lo = 0.76f) { return Ramp{shade(base, hi), base, shade(base, lo)}; }

}  // namespace kara::art
