#include "simdblit.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int g_failures = 0;

void Check(bool ok, char const * expr, int line)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
		++g_failures;
	}
}

#define CHECK(expr) Check((expr), #expr, __LINE__)

uint16_t Ref_Blend50_Exact(uint16_t s, uint16_t d)
{
	uint32_t const rs = (s >> 11) & 0x1Fu;
	uint32_t const gs = (s >> 5) & 0x3Fu;
	uint32_t const bs = s & 0x1Fu;
	uint32_t const rd = (d >> 11) & 0x1Fu;
	uint32_t const gd = (d >> 5) & 0x3Fu;
	uint32_t const bd = d & 0x1Fu;
	return(static_cast<uint16_t>((((rs + rd + 1u) >> 1) << 11) | (((gs + gd + 1u) >> 1) << 5) | ((bs + bd + 1u) >> 1)));
}

void Test_Channel_Rounding(void)
{
	using namespace SimdBlit;

	// All 65,536 equal colors remain unchanged across exact 50/25/75 blends.
	for (uint32_t c = 0; c <= 0xFFFFu; ++c) {
		uint16_t const px = static_cast<uint16_t>(c);
		CHECK(Blend50_Exact_RGB565(px, px) == px);
		CHECK(Blend25_Exact_RGB565(px, px) == px);
		CHECK(Blend75_Exact_RGB565(px, px) == px);
	}

	// 256x256 grid verifying exact per-channel arithmetic and 25/75 symmetry.
	for (uint32_t i = 0; i < 256u; ++i) {
		uint16_t const s = static_cast<uint16_t>(i * 257u);
		for (uint32_t j = 0; j < 256u; ++j) {
			uint16_t const d = static_cast<uint16_t>(j * 257u);
			CHECK(Blend50_Exact_RGB565(s, d) == Ref_Blend50_Exact(s, d));
			CHECK(Blend50_Exact_RGB565(s, d) == Blend50_Exact_RGB565(d, s));
			CHECK(Blend75_Exact_RGB565(s, d) == Blend25_Exact_RGB565(d, s));
		}
	}

	// Spot check trunc vs exact on odd channel values (white + white).
	CHECK(Blend50_Trunc_RGB565(0xFFFFu, 0xFFFFu) != 0xFFFFu);
	CHECK(Blend50_Exact_RGB565(0xFFFFu, 0xFFFFu) == 0xFFFFu);
}

