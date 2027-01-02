// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"
#include "mapobjects.h"

#include "_map.h"
#include "_rtti.h"
#include "_rules.h"
#include "_tactica.h"
#include "aircraft.h"
#include "airctype.h"
#include "blight.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "conquer.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "gpucrowds.h"
#include "gputerrain.h"
#include "groundrail.h"
#include "house.h"
#include "houstype.h"
#include "index.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "light.h"
#include "liveplay.h"
#include "map.h"
#include "maprules.h"
#include "mapsession.h"
#include "mission.h"
#include "object.h"
#include "railtraffic.h"
#include "ramp.hh"
#include "rmgtech.h"
#include "roadsignals.h"
#include "roadtraffic.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "shroudsync.h"
#include "simcrowd.h"
#include "smudtype.h"
#include "tactical.h"
#include "tag.h"
#include "tagtype.h"
#include "target.h"
#include "techno.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "tracker.h"
#include "tube.h"
#include "unit.h"
#include "unittype.h"
#include "urbandirector.h"
#include "veteran.h"
#include "waypoint.hh"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace MapObjects {
namespace {

struct RefKey {
	Section Kind = Section::NONE;
	std::string Key;

	bool operator==(RefKey const &) const = default;
};

struct RefKeyHash {
	std::size_t operator()(RefKey const & r) const noexcept
	{
		std::size_t const h1 = static_cast<std::size_t>(r.Kind) * 1099511628211ull;
		return h1 ^ std::hash<std::string>{}(r.Key);
	}
};

struct LiveEntry {
	ObjectRef Ref;
	ObjectClass * Ptr = nullptr;
	int ObjectID = -1;
	RTTIType Rtti = RTTI_NONE;
	std::string RawValue;

	Unit LastUnit;
	Infantry LastInfantry;
	Aircraft LastAircraft;
	Structure LastStructure;
	Terrain LastTerrain;
};

struct SmudgeCell {
	SmudgeType Type = SMUDGE_NONE;
	unsigned char Data = 0;

	bool operator==(SmudgeCell const &) const = default;
};

struct SyncState {
	bool Bound = false;
	std::unordered_map<RefKey, LiveEntry, RefKeyHash> ByRef;
	std::unordered_map<int, RefKey> ByObjID;
	std::vector<Smudge> LastSmudges;
	std::array<std::optional<Place>, START_COUNT> LastStarts;
};

SyncState S;

struct QuietVoiceGuard {
	bool Prev = false;
	QuietVoiceGuard() : Prev(Debug_Quiet) { Debug_Quiet = true; }
	~QuietVoiceGuard() { Debug_Quiet = Prev; }
};

struct DirtyRect {
	bool Any = false;
	int MinX = INT_MAX;
	int MinY = INT_MAX;
	int MaxX = INT_MIN;
	int MaxY = INT_MIN;

	void Add(int x, int y) noexcept
	{
		Any = true;
		MinX = std::min(MinX, x);
		MinY = std::min(MinY, y);
		MaxX = std::max(MaxX, x);
		MaxY = std::max(MaxY, y);
	}

	void Add_Cell(Cell const & c) noexcept
	{
		if (Map.Is_Valid(c)) {
			Add(static_cast<int>(c.X), static_cast<int>(c.Y));
		}
	}
};

std::uint64_t Pack_Cell(int x, int y) noexcept
{
	return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32)
		| static_cast<std::uint32_t>(y);
}

bool Can_Sync_Now() noexcept
{
	return LivePlay::Active()
		&& LivePlay::Editing()
		&& static_cast<int>(Frame) == 0
		&& TacticalMap != nullptr
		&& Scen != nullptr;
}

ObjectClass * Resolve_Live(LiveEntry const & e)
{
	if (e.Ptr == nullptr || e.ObjectID < 0 || !TargetTracker.Is_Present(e.ObjectID)) {
		return nullptr;
	}
	AbstractClass * const abs = TargetTracker[e.ObjectID];
	if (abs == nullptr || abs != static_cast<AbstractClass *>(e.Ptr)) {
		return nullptr;
	}
	ObjectClass * const obj = static_cast<ObjectClass *>(e.Ptr);
	if (!obj->IsActive || obj->IsInLimbo || obj->RTTI != e.Rtti) {
		return nullptr;
	}
	return obj;
}

void Attach_Binding(LiveEntry & entry, ObjectClass * obj)
{
	if (entry.ObjectID >= 0) {
		auto const it = S.ByObjID.find(entry.ObjectID);
		if (it != S.ByObjID.end() && it->second.Kind == entry.Ref.Kind && it->second.Key == entry.Ref.Key) {
			S.ByObjID.erase(it);
		}
	}
	if (obj != nullptr && obj->IsActive && !obj->IsInLimbo) {
		entry.Ptr = obj;
		entry.ObjectID = obj->Fetch_ID();
		entry.Rtti = obj->RTTI;
		S.ByObjID[entry.ObjectID] = RefKey{entry.Ref.Kind, entry.Ref.Key};
	} else {
		entry.Ptr = nullptr;
		entry.ObjectID = -1;
		entry.Rtti = RTTI_NONE;
	}
}

void Erase_Binding(RefKey const & key)
{
	auto const it = S.ByRef.find(key);
	if (it == S.ByRef.end()) {
		return;
	}
	if (it->second.ObjectID >= 0) {
		auto const id_it = S.ByObjID.find(it->second.ObjectID);
		if (id_it != S.ByObjID.end() && id_it->second == key) {
			S.ByObjID.erase(id_it);
		}
	}
	S.ByRef.erase(it);
}

HouseClass * Resolve_House(std::string const & name)
{
	if (name.empty()) {
		return nullptr;
	}
	return House_From_Name(name.c_str());
}

UnitTypeClass const * Resolve_Unit_Type(std::string const & name, HouseClass const * house)
{
	if (name.empty()) {
		return nullptr;
	}
	UnitType const id = UnitTypeClass::From_Name(name.c_str());
	if (id == UNIT_NONE || id < UNIT_FIRST || id >= UnitTypes.Count()) {
		return nullptr;
	}
	UnitTypeClass const * utype = UnitTypes[id];
	if (utype != nullptr && Rule != nullptr && house != nullptr) {
		utype = static_cast<UnitTypeClass const *>(Rule->Base_Unit_Substitute(utype, house->ActLike));
	}
	return utype;
}

bool Is_Train_Unit_Entry(Unit const & u)
{
	HouseClass const * const house = Resolve_House(u.House);
	UnitTypeClass const * const utype = Resolve_Unit_Type(u.Type, house);
	return utype != nullptr && utype->IsTrain;
}

InfantryTypeClass const * Resolve_Infantry_Type(std::string const & name)
{
	if (name.empty()) {
		return nullptr;
	}
	InfantryType const id = InfantryTypeClass::From_Name(name.c_str());
	if (id == INFANTRY_NONE || id < INFANTRY_FIRST || id >= InfantryTypes.Count()) {
		return nullptr;
	}
	return InfantryTypes[id];
}

AircraftTypeClass const * Resolve_Aircraft_Type(std::string const & name)
{
	if (name.empty()) {
		return nullptr;
	}
	AircraftType const id = AircraftTypeClass::From_Name(name.c_str());
	if (id == AIRCRAFT_NONE || id < AIRCRAFT_FIRST || id >= AircraftTypes.Count()) {
		return nullptr;
	}
	return AircraftTypes[id];
}

BuildingTypeClass const * Resolve_Building_Type(std::string const & name)
{
	if (name.empty()) {
		return nullptr;
	}
	StructType const id = BuildingTypeClass::Scenario_Placed_Type(BuildingTypeClass::From_Name(name.c_str()));
	if (id == STRUCT_NONE || id < STRUCT_FIRST || id >= BuildingTypes.Count()) {
		return nullptr;
	}
	return BuildingTypes[id];
}

TerrainTypeClass const * Resolve_Terrain_Type(std::string const & name)
{
	if (name.empty()) {
		return nullptr;
	}
	TerrainType const id = TerrainTypeClass::From_Name(name.c_str());
	if (id == TERRAIN_NONE || id < TERRAIN_FIRST || id >= TerrainTypes.Count()) {
		return nullptr;
	}
	return TerrainTypes[id];
}

int Expected_Unit_Strength(int max_strength, int ini_health) noexcept
{
	int s = static_cast<int>(static_cast<double>(max_strength) * static_cast<double>(ini_health) / 256.0);
	if (s > max_strength - 3) {
		s = max_strength;
	}
	if (s < 1) {
		s = 1;
	}
	return s;
}

int Expected_Building_Strength(int max_strength, int ini_health) noexcept
{
	int const clamped = std::min(ini_health, 256);
	int s = static_cast<int>(static_cast<double>(max_strength) * (static_cast<double>(clamped) / 256.0));
	if (s > max_strength - 3) {
		s = max_strength;
	}
	return s;
}

int Expected_Rank_Int(int ini_rank) noexcept
{
	VeterancyClass v;
	v.From_Integer(ini_rank);
	return v.To_Integer();
}

bool Is_None_Name(std::string const & name) noexcept
{
	return name.empty() || _stricmp(name.c_str(), "None") == 0 || _stricmp(name.c_str(), "<none>") == 0;
}

bool Apply_Tag(ObjectClass * obj, std::string const & tag_name)
{
	if (obj == nullptr) {
		return false;
	}
	if (Is_None_Name(tag_name)) {
		obj->Attach_Tag(nullptr);
		return false;
	}
	TagTypeClass * const tp = TagTypeClass::From_Name(tag_name.c_str());
	if (tp == nullptr) {
		obj->Attach_Tag(nullptr);
		return true; // Tag exists in map text but is not loaded in this battle yet.
	}
	TagClass * const tt = Find_Or_Make(tp);
	obj->Attach_Tag(tt);
	return false;
}

void Apply_Mission(FootClass * foot, std::string const & mission_name)
{
	if (foot == nullptr) {
		return;
	}
	MissionType const m = MissionClass::Mission_From_Name(mission_name.c_str());
	if (m != MISSION_NONE) {
		foot->Assign_Mission(m);
		if (foot->RTTI != RTTI_UNIT || foot->Ready_To_Commence()) {
			foot->Commence();
		}
	} else {
		foot->Enter_Idle_Mode();
	}
}

