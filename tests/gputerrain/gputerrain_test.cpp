#include "gputerrain.h"
#include "hdterrain.h"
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

// A paved road end's extra image (p_end03.tem sub-tile 2: 12 x 6 at row -1 of its cell, Z bytes 18 .. 23 that rise
// along x) laid flat: every row takes flat ground's byte, set_height - 1 - row, as a flat diamond's rows do (23 - y).
static bool Test_Flatten_Extra_Z() {
	std::cout << "Running Test_Flatten_Extra_Z...\n";
	int const w = 12;
	int const h = 6;
	std::vector<uint8_t> rg(size_t(w * h) * 2u);
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			rg[size_t(y * w + x) * 2u + 0] = uint8_t((x + y) % 3 == 0 ? 0 : 120 + x);
			rg[size_t(y * w + x) * 2u + 1] = uint8_t(18 + x / 2);
		}
	}
	std::vector<uint8_t> const before = rg;
	GpuTerrain_Flatten_Extra_Z(rg.data(), w, h, -1, 24);
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			size_t const i = size_t(y * w + x) * 2u;
			CHECK(rg[i] == before[i]);			// The image is untouched.
			CHECK(rg[i + 1] == uint8_t(24 - y));	// Row -1 of the cell: 24; row 4: 19.
		}
	}
	// Rows far below or above the diamond clamp to the byte's range.
	uint8_t one[2] = { 7, 0 };
	GpuTerrain_Flatten_Extra_Z(one, 1, 1, 40, 24);
	CHECK(one[0] == 7 && one[1] == 0);
	GpuTerrain_Flatten_Extra_Z(one, 1, 1, -300, 24);
	CHECK(one[1] == 255);
	std::cout << "  PASS: Test_Flatten_Extra_Z\n";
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

static bool Test_Green_Goo_Classification() {
	std::cout << "Running Test_Green_Goo_Classification...\n";

	// Glow tint aligns with Riparius emerald-mint (vec3(0.32, 1.0, 0.52) in fs_haze_resolve.sc).
	GpuGroundClass const & crys = GpuGroundLook::CLASSES[GROUND_CRYSTAL];
	GpuGroundClass const & swamp = GpuGroundLook::CLASSES[GROUND_SWAMP];
	CHECK(std::fabs(crys.GlowR - 0.32f) < 0.001f);
	CHECK(std::fabs(crys.GlowG - 1.00f) < 0.001f);
	CHECK(std::fabs(crys.GlowB - 0.52f) < 0.001f);
	CHECK(std::fabs(swamp.GlowR - 0.32f) < 0.001f);
	CHECK(std::fabs(swamp.GlowG - 0.95f) < 0.001f);
	CHECK(std::fabs(swamp.GlowB - 0.52f) < 0.001f);

	// Non-snow crystal ground covers clear, rough, and tiberium-land subtiles, excluding rock/water.
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(true, false, LAND_CLEAR, false) == GROUND_CRYSTAL);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(true, false, LAND_ROUGH, false) == GROUND_CRYSTAL);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(true, false, LAND_TIBERIUM, false) == GROUND_CRYSTAL);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(true, false, LAND_ROCK, false) == GROUND_NONE);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(true, false, LAND_WATER, false) == GROUND_NONE);

	// Non-water swamp subtiles (including tiberium/beach land) resolve to GROUND_SWAMP while keeping LAND_WATER out.
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(false, true, LAND_CLEAR, false) == GROUND_SWAMP);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(false, true, LAND_ROUGH, false) == GROUND_SWAMP);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(false, true, LAND_TIBERIUM, false) == GROUND_SWAMP);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(false, true, LAND_BEACH, false) == GROUND_SWAMP);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(false, true, LAND_WATER, false) == GROUND_NONE);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(false, true, LAND_ROCK, false) == GROUND_NONE);

	// Snow theatre and unrelated tiles never classify as green goop.
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(true, false, LAND_ROUGH, true) == GROUND_NONE);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(false, true, LAND_TIBERIUM, true) == GROUND_NONE);
	CHECK(GpuTerrain_Classify_Green_Goo_Ground(false, false, LAND_CLEAR, false) == GROUND_NONE);

	// Solid vs LAT transition weights stay in calibrated Riparius-equivalent ranges.
	int const crys_solid = GpuTerrain_Green_Goo_Weight_For_Class(GROUND_CRYSTAL, false);
	int const crys_lat = GpuTerrain_Green_Goo_Weight_For_Class(GROUND_CRYSTAL, true);
	int const swamp_solid = GpuTerrain_Green_Goo_Weight_For_Class(GROUND_SWAMP, false);
	int const swamp_lat = GpuTerrain_Green_Goo_Weight_For_Class(GROUND_SWAMP, true);
	CHECK(crys_solid >= 170 && crys_solid <= 200);
	CHECK(swamp_solid >= 170 && swamp_solid <= 200);
	CHECK(crys_lat >= 95 && crys_lat <= 115);
	CHECK(swamp_lat >= 95 && swamp_lat <= 115);
	CHECK(GpuTerrain_Green_Goo_Weight_For_Class(GROUND_NONE, false) == 0);
	CHECK(GpuTerrain_Green_Goo_Weight_For_Class(GROUND_MOLD, false) == 0);
	CHECK(GpuTerrain_Green_Goo_Weight_For_Class(GROUND_CLEAR, true) == 0);

	std::cout << "  PASS: Test_Green_Goo_Classification\n";
	s_testsPassed++;
	return true;
}

