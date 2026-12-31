#include "buildingcover.h"
#include "cfxdepth.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

int _Failures = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++_Failures;
	}
}

void Check_Near(float a, float b, float eps, char const * msg)
{
	if (std::fabs(a - b) > eps) {
		std::fprintf(stderr, "FAIL: %s (got %.4f, expected %.4f)\n", msg, a, b);
		++_Failures;
	}
}

void Test_Band_Profile_Columns(void)
{
	BuildingCover::BandProfile prof;
	// South tip of a 4x4 building: local_x = 0, wx = 46, wy = -46, wz = 0 -> front ~ 32.5.
	prof.Add_Vertex(46.0f, -46.0f, 0.0f);
	// Roof peak at center: local_x = 0, wx = 0, wy = 0, wz = 41 -> front ~ 11.8.
	prof.Add_Vertex(0.0f, 0.0f, 41.0f);
	// West wing corner: wx = -46, wy = -46 -> local_x = -65.05, gpy = 0, wz = 20 -> front ~ 5.77.
	prof.Add_Vertex(-46.0f, -46.0f, 20.0f);
	// East wing corner: wx = 46, wy = 46 -> local_x = +65.05, gpy = 0, wz = 20 -> front ~ 5.77.
	prof.Add_Vertex(46.0f, 46.0f, 20.0f);

	Check(prof.Valid, "band profile valid after adding vertices");
	Check_Near(prof.OverallFront, 32.5269f, 0.05f, "overall front captures south tip");

	// Center query sees the south tip.
	Check_Near(prof.Query_Front(0.0f, 24.0f), 32.5269f, 0.05f, "center band includes south tip");
	// West wing query with narrow reach only sees west wing, NOT the south tip 65 px away.
	float const west_front = prof.Query_Front(-65.0f, 20.0f);
	Check(west_front < 10.0f && west_front > 5.0f, "west wing query stays tight to west wing front");
	// East wing query stays tight to east wing.
	float const east_front = prof.Query_Front(65.0f, 20.0f);
	Check(east_front < 10.0f && east_front > 5.0f, "east wing query stays tight to east wing front");
	// Zero reach falls back to overall front.
	Check_Near(prof.Query_Front(-65.0f, 0.0f), prof.OverallFront, 0.001f, "zero reach uses overall front");
}

void Test_Cover_3D_Building_Vs_Foreground_And_Background(void)
{
	// GACNST-like 4x4 3D building at DrawY = 300, Height = 0 (ZAdjust = -1), Front = 33.1.
	float const draw_y = 300.0f;
	int const bldg_zadjust = -1;
	float const front = 33.1f;
	float const bldg_min_key = 32768.0f + float(bldg_zadjust) - draw_y - front;

	// Effect at center cell (at_y = 300, at_z_px = 0).
	int const cover_center = BuildingCover::Cover_For_3D(draw_y, bldg_zadjust, front, 300.0f, 0, 2);
	float const eff_key_center = CfxDepth::Quad_Key(300.0f, -float(cover_center));
	Check(eff_key_center <= bldg_min_key - 1.9f, "center fire/explosion clears 3D building front key");

	// Effect on back (north) footprint cell (at_y = 276, 24 px north of DrawY).
	int const cover_back = BuildingCover::Cover_For_3D(draw_y, bldg_zadjust, front, 276.0f, 0, 2);
	float const eff_key_back = CfxDepth::Quad_Key(276.0f, -float(cover_back));
	Check(eff_key_back <= bldg_min_key - 1.9f, "back-cell fire still clears 3D building front key");
	Check(cover_back == cover_center + 24, "back-cell cover compensates exact row delta");

	// Foreground Titan standing south of GACNST (y = 348, own front = 14 -> key = 32768 - 362).
	float const titan_key = 32768.0f - 348.0f - 14.0f;
	Check(titan_key < eff_key_center - 15.0f, "foreground Titan south of building still occludes fire on building");
	Check(titan_key < eff_key_back - 15.0f, "foreground Titan south of building still occludes back-cell fire");
}

