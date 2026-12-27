/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "meshbuilding.h"
#include "meshformat.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

int g_bldg_fails = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++g_bldg_fails;
	}
}

void Check_Near(float a, float b, float eps, char const * msg)
{
	if (!std::isfinite(a) || std::fabs(a - b) > eps) {
		std::fprintf(stderr, "FAIL: %s (got %.5f, want %.5f)\n", msg, a, b);
		++g_bldg_fails;
	}
}

void Test_Helpers(void)
{
	Check(GpuMeshBuilding::Health_Stage(1.0f) == 100, "stage 100");
	Check(GpuMeshBuilding::Health_Stage(0.76f) == 100, "stage > 0.75 is 100");
	Check(GpuMeshBuilding::Health_Stage(0.75f) == 75, "stage 0.75 is 75");
	Check(GpuMeshBuilding::Health_Stage(0.50f) == 50, "stage 0.50 is 50");
	Check(GpuMeshBuilding::Health_Stage(0.25f) == 25, "stage 0.25 is 25");
	Check(GpuMeshBuilding::Health_Stage(0.0f) == 25, "stage 0 is 25");

	float ox = 0.0f, oy = 0.0f;
	GpuMeshBuilding::Default_Origin_Offset(4, 3, ox, oy);
	Check_Near(ox, 12.0f, 1.0e-4f, "offset x 4x3");
	Check_Near(oy, 36.0f, 1.0e-4f, "offset y 4x3");

	Check_Near(GpuMeshBuilding::Night_Window_Weight(0.8f, 0.0f, false, true), 0.8f, 1.0e-4f, "night window powered");
	Check_Near(GpuMeshBuilding::Night_Window_Weight(0.8f, 0.0f, true, true), 0.0f, 1.0e-4f, "night window abandoned off");
	Check_Near(GpuMeshBuilding::Night_Window_Weight(0.8f, 0.0f, false, false), 0.0f, 1.0e-4f, "night window unpowered off");
	Check_Near(GpuMeshBuilding::Night_Window_Weight(0.0f, 1.0f, false, true), 0.65f, 1.0e-4f, "night window storm");
	Check_Near(GpuMeshBuilding::Fixture_Scale("ABAN01", 0.9f, true), 0.0f, 1.0e-4f, "ABAN fixtures off at night");
	Check_Near(GpuMeshBuilding::Fixture_Scale("CITY01", 0.9f, true), 1.0f, 1.0e-4f, "CITY fixtures on at night");
	Check_Near(GpuMeshBuilding::Fixture_Scale("CITY01", 0.9f, false), 0.0f, 1.0e-4f, "unpowered fixtures off");

	char const * gnames[] = { "mount", "position01", "position02", "position03", "cloth" };
	unsigned const mask = GpuMeshBuilding::Guard_Hidden_Mask(5, gnames, 2);
	Check((mask & (1u << 0)) == 0u, "mount visible");
	Check((mask & (1u << 1)) == 0u, "position01 visible");
	Check((mask & (1u << 2)) == 0u, "position02 visible");
	Check((mask & (1u << 3)) != 0u, "position03 hidden");
	Check((mask & (1u << 4)) == 0u, "cloth visible");

	Check(GpuMeshBuilding::Canonical_Stem("gtweap") == "GAWEAP", "GTWEAP -> GAWEAP");
	Check(GpuMeshBuilding::Canonical_Stem("ntweap") == "NAWEAP", "NTWEAP -> NAWEAP");
	Check(GpuMeshBuilding::Canonical_Stem("ctdam") == "CTDAM", "preserve CTDAM");
	Check(GpuMeshBuilding::Canonical_Stem("ctvega") == "CTVEGA", "preserve CTVEGA");
	Check(GpuMeshBuilding::Canonical_Stem("ntpyra") == "NTPYRA", "preserve NTPYRA");
	Check(GpuMeshBuilding::Canonical_Stem("ctbhut") == "CTBHUT", "preserve CTBHUT");
	Check(GpuMeshBuilding::Canonical_Stem("cthosp") == "CTHOSP", "preserve CTHOSP");
	Check(GpuMeshBuilding::Canonical_Stem("ctarmr") == "CTARMR", "preserve CTARMR");
	Check(GpuMeshBuilding::Canonical_Stem("ctaray") == "CTARAY", "preserve CTARAY");
	Check(GpuMeshBuilding::Base_Building_Id("GADEPT_CN11") == "GADEPT", "base id strips _CN11");
	Check(GpuMeshBuilding::Base_Building_Id("GADEPT_CN") == "GADEPT", "base id strips _CN");
	Check(GpuMeshBuilding::Base_Building_Id("GADEPT_V9") == "GADEPT", "base id strips _V9");
	Check(GpuMeshBuilding::Base_Building_Id("GAPLUG_D") == "GAPLUG_D", "base id preserves upgrade _D");
	Check(GpuMeshBuilding::Base_Building_Id("GAPOWR_B") == "GAPOWR_B", "base id preserves upgrade _B");
}