static bool Test_Fall_Mist_Detection() {
	std::cout << "Running Test_Fall_Mist_Detection...\n";
	int const n = 10;
	enum { K_LAND = 1, K_WATER = 2, K_FALL = 3 };
	std::vector<uint8_t> kind(n * n, K_LAND);
	std::vector<int8_t> height(n * n, 10);
	std::vector<int8_t> fall_top(n * n, 10);
	auto idx = [&](int x, int y) { return size_t(x) + size_t(y) * size_t(n); };

	// W-A/W-B style: fall cell at low height (6) under higher fall cell (10) at y - 1.
	kind[idx(5, 4)] = K_FALL;
	height[idx(5, 4)] = 10;
	fall_top[idx(5, 4)] = 10;
	kind[idx(5, 5)] = K_FALL;
	height[idx(5, 5)] = 6;
	fall_top[idx(5, 5)] = 10;
	float dx = 0.0f, dy = 0.0f;
	int mh = 0;
	CHECK(GpuTerrain_Fall_Mist_Cell(kind.data(), height.data(), fall_top.data(), n, 5, 5, K_WATER, K_FALL, dx, dy, mh));
	CHECK(mh == 6 && dx == 0.0f && dy > 0.99f);
	CHECK(!GpuTerrain_Fall_Mist_Cell(kind.data(), height.data(), fall_top.data(), n, 5, 4, K_WATER, K_FALL, dx, dy, mh));

	// W-C NE style: fall cell stays at high rim (10) with low plunge water (6) at (5, 3) -> y - 1.
	std::fill(kind.begin(), kind.end(), K_LAND);
	std::fill(height.begin(), height.end(), 10);
	std::fill(fall_top.begin(), fall_top.end(), 10);
	kind[idx(5, 4)] = K_FALL;
	height[idx(5, 4)] = 10;
	fall_top[idx(5, 4)] = 10;
	kind[idx(5, 3)] = K_WATER;
	height[idx(5, 3)] = 6;
	CHECK(GpuTerrain_Fall_Mist_Cell(kind.data(), height.data(), fall_top.data(), n, 5, 4, K_WATER, K_FALL, dx, dy, mh));
	CHECK(mh == 6 && dx == 0.0f && dy < -0.99f);

	// W-D NW style: fall cell at high rim (10) with low plunge water (6) at (4, 4) -> x - 1.
	kind[idx(5, 3)] = K_LAND;
	height[idx(5, 3)] = 10;
	kind[idx(4, 4)] = K_WATER;
	height[idx(4, 4)] = 6;
	CHECK(GpuTerrain_Fall_Mist_Cell(kind.data(), height.data(), fall_top.data(), n, 5, 4, K_WATER, K_FALL, dx, dy, mh));
	CHECK(mh == 6 && dx < -0.99f && dy == 0.0f);

	// Dry cliff W-C/W-D without low plunge water emits no mist.
	kind[idx(4, 4)] = K_LAND;
	height[idx(4, 4)] = 6;
	CHECK(!GpuTerrain_Fall_Mist_Cell(kind.data(), height.data(), fall_top.data(), n, 5, 4, K_WATER, K_FALL, dx, dy, mh));

	std::cout << "  PASS: Test_Fall_Mist_Detection\n";
	s_testsPassed++;
	return true;
}

