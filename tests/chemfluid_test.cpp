// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "../code/vfxdemo.h"

namespace CF = VfxDemo::ChemFluid;

static int g_fails = 0;

static void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_fails;
	}
}

static void Test_Iso_Round_Trip()
{
	float const zs[] = { 0.0f, 416.0f, 520.0f, 936.0f, 1248.0f };
	float const xs[] = { -512.0f, 0.0f, 128.0f, 2560.5f, 12345.25f };
	float const ys[] = { -256.0f, 0.0f, 384.0f, 1792.75f, 9876.5f };

	for (float wz : zs) {
		for (float wx : xs) {
			for (float wy : ys) {
				float px = 0.0f, py = 0.0f, rwx = 0.0f, rwy = 0.0f;
				CF::Iso_Project(wx, wy, wz, px, py);
				CF::Iso_Ray_World_XY(px, py, wz, rwx, rwy);
				Expect(std::fabs(rwx - wx) < 0.01f && std::fabs(rwy - wy) < 0.01f,
					"Iso_Project <-> Iso_Ray_World_XY round-trip < 0.01 lep");
			}
		}
	}
}

static void Test_Iso_Ray_Invariance()
{
	float const wx0 = 1024.0f, wy0 = 2048.0f, wz0 = 624.0f;
	float const dwx = -128.0f, dwy = -128.0f, dwz = -104.0f;
	float const tac_y = 300.0f;

	float px0 = 0.0f, py0 = 0.0f, px1 = 0.0f, py1 = 0.0f;
	CF::Iso_Project(wx0, wy0, wz0, px0, py0);
	CF::Iso_Project(wx0 + dwx, wy0 + dwy, wz0 + dwz, px1, py1);

	Expect(std::fabs(px1 - px0) < 1.0e-4f, "Ray step preserves px_abs");
	Expect(std::fabs(py1 - py0) < 1.0e-4f, "Ray step preserves py_abs");
	Expect(std::fabs(dwx / CF::VOX_XY_LEP - (-1.0f)) < 1.0e-5f, "Ray step dVx == -1");
	Expect(std::fabs(dwy / CF::VOX_XY_LEP - (-1.0f)) < 1.0e-5f, "Ray step dVy == -1");
	Expect(std::fabs(dwz / CF::VOX_Z_LEP - (-2.0f)) < 1.0e-5f, "Ray step dVz == -2");

	float const dk0 = CF::Depth_Key(py0 - tac_y, wz0);
	float const dk1 = CF::Depth_Key(py1 - tac_y, wz0 + dwz);
	Expect(std::fabs((dk1 - dk0) - 12.0f) < 1.0e-4f, "Depth_Key increases by +12.0f along ray step");
}

static void Test_Atlas_And_Clamp()
{
	std::vector<uint8_t> occ(size_t(CF::ATLAS_W) * size_t(CF::ATLAS_H), 0u);
	for (int slot = 0; slot < CF::MAX_DOMAINS; ++slot) {
		for (int iz = 0; iz < CF::NZ; ++iz) {
			int ox = -1, oy = -1;
			CF::Atlas_Slice_Origin(slot, iz, ox, oy);
			Expect(ox >= 0 && ox + CF::NX <= CF::ATLAS_W, "Atlas ox in [0..ATLAS_W)");
			Expect(oy >= 0 && oy + CF::NY <= CF::ATLAS_H, "Atlas oy in [0..ATLAS_H)");
			for (int iy = 0; iy < CF::NY; ++iy) {
				for (int ix = 0; ix < CF::NX; ++ix) {
					size_t const idx = size_t(oy + iy) * size_t(CF::ATLAS_W) + size_t(ox + ix);
					Expect(occ[idx] == 0u, "Atlas slices strictly disjoint");
					occ[idx] = 1u;
				}
			}
		}
	}
	for (uint8_t v : occ) {
		Expect(v == 1u, "Atlas fully tiled across 2 domains x 24 slices");
	}

	int ox = 0, oy = 0, ox0 = 0, oy0 = 0, ox_last = 0, oy_last = 0;
	CF::Atlas_Slice_Origin(0, -5, ox, oy);
	CF::Atlas_Slice_Origin(0, 0, ox0, oy0);
	Expect(ox == ox0 && oy == oy0, "Atlas_Slice_Origin clamps iz < 0");
	CF::Atlas_Slice_Origin(1, 99, ox, oy);
	CF::Atlas_Slice_Origin(1, CF::NZ - 1, ox_last, oy_last);
	Expect(ox == ox_last && oy == oy_last, "Atlas_Slice_Origin clamps iz >= NZ");

	float cx = 0.0f, cy = 0.0f;
	CF::Clamp_Sample_XY(-10.0f, 100.0f, cx, cy);
	Expect(cx == 0.5f && cy == float(CF::NY) - 0.5f, "Clamp_Sample_XY clamps outer bounds");
	CF::Clamp_Sample_XY(12.25f, 34.75f, cx, cy);
	Expect(cx == 12.25f && cy == 34.75f, "Clamp_Sample_XY preserves interior coords");
}