void Test_Manifest(void)
{
	char const * ini =
		"; comment\r\n"
		"[CA0001]\r\n"
		"OffsetX=0.0\r\n"
		"OffsetY=18.5\r\n"
		"Body100=CT0001.TSM\r\n"
		"Body75=CA0001_H75.TSM\r\n"
		"Winter100=CA0001_W100.TSM\r\n"
		"Night100=CA0001_N100.PNG\r\n"
		"NightWinter100=CA0001_NW100.PNG\r\n"
		"GuardSlots=5\r\n"
		"GuardT100GDI=CA0001_GT100.TSM\r\n"
		"GuardA100Nod=CA0001_GA100_N.TSM\r\n"
		"Rubble=CA0001_R.TSM\r\n"
		"HidesBib=yes\r\n";
	auto entries = GpuMeshBuilding::Parse_Manifest_Text(ini);
	Check(entries.size() == 1, "manifest parsed 1 entry");
	if (entries.empty()) return;
	auto const & e = entries[0];
	Check(e.Id == "CA0001", "manifest id");
	Check_Near(e.OffsetY, 18.5f, 1.0e-4f, "manifest offset Y");
	Check(e.GuardSlots == 5, "manifest guard slots");
	Check(e.HidesBib, "manifest hides bib");
	Check(e.Rubble == "CA0001_R.TSM", "manifest rubble");
	bool used_w = false;
	Check(e.Pick_Body(3, true, used_w) == "CA0001_W100.TSM" && used_w, "winter fallback 25 -> 100");
	Check(e.Pick_Body(1, false, used_w) == "CA0001_H75.TSM" && !used_w, "body 75 exact");
	Check(e.Pick_Night(2, true) == "CA0001_NW100.PNG", "night winter fallback");
	Check(e.Pick_Guard(1, true, true) == "CA0001_GA100_N.TSM", "guard winter nod fallback");
	Check(e.Pick_Guard(0, true, false) == "CA0001_GT100.TSM", "guard winter gdi falls back to T");
}

