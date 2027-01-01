#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "simdblit.h"
#include "blitblit.h"
#include "rlerle.h"

#include <cstdio>
#include <cstring>
#include <vector>

// Minimal standalone backing for Blit_Wrap_{A,Z}_Buffer and AlphaLightingRemapInit in this test binary.
ABuffer * AlphaBuffer = nullptr;
ZBuffer * DepthBuffer = nullptr;
AlphaLightingRemapInitClass AlphaLightingRemapInit;

ABuffer::ABuffer(Rect rect) :
	Bounds(rect),
	SurfaceOffset(0),
	SurfacePtr(nullptr),
	BufferStart(0),
	BufferEnd(0),
	BufferSize(0),
	ScrollOffset(0),
	BufferWidth(rect.Width),
	BufferHeight(rect.Height)
{
}

void ABuffer::Release_Surface(void) {}

ZBuffer::ZBuffer(Rect rect) :
	Bounds(rect),
	SurfaceOffset(0),
	SurfacePtr(nullptr),
	BufferStart(0),
	BufferEnd(0),
	BufferSize(0),
	ScrollOffset(0),
	BufferWidth(rect.Width),
	BufferHeight(rect.Height)
{
}

void ZBuffer::Release_Surface(void) {}

AlphaLightingRemapInitClass::AlphaLightingRemapInitClass(void) {}
AlphaLightingRemapInitClass::~AlphaLightingRemapInitClass(void) {}

AlphaLightingRemapClass::AlphaLightingRemapClass(int count, int red_tint, int green_tint, int blue_tint) :
	Count(count),
	RedTint(red_tint),
	GreenTint(green_tint),
	BlueTint(blue_tint),
	RefCount(1)
{
	// Map each alpha entry a to row (a & 0x0F) << 8 so distinct alpha values pick distinct TranslateTable bands.
	for (int row = 0; row < 256; ++row) {
		for (int a = 0; a < 256; ++a) {
			Buffer[row][a] = static_cast<unsigned short>((a & 0x0F) << 8);
		}
	}
}

AlphaLightingRemapClass::~AlphaLightingRemapClass(void) {}

AlphaLightingRemapClass * AlphaLightingRemapInitClass::Init(int count, int red_tint, int green_tint, int blue_tint)
{
	return(new AlphaLightingRemapClass(count, red_tint, green_tint, blue_tint));
}

void AlphaLightingRemapInitClass::Deinit(AlphaLightingRemapClass * ptr)
{
	delete ptr;
}

class IsometricTileTypeClass {
public:
	static void Bind(ABuffer & abuf, unsigned short * data, size_t count)
	{
		abuf.BufferStart = reinterpret_cast<uintptr_t>(data);
		abuf.BufferSize = count * sizeof(unsigned short);
		abuf.BufferEnd = abuf.BufferStart + abuf.BufferSize;
	}

	static void Bind(ZBuffer & zbuf, unsigned short * data, size_t count)
	{
		zbuf.BufferStart = reinterpret_cast<uintptr_t>(data);
		zbuf.BufferSize = count * sizeof(unsigned short);
		zbuf.BufferEnd = zbuf.BufferStart + zbuf.BufferSize;
	}
};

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

