// ============================================================================
// OpenTS truecolor32 - which of several looks of one SHP an object wears.
// NAME.TC32 is look 0; NAME_2.TC32 to NAME_9.TC32 beside it are further looks.
// Header only, no engine dependencies.
// ============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <utility>

namespace tc32 {

constexpr int kMaxLooks = 9;

inline uint32_t LookMix(uint32_t v) {
    v ^= v >> 16; v *= 0x7feb352du;
    v ^= v >> 15; v *= 0x846ca68bu;
    v ^= v >> 16;
    return v;
}

// The look, 0 .. count - 1, of the object with this number. Every run of count numbers holds each look once, in an
// order of its own, so objects made one after the other seldom look the same.
inline int LookOf(uint32_t object, int count) {
    if (count <= 1) return 0;
    if (count > kMaxLooks) count = kMaxLooks;
    const uint32_t group = object / (uint32_t)count;
    const int slot = (int)(object % (uint32_t)count);
    int order[kMaxLooks];
    for (int i = 0; i < count; ++i) order[i] = i;
    uint32_t mix = LookMix(group + 0x9e3779b9u);
    for (int i = count - 1; i > 0; --i) {
        std::swap(order[i], order[mix % (uint32_t)(i + 1)]);
        mix = LookMix(mix + 0x9e3779b9u);
    }
    return order[slot];
}

// "DOGGIE" -> "DOGGIE.TC32" for look 0, "DOGGIE_2.TC32" for look 1.
inline std::string LookFile(const std::string& stem, int look) {
    return look == 0 ? stem + ".TC32" : stem + "_" + std::to_string(look + 1) + ".TC32";
}

}  // namespace tc32