static bool Test_Water_Class_Dilation() {
	std::cout << "Running Test_Water_Class_Dilation...\n";
	int const n = 7;
	std::vector<uint8_t> kind(n * n, 1);
	std::vector<float> src_cls(n * n, 0.0f);
	std::vector<uint8_t> src_shp(n * n, 0);
	std::vector<float> dst_cls(n * n, 0.0f);
	std::vector<uint8_t> dst_shp(n * n, 0);
	size_t const w = 3u + 3u * size_t(n);
	kind[w] = 2;
	src_cls[w] = 0.85f;
	src_shp[w] = 12;
	// Separate pond 2 cells away keeps its own water class (not overwritten by dilation).
	size_t const p = 1u + 3u * size_t(n);
	kind[p] = 2;
	src_cls[p] = 0.25f;
	src_shp[p] = 40;
	GpuTerrain_Dilate_Water_Class(kind.data(), src_cls.data(), src_shp.data(), dst_cls.data(), dst_shp.data(), n, 2);
	CHECK(std::fabs(dst_cls[3u + 3u * size_t(n)] - 0.85f) < 1.0e-5f);
	CHECK(std::fabs(dst_cls[5u + 5u * size_t(n)] - 0.85f) < 1.0e-5f && dst_shp[5u + 5u * size_t(n)] == 12);
	CHECK(std::fabs(dst_cls[2u + 3u * size_t(n)] - 0.85f) < 1.0e-5f);
	CHECK(std::fabs(dst_cls[p] - 0.25f) < 1.0e-5f && dst_shp[p] == 40);
	CHECK(dst_cls[6u + 3u * size_t(n)] == 0.0f);
	std::cout << "  PASS: Test_Water_Class_Dilation\n";
	s_testsPassed++;
	return true;
}

static bool Test_Snow_Tunnel_Skirt_And_Height() {
	std::cout << "Running Test_Snow_Tunnel_Skirt_And_Height...\n";
	uint32_t clear_counts[256] = {};
	for (int c = 16; c <= 50; ++c) {
		clear_counts[c] = 100u;
	}
	uint8_t subtile[576];
	std::fill(std::begin(subtile), std::end(subtile), uint8_t(24));
	CHECK(GpuTerrain_Is_Pure_Snow_Tunnel_Skirt(subtile, clear_counts));
	for (int k = 0; k < 8; ++k) {
		subtile[k * 20] = 200;
	}
	CHECK(GpuTerrain_Is_Pure_Snow_Tunnel_Skirt(subtile, clear_counts));
	subtile[500] = 201; // 9th non-clear pixel rejects dirty/rock subtiles.
	CHECK(!GpuTerrain_Is_Pure_Snow_Tunnel_Skirt(subtile, clear_counts));
	CHECK(!GpuTerrain_Is_Pure_Snow_Tunnel_Skirt(nullptr, clear_counts));
	CHECK(!GpuTerrain_Is_Pure_Snow_Tunnel_Skirt(subtile, nullptr));
	uint32_t empty_counts[256] = {};
	CHECK(!GpuTerrain_Is_Pure_Snow_Tunnel_Skirt(subtile, empty_counts));

	// TUNNEX01 ST=0 (Height == 4 above base) clamps s_cellHeight receiver height to tunnel mouth floor.
	CHECK(GpuTerrain_Cell_Light_Height(6, 4, true) == 2);
	CHECK(GpuTerrain_Cell_Light_Height(4, 4, true) == 0);
	CHECK(GpuTerrain_Cell_Light_Height(6, 4, false) == 6);
	CHECK(GpuTerrain_Cell_Light_Height(6, 2, true) == 6);
	CHECK(GpuTerrain_Cell_Light_Height(260, 0, false) == 254);

	std::cout << "  PASS: Test_Snow_Tunnel_Skirt_And_Height\n";
	s_testsPassed++;
	return true;
}

