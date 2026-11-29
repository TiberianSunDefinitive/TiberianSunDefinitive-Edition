#include "gputerrain.h"
#include <iostream>
#include <vector>
#include <cmath>
#include <cassert>
#include <cstring>

static int s_testsPassed = 0;
static int s_testsFailed = 0;

#define CHECK(cond) do { \
	if (!(cond)) { \
		std::cout << "  FAIL: " << #cond << " at line " << __LINE__ << "\n"; \
		s_testsFailed++; \
		return false; \
	} \
} while(0)

static bool Test_Diamond_Unpack() {
	std::cout << "Running Test_Diamond_Unpack...\n";
	
	// Build 576 bytes with non-zero values, and index 0 at multiple positions
	uint8_t src_576[576];
	for (int i = 0; i < 576; ++i) {
		src_576[i] = (uint8_t)((i % 254) + 1);
	}
	// Inject 0 at specific positions
	src_576[0] = 0;
	src_576[100] = 0;
	src_576[575] = 0;

	uint8_t dst_rg8[48 * 24 * 2];
	std::memset(dst_rg8, 0xCC, sizeof(dst_rg8));

	GpuTerrain_Unpack_Diamond_Rg8(src_576, dst_rg8);

	// Verify outputs 576 pixels (each pixel has r and g, total 576 pairs? Wait, dst_48x24_rg8 is 48*24 pixels, 2 bytes per pixel = 1152 bytes)
	// Let's verify mask and values
	// Row 0 has 4 pixels [22..25], row 11 has 48 [0..47], row 12 has 44 [2..45], row 22 has 4 [22..25], row 23 has 0 pixels
	// Let's check row 0
	for (int x = 0; x < 48; ++x) {
		uint8_t r = dst_rg8[(0 * 48 + x) * 2 + 0];
		uint8_t g = dst_rg8[(0 * 48 + x) * 2 + 1];
		if (x >= 22 && x <= 25) {
			CHECK(g == 255); // mask == 255 even when src == 0
		} else {
			CHECK(g == 0);
			CHECK(r == 0);
		}
	}

	// Row 23 should have 0 pixels (mask == 0 for all x)
	for (int x = 0; x < 48; ++x) {
		uint8_t g = dst_rg8[(23 * 48 + x) * 2 + 1];
		CHECK(g == 0);
	}

	// Also verify Z8 unpack
	uint8_t dst_r8[48 * 24];
	std::memset(dst_r8, 0x55, sizeof(dst_r8));
	GpuTerrain_Unpack_Diamond_Z8(src_576, dst_r8);
	// Row 0 mask & payload check (src_576[0] == 0, [1..3] == 2..4)
	int z_idx = 0;
	for (int y = 0; y < 24; ++y) {
		int half = 0;
		if (y <= 11) {
			half = 2 * (y + 1);
		} else if (y <= 22) {
			half = 2 * (23 - y);
		}
		int const min_x = 24 - half;
		int const max_x = 24 + half;
		for (int x = 0; x < 48; ++x) {
			uint8_t const z = dst_r8[y * 48 + x];
			if (x >= min_x && x < max_x) {
				CHECK(z == src_576[z_idx++]);
			} else {
				CHECK(z == 0);
			}
		}
	}
	CHECK(z_idx == 576);

	std::cout << "  PASS: Test_Diamond_Unpack\n";
	s_testsPassed++;
	return true;
}

static bool Test_Extra_Unpack() {
	std::cout << "Running Test_Extra_Unpack...\n";
	int width = 16;
	int height = 12;
	std::vector<uint8_t> src(width * height);
	for (int i = 0; i < width * height; ++i) {
		src[i] = (uint8_t)(i % 256);
	}
	src[0] = 0; // transparent
	src[5] = 42; // opaque

	std::vector<uint8_t> dst_rg8(width * height * 2);
	std::memset(dst_rg8.data(), 0xCC, dst_rg8.size());

	GpuTerrain_Unpack_Extra_Rg8(src.data(), width, height, dst_rg8.data());

	for (int i = 0; i < width * height; ++i) {
		uint8_t r = dst_rg8[i * 2 + 0];
		uint8_t g = dst_rg8[i * 2 + 1];
		if (src[i] == 0) {
			CHECK(g == 0);
			CHECK(r == 0);
		} else {
			CHECK(g == 255);
			CHECK(r == src[i]);
		}
	}

	std::cout << "  PASS: Test_Extra_Unpack\n";
	s_testsPassed++;
	return true;
}