void Test_Articulated_Rigs(void)
{
	GpuMeshPose::Mat34 world[16];
	GpuMeshBuilding::BuildingPoseInput in;

	// GAWEAP door open vs closed.
	{
		char const * names[] = { "hull", "fan_l", "fan_r", "arch_door", "door_shutter", "door_tri" };
		int parents[] = { -1, 0, 0, 0, 0, 0 };
		float pivots[6][3] = {};
		in.TimeSec = 1.0f;
		in.DoorOpen = 1.0f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GAWEAP", 6, parents, pivots, names, in, world);
		Check_Near(world[5].M[7], 11.175f * GpuMeshBuilding::S2, 1.0e-3f, "GAWEAP door_tri full slide");
		Check(std::fabs(world[4].M[2]) > 0.5f, "GAWEAP door_shutter rotated");
	}

	// NAWEAP telescoping slats.
	{
		char const * names[] = { "hull", "door_slat_0", "door_slat_1", "door_slat_2", "door_slat_3", "vent_rotor" };
		int parents[] = { -1, 0, 0, 0, 0, 0 };
		float pivots[6][3] = {};
		in.DoorOpen = 1.0f;
		GpuMeshBuilding::Evaluate_Building_Nodes("NAWEAP", 6, parents, pivots, names, in, world);
		Check(world[1].M[11] > world[2].M[11], "NAWEAP bottom slat travels farther than slat 1");
		Check_Near(world[4].M[11], 0.0f, 1.0e-4f, "NAWEAP top slat stays fixed");
	}

	// GADEPT 16-node hinge deployment.
	{
		char const * names[] = { "hull", "cover", "sleeve", "lift", "boom", "head", "ram", "jib", "hook", "hatch",
			"piston1", "piston2", "column", "turret", "wrist", "lamp" };
		int parents[] = { -1, 0, 0, 2, 3, 4, 5, 6, 7, 0, 0, 10, 11, 12, 13, 14 };
		float pivots[16][3] = {};
		in.RepairPhase = 0.5f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GADEPT", 16, parents, pivots, names, in, world);
		Check(world[2].M[11] > 1.5f, "GADEPT sleeve rises");
		Check(world[12].M[11] > 3.0f, "GADEPT telescoping column stacks");

		GpuMeshPose::Mat34 world_cn[16];
		GpuMeshBuilding::Evaluate_Building_Nodes("GADEPT_CN11", 16, parents, pivots, names, in, world_cn);
		Check_Near(world_cn[2].M[11], world[2].M[11], 1.0e-5f, "GADEPT_CN11 shares GADEPT sleeve kinematics");
		Check_Near(world_cn[12].M[11], world[12].M[11], 1.0e-5f, "GADEPT_CN11 shares GADEPT column kinematics");
	}

	// GAFIRE dome vertical lift must keep dx == 0 across [0..1].
	{
		constexpr float S2 = GpuMeshBuilding::S2;
		constexpr float VZ = GpuMeshBuilding::VZ;
		char const * names[] = { "hull", "lower_arm", "boom", "forearm", "dome", "cyl_lower", "ram_upper" };
		int parents[] = { -1, 0, 1, 2, 3, 0, 2 };
		float pivots[7][3] = {
			{ 0.0f, 0.0f, 0.0f },
			{ -14.8f * S2, -6.5f * S2, 9.6f / VZ },
			{ (-13.0f + 14.8f) * S2, 0.0f, (23.6f - 9.6f) / VZ },
			{ (0.6f + 13.0f) * S2, 0.0f, (31.8f - 23.6f) / VZ },
			{ (9.8f - 0.6f) * S2, 0.0f, 0.0f },
			{ -7.0f * S2, -6.5f * S2, 11.4f / VZ },
			{ (-4.0f + 13.0f) * S2, 0.0f, (26.8f - 23.6f) / VZ },
		};
		for (float lift : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) {
			in.LiftOpen = lift;
			GpuMeshBuilding::Evaluate_Building_Nodes("GAFIRE", 7, parents, pivots, names, in, world);
			Check_Near(world[4].M[3], 9.8f * S2, 1.0e-3f, "GAFIRE dome dx == 0");
			Check_Near(world[4].M[11], (31.8f - 14.4f * (1.0f - lift)) / VZ, 1.0e-3f, "GAFIRE dome vertical lift");
			// Dome stays strictly horizontal.
			Check_Near(world[4].M[0], 1.0f, 1.0e-4f, "GAFIRE dome level");
		}
	}

	// GARADR unpowered stops spinning.
	{
		char const * names[] = { "hull", "turntable", "dish" };
		int parents[] = { -1, 0, 1 };
		float pivots[3][3] = {};
		in.Powered = false;
		in.TimeSec = 1.7f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GARADR", 3, parents, pivots, names, in, world);
		Check_Near(world[1].M[0], 1.0f, 1.0e-5f, "GARADR unpowered turntable frozen");
		in.Powered = true;
		GpuMeshBuilding::Evaluate_Building_Nodes("GARADR", 3, parents, pivots, names, in, world);
		Check(world[1].M[0] < 0.95f, "GARADR powered turntable sweeps");
	}

	// NAPULS turret yaw + root YawRad.
	{
		char const * names[] = { "hull", "turret", "cannon" };
		int parents[] = { -1, 0, 1 };
		float pivots[3][3] = {};
		in = GpuMeshBuilding::BuildingPoseInput{};
		in.TurretYawRad = 0.5f;
		in.BarrelPitchRad = 0.25f;
		in.YawRad = 0.25f;
		GpuMeshBuilding::Evaluate_Building_Nodes("NAPULS", 3, parents, pivots, names, in, world);
		Check_Near(world[0].M[0], std::cos(0.25f), 1.0e-4f, "NAPULS root YawRad applied");
		Check_Near(world[1].M[0], std::cos(0.75f), 1.0e-4f, "NAPULS turret yaw combines with root");
	}
}