void Mark_House_Dirty(std::vector<HouseClass *> & dirty, HouseClass * house)
{
	if (house == nullptr) {
		return;
	}
	if (std::find(dirty.begin(), dirty.end(), house) == dirty.end()) {
		dirty.push_back(house);
	}
}

void Collect_Footprint(Cell const & origin, Cell const * occupy_list, std::vector<Cell> & out, DirtyRect & dirty)
{
	if (occupy_list == nullptr) {
		if (Map.Is_Valid(origin) && Map.In_Radar(origin)) {
			out.push_back(origin);
			dirty.Add_Cell(origin);
		}
		return;
	}
	for (Cell const * list = occupy_list; *list != REFRESH_EOL; ++list) {
		Cell const c = origin + *list;
		if (Map.Is_Valid(c) && Map.In_Radar(c)) {
			out.push_back(c);
			dirty.Add_Cell(c);
		}
	}
}

void Update_Cell_Zones_Safe(Cell const & c, bool constructive)
{
	if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
		return;
	}
	// Discard any 0-length stub TubeClass Recalc_Attributes might add so sim Tubes[] stays untouched.
	int const tubes_before = Tubes.Count();
	Map[c].Recalc_Attributes();
	for (int i = Tubes.Count() - 1; i >= tubes_before; --i) {
		delete Tubes[i];
	}
	if (constructive) {
		Map.Update_Cell_Zone_Constructively(c);
	} else {
		Map.Update_Cell_Zone(c);
	}
	Map.Update_Cell_Subzones(c);
	Map.Radar_Background(c);
	Map[c].Register_For_Redraw();
}

void Update_Footprint_Zones(Cell const & origin, Cell const * occupy_list, bool constructive, DirtyRect & dirty)
{
	std::vector<Cell> cells;
	Collect_Footprint(origin, occupy_list, cells, dirty);
	for (Cell const & c : cells) {
		Update_Cell_Zones_Safe(c, constructive);
	}
}

void Delete_Live_Object(ObjectClass * obj, std::vector<Cell> & vacated_cells, std::vector<HouseClass *> & dirty_houses,
	DirtyRect & dirty, LiveSyncReport & report)
{
	if (obj == nullptr || !obj->IsActive) {
		return;
	}
	if (obj->RTTI == RTTI_BUILDING) {
		BuildingClass * const b = static_cast<BuildingClass *>(obj);
		Collect_Footprint(b->PositionCell, b->Occupy_List(), vacated_cells, dirty);
		Mark_House_Dirty(dirty_houses, b->House);
		b->Stun();
		if (b->Class != nullptr && b->Class->IsLaserFencePost) {
			b->Update_Laser_Fence_Connections(false);
		}
		if (b->BuildingLight != nullptr) {
			b->BuildingLight->Delete_Me();
			b->BuildingLight = nullptr;
		}
		if (b->LightSource != nullptr) {
			b->LightSource->Disable(false);
			delete b->LightSource;
			b->LightSource = nullptr;
		}
		b->Delete_Me();
		return;
	}
	if (obj->RTTI == RTTI_TERRAIN) {
		TerrainClass * const t = static_cast<TerrainClass *>(obj);
		if (t->Class != nullptr && (t->Class->IsTiberiumSpawn || t->Class->IsVeinhole)) {
			report.NeedsReload = true;
		}
		Collect_Footprint(t->Get_Cell(), t->Occupy_List(), vacated_cells, dirty);
		t->Unselect();
		t->Detach_All();
		t->Delete_Me();
		return;
	}
	if (TechnoClass * const tech = Dynamic_Cast<TechnoClass *>(obj)) {
		Cell const c = tech->Get_Cell();
		if (Map.Is_Valid(c) && Map.In_Radar(c)) {
			Map[c].Register_For_Redraw();
			dirty.Add_Cell(c);
		}
		if (obj->RTTI == RTTI_UNIT) {
			UnitClass * const u = static_cast<UnitClass *>(obj);
			u->FollowingMe = nullptr;
			u->IsFollowing = false;
		}
		tech->Stun();
		tech->Delete_Me();
		return;
	}
	obj->Unselect();
	obj->Detach_All();
	obj->Delete_Me();
}

UnitClass * Spawn_Unit(Unit const & item, DirtyRect & dirty, LiveSyncReport & report)
{
	HouseClass * const house = Resolve_House(item.House);
	UnitTypeClass const * const utype = Resolve_Unit_Type(item.Type, house);
	Cell const cell(item.At.X, item.At.Y);
	if (house == nullptr || utype == nullptr || !Map.Is_Valid(cell)) {
		return nullptr;
	}

	UnitClass * const unit = new UnitClass(utype, house);
	if (unit == nullptr) {
		return nullptr;
	}

	Coord coord = cell;
	Dir256 const dir = static_cast<Dir256>(item.Facing & 0xFF);
	if (Apply_Tag(unit, item.Tag)) {
		report.NeedsReload = true;
	}
	unit->Veterancy.From_Integer(item.Rank);
	unit->Group = item.Group;
	unit->IsOnBridge = item.OnBridge;
	if (unit->IsOnBridge) {
		coord.Z = Map.Get_Height_GL(coord) + Map[cell].Bridge_Height_Leptons(coord);
	}
	unit->IsTeamRecruitable = item.Recruitable;
	unit->IsAutocreateRecruitable = item.Autocreate;

	++ScenarioInit;
	bool const ok = unit->Unlimbo(coord, dir);
	--ScenarioInit;

	if (!ok || !unit->IsActive) {
		if (unit->IsActive) {
			delete unit;
		}
		return nullptr;
	}

	unit->Strength = Expected_Unit_Strength(unit->Class->MaxStrength, item.Health);
	Apply_Mission(unit, item.Mission);
	if (PlayerPtr != nullptr && !unit->IsDiscoveredByPlayer) {
		unit->Revealed(PlayerPtr);
	}
	unit->Update_Radar_Position(true);
	if (Map.In_Radar(cell)) {
		Map[cell].Register_For_Redraw();
	}
	dirty.Add_Cell(cell);
	return unit;
}

InfantryClass * Spawn_Infantry(Infantry const & item, DirtyRect & dirty, LiveSyncReport & report)
{
	HouseClass * const house = Resolve_House(item.House);
	InfantryTypeClass const * const itype = Resolve_Infantry_Type(item.Type);
	Cell const cell(item.At.X, item.At.Y);
	if (house == nullptr || itype == nullptr || !Map.Is_Valid(cell)) {
		return nullptr;
	}

	InfantryClass * const inf = new InfantryClass(itype, house);
	if (inf == nullptr) {
		return nullptr;
	}

	Coord coord = Coord_Whole(cell.As_Coord()) + StoppingCoordAbs[MapRules::Sub_Cell(item.Spot)];
	Dir256 const dir = static_cast<Dir256>(item.Facing & 0xFF);
	if (Apply_Tag(inf, item.Tag)) {
		report.NeedsReload = true;
	}
	inf->Veterancy.From_Integer(item.Rank);
	inf->Group = item.Group;
	inf->IsOnBridge = item.OnBridge;
	coord.Z = Map.Get_Height_GL(coord) + (inf->IsOnBridge ? BRIDGE_LEPTON_HEIGHT : 0);
	inf->IsTeamRecruitable = item.Recruitable;
	inf->IsAutocreateRecruitable = item.Autocreate;

	++ScenarioInit;
	bool const ok = inf->Unlimbo(coord, dir);
	--ScenarioInit;

	if (!ok || !inf->IsActive) {
		if (inf->IsActive) {
			delete inf;
		}
		return nullptr;
	}

	inf->Strength = Expected_Unit_Strength(inf->Class->MaxStrength, item.Health);
	Apply_Mission(inf, item.Mission);
	if (PlayerPtr != nullptr && !inf->IsDiscoveredByPlayer) {
		inf->Revealed(PlayerPtr);
	}
	inf->Update_Radar_Position(true);
	if (Map.In_Radar(cell)) {
		Map[cell].Register_For_Redraw();
	}
	dirty.Add_Cell(cell);
	return inf;
}

AircraftClass * Spawn_Aircraft(Aircraft const & item, DirtyRect & dirty, LiveSyncReport & report)
{
	HouseClass * const house = Resolve_House(item.House);
	AircraftTypeClass const * const atype = Resolve_Aircraft_Type(item.Type);
	Cell const cell(item.At.X, item.At.Y);
	if (house == nullptr || atype == nullptr || !Map.Is_Valid(cell)) {
		return nullptr;
	}

	AircraftClass * const air = new AircraftClass(atype, house);
	if (air == nullptr) {
		return nullptr;
	}

	Coord const coord = cell;
	Dir256 const dir = static_cast<Dir256>(item.Facing & 0xFF);
	if (Apply_Tag(air, item.Tag)) {
		report.NeedsReload = true;
	}
	air->Veterancy.From_Integer(item.Rank);
	air->Group = item.Group;
	air->IsTeamRecruitable = item.Recruitable;
	air->IsAutocreateRecruitable = item.Autocreate;

	++ScenarioInit;
	bool const ok = air->Unlimbo(coord, dir);
	--ScenarioInit;

	if (!ok || !air->IsActive) {
		if (air->IsActive) {
			delete air;
		}
		return nullptr;
	}

	air->Strength = Expected_Unit_Strength(air->Class->MaxStrength, item.Health);
	Apply_Mission(air, item.Mission);
	if (PlayerPtr != nullptr && !air->IsDiscoveredByPlayer) {
		air->Revealed(PlayerPtr);
	}
	air->Update_Radar_Position(true);
	if (Map.In_Radar(cell)) {
		Map[cell].Register_For_Redraw();
	}
	dirty.Add_Cell(cell);
	return air;
}

