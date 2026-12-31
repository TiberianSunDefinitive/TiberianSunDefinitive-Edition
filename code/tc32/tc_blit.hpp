// ============================================================================
// OpenTS truecolor32 - TC32 blitters implementing the engine's own Blitter
// interface (blitter.h, copied unchanged to engine_copy\orig).
//
//   Source : TcTexel (8 bytes/pixel), one scanline per call, a == 0 is transparent.
//   Dest   : RGB565 (unsigned short), exactly like the legacy hicolour blitters.
//   Z / A  : same z_min / z_buff / a_buff / alpha_level arguments and the same
//            per-pixel pointer walk as BlitTransXlatAlpha*, BlitTransLucent*Alpha*,
//            BlitTransDarken* (blitblit.h).
//
// In the engine build define TC_WRAP_Z / TC_WRAP_A to Blit_Wrap_Z_Buffer /
// Blit_Wrap_A_Buffer before including this header (done in tc_engine_glue.cpp).
// ============================================================================
#pragma once

#include "blitter.h"
#include "tc32/tc_light.hpp"

#ifndef TC_WRAP_Z
#define TC_WRAP_Z(p) (p)
#endif
#ifndef TC_WRAP_A
#define TC_WRAP_A(p) (p)
#endif

#if defined(_M_IX86) || defined(_M_X64) || defined(__x86_64__) || defined(__i386__)
#define TC_HAVE_X86 1
#include <immintrin.h>
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#endif

namespace tc32 {

enum TcMode { TCM_NORMAL = 0, TCM_LUCENT75 = 1, TCM_LUCENT50 = 2, TCM_LUCENT25 = 3, TCM_DARKEN = 4 };
enum TcZ { TCZ_NONE = 0, TCZ_READ = 1, TCZ_READWRITE = 2 };

constexpr uint16_t kHalfMask565 = 0x7BEF;     // Build_Hicolor_Pixel(127,127,127)
constexpr uint16_t kQuarterMask565 = 0x39E7;  // Build_Hicolor_Pixel(63,63,63)

inline bool TcDetectAvx2() {
#if defined(TC_HAVE_X86) && defined(_MSC_VER)
    int r[4];
    __cpuid(r, 0);
    if (r[0] < 7) return false;
    __cpuid(r, 1);
    bool osxsave = (r[2] & (1 << 27)) != 0, avx = (r[2] & (1 << 28)) != 0;
    if (!osxsave || !avx) return false;
    if ((_xgetbv(0) & 6) != 6) return false;
    __cpuidex(r, 7, 0);
    return (r[1] & (1 << 5)) != 0;
#else
    return false;
#endif
}
inline bool TcCpuHasAvx2() {  // cpuid is slow (traps under virtualisation): detect once
    static const bool v = TcDetectAvx2();
    return v;
}

class TcSprite;

// Only accept SHAPE_REMAP when the caller supplies a true-colour version with that remap applied.
class TcRemapScope {
public:
    TcRemapScope(const void* shape, const TcSprite* sprite) : shape_(shape), sprite_(sprite), previous_(current_) {
        current_ = this;
    }
    ~TcRemapScope() { current_ = previous_; }
    TcRemapScope(const TcRemapScope&) = delete;
    TcRemapScope& operator=(const TcRemapScope&) = delete;