void Test_RLE_Depth(void)
{
	unsigned char const source[] = {1, 0, 2, 1, 1};
	unsigned char const remap[] = {0, 1};
	unsigned char const * table = remap;
	unsigned short const colors[] = {0, 64};
	RLEBlitTransZRemapXlatZReadWrite<unsigned short> translate(&table, colors);
	RLEBlitTransRemapDestZReadWrite<unsigned short> remap_dest(colors);
	RLEBlitTransLucent25ZReadWrite<unsigned short> blend25(colors, 0xFFFF);
	RLEBlitTransLucent75ZReadWrite<unsigned short> blend75(colors, 0xFFFF);
	RLEBlitter const * blitters[] = {&translate, &remap_dest, &blend25, &blend75};
	for (RLEBlitter const * blitter : blitters) {
		unsigned short pixels[] = {1, 1, 1, 1, 1};
		unsigned short depth[] = {200, 200, 200, 50, 200};
		signed char shape[] = {1, 2, 3, 4, 5, 6, 7, 8};
		ZBuffer zring(Rect(0, 0, 5, 1));
		IsometricTileTypeClass::Bind(zring, depth, 5);
		DepthBuffer = &zring;
		blitter->Blit(pixels, source, 5, 0, 100, depth, nullptr, 0, 0, shape);
		DepthBuffer = nullptr;
		CHECK(depth[0] == 99 && depth[1] == 200 && depth[2] == 200);
		CHECK(depth[3] == 50 && depth[4] == 95);
		CHECK(pixels[0] != 1 && pixels[1] == 1 && pixels[2] == 1 && pixels[3] == 1 && pixels[4] != 1);
	}
}


void Test_Blit_Alpha_ZReadWrite(void)
{
	unsigned char const source[] = {1, 0, 2, 3, 4};
	unsigned char const remap[] = {0, 1, 2, 3, 4};
	unsigned char const * table = remap;
	std::vector<unsigned short> xlat(16 * 256, 0);
	for (unsigned band = 0; band < 16; ++band) {
		for (unsigned color = 0; color < 256; ++color) {
			xlat[(band << 8) | color] = static_cast<unsigned short>(0x1000u + (band << 4) + color);
		}
	}

	BlitTransZRemapXlatAlphaZReadWrite<unsigned short> blitter(&table, xlat.data(), 16);

	unsigned short pixels[] = {0xAAAA, 0xAAAA, 0xAAAA, 0xAAAA, 0xAAAA};
	unsigned short depth[] = {200, 200, 200, 50, 200};
	// Start at alpha[2] so the 5-pixel span advances through transparent/z-failed pixels and wraps the ring.
	unsigned short alpha[] = {5, 1, 2, 3, 4};

	ZBuffer zring(Rect(0, 0, 5, 1));
	ABuffer aring(Rect(0, 0, 5, 1));
	IsometricTileTypeClass::Bind(zring, depth, 5);
	IsometricTileTypeClass::Bind(aring, alpha, 5);
	DepthBuffer = &zring;
	AlphaBuffer = &aring;

	blitter.BlitForward(pixels, source, 5, 100, depth, alpha + 2, 1000);

	DepthBuffer = nullptr;
	AlphaBuffer = nullptr;

	// Pixel 0: color=1, alpha[2]=2, passes z (100 < 200) -> draws and updates depth.
	CHECK(pixels[0] == xlat[(2u << 8) | 1u] && depth[0] == 100);
	// Pixel 1: color=0 (transparent), alpha[3]=3 -> untouched, but ap still advances.
	CHECK(pixels[1] == 0xAAAA && depth[1] == 200);
	// Pixel 2: color=2, alpha[4]=4, passes z -> draws with band 4 (not stuck at alpha[2]=2).
	CHECK(pixels[2] == xlat[(4u << 8) | 2u] && depth[2] == 100);
	// Pixel 3: color=3, wrapped to alpha[0]=5, fails z (100 < 50 is false) -> untouched, ap advances.
	CHECK(pixels[3] == 0xAAAA && depth[3] == 50);
	// Pixel 4: color=4, wrapped to alpha[1]=1, passes z -> draws with band 1.
	CHECK(pixels[4] == xlat[(1u << 8) | 4u] && depth[4] == 100);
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
	Test_RLE_Depth();
	Test_Blit_Alpha_ZReadWrite();
	Test_Channel_Rounding();
	Test_Blitter_Parity();
	if (g_failures > 0) {
		std::fprintf(stderr, "SimdBlitTest FAILED (%d failures)\n", g_failures);
		return(1);
	}
	std::printf("SimdBlitTest PASSED\n");
	return(0);
}