BuildingClass * Spawn_Structure(Structure const & item, std::vector<HouseClass *> & dirty_houses,
	DirtyRect & dirty, LiveSyncReport & report)
{
	HouseClass * const house = Resolve_House(item.House);
	BuildingTypeClass const * const btype = Resolve_Building_Type(item.Type);
	Cell const cell(item.At.X, item.At.Y);
	if (house == nullptr || btype == nullptr || !Map.Is_Valid(cell)) {
		return nullptr;
	}
	if (btype->IsWall || btype->ToTile != nullptr || !btype->PowersUpBuilding.empty()) {
		return nullptr;
	}

	Dir256 const facing = static_cast<Dir256>(item.Facing & 0xFF);
	int const upg_count = std::clamp(item.UpgradeCount, 0, MAX_UPGRADES);

	++ScenarioInit;
	BuildingClass * const b = new BuildingClass(btype, house);
	bool placed = false;
	if (b != nullptr) {
		if (Apply_Tag(b, item.Tag)) {
			report.NeedsReload = true;
		}
		b->IsAllowedToSell = item.Sellable;
		b->IsToRebuild = item.Rebuild;
		b->IsToRepair = item.AIRepairs;
		b->IsNominal = item.Nominal;
		b->Strength = Expected_Building_Strength(b->Class->MaxStrength, item.Health);

		bool const passive_owner = house->Class != nullptr
			&& (house->Class->House == HOUSE_NEUTRAL || house->Class->Side == SIDE_CIVILIAN);
		int const initial_bails = RMGTech::Initial_Tech_Silo_Bails(
			b->Class->IsTechBuilding, passive_owner, b->Class->Capacity);
		if (initial_bails > 0) {
			int const tib_type = RMGTech::Initial_Tech_Silo_Tiberium(b->Class->InitialTiberium, Tiberiums.Count());
			b->Storage.Increase_Amount(initial_bails, tib_type);
		}

		placed = b->Unlimbo(Coord(cell), facing);
		if (placed && b->IsActive && !b->IsInLimbo) {
			if (PlayerPtr != nullptr && !b->IsDiscoveredByPlayer) {
				b->Revealed(PlayerPtr);
			}
			if (b->BuildingLight != nullptr) {
				int const beh = std::clamp(item.Spotlight, 0, LIGHT_BEHAVIOR_COUNT - 1);
				b->BuildingLight->Set_Behavior_Type(static_cast<LightBehaviorType>(beh));
			}
			if (item.Powered) {
				if (!b->IsOn && b->StunDuration == 0) {
					b->Turn_On();
				}
			} else {
				b->Turn_Off();
			}
			b->IsALemon = false;

			for (int i = 0; i < upg_count; ++i) {
				StructType const uid = BuildingTypeClass::From_Name(item.Upgrades[static_cast<std::size_t>(i)].c_str());
				if (uid != STRUCT_NONE && uid >= STRUCT_FIRST && uid < BuildingTypes.Count() && BuildingTypes[uid] != nullptr) {
					BuildingClass * const u = new BuildingClass(BuildingTypes[uid], house);
					if (u != nullptr && !u->Unlimbo(Coord(cell), facing)) {
						delete u;
					}
				}
			}
			if (b->Is_Turret_Equipped() || b->Class->IsHasChargeAnim) {
				b->Set_Turret_Frame();
			}
		} else {
			placed = false;
			if (b->IsActive) {
				delete b;
			}
		}
	}
	--ScenarioInit;

	if (!placed || b == nullptr || !b->IsActive || b->IsInLimbo) {
		return nullptr;
	}

	Update_Footprint_Zones(cell, b->Occupy_List(), true, dirty);
	if (b->Class->IsLaserFencePost) {
		b->Init_Laser_Fence(false);
	}
	Mark_House_Dirty(dirty_houses, house);
	b->Update_Radar_Position(true);
	GpuTerrain_Note_Ground_Change(cell.Y, cell.Y + std::max(0, b->Class->Height() - 1));
	return b;
}

TerrainClass * Spawn_Terrain(Terrain const & item, DirtyRect & dirty, LiveSyncReport & report)
{
	TerrainTypeClass const * const ttype = Resolve_Terrain_Type(item.Type);
	Cell const cell(item.At.X, item.At.Y);
	if (ttype == nullptr || !Map.Is_Valid(cell) || !Map.In_Radar(cell)) {
		return nullptr;
	}
	if (ttype->IsTiberiumSpawn || ttype->IsVeinhole) {
		report.NeedsReload = true;
	}

	++ScenarioInit;
	TerrainClass * const t = new TerrainClass(ttype, cell);
	--ScenarioInit;

	if (t == nullptr || !t->IsActive || t->IsInLimbo) {
		return nullptr;
	}

	Update_Footprint_Zones(cell, t->Occupy_List(), true, dirty);
	return t;
}

bool Upgrades_Match_Spec(Structure const & a, Structure const & b)
{
	int const ca = std::clamp(a.UpgradeCount, 0, MAX_UPGRADES);
	int const cb = std::clamp(b.UpgradeCount, 0, MAX_UPGRADES);
	if (ca != cb) {
		return false;
	}
	for (int i = 0; i < ca; ++i) {
		StructType const ua = BuildingTypeClass::From_Name(a.Upgrades[static_cast<std::size_t>(i)].c_str());
		StructType const ub = BuildingTypeClass::From_Name(b.Upgrades[static_cast<std::size_t>(i)].c_str());
		if (ua != ub) {
			return false;
		}
	}
	return true;
}

void Mutate_Foot_Bridge_In_Place(FootClass * foot, bool on_bridge, bool is_infantry)
{
	if (foot == nullptr || foot->IsOnBridge == on_bridge) {
		return;
	}
	Cell const cell = foot->Get_Cell();
	foot->Mark(MARK_UP);
	foot->IsOnBridge = on_bridge;
	Coord pos = foot->PositionCoord;
	int z = Map.Get_Height_GL(pos);
	if (on_bridge && Map.Is_Valid(cell)) {
		z += is_infantry ? BRIDGE_LEPTON_HEIGHT : Map[cell].Bridge_Height_Leptons(pos);
	}
	pos.Z = z;
	foot->PositionCoord = pos;
	foot->Mark(MARK_DOWN_FORCED);
	if (!is_infantry && foot->Locomotion != nullptr && Map.Is_Valid(cell)) {
		foot->Locomotion->Force_New_Slope(on_bridge ? RAMP_NONE : Map[cell].Ramp);
	}
}

void Mutate_Unit_In_Place(UnitClass * unit, Unit const & prev, Unit const & next, DirtyRect & dirty, LiveSyncReport & report)
{
	if (prev.OnBridge != next.OnBridge) {
		Mutate_Foot_Bridge_In_Place(unit, next.OnBridge, false);
	}
	if ((prev.Facing & 0xFF) != (next.Facing & 0xFF)) {
		DirType const d(static_cast<Dir256>(next.Facing & 0xFF));
		unit->PrimaryFacing.Set(d);
		unit->SecondaryFacing.Set(d);
	}
	if (prev.Health != next.Health) {
		unit->Strength = Expected_Unit_Strength(unit->Class->MaxStrength, next.Health);
	}
	if (prev.Rank != next.Rank) {
		unit->Veterancy.From_Integer(next.Rank);
	}
	if (prev.Group != next.Group) {
		unit->Group = next.Group;
	}
	if (prev.Mission != next.Mission) {
		Apply_Mission(unit, next.Mission);
	}
	if (prev.Tag != next.Tag && Apply_Tag(unit, next.Tag)) {
		report.NeedsReload = true;
	}
	unit->IsTeamRecruitable = next.Recruitable;
	unit->IsAutocreateRecruitable = next.Autocreate;
	unit->Mark(MARK_CHANGE);
	unit->Update_Radar_Position(true);
	Cell const c = unit->Get_Cell();
	if (Map.Is_Valid(c) && Map.In_Radar(c)) {
		Map[c].Register_For_Redraw();
		dirty.Add_Cell(c);
	}
}

void Mutate_Infantry_In_Place(InfantryClass * inf, Infantry const & prev, Infantry const & next, DirtyRect & dirty, LiveSyncReport & report)
{
	if (prev.OnBridge != next.OnBridge) {
		Mutate_Foot_Bridge_In_Place(inf, next.OnBridge, true);
	}
	if ((prev.Facing & 0xFF) != (next.Facing & 0xFF)) {
		inf->PrimaryFacing.Set(DirType(static_cast<Dir256>(next.Facing & 0xFF)));
	}
	if (prev.Health != next.Health) {
		inf->Strength = Expected_Unit_Strength(inf->Class->MaxStrength, next.Health);
	}
	if (prev.Rank != next.Rank) {
		inf->Veterancy.From_Integer(next.Rank);
	}
	if (prev.Group != next.Group) {
		inf->Group = next.Group;
	}
	if (prev.Mission != next.Mission) {
		Apply_Mission(inf, next.Mission);
	}
	if (prev.Tag != next.Tag && Apply_Tag(inf, next.Tag)) {
		report.NeedsReload = true;
	}
	inf->IsTeamRecruitable = next.Recruitable;
	inf->IsAutocreateRecruitable = next.Autocreate;
	inf->Mark(MARK_CHANGE);
	inf->Update_Radar_Position(true);
	Cell const c = inf->Get_Cell();
	if (Map.Is_Valid(c) && Map.In_Radar(c)) {
		Map[c].Register_For_Redraw();
		dirty.Add_Cell(c);
	}
}

void Mutate_Aircraft_In_Place(AircraftClass * air, Aircraft const & prev, Aircraft const & next, DirtyRect & dirty, LiveSyncReport & report)
{
	if ((prev.Facing & 0xFF) != (next.Facing & 0xFF)) {
		DirType const d(static_cast<Dir256>(next.Facing & 0xFF));
		air->PrimaryFacing.Set(d);
		air->SecondaryFacing.Set(d);
	}
	if (prev.Health != next.Health) {
		air->Strength = Expected_Unit_Strength(air->Class->MaxStrength, next.Health);
	}
	if (prev.Rank != next.Rank) {
		air->Veterancy.From_Integer(next.Rank);
	}
	if (prev.Group != next.Group) {
		air->Group = next.Group;
	}
	if (prev.Mission != next.Mission) {
		Apply_Mission(air, next.Mission);
	}
	if (prev.Tag != next.Tag && Apply_Tag(air, next.Tag)) {
		report.NeedsReload = true;
	}
	air->IsTeamRecruitable = next.Recruitable;
	air->IsAutocreateRecruitable = next.Autocreate;
	air->Mark(MARK_CHANGE);
	air->Update_Radar_Position(true);
	Cell const c = air->Get_Cell();
	if (Map.Is_Valid(c) && Map.In_Radar(c)) {
		Map[c].Register_For_Redraw();
		dirty.Add_Cell(c);
	}
}

