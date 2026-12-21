#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#define SIMDBLIT_X86 1
#include <immintrin.h>
#include <intrin.h>
#else
#define SIMDBLIT_X86 0
#endif

namespace SimdBlit {

inline constexpr uint16_t RGB565_HALF_MASK = 0x7BEFu;

struct CpuCaps {
	bool HasSSE2 = false;
	bool HasAVX2 = false;
};

inline CpuCaps Detect_Cpu_Features(void)
{
	CpuCaps caps{};
#if SIMDBLIT_X86
	int regs0[4]{};
	__cpuid(regs0, 0);
	int const max_leaf = regs0[0];
	if (max_leaf >= 1) {
		int regs1[4]{};
		__cpuid(regs1, 1);
		caps.HasSSE2 = (regs1[3] & (1 << 26)) != 0;
		bool const osxsave = (regs1[2] & (1 << 27)) != 0;
		bool const avx = (regs1[2] & (1 << 28)) != 0;
		if (osxsave && avx && max_leaf >= 7) {
			unsigned long long const xcr0 = _xgetbv(0);
			if ((xcr0 & 0x6ull) == 0x6ull) {
				int regs7[4]{};
				__cpuidex(regs7, 7, 0);
				caps.HasAVX2 = (regs7[1] & (1 << 5)) != 0;
			}
		}
	}
#endif
	return(caps);
}

inline CpuCaps const & Cached_Cpu_Features(void)
{
	static CpuCaps const caps = Detect_Cpu_Features();
	return(caps);
}

// Legacy truncating 50% RGB565 blend matching scalar shift-and-add behavior.
inline constexpr uint16_t Blend50_Trunc_RGB565(uint16_t src, uint16_t dst)
{
	return(static_cast<uint16_t>(((src >> 1) & RGB565_HALF_MASK) + ((dst >> 1) & RGB565_HALF_MASK)));
}

// Exact per-channel rounded 50% RGB565 blend: (c1 + c2 + 1) >> 1 per channel.
inline constexpr uint16_t Blend50_Exact_RGB565(uint16_t src, uint16_t dst)
{
	return(static_cast<uint16_t>((src | dst) - (((src ^ dst) >> 1) & RGB565_HALF_MASK)));
}

// Exact per-channel rounded 25% source + 75% destination RGB565 blend.
inline constexpr uint16_t Blend25_Exact_RGB565(uint16_t src, uint16_t dst)
{
	uint32_t const rs = (src >> 11) & 0x1Fu;
	uint32_t const gs = (src >> 5) & 0x3Fu;
	uint32_t const bs = src & 0x1Fu;

	uint32_t const rd = (dst >> 11) & 0x1Fu;
	uint32_t const gd = (dst >> 5) & 0x3Fu;
	uint32_t const bd = dst & 0x1Fu;

	uint32_t const r = (rs + 3u * rd + 2u) >> 2;
	uint32_t const g = (gs + 3u * gd + 2u) >> 2;
	uint32_t const b = (bs + 3u * bd + 2u) >> 2;
	return(static_cast<uint16_t>((r << 11) | (g << 5) | b));
}

// Exact per-channel rounded 75% source + 25% destination RGB565 blend.
inline constexpr uint16_t Blend75_Exact_RGB565(uint16_t src, uint16_t dst)
{
	return(Blend25_Exact_RGB565(dst, src));
}

inline void Blit_Opaque_RGB565_Scalar(uint16_t * dst, uint8_t const * src, int length, uint16_t const * lut)
{
	if (dst == nullptr || src == nullptr || lut == nullptr || length <= 0) {
		return;
	}
	for (int i = 0; i < length; ++i) {
		uint8_t const c = src[i];
		if (c != 0) {
			dst[i] = lut[c];
		}
	}
}

inline void Blit_Trans50_RGB565_Scalar(uint16_t * dst, uint8_t const * src, int length, uint16_t const * lut, bool exact_round)
{
	if (dst == nullptr || src == nullptr || lut == nullptr || length <= 0) {
		return;
	}
	if (exact_round) {
		for (int i = 0; i < length; ++i) {
			uint8_t const c = src[i];
			if (c != 0) {
				dst[i] = Blend50_Exact_RGB565(lut[c], dst[i]);
			}
		}
	} else {
		for (int i = 0; i < length; ++i) {
			uint8_t const c = src[i];
			if (c != 0) {
				dst[i] = Blend50_Trunc_RGB565(lut[c], dst[i]);
			}
		}
	}
}

inline void Blit_Trans50_AlphaZRead_RGB565_Scalar(
	uint16_t * dst,
	uint8_t const * src,
	int length,
	uint16_t const * lut,
	uint16_t const * alpha_lut,
	uint16_t z_min,
	uint16_t const * z_ptr,
	uint16_t const * z_begin,
	uint16_t const * z_end,
	uint16_t const * a_ptr,
	uint16_t const * a_begin,
	uint16_t const * a_end,
	bool exact_round)
{
	if (dst == nullptr || src == nullptr || lut == nullptr || alpha_lut == nullptr
		|| z_ptr == nullptr || z_begin == nullptr || z_end == nullptr || z_end <= z_begin
		|| a_ptr == nullptr || a_begin == nullptr || a_end == nullptr || a_end <= a_begin
		|| length <= 0) {
		return;
	}
	for (int i = 0; i < length; ++i) {
		if (z_ptr >= z_end) z_ptr = z_begin;
		if (a_ptr >= a_end) a_ptr = a_begin;
		uint16_t const z_val = *z_ptr++;
		uint16_t const a_val = *a_ptr++;
		if (z_min < z_val) {
			uint8_t const c = src[i];
			if (c != 0) {
				uint16_t const s_px = lut[static_cast<uint32_t>(c) | alpha_lut[a_val]];
				dst[i] = exact_round ? Blend50_Exact_RGB565(s_px, dst[i]) : Blend50_Trunc_RGB565(s_px, dst[i]);
			}
		}
	}
}

#if SIMDBLIT_X86

inline void Blit_Opaque_RGB565_SSE2(uint16_t * dst, uint8_t const * src, int length, uint16_t const * lut)
{
	if (dst == nullptr || src == nullptr || lut == nullptr || length <= 0) {
		return;
	}
	int i = 0;
	__m128i const zero = _mm_setzero_si128();
	for (; i + 8 <= length; i += 8) {
		__m128i const idx = _mm_setr_epi16(
			src[i + 0], src[i + 1], src[i + 2], src[i + 3],
			src[i + 4], src[i + 5], src[i + 6], src[i + 7]);
		__m128i const px = _mm_setr_epi16(
			static_cast<short>(lut[src[i + 0]]), static_cast<short>(lut[src[i + 1]]),
			static_cast<short>(lut[src[i + 2]]), static_cast<short>(lut[src[i + 3]]),
			static_cast<short>(lut[src[i + 4]]), static_cast<short>(lut[src[i + 5]]),
			static_cast<short>(lut[src[i + 6]]), static_cast<short>(lut[src[i + 7]]));
		__m128i const old_d = _mm_loadu_si128(reinterpret_cast<__m128i const *>(dst + i));
		__m128i const keep_mask = _mm_cmpeq_epi16(idx, zero);
		__m128i const out = _mm_or_si128(_mm_and_si128(keep_mask, old_d), _mm_andnot_si128(keep_mask, px));
		_mm_storeu_si128(reinterpret_cast<__m128i *>(dst + i), out);
	}
	Blit_Opaque_RGB565_Scalar(dst + i, src + i, length - i, lut);
}

inline void Blit_Trans50_RGB565_SSE2(uint16_t * dst, uint8_t const * src, int length, uint16_t const * lut, bool exact_round)
{
	if (dst == nullptr || src == nullptr || lut == nullptr || length <= 0) {
		return;
	}
	int i = 0;
	__m128i const zero = _mm_setzero_si128();
	__m128i const mask = _mm_set1_epi16(static_cast<short>(RGB565_HALF_MASK));
	for (; i + 8 <= length; i += 8) {
		__m128i const idx = _mm_setr_epi16(
			src[i + 0], src[i + 1], src[i + 2], src[i + 3],
			src[i + 4], src[i + 5], src[i + 6], src[i + 7]);
		__m128i const s = _mm_setr_epi16(
			static_cast<short>(lut[src[i + 0]]), static_cast<short>(lut[src[i + 1]]),
			static_cast<short>(lut[src[i + 2]]), static_cast<short>(lut[src[i + 3]]),
			static_cast<short>(lut[src[i + 4]]), static_cast<short>(lut[src[i + 5]]),
			static_cast<short>(lut[src[i + 6]]), static_cast<short>(lut[src[i + 7]]));
		__m128i const d = _mm_loadu_si128(reinterpret_cast<__m128i const *>(dst + i));
		__m128i blended;
		if (exact_round) {
			__m128i const sor = _mm_or_si128(s, d);
			__m128i const sxor = _mm_and_si128(_mm_srli_epi16(_mm_xor_si128(s, d), 1), mask);
			blended = _mm_sub_epi16(sor, sxor);
		} else {
			__m128i const sh = _mm_and_si128(_mm_srli_epi16(s, 1), mask);
			__m128i const dh = _mm_and_si128(_mm_srli_epi16(d, 1), mask);
			blended = _mm_add_epi16(sh, dh);
		}
		__m128i const keep_mask = _mm_cmpeq_epi16(idx, zero);
		__m128i const out = _mm_or_si128(_mm_and_si128(keep_mask, d), _mm_andnot_si128(keep_mask, blended));
		_mm_storeu_si128(reinterpret_cast<__m128i *>(dst + i), out);
	}
	Blit_Trans50_RGB565_Scalar(dst + i, src + i, length - i, lut, exact_round);
}

inline void Blit_Trans50_AlphaZRead_RGB565_SSE2(
	uint16_t * dst,
	uint8_t const * src,
	int length,
	uint16_t const * lut,
	uint16_t const * alpha_lut,
	uint16_t z_min,
	uint16_t const * z_ptr,
	uint16_t const * z_begin,
	uint16_t const * z_end,
	uint16_t const * a_ptr,
	uint16_t const * a_begin,
	uint16_t const * a_end,
	bool exact_round)
{
	if (dst == nullptr || src == nullptr || lut == nullptr || alpha_lut == nullptr
		|| z_ptr == nullptr || z_begin == nullptr || z_end == nullptr || z_end <= z_begin
		|| a_ptr == nullptr || a_begin == nullptr || a_end == nullptr || a_end <= a_begin
		|| length <= 0) {
		return;
	}
	int i = 0;
	__m128i const zero = _mm_setzero_si128();
	__m128i const mask = _mm_set1_epi16(static_cast<short>(RGB565_HALF_MASK));
	__m128i const bias = _mm_set1_epi16(static_cast<short>(0x8000));
	__m128i const zmin_biased = _mm_xor_si128(_mm_set1_epi16(static_cast<short>(z_min)), bias);
	while (i < length) {
		if (z_ptr >= z_end) z_ptr = z_begin;
		if (a_ptr >= a_end) a_ptr = a_begin;
		if (i + 8 <= length && z_ptr + 8 <= z_end && a_ptr + 8 <= a_end) {
			__m128i const zv = _mm_loadu_si128(reinterpret_cast<__m128i const *>(z_ptr));
			__m128i const z_pass = _mm_cmpgt_epi16(_mm_xor_si128(zv, bias), zmin_biased);
			__m128i const idx = _mm_setr_epi16(
				src[i + 0], src[i + 1], src[i + 2], src[i + 3],
				src[i + 4], src[i + 5], src[i + 6], src[i + 7]);
			__m128i const write_mask = _mm_andnot_si128(_mm_cmpeq_epi16(idx, zero), z_pass);
			if (_mm_movemask_epi8(write_mask) != 0) {
				__m128i const s = _mm_setr_epi16(
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 0]) | alpha_lut[a_ptr[0]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 1]) | alpha_lut[a_ptr[1]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 2]) | alpha_lut[a_ptr[2]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 3]) | alpha_lut[a_ptr[3]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 4]) | alpha_lut[a_ptr[4]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 5]) | alpha_lut[a_ptr[5]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 6]) | alpha_lut[a_ptr[6]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 7]) | alpha_lut[a_ptr[7]]]));
				__m128i const d = _mm_loadu_si128(reinterpret_cast<__m128i const *>(dst + i));
				__m128i blended;
				if (exact_round) {
					__m128i const sor = _mm_or_si128(s, d);
					__m128i const sxor = _mm_and_si128(_mm_srli_epi16(_mm_xor_si128(s, d), 1), mask);
					blended = _mm_sub_epi16(sor, sxor);
				} else {
					__m128i const sh = _mm_and_si128(_mm_srli_epi16(s, 1), mask);
					__m128i const dh = _mm_and_si128(_mm_srli_epi16(d, 1), mask);
					blended = _mm_add_epi16(sh, dh);
				}
				__m128i const out = _mm_or_si128(_mm_and_si128(write_mask, blended), _mm_andnot_si128(write_mask, d));
				_mm_storeu_si128(reinterpret_cast<__m128i *>(dst + i), out);
			}
			i += 8;
			z_ptr += 8;
			a_ptr += 8;
		} else {
			uint16_t const z_val = *z_ptr++;
			uint16_t const a_val = *a_ptr++;
			if (z_min < z_val) {
				uint8_t const c = src[i];
				if (c != 0) {
					uint16_t const s_px = lut[static_cast<uint32_t>(c) | alpha_lut[a_val]];
					dst[i] = exact_round ? Blend50_Exact_RGB565(s_px, dst[i]) : Blend50_Trunc_RGB565(s_px, dst[i]);
				}
			}
			++i;
		}
	}
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
inline void Blit_Opaque_RGB565_AVX2(uint16_t * dst, uint8_t const * src, int length, uint16_t const * lut)
{
	if (dst == nullptr || src == nullptr || lut == nullptr || length <= 0) {
		return;
	}
	int i = 0;
	__m256i const zero = _mm256_setzero_si256();
	for (; i + 16 <= length; i += 16) {
		__m256i const idx = _mm256_setr_epi16(
			src[i + 0], src[i + 1], src[i + 2], src[i + 3],
			src[i + 4], src[i + 5], src[i + 6], src[i + 7],
			src[i + 8], src[i + 9], src[i + 10], src[i + 11],
			src[i + 12], src[i + 13], src[i + 14], src[i + 15]);
		__m256i const px = _mm256_setr_epi16(
			static_cast<short>(lut[src[i + 0]]), static_cast<short>(lut[src[i + 1]]),
			static_cast<short>(lut[src[i + 2]]), static_cast<short>(lut[src[i + 3]]),
			static_cast<short>(lut[src[i + 4]]), static_cast<short>(lut[src[i + 5]]),
			static_cast<short>(lut[src[i + 6]]), static_cast<short>(lut[src[i + 7]]),
			static_cast<short>(lut[src[i + 8]]), static_cast<short>(lut[src[i + 9]]),
			static_cast<short>(lut[src[i + 10]]), static_cast<short>(lut[src[i + 11]]),
			static_cast<short>(lut[src[i + 12]]), static_cast<short>(lut[src[i + 13]]),
			static_cast<short>(lut[src[i + 14]]), static_cast<short>(lut[src[i + 15]]));
		__m256i const old_d = _mm256_loadu_si256(reinterpret_cast<__m256i const *>(dst + i));
		__m256i const keep_mask = _mm256_cmpeq_epi16(idx, zero);
		__m256i const out = _mm256_or_si256(_mm256_and_si256(keep_mask, old_d), _mm256_andnot_si256(keep_mask, px));
		_mm256_storeu_si256(reinterpret_cast<__m256i *>(dst + i), out);
	}
	Blit_Opaque_RGB565_SSE2(dst + i, src + i, length - i, lut);
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
inline void Blit_Trans50_RGB565_AVX2(uint16_t * dst, uint8_t const * src, int length, uint16_t const * lut, bool exact_round)
{
	if (dst == nullptr || src == nullptr || lut == nullptr || length <= 0) {
		return;
	}
	int i = 0;
	__m256i const zero = _mm256_setzero_si256();
	__m256i const mask = _mm256_set1_epi16(static_cast<short>(RGB565_HALF_MASK));
	for (; i + 16 <= length; i += 16) {
		__m256i const idx = _mm256_setr_epi16(
			src[i + 0], src[i + 1], src[i + 2], src[i + 3],
			src[i + 4], src[i + 5], src[i + 6], src[i + 7],
			src[i + 8], src[i + 9], src[i + 10], src[i + 11],
			src[i + 12], src[i + 13], src[i + 14], src[i + 15]);
		__m256i const s = _mm256_setr_epi16(
			static_cast<short>(lut[src[i + 0]]), static_cast<short>(lut[src[i + 1]]),
			static_cast<short>(lut[src[i + 2]]), static_cast<short>(lut[src[i + 3]]),
			static_cast<short>(lut[src[i + 4]]), static_cast<short>(lut[src[i + 5]]),
			static_cast<short>(lut[src[i + 6]]), static_cast<short>(lut[src[i + 7]]),
			static_cast<short>(lut[src[i + 8]]), static_cast<short>(lut[src[i + 9]]),
			static_cast<short>(lut[src[i + 10]]), static_cast<short>(lut[src[i + 11]]),
			static_cast<short>(lut[src[i + 12]]), static_cast<short>(lut[src[i + 13]]),
			static_cast<short>(lut[src[i + 14]]), static_cast<short>(lut[src[i + 15]]));
		__m256i const d = _mm256_loadu_si256(reinterpret_cast<__m256i const *>(dst + i));
		__m256i blended;
		if (exact_round) {
			__m256i const sor = _mm256_or_si256(s, d);
			__m256i const sxor = _mm256_and_si256(_mm256_srli_epi16(_mm256_xor_si256(s, d), 1), mask);
			blended = _mm256_sub_epi16(sor, sxor);
		} else {
			__m256i const sh = _mm256_and_si256(_mm256_srli_epi16(s, 1), mask);
			__m256i const dh = _mm256_and_si256(_mm256_srli_epi16(d, 1), mask);
			blended = _mm256_add_epi16(sh, dh);
		}
		__m256i const keep_mask = _mm256_cmpeq_epi16(idx, zero);
		__m256i const out = _mm256_or_si256(_mm256_and_si256(keep_mask, d), _mm256_andnot_si256(keep_mask, blended));
		_mm256_storeu_si256(reinterpret_cast<__m256i *>(dst + i), out);
	}
	Blit_Trans50_RGB565_SSE2(dst + i, src + i, length - i, lut, exact_round);
}

#if defined(_MSC_VER)
__declspec(noinline)
#endif
inline void Blit_Trans50_AlphaZRead_RGB565_AVX2(
	uint16_t * dst,
	uint8_t const * src,
	int length,
	uint16_t const * lut,
	uint16_t const * alpha_lut,
	uint16_t z_min,
	uint16_t const * z_ptr,
	uint16_t const * z_begin,
	uint16_t const * z_end,
	uint16_t const * a_ptr,
	uint16_t const * a_begin,
	uint16_t const * a_end,
	bool exact_round)
{
	if (dst == nullptr || src == nullptr || lut == nullptr || alpha_lut == nullptr
		|| z_ptr == nullptr || z_begin == nullptr || z_end == nullptr || z_end <= z_begin
		|| a_ptr == nullptr || a_begin == nullptr || a_end == nullptr || a_end <= a_begin
		|| length <= 0) {
		return;
	}
	int i = 0;
	__m256i const zero = _mm256_setzero_si256();
	__m256i const mask = _mm256_set1_epi16(static_cast<short>(RGB565_HALF_MASK));
	__m256i const bias = _mm256_set1_epi16(static_cast<short>(0x8000));
	__m256i const zmin_biased = _mm256_xor_si256(_mm256_set1_epi16(static_cast<short>(z_min)), bias);
	while (i < length) {
		if (z_ptr >= z_end) z_ptr = z_begin;
		if (a_ptr >= a_end) a_ptr = a_begin;
		if (i + 16 <= length && z_ptr + 16 <= z_end && a_ptr + 16 <= a_end) {
			__m256i const zv = _mm256_loadu_si256(reinterpret_cast<__m256i const *>(z_ptr));
			__m256i const z_pass = _mm256_cmpgt_epi16(_mm256_xor_si256(zv, bias), zmin_biased);
			__m256i const idx = _mm256_setr_epi16(
				src[i + 0], src[i + 1], src[i + 2], src[i + 3],
				src[i + 4], src[i + 5], src[i + 6], src[i + 7],
				src[i + 8], src[i + 9], src[i + 10], src[i + 11],
				src[i + 12], src[i + 13], src[i + 14], src[i + 15]);
			__m256i const write_mask = _mm256_andnot_si256(_mm256_cmpeq_epi16(idx, zero), z_pass);
			if (_mm256_movemask_epi8(write_mask) != 0) {
				__m256i const s = _mm256_setr_epi16(
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 0]) | alpha_lut[a_ptr[0]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 1]) | alpha_lut[a_ptr[1]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 2]) | alpha_lut[a_ptr[2]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 3]) | alpha_lut[a_ptr[3]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 4]) | alpha_lut[a_ptr[4]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 5]) | alpha_lut[a_ptr[5]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 6]) | alpha_lut[a_ptr[6]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 7]) | alpha_lut[a_ptr[7]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 8]) | alpha_lut[a_ptr[8]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 9]) | alpha_lut[a_ptr[9]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 10]) | alpha_lut[a_ptr[10]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 11]) | alpha_lut[a_ptr[11]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 12]) | alpha_lut[a_ptr[12]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 13]) | alpha_lut[a_ptr[13]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 14]) | alpha_lut[a_ptr[14]]]),
					static_cast<short>(lut[static_cast<uint32_t>(src[i + 15]) | alpha_lut[a_ptr[15]]]));
				__m256i const d = _mm256_loadu_si256(reinterpret_cast<__m256i const *>(dst + i));
				__m256i blended;
				if (exact_round) {
					__m256i const sor = _mm256_or_si256(s, d);
					__m256i const sxor = _mm256_and_si256(_mm256_srli_epi16(_mm256_xor_si256(s, d), 1), mask);
					blended = _mm256_sub_epi16(sor, sxor);
				} else {
					__m256i const sh = _mm256_and_si256(_mm256_srli_epi16(s, 1), mask);
					__m256i const dh = _mm256_and_si256(_mm256_srli_epi16(d, 1), mask);
					blended = _mm256_add_epi16(sh, dh);
				}
				__m256i const out = _mm256_or_si256(_mm256_and_si256(write_mask, blended), _mm256_andnot_si256(write_mask, d));
				_mm256_storeu_si256(reinterpret_cast<__m256i *>(dst + i), out);
			}
			i += 16;
			z_ptr += 16;
			a_ptr += 16;
		} else {
			uint16_t const z_val = *z_ptr++;
			uint16_t const a_val = *a_ptr++;
			if (z_min < z_val) {
				uint8_t const c = src[i];
				if (c != 0) {
					uint16_t const s_px = lut[static_cast<uint32_t>(c) | alpha_lut[a_val]];
					dst[i] = exact_round ? Blend50_Exact_RGB565(s_px, dst[i]) : Blend50_Trunc_RGB565(s_px, dst[i]);
				}
			}
			++i;
		}
	}
}