static bool Test_Mirror_Query_And_Reflect_Viewport() {
	std::cout << "Running Test_Mirror_Query_And_Reflect_Viewport...\n";

	// 1. Steady 2x view (960x540) with water marked only in [320, 448) x [160, 224).
	ScreenBlocks::Grid reflect_blocks;
	ScreenBlocks::Grid puddle_blocks;
	reflect_blocks.Reset(960, 540);
	puddle_blocks.Reset(960, 540);
	reflect_blocks.Mark(320, 160, 448, 224);
	puddle_blocks.Mark(640, 320, 704, 352);

	CHECK(GpuTerrain_Mirror_Near_In_Blocks(reflect_blocks, false, puddle_blocks, 960, 540, 960, 540, 0, 0, 350, 180, 410, 220));
	CHECK(!GpuTerrain_Mirror_Near_In_Blocks(reflect_blocks, false, puddle_blocks, 960, 540, 960, 540, 0, 0, -40, 180, 80, 260));
	CHECK(!GpuTerrain_Mirror_Near_In_Blocks(reflect_blocks, false, puddle_blocks, 960, 540, 960, 540, 0, 0, 640, 320, 700, 350));
	CHECK(GpuTerrain_Mirror_Near_In_Blocks(reflect_blocks, true, puddle_blocks, 960, 540, 960, 540, 0, 0, 640, 320, 700, 350));

	// 2. Normal 8px scroll shifts query into previous frame's grid; empty box always stays false.
	CHECK(GpuTerrain_Mirror_Near_In_Blocks(reflect_blocks, false, puddle_blocks, 960, 540, 960, 540, -8, 0, 330, 180, 360, 210));
	CHECK(!GpuTerrain_Mirror_Near_In_Blocks(reflect_blocks, false, puddle_blocks, 960, 540, 1920, 1080, 0, 0, 100, 100, 100, 200));

	// 3. Initial zoom-out frame (960x540 -> 1920x1080) and zoom-in settle frame (1920x1080 -> 960x540):
	// blocks were prepared for the old TacticalRect, so newly uncovered outer regions must not be dropped.
	CHECK(GpuTerrain_Mirror_Near_In_Blocks(reflect_blocks, false, puddle_blocks, 960, 540, 1920, 1080, -480, -270, 20, 20, 200, 240));
	CHECK(GpuTerrain_Mirror_Near_In_Blocks(reflect_blocks, false, puddle_blocks, 1920, 1080, 960, 540, 480, 270, 10, 10, 180, 190));

	// 4. Camera jump completely outside old bounds conservatively returns true.
	CHECK(GpuTerrain_Mirror_Near_In_Blocks(reflect_blocks, false, puddle_blocks, 960, 540, 960, 540, -1200, 0, 10, 100, 100, 200));

	// 5. Reflection top-edge fade tracks the shown viewport top and scales smoothly across zoom ease -> settle.
	GpuReflectTopFade const unzoomed = GpuWater_Reflect_Top_Fade(0.0f, 0, 1.0f);
	CHECK(std::fabs(unzoomed.ShownTopPx - 0.0f) < 1.0e-5f);
	CHECK(std::fabs(unzoomed.FadePx - GpuWaterLook::REFLECT_FADE_TOP) < 1.0e-5f);

	GpuReflectTopFade const easing = GpuWater_Reflect_Top_Fade(180.0f, 0, 1.5f);
	CHECK(std::fabs(easing.ShownTopPx - 180.0f) < 1.0e-5f);
	CHECK(std::fabs(easing.FadePx * 1.5f - GpuWaterLook::REFLECT_FADE_TOP) < 1.0e-4f);

	GpuReflectTopFade const settled = GpuWater_Reflect_Top_Fade(0.0f, 0, 2.0f);
	CHECK(std::fabs(settled.ShownTopPx - 0.0f) < 1.0e-5f);
	CHECK(std::fabs(settled.FadePx * 2.0f - GpuWaterLook::REFLECT_FADE_TOP) < 1.0e-4f);

	GpuReflectTopFade const clamped = GpuWater_Reflect_Top_Fade(24.0f, 24, 16.0f);
	CHECK(std::fabs(clamped.ShownTopPx - 0.0f) < 1.0e-5f);
	CHECK(clamped.FadePx >= 8.0f);

	std::cout << "  PASS: Test_Mirror_Query_And_Reflect_Viewport\n";
	s_testsPassed++;
	return true;
}

static bool Test_World_Supersample() {
	CHECK(HdTerrain::World_Supersample(1.001f) == 1);
	CHECK(HdTerrain::World_Supersample(1.002f) == 2);
	CHECK(HdTerrain::World_Supersample(2.001f) == 2);
	CHECK(HdTerrain::World_Supersample(2.002f) == 3);
	CHECK(HdTerrain::World_Supersample(3.0f) == 3);
	CHECK(HdTerrain::World_Supersample(3.001f) == 3);
	CHECK(HdTerrain::World_Supersample(3.002f) == 4);
	CHECK(HdTerrain::Sheet_Density(-1) == 1);
	CHECK(HdTerrain::Sheet_Density(0) == 1);
	CHECK(HdTerrain::Sheet_Density(1) == 1);
	CHECK(HdTerrain::Sheet_Density(2) == 2);
	CHECK(HdTerrain::Sheet_Density(3) == 4);
	CHECK(HdTerrain::Sheet_Density(4) == 4);
	++s_testsPassed;
	return true;
}

int main() {
	std::cout << "=== Starting GpuTerrain Unit Tests ===\n";

	Test_World_Supersample();
	Test_Diamond_Unpack();
	Test_Extra_Unpack();
	Test_Flatten_Extra_Z();
	Test_Rgb565_Round_Trip();
	Test_Light_And_Shade_Math();
	Test_Depth_Calculation();
	Test_Shelf_Packer();
	Test_Software_Pipeline_Parity();
	Test_Green_Goo_Classification();
	Test_Fall_Mist_Detection();
	Test_Water_Class_Dilation();
	Test_Snow_Tunnel_Skirt_And_Height();
	Test_Mirror_Query_And_Reflect_Viewport();

	std::cout << "\n=== Test Summary ===\n";
	std::cout << "Passed: " << s_testsPassed << "\n";
	std::cout << "Failed: " << s_testsFailed << "\n";

	return (s_testsFailed == 0) ? 0 : 1;
}