void Mutate_Structure_In_Place(BuildingClass * b, Structure const & prev, Structure const & next,
	std::vector<HouseClass *> & dirty_houses, DirtyRect & dirty, LiveSyncReport & report)
{
	if ((prev.Facing & 0xFF) != (next.Facing & 0xFF)) {
		b->PrimaryFacing.Set(DirType(static_cast<Dir256>(next.Facing & 0xFF)));
		if (b->Is_Turret_Equipped() || b->Class->IsHasChargeAnim) {
			b->Set_Turret_Frame();
		}
		if (b->BuildingLight != nullptr) {
			b->BuildingLight->Init_Rotation_Arc(b);
			int const beh = std::clamp(next.Spotlight, 0, LIGHT_BEHAVIOR_COUNT - 1);
			b->BuildingLight->Set_Behavior_Type(static_cast<LightBehaviorType>(beh));
		}
	}
	if (prev.Health != next.Health) {
		b->Strength = Expected_Building_Strength(b->Class->MaxStrength, next.Health);
		b->Set_Anim_Damage_State(b->HealthRatio <= Rule->ConditionYellow);
		Mark_House_Dirty(dirty_houses, b->House);
	}
	if (prev.Tag != next.Tag && Apply_Tag(b, next.Tag)) {
		report.NeedsReload = true;
	}
	b->IsAllowedToSell = next.Sellable;
	b->IsToRebuild = next.Rebuild;
	b->IsToRepair = next.AIRepairs;
	b->IsNominal = next.Nominal;
	if (prev.Powered != next.Powered) {
		if (next.Powered) {
			if (!b->IsOn && b->StunDuration == 0) {
				b->Turn_On();
			}
		} else {
			b->Turn_Off();
		}
		Mark_House_Dirty(dirty_houses, b->House);
	}
	if (prev.Spotlight != next.Spotlight && b->BuildingLight != nullptr) {
		int const beh = std::clamp(next.Spotlight, 0, LIGHT_BEHAVIOR_COUNT - 1);
		b->BuildingLight->Set_Behavior_Type(static_cast<LightBehaviorType>(beh));
	}
	b->Mark(MARK_CHANGE);
	b->Update_Radar_Position(true);
	Cell const c = b->PositionCell;
	if (Map.Is_Valid(c) && Map.In_Radar(c)) {
		Map[c].Register_For_Redraw();
		dirty.Add_Cell(c);
	}
}

void Relink_Unit_Followers(std::vector<Unit> const & units)
{
	std::vector<UnitClass *> ordered(units.size(), nullptr);
	for (std::size_t i = 0; i < units.size(); ++i) {
		auto const it = S.ByRef.find(RefKey{Section::UNITS, units[i].Key});
		if (it == S.ByRef.end()) {
			continue;
		}
		ObjectClass * const obj = Resolve_Live(it->second);
		if (obj != nullptr && obj->RTTI == RTTI_UNIT) {
			UnitClass * const u = static_cast<UnitClass *>(obj);
			u->FollowingMe = nullptr;
			u->IsFollowing = false;
			ordered[i] = u;
		}
	}

	int const count = static_cast<int>(ordered.size());
	for (int i = 0; i < count; ++i) {
		UnitClass * const u = ordered[static_cast<std::size_t>(i)];
		int const fid = units[static_cast<std::size_t>(i)].Follows;
		if (u == nullptr || fid < 0 || fid >= count) {
			continue;
		}
		UnitClass * const target = ordered[static_cast<std::size_t>(fid)];
		if (target == nullptr) {
			continue;
		}
		if (MapRules::Chain_Reaches(target, u, count, [](UnitClass const * car) { return car->FollowingMe; })) {
			continue;
		}
		u->FollowingMe = target;
		target->IsFollowing = true;
	}
}

void Stamp_Smudges(std::vector<Smudge> const & smudges, std::unordered_map<std::uint64_t, SmudgeCell> & out)
{
	for (Smudge const & sm : smudges) {
		if (sm.Data != 0) {
			continue;
		}
		SmudgeType const sid = SmudgeTypeClass::From_Name(sm.Type.c_str());
		if (sid == SMUDGE_NONE || sid < SMUDGE_FIRST || sid >= SmudgeTypes.Count() || SmudgeTypes[sid] == nullptr) {
			continue;
		}
		SmudgeTypeClass const * const stype = SmudgeTypes[sid];
		int const sw = std::max(1, stype->Width);
		int const sh = std::max(1, stype->Height);
		for (int h = 0; h < sh; ++h) {
			for (int w = 0; w < sw; ++w) {
				Cell const c(sm.At.X + w, sm.At.Y + h);
				if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
					continue;
				}
				out[Pack_Cell(c.X, c.Y)] = SmudgeCell{sid, static_cast<unsigned char>(w + h * sw)};
			}
		}
	}
}

int Sync_Smudges(MapText::Document const & doc, DirtyRect & dirty)
{
	std::vector<Smudge> next = Read_Smudges(doc);
	if (next == S.LastSmudges) {
		return 0;
	}

	std::unordered_map<std::uint64_t, SmudgeCell> prev_cells;
	std::unordered_map<std::uint64_t, SmudgeCell> next_cells;
	Stamp_Smudges(S.LastSmudges, prev_cells);
	Stamp_Smudges(next, next_cells);

	int changed = 0;
	for (auto const & [packed, old_sc] : prev_cells) {
		if (next_cells.find(packed) != next_cells.end()) {
			continue;
		}
		int const x = static_cast<int>(static_cast<std::int32_t>(packed >> 32));
		int const y = static_cast<int>(static_cast<std::int32_t>(packed & 0xFFFFFFFFu));
		Cell const c(x, y);
		if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
			continue;
		}
		CellClass & cc = Map[c];
		if (cc.Smudge != SMUDGE_NONE || cc.SmudgeData != 0) {
			cc.Smudge = SMUDGE_NONE;
			cc.SmudgeData = 0;
			cc.Register_For_Redraw();
			dirty.Add(x, y);
			++changed;
		}
	}

	for (auto const & [packed, want] : next_cells) {
		int const x = static_cast<int>(static_cast<std::int32_t>(packed >> 32));
		int const y = static_cast<int>(static_cast<std::int32_t>(packed & 0xFFFFFFFFu));
		Cell const c(x, y);
		if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
			continue;
		}
		CellClass & cc = Map[c];
		if (cc.Smudge != want.Type || cc.SmudgeData != want.Data) {
			cc.Smudge = want.Type;
			cc.SmudgeData = want.Data;
			cc.Register_For_Redraw();
			dirty.Add(x, y);
			++changed;
		}
	}

	S.LastSmudges = std::move(next);
	return changed;
}

bool Cell_Has_Any_Waypoint(Cell const & c)
{
	for (int w = 0; w < WAYPT_COUNT; ++w) {
		if (Scen->Is_Valid_Waypoint(w) && Scen->Get_Waypoint_Cell(w) == c) {
			return true;
		}
	}
	return false;
}

bool Sync_Starts(MapText::Document const & doc, DirtyRect & dirty, LiveSyncReport & report)
{
	std::array<std::optional<Place>, START_COUNT> next{};
	for (StartPos const & sp : Read_Starts(doc)) {
		if (sp.Index >= 0 && sp.Index < START_COUNT) {
			next[static_cast<std::size_t>(sp.Index)] = sp.At;
		}
	}

	bool any = false;
	for (int i = 0; i < START_COUNT; ++i) {
		auto const idx = static_cast<std::size_t>(i);
		if (next[idx] == S.LastStarts[idx]) {
			continue;
		}
		any = true;
		Cell const old_cell = Scen->Is_Valid_Waypoint(i) ? Scen->Get_Waypoint_Cell(i) : CELL_NONE;
		Cell new_cell = CELL_NONE;
		if (next[idx].has_value()) {
			Cell const cand(next[idx]->X, next[idx]->Y);
			if (Map.Is_Valid(cand) && Map.In_Radar(cand)) {
				new_cell = cand;
			}
		}
		Scen->Set_Waypoint(i, new_cell);
		if (old_cell != CELL_NONE && Map.Is_Valid(old_cell) && Map.In_Radar(old_cell)) {
			Map[old_cell].IsWaypoint = Cell_Has_Any_Waypoint(old_cell) ? 1 : 0;
			Map[old_cell].Register_For_Redraw();
			dirty.Add_Cell(old_cell);
		}
		if (new_cell != CELL_NONE) {
			Map[new_cell].IsWaypoint = 1;
			Map[new_cell].Register_For_Redraw();
			dirty.Add_Cell(new_cell);
		}
		if (Session.Type == GAME_SKIRMISH) {
			report.NeedsReload = true;
		}
	}

	S.LastStarts = next;
	return any;
}

void Expected_Structure_Upgrades(BuildingTypeClass const * btype, Structure const & item,
	int & out_level, std::array<BuildingTypeClass const *, MAX_UPGRADES> & out_upgs)
{
	out_level = 0;
	out_upgs = {nullptr, nullptr, nullptr};
	if (btype == nullptr) {
		return;
	}
	int const count = std::clamp(item.UpgradeCount, 0, MAX_UPGRADES);
	for (int i = 0; i < count; ++i) {
		StructType const uid = BuildingTypeClass::From_Name(item.Upgrades[static_cast<std::size_t>(i)].c_str());
		if (uid == STRUCT_NONE || uid < STRUCT_FIRST || uid >= BuildingTypes.Count()) {
			continue;
		}
		BuildingTypeClass const * const utype = BuildingTypes[uid];
		if (utype == nullptr || utype->PowersUpBuilding.empty()) {
			continue;
		}
		if (_stricmp(utype->PowersUpBuilding, btype->IniName) != 0) {
			continue;
		}
		bool ok = false;
		if (utype->PowersUpToLevel != -1) {
			if (utype->PowersUpToLevel <= 0 || utype->PowersUpToLevel > MAX_UPGRADES) {
				continue;
			}
		} else if (out_level < btype->Upgrades) {
			ok = true;
		}
		if (!ok && out_level != 0) {
			continue;
		}
		if (btype != Rule->WallTower && out_level >= btype->Upgrades) {
			continue;
		}
		int levels = (utype->PowersUpToLevel == -1) ? 1 : utype->PowersUpToLevel;
		while (levels > 0 && out_level < MAX_UPGRADES) {
			if (btype != Rule->WallTower && out_level >= btype->Upgrades) {
				break;
			}
			++out_level;
			--levels;
		}
		if (out_level > 0 && out_level <= MAX_UPGRADES) {
			out_upgs[static_cast<std::size_t>(out_level - 1)] = utype;
		}
	}
}