void Test_Anim_State_And_Projection(void)
{
	// Spin coast-down/up keeps SpinPhase monotonic with zero snap.
	{
		GpuMeshBuilding::BuildingAnimState st;
		st.Step(0.016f, true, false, 0.0f, 0.0f, 0.0f, 0.0f, false);
		Check(st.Initialized && st.SpinRate == 1.0f, "anim init powered spin rate 1");
		float prev = st.SpinPhase;
		for (int i = 0; i < 45; ++i) {
			st.Step(0.02f, false, false, 0.0f, 0.0f, 0.0f, 0.0f, false);
			Check(std::isfinite(st.SpinPhase) && st.SpinPhase >= prev, "spin phase monotonic during coast-down");
			prev = st.SpinPhase;
		}
		Check_Near(st.SpinRate, 0.0f, 1.0e-4f, "spin coasted to stop");
		float const stopped = st.SpinPhase;
		for (int i = 0; i < 10; ++i) {
			st.Step(0.02f, false, false, 0.0f, 0.0f, 0.0f, 0.0f, false);
		}
		Check_Near(st.SpinPhase, stopped, 1.0e-4f, "spin phase stays frozen at rest");

		for (int i = 0; i < 45; ++i) {
			st.Step(0.02f, true, false, 1.0f, 1.0f, 0.0f, 0.0f, false);
			Check(std::isfinite(st.SpinPhase) && st.SpinPhase >= prev, "spin phase monotonic during coast-up");
			prev = st.SpinPhase;
		}
		Check_Near(st.SpinRate, 1.0f, 1.0e-4f, "spin ramped back to 1");
		Check(st.DoorOpen > 0.99f && std::isfinite(st.DoorOpen), "door eased smoothly to open");
		Check_Near(st.LiftOpen, 1.0f, 1.0e-4f, "lift moved linearly to 1");

		// Legacy vs smooth_spin mode in Evaluate_Building_Nodes.
		char const * names[] = { "hull", "turntable", "dish" };
		int parents[] = { -1, 0, 1 };
		float pivots[3][3] = {};
		GpuMeshPose::Mat34 world[3];
		GpuMeshBuilding::BuildingPoseInput in;
		in.Powered = false;
		in.SpinTimeSec = 1.7f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GARADR", 3, parents, pivots, names, in, world);
		Check(world[1].M[0] < 0.95f, "smooth_spin drives unpowered coast-down phase");
	}

	// GADEPT deploy -> loop -> fold cleanly.
	{
		GpuMeshBuilding::BuildingAnimState st;
		st.Step(0.016f, true, false, 0.0f, 0.0f, 0.0f, 0.0f, false);
		Check_Near(st.RepairPhase, 0.0f, 1.0e-4f, "GADEPT idle at 0");
		for (int i = 0; i < 120; ++i) {
			st.Step(0.02f, true, true, 0.0f, 0.0f, 0.0f, 0.0f, false);
		}
		Check(st.RepairPhase >= 0.35f && st.RepairPhase <= 0.65f, "GADEPT entered repair loop [0.35..0.65]");
		Check(st.RepairWork > 0.9f, "GADEPT RepairWork ramped up");
		for (int i = 0; i < 120; ++i) {
			st.Step(0.02f, true, false, 0.0f, 0.0f, 0.0f, 0.0f, false);
		}
		Check_Near(st.RepairPhase, 0.0f, 1.0e-3f, "GADEPT folded cleanly back to 0");
		Check_Near(st.RepairWork, 0.0f, 1.0e-3f, "GADEPT RepairWork decayed to 0");
	}

	// NAPULS shortest-angle +-pi wrap and rising-edge recoil + decay.
	{
		GpuMeshBuilding::BuildingAnimState st;
		st.Step(0.016f, true, false, 0.0f, 0.0f, 3.0f, 0.0f, false);
		st.Step(0.05f, true, false, 0.0f, 0.0f, -3.0f, 0.2f, true);
		Check(std::fabs(st.TurretYawRad) > 2.8f, "NAPULS wraps across +-pi without spinning the long way");
		Check_Near(st.Recoil, 1.0f, 1.0e-4f, "NAPULS recoil kicks to 1 on rising edge");
		st.Step(0.10f, true, false, 0.0f, 0.0f, -3.0f, 0.2f, true);
		Check(st.Recoil < 0.70f && st.Recoil > 0.50f, "NAPULS held trigger decays rather than re-kicking");
		st.Step(0.10f, true, false, 0.0f, 0.0f, -3.0f, 0.2f, false);
		Check(st.Recoil < 0.45f, "NAPULS recoil keeps decaying");
	}

	// Projection and inverse world-lepton roundtrip.
	{
		GpuMeshPose::Mat34 id = GpuMeshPose::Mat34::Identity();
		float sx = 0.0f, sy = 0.0f, zk = 0.0f, gpx = 0.0f, gpy = 0.0f, mz = 0.0f;
		GpuMeshBuilding::Project_Node_Offset(id, 10.0f, -6.0f, 20.0f, 400.0f, 300.0f, -1, sx, sy, zk, &gpx, &gpy, &mz);
		Check_Near(mz, 20.0f, 1.0e-4f, "project preserves mz");
		Check_Near(sx, 400.0f + 0.70710678f * 4.0f, 1.0e-3f, "project sx");
		Check_Near(sy, 300.0f + 0.5f * 0.70710678f * 16.0f - 0.86602540f * 20.0f, 1.0e-3f, "project sy");
		Check_Near(zk, float(0x8000 - 1) - sy - 1.15470054f * 20.0f, 1.0e-2f, "project z_key");

		float wx = 0.0f, wy = 0.0f, wz = 0.0f;
		GpuMeshBuilding::Node_To_World_Leptons(1000.0f, 2000.0f, 100.0f, 0.0f, 0.0f, gpx, gpy, mz, wx, wy, wz);
		Check_Near(wx, 1000.0f + 10.0f * 6.0339779f, 0.05f, "world leptons x matches isotropic scale");
		Check_Near(wy, 2000.0f + 6.0f * 6.0339779f, 0.05f, "world leptons y matches isotropic scale");
		Check_Near(wz, 100.0f + 20.0f * 6.0339779f, 0.05f, "world leptons z matches isotropic scale");
	}
}