    static const TcSprite* For(const void* shape) {
        return current_ && current_->shape_ == shape ? current_->sprite_ : nullptr;
    }
    // A remap scope with a sprite is open, for this shape when one is given.
    static bool Active(const void* shape = nullptr) {
        return current_ != nullptr && current_->sprite_ != nullptr && (shape == nullptr || current_->shape_ == shape);
    }

private:
    const void* shape_;
    const TcSprite* sprite_;
    const TcRemapScope* previous_;
    inline static thread_local const TcRemapScope* current_ = nullptr;
};

// What the engine's flag word means for the TC path. Mirrors ConvertClass::Blitter_From_Flags priority.
struct TcDrawFlags {
    bool remap = false, predator = false, notrans = false, zwrite = false, zread = false, alpha = false, darken = false;
    bool t25 = false, t50 = false, t75 = false, zero_alpha = false, nonzero_alpha = false;
    bool alpha_write = false, alpha_write_mult = false, alpha_blend = false;
};
// Returns false when the legacy path must draw (feature not handled by the TC blitters).
// shape: the picture drawn, so a remap scope opened for another picture is not taken for this one.
inline bool TcPlanDraw(const TcDrawFlags& f, TcMode& mode, TcZ& z, bool& lit, const void* shape = nullptr) {
    if ((f.remap && !TcRemapScope::Active(shape)) || f.predator || f.notrans) return false;
    if (f.zero_alpha || f.nonzero_alpha || f.alpha_write || f.alpha_write_mult || f.alpha_blend) return false;
    int nt = (int)f.t25 + (int)f.t50 + (int)f.t75;
    if (nt > 1) return false;
    mode = f.remap ? TCM_NORMAL : f.t25 ? TCM_LUCENT25 : f.t50 ? TCM_LUCENT50 : f.t75 ? TCM_LUCENT75 : f.darken ? TCM_DARKEN : TCM_NORMAL;
    z = f.zwrite ? TCZ_READWRITE : f.zread ? TCZ_READ : TCZ_NONE;
    lit = f.alpha && mode != TCM_DARKEN;
    return true;
}

// AT is the alpha-lighting table provider: anything with `unsigned short * Get_Table(int level)`
// (the engine's AlphaLightingRemapClass). Pass nullptr for an unlit draw (legacy "Translator" row).
template <class AT>
class TcBlitter : public Blitter {
public:
    TcBlitter(const TcLight* light, AT* alpha_tables, TcMode mode, TcZ z, bool dither, bool allow_avx2 = true)
        : light_(light), at_(alpha_tables), mode_(mode), z_(z), dither_(dither),
          avx2_(allow_avx2 && TcCpuHasAvx2()) {}

    // Dither phase: when the destination surface is known, the Bayer phase is the SCREEN position of the pixel
    // (derived from the row address), so a static sprite never shimmers and clipping cannot shift the pattern.
    void SetDestSurface(const void* base, int pitch_bytes) { base_ = (const char*)base; pitch_ = pitch_bytes; }
    // Without a surface the phase is row-counted from the sprite start (tests).
    void BeginSprite() const { row_ = 0; }
    void ForceScalar(bool on) { avx2_ = !on && TcCpuHasAvx2(); }
    bool UsesAvx2() const { return avx2_; }

    void BlitForward(void* dest, void const* source, int length, int z_min = 0, void* z_buff = NULL,
                     void* a_buff = NULL, int alpha_level = 1000, int warp_offset = 0) const override {
        (void)warp_offset;
        const bool lit = at_ != nullptr && a_buff != nullptr;
        const unsigned short* aLUT = lit ? at_->Get_Table(alpha_level) : nullptr;
        uint16_t* d = (uint16_t*)dest;
        const TcTexel* s = (const TcTexel*)source;
        uint16_t* zb = (uint16_t*)z_buff;
        uint16_t* ap = (uint16_t*)a_buff;
        TcZ z = (z_ != TCZ_NONE && zb == nullptr) ? TCZ_NONE : z_;
        int brow, col0;
        if (base_ && pitch_ > 0) {
            ptrdiff_t off = (const char*)dest - base_;
            brow = (int)((off / pitch_) & 3);
            col0 = (int)(((off % pitch_) >> 1) & 3);
        } else {
            brow = row_ & 3;
            col0 = 0;
            row_ = (row_ + 1) & 3;
        }
        Dispatch(z, lit, d, s, length, z_min, zb, ap, aLUT, brow, col0);
    }

