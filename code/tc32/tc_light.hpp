// ============================================================================
// OpenTS truecolor32 - lighting scale table ("lighting as a multiplier") and the
// house ramp, plus the per-pixel shade function shared by the scalar and AVX2
// blitters. Header only, no engine dependencies.
//
// The maths here is a verbatim port of:
//   LightConvertClass::Apply_Tint   (lightcon.cpp)  -> per level factors
//   Adjust_Color / Scale_Channel    (colorops.cpp)  -> min(255, (c*scale)>>16)
//   _Format565                      (colorops.cpp)  -> truncating 565 pack
// so a sprite converted from a palette draws bit-identically (dither off).
// ============================================================================
#pragma once

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <vector>

namespace tc32 {

constexpr int kNormalLight = 1000;  // sun.h NORMAL_LIGHT

struct TcTexel {  // runtime sprite pixel, 8 bytes (DESIGN 2.2)
    uint8_t r, g, b, a;
    uint8_t accent;    // 0..255 house ramp strength
    uint8_t emissive;  // 0..255 tint immunity (see DESIGN 2.2): scale = lerp(tint scale, intensity scale, e)
    uint8_t pad0, pad1;
};
static_assert(sizeof(TcTexel) == 8, "TcTexel must be 8 bytes");

struct TcLightScale {
    uint32_t r, g, b;  // 16.16 factors for tinted pixels (interp_red/green/blue)
    uint32_t i;        // 16.16 factor for tint-immune pixels (interp_intensity)
};

// Per-converter lighting data. Lives on LightConvertClass (patched copy in engine_copy\patched).
// Contract: callers should mutate scales/ramp_lut only through BuildFromSteps/BuildFromTint/
// SetRampFromIndices16 (or call Touch() after direct edits) so GPU upload caches observe the change.
struct TcLight {
    std::vector<TcLightScale> scales;  // one entry per intensity level
    uint8_t ramp[16][3] = {};          // ramp[p]: p = 0 darkest (palette index 31) .. 15 lightest (index 16)
    uint8_t ramp_lut[256][3] = {};     // by luma Y
    uint64_t generation = 0;           // monotonic non-zero token bumped by BuildFromSteps / SetRampFromIndices16 / Touch

    static uint64_t NextGeneration() {
        static std::atomic<uint64_t> counter{1};
        return counter.fetch_add(1, std::memory_order_relaxed);
    }

    void Touch() { generation = NextGeneration(); }

    int Levels() const { return (int)scales.size(); }

    // Port of the loop in LightConvertClass::Apply_Tint. red_step etc. are exactly the
    // values that function computes: (int)(NORMAL_LIGHT*tint * (65536.0/(NORMAL_LIGHT*NORMAL_LIGHT))).
    void BuildFromSteps(int levels, int red_step, int green_step, int blue_step) {
        scales.assign(levels > 0 ? levels : 0, TcLightScale());
        generation = NextGeneration();
        if (levels < 1) return;
        int level_count = levels - 1;
        int max_level = std::max(30 * levels / 200 - 1, 0);
        max_level = std::min(max_level, level_count >> 1);
        int intensity_accum = 0, red_accum = 0, green_accum = 0, blue_accum = 0;
        for (int level = 0; level <= levels - 1; level++) {
            int ir, ig, ib, ii;
            if (levels > 1) {
                ir = red_accum / level_count;
                ig = green_accum / level_count;
                ib = blue_accum / level_count;
                ii = (level > max_level) ? 0x10000 : (max_level ? intensity_accum / max_level : 0x10000);
            } else {
                ir = red_step; ig = green_step; ib = blue_step; ii = 0x10000;
            }
            scales[level] = {(uint32_t)ir, (uint32_t)ig, (uint32_t)ib, (uint32_t)ii};
            red_accum += 2 * red_step;
            green_accum += 2 * green_step;
            blue_accum += 2 * blue_step;
            intensity_accum += 0x10000;
        }
    }

    void BuildFromTint(int levels, int red_tint, int green_tint, int blue_tint) {
        auto step = [](int tint) { return (int)((double)(kNormalLight * tint) * (65536.0 / (double)(kNormalLight * kNormalLight))); };
        BuildFromSteps(levels, step(red_tint), step(green_tint), step(blue_tint));
    }