void Test_Building_Tsm_Parse(void)
{
	GpuMeshFormat::Header h;
	h.Magic = GpuMeshFormat::MAGIC;
	h.Version = GpuMeshFormat::VERSION;
	h.NodeCount = 1u;
	h.VertexCount = 3u;
	h.IndexCount = 3u;
	h.TexW = 2u;
	h.TexH = 2u;
	std::vector<uint8_t> buf;
	auto append = [&](void const * p, size_t n) {
		auto const * b = static_cast<uint8_t const *>(p);
		buf.insert(buf.end(), b, b + n);
	};
	append(&h, sizeof(h));
	GpuMeshFormat::NodeDesc nd = {};
	std::strncpy(nd.Name, "hull", sizeof(nd.Name) - 1);
	nd.Parent = -1;
	append(&nd, sizeof(nd));
	GpuMeshFormat::Vertex verts[3] = {
		{ { 0, 0, 0 }, { 0, 0, 1 }, { 0, 0 }, 0u },
		{ { 2, 0, 0 }, { 0, 0, 1 }, { 1, 0 }, 0u },
		{ { 0, 2, 0 }, { 0, 0, 1 }, { 0, 1 }, 0u },
	};
	append(verts, sizeof(verts));
	uint32_t idx[3] = { 0u, 1u, 2u };
	append(idx, sizeof(idx));
	std::vector<uint8_t> tex(2u * 2u * 4u, 255u);
	append(tex.data(), tex.size());
	append(tex.data(), tex.size());

	GpuMeshFormat::Layout lay;
	Check(GpuMeshFormat::Validate_And_Parse(buf.data(), buf.size(), lay), "synthetic building TSM1 parses");
	Check(GpuMeshPose::Rig_Name(GpuMeshPose::RIG_BUILDING) != nullptr, "RIG_BUILDING name exists");
	Check(!GpuMeshPose::Is_Walker(GpuMeshPose::RIG_BUILDING), "RIG_BUILDING is not walker");
}

}	// namespace

int Building_Tests(void)
{
	g_bldg_fails = 0;
	Test_Helpers();
	Test_Manifest();
	Test_Articulated_Rigs();
	Test_Anim_State_And_Projection();
	Test_Building_Tsm_Parse();
	if (g_bldg_fails == 0) {
		std::printf("Building_Tests: PASS\n");
	}
	return g_bldg_fails;
}