std::string Format_Diff(char const * fmt, ...)
{
	char buf[256];
	va_list args;
	va_start(args, fmt);
	std::vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	return std::string(buf);
}

} // namespace

void Clear_Live_Bindings()
{
	S.Bound = false;
	S.ByRef.clear();
	S.ByObjID.clear();
	S.LastSmudges.clear();
	S.LastStarts = {};
}

void Bind_Live(MapText::Document const & doc)
{
	Clear_Live_Bindings();
	if (!Can_Sync_Now()) {
		return;
	}
	S.Bound = true;
	S.LastSmudges = Read_Smudges(doc);
	for (StartPos const & sp : Read_Starts(doc)) {
		if (sp.Index >= 0 && sp.Index < START_COUNT) {
			S.LastStarts[static_cast<std::size_t>(sp.Index)] = sp.At;
		}
	}

	std::unordered_set<int> used_ids;

	// [Units]
	for (Unit const & u : Read_Units(doc)) {
		LiveEntry entry;
		entry.Ref = ObjectRef{Section::UNITS, u.Key};
		entry.RawValue = doc.Get("Units", u.Key).value_or("");
		entry.LastUnit = u;

		HouseClass * const house = Resolve_House(u.House);
		UnitTypeClass const * const utype = Resolve_Unit_Type(u.Type, house);
		Cell const cell(u.At.X, u.At.Y);
		UnitClass * best = nullptr;
		int best_score = -1;
		if (house != nullptr && utype != nullptr && Map.Is_Valid(cell)) {
			int const exp_str = Expected_Unit_Strength(utype->MaxStrength, u.Health);
			int const exp_rank = Expected_Rank_Int(u.Rank);
			for (int i = 0; i < ::Units.Count(); ++i) {
				UnitClass * const cand = ::Units[i];
				if (cand == nullptr || !cand->IsActive || cand->IsInLimbo) {
					continue;
				}
				if (used_ids.count(cand->Fetch_ID()) != 0) {
					continue;
				}
				if (cand->House != house || cand->Class != utype || cand->PositionCell != cell) {
					continue;
				}
				int score = 0;
				if (static_cast<int>(cand->PrimaryFacing.Current().As_Dir256()) == (u.Facing & 0xFF)) score += 4;
				if (cand->Strength == exp_str) score += 2;
				if (cand->Veterancy.To_Integer() == exp_rank) score += 1;
				if (cand->IsOnBridge == u.OnBridge) score += 2;
				if (score > best_score) {
					best_score = score;
					best = cand;
					if (score == 9) {
						break;
					}
				}
			}
		}
		if (best != nullptr) {
			used_ids.insert(best->Fetch_ID());
			Attach_Binding(entry, best);
		}
		S.ByRef[RefKey{Section::UNITS, u.Key}] = std::move(entry);
	}

	// [Infantry]
	for (Infantry const & inf : Read_Infantry(doc)) {
		LiveEntry entry;
		entry.Ref = ObjectRef{Section::INFANTRY, inf.Key};
		entry.RawValue = doc.Get("Infantry", inf.Key).value_or("");
		entry.LastInfantry = inf;

		HouseClass * const house = Resolve_House(inf.House);
		InfantryTypeClass const * const itype = Resolve_Infantry_Type(inf.Type);
		Cell const cell(inf.At.X, inf.At.Y);
		InfantryClass * best = nullptr;
		int best_score = -1;
		if (house != nullptr && itype != nullptr && Map.Is_Valid(cell)) {
			int const exp_spot = MapRules::Sub_Cell(inf.Spot);
			int const exp_str = Expected_Unit_Strength(itype->MaxStrength, inf.Health);
			int const exp_rank = Expected_Rank_Int(inf.Rank);
			for (int i = 0; i < ::Infantry.Count(); ++i) {
				InfantryClass * const cand = ::Infantry[i];
				if (cand == nullptr || !cand->IsActive || cand->IsInLimbo) {
					continue;
				}
				if (used_ids.count(cand->Fetch_ID()) != 0) {
					continue;
				}
				if (cand->House != house || cand->Class != itype || cand->PositionCell != cell) {
					continue;
				}
				int score = 0;
				if (CellClass::Spot_Index(cand->PositionCoord) == exp_spot) score += 8;
				if (static_cast<int>(cand->PrimaryFacing.Current().As_Dir256()) == (inf.Facing & 0xFF)) score += 4;
				if (cand->Strength == exp_str) score += 2;
				if (cand->Veterancy.To_Integer() == exp_rank) score += 1;
				if (cand->IsOnBridge == inf.OnBridge) score += 2;
				if (score > best_score) {
					best_score = score;
					best = cand;
					if (score == 17) {
						break;
					}
				}
			}
		}
		if (best != nullptr) {
			used_ids.insert(best->Fetch_ID());
			Attach_Binding(entry, best);
		}
		S.ByRef[RefKey{Section::INFANTRY, inf.Key}] = std::move(entry);
	}

	// [Aircraft]
	for (Aircraft const & air : Read_Aircraft(doc)) {
		LiveEntry entry;
		entry.Ref = ObjectRef{Section::AIRCRAFT, air.Key};
		entry.RawValue = doc.Get("Aircraft", air.Key).value_or("");
		entry.LastAircraft = air;

		HouseClass * const house = Resolve_House(air.House);
		AircraftTypeClass const * const atype = Resolve_Aircraft_Type(air.Type);
		Cell const cell(air.At.X, air.At.Y);
		AircraftClass * best = nullptr;
		int best_score = -1;
		if (house != nullptr && atype != nullptr && Map.Is_Valid(cell)) {
			int const exp_str = Expected_Unit_Strength(atype->MaxStrength, air.Health);
			int const exp_rank = Expected_Rank_Int(air.Rank);
			for (int i = 0; i < ::Aircraft.Count(); ++i) {
				AircraftClass * const cand = ::Aircraft[i];
				if (cand == nullptr || !cand->IsActive || cand->IsInLimbo) {
					continue;
				}
				if (used_ids.count(cand->Fetch_ID()) != 0) {
					continue;
				}
				if (cand->House != house || cand->Class != atype || cand->PositionCell != cell) {
					continue;
				}
				int score = 0;
				if (static_cast<int>(cand->PrimaryFacing.Current().As_Dir256()) == (air.Facing & 0xFF)) score += 4;
				if (cand->Strength == exp_str) score += 2;
				if (cand->Veterancy.To_Integer() == exp_rank) score += 1;
				if (score > best_score) {
					best_score = score;
					best = cand;
					if (score == 7) {
						break;
					}
				}
			}
		}
		if (best != nullptr) {
			used_ids.insert(best->Fetch_ID());
			Attach_Binding(entry, best);
		}
		S.ByRef[RefKey{Section::AIRCRAFT, air.Key}] = std::move(entry);
	}

	// [Structures]
	for (Structure const & st : Read_Structures(doc)) {
		LiveEntry entry;
		entry.Ref = ObjectRef{Section::STRUCTURES, st.Key};
		entry.RawValue = doc.Get("Structures", st.Key).value_or("");
		entry.LastStructure = st;

		HouseClass * const house = Resolve_House(st.House);
		BuildingTypeClass const * const btype = Resolve_Building_Type(st.Type);
		Cell const cell(st.At.X, st.At.Y);
		BuildingClass * best = nullptr;
		int best_score = -1;
		if (house != nullptr && btype != nullptr && !btype->IsWall && btype->ToTile == nullptr
			&& btype->PowersUpBuilding.empty() && Map.Is_Valid(cell)) {
			int const exp_str = Expected_Building_Strength(btype->MaxStrength, st.Health);
			for (int i = 0; i < ::Buildings.Count(); ++i) {
				BuildingClass * const cand = ::Buildings[i];
				if (cand == nullptr || !cand->IsActive || cand->IsInLimbo || cand->Class == nullptr) {
					continue;
				}
				if (cand->Class->IsLaserFence || used_ids.count(cand->Fetch_ID()) != 0) {
					continue;
				}
				if (cand->House != house || cand->Class != btype || cand->PositionCell != cell) {
					continue;
				}
				int score = 0;
				if (static_cast<int>(cand->PrimaryFacing.Current().As_Dir256()) == (st.Facing & 0xFF)) score += 4;
				if (cand->Strength == exp_str) score += 2;
				if (cand->UpgradeLevel == st.UpgradeCount) score += 1;
				if (score > best_score) {
					best_score = score;
					best = cand;
					if (score == 7) {
						break;
					}
				}
			}
		}
		if (best != nullptr) {
			used_ids.insert(best->Fetch_ID());
			Attach_Binding(entry, best);
		}
		S.ByRef[RefKey{Section::STRUCTURES, st.Key}] = std::move(entry);
	}

	// [Terrain]
	for (Terrain const & tr : Read_Terrain(doc)) {
		LiveEntry entry;
		entry.Ref = ObjectRef{Section::TERRAIN, tr.Key};
		entry.RawValue = doc.Get("Terrain", tr.Key).value_or("");
		entry.LastTerrain = tr;

		TerrainTypeClass const * const ttype = Resolve_Terrain_Type(tr.Type);
		Cell const cell(tr.At.X, tr.At.Y);
		TerrainClass * best = nullptr;
		if (ttype != nullptr && Map.Is_Valid(cell)) {
			for (int i = 0; i < ::Terrains.Count(); ++i) {
				TerrainClass * const cand = ::Terrains[i];
				if (cand == nullptr || !cand->IsActive || cand->IsInLimbo) {
					continue;
				}
				if (used_ids.count(cand->Fetch_ID()) != 0) {
					continue;
				}
				if (cand->Class == ttype && cand->Get_Cell() == cell) {
					best = cand;
					break;
				}
			}
		}
		if (best != nullptr) {
			used_ids.insert(best->Fetch_ID());
			Attach_Binding(entry, best);
		}
		S.ByRef[RefKey{Section::TERRAIN, tr.Key}] = std::move(entry);
	}
}