void Test_Footprint_And_Background_Rejection(void)
{
	// NAHAND at cell (72, 101), 2x3 footprint -> leptons [18432..18944] x [25856..26624], base_z = 936.
	int const bx = 72;
	int const by = 101;
	int const bw = 2;
	int const bh = 3;
	int const bz = 936;

	// Center of building cell (72, 102) -> inside.
	Check(BuildingCover::In_Footprint(72 * 256 + 128, 102 * 256 + 128, bz, bx, by, bw, bh, bz),
		"center of building cell matches footprint");
	// Slightly scattered past edge (32 leptons) -> inside tolerance.
	Check(BuildingCover::In_Footprint(72 * 256 - 32, 101 * 256 + 128, bz, bx, by, bw, bh, bz),
		"32-lepton scatter near wall matches footprint");
	// Adjacent north cell center (72, 100) is 128 leptons outside north wall -> MUST NOT match (stays occluded behind building!).
	Check(!BuildingCover::In_Footprint(72 * 256 + 128, 100 * 256 + 128, bz, bx, by, bw, bh, bz),
		"adjacent north cell center rejected so background explosions stay occluded");
	// Adjacent diagonal north cell (71, 100) -> MUST NOT match.
	Check(!BuildingCover::In_Footprint(71 * 256 + 128, 100 * 256 + 128, bz, bx, by, bw, bh, bz),
		"diagonal north cell behind building rejected");
	// High-altitude air burst 700 leptons above -> rejected.
	Check(!BuildingCover::In_Footprint(72 * 256 + 128, 102 * 256 + 128, bz + 700, bx, by, bw, bh, bz),
		"high-altitude air burst rejected");
	// Explosion far below a cliff building -> rejected.
	Check(!BuildingCover::In_Footprint(72 * 256 + 128, 102 * 256 + 128, bz - 256, bx, by, bw, bh, bz),
		"low-ground explosion below cliff building rejected");
}

void Test_ZShape_2D_Cover(void)
{
	// Simulated 8x8 z-shape containing negative bytes (233 -> -23) and positive bytes (52 -> +52).
	std::vector<unsigned char> zbuf(64, static_cast<unsigned char>(256 - 23));
	zbuf[2 * 8 + 4] = 52;
	zbuf[1 * 8 + 6] = 65;

	int const max_all = BuildingCover::ZShape_Max_Byte(zbuf.data(), 8, 8, 0, 0, 8, 8);
	Check(max_all == 65, "ZShape_Max_Byte picks max positive signed byte");

	int const max_left = BuildingCover::ZShape_Max_Byte(zbuf.data(), 8, 8, 0, 0, 5, 8);
	Check(max_left == 52, "ZShape_Max_Byte respects horizontal sub-band");

	int const max_neg_only = BuildingCover::ZShape_Max_Byte(zbuf.data(), 8, 8, 0, 4, 4, 8);
	Check(max_neg_only == -23, "ZShape_Max_Byte decodes negative signed bytes properly");

	// 2D building with body_key = 32460 and max_zs = 52 -> surface_min_key = 32408.
	int const cover = BuildingCover::Cover_For_Key(float(32460 - 52), 300.0f, 0, 2);
	float const eff_key = CfxDepth::Quad_Key(300.0f, -float(cover));
	Check(eff_key <= float(32460 - 52) - 2.0f, "2D z-shaped building cover clears nearest z-shape pixel");
}