    void BlitBackward(void* dest, void const* source, int length, int z_min = 0, void* z_buff = NULL,
                      void* a_buff = NULL, int alpha_level = 1000) const override {
        BlitForward(dest, source, length, z_min, z_buff, a_buff, alpha_level);
    }

private:
    const TcLight* light_;
    AT* at_;
    TcMode mode_;
    TcZ z_;
    bool dither_;
    bool avx2_;
    const char* base_ = nullptr;
    int pitch_ = 0;
    mutable int row_ = 0;

    void Dispatch(TcZ z, bool lit, uint16_t* d, const TcTexel* s, int n, int z_min, uint16_t* zb, uint16_t* ap,
                  const unsigned short* aLUT, int brow, int col0) const {
#define TC_CASE(ZV, MV, LV) \
    if (z == ZV && mode_ == MV && lit == LV) { Run<ZV, MV, LV>(d, s, n, z_min, zb, ap, aLUT, brow, col0); return; }
#define TC_CASES_M(ZV, MV) TC_CASE(ZV, MV, true) TC_CASE(ZV, MV, false)
#define TC_CASES_Z(ZV) TC_CASES_M(ZV, TCM_NORMAL) TC_CASES_M(ZV, TCM_LUCENT75) TC_CASES_M(ZV, TCM_LUCENT50) \
    TC_CASES_M(ZV, TCM_LUCENT25) TC_CASES_M(ZV, TCM_DARKEN)
        TC_CASES_Z(TCZ_NONE)
        TC_CASES_Z(TCZ_READ)
        TC_CASES_Z(TCZ_READWRITE)
#undef TC_CASES_Z
#undef TC_CASES_M
#undef TC_CASE
    }

    static uint16_t BlendPartial(uint16_t src, uint16_t old, int a) {
        int sr = src >> 11, sg = (src >> 5) & 63, sb = src & 31;
        int dr = old >> 11, dg = (old >> 5) & 63, db = old & 31;
        int r = (sr * a + dr * (255 - a) + 127) / 255, g = (sg * a + dg * (255 - a) + 127) / 255, b = (sb * a + db * (255 - a) + 127) / 255;
        return (uint16_t)((r << 11) | (g << 5) | b);
    }