LiveSyncReport Sync_Live(MapText::Document const & doc)
{
	LiveSyncReport report;
	if (!Can_Sync_Now()) {
		return report;
	}
	if (!S.Bound) {
		Bind_Live(doc);
		return report;
	}

	QuietVoiceGuard const quiet;
	DirtyRect dirty;
	std::vector<Cell> vacated_cells;
	std::vector<HouseClass *> dirty_houses;
	std::unordered_set<RefKey, RefKeyHash> present;
	std::unordered_set<RefKey, RefKeyHash> respawn_keys;
	std::unordered_set<RefKey, RefKeyHash> restore_select;

	std::vector<Unit> const units = Read_Units(doc);
	std::vector<Infantry> const infantry = Read_Infantry(doc);
	std::vector<Aircraft> const aircraft = Read_Aircraft(doc);
	std::vector<Structure> const structures = Read_Structures(doc);
	std::vector<Terrain> const terrains = Read_Terrain(doc);

	present.reserve(units.size() + infantry.size() + aircraft.size() + structures.size() + terrains.size());

	// Identify entries present in doc and entries needing respawn (house/type/cell/upgrades/spot changed).
	for (Unit const & u : units) {
		RefKey const rk{Section::UNITS, u.Key};
		present.insert(rk);
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) continue;
		std::string const raw = doc.Get("Units", u.Key).value_or("");
		if (raw == it->second.RawValue) continue;
		ObjectClass * const live = Resolve_Live(it->second);
		HouseClass * const next_house = Resolve_House(u.House);
		UnitTypeClass const * const next_type = Resolve_Unit_Type(u.Type, next_house);
		HouseClass * const prev_house = Resolve_House(it->second.LastUnit.House);
		UnitTypeClass const * const prev_type = Resolve_Unit_Type(it->second.LastUnit.Type, prev_house);
		if (live == nullptr || prev_house != next_house || prev_type != next_type || it->second.LastUnit.At != u.At) {
			respawn_keys.insert(rk);
		}
	}
	for (Infantry const & inf : infantry) {
		RefKey const rk{Section::INFANTRY, inf.Key};
		present.insert(rk);
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) continue;
		std::string const raw = doc.Get("Infantry", inf.Key).value_or("");
		if (raw == it->second.RawValue) continue;
		ObjectClass * const live = Resolve_Live(it->second);
		HouseClass * const next_house = Resolve_House(inf.House);
		InfantryTypeClass const * const next_type = Resolve_Infantry_Type(inf.Type);
		HouseClass * const prev_house = Resolve_House(it->second.LastInfantry.House);
		InfantryTypeClass const * const prev_type = Resolve_Infantry_Type(it->second.LastInfantry.Type);
		bool const same_spot = MapRules::Sub_Cell(it->second.LastInfantry.Spot) == MapRules::Sub_Cell(inf.Spot);
		if (live == nullptr || prev_house != next_house || prev_type != next_type
			|| it->second.LastInfantry.At != inf.At || !same_spot) {
			respawn_keys.insert(rk);
		}
	}
	for (Aircraft const & air : aircraft) {
		RefKey const rk{Section::AIRCRAFT, air.Key};
		present.insert(rk);
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) continue;
		std::string const raw = doc.Get("Aircraft", air.Key).value_or("");
		if (raw == it->second.RawValue) continue;
		ObjectClass * const live = Resolve_Live(it->second);
		HouseClass * const next_house = Resolve_House(air.House);
		AircraftTypeClass const * const next_type = Resolve_Aircraft_Type(air.Type);
		HouseClass * const prev_house = Resolve_House(it->second.LastAircraft.House);
		AircraftTypeClass const * const prev_type = Resolve_Aircraft_Type(it->second.LastAircraft.Type);
		if (live == nullptr || prev_house != next_house || prev_type != next_type || it->second.LastAircraft.At != air.At) {
			respawn_keys.insert(rk);
		}
	}
	for (Structure const & st : structures) {
		RefKey const rk{Section::STRUCTURES, st.Key};
		present.insert(rk);
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) continue;
		std::string const raw = doc.Get("Structures", st.Key).value_or("");
		if (raw == it->second.RawValue) continue;
		ObjectClass * const live = Resolve_Live(it->second);
		HouseClass * const next_house = Resolve_House(st.House);
		BuildingTypeClass const * const next_type = Resolve_Building_Type(st.Type);
		HouseClass * const prev_house = Resolve_House(it->second.LastStructure.House);
		BuildingTypeClass const * const prev_type = Resolve_Building_Type(it->second.LastStructure.Type);
		if (live == nullptr || prev_house != next_house || prev_type != next_type
			|| it->second.LastStructure.At != st.At || !Upgrades_Match_Spec(it->second.LastStructure, st)) {
			respawn_keys.insert(rk);
		}
	}
	for (Terrain const & tr : terrains) {
		RefKey const rk{Section::TERRAIN, tr.Key};
		present.insert(rk);
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) continue;
		std::string const raw = doc.Get("Terrain", tr.Key).value_or("");
		if (raw == it->second.RawValue) continue;
		respawn_keys.insert(rk);
	}

	// Phase 1: Delete removed entries and pre-delete entries slated for respawn.
	bool units_touched = false;
	bool buildings_touched = false;
	bool terrains_touched = false;
	bool trains_touched = false;
	std::vector<RefKey> removed_keys;
	for (auto const & [rk, entry] : S.ByRef) {
		if (present.find(rk) == present.end()) {
			removed_keys.push_back(rk);
		}
	}
	for (RefKey const & rk : removed_keys) {
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) continue;
		if (rk.Kind == Section::UNITS) {
			units_touched = true;
			if (Is_Train_Unit_Entry(it->second.LastUnit)) trains_touched = true;
		} else if (rk.Kind == Section::STRUCTURES) {
			buildings_touched = true;
		} else if (rk.Kind == Section::TERRAIN) {
			terrains_touched = true;
		}
		ObjectClass * const live = Resolve_Live(it->second);
		if (live != nullptr) {
			Delete_Live_Object(live, vacated_cells, dirty_houses, dirty, report);
		}
		Erase_Binding(rk);
		++report.Removed;
	}
	for (RefKey const & rk : respawn_keys) {
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) continue;
		if (rk.Kind == Section::UNITS) {
			units_touched = true;
			if (Is_Train_Unit_Entry(it->second.LastUnit)) trains_touched = true;
		} else if (rk.Kind == Section::STRUCTURES) {
			buildings_touched = true;
		} else if (rk.Kind == Section::TERRAIN) {
			terrains_touched = true;
		}
		ObjectClass * const live = Resolve_Live(it->second);
		if (live != nullptr) {
			if (live->IsSelected) {
				restore_select.insert(rk);
			}
			Delete_Live_Object(live, vacated_cells, dirty_houses, dirty, report);
		}
		Attach_Binding(it->second, nullptr);
	}
	if (!removed_keys.empty() || !respawn_keys.empty()) {
		Process_Deferred_Deletion();
		for (Cell const & c : vacated_cells) {
			Update_Cell_Zones_Safe(c, false);
		}
	}

	// Phase 2: Spawn additions/respawns and apply in-place mutations (load order: Terrain -> Units -> Aircraft -> Infantry -> Structures).
	for (Terrain const & tr : terrains) {
		RefKey const rk{Section::TERRAIN, tr.Key};
		std::string const raw = doc.Get("Terrain", tr.Key).value_or("");
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) {
			terrains_touched = true;
			LiveEntry entry;
			entry.Ref = ObjectRef{Section::TERRAIN, tr.Key};
			entry.RawValue = raw;
			entry.LastTerrain = tr;
			TerrainClass * const live = Spawn_Terrain(tr, dirty, report);
			Attach_Binding(entry, live);
			S.ByRef[rk] = std::move(entry);
			++report.Added;
		} else if (respawn_keys.count(rk) != 0) {
			terrains_touched = true;
			TerrainClass * const live = Spawn_Terrain(tr, dirty, report);
			it->second.RawValue = raw;
			it->second.LastTerrain = tr;
			Attach_Binding(it->second, live);
			if (live != nullptr && restore_select.count(rk) != 0) {
				live->Select();
			}
			++report.Updated;
		}
	}

	for (Unit const & u : units) {
		RefKey const rk{Section::UNITS, u.Key};
		std::string const raw = doc.Get("Units", u.Key).value_or("");
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) {
			units_touched = true;
			if (Is_Train_Unit_Entry(u)) trains_touched = true;
			LiveEntry entry;
			entry.Ref = ObjectRef{Section::UNITS, u.Key};
			entry.RawValue = raw;
			entry.LastUnit = u;
			UnitClass * const live = Spawn_Unit(u, dirty, report);
			Attach_Binding(entry, live);
			S.ByRef[rk] = std::move(entry);
			++report.Added;
		} else if (respawn_keys.count(rk) != 0) {
			units_touched = true;
			if (Is_Train_Unit_Entry(u)) trains_touched = true;
			UnitClass * const live = Spawn_Unit(u, dirty, report);
			it->second.RawValue = raw;
			it->second.LastUnit = u;
			Attach_Binding(it->second, live);
			if (live != nullptr && restore_select.count(rk) != 0) {
				live->Select();
			}
			++report.Updated;
		} else if (raw != it->second.RawValue) {
			units_touched = true;
			if (Is_Train_Unit_Entry(u)) trains_touched = true;
			ObjectClass * const live = Resolve_Live(it->second);
			if (live != nullptr && live->RTTI == RTTI_UNIT) {
				Mutate_Unit_In_Place(static_cast<UnitClass *>(live), it->second.LastUnit, u, dirty, report);
			}
			it->second.RawValue = raw;
			it->second.LastUnit = u;
			++report.Updated;
		}
	}

	for (Aircraft const & air : aircraft) {
		RefKey const rk{Section::AIRCRAFT, air.Key};
		std::string const raw = doc.Get("Aircraft", air.Key).value_or("");
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) {
			LiveEntry entry;
			entry.Ref = ObjectRef{Section::AIRCRAFT, air.Key};
			entry.RawValue = raw;
			entry.LastAircraft = air;
			AircraftClass * const live = Spawn_Aircraft(air, dirty, report);
			Attach_Binding(entry, live);
			S.ByRef[rk] = std::move(entry);
			++report.Added;
		} else if (respawn_keys.count(rk) != 0) {
			AircraftClass * const live = Spawn_Aircraft(air, dirty, report);
			it->second.RawValue = raw;
			it->second.LastAircraft = air;
			Attach_Binding(it->second, live);
			if (live != nullptr && restore_select.count(rk) != 0) {
				live->Select();
			}
			++report.Updated;
		} else if (raw != it->second.RawValue) {
			ObjectClass * const live = Resolve_Live(it->second);
			if (live != nullptr && live->RTTI == RTTI_AIRCRAFT) {
				Mutate_Aircraft_In_Place(static_cast<AircraftClass *>(live), it->second.LastAircraft, air, dirty, report);
			}
			it->second.RawValue = raw;
			it->second.LastAircraft = air;
			++report.Updated;
		}
	}

	for (Infantry const & inf : infantry) {
		RefKey const rk{Section::INFANTRY, inf.Key};
		std::string const raw = doc.Get("Infantry", inf.Key).value_or("");
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) {
			LiveEntry entry;
			entry.Ref = ObjectRef{Section::INFANTRY, inf.Key};
			entry.RawValue = raw;
			entry.LastInfantry = inf;
			InfantryClass * const live = Spawn_Infantry(inf, dirty, report);
			Attach_Binding(entry, live);
			S.ByRef[rk] = std::move(entry);
			++report.Added;
		} else if (respawn_keys.count(rk) != 0) {
			InfantryClass * const live = Spawn_Infantry(inf, dirty, report);
			it->second.RawValue = raw;
			it->second.LastInfantry = inf;
			Attach_Binding(it->second, live);
			if (live != nullptr && restore_select.count(rk) != 0) {
				live->Select();
			}
			++report.Updated;
		} else if (raw != it->second.RawValue) {
			ObjectClass * const live = Resolve_Live(it->second);
			if (live != nullptr && live->RTTI == RTTI_INFANTRY) {
				Mutate_Infantry_In_Place(static_cast<InfantryClass *>(live), it->second.LastInfantry, inf, dirty, report);
			}
			it->second.RawValue = raw;
			it->second.LastInfantry = inf;
			++report.Updated;
		}
	}

	for (Structure const & st : structures) {
		RefKey const rk{Section::STRUCTURES, st.Key};
		std::string const raw = doc.Get("Structures", st.Key).value_or("");
		auto const it = S.ByRef.find(rk);
		if (it == S.ByRef.end()) {
			buildings_touched = true;
			LiveEntry entry;
			entry.Ref = ObjectRef{Section::STRUCTURES, st.Key};
			entry.RawValue = raw;
			entry.LastStructure = st;
			BuildingClass * const live = Spawn_Structure(st, dirty_houses, dirty, report);
			Attach_Binding(entry, live);
			S.ByRef[rk] = std::move(entry);
			++report.Added;
		} else if (respawn_keys.count(rk) != 0) {
			buildings_touched = true;
			BuildingClass * const live = Spawn_Structure(st, dirty_houses, dirty, report);
			it->second.RawValue = raw;
			it->second.LastStructure = st;
			Attach_Binding(it->second, live);
			if (live != nullptr && restore_select.count(rk) != 0) {
				live->Select();
			}
			++report.Updated;
		} else if (raw != it->second.RawValue) {
			buildings_touched = true;
			ObjectClass * const live = Resolve_Live(it->second);
			if (live != nullptr && live->RTTI == RTTI_BUILDING) {
				Mutate_Structure_In_Place(static_cast<BuildingClass *>(live), it->second.LastStructure, st, dirty_houses, dirty, report);
			}
			it->second.RawValue = raw;
			it->second.LastStructure = st;
			++report.Updated;
		}
	}

	// Clean up any temporary upgrade buildings or failed TerrainClass constructions queued for deletion.
	Process_Deferred_Deletion();

	// Phase 3: Re-link [Units] FollowingMe pointers when [Units] changed.
	if (units_touched) {
		Relink_Unit_Followers(units);
	}

	// Phase 4 & 5: Smudges and start waypoints 0..7.
	report.Smudges = Sync_Smudges(doc, dirty);
	bool const starts_changed = Sync_Starts(doc, dirty, report);

	// Phase 6: Recalc house power/radar, refresh display/GPU, and sync MapSession battle state.
	for (HouseClass * const h : dirty_houses) {
		h->RecalcPower = true;
		h->RecalcRadar = true;
		h->IsRecalcNeeded = true;
		h->Recalc_Power_Drain();
		h->Recalc_Radar_Availability();
		h->Recalc_Center();
	}
	if (!dirty_houses.empty()) {
		Map.PowerClass::IsToRedraw = true;
	}
	// E-04: Refresh urban/rail/road/crowd directors cleanly on Frame-0 building, terrain/signal, or train edits.
	// Can_Sync_Now() guarantees Frame == 0 in LivePlay edit mode, so zero mid-match side effects occur.
	if (buildings_touched || terrains_touched || trains_touched) {
		GroundRail::Read_Map();
		UrbanDirector::Post_Load();
		UrbanDirector::Invalidate_Static_Geofences();
		RailTraffic::Init();
		if (buildings_touched || terrains_touched) {
			RoadTraffic::Post_Load();
			if (buildings_touched && (SimCrowd::Is_Active() || UrbanDirector::Is_Active())) {
				SimCrowd::Init();
			} else {
				SimCrowd::Post_Load();
			}
			GpuCrowds::Clear();
		}
		// RoadSignals reads Map[cell].Cell_Terrain() live (stateless); redraw a 2-cell halo around signal/terrain edits.
		if (terrains_touched && dirty.Any) {
			for (int ry = dirty.MinY - 2; ry <= dirty.MaxY + 2; ++ry) {
				for (int rx = dirty.MinX - 2; rx <= dirty.MaxX + 2; ++rx) {
					Cell const nb(rx, ry);
					if (Map.Is_Valid(nb) && Map.In_Radar(nb)) {
						Map[nb].Register_For_Redraw();
					}
				}
			}
		}
	}
	if (dirty.Any) {
		GpuTerrain_Note_Terrain_Edit(dirty.MinX, dirty.MinY, dirty.MaxX, dirty.MaxY, false, false);
	}
	if (report.Added > 0 || report.Updated > 0 || report.Removed > 0 || report.Smudges > 0 || starts_changed) {
		ShroudSync::Touch_All();
		Map.Flag_To_Redraw();
	}

	if (MapSession::Is_Open() && &doc == &MapSession::Project().Text()) {
		MapSession::Note_Live_Sync(report.NeedsReload);
	}
	return report;
}

