/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "elevrail.h"
#include "halfcliff.h"
#include "meshpose.h"
#include "railtraffic.h"
#include "tunnelroof.h"
#include "tunnelset.h"

#include <cmath>
#include <cstdio>

static int g_failures = 0;

#define CHECK(expr) do { \
	if (!(expr)) { \
		std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
		++g_failures; \
	} \
} while (0)

int main()
{
	// 1. Cliff height matching: Half == HalfCliff::LEVELS (2), Max == 4.
	CHECK(ElevRail::HALF_LEVELS == HalfCliff::LEVELS);
	CHECK(ElevRail::HALF_LEVELS == 2);
	CHECK(ElevRail::MAX_LEVELS == 4);

	// 2. Overlay ID classification & legacy 8-bit OverlayPack fit (<= 254).
	CHECK(static_cast<int>(OVERLAY_ELEVRAIL_HALF) <= 254);
	CHECK(static_cast<int>(OVERLAY_ELEVRAIL_MAX) <= 254);
	CHECK(static_cast<int>(OVERLAY_ELEVRAIL_RAMP) <= 254);
	CHECK(ElevRail::Is_Elevated_Rail(OVERLAY_ELEVRAIL_HALF));
	CHECK(ElevRail::Is_Elevated_Rail(OVERLAY_ELEVRAIL_MAX));
	CHECK(ElevRail::Is_Elevated_Rail(OVERLAY_ELEVRAIL_RAMP));
	CHECK(!ElevRail::Is_Elevated_Rail(OVERLAY_TRAIN_01));
	CHECK(ElevRail::Is_Elevated_Deck(OVERLAY_ELEVRAIL_HALF));
	CHECK(ElevRail::Is_Elevated_Deck(OVERLAY_ELEVRAIL_MAX));
	CHECK(!ElevRail::Is_Elevated_Deck(OVERLAY_ELEVRAIL_RAMP));
	CHECK(ElevRail::Is_Elevated_Ramp(OVERLAY_ELEVRAIL_RAMP));
	CHECK(ElevRail::DECK_FRAME_COUNT == 44);
	CHECK(ElevRail::RAMP_STEPS == 8);
	CHECK(ElevRail::RAMP_FRAMES == 64);

	// 3. Discrete deck levels for 4-cell ground -> half (+2) and 4-cell half -> max (+4) ramp progression.
	CHECK(ElevRail::Deck_Height_Levels(OVERLAY_ELEVRAIL_HALF, 0) == 2);
	CHECK(ElevRail::Deck_Height_Levels(OVERLAY_ELEVRAIL_MAX, 0) == 4);
	for (int d = 0; d < ElevRail::RAMP_DIRS; ++d) {
		for (int s = 0; s < ElevRail::RAMP_STEPS; ++s) {
			unsigned char const packed = ElevRail::Pack_Ramp_Data(d, s);
			CHECK(ElevRail::Ramp_Direction(packed) == d);
			CHECK(ElevRail::Ramp_Step(packed) == s);
			CHECK(ElevRail::Deck_Height_Levels(OVERLAY_ELEVRAIL_RAMP, packed) == (s / 2) + 1);
		}
	}

	// 4. Continuous smooth parabolic-tangent lepton interpolation across full 0 -> 4 climb (LEVEL_LEPTON_H = 104).
	constexpr int L = 104;
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(0, 0), 0, 128, L) == 0);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(0, 2), 0, 128, L) == 104);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(0, 3), 255, 128, L) == 207);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(0, 4), 0, 128, L) == 208);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(0, 6), 0, 128, L) == 312);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(0, 7), 255, 128, L) == 415);
	// West climb (-X) mirrors East climb (+X).
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(1, 0), 255, 128, L) == 0);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(1, 7), 0, 128, L) == 415);
	// South climb (+Y) and North climb (-Y).
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(2, 0), 128, 0, L) == 0);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(3, 3), 128, 0, L) == 207);
	// Diagonal climbs: 4=SE, 5=SW, 6=NE, 7=NW.
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(4, 0), 0, 0, L) == 0);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(4, 3), 255, 255, L) == 207);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(5, 0), 255, 0, L) == 0);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(5, 7), 0, 255, L) == 415);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(6, 0), 0, 255, L) == 0);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(6, 5), 255, 0, L) == 311);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(7, 0), 255, 255, L) == 0);
	CHECK(ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(7, 7), 0, 0, L) == 415);
	// Monotonicity check across all 8 steps.
	int prev_z = -1;
	for (int s = 0; s < 8; ++s) {
		for (int fx = 0; fx <= 255; fx += 15) {
			int const z = ElevRail::Ramp_Z_Offset_Leptons(ElevRail::Pack_Ramp_Data(0, s), fx, 128, L);
			CHECK(z >= prev_z);
			prev_z = z;
		}
	}

	// 5. Train step continuity.
	int const chain[] = { 0, 1, 2, 2, 3, 4, 4 };
	for (int i = 0; i + 1 < 7; ++i) {
		CHECK(ElevRail::Can_Train_Step_Height(chain[i], chain[i + 1]));
		CHECK(ElevRail::Can_Train_Step_Height(chain[i + 1], chain[i]));
	}
	CHECK(!ElevRail::Can_Train_Step_Height(0, 2));
	CHECK(!ElevRail::Can_Train_Step_Height(0, 4));

	// 6. Track_Allowed_Dirs for all 44 deck frames & 32 ramp frames.
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, 0) == ((1u << 3) | (1u << 7)));
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, 1) == ((1u << 1) | (1u << 5)));
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, 2) == ((1u << 0) | (1u << 4)));
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, 3) == ((1u << 2) | (1u << 6)));
	for (int d = 12; d < 24; ++d) {
		CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, static_cast<unsigned char>(d)) == 0u);
		CHECK(ElevRail::Is_Damaged_Deck_Data(static_cast<unsigned char>(d)));
	}
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_MAX, 24) == 0x55u);
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_MAX, 25) == 0xAAu);
	for (int d = 26; d <= 33; ++d) {
		std::uint8_t const m = ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, static_cast<unsigned char>(d));
		int bits = 0;
		for (int b = 0; b < 8; ++b) bits += (m >> b) & 1;
		CHECK(bits == 3);
		CHECK(ElevRail::Is_Curve_Deck_Data(static_cast<unsigned char>(d)));
	}
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, 34) == (1u << 6));
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, 35) == (1u << 2));
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, 36) == (1u << 0));
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, 37) == (1u << 4));
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, 38) == ((1u << 2) | (1u << 6)));
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_HALF, 40) == ((1u << 0) | (1u << 4)));
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_MAX, 42) == ((1u << 2) | (1u << 6)));
	CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_MAX, 43) == ((1u << 0) | (1u << 4)));
	for (int d = 0; d < 8; ++d) {
		CHECK(ElevRail::Track_Allowed_Dirs(OVERLAY_ELEVRAIL_RAMP, ElevRail::Pack_Ramp_Data(d, 0)) != 0u);
	}

	// 7. Relocated fixed tunnel sets 215..222 (6740..6819): zero overlap with 103..214 and 223.
	CHECK(HalfCliff::FURTHER_COUNT == 72);
	for (int a = 0; a < HalfCliff::FURTHER_COUNT; ++a) {
		for (int b = a + 1; b < HalfCliff::FURTHER_COUNT; ++b) {
			auto const & sa = HalfCliff::FURTHER_SETS[a];
			auto const & sb = HalfCliff::FURTHER_SETS[b];
			CHECK(sa.Set != sb.Set);
			bool const disjoint = (sa.FirstTile + sa.Room <= sb.FirstTile) || (sb.FirstTile + sb.Room <= sa.FirstTile);
			CHECK(disjoint);
		}
	}
	for (int f = HalfCliff::FURTHER_ERAIL_TUNA_MAX; f <= HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF; ++f) {
		CHECK(HalfCliff::Is_ElevRail_Tunnel(f));
		CHECK(HalfCliff::Is_Closed_To_Building(f));
		CHECK(TunnelSet::Bed_Of_Further(f) == TunnelSet::Bed::RAIL);
		CHECK(HalfCliff::Further_Of_Tile(HalfCliff::FURTHER_SETS[f].FirstTile) == f);
		CHECK(TunnelSet::In_Further(f, 2).Is == TunnelSet::Bed::RAIL);
	}
	CHECK(TunnelSet::Has_Lamps(HalfCliff::FURTHER_ERAIL_TUNB_MAX));
	CHECK(TunnelSet::Has_Lamps(HalfCliff::FURTHER_TOKYO_RAIL_TUN_MAX));
	CHECK(TunnelSet::Has_Lamps(HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF));
	CHECK(!TunnelSet::Has_Lamps(HalfCliff::FURTHER_ERAIL_TUNA_MAX));

	// 8. TunnelRoof integration for stock + PNW + all 8 rail/Tokyo tunnel roof families (Half=2 & Max=4).
	CHECK(TunnelRoof::Kind_Of("TUNTOP01") == 1);
	CHECK(TunnelRoof::Kind_Of("TUNTOP03") == 2);
	CHECK(TunnelRoof::Plateau_Level("TUNTOP01", 0) == 4);
	CHECK(TunnelRoof::Kind_Of("RTTOPA01") == 1);
	CHECK(TunnelRoof::Kind_Of("RTTOPB04") == 2);
	CHECK(TunnelRoof::Kind_Of("RTTOPC02") == 1);
	CHECK(TunnelRoof::Plateau_Level("RTTOPA01", 0) == 4);
	CHECK(TunnelRoof::Kind_Of("HRTOPA01") == 1);
	CHECK(TunnelRoof::Kind_Of("HRTOPB03") == 2);
	CHECK(TunnelRoof::Kind_Of("HRTOPC04") == 2);
	CHECK(TunnelRoof::Plateau_Level("HRTOPA01", 0) == 2);
	CHECK(TunnelRoof::Plateau_Level("HRTOPA03", 2) == 2);
	CHECK(TunnelRoof::Kind_Of("TKTOPD01") == 1);
	CHECK(TunnelRoof::Kind_Of("TKTOPD04") == 2);
	CHECK(TunnelRoof::Plateau_Level("TKTOPD01", 0) == 4);
	CHECK(TunnelRoof::Kind_Of("HKTOPD01") == 1);
	CHECK(TunnelRoof::Kind_Of("HKTOPD03") == 2);
	CHECK(TunnelRoof::Plateau_Level("HKTOPD01", 0) == 2);
	CHECK(TunnelRoof::Kind_Of("HRTOPD01") == 0);
	float band[TunnelRoof::BAND_LINE_FLOATS];
	CHECK(TunnelRoof::Band_Lines("TKTOPD03", band));
	CHECK(TunnelRoof::Band_Lines("HKTOPD01", band));
	CHECK(TunnelRoof::Band_Lines("RTTOPA04", band));
	CHECK(TunnelRoof::Band_Lines("HRTOPC02", band));

	// 9. Urban Tokyo consist templates.
	for (int s = 0; s < 5; ++s) {
		RailTraffic::ConsistPlan const p = RailTraffic::Plan_Urban_Consist(s, 0);
		CHECK(p.Cars.size() >= 2u);
	}
	CHECK(RailTraffic::Plan_Urban_Consist(0, 0).Cars[0] == RailTraffic::CarKind::ExpressLoco);
	CHECK(RailTraffic::Plan_Urban_Consist(1, 0).Cars[0] == RailTraffic::CarKind::CommuterLoco);
	CHECK(RailTraffic::Plan_Urban_Consist(4, 0).Cars[0] == RailTraffic::CarKind::MaintCar);

	// 10. Non-voxel 3D TSM RIG_VEHICLE support (1-node hull & 3-node hull/turret/barrel).
	{
		char const * nm1[] = { "hull" };
		int const par1[] = { -1 };
		CHECK(GpuMeshPose::Find_Rig(1, par1, [&](int n) { return nm1[n]; }) == GpuMeshPose::RIG_VEHICLE);

		char const * nm3[] = { "hull", "turret", "barrel" };
		int const par3[] = { -1, 0, 1 };
		uint8_t const roles3[] = { GpuMeshPose::VROLE_RIDE, GpuMeshPose::VROLE_TURRET, GpuMeshPose::VROLE_BARREL };
		float const piv3[3][3] = { { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 10.5f }, { 3.2f, 0.0f, 1.1f } };
		CHECK(GpuMeshPose::Find_Rig(3, par3, [&](int n) { return nm3[n]; }) == GpuMeshPose::RIG_VEHICLE);

		GpuMeshPose::TitanPoseInput in;
		in.HasRootMatrix = true;
		in.RootMatrix = GpuMeshPose::Mat34::Translation(1.0f, 2.0f, 3.0f);
		in.TurretRelRad = GpuMeshPose::PI_F * 0.5f;
		GpuMeshPose::Mat34 world[3];
		GpuMeshPose::Evaluate_Vehicle_Nodes(3, piv3, par3, roles3, in, world);
		CHECK(std::fabs(world[0].M[3] - 1.0f) < 1.0e-4f && std::fabs(world[1].M[11] - 13.5f) < 1.0e-4f);
		CHECK(std::fabs(world[2].M[3] - 1.0f) < 1.0e-3f && std::fabs(world[2].M[7] - 5.2f) < 1.0e-3f);
	}

	if (g_failures != 0) {
		std::fprintf(stderr, "ElevRailTest: %d failures\n", g_failures);
		return 1;
	}
	std::printf("ElevRailTest: all checks passed\n");
	return 0;
}
