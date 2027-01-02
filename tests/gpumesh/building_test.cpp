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
#include <fstream>
#include <iterator>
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
	Check_Near(GpuMeshBuilding::Night_Window_Weight(0.8f, 0.0f, false, true, false), 0.0f, 1.0e-4f, "night window option off");
	Check_Near(GpuMeshBuilding::Night_Window_Weight(0.8f, 0.0f, true, true), 0.0f, 1.0e-4f, "night window abandoned off");
	Check_Near(GpuMeshBuilding::Night_Window_Weight(0.8f, 0.0f, false, false), 0.0f, 1.0e-4f, "night window unpowered off");
	Check_Near(GpuMeshBuilding::Night_Window_Weight(0.0f, 1.0f, false, true), 0.65f, 1.0e-4f, "night window storm");
	Check_Near(GpuMeshBuilding::Night_Window_Weight(0.0f, 1.0f, false, true, false), 0.0f, 1.0e-4f, "night window storm option off");
	Check_Near(GpuMeshBuilding::Fixture_Scale("ABAN01", 0.9f, true), 0.0f, 1.0e-4f, "ABAN fixtures off at night");
	Check_Near(GpuMeshBuilding::Fixture_Scale("ABAN01", 0.0f, true), 0.0f, 1.0e-4f, "and by day: no step at dusk");
	Check_Near(GpuMeshBuilding::Fixture_Scale("CITY01", 0.9f, true), 1.0f, 1.0e-4f, "CITY fixtures on at night");
	Check_Near(GpuMeshBuilding::Fixture_Scale("CITY01", 0.9f, true, false), 0.0f, 1.0e-4f, "CITY fixtures option off");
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
	Check(GpuMeshBuilding::Canonical_Stem("cthosp") == "CAHOSP", "fold CTHOSP to CAHOSP");
	Check(GpuMeshBuilding::Canonical_Stem("ctarmr") == "CAARMR", "fold CTARMR to CAARMR");
	Check(GpuMeshBuilding::Canonical_Stem("CTARAY_I.TSM") == "CAARAY", "array intact model resolves to manifest");
	Check(GpuMeshBuilding::Base_Building_Id("NAPULS_GD") == "NAPULS", "GDI EMP shares cannon rig");
	Check(GpuMeshBuilding::Faction_Id("GACNST", "Nod") == "GACNST__NOD", "a faction's section carries its name");
	Check(GpuMeshBuilding::Base_Building_Id("GACNST__NOD") == "GACNST" && GpuMeshBuilding::Base_Building_Id("NAPULS__GDI") == "NAPULS", "base id strips a faction");
	Check(GpuMeshBuilding::Base_Building_Id("GACNST__CABAL_2") == "GACNST", "base id strips any faction's name");
	Check(GpuMeshBuilding::Canonical_Stem("ctaray") == "CAARAY", "fold CTARAY to CAARAY");
	Check(GpuMeshBuilding::Base_Building_Id("GADEPT_CN11") == "GADEPT", "base id strips _CN11");
	Check(GpuMeshBuilding::Base_Building_Id("GADEPT_CN") == "GADEPT", "base id strips _CN");
	Check(GpuMeshBuilding::Base_Building_Id("GADEPT_V9") == "GADEPT", "base id strips _V9");
	Check(GpuMeshBuilding::Base_Building_Id("GAPLUG_D") == "GAPLUG_D", "base id preserves upgrade _D");
	Check(GpuMeshBuilding::Base_Building_Id("GAPOWR_B") == "GAPOWR_B", "base id preserves upgrade _B");
}

void Test_Lod_Transition(float lo, float hi)
{
	using namespace GpuMeshBuilding;
	Check(Lod_Transition_Share(lo - 0.1f, lo, hi) == 0.0f && Lod_Transition_Share(lo, lo, hi) == 0.0f, "low LOD endpoint");
	Check(Lod_Transition_Share(hi, lo, hi) == 1.0f && Lod_Transition_Share(hi + 0.1f, lo, hi) == 1.0f, "high LOD endpoint");
	Check_Near(Lod_Transition_Share(lo + (hi - lo) * 0.25f, lo, hi), 0.15625f, 1.0e-6f, "LOD smoothstep quarter");
	Check(!Lod_Transition_Active(0.0f) && !Lod_Transition_Active(0.001f) && !Lod_Transition_Active(1.0f), "single LOD at endpoints");
	Check(Mesh_Lod_Dither_Passes(0.99f, 0.0f) && Mesh_Lod_Dither_Passes(0.99f, 0.001f)
		&& Mesh_Lod_Dither_Passes(0.0f, -0.001f), "disabled dither draws the whole mesh");

	float previous = 0.0f;
	for (int i = 1; i < 256; ++i) {
		float const t = Lod_Transition_Share(lo + (hi - lo) * (float(i) / 256.0f), lo, hi);
		Check(t > previous && t < 1.0f, "LOD share strictly increases");
		previous = t;
		Check(Lod_Transition_Active(t) == (t > 0.001f), "never pair two unclipped meshes");
		if (!Lod_Transition_Active(t)) continue;
		Check(!Mesh_Lod_Dither_Passes(t, t) && Mesh_Lod_Dither_Passes(t, -t), "threshold belongs to outgoing LOD");
		for (int j = 0; j < 1024; ++j) {
			float const ign = float(j) / 1024.0f;
			bool const incoming = Mesh_Lod_Dither_Passes(ign, t);
			bool const outgoing = Mesh_Lod_Dither_Passes(ign, -t);
			Check(incoming == (ign < t) && incoming != outgoing, "exactly one LOD covers each IGN sample");
		}
	}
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
	GpuMeshBuilding::BuildingManifestEntry snow_only;
	snow_only.Guard[1][0][1] = "ABAN03_GA100_N.TSM";
	Check(snow_only.Pick_Guard(2, false, true) == "ABAN03_GA100_N.TSM", "guard of a snow house on a green map");
	Check(snow_only.Pick_Guard(2, false, false).empty(), "no guard of the other side");

	auto const turned = GpuMeshBuilding::Parse_Manifest_Text("[TKAKI1E]\nTurn=1\nDug=yes\n[TKAKI1W]\nTurn=-1\n");
	Check(turned.size() == 2 && turned[0].Turn == 1 && turned[0].Dug && turned[1].Turn == 3 && !turned[1].Dug, "manifest turn and pit");
	float x = 0.0f, y = 0.0f, z = 0.0f;
	GpuMeshPose::Mat34::Quarters_Z(1).Transform_Point(2.0f, 0.5f, 5.0f, x, y, z);
	Check(x == -0.5f && y == 2.0f && z == 5.0f, "a quarter turns east to north");
}