    // House ramp from palette entries 16..31 (index order). Accent grey Y = 17*p picks ramp[p],
    // where p = 15 - (index-16): index 16 is the lightest end, index 31 the darkest.
    void SetRampFromIndices16(const uint8_t colors16[16][3]) {
        for (int k = 0; k < 16; ++k) std::memcpy(ramp[15 - k], colors16[k], 3);
        for (int y = 0; y < 256; ++y) {
            int pos = y * 15, i = pos / 255, f = pos % 255;
            for (int c = 0; c < 3; ++c)
                ramp_lut[y][c] = (i >= 15) ? ramp[15][c] : (uint8_t)((ramp[i][c] * (255 - f) + ramp[i + 1][c] * f + 127) / 255);
        }
        generation = NextGeneration();
    }
};

inline int TcLuma(int r, int g, int b) { return (299 * r + 587 * g + 114 * b) / 1000; }

// Ordered 4x4 Bayer thresholds 0..15.
constexpr uint8_t kBayer4[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

// Exact ordered dither for the 565 destination: r5 = floor(v*31/255 + (bayer+0.5)/16), same for g6 with 63.
// Unbiased against the way the display expands 5/6-bit channels (v5/31*255), unlike add-then-truncate.
struct DitherTables {
    static constexpr int kRow = 260;  // 256 + 4 pad so a 4-byte gather at index 255 stays inside the table
    uint8_t r5[16 * kRow + 4] = {}, g6[16 * kRow + 4] = {};
    DitherTables() {
        for (int b = 0; b < 16; ++b)
            for (int v = 0; v < 256; ++v) {
                int a = (v * 992 + 510 * b + 255) / 8160, c = (v * 2016 + 510 * b + 255) / 8160;
                r5[b * kRow + v] = (uint8_t)(a > 31 ? 31 : a);
                g6[b * kRow + v] = (uint8_t)(c > 63 ? 63 : c);
            }
    }
};
inline const DitherTables& Dither() { static const DitherTables t; return t; }

inline uint16_t Pack565(uint32_t r, uint32_t g, uint32_t b) {  // _Format565, truncating
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | ((b & 0xF8) >> 3));
}

// Colour of a texel before lighting: applies the accent ramp.
inline void TcBaseColor(const TcTexel& t, const TcLight& L, int& r, int& g, int& b) {
    r = t.r; g = t.g; b = t.b;
    if (t.accent) {
        const uint8_t* h = L.ramp_lut[TcLuma(r, g, b)];
        int a = t.accent;
        r = (r * (255 - a) + h[0] * a + 127) / 255;
        g = (g * (255 - a) + h[1] * a + 127) / 255;
        b = (b * (255 - a) + h[2] * a + 127) / 255;
    }
}

// bayer: 0..15 threshold or -1 for no dither.
inline uint16_t TcShade(const TcTexel& t, const TcLight& L, int band, int bayer) {
    int r, g, b;
    TcBaseColor(t, L, r, g, b);
    const TcLightScale& s = L.scales[band];
    uint32_t sr = s.r, sg = s.g, sb = s.b;
    if (t.emissive) {
        uint32_t e = t.emissive;
        sr = (sr * (255 - e) + s.i * e + 127) / 255;
        sg = (sg * (255 - e) + s.i * e + 127) / 255;
        sb = (sb * (255 - e) + s.i * e + 127) / 255;
    }
    uint32_t orr = ((uint32_t)r * sr) >> 16, og = ((uint32_t)g * sg) >> 16, ob = ((uint32_t)b * sb) >> 16;
    orr = orr > 255 ? 255 : orr; og = og > 255 ? 255 : og; ob = ob > 255 ? 255 : ob;
    if (bayer >= 0) {
        const DitherTables& dt = Dither();
        return (uint16_t)((dt.r5[bayer * DitherTables::kRow + orr] << 11) | (dt.g6[bayer * DitherTables::kRow + og] << 5) | dt.r5[bayer * DitherTables::kRow + ob]);
    }
    return Pack565(orr, og, ob);
}

}  // namespace tc32