void Test_Blitter_Parity(void)
{
	using namespace SimdBlit;

	CpuCaps const caps = Detect_Cpu_Features();

	std::vector<uint16_t> lut(4096);
	for (size_t i = 0; i < lut.size(); ++i) {
		lut[i] = static_cast<uint16_t>((i * 40503u) ^ (i << 3));
	}
	std::vector<uint16_t> alpha_lut(64);
	for (size_t i = 0; i < alpha_lut.size(); ++i) {
		alpha_lut[i] = static_cast<uint16_t>((i % 16u) * 256u);
	}

	std::vector<uint8_t> src(128);
	for (size_t i = 0; i < src.size(); ++i) {
		src[i] = (i % 5u == 0) ? 0u : static_cast<uint8_t>((i * 19u + 7u) & 0xFFu);
	}
	std::vector<uint16_t> dst_init(128);
	for (size_t i = 0; i < dst_init.size(); ++i) {
		dst_init[i] = static_cast<uint16_t>((i * 12347u + 99u) & 0xFFFFu);
	}
	std::vector<uint16_t> zbuf(23);
	for (size_t i = 0; i < zbuf.size(); ++i) {
		zbuf[i] = static_cast<uint16_t>((i % 3u == 0) ? 100u : (i % 3u == 1 ? 500u : 60000u));
	}
	std::vector<uint16_t> abuf(19);
	for (size_t i = 0; i < abuf.size(); ++i) {
		abuf[i] = static_cast<uint16_t>((i * 7u) % alpha_lut.size());
	}

	for (int offset = 0; offset < 16; ++offset) {
		for (int len = 0; len <= 67; ++len) {
			// Opaque parity.
			{
				auto d_sc = dst_init;
				auto d_dp = dst_init;
				Blit_Opaque_RGB565_Scalar(d_sc.data() + offset, src.data() + offset, len, lut.data());
				Blit_Opaque_RGB565_Dispatch(d_dp.data() + offset, src.data() + offset, len, lut.data());
				CHECK(d_sc == d_dp);
#if SIMDBLIT_X86
				if (caps.HasSSE2) {
					auto d_sse = dst_init;
					Blit_Opaque_RGB565_SSE2(d_sse.data() + offset, src.data() + offset, len, lut.data());
					CHECK(d_sc == d_sse);
				}
				if (caps.HasAVX2) {
					auto d_avx = dst_init;
					Blit_Opaque_RGB565_AVX2(d_avx.data() + offset, src.data() + offset, len, lut.data());
					CHECK(d_sc == d_avx);
				}
#endif
			}

			// Trans50 parity (trunc and exact).
			for (int ex = 0; ex <= 1; ++ex) {
				bool const exact = (ex != 0);
				auto d_sc = dst_init;
				auto d_dp = dst_init;
				Blit_Trans50_RGB565_Scalar(d_sc.data() + offset, src.data() + offset, len, lut.data(), exact);
				Blit_Trans50_RGB565_Dispatch(d_dp.data() + offset, src.data() + offset, len, lut.data(), exact);
				CHECK(d_sc == d_dp);
#if SIMDBLIT_X86
				if (caps.HasSSE2) {
					auto d_sse = dst_init;
					Blit_Trans50_RGB565_SSE2(d_sse.data() + offset, src.data() + offset, len, lut.data(), exact);
					CHECK(d_sc == d_sse);
				}
				if (caps.HasAVX2) {
					auto d_avx = dst_init;
					Blit_Trans50_RGB565_AVX2(d_avx.data() + offset, src.data() + offset, len, lut.data(), exact);
					CHECK(d_sc == d_avx);
				}
#endif
			}

			// AlphaZRead parity with wrapped Z and A ring buffers and high unsigned z_min.
			for (int ex = 0; ex <= 1; ++ex) {
				bool const exact = (ex != 0);
				uint16_t const z_min = (ex == 0) ? 499u : 35000u;
				uint16_t const * z_start = zbuf.data() + (offset % zbuf.size());
				uint16_t const * a_start = abuf.data() + (offset % abuf.size());
				auto d_sc = dst_init;
				auto d_dp = dst_init;
				Blit_Trans50_AlphaZRead_RGB565_Scalar(
					d_sc.data() + offset, src.data() + offset, len, lut.data(), alpha_lut.data(), z_min,
					z_start, zbuf.data(), zbuf.data() + zbuf.size(),
					a_start, abuf.data(), abuf.data() + abuf.size(), exact);
				Blit_Trans50_AlphaZRead_RGB565_Dispatch(
					d_dp.data() + offset, src.data() + offset, len, lut.data(), alpha_lut.data(), z_min,
					z_start, zbuf.data(), zbuf.data() + zbuf.size(),
					a_start, abuf.data(), abuf.data() + abuf.size(), exact);
				CHECK(d_sc == d_dp);
#if SIMDBLIT_X86
				if (caps.HasSSE2) {
					auto d_sse = dst_init;
					Blit_Trans50_AlphaZRead_RGB565_SSE2(
						d_sse.data() + offset, src.data() + offset, len, lut.data(), alpha_lut.data(), z_min,
						z_start, zbuf.data(), zbuf.data() + zbuf.size(),
						a_start, abuf.data(), abuf.data() + abuf.size(), exact);
					CHECK(d_sc == d_sse);
				}
				if (caps.HasAVX2) {
					auto d_avx = dst_init;
					Blit_Trans50_AlphaZRead_RGB565_AVX2(
						d_avx.data() + offset, src.data() + offset, len, lut.data(), alpha_lut.data(), z_min,
						z_start, zbuf.data(), zbuf.data() + zbuf.size(),
						a_start, abuf.data(), abuf.data() + abuf.size(), exact);
					CHECK(d_sc == d_avx);
				}
#endif
			}
		}
	}
}

}

int main(void)
{
	Test_Channel_Rounding();
	Test_Blitter_Parity();
	if (g_failures > 0) {
		std::fprintf(stderr, "SimdBlitTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("SimdBlitTest PASSED\n");
	return(0);
}