void Test_Blast_Box_Depths_And_No_Double_Stack(void)
{
	// Effective_ZAdjust: bit-identical when bldg_cover == 0; never double-stacks -15 onto building cover.
	Check(BuildingCover::Effective_ZAdjust(-15, 0, 0) == -15, "open ground keeps ZAdjust -15");
	Check(BuildingCover::Effective_ZAdjust(-15, 14, 0) == -29, "vehicle-only keeps ZAdjust - veh_cover");
	Check(BuildingCover::Effective_ZAdjust(-15, 0, 36) == -36, "projectile on tall building does not double-stack -15");
	Check(BuildingCover::Effective_ZAdjust(0, 0, 36) == -36, "damage fire on tall building gets full -36");
	Check(BuildingCover::Effective_ZAdjust(-15, 0, 8) == -15, "projectile on low building keeps stronger -15");

	// Effective_Bias: unchanged when cover == 0; avoids stacking 30 + 36 = 66 for flame streams.
	Check_Near(BuildingCover::Effective_Bias(30.0f, 0), 30.0f, 0.001f, "open ground keeps base bias");
	Check_Near(BuildingCover::Effective_Bias(30.0f, 36, 12.0f), 48.0f, 0.001f, "flame stream uses max(30, cover+hw) not 30+cover");

	// Blast_Box_Depths: fireball shifted up by 0.14*rad, ry = 1.08*rad.
	float const origin_y = 300.0f;
	float const rad = 30.0f;
	float const cy = origin_y - 0.14f * rad;
	float const ry = 1.08f * rad;
	float const z_origin = -40.0f;
	float const k0 = CfxDepth::Quad_Key(origin_y, z_origin);

	float z_top = 0.0f, z_bot = 0.0f;
	BuildingCover::Blast_Box_Depths(origin_y, cy, ry, z_origin, z_top, z_bot);

	float const key_bot = CfxDepth::Quad_Key(cy + ry, z_bot);
	float const key_top = CfxDepth::Quad_Key(cy - ry, z_top);
	float const key_mid = CfxDepth::Quad_Key(cy, 0.5f * (z_top + z_bot));

	Check_Near(key_bot, k0, 0.01f, "blast bottom edge stays at K0 instead of sinking +(1/3)*ry behind building");
	Check(key_mid <= k0 + 0.01f, "blast center never behind K0");
	Check(key_top < k0, "blast top rises nearer at -1/3 per row above origin");
	float const expected_top = k0 - (origin_y - (cy - ry)) / 3.0f;
	Check_Near(key_top, expected_top, 0.01f, "blast top matches CfxDepth::Upright slope");

	// Flat_Row: where the ground in front reaches the key the box holds; none further up when the box is no nearer than the ground.
	float const flat_row = BuildingCover::Flat_Row(origin_y, z_origin, -8.0f);
	Check_Near(CfxDepth::Quad_Key(flat_row, -8.0f), k0, 0.01f, "the box meets the ground's depth at Flat_Row");
	Check_Near(BuildingCover::Flat_Row(origin_y, -4.0f, -8.0f), origin_y, 0.01f, "a box behind the ground's depth is flat from its origin");

	// Shifted_Depth keeps rising embers/smoke at exact K0.
	float const ember_y = origin_y - 25.0f;
	float const ember_z = BuildingCover::Shifted_Depth(z_origin, origin_y, ember_y);
	Check_Near(CfxDepth::Quad_Key(ember_y, ember_z), k0, 0.01f, "shifted ember/smoke holds exact K0 depth key");

	// Line_Segment_Depths: flame stream entering a tall 2D/3D building from SW (y0 > y1, c0 = 0, c1 = 60).
	float z0 = -30.0f;
	float z1 = -75.0f;
	BuildingCover::Line_Segment_Depths(210.0f, 195.0f, 0, 60, z0, z1);
	Check_Near(CfxDepth::Quad_Key(210.0f, z0), CfxDepth::Quad_Key(195.0f, z1), 0.01f,
		"entering stream segment keeps front endpoint at least as near as building-covered tip");
	Check_Near(z1, -75.0f, 0.01f, "covered tip depth unchanged");

	// Open-ground stream segment (c0 = 0, c1 = 0) untouched.
	float oz0 = -30.0f, oz1 = -30.0f;
	BuildingCover::Line_Segment_Depths(210.0f, 195.0f, 0, 0, oz0, oz1);
	Check_Near(oz0, -30.0f, 0.001f, "open-ground segment z0 untouched");
	Check_Near(oz1, -30.0f, 0.001f, "open-ground segment z1 untouched");
}

} // namespace

int main(void)
{
	Test_Band_Profile_Columns();
	Test_Cover_3D_Building_Vs_Foreground_And_Background();
	Test_Footprint_And_Background_Rejection();
	Test_ZShape_2D_Cover();
	Test_Blast_Box_Depths_And_No_Double_Stack();

	if (_Failures != 0) {
		std::fprintf(stderr, "%d BuildingCoverTest failure(s)\n", _Failures);
		return 1;
	}
	std::printf("BuildingCoverTest: all checks passed\n");
	return 0;
}