static bool Test_Rgb565_Round_Trip() {
	std::cout << "Running Test_Rgb565_Round_Trip...\n";

	// Verify specific values first
	uint32_t bgra_zero = GpuTerrain_Rgb565_To_Bgra8(0x0000);
	CHECK(bgra_zero == 0xFF000000);

	uint32_t bgra_max = GpuTerrain_Rgb565_To_Bgra8(0xFFFF);
	CHECK(bgra_max == 0xFFFFFFFF);

	uint32_t bgra_red = GpuTerrain_Rgb565_To_Bgra8(0xF800);
	CHECK(bgra_red == 0xFFFF0000); // B=0, G=0, R=255, A=255

	// Loop all 65,536 values
	for (uint32_t c = 0; c < 65536; ++c) {
		uint16_t orig = (uint16_t)c;
		uint32_t bgra = GpuTerrain_Rgb565_To_Bgra8(orig);
		uint8_t a = (uint8_t)(bgra >> 24);
		CHECK(a == 0xFF);
		uint16_t roundtrip = GpuTerrain_Bgra8_To_Rgb565(bgra);
		CHECK(roundtrip == orig);
	}

	std::cout << "  PASS: Test_Rgb565_Round_Trip\n";
	s_testsPassed++;
	return true;
}

static bool Test_Light_And_Shade_Math() {
	std::cout << "Running Test_Light_And_Shade_Math...\n";

	CHECK(GpuTerrain_Compute_Shade(-100) == 0);
	CHECK(GpuTerrain_Compute_Shade(0) == 0);
	CHECK(GpuTerrain_Compute_Shade(1000) == 127);
	CHECK(GpuTerrain_Compute_Shade(2000) == 254);
	CHECK(GpuTerrain_Compute_Shade(9999) == 254);

	CHECK(GpuTerrain_Quantize_Light(1.0f) == 127);
	CHECK(GpuTerrain_Quantize_Light(0.0f) == 0);
	CHECK(GpuTerrain_Quantize_Light(-0.25f) == 0);
	CHECK(GpuTerrain_Quantize_Light(2.0f) == 254);
	CHECK(GpuTerrain_Quantize_Light(3.0f) == 255);

	std::cout << "  PASS: Test_Light_And_Shade_Math\n";
	s_testsPassed++;
	return true;
}

static bool Test_Depth_Calculation() {
	std::cout << "Running Test_Depth_Calculation...\n";

	uint16_t d1 = GpuTerrain_Compute_Base_Depth(100, 15, 0);
	CHECK(d1 == (uint16_t)(0x8000 - 100 - 15));

	uint16_t d2 = GpuTerrain_Compute_Base_Depth(100, 15, 3);
	// (3 * 15) / -2 = -22, plus -set_height (-15)
	uint16_t expected_d2 = (uint16_t)(0x8000 - 100 - 15 + (-22));
	CHECK(d2 == expected_d2);

	// Increasing drawpoint_y strictly decreases depth
	uint16_t prev_depth = GpuTerrain_Compute_Base_Depth(100, 15, 0);
	for (int y = 101; y <= 200; ++y) {
		uint16_t cur_depth = GpuTerrain_Compute_Base_Depth(y, 15, 0);
		CHECK(cur_depth < prev_depth);
		prev_depth = cur_depth;
	}

	std::cout << "  PASS: Test_Depth_Calculation\n";
	s_testsPassed++;
	return true;
}

static bool Test_Shelf_Packer() {
	std::cout << "Running Test_Shelf_Packer...\n";

	GpuShelfPacker packer;
	packer.Init(256, 256, 1);

	int x1, y1, x2, y2;
	bool ok1 = packer.Alloc(48, 24, x1, y1);
	CHECK(ok1);
	CHECK(x1 >= 0 && y1 >= 0);

	bool ok2 = packer.Alloc(48, 24, x2, y2);
	CHECK(ok2);
	// Verify zero overlaps and 1px spacing
	// x2 should be x1 + 48 + 1 = 49 (or wrapped if row full, but 256 width fits several 48+1)
	CHECK(x2 >= x1 + 48 + 1);

	// Test Reset
	packer.Reset();
	int rx, ry;
	bool ok_reset = packer.Alloc(48, 24, rx, ry);
	CHECK(ok_reset);
	CHECK(rx == packer.CursorX - 48 - packer.Padding || rx == 0); // basic check

	// Test rejection when full
	packer.Init(64, 32, 1);
	int dummy_x, dummy_y;
	CHECK(packer.Alloc(60, 30, dummy_x, dummy_y));
	// Next large allocation should fail
	bool ok_full = packer.Alloc(60, 30, dummy_x, dummy_y);
	CHECK(!ok_full);

	std::cout << "  PASS: Test_Shelf_Packer\n";
	s_testsPassed++;
	return true;
}