std::vector<ObjectRef> Live_Selected()
{
	std::vector<ObjectRef> out;
	if (!S.Bound || TacticalMap == nullptr || Scen == nullptr || static_cast<int>(Frame) != 0) {
		return out;
	}
	out.reserve(static_cast<std::size_t>(CurrentObject.Count()));
	for (int i = 0; i < CurrentObject.Count(); ++i) {
		ObjectClass * const obj = CurrentObject[i];
		if (obj == nullptr || !obj->IsActive || obj->IsInLimbo) {
			continue;
		}
		auto const id_it = S.ByObjID.find(obj->Fetch_ID());
		if (id_it == S.ByObjID.end()) {
			continue;
		}
		auto const ref_it = S.ByRef.find(id_it->second);
		if (ref_it == S.ByRef.end() || Resolve_Live(ref_it->second) != obj) {
			continue;
		}
		out.push_back(ref_it->second.Ref);
	}
	return out;
}

void Select_Live(std::vector<ObjectRef> const & refs)
{
	if (!Can_Sync_Now() || !S.Bound) {
		return;
	}
	Unselect_All();
	for (ObjectRef const & ref : refs) {
		if (!ref.Valid()) {
			continue;
		}
		auto const it = S.ByRef.find(RefKey{ref.Kind, ref.Key});
		if (it == S.ByRef.end()) {
			continue;
		}
		ObjectClass * const obj = Resolve_Live(it->second);
		if (obj != nullptr && !obj->IsSelected) {
			obj->Select();
		}
	}
}