static void Test_Cluster_And_Shift_Conservation()
{
	Expect(CF::Cluster_Span_Fits(10, 20, 37, 47, 28), "Span 27 fits in 28");
	Expect(!CF::Cluster_Span_Fits(10, 20, 38, 47, 28), "Span 28 rejected by max_span 28");
	Expect(!CF::Cluster_Span_Fits(10, 20, 37, 48, 28), "Y span 28 rejected by max_span 28");

	int origin_cx = 10, origin_cy = 15, origin_lz = 2;
	float const world_x = 4096.0f, world_y = 5120.0f, world_z = 624.0f;
	float const old_vx = (world_x - float(origin_cx) * CF::CELL_LEP) / CF::VOX_XY_LEP;
	float const old_vy = (world_y - float(origin_cy) * CF::CELL_LEP) / CF::VOX_XY_LEP;
	float const old_vz = (world_z - float(origin_lz) * CF::LEVEL_LEP) / CF::VOX_Z_LEP;

	int const dx_cells = 3, dy_cells = -2, dz_levels = 1;
	origin_cx += dx_cells;
	origin_cy += dy_cells;
	origin_lz += dz_levels;
	int const shift_vx = dx_cells * 2;
	int const shift_vy = dy_cells * 2;
	int const shift_vz = dz_levels * 2;

	float const new_vx = (world_x - float(origin_cx) * CF::CELL_LEP) / CF::VOX_XY_LEP;
	float const new_vy = (world_y - float(origin_cy) * CF::CELL_LEP) / CF::VOX_XY_LEP;
	float const new_vz = (world_z - float(origin_lz) * CF::LEVEL_LEP) / CF::VOX_Z_LEP;

	Expect(std::fabs((old_vx - float(shift_vx)) - new_vx) < 1.0e-5f, "Integer X shift conservation");
	Expect(std::fabs((old_vy - float(shift_vy)) - new_vy) < 1.0e-5f, "Integer Y shift conservation");
	Expect(std::fabs((old_vz - float(shift_vz)) - new_vz) < 1.0e-5f, "Integer Z shift conservation");
}

static float Dec(uint8_t q)
{
	return (float(q) / 255.0f) * 2.0f - 1.0f;
}

