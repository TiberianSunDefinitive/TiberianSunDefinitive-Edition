/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure-logic unit tests for code/urbangeofence.h (3-tier deterministic geofencing,
// anti-cheese military base clustering, organic perimeter closing, decay hysteresis,
// monotonic MovePermit egress, Crossing-Clearance Supremacy, [UrbanGeofences] INI
// parse/format/serialize/CRC round-trip, and global <= 35% suppression floor).

#include "urbangeofence.h"

#include <cstdio>
#include <cstring>
#include <vector>

namespace {

using namespace UrbanGeofence;
using namespace UrbanDirectorMath;

int Failures = 0;

void Check(bool cond, char const * desc)
{
	std::printf("%-74s %s\n", desc, cond ? "ok" : "FAILED");
	if (!cond) {
		++Failures;
	}
}

// Lightweight deterministic in-memory stream matching SaveStreamClass::Serialize interface.
struct MockStream {
	bool Loading = false;
	std::vector<uint8_t> Bytes;
	size_t ReadPos = 0;

	bool Is_Loading(void) const { return Loading; }

	template<typename T>
	void Serialize(T & val)
	{
		if (Loading) {
			if (ReadPos + sizeof(T) <= Bytes.size()) {
				std::memcpy(&val, Bytes.data() + ReadPos, sizeof(T));
				ReadPos += sizeof(T);
			}
		} else {
			uint8_t const * p = reinterpret_cast<uint8_t const *>(&val);
			Bytes.insert(Bytes.end(), p, p + sizeof(T));
		}
	}

	template<typename T, size_t N>
	void Serialize(T (&arr)[N])
	{
		for (size_t i = 0; i < N; ++i) {
			Serialize(arr[i]);
		}
	}
};

BaseMemberFootprint Make_Member(int x0, int y0, int x1, int y1, int house, uint8_t weight, uint8_t radius, uint8_t flags = BMF_NONE)
{
	BaseMemberFootprint m{};
	m.MinX = static_cast<int16_t>(x0);
	m.MinY = static_cast<int16_t>(y0);
	m.MaxX = static_cast<int16_t>(x1);
	m.MaxY = static_cast<int16_t>(y1);
	m.HouseIndex = static_cast<int8_t>(house);
	m.Weight = weight;
	m.CoreRadius = radius;
	m.Flags = flags;
	return m;
}

void Test_Anti_Cheese_Qualification(void)
{
	uint8_t w = 0, r = 0, f = 0;

	// Tier 0: walls, laser fences, firestorm walls, silos, paving/rubble, neutral, deployed vehicles => W=0.
	BuildingQualTraits wall{}; wall.IsWall = true; wall.PowerOutput = 100;
	Classify_Building_Weight(wall, w, r, f);
	Check(w == 0u && r == 0u, "wall yields W=0 regardless of other traits");

	BuildingQualTraits silo{}; silo.IsSilo = true;
	Classify_Building_Weight(silo, w, r, f);
	Check(w == 0u && r == 0u, "cheap silo yields W=0");

	BuildingQualTraits neutral_cy{}; neutral_cy.IsNeutralOrPassive = true; neutral_cy.IsConstructionYard = true;
	Classify_Building_Weight(neutral_cy, w, r, f);
	Check(w == 0u && r == 0u, "neutral/passive building yields W=0");

	BuildingQualTraits rubble{}; rubble.IsPavingPlugOrRubble = true; rubble.IsWeaponsFactory = true;
	Classify_Building_Weight(rubble, w, r, f);
	Check(w == 0u && r == 0u, "rubble/paving/plug yields W=0");

	// Tier 1: lone turret or lone power plant => W=2 (< 6).
	BuildingQualTraits turret{}; turret.IsArmedDefense = true;
	Classify_Building_Weight(turret, w, r, f);
	Check(w == 2u && r == 1u && (f & BMF_ACTIVE_TURRET) != 0u, "armed defense yields W=2, R=1, ACTIVE_TURRET");

	BuildingQualTraits power{}; power.PowerOutput = 100;
	Classify_Building_Weight(power, w, r, f);
	Check(w == 2u && r == 1u && f == BMF_NONE, "power plant yields W=2, R=1");

	// Tier 2 & Tier 3.
	BuildingQualTraits ref{}; ref.IsRefinery = true;
	Classify_Building_Weight(ref, w, r, f);
	Check(w == 5u && r == 2u, "refinery yields W=5, R=2");

	BuildingQualTraits cy{}; cy.IsConstructionYard = true;
	Classify_Building_Weight(cy, w, r, f);
	Check(w == 8u && r == 2u && (f & BMF_CONYARD) != 0u, "construction yard yields W=8, R=2, BMF_CONYARD");

	// Engine test: 20 walls + 10 scattered lone power plants + 1 lone turret cannot create GF_BASE_CORE.
	Engine eng;
	eng.Resize(10, 10, 80, 80);
	for (int y = 10; y < 90; ++y) {
		for (int x = 10; x < 90; ++x) {
			eng.Set_Static_Cell(x, y, SGF_URBAN_KEEP_IN);
		}
	}
	eng.Recount_Urban_Tiles();

	std::vector<BaseMemberFootprint> spam;
	// 10 lone power plants spaced 12 cells apart (> link dist 7).
	for (int i = 0; i < 10; ++i) {
		int const x = 16 + (i % 5) * 14;
		int const y = 16 + (i / 5) * 20;
		spam.push_back(Make_Member(x, y, x + 1, y + 1, 0, 2, 1));
	}
	// 1 lone active turret.
	spam.push_back(Make_Member(50, 50, 50, 50, 0, 2, 1, BMF_ACTIVE_TURRET));

	eng.Rebuild_House_Bases(0, spam.data(), static_cast<int>(spam.size()));
	eng.Tick_Update(0x7FFF);

	Check(eng.Base_Cluster_Count() == 0u, "scattered lone power plants and turret form 0 base clusters");
	GeoQueryResult const q_power = eng.Query_Cell(16, 16);
	Check((q_power.LayerBits & (GF_BASE_CORE | GF_BASE_BUFFER)) == 0u, "lone power plant creates zero base core/buffer");
	GeoQueryResult const q_turret = eng.Query_Cell(50, 50);
	Check((q_turret.LayerBits & GF_BASE_CORE) == 0u && (q_turret.LayerBits & GF_SOFT_CIV_AVOID) != 0u,
		"lone active turret emits only soft avoid bubble, never GF_BASE_CORE");
}

void Test_Union_Find_And_Organic_L_Base(void)
{
	Engine eng;
	eng.Resize(0, 0, 80, 80);
	for (int y = 0; y < 80; ++y) {
		for (int x = 0; x < 80; ++x) {
			eng.Set_Static_Cell(x, y, SGF_URBAN_KEEP_IN);
		}
	}
	eng.Recount_Urban_Tiles();

	// L-shaped base in upper-left: vertical arm along x=10..12, y=10..26; horizontal arm along x=10..26, y=24..26.
	// Plus a second separate base far away at (58..60, 58..60).
	std::vector<BaseMemberFootprint> cands;
	cands.push_back(Make_Member(10, 10, 12, 12, 1, 8, 2, BMF_CONYARD));
	cands.push_back(Make_Member(10, 17, 12, 19, 1, 5, 2));
	cands.push_back(Make_Member(10, 24, 12, 26, 1, 5, 2));
	cands.push_back(Make_Member(17, 24, 19, 26, 1, 5, 2));
	cands.push_back(Make_Member(24, 24, 26, 26, 1, 5, 2));
	// Second disjoint expansion base (> 7 cells away).
	cands.push_back(Make_Member(58, 58, 60, 60, 1, 8, 2, BMF_CONYARD));

	eng.Rebuild_House_Bases(1, cands.data(), static_cast<int>(cands.size()));
	eng.Tick_Update(0x7FFF);

	Check(eng.Base_Cluster_Count() == 2u, "two separated bases form 2 distinct Union-Find clusters");
	// Check midpoint between the two separated bases is clean (unlike HouseClass::Recalc_Center).
	GeoQueryResult const q_mid = eng.Query_Cell(40, 40);
	Check((q_mid.LayerBits & (GF_BASE_CORE | GF_BASE_BUFFER)) == 0u, "downtown between separated bases stays unfenced");

	// Check L-shaped base core covers both arms, closes small interior gap at (11, 14),
	// and leaves outer concave bay at (22, 12) completely OPEN (zero AABB bleed!).
	GeoQueryResult const q_arm1 = eng.Query_Cell(11, 11);
	GeoQueryResult const q_arm2 = eng.Query_Cell(25, 25);
	GeoQueryResult const q_gap = eng.Query_Cell(11, 14);
	GeoQueryResult const q_concave = eng.Query_Cell(22, 12);
	Check((q_arm1.LayerBits & GF_BASE_CORE) != 0u && (q_arm2.LayerBits & GF_BASE_CORE) != 0u,
		"L-base arms are stamped with GF_BASE_CORE");
	Check((q_gap.LayerBits & GF_BASE_CORE) != 0u, "1-tile interior gap along arm is organically closed");
	Check((q_concave.LayerBits & (GF_BASE_CORE | GF_BASE_BUFFER)) == 0u,
		"L-base outer concave bay has zero AABB bleed");

	// Check buffer envelope <= 4 cells from footprint (Rule S2).
	GeoQueryResult const q_buf = eng.Query_Cell(60 + 3, 59);
	GeoQueryResult const q_far = eng.Query_Cell(60 + 6, 59);
	Check((q_buf.LayerBits & GF_BASE_BUFFER) != 0u && (q_buf.LayerBits & GF_BASE_CORE) == 0u,
		"3 cells outside ConYard is soft GF_BASE_BUFFER");
	Check((q_far.LayerBits & (GF_BASE_CORE | GF_BASE_BUFFER)) == 0u,
		"6 cells outside ConYard is completely clear (< Sight)");

	// StrictFog mode suppresses soft buffer.
	eng.Set_Sync_Mode(BaseFenceSyncMode::StrictFog);
	eng.Tick_Update(0x7FFF);
	GeoQueryResult const q_strict = eng.Query_Cell(60 + 3, 59);
	Check((q_strict.LayerBits & (GF_BASE_CORE | GF_BASE_BUFFER)) == 0u,
		"StrictFog mode suppresses GF_BASE_BUFFER outside tight core");
}

void Test_Decay_Hysteresis_And_Debounce(void)
{
	Engine eng;
	eng.Resize(0, 0, 48, 48);

	// MCV deploys single ConYard -> activates on next tick.
	BaseMemberFootprint cy = Make_Member(20, 20, 22, 22, 0, 8, 2, BMF_CONYARD);
	eng.Rebuild_House_Bases(0, &cy, 1, false);
	eng.Tick_Update(0x7FFF);
	Check((eng.Query_Cell(21, 21).LayerBits & GF_BASE_CORE) != 0u, "MCV deploy activates GF_BASE_CORE immediately");

	// Clean MCV pack-up decays over 180 ticks (not wiped on tick 1).
	eng.Rebuild_House_Bases(0, nullptr, 0, true);
	Check(eng.Base_Cluster_Count() == 1u && (eng.Get_Base_Cluster(0).Flags & BCF_DECAYING) != 0u
		&& eng.Get_Base_Cluster(0).DecayTicks == BASE_DECAY_PACKUP_TICKS,
		"clean MCV pack-up enters 180-tick decay hysteresis");
	for (int t = 0; t < 179; ++t) {
		eng.Tick_Update(MAX_DIRTY_SECTORS_PER_TICK);
	}
	Check((eng.Query_Cell(21, 21).LayerBits & GF_BASE_CORE) != 0u, "clean pack-up cluster persists through tick 179");
	eng.Tick_Update(MAX_DIRTY_SECTORS_PER_TICK);
	Check(eng.Base_Cluster_Count() == 0u && (eng.Query_Cell(21, 21).LayerBits & GF_BASE_CORE) == 0u,
		"clean pack-up cluster clears cleanly at tick 180");

	// Destroyed base decays over 450 ticks.
	eng.Rebuild_House_Bases(0, &cy, 1, false);
	eng.Tick_Update(0x7FFF);
	eng.Rebuild_House_Bases(0, nullptr, 0, false);
	Check(eng.Base_Cluster_Count() == 1u && eng.Get_Base_Cluster(0).DecayTicks == BASE_DECAY_DESTROY_TICKS,
		"destroyed base enters 450-tick decay hysteresis");
	for (int t = 0; t < 449; ++t) {
		eng.Tick_Update(MAX_DIRTY_SECTORS_PER_TICK);
	}
	Check((eng.Query_Cell(21, 21).LayerBits & GF_BASE_CORE) != 0u, "destroyed base cluster persists through tick 449");
	eng.Tick_Update(MAX_DIRTY_SECTORS_PER_TICK);
	Check(eng.Base_Cluster_Count() == 0u && (eng.Query_Cell(21, 21).LayerBits & GF_BASE_CORE) == 0u,
		"destroyed base cluster clears cleanly at tick 450");
}

void Test_Global_Suppression_Floor(void)
{
	Engine eng;
	eng.Resize(0, 0, 40, 40);
	// Mark 40x40 urban area (400 GeoTiles -> 35% cap = 140 tiles).
	for (int y = 0; y < 40; ++y) {
		for (int x = 0; x < 40; ++x) {
			eng.Set_Static_Cell(x, y, SGF_URBAN_KEEP_IN);
		}
	}
	eng.Recount_Urban_Tiles();

	// Place 16 separate qualified bases across the 40x40 city (trying to cover ~100% of urban area).
	int h = 0;
	for (int gy = 0; gy < 4; ++gy) {
		for (int gx = 0; gx < 4; ++gx) {
			int const bx = 2 + gx * 10;
			int const by = 2 + gy * 10;
			BaseMemberFootprint m = Make_Member(bx, by, bx + 4, by + 4, h, (h == 0 ? 8 : 6), 2, (h == 0 ? BMF_CONYARD : BMF_NONE));
			eng.Rebuild_House_Bases(h, &m, 1, false);
			++h;
		}
	}
	eng.Tick_Update(0x7FFF);

	int const max_allowed = (eng.Urban_Tile_Total() * MAX_SUPPRESSION_PERCENT) / 100;
	Check(eng.Suppressed_Urban_Tiles() <= max_allowed, "global <= 35% urban suppression floor caps base-spam takeover");
	Check((eng.Query_Cell(4, 4).LayerBits & GF_BASE_CORE) != 0u, "ConYard cluster retains priority under suppression cap");
}

void Test_Monotonic_Egress_And_Zero_Oscillation(void)
{
	Engine eng;
	eng.Resize(0, 0, 48, 48);

	// Stamp a big 10x10 military base in center [18..28, 18..28].
	BaseMemberFootprint members[2] = {
		Make_Member(18, 18, 23, 28, 0, 8, 2, BMF_CONYARD),
		Make_Member(23, 18, 28, 28, 0, 8, 2)
	};
	eng.Rebuild_House_Bases(0, members, 2, false);
	eng.Tick_Update(0x7FFF);

	// Outside cannot enter.
	GeoQueryResult const q_out = eng.Query_Cell(12, 23);
	Check((q_out.LayerBits & GF_BASE_CORE) == 0u && q_out.EgressDepth == 0u, "outside cell has EgressDepth 0");

	// Walk inward from center (23, 23) following EgressDir8 — must strictly exit with zero oscillation.
	int cx = 23, cy = 23;
	GeoQueryResult cur = eng.Query_Cell(cx, cy);
	Check((cur.LayerBits & GF_BASE_CORE) != 0u && cur.EgressDepth > 0u && cur.EgressDir8 < 8u,
		"interior base cell has positive EgressDepth and valid EgressDir8");

	bool monotonic = true;
	bool exited = false;
	int last_cx = -1, last_cy = -1;
	for (int step = 0; step < 30; ++step) {
		cur = eng.Query_Cell(cx, cy);
		if (cur.EgressDepth == 0u) {
			exited = true;
			break;
		}
		if (cur.EgressDir8 >= 8u) {
			monotonic = false;
			break;
		}
		int const nx = cx + DIR8_DX[cur.EgressDir8];
		int const ny = cy + DIR8_DY[cur.EgressDir8];
		MovePermit const fwd = eng.Evaluate_Move(cx, cy, nx, ny, AGENT_PED_CALM);
		MovePermit const rev = eng.Evaluate_Move(nx, ny, cx, cy, AGENT_PED_CALM);
		if (fwd != MovePermit::EgressOnly && fwd != MovePermit::Allow && fwd != MovePermit::SoftAvoid) {
			monotonic = false;
			break;
		}
		if (rev != MovePermit::Deny) {
			monotonic = false;
			break;
		}
		if (nx == last_cx && ny == last_cy) {
			monotonic = false;
			break;
		}
		last_cx = cx;
		last_cy = cy;
		cx = nx;
		cy = ny;
	}
	Check(exited && monotonic, "one-way MovePermit egress exits base strictly monotonically with zero oscillation");

	// Once exited (depth 0), attempting to step back into the last core cell is strictly Denied.
	Check(eng.Evaluate_Move(cx, cy, last_cx, last_cy, AGENT_PED_CALM) == MovePermit::Deny,
		"re-entry after reaching depth 0 is strictly Denied");
}

void Test_Crossing_Clearance_Supremacy(void)
{
	Engine eng;
	eng.Resize(0, 0, 32, 32);

	// Track at (15, 15) with active crossing lock; adjacent exit cell (15, 16) has police cordon + base buffer.
	eng.Set_Static_Cell(15, 15, SGF_RAIL_ROW | SGF_RAIL_XING_PORTAL);
	eng.Set_Crossing_Lock(0, 15, 15, 15, 15, true);
	eng.Add_Dynamic_Fence(GF_POLICE_CORDON | GF_BASE_BUFFER | GF_HARD_CIV_EXCLUDE, 15, 16, 0, 0, 100, AGENT_ALL_CIV, true);
	eng.Tick_Update(0x7FFF);

	// Stepping OFF the crossing at (15, 15) -> (15, 16) MUST be allowed at cost 0 even into cordon/heat!
	Check(eng.Evaluate_Move(15, 15, 15, 16, AGENT_CAR_AMBIENT) == MovePermit::Allow,
		"Crossing-Clearance Supremacy allows car stepping off active track");
	Check(eng.Road_Step_Cost(15, 15, 15, 16, AGENT_CAR_AMBIENT, 900u) == 0,
		"Crossing-Clearance Supremacy gives Road_Step_Cost == 0 off track despite heat/cordon");
	Check(eng.Ped_Node_Cost(15, 15, 15, 16, AGENT_PED_CALM, 900u) == 0,
		"Crossing-Clearance Supremacy gives Ped_Node_Cost == 0 off track despite heat/cordon");

	// Stepping ONTO the locked crossing from road (15, 14) -> (15, 15) MUST be denied!
	Check(eng.Evaluate_Move(15, 14, 15, 15, AGENT_CAR_AMBIENT) == MovePermit::Deny,
		"entering locked crossing from off-track is strictly Denied");
	Check(eng.Road_Step_Cost(15, 14, 15, 15, AGENT_CAR_AMBIENT, 0u) == COST_IMPASSABLE,
		"Road_Step_Cost onto locked crossing is COST_IMPASSABLE");
}

void Test_Authored_INI_Serialize_And_CRC(void)
{
	AuthoredFence f1{}, f2{}, f3{};
	Check(Parse_Authored_Fence("Rect,NoSpawn,Civ,10,12,24,28,DowntownPlaza", f1)
		&& f1.Shape == ASHAPE_RECT && f1.Kind == AKIND_NO_SPAWN && f1.AgentMask == AGENT_ALL_CIV
		&& f1.X0 == 10 && f1.Y0 == 12 && f1.X1 == 24 && f1.Y1 == 28 && std::strcmp(f1.Label, "DowntownPlaza") == 0,
		"Parse_Authored_Fence parses Rect with Label");
	Check(Parse_Authored_Fence("Circle,Exclude,Ped|Car,30,32,5,HazardZone", f2)
		&& f2.Shape == ASHAPE_CIRCLE && f2.Kind == AKIND_EXCLUDE
		&& f2.AgentMask == (AGENT_ALL_PED | AGENT_CAR_AMBIENT) && f2.X0 == 30 && f2.Y0 == 32 && f2.X1 == 5,
		"Parse_Authored_Fence parses Circle with composite AgentMask");
	Check(Parse_Authored_Fence("Waypoint,Cordon,All,14,6,CheckpointA", f3)
		&& f3.Shape == ASHAPE_WAYPOINT && f3.Kind == AKIND_CORDON && f3.AgentMask == AGENT_ALL
		&& f3.WaypointID == 14 && f3.X1 == 6,
		"Parse_Authored_Fence parses Waypoint fence");

	char fmt[128] = {};
	Check(Format_Authored_Fence(f1, fmt, sizeof(fmt)), "Format_Authored_Fence formats Rect");
	AuthoredFence f1_rt{};
	Check(Parse_Authored_Fence(fmt, f1_rt) && f1_rt.X0 == f1.X0 && f1_rt.Y1 == f1.Y1
		&& f1_rt.Kind == f1.Kind && std::strcmp(f1_rt.Label, f1.Label) == 0,
		"AuthoredFence Format -> Parse round-trips cleanly");

	// CRC excludes Label[24] while preserving all simulation geometry.
	Engine e1, e2;
	e1.Resize(0, 0, 48, 48);
	e2.Resize(0, 0, 48, 48);
	AuthoredFence f1_renamed = f1;
	std::strcpy(f1_renamed.Label, "CompletelyDifferent");
	e1.Add_Authored_Fence(f1);
	e1.Add_Authored_Fence(f2);
	e2.Add_Authored_Fence(f1_renamed);
	e2.Add_Authored_Fence(f2);
	e1.Tick_Update(0x7FFF);
	e2.Tick_Update(0x7FFF);
	Check(e1.Compute_CRC() == e2.Compute_CRC(), "AuthoredFence::Label is excluded from Compute_CRC");

	// Add a base & dynamic fence, serialize, load into a fresh Engine, verify exact CRC & cell parity.
	BaseMemberFootprint cy = Make_Member(6, 6, 8, 8, 0, 8, 2, BMF_CONYARD);
	e1.Rebuild_House_Bases(0, &cy, 1, false);
	uint16_t const df_id = e1.Add_Dynamic_Fence(GF_POLICE_CORDON, 40, 40, 3, 3, 90, AGENT_ALL_CIV, false);
	e1.Tick_Update(0x7FFF);
	Check(df_id != 0u && (e1.Query_Cell(40, 40).LayerBits & GF_POLICE_CORDON) != 0u,
		"dynamic police cordon stamps GF_POLICE_CORDON");

	MockStream stream;
	e1.Serialize_State(stream);
	uint32_t const crc_before = e1.Compute_CRC();

	Engine loaded;
	loaded.Resize(0, 0, 48, 48);
	stream.Loading = true;
	loaded.Serialize_State(stream);
	loaded.Rebuild_Derived_Grids();

	Check(loaded.Compute_CRC() == crc_before, "Serialize_State save/load round-trips identical Compute_CRC");
	Check(loaded.Query_Cell(7, 7).LayerBits == e1.Query_Cell(7, 7).LayerBits
		&& loaded.Query_Cell(15, 15).LayerBits == e1.Query_Cell(15, 15).LayerBits
		&& loaded.Query_Cell(30, 32).LayerBits == e1.Query_Cell(30, 32).LayerBits
		&& loaded.Query_Cell(40, 40).LayerBits == e1.Query_Cell(40, 40).LayerBits,
		"rebuilt derived grids after Post_Load match pre-save LayerBits identically");
}

void Test_Incremental_Tiberium_Dirty_Ring(void)
{
	Engine eng;
	eng.Resize(0, 0, 32, 32);
	bool tib_map[32][32] = {};
	tib_map[16][16] = true;
	eng.Queue_Tiberium_Dirty(16, 16);
	eng.Drain_Tiberium_Dirty([&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < 32 && cy < 32 && tib_map[cy][cx]; }, 3);
	eng.Tick_Update(0x7FFF);
	Check((eng.Query_Cell(16, 16).LayerBits & GF_TIBERIUM_CONTAM) != 0u
		&& (eng.Query_Cell(18, 16).LayerBits & GF_TIBERIUM_CONTAM) != 0u
		&& (eng.Query_Cell(24, 16).LayerBits & GF_TIBERIUM_CONTAM) == 0u,
		"incremental TibDirtyRing stamps 3-cell GF_TIBERIUM_CONTAM contamination");

	// Harvested clear -> clears incrementally.
	tib_map[16][16] = false;
	eng.Queue_Tiberium_Dirty(16, 16);
	eng.Drain_Tiberium_Dirty([&](int cx, int cy) { return cx >= 0 && cy >= 0 && cx < 32 && cy < 32 && tib_map[cy][cx]; }, 3);
	eng.Tick_Update(0x7FFF);
	Check((eng.Query_Cell(16, 16).LayerBits & GF_TIBERIUM_CONTAM) == 0u,
		"harvested Tiberium clears GF_TIBERIUM_CONTAM incrementally");
}

void Test_Authored_RailHold_And_AgentMask(void)
{
	Engine eng;
	eng.Resize(0, 0, 48, 48);

	// Ground rail along y=12 (x=4..40) with crossing portal at (20, 12).
	for (int x = 4; x <= 40; ++x) {
		eng.Set_Static_Cell(x, 12, SGF_RAIL_ROW);
	}
	eng.Set_Static_Cell(20, 12, SGF_RAIL_ROW | SGF_RAIL_XING_PORTAL);

	AuthoredFence hold{}, excl_car{}, excl_ped{}, nospawn{};
	Check(Parse_Authored_Fence("Rect,RailHold,Train,10,12,14,12,SignalHold", hold),
		"Parse_Authored_Fence parses RailHold for Train");
	Check(Parse_Authored_Fence("Rect,Exclude,Car,26,26,32,32,PedMall", excl_car),
		"Parse_Authored_Fence parses Car-only Exclude");
	Check(Parse_Authored_Fence("Rect,Exclude,Ped,26,14,32,18,HighwayRamp", excl_ped),
		"Parse_Authored_Fence parses Ped-only Exclude");
	Check(Parse_Authored_Fence("Rect,NoSpawn,Civ,19,11,21,15,StationArea", nospawn),
		"Parse_Authored_Fence parses NoSpawn overlapping rail crossing");

	eng.Add_Authored_Fence(hold);
	eng.Add_Authored_Fence(excl_car);
	eng.Add_Authored_Fence(excl_ped);
	eng.Add_Authored_Fence(nospawn);

	eng.Set_Crossing_Lock(0, 20, 12, 20, 12, true);
	eng.Add_Dynamic_Fence(GF_HARD_CIV_EXCLUDE, 38, 38, 2, 2, 100, AGENT_CAR_AMBIENT, true);
	eng.Add_Dynamic_Fence(GF_POLICE_CORDON, 8, 36, 2, 2, 100, AGENT_CAR_AMBIENT, false);
	eng.Tick_Update(0x7FFF);

	// RailHold sets SGF_HAS_AUTHORED + GF_CROSSING_LOCK, holds trains, does not block cars.
	GeoQueryResult const q_hold = eng.Query_Cell(12, 12);
	Check((q_hold.StaticBits & SGF_HAS_AUTHORED) != 0u && (q_hold.LayerBits & GF_CROSSING_LOCK) != 0u,
		"authored RailHold stamps SGF_HAS_AUTHORED and GF_CROSSING_LOCK");
	Check(eng.Evaluate_Move(9, 12, 10, 12, AGENT_TRAIN) == MovePermit::Deny,
		"authored RailHold blocks AGENT_TRAIN entry");
	Check(eng.Evaluate_Move(9, 12, 10, 12, AGENT_CAR_AMBIENT) == MovePermit::Allow,
		"Train-only RailHold does not block AGENT_CAR_AMBIENT");

	// Non-RailHold authored fence over rail crossing must NOT falsely stamp SGF_HAS_AUTHORED on rail cells.
	GeoQueryResult const q_xing_rail = eng.Query_Cell(20, 12);
	GeoQueryResult const q_xing_side = eng.Query_Cell(20, 14);
	Check((q_xing_rail.StaticBits & SGF_HAS_AUTHORED) == 0u && (q_xing_side.StaticBits & SGF_HAS_AUTHORED) != 0u,
		"non-RailHold fence stamps SGF_HAS_AUTHORED off-rail without deadlocking rail crossings");

	// Authored AgentMask enforcement (Car vs Ped).
	Check(eng.Evaluate_Move(25, 28, 26, 28, AGENT_CAR_AMBIENT) == MovePermit::Deny
		&& eng.Evaluate_Move(25, 28, 26, 28, AGENT_PED_CALM) == MovePermit::Allow,
		"authored Exclude,Car denies cars while allowing pedestrians");
	Check(eng.Evaluate_Move(25, 16, 26, 16, AGENT_PED_CALM) == MovePermit::Deny
		&& eng.Evaluate_Move(25, 16, 26, 16, AGENT_CAR_AMBIENT) == MovePermit::Allow,
		"authored Exclude,Ped denies pedestrians while allowing cars");

	// DynamicFence AgentMask enforcement (hard exclude & soft cordon).
	Check(eng.Evaluate_Move(35, 38, 36, 38, AGENT_CAR_AMBIENT) == MovePermit::Deny
		&& eng.Evaluate_Move(35, 38, 36, 38, AGENT_PED_CALM) == MovePermit::Allow,
		"dynamic GF_HARD_CIV_EXCLUDE enforces AgentMask per agent class");
	Check(eng.Evaluate_Move(5, 36, 8, 36, AGENT_CAR_AMBIENT) == MovePermit::SoftAvoid
		&& eng.Road_Step_Cost(5, 36, 8, 36, AGENT_CAR_AMBIENT, 0u) >= 16
		&& eng.Evaluate_Move(5, 36, 8, 36, AGENT_PED_CALM) == MovePermit::Allow
		&& eng.Ped_Node_Cost(5, 36, 8, 36, AGENT_PED_CALM, 0u) == 0,
		"dynamic GF_POLICE_CORDON enforces AgentMask in Evaluate_Move and costs");
}

void Test_Multi_Track_Crossing_Clearance_And_Parity(void)
{
	Engine eng;
	eng.Resize(0, 0, 40, 40);

	// 3-track E-W railway along y=14..16 (x=4..35) with N-S crossing at x=15 (open exits y=13 and y=17).
	for (int y = 14; y <= 16; ++y) {
		for (int x = 4; x <= 35; ++x) {
			eng.Set_Static_Cell(x, y, SGF_RAIL_ROW);
		}
		eng.Set_Static_Cell(15, y, SGF_RAIL_ROW | SGF_RAIL_XING_PORTAL);
	}
	eng.Set_Crossing_Lock(0, 15, 14, 15, 16, true);

	// Single-track crossing on even Y (24, 26) sharing 2x2 GeoTile (12, 13) with off-rail road (24, 27).
	eng.Set_Static_Cell(24, 26, SGF_RAIL_ROW | SGF_RAIL_XING_PORTAL);
	eng.Set_Crossing_Lock(1, 24, 26, 24, 26, true);
	eng.Tick_Update(0x7FFF);

	// 3-track Southbound: Track 0 -> Track 1 -> Track 2 -> open exit (15, 17).
	Check(eng.Evaluate_Move(15, 14, 15, 15, AGENT_CAR_AMBIENT) == MovePermit::EgressOnly
		&& eng.Road_Step_Cost(15, 14, 15, 15, AGENT_CAR_AMBIENT, 800u) == 0
		&& eng.Evaluate_Move(15, 15, 15, 16, AGENT_CAR_AMBIENT) == MovePermit::EgressOnly
		&& eng.Road_Step_Cost(15, 15, 15, 16, AGENT_CAR_AMBIENT, 800u) == 0
		&& eng.Evaluate_Move(15, 16, 15, 17, AGENT_CAR_AMBIENT) == MovePermit::Allow
		&& eng.Road_Step_Cost(15, 16, 15, 17, AGENT_CAR_AMBIENT, 800u) == 0,
		"3-track crossing allows southbound Track 0 -> 1 -> 2 -> exit at cost 0");

	// 3-track Northbound: Track 2 -> Track 1 -> Track 0 -> open exit (15, 13).
	Check(eng.Evaluate_Move(15, 16, 15, 15, AGENT_PED_CALM) == MovePermit::EgressOnly
		&& eng.Evaluate_Move(15, 15, 15, 14, AGENT_PED_CALM) == MovePermit::EgressOnly
		&& eng.Evaluate_Move(15, 14, 15, 13, AGENT_PED_CALM) == MovePermit::Allow,
		"3-track crossing allows northbound Track 2 -> 1 -> 0 -> exit");

	// Walking along tracks or entering locked crossing from off-rail remains strictly Denied.
	Check(eng.Evaluate_Move(15, 15, 16, 15, AGENT_CAR_AMBIENT) == MovePermit::Deny
		&& eng.Evaluate_Move(15, 13, 15, 14, AGENT_CAR_AMBIENT) == MovePermit::Deny
		&& eng.Evaluate_Move(15, 17, 15, 16, AGENT_CAR_AMBIENT) == MovePermit::Deny,
		"stepping along tracks or entering locked multi-track crossing is Denied");

	// Even/odd 2x2 tile parity: (24, 26) -> (24, 27) exits cleanly; (24, 27) -> (24, 26) is Denied.
	Check(eng.Evaluate_Move(24, 26, 24, 27, AGENT_CAR_AMBIENT) == MovePermit::Allow
		&& eng.Road_Step_Cost(24, 26, 24, 27, AGENT_CAR_AMBIENT, 500u) == 0
		&& eng.Evaluate_Move(24, 27, 24, 26, AGENT_CAR_AMBIENT) == MovePermit::Deny,
		"same-2x2-tile crossing parity allows exit and denies re-entry");

	// Active GF_CROSSING_LOCK survives Serialize_State round-trip with identical Compute_CRC.
	MockStream stream;
	eng.Serialize_State(stream);
	uint32_t const crc_before = eng.Compute_CRC();

	Engine loaded;
	loaded.Resize(0, 0, 40, 40);
	loaded.Set_Static_Cell(15, 14, SGF_RAIL_ROW | SGF_RAIL_XING_PORTAL);
	loaded.Set_Static_Cell(15, 15, SGF_RAIL_ROW | SGF_RAIL_XING_PORTAL);
	loaded.Set_Static_Cell(15, 16, SGF_RAIL_ROW | SGF_RAIL_XING_PORTAL);
	loaded.Set_Static_Cell(24, 26, SGF_RAIL_ROW | SGF_RAIL_XING_PORTAL);
	stream.Loading = true;
	loaded.Serialize_State(stream);
	loaded.Rebuild_Derived_Grids();
	Check(loaded.Compute_CRC() == crc_before
		&& (loaded.Query_Cell(15, 15).LayerBits & GF_CROSSING_LOCK) != 0u
		&& (loaded.Query_Cell(24, 26).LayerBits & GF_CROSSING_LOCK) != 0u,
		"active GF_CROSSING_LOCK persists across Serialize_State with identical CRC");
}

void Test_Cardinal_Corner_Egress_And_Depth15_Plateau(void)
{
	// 1. Verify EVERY cell inside a chamfered base exits cleanly via 4-neighbor cardinal steps only.
	Engine eng;
	eng.Resize(0, 0, 48, 48);
	BaseMemberFootprint members[3] = {
		Make_Member(14, 14, 18, 22, 0, 8, 2, BMF_CONYARD),
		Make_Member(18, 20, 26, 24, 0, 5, 2),
		Make_Member(24, 14, 28, 20, 0, 5, 2)
	};
	eng.Rebuild_House_Bases(0, members, 3, false);
	eng.Tick_Update(0x7FFF);

	constexpr int DX4[4] = { 0, 1, 0, -1 };
	constexpr int DY4[4] = { -1, 0, 1, 0 };
	bool all_cardinal_exit = true;
	int tested_cells = 0;

	for (int sy = 10; sy <= 30 && all_cardinal_exit; ++sy) {
		for (int sx = 10; sx <= 32 && all_cardinal_exit; ++sx) {
			if ((eng.Query_Cell(sx, sy).LayerBits & GF_BASE_CORE) == 0u) continue;
			++tested_cells;
			int cx = sx, cy = sy;
			bool exited = false;
			for (int step = 0; step < 30; ++step) {
				GeoQueryResult const cur = eng.Query_Cell(cx, cy);
				if ((cur.LayerBits & GF_BASE_CORE) == 0u) {
					exited = true;
					break;
				}
				int best_nx = -1, best_ny = -1;
				int best_score = 999;
				for (int d = 0; d < 4; ++d) {
					int const nx = cx + DX4[d];
					int const ny = cy + DY4[d];
					MovePermit const p = eng.Evaluate_Move(cx, cy, nx, ny, AGENT_CAR_AMBIENT);
					if (p == MovePermit::Deny) continue;
					GeoQueryResult const nq = eng.Query_Cell(nx, ny);
					int const score = (p == MovePermit::Allow || p == MovePermit::SoftAvoid) ? -1 : static_cast<int>(nq.EgressDepth);
					if (score < best_score) {
						best_score = score;
						best_nx = nx;
						best_ny = ny;
					}
				}
				if (best_nx < 0) break;
				cx = best_nx;
				cy = best_ny;
			}
			if (!exited) all_cardinal_exit = false;
		}
	}
	Check(tested_cells > 40 && all_cardinal_exit,
		"all chamfered base interior cells exit via 4-neighbor cardinal road steps");

	// 2. Depth-15 clamp plateau (>30-tile wide hard-excluded zone): both 4-neighbor and 8-neighbor exit monotonically.
	Engine big;
	big.Resize(0, 0, 88, 88);
	AuthoredFence huge{};
	Parse_Authored_Fence("Rect,Exclude,All,6,6,80,80,HugeZone", huge);
	big.Add_Authored_Fence(huge);
	big.Tick_Update(0x7FFF);

	GeoQueryResult const center = big.Query_Cell(44, 44);
	Check(center.EgressDepth == 15u && center.EgressDir8 < 8u,
		"deep interior of >30-tile Exclude saturates EgressDepth=15 with valid EgressDir8");

	int cx = 44, cy = 44;
	bool plateau_ok = true;
	bool plateau_exited = false;
	for (int step = 0; step < 60; ++step) {
		GeoQueryResult const cur = big.Query_Cell(cx, cy);
		if (cur.EgressDepth == 0u) {
			plateau_exited = true;
			break;
		}
		int nx = -1, ny = -1;
		for (int d = 0; d < 4; ++d) {
			int const tx = cx + DX4[d];
			int const ty = cy + DY4[d];
			MovePermit const fwd = big.Evaluate_Move(cx, cy, tx, ty, AGENT_CAR_AMBIENT);
			if (fwd != MovePermit::Deny) {
				if (big.Evaluate_Move(tx, ty, cx, cy, AGENT_CAR_AMBIENT) != MovePermit::Deny) {
					plateau_ok = false;
				}
				nx = tx;
				ny = ty;
				break;
			}
		}
		if (nx < 0 || !plateau_ok) {
			plateau_ok = false;
			break;
		}
		cx = nx;
		cy = ny;
	}
	Check(plateau_exited && plateau_ok,
		"depth-15 plateau tie-break exits huge Exclude monotonically with zero oscillation");
}

void Test_MCV_Decay_Sorting_And_StrictFog_Area(void)
{
	Engine eng;
	eng.Resize(0, 0, 40, 40);
	for (int y = 0; y < 40; ++y) {
		for (int x = 0; x < 40; ++x) {
			eng.Set_Static_Cell(x, y, SGF_URBAN_KEEP_IN);
		}
	}
	eng.Recount_Urban_Tiles();

	// 1. House 0 deploys and packs up a large ConYard cluster -> enters BCF_DECAYING.
	BaseMemberFootprint h0_members[2] = {
		Make_Member(4, 4, 10, 10, 0, 8, 2, BMF_CONYARD),
		Make_Member(11, 4, 16, 10, 0, 8, 2)
	};
	eng.Rebuild_House_Bases(0, h0_members, 2, false);
	eng.Tick_Update(0x7FFF);
	eng.Rebuild_House_Bases(0, nullptr, 0, true);

	// Rival active non-ConYard bases (W=6 each, ~63 tiles each => 126 <= 140 cap; adding decaying h0 ~40 tiles => 166 > 140).
	BaseMemberFootprint r1 = Make_Member(20, 4, 34, 14, 1, 6, 2);
	BaseMemberFootprint r2 = Make_Member(4, 22, 18, 32, 2, 6, 2);
	eng.Rebuild_House_Bases(1, &r1, 1, false);
	eng.Rebuild_House_Bases(2, &r2, 1, false);
	eng.Tick_Update(0x7FFF);

	bool active_unsp = true;
	bool decay_sup = false;
	for (uint16_t i = 0u; i < eng.Base_Cluster_Count(); ++i) {
		BaseCluster const & c = eng.Get_Base_Cluster(i);
		if ((c.Flags & BCF_ACTIVE) != 0u && (c.Flags & BCF_SUPPRESSED) != 0u) active_unsp = false;
		if ((c.Flags & BCF_DECAYING) != 0u && (c.Flags & BCF_SUPPRESSED) != 0u) decay_sup = true;
	}
	Check(active_unsp && decay_sup,
		"BCF_ACTIVE non-ConYard bases strictly beat BCF_DECAYING ghosts under 35% cap");

	// 2. DebounceTicks defers Is_House_Dirty during rapid toggles & caps concurrent decaying ghosts.
	Engine bounce;
	bounce.Resize(0, 0, 80, 80);
	BaseMemberFootprint p0 = Make_Member(8, 8, 10, 10, 0, 8, 2, BMF_CONYARD);
	bounce.Rebuild_House_Bases(0, &p0, 1, false);
	bounce.Mark_House_Dirty(0, true);
	Check(!bounce.Is_House_Dirty(0) && bounce.House_Debounce_Ticks(0) == BASE_DEBOUNCE_TICKS,
		"DebounceTicks defers rapid Mark_House_Dirty re-clustering");
	for (int t = 0; t < BASE_DEBOUNCE_TICKS; ++t) {
		bounce.Tick_Update(MAX_DIRTY_SECTORS_PER_TICK);
	}
	Check(bounce.Is_House_Dirty(0), "deferred house dirty becomes ready once DebounceTicks expires");

	// Rapid MCV bounce across 5 spaced locations cannot accumulate > 1 clean-packup ghost while debouncing.
	for (int k = 0; k < 5; ++k) {
		BaseMemberFootprint m = Make_Member(10 + k * 14, 40, 12 + k * 14, 42, 1, 8, 2, BMF_CONYARD);
		bounce.Rebuild_House_Bases(1, &m, 1, false);
		bounce.Tick_Update(MAX_DIRTY_SECTORS_PER_TICK);
		bounce.Rebuild_House_Bases(1, nullptr, 0, true);
	}
	int h1_decay = 0;
	for (uint16_t i = 0u; i < bounce.Base_Cluster_Count(); ++i) {
		BaseCluster const & c = bounce.Get_Base_Cluster(i);
		if (c.HouseIndex == 1 && (c.Flags & BCF_DECAYING) != 0u) ++h1_decay;
	}
	Check(h1_decay <= 1, "rapid MCV bounce while debouncing caps clean-packup ghosts to <= 1");

	// 3. StrictFog area estimate shrinks suppressed urban tile count strictly below Tight mode.
	Engine sf;
	sf.Resize(0, 0, 40, 40);
	for (int y = 0; y < 40; ++y) {
		for (int x = 0; x < 40; ++x) {
			sf.Set_Static_Cell(x, y, SGF_URBAN_KEEP_IN);
		}
	}
	sf.Recount_Urban_Tiles();
	BaseMemberFootprint base = Make_Member(16, 16, 20, 20, 0, 8, 2, BMF_CONYARD);
	sf.Rebuild_House_Bases(0, &base, 1, false);
	int const tight_tiles = sf.Suppressed_Urban_Tiles();
	sf.Set_Sync_Mode(BaseFenceSyncMode::StrictFog);
	int const strict_tiles = sf.Suppressed_Urban_Tiles();
	Check(strict_tiles > 0 && strict_tiles < tight_tiles,
		"StrictFog Estimate_Cluster_Urban_Tiles uses R<=1 and counts strictly fewer tiles");
}

} // namespace

int main(void)
{
	Test_Anti_Cheese_Qualification();
	Test_Union_Find_And_Organic_L_Base();
	Test_Decay_Hysteresis_And_Debounce();
	Test_Global_Suppression_Floor();
	Test_Monotonic_Egress_And_Zero_Oscillation();
	Test_Crossing_Clearance_Supremacy();
	Test_Authored_INI_Serialize_And_CRC();
	Test_Incremental_Tiberium_Dirty_Ring();
	Test_Authored_RailHold_And_AgentMask();
	Test_Multi_Track_Crossing_Clearance_And_Parity();
	Test_Cardinal_Corner_Egress_And_Depth15_Plateau();
	Test_MCV_Decay_Sorting_And_StrictFog_Area();
	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return Failures == 0 ? 0 : 1;
}