bool Same_Live(MapText::Document const & doc, std::string & first_diff)
{
	first_diff.clear();
	if (TacticalMap == nullptr || Scen == nullptr) {
		first_diff = "Scenario is not active.";
		return false;
	}

	auto find_bound = [](Section kind, std::string const & key) -> ObjectClass * {
		auto const it = S.ByRef.find(RefKey{kind, key});
		return (it != S.ByRef.end()) ? Resolve_Live(it->second) : nullptr;
	};

	std::unordered_set<RefKey, RefKeyHash> seen_refs;

	// [Units]
	for (Unit const & u : Read_Units(doc)) {
		seen_refs.insert(RefKey{Section::UNITS, u.Key});
		HouseClass * const house = Resolve_House(u.House);
		UnitTypeClass const * const utype = Resolve_Unit_Type(u.Type, house);
		Cell const cell(u.At.X, u.At.Y);
		if (house == nullptr || utype == nullptr || !Map.Is_Valid(cell)) {
			continue;
		}
		ObjectClass * const obj = find_bound(Section::UNITS, u.Key);
		if (obj == nullptr || obj->RTTI != RTTI_UNIT) {
			first_diff = Format_Diff("Unit %s (%s) at (%d,%d) is missing live.", u.Key.c_str(), u.Type.c_str(), u.At.X, u.At.Y);
			return false;
		}
		UnitClass const * const live = static_cast<UnitClass const *>(obj);
		int const exp_str = Expected_Unit_Strength(utype->MaxStrength, u.Health);
		int const exp_rank = Expected_Rank_Int(u.Rank);
		int const live_dir = static_cast<int>(live->PrimaryFacing.Current().As_Dir256());
		if (live->Class != utype || live->House != house || live->PositionCell != cell
			|| live_dir != (u.Facing & 0xFF) || live->Strength != exp_str
			|| live->Veterancy.To_Integer() != exp_rank || live->IsOnBridge != u.OnBridge) {
			first_diff = Format_Diff("Unit %s (%s) differs live=(cell=%d,%d dir=%d str=%d rank=%d bridge=%d) doc=(cell=%d,%d dir=%d str=%d rank=%d bridge=%d).",
				u.Key.c_str(), u.Type.c_str(),
				static_cast<int>(live->PositionCell.X), static_cast<int>(live->PositionCell.Y),
				live_dir, live->Strength, live->Veterancy.To_Integer(), int(live->IsOnBridge),
				u.At.X, u.At.Y, u.Facing & 0xFF, exp_str, exp_rank, int(u.OnBridge));
			return false;
		}
	}

	// [Infantry]
	for (Infantry const & inf : Read_Infantry(doc)) {
		seen_refs.insert(RefKey{Section::INFANTRY, inf.Key});
		HouseClass * const house = Resolve_House(inf.House);
		InfantryTypeClass const * const itype = Resolve_Infantry_Type(inf.Type);
		Cell const cell(inf.At.X, inf.At.Y);
		if (house == nullptr || itype == nullptr || !Map.Is_Valid(cell)) {
			continue;
		}
		ObjectClass * const obj = find_bound(Section::INFANTRY, inf.Key);
		if (obj == nullptr || obj->RTTI != RTTI_INFANTRY) {
			first_diff = Format_Diff("Infantry %s (%s) at (%d,%d) is missing live.", inf.Key.c_str(), inf.Type.c_str(), inf.At.X, inf.At.Y);
			return false;
		}
		InfantryClass const * const live = static_cast<InfantryClass const *>(obj);
		int const exp_str = Expected_Unit_Strength(itype->MaxStrength, inf.Health);
		int const exp_rank = Expected_Rank_Int(inf.Rank);
		int const live_dir = static_cast<int>(live->PrimaryFacing.Current().As_Dir256());
		if (live->Class != itype || live->House != house || live->PositionCell != cell
			|| live_dir != (inf.Facing & 0xFF) || live->Strength != exp_str
			|| live->Veterancy.To_Integer() != exp_rank || live->IsOnBridge != inf.OnBridge) {
			first_diff = Format_Diff("Infantry %s (%s) differs live=(cell=%d,%d dir=%d str=%d rank=%d) doc=(cell=%d,%d dir=%d str=%d rank=%d).",
				inf.Key.c_str(), inf.Type.c_str(),
				static_cast<int>(live->PositionCell.X), static_cast<int>(live->PositionCell.Y),
				live_dir, live->Strength, live->Veterancy.To_Integer(),
				inf.At.X, inf.At.Y, inf.Facing & 0xFF, exp_str, exp_rank);
			return false;
		}
	}

	// [Aircraft]
	for (Aircraft const & air : Read_Aircraft(doc)) {
		seen_refs.insert(RefKey{Section::AIRCRAFT, air.Key});
		HouseClass * const house = Resolve_House(air.House);
		AircraftTypeClass const * const atype = Resolve_Aircraft_Type(air.Type);
		Cell const cell(air.At.X, air.At.Y);
		if (house == nullptr || atype == nullptr || !Map.Is_Valid(cell)) {
			continue;
		}
		ObjectClass * const obj = find_bound(Section::AIRCRAFT, air.Key);
		if (obj == nullptr || obj->RTTI != RTTI_AIRCRAFT) {
			first_diff = Format_Diff("Aircraft %s (%s) at (%d,%d) is missing live.", air.Key.c_str(), air.Type.c_str(), air.At.X, air.At.Y);
			return false;
		}
		AircraftClass const * const live = static_cast<AircraftClass const *>(obj);
		int const exp_str = Expected_Unit_Strength(atype->MaxStrength, air.Health);
		int const exp_rank = Expected_Rank_Int(air.Rank);
		int const live_dir = static_cast<int>(live->PrimaryFacing.Current().As_Dir256());
		if (live->Class != atype || live->House != house || live->PositionCell != cell
			|| live_dir != (air.Facing & 0xFF) || live->Strength != exp_str
			|| live->Veterancy.To_Integer() != exp_rank) {
			first_diff = Format_Diff("Aircraft %s (%s) differs live=(cell=%d,%d dir=%d str=%d rank=%d) doc=(cell=%d,%d dir=%d str=%d rank=%d).",
				air.Key.c_str(), air.Type.c_str(),
				static_cast<int>(live->PositionCell.X), static_cast<int>(live->PositionCell.Y),
				live_dir, live->Strength, live->Veterancy.To_Integer(),
				air.At.X, air.At.Y, air.Facing & 0xFF, exp_str, exp_rank);
			return false;
		}
	}

	// [Structures]
	for (Structure const & st : Read_Structures(doc)) {
		seen_refs.insert(RefKey{Section::STRUCTURES, st.Key});
		HouseClass * const house = Resolve_House(st.House);
		BuildingTypeClass const * const btype = Resolve_Building_Type(st.Type);
		Cell const cell(st.At.X, st.At.Y);
		if (house == nullptr || btype == nullptr || btype->IsWall || btype->ToTile != nullptr
			|| !btype->PowersUpBuilding.empty() || !Map.Is_Valid(cell)) {
			continue;
		}
		ObjectClass * const obj = find_bound(Section::STRUCTURES, st.Key);
		if (obj == nullptr || obj->RTTI != RTTI_BUILDING) {
			first_diff = Format_Diff("Structure %s (%s) at (%d,%d) is missing live.", st.Key.c_str(), st.Type.c_str(), st.At.X, st.At.Y);
			return false;
		}
		BuildingClass const * const live = static_cast<BuildingClass const *>(obj);
		int const exp_str = Expected_Building_Strength(btype->MaxStrength, st.Health);
		int const live_dir = static_cast<int>(live->PrimaryFacing.Current().As_Dir256());
		int exp_upg_level = 0;
		std::array<BuildingTypeClass const *, MAX_UPGRADES> exp_upgs{};
		Expected_Structure_Upgrades(btype, st, exp_upg_level, exp_upgs);
		bool upgs_ok = (static_cast<int>(live->UpgradeLevel) == exp_upg_level);
		for (int i = 0; i < MAX_UPGRADES && upgs_ok; ++i) {
			if (live->Upgrades[i] != exp_upgs[static_cast<std::size_t>(i)]) {
				upgs_ok = false;
			}
		}
		if (live->Class != btype || live->House != house || live->PositionCell != cell
			|| live_dir != (st.Facing & 0xFF) || live->Strength != exp_str || !upgs_ok) {
			first_diff = Format_Diff("Structure %s (%s) differs live=(cell=%d,%d dir=%d str=%d upg=%d) doc=(cell=%d,%d dir=%d str=%d upg=%d).",
				st.Key.c_str(), st.Type.c_str(),
				static_cast<int>(live->PositionCell.X), static_cast<int>(live->PositionCell.Y),
				live_dir, live->Strength, static_cast<int>(live->UpgradeLevel),
				st.At.X, st.At.Y, st.Facing & 0xFF, exp_str, exp_upg_level);
			return false;
		}
	}

	// [Terrain]
	for (Terrain const & tr : Read_Terrain(doc)) {
		seen_refs.insert(RefKey{Section::TERRAIN, tr.Key});
		TerrainTypeClass const * const ttype = Resolve_Terrain_Type(tr.Type);
		Cell const cell(tr.At.X, tr.At.Y);
		if (ttype == nullptr || !Map.Is_Valid(cell) || !Map.In_Radar(cell)) {
			continue;
		}
		ObjectClass * const obj = find_bound(Section::TERRAIN, tr.Key);
		if (obj == nullptr || obj->RTTI != RTTI_TERRAIN) {
			first_diff = Format_Diff("Terrain %s (%s) at (%d,%d) is missing live.", tr.Key.c_str(), tr.Type.c_str(), tr.At.X, tr.At.Y);
			return false;
		}
		TerrainClass const * const live = static_cast<TerrainClass const *>(obj);
		if (live->Class != ttype || live->Get_Cell() != cell) {
			first_diff = Format_Diff("Terrain %s (%s) differs live=(cell=%d,%d) doc=(cell=%d,%d).",
				tr.Key.c_str(), tr.Type.c_str(),
				static_cast<int>(live->Get_Cell().X), static_cast<int>(live->Get_Cell().Y), tr.At.X, tr.At.Y);
			return false;
		}
	}

	// Ensure no stale bound object survived removal.
	for (auto const & [rk, entry] : S.ByRef) {
		if (seen_refs.find(rk) == seen_refs.end() && Resolve_Live(entry) != nullptr) {
			first_diff = Format_Diff("Bound %s entry %s still exists live after removal.",
				Section_Name(rk.Kind), rk.Key.c_str());
			return false;
		}
	}

	// [Smudge]
	std::unordered_map<std::uint64_t, SmudgeCell> exp_smudges;
	Stamp_Smudges(Read_Smudges(doc), exp_smudges);
	int const extent = Map.Cell_Extent();
	for (int y = 1; y < extent; ++y) {
		for (int x = 1; x < extent; ++x) {
			Cell const c(x, y);
			if (!Map.Is_Valid(c) || !Map.In_Radar(c)) {
				continue;
			}
			CellClass const & cc = Map[c];
			auto const it = exp_smudges.find(Pack_Cell(x, y));
			SmudgeCell const want = (it != exp_smudges.end()) ? it->second : SmudgeCell{SMUDGE_NONE, 0};
			if (cc.Smudge != want.Type || cc.SmudgeData != want.Data) {
				first_diff = Format_Diff("Smudge at (%d,%d) differs live=(%d,%u) doc=(%d,%u).",
					x, y, static_cast<int>(cc.Smudge), static_cast<unsigned>(cc.SmudgeData),
					static_cast<int>(want.Type), static_cast<unsigned>(want.Data));
				return false;
			}
		}
	}

	return true;
}

} // namespace MapObjects