static bool Test_Software_Pipeline_Parity() {
	std::cout << "Running Test_Software_Pipeline_Parity...\n";

	int constexpr levels = 32;
	// Construct synthetic 256x256 band_remap matching AlphaLightingRemapClass scaling
	std::vector<uint8_t> band_remap(256 * 256);
	for (int shade = 0; shade < 256; ++shade) {
		for (int alpha = 0; alpha < 256; ++alpha) {
			int const band = std::clamp((shade * alpha * levels) / (127 * 255), 0, levels - 1);
			band_remap[shade * 256 + alpha] = static_cast<uint8_t>(band);
		}
	}

	// Construct synthetic 32x256 IntensityTranslator (565) and matching BGRA8 LUT
	std::vector<uint16_t> intensity_lut_565(levels * 256);
	std::vector<uint32_t> intensity_lut_bgra(levels * 256);
	for (int band = 0; band < levels; ++band) {
		for (int pal = 0; pal < 256; ++pal) {
			int const r5 = std::min(31, (pal * (band + 1)) / (levels * 8));
			int const g6 = std::min(63, ((pal ^ 0x2A) * (band + 1)) / (levels * 4));
			int const b5 = std::min(31, ((255 - pal) * (band + 1)) / (levels * 8));
			uint16_t const c565 = static_cast<uint16_t>((r5 << 11) | (g6 << 5) | b5);
			intensity_lut_565[band * 256 + pal] = c565;
			intensity_lut_bgra[band * 256 + pal] = GpuTerrain_Rgb565_To_Bgra8(c565);
		}
	}

	// Unpack synthetic 576-px diamond (with opaque pal==0 included)
	uint8_t diamond_src[576];
	for (int i = 0; i < 576; ++i) {
		diamond_src[i] = static_cast<uint8_t>(i % 256);
	}
	std::vector<uint8_t> diamond_rg8(48 * 24 * 2);
	GpuTerrain_Unpack_Diamond_Rg8(diamond_src, diamond_rg8.data());

	int const alphas[] = { 0, 64, 127, 200, 255 };
	int const brightness = 1000;
	int const shade = GpuTerrain_Compute_Shade(brightness);

	for (int alpha : alphas) {
		float const rt_light = float(alpha) / 127.0f;
		int const gpu_alpha = GpuTerrain_Quantize_Light(rt_light);
		CHECK(gpu_alpha == alpha);

		int src_cursor = 0;
		for (int py = 0; py < 24; ++py) {
			for (int px = 0; px < 48; ++px) {
				size_t const idx = size_t(py) * 48u + size_t(px);
				uint8_t const tex_pal = diamond_rg8[idx * 2 + 0];
				uint8_t const tex_mask = diamond_rg8[idx * 2 + 1];
				if (tex_mask == 0) {
					continue;
				}
				uint8_t const cpu_pal = diamond_src[src_cursor++];
				uint8_t const cpu_band = band_remap[shade * 256 + alpha];
				uint16_t const cpu_565 = intensity_lut_565[cpu_band * 256 + cpu_pal];

				uint8_t const gpu_band = band_remap[shade * 256 + gpu_alpha];
				uint32_t const gpu_bgra = intensity_lut_bgra[gpu_band * 256 + tex_pal];
				uint16_t const gpu_565 = GpuTerrain_Bgra8_To_Rgb565(gpu_bgra);

				CHECK(cpu_565 == gpu_565);
			}
		}
		CHECK(src_cursor == 576);
	}

	std::cout << "  PASS: Test_Software_Pipeline_Parity\n";
	s_testsPassed++;
	return true;
}

int main() {
	std::cout << "=== Starting GpuTerrain Unit Tests ===\n";

	Test_Diamond_Unpack();
	Test_Extra_Unpack();
	Test_Rgb565_Round_Trip();
	Test_Light_And_Shade_Math();
	Test_Depth_Calculation();
	Test_Shelf_Packer();
	Test_Software_Pipeline_Parity();

	std::cout << "\n=== Test Summary ===\n";
	std::cout << "Passed: " << s_testsPassed << "\n";
	std::cout << "Failed: " << s_testsFailed << "\n";

	return (s_testsFailed == 0) ? 0 : 1;
}