void Test_Lamps(void)
{
	using namespace GpuMeshBuilding;
	Check(Whole_Layer("GACNST_AD") == "GACNST_A", "damaged layer names the whole one");
	Check(Whole_Layer("GACNST_D") == "GACNST_D", "layer D is no damaged layer");
	Check(Layer_Match("GTCNST_A", "GACNST_A") == 1, "layer in another theatre's letters");
	Check(Layer_Match("GTCNST_AD", "GACNST_A") == 2, "layer of the damaged building");
	Check(Layer_Match("GACNST_B", "GACNST_A") == 0 && Layer_Match("GACNST_D", "GACNST_A") == 0, "other layers");

	Check_Near(Lamp_Level("0f", 0.5f, false), 0.5f, 1.0e-5f, "level between two pictures");
	Check_Near(Lamp_Level("0f", 1.5f, false), 0.5f, 1.0e-5f, "level goes on to the first picture");
	Check_Near(Lamp_Level("0f", 1.5f, true), 1.0f, 1.0e-5f, "a swinging level stops at the last picture");
	Check_Near(Lamp_Level("f", 7.25f, false), 1.0f, 1.0e-5f, "one picture");
	Check(Lamp_Level("", 0.0f, false) == 0.0f, "no picture");

	Check_Near(Swing(0.0f, 0.16f), 0.0f, 1.0e-5f, "swing begins at rest");
	Check_Near(Swing(0.25f, 0.16f), 0.5f, 1.0e-5f, "swing half way");
	Check_Near(Swing(0.5f, 0.16f), 1.0f, 1.0e-5f, "swing at its end");
	Check_Near(Swing(0.20f, 0.16f) - Swing(0.15f, 0.16f), Swing(0.35f, 0.16f) - Swing(0.30f, 0.16f), 1.0e-5f, "swing keeps its pace");

	auto const entries = Parse_Manifest_Text(
		"[GACNST]\n"
		"Body100=GACNST.TSM\n"
		"Lamp=GACNST_C, hull, 1, -2.5, 30, FF8000, 1.2, P, 120, 0f, 00\n"
		"Lamp=GACNST_C,hull,0,0,0,house,8,H,0,f\n"
		"Lamp=@cycle4,-,0,0,0,-,12,N,0,0f\n"
		"Lamp=@window,hull,0,0,0,FFB964,1,W,300,9\n"
		"Lamp=GACNST_C,hull,0,0,0,FFFFFF,1,Z,0,f\n"
		"Lamp=GACNST_C,hull,0,0,0,FFFFFF,1,P,0,0g\n"
		"Lamp=GACNST_C,hull,0,0,0,FFFFFF,1,P\n"
		"Lost50=2\n"
		"Lost25=1, 2, 9\n"
		"Covers=GACNST_A, GACNST_B\n");
	Check(entries.size() == 1 && entries[0].Lamps.size() == 4, "only the whole lamp lines are taken");
	if (entries.empty() || entries[0].Lamps.size() != 4) return;
	BuildingLamp const & lamp = entries[0].Lamps[0];
	Check(lamp.Layer == "GACNST_C" && lamp.Node == "hull" && lamp.Curve == "0f" && lamp.Hurt == "00", "lamp names");
	Check(lamp.Kind == BuildingLamp::LENS && !lamp.House, "lamp kind");
	Check_Near(lamp.At[1], -2.5f, 1.0e-5f, "lamp place");
	Check_Near(lamp.Colour[1], 128.0f / 255.0f, 1.0e-5f, "lamp colour");
	Check_Near(lamp.Radius, 1.2f, 1.0e-5f, "lamp radius");
	Check_Near(lamp.Reach, 120.0f, 1.0e-5f, "lamp reach");
	Check(entries[0].Lamps[1].House && entries[0].Lamps[1].Kind == BuildingLamp::TRIM, "lamp in the owner's colour");
	Check(entries[0].Lamps[2].Kind == BuildingLamp::LIGHT && entries[0].Lamps[2].Radius == 12.0f, "one of the model's own lights");
	Check(entries[0].Lamps[3].Kind == BuildingLamp::WINDOW && entries[0].Lamps[3].Layer == "@window", "lit windows");
	Check(lamp.Lost == 8u && entries[0].Lamps[1].Lost == 12u && entries[0].Lamps[2].Lost == 0u, "lamps a damaged body has lost");
	Check(entries[0].Replaces("GACNST_CD") && entries[0].Replaces("GACNST_B") && !entries[0].Replaces("GACNST_D"), "what the model stands in for");
}