    // Scalar span. Advances d, s, zb, ap by cnt. col0 = column phase for the dither.
    template <int Z, int M, bool LIT>
    void Scalar(uint16_t*& d, const TcTexel*& s, int cnt, int col0, int brow, int z_min, uint16_t*& zb, uint16_t*& ap,
                const unsigned short* aLUT) const {
        const int levels = light_->Levels();
        const int unlit_band = (levels - 1) >> 1;
        for (int i = 0; i < cnt; ++i) {
            bool zpass = true;
            if (Z != TCZ_NONE) zpass = z_min < (int)*zb;
            const TcTexel& t = *s;
            if (zpass && t.a != 0) {
                if (M == TCM_DARKEN) {
                    *d = (uint16_t)((*d >> 1) & kHalfMask565);
                } else {
                    int band = LIT ? (aLUT[*ap] >> 8) : unlit_band;
                    if (band >= levels) band = levels - 1;
                    int bayer = dither_ ? (int)kBayer4[brow][(col0 + i) & 3] : -1;
                    uint16_t src = TcShade(t, *light_, band, bayer);
                    if (M == TCM_NORMAL) {
                        *d = (t.a == 255) ? src : BlendPartial(src, *d, t.a);
                    } else if (M == TCM_LUCENT75) {
                        *d = (uint16_t)((3 * ((*d >> 2) & kQuarterMask565)) + ((src >> 2) & kQuarterMask565));
                    } else if (M == TCM_LUCENT50) {
                        *d = (uint16_t)(((*d >> 1) & kHalfMask565) + ((src >> 1) & kHalfMask565));
                    } else {  // TCM_LUCENT25
                        *d = (uint16_t)(((*d >> 2) & kQuarterMask565) + 3 * ((src >> 2) & kQuarterMask565));
                    }
                }
                if (Z == TCZ_READWRITE) *zb = (uint16_t)z_min;
            }
            ++d; ++s;
            if (Z != TCZ_NONE) { ++zb; zb = TC_WRAP_Z(zb); }
            if (LIT) { ++ap; ap = TC_WRAP_A(ap); }
        }
    }

#ifdef TC_HAVE_X86
    // 8 texels, NORMAL mode, Z none or read, hard alpha, no accent/emissive. Returns false (no
    // state touched) when the group needs the scalar path. Bit-identical to Scalar().
    template <int Z, bool LIT>
    bool Avx2Group(uint16_t* d, const TcTexel* s, int z_min, const uint16_t* zb, const uint16_t* ap,
                   const unsigned short* aLUT, int brow, int colphase) const {
        __m256i v0 = _mm256_loadu_si256((const __m256i*)s);
        __m256i v1 = _mm256_loadu_si256((const __m256i*)(s + 4));
        __m256 f0 = _mm256_castsi256_ps(v0), f1 = _mm256_castsi256_ps(v1);
        __m256i rgba = _mm256_permute4x64_epi64(_mm256_castps_si256(_mm256_shuffle_ps(f0, f1, 0x88)), 0xD8);
        __m256i aux = _mm256_permute4x64_epi64(_mm256_castps_si256(_mm256_shuffle_ps(f0, f1, 0xDD)), 0xD8);
        aux = _mm256_and_si256(aux, _mm256_set1_epi32(0xFFFF));
        if (!_mm256_testz_si256(aux, aux)) return false;  // accent / emissive present
        __m256i a8 = _mm256_srli_epi32(rgba, 24);
        __m256i opaque = _mm256_cmpeq_epi32(a8, _mm256_set1_epi32(255));
        __m256i zero = _mm256_cmpeq_epi32(a8, _mm256_setzero_si256());
        if (_mm256_movemask_epi8(_mm256_or_si256(opaque, zero)) != -1) return false;  // partial alpha
        if (_mm256_testz_si256(opaque, opaque)) return true;                              // nothing to draw

        const int levels = light_->Levels();
        int band[8];
        bool same = true;
        for (int k = 0; k < 8; ++k) {
            int b = LIT ? (aLUT[ap[k]] >> 8) : ((levels - 1) >> 1);
            if (b >= levels) b = levels - 1;
            band[k] = b;
            same = same && (b == band[0]);
        }
        const int* base = (const int*)light_->scales.data();
        __m256i sr, sg, sb;
        if (same) {
            const TcLightScale& sc = light_->scales[band[0]];
            sr = _mm256_set1_epi32((int)sc.r); sg = _mm256_set1_epi32((int)sc.g); sb = _mm256_set1_epi32((int)sc.b);
        } else {
            __m256i idx = _mm256_slli_epi32(_mm256_loadu_si256((const __m256i*)band), 2);
            sr = _mm256_i32gather_epi32(base, idx, 4);
            sg = _mm256_i32gather_epi32(base + 1, idx, 4);
            sb = _mm256_i32gather_epi32(base + 2, idx, 4);
        }
        const __m256i m255 = _mm256_set1_epi32(255);
        __m256i r = _mm256_and_si256(rgba, m255);
        __m256i g = _mm256_and_si256(_mm256_srli_epi32(rgba, 8), m255);
        __m256i b = _mm256_and_si256(_mm256_srli_epi32(rgba, 16), m255);
        r = _mm256_min_epu32(_mm256_srli_epi32(_mm256_mullo_epi32(r, sr), 16), m255);
        g = _mm256_min_epu32(_mm256_srli_epi32(_mm256_mullo_epi32(g, sg), 16), m255);
        b = _mm256_min_epu32(_mm256_srli_epi32(_mm256_mullo_epi32(b, sb), 16), m255);
        __m256i pix;
        if (dither_) {
            const DitherTables& dt = Dither();
            alignas(32) int bi[8];
            for (int k = 0; k < 8; ++k) bi[k] = kBayer4[brow][(colphase + k) & 3] * DitherTables::kRow;
            __m256i vb = _mm256_load_si256((const __m256i*)bi), m_ff = _mm256_set1_epi32(0xFF);
            __m256i r5 = _mm256_and_si256(_mm256_i32gather_epi32((const int*)dt.r5, _mm256_add_epi32(vb, r), 1), m_ff);
            __m256i g6 = _mm256_and_si256(_mm256_i32gather_epi32((const int*)dt.g6, _mm256_add_epi32(vb, g), 1), m_ff);
            __m256i b5 = _mm256_and_si256(_mm256_i32gather_epi32((const int*)dt.r5, _mm256_add_epi32(vb, b), 1), m_ff);
            pix = _mm256_or_si256(_mm256_or_si256(_mm256_slli_epi32(r5, 11), _mm256_slli_epi32(g6, 5)), b5);
        } else {
            pix = _mm256_or_si256(
                _mm256_or_si256(_mm256_slli_epi32(_mm256_and_si256(r, _mm256_set1_epi32(0xF8)), 8),
                                _mm256_slli_epi32(_mm256_and_si256(g, _mm256_set1_epi32(0xFC)), 3)),
                _mm256_srli_epi32(_mm256_and_si256(b, _mm256_set1_epi32(0xF8)), 3));
        }
        __m256i p16 = _mm256_packus_epi32(pix, pix);
        __m128i src16 = _mm_unpacklo_epi64(_mm256_castsi256_si128(p16), _mm256_extracti128_si256(p16, 1));

        __m256i mask = opaque;
        if (Z == TCZ_READ) {
            __m256i z32 = _mm256_cvtepu16_epi32(_mm_loadu_si128((const __m128i*)zb));
            mask = _mm256_and_si256(mask, _mm256_cmpgt_epi32(z32, _mm256_set1_epi32(z_min)));
        }
        __m256i m16 = _mm256_packs_epi32(mask, mask);
        __m128i mask16 = _mm_unpacklo_epi64(_mm256_castsi256_si128(m16), _mm256_extracti128_si256(m16, 1));
        __m128i old = _mm_loadu_si128((const __m128i*)d);
        _mm_storeu_si128((__m128i*)d, _mm_blendv_epi8(old, src16, mask16));
        return true;
    }
#endif