#endif

inline void Blit_Opaque_RGB565_Dispatch(uint16_t * dst, uint8_t const * src, int length, uint16_t const * lut)
{
#if SIMDBLIT_X86
	CpuCaps const & caps = Cached_Cpu_Features();
	if (caps.HasAVX2) {
		Blit_Opaque_RGB565_AVX2(dst, src, length, lut);
		return;
	}
	if (caps.HasSSE2) {
		Blit_Opaque_RGB565_SSE2(dst, src, length, lut);
		return;
	}
#endif
	Blit_Opaque_RGB565_Scalar(dst, src, length, lut);
}

inline void Blit_Trans50_RGB565_Dispatch(uint16_t * dst, uint8_t const * src, int length, uint16_t const * lut, bool exact_round)
{
#if SIMDBLIT_X86
	CpuCaps const & caps = Cached_Cpu_Features();
	if (caps.HasAVX2) {
		Blit_Trans50_RGB565_AVX2(dst, src, length, lut, exact_round);
		return;
	}
	if (caps.HasSSE2) {
		Blit_Trans50_RGB565_SSE2(dst, src, length, lut, exact_round);
		return;
	}
#endif
	Blit_Trans50_RGB565_Scalar(dst, src, length, lut, exact_round);
}

inline void Blit_Trans50_AlphaZRead_RGB565_Dispatch(
	uint16_t * dst,
	uint8_t const * src,
	int length,
	uint16_t const * lut,
	uint16_t const * alpha_lut,
	uint16_t z_min,
	uint16_t const * z_ptr,
	uint16_t const * z_begin,
	uint16_t const * z_end,
	uint16_t const * a_ptr,
	uint16_t const * a_begin,
	uint16_t const * a_end,
	bool exact_round)
{
#if SIMDBLIT_X86
	CpuCaps const & caps = Cached_Cpu_Features();
	if (caps.HasAVX2) {
		Blit_Trans50_AlphaZRead_RGB565_AVX2(dst, src, length, lut, alpha_lut, z_min, z_ptr, z_begin, z_end, a_ptr, a_begin, a_end, exact_round);
		return;
	}
	if (caps.HasSSE2) {
		Blit_Trans50_AlphaZRead_RGB565_SSE2(dst, src, length, lut, alpha_lut, z_min, z_ptr, z_begin, z_end, a_ptr, a_begin, a_end, exact_round);
		return;
	}
#endif
	Blit_Trans50_AlphaZRead_RGB565_Scalar(dst, src, length, lut, alpha_lut, z_min, z_ptr, z_begin, z_end, a_ptr, a_begin, a_end, exact_round);
}

}