void Test_Defense_Rigs()
{
	using namespace GpuMeshBuilding;
	auto const bomb = Bomb_Pose(0, 3, -4);
	Check_Near(bomb.M[0], 0, 1e-5f, "bomb forward X");
	Check_Near(bomb.M[4], -0.6f, 1e-5f, "bomb south flips mesh Y");
	Check_Near(bomb.M[8], -0.8f, 1e-5f, "bomb falling pitch");
	Check_Near(Bomb_Pose(-1, 0, 0).M[0], -1, 1e-5f, "bomb west");
	Check_Near(Bomb_Pose(0, 0, 0).M[8], -1, 1e-5f, "bomb release nose down");

	char const * wall[] = { "arm_w", "hub", "arm_n", "arm_s", "arm_e" };
	for (unsigned links = 0; links < 16; ++links) {
		unsigned hidden = 0;
		Check(Wall_Mask(5, wall, links, hidden), "valid wall");
		unsigned const expected = (links & 8 ? 0 : 1) | (links & 1 ? 0 : 4)
			| (links & 4 ? 0 : 8) | (links & 2 ? 0 : 16);
		Check(hidden == expected, "only disconnected arms hidden");
	}
	unsigned invalid = 0;
	Check(!Wall_Mask(4, wall, 15, invalid), "incomplete wall falls back");

	char const * sandbags[] = { "m00", "m01", "m02", "m03", "m04", "m05", "m06", "m07",
		"m08", "m09", "m10", "m11", "m12", "m13", "m14", "m15" };
	for (unsigned mask = 0; mask < 16; ++mask) {
		unsigned hidden = 0;
		Check(Wall_Mask(16, sandbags, mask, hidden) && hidden == (0xFFFFu ^ (1u << mask)), "only matching sandbag node visible");
	}
	sandbags[10] = "M10";
	Check(Wall_Mask(16, sandbags, 0x1A, invalid) && invalid == 0xFBFFu, "sandbag names ignore case and links use low nibble");
	Check(!Wall_Mask(15, sandbags, 0, invalid), "incomplete sandbag rig falls back");
	std::swap(sandbags[0], sandbags[1]);
	Check(!Wall_Mask(16, sandbags, 0, invalid), "reordered sandbag nodes fall back");
	std::swap(sandbags[0], sandbags[1]);
	sandbags[15] = "m15x";
	Check(!Wall_Mask(16, sandbags, 0, invalid), "sandbag names must match exactly");
	sandbags[15] = nullptr;
	Check(!Wall_Mask(16, sandbags, 0, invalid), "missing sandbag node falls back");

	GpuMeshPose::Mat34 world[3];
	BuildingPoseInput pose;
	char const * gate_nodes[] = { "hull", "blade" };
	int const parents[] = { -1, 0 };
	Check(Valid_Gate_Nodes(2, parents, gate_nodes), "gate blade attached to slab");
	Check(!Valid_Gate_Nodes(1, parents, gate_nodes), "incomplete gate falls back");
	Check(GATE_FLOOR[0] == 0 && GATE_FLOOR[1] == 0 && GATE_FLOOR[2] == 1 && GATE_FLOOR[3] == 0.02f,
		"gate floor uses mesh height only");
	auto buried = [](float z) { return GATE_FLOOR[2] * z + GATE_FLOOR[3] < 0.0f; };
	Check(buried(-0.021f) && !buried(-0.02f) && !buried(0.0f) && !buried(1.0f), "gate floor keeps slab and lip");

	BuildingAnimState anim;
	anim.DoorOpen = 0.25f;
	for (auto id : { "GAGATE_A", "GAGATE_B", "NAGATE_A", "NAGATE_B" }) {
		float const drop = id[0] == 'G' ? 18.0f : 23.5f;
		for (float open : { 0.0f, 0.5f, 1.0f }) {
			pose.DoorOpen = anim.Door_For_Pose(true, false, open);
			Evaluate_Building_Nodes(id, 2, parents, nullptr, gate_nodes, pose, world);
			Check_Near(world[0].M[11], 0, 1e-5f, "gate slab stays at ground level");
			Check_Near(world[1].M[3], 0, 1e-5f, "gate blade stays fixed on X");
			Check_Near(world[1].M[7], 0, 1e-5f, "gate blade stays fixed on Y");
			Check_Near(world[1].M[11], -drop / VZ * open, 1e-5f, "gate blade sinks with door progress");
		}
		float const top = id[0] == 'G' ? 17.35f : 23.3f;
		Check(buried(world[1].M[11] + top / VZ), "fully open blade clears the floor");
		pose.DoorOpen = anim.Door_For_Pose(true, true, 1.0f);
		Check_Near(pose.DoorOpen, 0, 1e-5f, "rubble resets door progress");
		Evaluate_Building_Nodes(id, 2, parents, nullptr, gate_nodes, pose, world);
		Check_Near(world[1].M[11], 0, 1e-5f, "rubble has no blade displacement");
	}
	BuildingManifestEntry gate;
	gate.Id = "GAGATE_A";
	gate.Body[0] = "intact";
	gate.Body[3] = "damaged";
	bool used_winter = false;
	Check(gate.Pick_Body(2, true, used_winter) == "damaged" && !used_winter, "nearest gate damage stage");
	pose.TurretYawRad = TAU_F / 4;
	pose.BarrelPitchRad = Weapon_Elevation(3, 4, 5);
	Check_Near(Weapon_Elevation(0, 0, 100), 1.05f, 1e-5f, "upper gimbal stop");
	Check_Near(Weapon_Elevation(0, 0, -100), -0.08f, 1e-5f, "lower gimbal stop");
	pose.Recoil = 1.5f;
	float const recoil_component = 1.2f * S2 / 2;
	int const chain[] = { -1, 0, 1 };
	char const * sam[] = { "hull", "turret", "launcher" };
	int const detached[] = { -1, 0, 0 };
	Check(Valid_Sam_Nodes(3, chain, sam), "surface SAM launcher attached to turret");
	Check(!Valid_Sam_Nodes(3, detached, sam), "detached SAM launcher falls back");
	int const extended[] = { -1, 0, 1, 0 };
	char const * extra[] = { "hull", "turret", "launcher", "extra" };
	Check(!Valid_Sam_Nodes(4, extended, extra), "extra SAM nodes fall back");
	Check(!Valid_Gate_Nodes(3, chain, sam), "extra gate nodes fall back");
	for (auto id : { "GACTWR_B", "GACTWR_C", "GACTWR_D", "NASAM", "NASAM_A" }) {
		bool const is_vulcan = std::string_view(id) == "GACTWR_B";
		char const * tower[] = { "hull", "turret", is_vulcan ? "barrel" : "launcher" };
		for (float lift : { 0.0f, 0.25f, 0.65f, 1.0f }) {
			pose.LiftOpen = lift;
			Evaluate_Building_Nodes(id, 3, chain, nullptr, id[0] == 'N' ? sam : tower, pose, world);
			auto const & gun = world[2];
			Check_Near(world[1].M[4], 1.0f, 1e-5f, "turret yaw");
			Check_Near(world[1].M[11], 0, 1e-5f, "turret stays on pedestal");
			Check_Near(gun.M[4], S2 / 2, 1e-5f, "turret yaw inherited");
			Check_Near(gun.M[8], S2 / 2, 1e-5f, "target elevation");
			if (is_vulcan) {
				Check_Near(gun.M[7], -recoil_component, 1e-5f, "recoil follows local bore");
				Check_Near(gun.M[11], -recoil_component, 1e-5f, "vertical recoil capped along bore");
			} else {
				Check_Near(gun.M[3], 0.0f, 1e-5f, "missile launcher X stays at pivot under recoil");
				Check_Near(gun.M[7], 0.0f, 1e-5f, "missile launcher Y stays at pivot under recoil");
				Check_Near(gun.M[11], 0.0f, 1e-5f, "missile launcher Z stays at pivot under recoil");
			}
		}
	}
	pose.LiftOpen = 0.0f;
	pose.Recoil = 0.0f;
	for (auto id : { "NASAM", "NASAM_A" }) {
		for (float pitch : { -2.0f, 2.0f }) {
			pose.BarrelPitchRad = pitch;
			Evaluate_Building_Nodes(id, 3, chain, nullptr, sam, pose, world);
			Check_Near(world[2].M[8], std::sin(pitch < 0 ? -0.08f : 1.05f), 1e-5f, "SAM pitch clamped at launcher");
			Check_Near(world[2].M[11], 0, 1e-5f, "SAM launcher rests at pivot");
		}
	}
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

	// GARADR turns from 23 degrees to 56 and back over Art_Period(28, 220), and stays at 23 without power.
	{
		char const * names[] = { "hull", "turntable", "dish" };
		int parents[] = { -1, 0, 1 };
		float pivots[3][3] = {};
		in.Powered = false;
		in.TimeSec = 28.0f / 15.0f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GARADR", 3, parents, pivots, names, in, world);
		Check_Near(world[1].M[0], std::cos(GpuMeshBuilding::Deg_To_Rad(23.0f)), 1.0e-5f, "GARADR unpowered turntable at rest");
		in.Powered = true;
		GpuMeshBuilding::Evaluate_Building_Nodes("GARADR", 3, parents, pivots, names, in, world);
		Check_Near(world[1].M[0], std::cos(GpuMeshBuilding::Deg_To_Rad(39.5f)), 1.0e-4f, "GARADR half way after a quarter of its turn");
		in.TimeSec = 56.0f / 15.0f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GARADR", 3, parents, pivots, names, in, world);
		Check_Near(world[1].M[0], std::cos(GpuMeshBuilding::Deg_To_Rad(56.0f)), 1.0e-4f, "GARADR at its far end after half of it");
	}

	{
		char const * names[] = { "plunger_1", "plunger_2", "plunger_3", "rotor", "plasma" };
		float pivots[5][3] = {};
		pivots[4][2] = 109.1077f;
		in = GpuMeshBuilding::BuildingPoseInput{};
		GpuMeshBuilding::Evaluate_Building_Nodes("CASPIK", 5, nullptr, pivots, names, in, world);
		Check_Near(world[0].M[11], -0.88542437f, 1.0e-5f, "CASPIK initial plunger stroke");
		Check_Near(world[4].M[10], 1.41f, 1.0e-5f, "CASPIK plasma expansion");
		Check_Near(world[4].M[11], pivots[4][2], 1.0e-5f, "CASPIK plasma pivot stays put");
		in.TimeSec = 2.25f;
		GpuMeshBuilding::Evaluate_Building_Nodes("CASPIK", 5, nullptr, pivots, names, in, world);
		Check_Near(world[0].M[11], 0.79524226f, 1.0e-5f, "CASPIK quarter-cycle plunger stroke");
		Check_Near(world[3].M[4], -1.0f, 1.0e-5f, "CASPIK rotor turns clockwise");
		Check_Near(world[4].M[10], 0.78f, 1.0e-5f, "CASPIK plasma contraction");
	}

	{
		char const * names[] = { "boom", "claw" };
		int parents[] = { -1, 0 };
		in = GpuMeshBuilding::BuildingPoseInput{};
		in.TimeSec = 1.5f;
		in.ProductionProgress = 0.5f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GACNST", 2, parents, nullptr, names, in, world);
		Check_Near(world[0].M[0], 1.0f, 1.0e-5f, "idle crane stays at rest");
		in.Producing = true;
		GpuMeshBuilding::Evaluate_Building_Nodes("GACNST", 2, parents, nullptr, names, in, world);
		Check_Near(world[0].M[0], 1.0f, 1.0e-5f, "and so it does while something is being built");
		in.Crane = 0.5f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GACNST", 2, parents, nullptr, names, in, world);
		Check(std::fabs(world[0].M[2]) > 0.05f, "a building that is placed moves the boom");
		Check_Near(world[1].M[0], 1.0f, 1.0e-5f, "claw hangs plumb");
	}

	{
		using namespace YardCrane;
		auto const frame = [](float f) { return At((f - FIRST) / (LAST - FIRST)); };
		for (float share : { 0.0f, 1.0f }) {
			Pose const rest = At(share);
			Check_Near(rest.Boom.M[0], 1.0f, 1.0e-4f, "the crane begins and ends at rest");
			Check(rest.Wind < 1.0e-3f && rest.Jaws < 1.0e-3f && !rest.CrateShown && !rest.SteelShown, "with nothing on its hook");
		}
		Pose before = At(0.0f);
		for (int i = 1; i <= 1160; ++i) {
			Pose const now = At(float(i) / 1160.0f);
			if (before.CrateShown && now.CrateShown) {
				Check(std::hypot(now.Crate.X - before.Crate.X, now.Crate.Y - before.Crate.Y, now.Crate.Z - before.Crate.Z) < 0.5f, "the crate never jumps");
			}
			Check(std::fabs(now.Boom.M[1] - before.Boom.M[1]) < 0.01f && std::fabs(now.Wind - before.Wind) < 0.15f && std::fabs(now.Jaws - before.Jaws) < 0.03f, "nor does the crane");
			Check(now.Wind < FALLS_TOP - FALLS_LOW, "some rope is left");
			before = now;
		}
		Check_Near(frame(50.0f).Crate.Z, ON_PAD, 1.0e-4f, "the crate stands on the pad");
		Check(frame(63.0f).Side[0] > 1.56f && frame(63.0f).SteelShown && frame(100.0f).Side[0] < 1.0e-3f && !frame(100.0f).SteelShown, "it opens, and is empty when it closes");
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

void Test_Silo_Fill(void)
{
	using namespace GpuMeshBuilding::SiloFillMath;
	Check_Near(Fraction(1, 100), 0.01f, 1.0e-6f, "a small deposit is visible");
	Check(Fraction(-1, 100) == 0.0f && Fraction(101, 100) == 1.0f && Fraction(1, 0) == 1.0f, "fill is bounded");
	Check(Smooth(0.4f, 0.9f, 0.0f) == 0.4f && Smooth(0.4f, 0.9f, 0.0f, true) == 0.9f, "pause holds, reset snaps");
	float const one = Smooth(0.0f, 1.0f, 0.45f);
	Check_Near(one, 1.0f - std::exp(-1.0f), 1.0e-6f, "fill time constant");
	float shown = 0.0f;
	for (int i = 0; i < 270; ++i) {
		float const next = Smooth(shown, 1.0f, 1.0f / 60.0f);
		Check(next > shown && next - shown < 0.04f, "deposits glide upward");
		shown = next;
		if (i == 26) Check_Near(shown, one, 1.0e-6f, "fill is independent of picture rate");
	}
	Check(shown > 0.999f && shown <= 1.0f, "approaches full");
	Check_Near(Smooth(1.0f, 0.0f, 0.45f), 1.0f - one, 1.0e-6f, "spending glides down");
	for (int count : { 1, 2, 4, 16 }) {
		float previous = 0.0f;
		for (int i = 0; i <= 3000; ++i) {
			float const fill = float(i) / 3000.0f;
			Blend const pair = Frames(fill, count);
			Check(pair.FrameA >= 0 && pair.FrameB < count && pair.FrameB == std::min(pair.FrameA + 1, count - 1)
				&& pair.Mix >= 0.0f && pair.Mix < 1.0f, "valid adjacent silo frames");
			float const sample = float(pair.FrameA) + pair.Mix;
			Check_Near(sample, fill * float(count - 1), 1.0e-6f, "frame mix is continuous at every boundary");
			Check(sample >= previous, "fill never moves backward");
			previous = sample;
		}
	}
	Blend const third = Frames(1.0f / 3.0f, 4);
	Check(third.FrameA == 1 && third.FrameB == 2 && third.Mix == 0.0f, "exact third starts the next pair");
	Check(Frames(-1.0f, 4).FrameA == 0 && Frames(2.0f, 4).FrameB == 3, "frame endpoints clamp");
}


void Test_Production_Motion(void)
{
	using namespace GpuMeshBuilding;
	auto spin = [](char const * id, char const * node, float period, float sign) {
		BuildingPoseInput in;
		in.TimeSec = 0.125f * period;
		GpuMeshPose::Mat34 world[1];
		for (bool work : { false, true }) {
			in.Producing = work;
			Evaluate_Building_Nodes(id, 1, nullptr, nullptr, &node, in, world);
			float const angle = sign * TAU_F * 0.125f;
			Check_Near(world[0].M[4], std::sin(angle), 1.0e-5f, "a mechanism turns at its own pace, at work or not");
			Check_Near(world[0].M[0], std::cos(angle), 1.0e-5f, "production rotation angle");
		}
		BuildingAnimState clock;
		clock.Step(0, true, false, 0, 0, 0, 0, false);
		clock.Step(0.1f, true, false, 0, 0, 0, 0, false);
		clock.Step(0.1f, true, false, 0, 0, 0, 0, false, 0.02f);
		in.SpinTimeSec = clock.SpinPhase;
		Evaluate_Building_Nodes(id, 1, nullptr, nullptr, &node, in, world);
		Check_Near(world[0].M[4], std::sin(sign * TAU_F * 0.12f / period), 1.0e-5f, "of a fast game's time a mechanism takes what there is for it");
	};
	spin("NAHAND", "wrist_core", Art_Period(9, 350), 1.0f);
	for (auto id : { "GAAIRC", "NAAIRC" }) spin(id, "radar", Art_Period(19, 280), 1.0f);

	BuildingPoseInput in;
	GpuMeshPose::Mat34 world[2];
	in.TimeSec = 0.8f;
	for (char const * antenna : { "radar_l", "radar_r" }) {
		Evaluate_Building_Nodes("GAPILE", 1, nullptr, nullptr, &antenna, in, world);
		Check(world[0].M[0] == 1.0f && world[0].M[4] == 0.0f, "the barracks' antennas stand still, as in the original pictures");
	}
	char const * rotor[] = { "cap_rotor" };
	in.FillLevel = 0.5f;
	Evaluate_Building_Nodes("GASILO", 1, nullptr, nullptr, rotor, in, world);
	Check_Near(world[0].M[4], std::sin(Deg_To_Rad(16.0f)), 1.0e-5f, "silo rotor tracks fill");
	char const * crane[] = { "boom", "claw" };
	int const parents[] = { -1, 0 };
	float const pivot[][3] = { { 0, 0, 0 }, { -34.93f, -1.7f, 15.47f } };
	in.Producing = true;
	in.ProductionProgress = 0.25f;
	Evaluate_Building_Nodes("GACNST", 2, parents, pivot, crane, in, world);
	Check_Near(world[1].M[11], 15.47f, 1.0e-5f, "the crane rests during a build");
	in.Crane = (63.0f - YardCrane::FIRST) / (YardCrane::LAST - YardCrane::FIRST);
	Evaluate_Building_Nodes("GACNST", 2, parents, pivot, crane, in, world);
	Check(world[1].M[11] > 16.0f, "and lifts its grab clear of the crate when the building is placed");
}


void Test_Airfield_And_Foundry_Spin(void)
{
	char const * radar[] = { "radar" };
	char const * fans[] = { "fan_0", "fan_1", "fan_2", "fan_3" };
	GpuMeshPose::Mat34 world[4];
	GpuMeshBuilding::BuildingPoseInput in;
	for (bool powered : { true, false }) {
		in.Powered = powered;
		auto check_turn = [&](GpuMeshPose::Mat34 const & pose, float direction, char const * msg) {
			float const c = powered ? 0.0f : 1.0f;
			float const s = powered ? direction : 0.0f;
			float const expected[] = { c, -s, 0, 0, s, c, 0, 0, 0, 0, 1, 0 };
			for (int i = 0; i < 12; ++i) {
				Check_Near(pose.M[i], expected[i], 1.0e-5f, msg);
			}
		};

		in.TimeSec = 0.95f;
		for (auto id : { "GAAIRC", "NAAIRC" }) {
			bool const nod = std::strcmp(id, "NAAIRC") == 0;
			float const pivot[][3] = { { nod ? 10.826f : 9.48f, nod ? 55.886f : 54.07f, nod ? 49.449f : 35.81f } };
			GpuMeshBuilding::Evaluate_Building_Nodes(id, 1, nullptr, pivot, radar, in, world);
			for (int axis = 0; axis < 3; ++axis) {
				Check_Near(world[0].M[axis * 4 + 3], pivot[0][axis], 1.0e-5f, "radar bearing stays on mast");
				world[0].M[axis * 4 + 3] = 0;
			}
			check_turn(world[0], 1.0f, "airfield radar rotates around vertical axis");
		}
		char const * wrist[] = { "wrist_core" };
		in.TimeSec = 0.3f;
		GpuMeshBuilding::Evaluate_Building_Nodes("NAHAND", 1, nullptr, nullptr, wrist, in, world);
		check_turn(world[0], 1.0f, "wrist turbine follows power");

		in.TimeSec = 0.375f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GAREFN", 4, nullptr, nullptr, fans, in, world);
		for (int i = 0; i < 4; ++i) {
			check_turn(world[i], i < 2 ? 1.0f : -1.0f, fans[i]);
		}

		// The fans in the Nod cooling towers all turn the same way.
		char const * cores[] = { "reactor_core", "aux_core_1", "aux_core_2" };
		for (auto id : { "NAPOWR", "NAAPWR" }) {
			in.TimeSec = std::strcmp(id, "NAPOWR") == 0 ? 0.75f : 0.625f;
			GpuMeshBuilding::Evaluate_Building_Nodes(id, 3, nullptr, nullptr, cores, in, world);
			for (int i = 0; i < 3; ++i) {
				check_turn(world[i], -1.0f, cores[i]);
			}
		}
	}
}

// The pads of the helipads' models, for the landing places of YRPARITY.INI and the offsets of buildings.ini.
void Test_Landing_Pads(void)
{
	Check(GpuMeshBuilding::Landing_Pad_Share(0.0f, 0.0f) == 1.0f && GpuMeshBuilding::Landing_Pad_Share(0.0f, 64.0f) == 1.0f, "what stands on the pad is drawn in its middle");
	Check(GpuMeshBuilding::Landing_Pad_Share(312.0f, 0.0f) == 0.0f && GpuMeshBuilding::Landing_Pad_Share(0.0f, 150.0f) == 0.0f, "and what flies over it or stands beside it where it is");
	float before = 1.0f;
	for (int height = 0; height <= 320; ++height) {
		float const share = GpuMeshBuilding::Landing_Pad_Share(float(height), 0.0f);
		Check(share <= before && before - share < 0.006f, "it comes to the middle without a jump");
		before = share;
	}

	// Four landing places, in leptons from the middle of a foundation of four by four cells, whose corner is 512 away.
	float const docks[4][2] = { { -304.0f, -123.0f }, { 266.0f, -123.0f }, { -304.0f, 292.0f }, { 266.0f, 292.0f } };
	for (char const * id : { "GAAIRC", "NAAIRC" }) {
		Check(GpuMeshBuilding::Find_Landing_Pad(id, 4) == nullptr, "an airfield has four pads");
		for (int pad = 0; pad < 4; ++pad) {
			GpuMeshBuilding::LandingPad const * const place = GpuMeshBuilding::Find_Landing_Pad(id, pad);
			Check(place != nullptr, "and each has its place");
			if (place == nullptr) continue;
			float x = 0.0f, y = 0.0f;
			GpuMeshBuilding::Landing_Pad_Shift(*place, 0.0f, 42.0f, 512.0f + docks[pad][0], 512.0f + docks[pad][1], x, y);
			float const right = 0.70710678f * (x + y), down = 0.35355339f * (x - y);
			Check(std::fabs(right) < 0.5f && down < -3.5f && down > -4.6f, "which is four pixels above the landing place in the picture");
		}
	}
	Check(GpuMeshBuilding::Find_Landing_Pad("GAHPAD", 0) != nullptr && GpuMeshBuilding::Find_Landing_Pad("GAHPAD", 1) == nullptr, "a helipad has one");
	Check(GpuMeshBuilding::Find_Landing_Pad("GAAIRS", 0) == nullptr, "an airstrip has its own way (Aircraft_Elevator_Drop)");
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

		for (int i = 0; i < 200; ++i) {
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
		in.SpinTimeSec = 28.0f / 15.0f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GARADR", 3, parents, pivots, names, in, world);
		Check_Near(world[1].M[0], std::cos(GpuMeshBuilding::Deg_To_Rad(39.5f)), 1.0e-4f, "smooth_spin drives unpowered coast-down phase");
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
		Check_Near(wx, 1000.0f + 10.0f * 7.5424723f, 0.05f, "world leptons x matches isotropic scale");
		Check_Near(wy, 2000.0f + 6.0f * 7.5424723f, 0.05f, "world leptons y matches isotropic scale");
		Check_Near(wz, 100.0f + 20.0f * 7.5424723f, 0.05f, "world leptons z matches isotropic scale");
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

// The source tree root, from this file's own path (tests/gpumesh/building_test.cpp).
std::string Source_Root(void)
{
	std::string path = __FILE__;
	for (int up = 0; up < 3; ++up) {
		std::size_t const cut = path.find_last_of("/\\");
		if (cut == std::string::npos) {
			return ".";
		}
		path.resize(cut);
	}
	return path;
}

void Test_Naairc_Overlay(void)
{
	std::ifstream file(Source_Root() + "/code/building3d.cpp");
	std::string const src((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	auto const modeled = src.find("bool Is_Modeled_Anim_Building(");
	auto const ids_end = src.find("};", modeled);
	Check(ids_end != std::string::npos && src.find("\"NAAIRC\"", modeled) < ids_end, "NAAIRC has modeled animation");

	auto const start = src.find("bool Building3D::Hides_Building_Anim(");
	auto const slots = src.find("static int const ACTIVE_SLOTS[]", start);
	auto const airfield = src.find("if (entry->Id == \"GAAIRC\" || entry->Id == \"NAAIRC\")", start);
	Check(airfield < slots && src.find("owner.Anims[BANIM_ACTIVE_ONE]", airfield) < slots
		&& src.find("owner.Anims[BANIM_ACTIVE_TWO]", airfield) < slots, "both airfields replace dish and pad sweep");
}

// Reconciled GAPOWR / GAPLUG upgrade socket placement and rotor kinematics verified against live .TSM flange centroids:
// - GAPOWR.TSM (OffsetX=0, OffsetY=18): east built-in pad (25.8801, 7.3539), south upgrade 0 pad (25.8801, -26.5872),
//   west upgrade 1 pad (-8.0610, -26.5872); GAPOWR_B.TSM (OffsetX=0, OffsetY=18) is modeled at (25.8801, 7.3539).
// - GAPLUG.TSM (OffsetX=-12, OffsetY=22): upgrade 0 pad (20.2233, -33.3754), upgrade 1 pad (-13.7179, -33.3754);
//   GAPLUG_D/E/F.TSM (OffsetX=-12, OffsetY=22) are modeled at (20.2233, -33.3754).
void Test_Plug_Placement(void)
{
	GpuMeshPose::Mat34 const id = GpuMeshPose::Mat34::Identity();
	float const base_x = 200.0f, base_y = 300.0f;
	int const z_adj = -13;

	// 1. GAPOWR built-in right turbine + 2 upgrade sockets match GAPOWR.TSM flange centroids to < 0.001 px.
	{
		float const ox = 0.0f, oy = 18.0f;
		float host_sx[3] = {}, host_sy[3] = {}, host_zk[3] = {};
		GpuMeshBuilding::Project_Node_Offset(id, 25.8801f,   7.3539f, 7.5979f, base_x + ox, base_y + oy, z_adj, host_sx[0], host_sy[0], host_zk[0]);
		GpuMeshBuilding::Project_Node_Offset(id, 25.8801f, -26.5872f, 7.5979f, base_x + ox, base_y + oy, z_adj, host_sx[1], host_sy[1], host_zk[1]);
		GpuMeshBuilding::Project_Node_Offset(id, -8.0610f, -26.5872f, 7.5979f, base_x + ox, base_y + oy, z_adj, host_sx[2], host_sy[2], host_zk[2]);

		int tdx = 0, tdy = 0;
		GpuMeshBuilding::Gapowr_Turbine_Offset(0, 0, tdx, tdy);
		Check(tdx == 0 && tdy == 0, "GAPOWR built-in turbine offset at ActiveAnimTwo (0,0)");
		float psx = 0.0f, psy = 0.0f, pzk = 0.0f;
		GpuMeshBuilding::Project_Node_Offset(id, 25.8801f, 7.3539f, 7.5979f, base_x + float(tdx) + ox, base_y + float(tdy) + oy, z_adj, psx, psy, pzk);
		Check_Near(psx, host_sx[0], 1.0e-3f, "GAPOWR built-in turbine sx matches east flange");
		Check_Near(psy, host_sy[0], 1.0e-3f, "GAPOWR built-in turbine sy matches east flange");
		Check_Near(pzk, host_zk[0], 1.0e-2f, "GAPOWR built-in turbine depth key matches east flange");

		// Stock ART.INI: PowerUp1Loc=(-24,13), PowerUp2Loc=(-48,0), ActiveAnimTwo=(0,0).
		int u0x = 0, u0y = 0;
		GpuMeshBuilding::Upgrade_Plug_Offset("GAPOWR", 0, -24, 13, -24, 13, 0, 0, u0x, u0y);
		Check(u0x == -24 && u0y == 12, "GAPOWR upgrade 0 reconciles PowerUp1Loc (-24,13) to 3D flange (-24,12)");
		GpuMeshBuilding::Project_Node_Offset(id, 25.8801f, 7.3539f, 7.5979f, base_x + float(u0x) + ox, base_y + float(u0y) + oy, z_adj, psx, psy, pzk);
		Check_Near(psx, host_sx[1], 1.0e-3f, "GAPOWR upgrade 0 sx matches south flange");
		Check_Near(psy, host_sy[1], 1.0e-3f, "GAPOWR upgrade 0 sy matches south flange");
		Check_Near(pzk, host_zk[1], 1.0e-2f, "GAPOWR upgrade 0 depth key matches south flange");

		int u1x = 0, u1y = 0;
		GpuMeshBuilding::Upgrade_Plug_Offset("GAPOWR", 1, -48, 0, -24, 13, 0, 0, u1x, u1y);
		Check(u1x == -48 && u1y == 0, "GAPOWR upgrade 1 offset (-48,0)");
		GpuMeshBuilding::Project_Node_Offset(id, 25.8801f, 7.3539f, 7.5979f, base_x + float(u1x) + ox, base_y + float(u1y) + oy, z_adj, psx, psy, pzk);
		Check_Near(psx, host_sx[2], 1.0e-3f, "GAPOWR upgrade 1 sx matches west flange");
		Check_Near(psy, host_sy[2], 1.0e-3f, "GAPOWR upgrade 1 sy matches west flange");
		Check_Near(pzk, host_zk[2], 1.0e-2f, "GAPOWR upgrade 1 depth key matches west flange");
	}

	// 2. GAPLUG 2 upgrade sockets match GAPLUG.TSM and GAPLUG_D/E/F.TSM flange centroids to < 0.001 px.
	{
		float const ox = -12.0f, oy = 22.0f;
		float host_sx[2] = {}, host_sy[2] = {}, host_zk[2] = {};
		GpuMeshBuilding::Project_Node_Offset(id,  20.2233f, -33.3754f, 7.5633f, base_x + ox, base_y + oy, z_adj, host_sx[0], host_sy[0], host_zk[0]);
		GpuMeshBuilding::Project_Node_Offset(id, -13.7179f, -33.3754f, 7.5633f, base_x + ox, base_y + oy, z_adj, host_sx[1], host_sy[1], host_zk[1]);

		// Stock ART.INI: PowerUp1Loc=(0,0), PowerUp2Loc=(-24,-12).
		int p0x = 0, p0y = 0, p1x = 0, p1y = 0;
		GpuMeshBuilding::Upgrade_Plug_Offset("GAPLUG", 0, 0, 0, 0, 0, 0, 0, p0x, p0y);
		GpuMeshBuilding::Upgrade_Plug_Offset("GAPLUG", 1, -24, -12, 0, 0, 0, 0, p1x, p1y);
		Check(p0x == 0 && p0y == 0, "GAPLUG upgrade 0 stands at (0,0)");
		Check(p1x == -24 && p1y == -12, "GAPLUG upgrade 1 shifts by (-24,-12)");

		float psx = 0.0f, psy = 0.0f, pzk = 0.0f;
		GpuMeshBuilding::Project_Node_Offset(id, 20.2233f, -33.3754f, 7.5633f, base_x + float(p0x) + ox, base_y + float(p0y) + oy, z_adj, psx, psy, pzk);
		Check_Near(psx, host_sx[0], 1.0e-3f, "GAPLUG upgrade 0 sx matches right-south flange");
		Check_Near(psy, host_sy[0], 1.0e-3f, "GAPLUG upgrade 0 sy matches right-south flange");
		Check_Near(pzk, host_zk[0], 1.0e-2f, "GAPLUG upgrade 0 depth key matches right-south flange");

		GpuMeshBuilding::Project_Node_Offset(id, 20.2233f, -33.3754f, 7.5633f, base_x + float(p1x) + ox, base_y + float(p1y) + oy, z_adj, psx, psy, pzk);
		Check_Near(psx, host_sx[1], 1.0e-3f, "GAPLUG upgrade 1 sx matches left-west flange");
		Check_Near(psy, host_sy[1], 1.0e-3f, "GAPLUG upgrade 1 sy matches left-west flange");
		Check_Near(pzk, host_zk[1], 1.0e-2f, "GAPLUG upgrade 1 depth key matches left-west flange");
	}

	// 3. GAPOWR turbine_core, GAPOWR_B turbine_ring, and GAPLUG / GAPLUG_E / GAPLUG_F rotor kinematics.
	{
		GpuMeshPose::Mat34 world[2];
		int const parents[2] = { -1, 0 };
		float const powr_pivots[2][3] = { { 0.0f, 0.0f, 0.0f }, { -7.6368f, 7.7782f, 40.6455f } };
		char const * powr_names[2] = { "hull", "turbine_core" };
		float const powrb_pivots[2][3] = { { 0.0f, 0.0f, 0.0f }, { 25.8801f, 7.3539f, 11.8934f } };
		char const * powrb_names[2] = { "hull", "turbine_ring" };

		GpuMeshBuilding::BuildingPoseInput in;
		in.TimeSec = 0.8f;
		in.Powered = true;
		GpuMeshBuilding::Evaluate_Building_Nodes("GAPOWR", 2, parents, powr_pivots, powr_names, in, world);
		Check_Near(world[1].M[0], 0.0f, 1.0e-4f, "GAPOWR powered turbine_core cos(90 deg)");
		Check_Near(world[1].M[4], 1.0f, 1.0e-4f, "GAPOWR powered turbine_core sin(90 deg)");
		Check_Near(world[1].M[3], -7.6368f, 1.0e-4f, "GAPOWR turbine_core pivot X preserved");
		Check_Near(world[1].M[7], 7.7782f, 1.0e-4f, "GAPOWR turbine_core pivot Y preserved");
		Check_Near(world[1].M[11], 40.6455f, 1.0e-4f, "GAPOWR turbine_core pivot Z preserved");

		GpuMeshBuilding::Evaluate_Building_Nodes("GAPOWR_B", 2, parents, powrb_pivots, powrb_names, in, world);
		Check_Near(world[1].M[0], 0.0f, 1.0e-4f, "GAPOWR_B powered turbine_ring cos(90 deg)");
		Check_Near(world[1].M[4], 1.0f, 1.0e-4f, "GAPOWR_B powered turbine_ring sin(90 deg)");
		Check_Near(world[1].M[3], 25.8801f, 1.0e-4f, "GAPOWR_B turbine_ring pivot X preserved");
		Check_Near(world[1].M[7], 7.3539f, 1.0e-4f, "GAPOWR_B turbine_ring pivot Y preserved");

		in.Powered = false;
		GpuMeshBuilding::Evaluate_Building_Nodes("GAPOWR", 2, parents, powr_pivots, powr_names, in, world);
		Check_Near(world[1].M[0], 1.0f, 1.0e-5f, "GAPOWR unpowered turbine_core frozen");
		GpuMeshBuilding::Evaluate_Building_Nodes("GAPOWR_B", 2, parents, powrb_pivots, powrb_names, in, world);
		Check_Near(world[1].M[0], 1.0f, 1.0e-5f, "GAPOWR_B unpowered turbine_ring frozen");

		char const * plugf_names[2] = { "hull", "dish_head" };
		float const plugf_pivots[2][3] = {};
		in.Powered = true;
		in.TimeSec = 56.0f / 15.0f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GAPLUG_F", 2, parents, plugf_pivots, plugf_names, in, world);
		Check_Near(world[1].M[0], std::cos(GpuMeshBuilding::Deg_To_Rad(46.0f)), 1.0e-4f, "GAPLUG_F PingPong turnaround at Art_Period(28, 220) / 2");
		in.TimeSec = 112.0f / 15.0f;
		GpuMeshBuilding::Evaluate_Building_Nodes("GAPLUG_F", 2, parents, plugf_pivots, plugf_names, in, world);
		Check_Near(world[1].M[0], 1.0f, 1.0e-4f, "GAPLUG_F PingPong round-trip completes at Art_Period(28, 220)");
	}

	// 4. Verify building3d.cpp wires Gapowr_Turbine_Offset, Upgrade_Plug_Offset, and Guard_Mesh_Ready.
	{
		std::ifstream file(Source_Root() + "/code/building3d.cpp", std::ios::binary);
		std::string const src((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		Check(!src.empty(), "building3d.cpp source is readable");
		Check(src.find("GpuMeshBuilding::Gapowr_Turbine_Offset(") != std::string::npos,
			"Building3D::Draw uses Gapowr_Turbine_Offset for built-in GAPOWR_B");
		Check(src.find("GpuMeshBuilding::Upgrade_Plug_Offset(") != std::string::npos,
			"Building3D::Draw uses Upgrade_Plug_Offset for upgrade plugs");
		Check(src.find("Guard_Mesh_Ready(") != std::string::npos,
			"Building3D::Stands_In verifies actual guard mesh readiness");
		Check(src.find("Has_Full_Custom_Lights_Id(") != std::string::npos,
			"Building3D::Has_Custom_Lights gates only full custom light structures");
		auto const door_pos = src.find("bool Building3D::Hides_Door(");
		auto const turret_pos = (door_pos != std::string::npos) ? src.find("bool Building3D::Hides_Voxel_Turret(", door_pos) : std::string::npos;
		auto const door_base = (door_pos != std::string::npos) ? src.find("Base_Building_Id(entry->Id)", door_pos) : std::string::npos;
		Check(door_base != std::string::npos && (turret_pos == std::string::npos || door_base < turret_pos),
			"Building3D::Hides_Door normalizes variant IDs via Base_Building_Id");
	}
}

void Test_Scale_And_Barracks_Exit(void)
{
	using namespace GpuMeshBuilding;

	// 1. Manifest Scale= parsing, clamping, and fallback defaults.
	{
		char const * const ini =
			"[GAPILE]\n"
			"OffsetX=0.0000\n"
			"OffsetY=16.8000\n"
			"Scale=1.2000\n"
			"Body100=GAPILE.TSM\n"
			"[DEFAULT]\n"
			"Body100=GAPOWR.TSM\n"
			"[TINY]\n"
			"Scale=0.05\n"
			"[HUGE]\n"
			"Scale=9.5\n"
			"[ZERO]\n"
			"Scale=0\n"
			"[NEG]\n"
			"Scale=-1.5\n";
		auto const entries = Parse_Manifest_Text(ini);
		Check(entries.size() == 6u, "parsed 6 scale manifest sections");
		if (entries.size() == 6u) {
			Check_Near(entries[0].Scale, 1.2f, 1.0e-5f, "GAPILE manifest Scale=1.2");
			Check_Near(entries[0].OffsetY, 16.8f, 1.0e-5f, "GAPILE manifest OffsetY=16.8");
			Check_Near(entries[1].Scale, 1.0f, 1.0e-5f, "omitted Scale defaults to 1.0");
			Check_Near(entries[2].Scale, 0.25f, 1.0e-5f, "Scale below minimum clamps to 0.25");
			Check_Near(entries[3].Scale, 4.0f, 1.0e-5f, "Scale above maximum clamps to 4.0");
			Check_Near(entries[4].Scale, 1.0f, 1.0e-5f, "Scale=0 falls back to 1.0");
			Check_Near(entries[5].Scale, 1.0f, 1.0e-5f, "negative Scale falls back to 1.0");
		}
	}

	// 2. Scale_World_Nodes scales all 3x4 entries uniformly while preserving unit normals after renormalization.
	{
		GpuMeshPose::Mat34 nodes[2] = { GpuMeshPose::Mat34::Identity(), GpuMeshPose::Mat34::RotZ(0.75f) };
		nodes[1].M[3] = 5.0f;
		nodes[1].M[7] = -10.0f;
		nodes[1].M[11] = 2.5f;
		Scale_World_Nodes(nodes, 2, 1.2f);
		Check_Near(nodes[0].M[0], 1.2f, 1.0e-5f, "scaled identity X");
		Check_Near(nodes[0].M[5], 1.2f, 1.0e-5f, "scaled identity Y");
		Check_Near(nodes[0].M[10], 1.2f, 1.0e-5f, "scaled identity Z");
		Check_Near(nodes[1].M[3], 6.0f, 1.0e-5f, "scaled translation X");
		Check_Near(nodes[1].M[7], -12.0f, 1.0e-5f, "scaled translation Y");
		Check_Near(nodes[1].M[11], 3.0f, 1.0e-5f, "scaled translation Z");
		float const rx = nodes[1].M[0] * 0.6f + nodes[1].M[1] * 0.8f;
		float const ry = nodes[1].M[4] * 0.6f + nodes[1].M[5] * 0.8f;
		Check_Near(std::sqrt(rx * rx + ry * ry), 1.2f, 1.0e-5f, "uniform scale preserves normal angle");

		// Scale_Lamp_Radius scales geometric radii but leaves 1-based LIGHT indices untouched.
		Check_Near(Scale_Lamp_Radius(BuildingLamp::LENS, 1.05f, 1.2f), 1.26f, 1.0e-5f, "LENS radius scales with model");
		Check_Near(Scale_Lamp_Radius(BuildingLamp::PAINT, 1.25f, 1.2f), 1.50f, 1.0e-5f, "PAINT radius scales with model");
		Check_Near(Scale_Lamp_Radius(BuildingLamp::LIGHT, 3.0f, 1.2f), 3.0f, 1.0e-5f, "LIGHT index stays untouched");
	}

	// 3. GdiBarracksExit origin/spawn mapping and Hand-of-Nod-style rising emergence path.
	{
		float ox = 0.0f, oy = 0.0f, ax = 0.0f, ay = 0.0f;
		GdiBarracksExit::Origin_In_Cells(0.0f, 18.0f, ox, oy);
		Check_Near(ox, 0.75f, 1.0e-5f, "Origin_In_Cells(0,18) cx");
		Check_Near(oy, 0.75f, 1.0e-5f, "Origin_In_Cells(0,18) cy");
		GdiBarracksExit::Appears_In_Model(0.0f, 18.0f, ax, ay);
		Check_Near(ax, 16.9706f, 1.0e-3f, "Appears_In_Model(0,18) matches stock APPEARS_X");
		Check_Near(ay, -33.9411f, 1.0e-3f, "Appears_In_Model(0,18) matches stock APPEARS_Y");

		// OffsetY=16.8 keeps the 2x2 foundation center (1.0, 1.0) fixed when Scale=1.2.
		GdiBarracksExit::Origin_In_Cells(0.0f, 16.8f, ox, oy);
		Check_Near(ox, 0.70f, 1.0e-5f, "Origin_In_Cells(0,16.8) cx");
		Check_Near(oy, 0.70f, 1.0e-5f, "Origin_In_Cells(0,16.8) cy");
		GdiBarracksExit::Appears_In_Model(0.0f, 16.8f, ax, ay);
		Check_Near(GdiBarracksExit::Through(1.2f), GdiBarracksExit::THROUGH_BASE * 1.2f, 1.0e-4f, "Through scales with model");

		for (float const scale : { 1.0f, 1.2f }) {
			float const off_y = (scale > 1.1f) ? 16.8f : 18.0f;
			GdiBarracksExit::Appears_In_Model(0.0f, off_y, ax, ay);
			float const rise_dist = (GdiBarracksExit::START_Y - GdiBarracksExit::RAMP_TOP) * scale;

			// At spawn (walked = 0): centered on doorway inside parted doors, sunk below threshold.
			auto const p0 = GdiBarracksExit::Comes_Out(ax, ay, ay, scale, 0.0f);
			Check_Near(ax + p0.X, GdiBarracksExit::DOOR_X * scale, 1.0e-4f, "spawn sits on doorway centerline");
			Check_Near(ay + p0.Y, GdiBarracksExit::START_Y * scale, 1.0e-4f, "spawn starts inside parted doors");
			Check_Near(p0.Up, -GdiBarracksExit::DOWN_START * scale, 1.0e-4f, "spawn begins recessed below threshold");

			// Monotonic rise across [0, rise_dist] reaching exact ramp-top slab height with C0 continuity.
			float prev_up = p0.Up;
			for (int step = 1; step <= 40; ++step) {
				float const w = rise_dist * float(step) / 40.0f;
				auto const p = GdiBarracksExit::Comes_Out(ax + w * 0.333f, ay - w, ay, scale, 0.0f);
				Check(p.Up >= prev_up - 1.0e-5f, "rising emergence climbs monotonically");
				prev_up = p.Up;
			}
			Check_Near(prev_up, GdiBarracksExit::SLAB * scale, 1.0e-4f, "reaches exact slab top at RAMP_TOP");
			auto const just_past = GdiBarracksExit::Comes_Out(ax + (rise_dist + 0.01f) * 0.333f, ay - (rise_dist + 0.01f), ay, scale, 0.0f);
			Check_Near(just_past.Up, GdiBarracksExit::SLAB * scale, 0.01f, "continuous across RAMP_TOP transition");

			// On exposed ramp: stays on top of concrete slab (0 <= Up <= slab).
			float const mid_ramp_w = rise_dist + 3.0f;
			auto const pm = GdiBarracksExit::Comes_Out(ax + mid_ramp_w * 0.333f, ay - mid_ramp_w, ay, scale, 0.0f);
			Check(pm.Up > 0.0f && pm.Up <= GdiBarracksExit::SLAB * scale + 1.0e-4f, "walks on top of exposed concrete ramp");

			// Fully converged back onto simulation path before exit cell center (25.46 mesh units).
			auto const done = GdiBarracksExit::Comes_Out(ax + 8.485f, ay - 25.456f, ay, scale, 0.0f);
			Check_Near(done.X, 0.0f, 1.0e-5f, "converged X before exit cell center");
			Check_Near(done.Y, 0.0f, 1.0e-5f, "converged Y before exit cell center");
			Check_Near(done.Up, 0.0f, 1.0e-5f, "converged Up before exit cell center");
			Check_Near(done.Turn, 0.0f, 1.0e-5f, "converged Turn before exit cell center");

			// Blocked soldier smoothly returns to simulation path at late >= 1.0 even while walked == 0.
			auto const late_done = GdiBarracksExit::Comes_Out(ax, ay, ay, scale, 1.0f);
			Check_Near(late_done.X, 0.0f, 1.0e-5f, "late fallback zeroes X");
			Check_Near(late_done.Y, 0.0f, 1.0e-5f, "late fallback zeroes Y");
			Check_Near(late_done.Up, 0.0f, 1.0e-5f, "late fallback zeroes Up");
			Check_Near(late_done.Turn, 0.0f, 1.0e-5f, "late fallback zeroes Turn");
		}
	}

	// 4. Verify engine source wiring across building3d.cpp, building.cpp, and infantry3d.cpp.
	{
		auto read_src = [](char const * rel) {
			std::ifstream f(Source_Root() + rel, std::ios::binary);
			return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
		};
		std::string const b3d = read_src("/code/building3d.cpp");
		std::string const bld = read_src("/code/building.cpp");
		std::string const inf = read_src("/code/infantry3d.cpp");
		Check(b3d.find("GpuMeshBuilding::Scale_World_Nodes(") != std::string::npos, "building3d.cpp applies Scale_World_Nodes");
		Check(b3d.find("GpuMeshBuilding::Scale_Lamp_Radius(") != std::string::npos, "building3d.cpp scales lamp radii");
		Check(b3d.find("Building3D::Note_Barracks_Exit(") != std::string::npos, "building3d.cpp defines Note_Barracks_Exit");
		Check(b3d.find("Building3D::Barracks_Exit_Leaves(") != std::string::npos, "building3d.cpp defines Barracks_Exit_Leaves");
		Check(bld.find("Building3D::Note_Barracks_Exit(") != std::string::npos, "building.cpp routes GDI barracks exit to Note_Barracks_Exit");
		Check(inf.find("Building3D::Barracks_Exit_Leaves(") != std::string::npos, "infantry3d.cpp applies Barracks_Exit_Leaves");
	}
}

}	// namespace

int Building_Tests(void)
{
	g_bldg_fails = 0;
	Test_Helpers();
	Test_Lod_Transition(1.25f, 1.55f);
	Test_Lod_Transition(1.50f, 1.85f);
	Test_Manifest();
	Test_Lamps();
	Test_Defense_Rigs();
	Test_Articulated_Rigs();
	Test_Silo_Fill();
	Test_Production_Motion();
	Test_Airfield_And_Foundry_Spin();
	Test_Landing_Pads();
	Test_Anim_State_And_Projection();
	Test_Building_Tsm_Parse();
	Test_Naairc_Overlay();
	Test_Plug_Placement();
	Test_Scale_And_Barracks_Exit();
	{
		using namespace GpuMeshBuilding;
		float ox = 0.0f, oy = 0.0f;
		Default_Origin_Offset(10, 5, ox, oy);
		Check_Near(ox, 60.0f, 1.0e-4f, "10x5 offset x");
		Check_Near(oy, 84.0f, 1.0e-4f, "10x5 offset y");

		char const * gnames[10] = { "hull", "radar", "bay_0", "bay_1", "bay_2", "bay_3", "pad_0", "pad_1", "pad_2", "pad_3" };
		int const gparents[10] = { -1, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		float const gpivots[10][3] = {};
		BuildingPoseInput in;
		in.Powered = true;
		in.TimeSec = Art_Period(19, 280) * 0.25f;
		in.BayLift[0] = 1.0f;
		in.BayLift[1] = 0.5f;
		in.BayLift[2] = 0.0f;
		in.BayLift[3] = 0.0f;
		GpuMeshPose::Mat34 world[10];
		Evaluate_Building_Nodes("GAAIRS", 10, gparents, gpivots, gnames, in, world);
		Check_Near(world[1].M[0], 0.0f, 1.0e-3f, "GAAIRS radar spins 90 deg");
		Check_Near(world[2].M[11], 0.0f, 1.0e-4f, "GAAIRS bay_0 fully deployed");
		Check_Near(world[3].M[11], -0.5f * GAAIRS_BAY_DROP, 1.0e-3f, "GAAIRS bay_1 mid-lift");
		Check_Near(world[4].M[11], -GAAIRS_BAY_DROP, 1.0e-3f, "GAAIRS bay_2 retracted");
		unsigned const gmask = Airstrip_Hidden_Mask("GAAIRS", 10, gnames, in.BayLift);
		Check((gmask & (1u << 2)) == 0u && (gmask & (1u << 6)) != 0u, "GAAIRS bay_0 visible hides pad_0");
		Check((gmask & (1u << 3)) == 0u && (gmask & (1u << 7)) == 0u, "GAAIRS bay_1 mid-lift keeps pad_1 visible");
		Check((gmask & (1u << 4)) != 0u && (gmask & (1u << 8)) == 0u, "GAAIRS bay_2 retracted shows pad_2");

		BuildingPoseInput in_lin;
		in_lin.Powered = true;
		in_lin.BayLift[0] = 0.25f;
		GpuMeshPose::Mat34 world_lin[10];
		Evaluate_Building_Nodes("GAAIRS", 10, gparents, gpivots, gnames, in_lin, world_lin);
		Check_Near(world_lin[2].M[11], -0.75f * GAAIRS_BAY_DROP, 1.0e-3f, "GAAIRS bay_0 linear lift without double smoothstep");

		char const * nnames[10] = { "hull", "bay_0", "bay_1", "bay_2", "bay_3", "cap_0", "cap_1", "cap_2", "cap_3", "radar" };
		int const nparents[10] = { -1, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
		float const npivots[10][3] = {};
		Evaluate_Building_Nodes("NAAIRS", 10, nparents, npivots, nnames, in, world);
		Check_Near(world[1].M[11], 0.0f, 1.0e-4f, "NAAIRS bay_0 at apron level");
		Check_Near(world[2].M[11], -0.5f * NAAIRS_BAY_DROP, 1.0e-3f, "NAAIRS bay_1 mid-shaft");
		Check_Near(world[3].M[11], -NAAIRS_BAY_DROP, 1.0e-3f, "NAAIRS bay_2 stowed 13m below");
		Check_Near(world[9].M[0], 0.0f, 1.0e-3f, "NAAIRS radar spins 90 deg when powered");
		unsigned const nmask = Airstrip_Hidden_Mask("NAAIRS", 10, nnames, in.BayLift);
		Check((nmask & (1u << 1)) == 0u && (nmask & (1u << 5)) != 0u, "NAAIRS bay_0 raised hides cap_0");
		Check((nmask & (1u << 3)) != 0u && (nmask & (1u << 7)) == 0u, "NAAIRS bay_2 stowed shows cap_2");

		// Unpowered radar stays fixed on both GAAIRS and NAAIRS.
		for (auto id : { "GAAIRS", "NAAIRS" }) {
			char const * rnames[2] = { "hull", "radar" };
			int const rparents[2] = { -1, 0 };
			float const rpivots[2][3] = {};
			GpuMeshPose::Mat34 rw[2];
			BuildingPoseInput rc;
			rc.Powered = false;
			rc.SpinTimeSec = -1.0f;
			rc.TimeSec = Art_Period(19, 280) * 0.25f;
			Evaluate_Building_Nodes(id, 2, rparents, rpivots, rnames, rc, rw);
			Check_Near(rw[1].M[0], 1.0f, 1.0e-5f, "airstrip radar stays fixed when unpowered");
		}

		Check_Near(Airstrip_Bay_Target_Lift(false, true, false, 0.0f, false), 1.0f, 1.0e-4f, "GDI bay stays up while jet airborne");
		Check_Near(Airstrip_Bay_Target_Lift(true, true, false, 0.0f, false), 0.0f, 1.0e-4f, "Nod bay stows while jet airborne");
		Check_Near(Airstrip_Bay_Target_Lift(true, true, false, 0.0f, true), 1.0f, 1.0e-4f, "Nod bay rises for ground/approach");
		Check_Near(Airstrip_Bay_Target_Lift(true, false, true, 0.10f, false), 0.0f, 1.0e-4f, "Nod bay stays stowed before 19% build");
		Check_Near(Airstrip_Bay_Target_Lift(true, false, true, 0.25f, false), 1.0f, 1.0e-4f, "Nod bay deploys after 19% build");
		Check(Airstrip_Step_Lift(0.0f, 1.0f, 0.22f, true, false) > 0.09f && Airstrip_Step_Lift(0.0f, 1.0f, 0.22f, true, false) < 0.11f,
			"Nod elevator steps smoothly over 2.2s");
		float const gdi_b05 = Airstrip_Bay_Target_Lift(false, false, true, 0.05f, false);
		float const gdi_b50 = Airstrip_Bay_Target_Lift(false, false, true, 0.50f, false);
		float const gdi_b90 = Airstrip_Bay_Target_Lift(false, false, true, 0.90f, false);
		Check(gdi_b05 > 0.28f && gdi_b50 > gdi_b05, "GDI build lift emerges above 0.28 and rises monotonically");
		Check_Near(gdi_b90, 1.0f, 1.0e-4f, "GDI build lift reaches full height at 90%");
	}
	if (g_bldg_fails == 0) {
		std::printf("Building_Tests: PASS\n");
	}
	return g_bldg_fails;
}