static void Test_Synthetic_Bridge_And_Normals()
{
	// Mirror exact Voxelize_Domain solid test for a 4-level bridge (z_gl=520, z_deck=936, slab=[858..936])
	// plus a vertical cliff wall on the west (ix < 32).
	std::vector<uint8_t> solid(size_t(CF::NX) * size_t(CF::NY) * size_t(CF::NZ), 0u);
	int const origin_lz = 0;
	int const z_gl = 520;
	int const z_deck = z_gl + int(CF::BRIDGE_LEP); // 936

	for (int iy = 0; iy < CF::NY; ++iy) {
		for (int ix = 0; ix < CF::NX; ++ix) {
			bool const bridge_col = (ix >= 32 && ix < 36 && iy >= 30 && iy < 34);
			bool const cliff_col = (ix < 32);
			for (int iz = 0; iz < CF::NZ; ++iz) {
				float const z_center = (float(origin_lz) + (float(iz) + 0.5f) * 0.5f) * CF::LEVEL_LEP;
				bool s = (z_center <= float(z_gl));
				if (!s && bridge_col && z_center >= float(z_deck) - 78.0f && z_center <= float(z_deck)) {
					s = true;
				}
				if (!s && cliff_col && z_center <= float(z_deck)) {
					s = true;
				}
				solid[(size_t(iz) * CF::NY + size_t(iy)) * CF::NX + size_t(ix)] = s ? 1u : 0u;
			}
		}
	}

	auto at = [&solid](int x, int y, int z) -> uint8_t {
		int const cx = std::clamp(x, 0, CF::NX - 1);
		int const cy = std::clamp(y, 0, CF::NY - 1);
		int const cz = std::clamp(z, 0, CF::NZ - 1);
		return solid[(size_t(cz) * CF::NY + size_t(cy)) * CF::NX + size_t(cx)];
	};

	// Verify exact 6 open-air voxels (iz=10..15) beneath exact 2 solid deck slab voxels (iz=16..17).
	int air_under = 0, deck_solid = 0;
	for (int iz = 0; iz < CF::NZ; ++iz) {
		uint8_t const v = at(34, 32, iz);
		if (iz <= 9) {
			Expect(v == 1u, "Bridge terrain solid for iz <= 9");
		} else if (iz >= 10 && iz <= 15) {
			Expect(v == 0u, "Bridge underpass air for iz = 10..15");
			air_under += (v == 0u) ? 1 : 0;
		} else if (iz == 16 || iz == 17) {
			Expect(v == 1u, "Bridge deck slab solid for iz = 16..17");
			deck_solid += (v == 1u) ? 1 : 0;
		} else {
			Expect(v == 0u, "Air above bridge deck for iz >= 18");
		}
	}
	Expect(air_under == 6, "Exactly 6 open-air voxels under 4-level bridge");
	Expect(deck_solid == 2, "Exactly 2 solid voxels in bridge deck slab");

	auto normal_at = [&at](int x, int y, int z, uint8_t & g, uint8_t & b, uint8_t & a) {
		float nx = float(at(x - 1, y, z)) - float(at(x + 1, y, z));
		float ny = float(at(x, y - 1, z)) - float(at(x, y + 1, z));
		float nz = float(at(x, y, z - 1)) - float(at(x, y, z + 1));
		float const len = std::sqrt(nx * nx + ny * ny + nz * nz);
		if (len > 1.0e-4f) { nx /= len; ny /= len; nz /= len; }
		else { nx = 0.0f; ny = 0.0f; nz = 1.0f; }
		CF::Vox_Normal_Encode(nx, ny, nz, g, b, a);
	};

	uint8_t g = 0, b = 0, a = 0;
	// Floor surface (iz=10 has terrain below at 9, air above at 11) -> nz = +1.
	normal_at(40, 32, 10, g, b, a);
	Expect(Dec(a) > 0.99f && std::fabs(Dec(g)) < 0.01f && std::fabs(Dec(b)) < 0.01f, "Floor normal points +Z");
	// Underside of bridge deck (iz=15 has air below at 14, deck above at 16) -> nz = -1.
	normal_at(34, 32, 15, g, b, a);
	Expect(Dec(a) < -0.99f, "Bridge underside normal points -Z");
	// East-facing cliff wall at (32, 32, 12) (solid at x=31, air at x=33) -> nx = +1.
	normal_at(32, 32, 12, g, b, a);
	Expect(Dec(g) > 0.99f && std::fabs(Dec(b)) < 0.01f && std::fabs(Dec(a)) < 0.01f, "East-facing cliff normal points +X");
}

static void Test_Climb_Step()
{
	float z = 520.0f;
	float const target = 936.0f;
	float const max_step = 36.0f;
	int ticks = 0;
	while (z < target && ticks < 64) {
		float const next = CF::Climb_Step(z, target, max_step);
		Expect(next > z, "Climb_Step strictly increases uphill");
		Expect((next - z) <= max_step + 1.0e-4f, "Climb_Step respects max_step_lep");
		Expect(next <= target, "Climb_Step never overshoots target_z");
		z = next;
		++ticks;
	}
	Expect(z == target, "Climb_Step reaches exact target_z");
	Expect(ticks >= 10 && ticks <= 20, "Climb_Step converges smoothly (~12-16 ticks for 416 lep)");
	Expect(CF::Climb_Step(936.0f, 520.0f, max_step) == 520.0f, "Climb_Step returns target_z immediately when target <= current");
}

int main()
{
	Test_Iso_Round_Trip();
	Test_Iso_Ray_Invariance();
	Test_Atlas_And_Clamp();
	Test_Cluster_And_Shift_Conservation();
	Test_Synthetic_Bridge_And_Normals();
	Test_Climb_Step();

	if (g_fails != 0) {
		std::fprintf(stderr, "FAILED: %d assertion(s)\n", g_fails);
		return 1;
	}
	std::printf("PASS: all ChemFluid tests passed\n");
	return 0;
}