    template <int Z, int M, bool LIT>
    void Run(uint16_t* d, const TcTexel* s, int n, int z_min, uint16_t* zb, uint16_t* ap,
             const unsigned short* aLUT, int brow, int col0) const {
        int col = col0;
#ifdef TC_HAVE_X86
        if (avx2_ && M == TCM_NORMAL && Z != TCZ_READWRITE) {
            while (n >= 8) {
                uint16_t* zlast = zb ? zb + 7 : nullptr;
                uint16_t* alast = ap ? ap + 7 : nullptr;
                bool safe = (!zlast || TC_WRAP_Z(zlast) == zlast) && (!alast || TC_WRAP_A(alast) == alast);
                if (safe && Avx2Group<Z, LIT>(d, s, z_min, zb, ap, aLUT, brow, col)) {
                    d += 8; s += 8; col += 8; n -= 8;
                    if (Z != TCZ_NONE) zb += 8;
                    if (LIT) ap += 8;
                } else {
                    Scalar<Z, M, LIT>(d, s, 8, col, brow, z_min, zb, ap, aLUT);
                    col += 8; n -= 8;
                }
            }
        }
#endif
        if (n > 0) Scalar<Z, M, LIT>(d, s, n, col, brow, z_min, zb, ap, aLUT);
    }
};

}  // namespace tc32

