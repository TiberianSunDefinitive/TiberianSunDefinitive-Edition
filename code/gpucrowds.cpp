/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "gpucrowds.h"

#include "_infantr.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_voxel.h"
#include "_weapon.h"
#include "accessoptions.h"
#include "anim.h"
#include "animtype.h"
#include "bgfxbackend.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "civpaint.h"
#include "crowdmath.h"
#include "do.hh"
#include "draw.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "infantry.h"
#include "infantryframes.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "isotype.h"
#include "lightcon.h"
#include "observerzoom.h"
#include "options.h"
#include "overlay.h"
#include "overlay.hh"
#include "railtraffic.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "roadtraffic.h"
#include "shapeset.h"
#include "simcrowd.h"
#include "spawner.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "trafficsignal.h"
#include "unit.h"
#include "unittype.h"
#include "voc.h"
#include "warhead.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace {

	using CrowdMath::ActorState;
	using CrowdMath::BLOCK_CELLS;
	using CrowdMath::DeathKind;
	using CrowdMath::EnvironmentState;
	using CrowdMath::MAX_PEDESTRIANS;
	using CrowdMath::WardBlock;

	constexpr int REFRESH_BLOCKS_PER_FRAME = 20;
	constexpr int MAX_SHELTER_SITES = 256;
	constexpr int MAX_VISIBLE_CRUSHERS = 64;

	constexpr uint8_t CELL_VOID = 0x80u;
	constexpr uint8_t CELL_WALKABLE = 0x01u;
	constexpr uint8_t CELL_SIDEWALK = 0x02u;
	constexpr uint8_t CELL_ROAD = 0x04u;
	constexpr uint8_t CELL_CONTAM = 0x08u;

	struct Pedestrian {
		bool Active = false;
		ActorState State = CrowdMath::STATE_CALM;
		DeathKind Death = CrowdMath::DEATH_COLLAPSE;
		bool HasUmbrella = false;
		uint8_t ArchetypeIdx = 0;		// Index into cached unarmed civilian InfantryTypeClass pool.
		uint8_t ColorSlot = 0;			// Index into CivilianPaint 11-scheme table.
		float X = 0.0f;					// World cell coordinates (float).
		float Y = 0.0f;
		float Vx = 0.0f;				// Cells per second.
		float Vy = 0.0f;
		float Alt = 0.0f;				// Leptons above ground (for blast fling arc).
		float Vz = 0.0f;				// Leptons per second.
		float GoalX = 0.0f;
		float GoalY = 0.0f;
		float ThreatX = 0.0f;
		float ThreatY = 0.0f;
		float FacingX = 1.0f;
		float FacingY = 0.0f;
		float Speed = 0.85f;
		float HeightPx = 16.0f;
		float StridePhase = 0.0f;
		float StateTimer = 0.0f;
		float StateDuration = 1.0f;
		float Age = 0.0f;
		float Life = 35.0f;
		float ShroudFade = 1.0f;
		float Seed = 0.0f;
		uint32_t SeedU = 1u;
		int ShelterBuildingID = -1;
	};

	struct ShelterSite {
		int BuildingID = -1;
		float DoorX = 0.0f;
		float DoorY = 0.0f;
		float Weight = 1.0f;
		bool IsSubway = false;
		bool IsCommercial = false;
		uint16_t Sheltered = 0;
		uint32_t LastSeenStamp = 0;
	};

	struct CrusherSample {
		float X = 0.0f;
		float Y = 0.0f;
		float Vx = 0.0f;
		float Vy = 0.0f;
		float CrushRadius = 0.55f;
		float DodgeRadius = 1.85f;
	};

	struct UrbanMap {
		bool Built = false;
		std::string Name;
		Rect Area;
		int Theater = -1;
		int X0 = 0;
		int Y0 = 0;
		int W = 0;
		int H = 0;
		int BW = 0;
		int BH = 0;
		int VisMinX = 0;
		int VisMinY = 0;
		int VisMaxX = 0;
		int VisMaxY = 0;
		uint32_t Stamp = 0;
		bool HasUrbanPresence = false;
		std::vector<uint8_t> Static;
		std::vector<WardBlock> Blocks;
		std::vector<ShelterSite> Shelters;
	};

	std::array<Pedestrian, MAX_PEDESTRIANS> _Peds{};
	UrbanMap _Map;
	uint32_t _RngCounter = 1u;
	double _LastClockS = -1.0;
	bool _PrevIonWarning = false;
	float _SpawnTimer = 0.25f;
	int _DiagFrame = -1000;
	int _FrameSprites = 0;
	int _FrameHdSprites = 0;
	int _FrameAccessories = 0;
	double _LastDeathSfxS = -10.0;
	double _LastSquishSfxS = -10.0;
	VocType _VocDeath[6] = { VOC_NONE, VOC_NONE, VOC_NONE, VOC_NONE, VOC_NONE, VOC_NONE };
	VocType _VocSquish[2] = { VOC_NONE, VOC_NONE };
	bool _VocsResolved = false;

	// Cached references to loaded unarmed civilian InfantryTypeClass entries (CIV1..CIV3, CTECH, TKCIV1..7, TKPOST..TKPARA).
	std::vector<InfantryTypeClass const *> _CivTypes;
	bool _HasTokyoPersonas = false;
	int _CivTypesCountSnap = -1;
	int _CivTypesTheaterSnap = -2;

	// Cached CivilianPaint 11-scheme palette indices (matching techno.cpp).
	int _CivSchemes[CivilianPaint::COLOURS] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
	int _CivSchemeCountSnap = -1;
	ColorScheme const * _CivSchemeFirstSnap = nullptr;

	uint32_t Next_U32(void)
	{
		return CrowdMath::Hash_U32(++_RngCounter * 747796405u + 2891336453u);
	}

	float Next_Rand(void)
	{
		return static_cast<float>(Next_U32() & 0xFFFFFFu) / static_cast<float>(0x1000000u);
	}

	float Rand_Range(float lo, float hi)
	{
		return lo + (hi - lo) * Next_Rand();
	}

	void Resolve_Civilian_Types(bool prefer_tokyo)
	{
		int const cur_count = InfantryTypes.Count();
		int const cur_theater = static_cast<int>(LastTheater);
		if (_CivTypesCountSnap == cur_count && _CivTypesTheaterSnap == cur_theater) {
			return;
		}
		_CivTypesCountSnap = cur_count;
		_CivTypesTheaterSnap = cur_theater;
		_CivTypes.clear();
		_HasTokyoPersonas = false;

		InfantryTypeClass const * persona_slots[CrowdMath::TPERS_COUNT] = {};
		std::vector<InfantryTypeClass const *> tokyo_civs;
		std::vector<InfantryTypeClass const *> general_civs;
		for (int i = 0; i < cur_count; ++i) {
			InfantryTypeClass const * it = InfantryTypes[i];
			if (it == nullptr || !it->IsCivilian || it->DoControls == nullptr) {
				continue;
			}
			// Keep unarmed civilians only (skip armed militia/heroes/dogs/mutants).
			WeaponDataStruct const * primary = it->Get_Weapon(0);
			if (primary != nullptr && primary->Weapon != nullptr) {
				continue;
			}
			ShapeSet const * img = static_cast<ShapeSet const *>(it->Get_Image_Data());
			if (img == nullptr || img->Get_Count() < 16) {
				continue;
			}
			bool matched_tokyo = false;
			for (uint8_t p = 0u; p < CrowdMath::TPERS_COUNT; ++p) {
				if (CrowdMath::Str_Eq_NoCase(it->IniName, CrowdMath::Tokyo_Persona_Ini_Name(static_cast<CrowdMath::TokyoPersona>(p)))) {
					persona_slots[p] = it;
					tokyo_civs.push_back(it);
					matched_tokyo = true;
					break;
				}
			}
			if (matched_tokyo) {
				continue;
			}
			if (CrowdMath::Starts_With_NoCase(it->IniName, "TKCIV")) {
				tokyo_civs.push_back(it);
			} else if (CrowdMath::Starts_With_NoCase(it->IniName, "CIV")
				|| CrowdMath::Str_Eq_NoCase(it->IniName, "CTECH")) {
				general_civs.push_back(it);
			}
		}

		if (prefer_tokyo && !tokyo_civs.empty()) {
			_CivTypes.resize(CrowdMath::TPERS_COUNT);
			for (uint8_t p = 0u; p < CrowdMath::TPERS_COUNT; ++p) {
				_CivTypes[p] = (persona_slots[p] != nullptr)
					? persona_slots[p]
					: tokyo_civs[p % tokyo_civs.size()];
			}
			_HasTokyoPersonas = true;
		} else if (!general_civs.empty()) {
			_CivTypes = std::move(general_civs);
		} else {
			_CivTypes = std::move(tokyo_civs);
		}
	}

	void Resolve_Color_Schemes(void)
	{
		int const cnt = ColorSchemes.Count();
		ColorScheme const * first = (cnt > 0) ? ColorSchemes[0] : nullptr;
		if (_CivSchemeCountSnap == cnt && _CivSchemeFirstSnap == first) {
			return;
		}
		_CivSchemeCountSnap = cnt;
		_CivSchemeFirstSnap = first;
		static char const * const CIV_NAMES[CivilianPaint::COLOURS] = {
			"Red", "Cyan", "Gold", "LightPurple", "Green", "LightOrange",
			"Blue", "LightLime", "Grey", "Teal", "Peach"
		};
		for (int c = 0; c < CivilianPaint::COLOURS; ++c) {
			_CivSchemes[c] = Fetch_Scheme_Index_By_Name(CIV_NAMES[c], NUM_INTENSITY_LEVELS);
		}
	}

	void Resolve_Vocs(void)
	{
		if (_VocsResolved) {
			return;
		}
		_VocsResolved = true;
		char const * death_names[6] = { "DEDMAN1", "DEDMAN2", "DEDMAN3", "DEDMAN4", "DEDMAN5", "DEDMAN6" };
		for (int i = 0; i < 6; ++i) {
			_VocDeath[i] = VocClass::From_Name(death_names[i]);
		}
		_VocSquish[0] = VocClass::From_Name("SQUISH6");
		_VocSquish[1] = VocClass::From_Name("SQUISHY2");
	}

	void Play_Death_Sfx(Coord const & at, bool squish, double now_s)
	{
		if (Debug_Quiet || Options.SoundVolume <= 0.0f) {
			return;
		}
		Resolve_Vocs();
		if (squish) {
			if (now_s - _LastSquishSfxS < 0.28) {
				return;
			}
			VocType voc = _VocSquish[Next_U32() & 1u];
			if (voc == VOC_NONE) {
				voc = _VocSquish[0];
			}
			if (voc != VOC_NONE) {
				_LastSquishSfxS = now_s;
				Sound_Effect(voc, at, WORLD_LIFEFORM);
			}
			return;
		}
		if (now_s - _LastDeathSfxS < 0.24) {
			return;
		}
		for (int attempt = 0; attempt < 6; ++attempt) {
			VocType const voc = _VocDeath[(Next_U32() + static_cast<uint32_t>(attempt)) % 6u];
			if (voc != VOC_NONE) {
				_LastDeathSfxS = now_s;
				Sound_Effect(voc, at, WORLD_LIFEFORM);
				return;
			}
		}
	}

	bool In_Tile_Set(IsometricTileType type, IsometricTileType first, int count)
	{
		return first != ISOTILE_INVALID && type >= first && type < first + count;
	}

	bool Is_Poisoned_Tile(CellClass const & cell)
	{
		IsometricTileType const t = cell.ITType;
		if (t == ISOTILE_INVALID) {
			return false;
		}
		return t == IsometricTileTypeClass::CrystalTile || t == IsometricTileTypeClass::BlueMoldTile
			|| In_Tile_Set(t, IsometricTileTypeClass::ClearToCrystalLat, 16)
			|| In_Tile_Set(t, IsometricTileTypeClass::ClearToBlueMoldLat, 16)
			|| In_Tile_Set(t, IsometricTileTypeClass::CrystalCliff, 6);
	}

	bool Is_Crowd_Visible(Coord const & c)
	{
		if (TacticalMap == nullptr) {
			return false;
		}
		Cell const cell = c.As_Cell();
		if (!Map.In_Radar(cell)) {
			return false;
		}
		if (Debug_Map || Debug_Unshroud) {
			return true;
		}
		if (MainWindow) {
			if (!Map.In_Local_Radar(cell, true) || Map.Is_Shrouded_Apparent(c)) {
				return false;
			}
		}
		if (Scen != nullptr && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(c)) {
			return false;
		}
		return true;
	}

	Coord Cell_Float_To_Coord(float cx, float cy, float alt_leptons = 0.0f)
	{
		int const ix = std::clamp(static_cast<int>(std::floor(cx)), 0, MAP_CELL_W - 1);
		int const iy = std::clamp(static_cast<int>(std::floor(cy)), 0, MAP_CELL_H - 1);
		int const wx = std::clamp(static_cast<int>(cx * static_cast<float>(CELL_LEPTON_W)), 0, MAP_CELL_W * CELL_LEPTON_W - 1);
		int const wy = std::clamp(static_cast<int>(cy * static_cast<float>(CELL_LEPTON_H)), 0, MAP_CELL_H * CELL_LEPTON_H - 1);
		Coord ground(wx, wy, 0);
		ground.Z = Map.Get_Height_GL(ground);
		if (ground.Z == 0 && Map.Is_Valid(Cell(ix, iy))) {
			ground.Z = Map[Cell(ix, iy)].Cell_Coord().Z;
		}
		ground.Z += static_cast<int>(std::lround(alt_leptons));
		return ground;
	}

	uint8_t Static_Flags_At(int cx, int cy)
	{
		int const lx = cx - _Map.X0;
		int const ly = cy - _Map.Y0;
		if (lx < 0 || ly < 0 || lx >= _Map.W || ly >= _Map.H) {
			return CELL_VOID;
		}
		return _Map.Static[static_cast<size_t>(ly) * static_cast<size_t>(_Map.W) + static_cast<size_t>(lx)];
	}

	bool Is_Cell_Passable_For_Crowd(int cx, int cy)
	{
		uint8_t const f = Static_Flags_At(cx, cy);
		if ((f & CELL_VOID) != 0u || (f & CELL_WALKABLE) == 0u || (f & CELL_CONTAM) != 0u) {
			return false;
		}
		Cell const where(cx, cy);
		if (!Map.Is_Valid(where)) {
			return false;
		}
		CellClass const & cell = Map[where];
		if (cell.Cell_Building() != nullptr) {
			return false;
		}
		if (cell.Overlay != OVERLAY_NONE) {
			if (Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE
				|| cell.Overlay == OVERLAY_VEINS || cell.Overlay == OVERLAY_VEINHOLE || cell.Overlay == OVERLAY_VEINHOLE_DUMMY) {
				return false;
			}
		}
		return true;
	}

	bool Building_Has_Active_Fire(BuildingClass const * b)
	{
		if (b == nullptr) {
			return false;
		}
		for (int i = 0; i < Anims.Count(); ++i) {
			AnimClass const * anim = Anims[i];
			if (anim == nullptr || !anim->IsActive || anim->IsInLimbo || anim->Class == nullptr) {
				continue;
			}
			if (anim->Class->Damage <= 0.0) {
				continue;
			}
			if (anim->xObject == b || anim->BuildingOwner == b) {
				return true;
			}
		}
		return false;
	}

	bool Building_Is_Valid_Shelter(BuildingClass const * b)
	{
		if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
			return false;
		}
		if (b->Class->IsInvisibleInGame || b->Class->IsWall) {
			return false;
		}
		if (Rule != nullptr && b->Get_Health_Ratio() <= Rule->ConditionYellow) {
			return false;
		}
		if (b->Cargo.How_Many() > 0) {
			return false;
		}
		if (Building_Has_Active_Fire(b)) {
			return false;
		}
		bool comm = false;
		bool subway = false;
		uint16_t const hub = CrowdMath::Building_Hub_Score(b->Class->IniName, b->Class->CanBeOccupied, b->Class->IsTechBuilding, comm, subway);
		return hub > 0u;
	}

	bool Find_Building_Door_Cell(BuildingClass const * b, float & door_x, float & door_y)
	{
		if (b == nullptr || b->Class == nullptr) {
			return false;
		}
		int const bw = std::max(1, static_cast<int>(b->Class->Width()));
		int const bh = std::max(1, static_cast<int>(b->Class->Height()));
		int const x0 = static_cast<int>(b->PositionCell.X);
		int const y0 = static_cast<int>(b->PositionCell.Y);

		int best_x = -1;
		int best_y = -1;
		int best_score = -1;

		for (int dy = -1; dy <= bh; ++dy) {
			for (int dx = -1; dx <= bw; ++dx) {
				if (dx >= 0 && dx < bw && dy >= 0 && dy < bh) {
					continue;
				}
				int const cx = x0 + dx;
				int const cy = y0 + dy;
				if (!Is_Cell_Passable_For_Crowd(cx, cy)) {
					continue;
				}
				uint8_t const f = Static_Flags_At(cx, cy);
				int score = 1;
				if ((f & CELL_SIDEWALK) != 0u) {
					score += 4;
				} else if ((f & CELL_ROAD) != 0u) {
					score += 2;
				}
				if (dy == bh || dx == bw) {
					score += 2;
				}
				if (score > best_score) {
					best_score = score;
					best_x = cx;
					best_y = cy;
				}
			}
		}
		if (best_x < 0) {
			return false;
		}
		door_x = static_cast<float>(best_x) + 0.5f;
		door_y = static_cast<float>(best_y) + 0.5f;
		return true;
	}

	ShelterSite * Find_Or_Add_Shelter(BuildingClass const * b, float door_x, float door_y, float weight, bool is_commercial, bool is_subway)
	{
		int const id = b->Fetch_ID();
		for (ShelterSite & s : _Map.Shelters) {
			if (s.BuildingID == id) {
				s.DoorX = door_x;
				s.DoorY = door_y;
				s.Weight = weight;
				s.IsCommercial = is_commercial;
				s.IsSubway = is_subway;
				s.LastSeenStamp = _Map.Stamp;
				return &s;
			}
		}
		if (static_cast<int>(_Map.Shelters.size()) >= MAX_SHELTER_SITES) {
			int victim = -1;
			uint32_t oldest = UINT32_MAX;
			for (int i = 0; i < static_cast<int>(_Map.Shelters.size()); ++i) {
				if (_Map.Shelters[i].Sheltered == 0u && _Map.Shelters[i].LastSeenStamp < oldest) {
					oldest = _Map.Shelters[i].LastSeenStamp;
					victim = i;
				}
			}
			if (victim < 0) {
				return nullptr;
			}
			ShelterSite & s = _Map.Shelters[victim];
			s = ShelterSite();
			s.BuildingID = id;
			s.DoorX = door_x;
			s.DoorY = door_y;
			s.Weight = weight;
			s.IsCommercial = is_commercial;
			s.IsSubway = is_subway;
			s.LastSeenStamp = _Map.Stamp;
			return &s;
		}
		ShelterSite s;
		s.BuildingID = id;
		s.DoorX = door_x;
		s.DoorY = door_y;
		s.Weight = weight;
		s.IsCommercial = is_commercial;
		s.IsSubway = is_subway;
		s.LastSeenStamp = _Map.Stamp;
		_Map.Shelters.push_back(s);
		return &_Map.Shelters.back();
	}

	BuildingClass const * Find_Building_By_ID(int id)
	{
		if (id < 0) {
			return nullptr;
		}
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b != nullptr && b->IsActive && !b->IsInLimbo && b->Fetch_ID() == id) {
				return b;
			}
		}
		return nullptr;
	}

	void Build_Urban_Map(void)
	{
		_Map = UrbanMap();
		_Map.Built = true;
		_Map.Name = (Scen != nullptr) ? Scen->ScenarioName : "";
		_Map.Area = Map.MapRect;
		_Map.Theater = static_cast<int>(LastTheater);

		int x0 = MAP_CELL_W;
		int y0 = MAP_CELL_H;
		int x1 = -1;
		int y1 = -1;
		for (int y = 0; y < MAP_CELL_H; ++y) {
			for (int x = 0; x < MAP_CELL_W; ++x) {
				if (!Map.Is_Valid(Cell(x, y))) {
					continue;
				}
				x0 = std::min(x0, x);
				y0 = std::min(y0, y);
				x1 = std::max(x1, x);
				y1 = std::max(y1, y);
			}
		}
		if (x1 < 0) {
			return;
		}

		_Map.X0 = x0;
		_Map.Y0 = y0;
		_Map.W = x1 - x0 + 1;
		_Map.H = y1 - y0 + 1;
		size_t const total = static_cast<size_t>(_Map.W) * static_cast<size_t>(_Map.H);
		_Map.Static.assign(total, CELL_VOID);

		for (int y = 0; y < _Map.H; ++y) {
			for (int x = 0; x < _Map.W; ++x) {
				Cell const where(_Map.X0 + x, _Map.Y0 + y);
				if (!Map.Is_Valid(where)) {
					continue;
				}
				CellClass const & cell = Map[where];
				size_t const idx = static_cast<size_t>(y) * static_cast<size_t>(_Map.W) + static_cast<size_t>(x);
				uint8_t flags = 0u;

				bool const is_rail = cell.Land_Type() == LAND_RAILROAD
					|| cell.Is_Overlay_Rail_Bridge()
					|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12);
				bool const blocked_ground = cell.Land_Type() == LAND_WATER
					|| cell.Land_Type() == LAND_ROCK
					|| cell.Land_Type() == LAND_WALL
					|| cell.Land_Type() == LAND_ICE
					|| is_rail
					|| cell.Is_Tile_Water()
					|| cell.Is_Tile_Cliff()
					|| cell.Is_Tile_Swamp();

				if (Is_Poisoned_Tile(cell) || cell.Is_Tile_Swamp()) {
					flags |= CELL_CONTAM;
				}

				if (!blocked_ground) {
					bool const is_pave = cell.Is_Tile_Pavement()
						|| cell.Is_Tile_Misc_Pavement()
						|| cell.Is_Tile_Footpath();
					bool const is_road = cell.Land_Type() == LAND_ROAD
						|| cell.Is_Tile_Paved_Road()
						|| cell.Is_Tile_Paved_Road_End()
						|| cell.Is_Tile_Paved_Road_Slope()
						|| cell.Is_Tile_Narrow_Road()
						|| cell.Is_Tile_Dirt_Road()
						|| cell.Is_Tile_Road_Median();

					if (is_pave) {
						flags |= CELL_WALKABLE | CELL_SIDEWALK;
					} else if (is_road) {
						flags |= CELL_WALKABLE | CELL_ROAD;
					}
				}
				_Map.Static[idx] = flags;
			}
		}

		for (int y = 0; y < _Map.H; ++y) {
			for (int x = 0; x < _Map.W; ++x) {
				size_t const idx = static_cast<size_t>(y) * static_cast<size_t>(_Map.W) + static_cast<size_t>(x);
				uint8_t const f = _Map.Static[idx];
				if ((f & (CELL_VOID | CELL_WALKABLE | CELL_CONTAM)) != 0u) {
					continue;
				}
				Cell const where(_Map.X0 + x, _Map.Y0 + y);
				if (!Map.Is_Valid(where)) {
					continue;
				}
				CellClass const & cell = Map[where];
				if (cell.Land_Type() != LAND_CLEAR && cell.Land_Type() != LAND_ROUGH) {
					continue;
				}
				if (cell.Ramp != 0
					|| cell.Is_Tile_Water()
					|| cell.Is_Tile_Cliff()
					|| cell.Is_Tile_Swamp()
					|| cell.Is_Overlay_Rail_Bridge()
					|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12)) {
					continue;
				}
				bool near_urban = false;
				for (int dy = -1; dy <= 1 && !near_urban; ++dy) {
					for (int dx = -1; dx <= 1 && !near_urban; ++dx) {
						if (dx == 0 && dy == 0) {
							continue;
						}
						int const nx = x + dx;
						int const ny = y + dy;
						if (nx < 0 || ny < 0 || nx >= _Map.W || ny >= _Map.H) {
							continue;
						}
						uint8_t const nf = _Map.Static[static_cast<size_t>(ny) * static_cast<size_t>(_Map.W) + static_cast<size_t>(nx)];
						if ((nf & (CELL_ROAD | CELL_SIDEWALK)) != 0u) {
							near_urban = true;
							break;
						}
						Cell const nb(_Map.X0 + nx, _Map.Y0 + ny);
						if (Map.Is_Valid(nb)) {
							BuildingClass const * b = Map[nb].Cell_Building();
							if (b != nullptr && b->Class != nullptr) {
								bool comm = false;
								bool subway = false;
								if (CrowdMath::Building_Hub_Score(b->Class->IniName, b->Class->CanBeOccupied, b->Class->IsTechBuilding, comm, subway) > 0u) {
									near_urban = true;
								}
							}
						}
					}
				}
				if (near_urban) {
					_Map.Static[idx] |= CELL_WALKABLE | CELL_SIDEWALK;
				}
			}
		}

		_Map.BW = (_Map.W + BLOCK_CELLS - 1) / BLOCK_CELLS;
		_Map.BH = (_Map.H + BLOCK_CELLS - 1) / BLOCK_CELLS;
		_Map.Blocks.assign(static_cast<size_t>(_Map.BW) * static_cast<size_t>(_Map.BH), WardBlock());
	}

	void Count_Block(int index)
	{
		if (index < 0 || index >= static_cast<int>(_Map.Blocks.size())) {
			return;
		}
		WardBlock & blk = _Map.Blocks[index];
		float const saved_heat = blk.Heat;
		float const saved_clear = blk.AllClearTimer;
		uint16_t const saved_sheltered = blk.ShelteredPeople;
		blk = WardBlock();
		blk.Heat = saved_heat;
		blk.AllClearTimer = saved_clear;
		blk.ShelteredPeople = saved_sheltered;
		blk.Stamp = _Map.Stamp;

		int const bx = (index % _Map.BW) * BLOCK_CELLS;
		int const by = (index / _Map.BW) * BLOCK_CELLS;
		int const x_end = std::min(bx + BLOCK_CELLS, _Map.W);
		int const y_end = std::min(by + BLOCK_CELLS, _Map.H);

		uint32_t spawn_seen = 0u;
		uint32_t hub_seen = 0u;
		int last_seen_bldg_id = -1;
		uint32_t zone_scores[CrowdMath::UZONE_COUNT] = {};

		for (int y = by; y < y_end; ++y) {
			for (int x = bx; x < x_end; ++x) {
				uint8_t const f = _Map.Static[static_cast<size_t>(y) * static_cast<size_t>(_Map.W) + static_cast<size_t>(x)];
				if ((f & CELL_VOID) != 0u) {
					continue;
				}
				int const cx = _Map.X0 + x;
				int const cy = _Map.Y0 + y;
				Cell const where(cx, cy);
				CellClass const & cell = Map[where];
				if (Map.Is_Shrouded_Apparent(cell.Cell_Coord())) {
					continue;
				}

				if ((f & CELL_CONTAM) != 0u) {
					++blk.Contamination;
				}
				if (cell.Overlay == OVERLAY_VEINHOLE || cell.Overlay == OVERLAY_VEINHOLE_DUMMY || cell.Overlay == OVERLAY_VEINS) {
					++blk.Contamination;
				} else if (cell.Overlay != OVERLAY_NONE && Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE) {
					++blk.Tiberium;
				}

				if ((f & CELL_SIDEWALK) != 0u) {
					++blk.Sidewalk;
				}
				if ((f & CELL_ROAD) != 0u) {
					++blk.Road;
				}
				if (Is_Cell_Passable_For_Crowd(cx, cy)) {
					++blk.Walkable;
					uint32_t const weight = ((f & CELL_SIDEWALK) != 0u) ? 3u : 1u;
					spawn_seen += weight;
					if (spawn_seen == weight || (CrowdMath::Hash_U32(static_cast<uint32_t>(cx * 73856093 ^ cy * 19349663)) % spawn_seen) < weight) {
						blk.SampleSpawnX = static_cast<float>(cx) + 0.5f;
						blk.SampleSpawnY = static_cast<float>(cy) + 0.5f;
					}
				}

				BuildingClass const * b = cell.Cell_Building();
				if (b != nullptr && b->Class != nullptr && b->Fetch_ID() != last_seen_bldg_id && b->IsActive && !b->IsInLimbo && b->Strength > 0) {
					last_seen_bldg_id = b->Fetch_ID();
					bool comm = false;
					bool subway = false;
					uint16_t const hub = CrowdMath::Building_Hub_Score(b->Class->IniName, b->Class->CanBeOccupied, b->Class->IsTechBuilding, comm, subway);
					if (hub > 0u) {
						CrowdMath::UrbanZone const bzone = CrowdMath::Classify_Building_Zone(b->Class->IniName, b->Class->IsHospital);
						zone_scores[bzone] += hub;
						blk.HubScore = static_cast<uint16_t>(std::min<int>(65000, static_cast<int>(blk.HubScore) + static_cast<int>(hub)));
						if (comm) {
							blk.CommercialScore = static_cast<uint16_t>(std::min<int>(65000, static_cast<int>(blk.CommercialScore) + static_cast<int>(hub)));
						}
						if (Building_Has_Active_Fire(b)) {
							++blk.ActiveFires;
						}
						if (Building_Is_Valid_Shelter(b)) {
							float door_x = 0.0f;
							float door_y = 0.0f;
							if (Find_Building_Door_Cell(b, door_x, door_y)) {
								++blk.ShelterCount;
								float const w = static_cast<float>(hub) * 0.4f;
								Find_Or_Add_Shelter(b, door_x, door_y, w, comm, subway);
								++hub_seen;
								if (hub_seen == 1u || subway || (CrowdMath::Hash_U32(static_cast<uint32_t>(b->Fetch_ID() * 2654435761u)) % hub_seen) == 0u) {
									blk.SampleHubX = door_x;
									blk.SampleHubY = door_y;
									blk.SampleShelterX = door_x;
									blk.SampleShelterY = door_y;
									blk.SampleShelterBuildingID = b->Fetch_ID();
								}
							}
						}
					}
				}
			}
		}

		uint32_t best_zscore = 0u;
		uint8_t best_zone = CrowdMath::UZONE_GENERAL;
		for (uint8_t z = 1u; z < CrowdMath::UZONE_COUNT; ++z) {
			// Municipal stations & specialty hubs carry extra local character weight so their immediate blocks spawn matching staff.
			uint32_t const mult = (z >= CrowdMath::UZONE_POSTAL) ? 2u : 1u;
			uint32_t const sc = zone_scores[z] * mult;
			if (sc > best_zscore) {
				best_zscore = sc;
				best_zone = z;
			}
		}
		blk.DominantZone = best_zone;

		if (CrowdMath::Block_Is_Urban_Viable(blk)) {
			_Map.HasUrbanPresence = true;
		}
	}

	void Ensure_Map_And_Refresh(std::vector<int> & visible_blocks)
	{
		visible_blocks.clear();
		if (TacticalMap == nullptr || Scen == nullptr) {
			return;
		}
		Rect const & area = Map.MapRect;
		if (!_Map.Built || _Map.Theater != static_cast<int>(LastTheater)
			|| _Map.Area.X != area.X || _Map.Area.Y != area.Y
			|| _Map.Area.Width != area.Width || _Map.Area.Height != area.Height
			|| _Map.Name != Scen->ScenarioName) {
			Build_Urban_Map();
		}
		if (_Map.Blocks.empty()) {
			return;
		}
		++_Map.Stamp;

		Rect const shown = Camera_Zoom_Shown_Rect();
		int const max_vx = std::max(0, TacticalRect.Width - 1);
		int const max_vy = std::max(0, TacticalRect.Height - 1);
		int const vx0 = std::clamp(shown.X - TacticalRect.X, 0, max_vx);
		int const vy0 = std::clamp(shown.Y - TacticalRect.Y, 0, max_vy);
		int const vx1 = std::clamp(shown.X - TacticalRect.X + shown.Width - 1, vx0, max_vx);
		int const vy1 = std::clamp(shown.Y - TacticalRect.Y + shown.Height - 1, vy0, max_vy);
		Point2D const samples[5] = {
			Point2D(vx0, vy0), Point2D(vx1, vy0),
			Point2D(vx0, vy1), Point2D(vx1, vy1),
			Point2D((vx0 + vx1) / 2, (vy0 + vy1) / 2)
		};

		int cmin_x = MAP_CELL_W;
		int cmin_y = MAP_CELL_H;
		int cmax_x = -1;
		int cmax_y = -1;
		for (Point2D const & pt : samples) {
			Coord const c = TacticalMap->Pixel_To_Coord(pt);
			Cell const cell = c.As_Cell();
			cmin_x = std::min(cmin_x, static_cast<int>(cell.X));
			cmin_y = std::min(cmin_y, static_cast<int>(cell.Y));
			cmax_x = std::max(cmax_x, static_cast<int>(cell.X));
			cmax_y = std::max(cmax_y, static_cast<int>(cell.Y));
		}
		if (cmax_x < 0) {
			return;
		}

		int const bx0 = std::clamp((cmin_x - _Map.X0) / BLOCK_CELLS - 1, 0, _Map.BW - 1);
		int const by0 = std::clamp((cmin_y - _Map.Y0) / BLOCK_CELLS - 1, 0, _Map.BH - 1);
		int const bx1 = std::clamp((cmax_x - _Map.X0) / BLOCK_CELLS + 1, 0, _Map.BW - 1);
		int const by1 = std::clamp((cmax_y - _Map.Y0) / BLOCK_CELLS + 1, 0, _Map.BH - 1);
		_Map.VisMinX = cmin_x - BLOCK_CELLS;
		_Map.VisMinY = cmin_y - BLOCK_CELLS;
		_Map.VisMaxX = cmax_x + BLOCK_CELLS;
		_Map.VisMaxY = cmax_y + BLOCK_CELLS;

		int refreshed = 0;
		for (int by = by0; by <= by1; ++by) {
			for (int bx = bx0; bx <= bx1; ++bx) {
				int const idx = by * _Map.BW + bx;
				visible_blocks.push_back(idx);
				WardBlock const & blk = _Map.Blocks[idx];
				if (refreshed < REFRESH_BLOCKS_PER_FRAME && (blk.Stamp == 0u || (_Map.Stamp - blk.Stamp) >= 30u)) {
					Count_Block(idx);
					++refreshed;
				}
			}
		}
	}

	EnvironmentState Sample_Environment(void)
	{
		EnvironmentState env;
		DaylightLookType look;
		IonStormClass::Render_Daylight_Look(look);
		float wet = 0.0f, rain = 0.0f, snow = 0.0f, dust = 0.0f;
		IonStormClass::Render_Surface_State(wet, rain, snow, dust);

		env.Env = IonStormClass::Render_Env();
		env.IsSnowTheater = (LastTheater == THEATER_SNOW);
		env.IsUrbanTheater = (env.Env >= 6);
		env.IsMutated = IonStormClass::Render_Is_Mutated();
		env.Hour = look.Hour;
		env.Moon = look.Moon;
		env.Rain = std::max(rain, static_cast<float>(IonStormClass::Sim_Rain_Level()) / 1024.0f);
		env.Snow = snow;
		env.Dust = std::max(dust, IonStormClass::Render_Dust_Level());
		env.WindStorm = IonStormClass::Render_Wind_Storm();
		env.IonLevel = IonStormClass::Render_Ion_Storm();
		env.IonActive = IonStormClass::Is_Ion_Storm_Active();
		env.IonWarning = (IonStormClass::Sim_Ion_Warning_Frames() > 0) || IonStormClass::Render_Ion_Approaching();
		env.Zoom = Camera_Zoom();
		env.ReduceFlashes = AccessOptions.ReduceFlashes != 0;
		env.Density = static_cast<CrowdMath::DensitySetting>(std::clamp(Options.CrowdDensity, 0, 3));
		env.Mode = static_cast<CrowdMath::ModeOverride>(std::clamp(IonStormClass::Render_Crowds_Mode(), 0, 3));
		if (Session.Type != GAME_NORMAL && !Session.Options.UrbanCivilians) {
			env.Mode = CrowdMath::MODE_NONE;
		}
		return env;
	}

	int Allocate_Slot(bool allow_replace_corpse)
	{
		for (int i = 0; i < MAX_PEDESTRIANS; ++i) {
			if (!_Peds[i].Active) {
				return i;
			}
		}
		if (allow_replace_corpse) {
			int oldest_idx = -1;
			float oldest_age = -1.0f;
			for (int i = 0; i < MAX_PEDESTRIANS; ++i) {
				if (_Peds[i].State == CrowdMath::STATE_CORPSE && _Peds[i].Age > oldest_age) {
					oldest_age = _Peds[i].Age;
					oldest_idx = i;
				}
			}
			if (oldest_idx >= 0) {
				return oldest_idx;
			}
		}
		return -1;
	}

	bool Pick_Best_Shelter(float ped_x, float ped_y, float threat_x, float threat_y, float & out_x, float & out_y, int & out_id)
	{
		float best_score = -999.0f;
		int best_idx = -1;
		for (int i = 0; i < static_cast<int>(_Map.Shelters.size()); ++i) {
			ShelterSite const & s = _Map.Shelters[i];
			if (s.BuildingID < 0) {
				continue;
			}
			float const sc = CrowdMath::Score_Shelter(ped_x, ped_y, threat_x, threat_y, s.DoorX, s.DoorY, s.Weight, s.IsSubway);
			if (sc > best_score) {
				best_score = sc;
				best_idx = i;
			}
		}
		if (best_idx < 0 || best_score < -10.0f) {
			return false;
		}
		out_x = _Map.Shelters[best_idx].DoorX;
		out_y = _Map.Shelters[best_idx].DoorY;
		out_id = _Map.Shelters[best_idx].BuildingID;
		return true;
	}

	bool Pick_Calm_Destination(float from_x, float from_y, float & out_x, float & out_y)
	{
		int const cx0 = static_cast<int>(std::floor(from_x));
		int const cy0 = static_cast<int>(std::floor(from_y));

		float best_x = from_x;
		float best_y = from_y;
		int best_score = -1;
		for (int attempt = 0; attempt < 6; ++attempt) {
			float const ang = Next_Rand() * CrowdMath::TWO_PI;
			float const dist = Rand_Range(4.0f, 10.0f);
			int const tx = cx0 + static_cast<int>(std::lround(std::cos(ang) * dist));
			int const ty = cy0 + static_cast<int>(std::lround(std::sin(ang) * dist));
			if (!Is_Cell_Passable_For_Crowd(tx, ty)) {
				continue;
			}
			int const bx = (tx - _Map.X0) / BLOCK_CELLS;
			int const by = (ty - _Map.Y0) / BLOCK_CELLS;
			if (bx < 0 || by < 0 || bx >= _Map.BW || by >= _Map.BH) {
				continue;
			}
			WardBlock const & blk = _Map.Blocks[by * _Map.BW + bx];
			if (blk.Heat >= 0.25f || blk.ActiveFires > 0u) {
				continue;
			}
			uint8_t const f = Static_Flags_At(tx, ty);
			int const score = ((f & CELL_SIDEWALK) != 0u ? 4 : 1) + (blk.HubScore > 0u ? 2 : 0);
			if (score > best_score) {
				best_score = score;
				best_x = static_cast<float>(tx) + Rand_Range(0.22f, 0.78f);
				best_y = static_cast<float>(ty) + Rand_Range(0.22f, 0.78f);
			}
		}
		if (best_score < 0) {
			return false;
		}
		out_x = best_x;
		out_y = best_y;
		return true;
	}

	bool Check_Crosswalk_Signal_Wait(float next_x, float next_y, double now_s, ActorState state)
	{
		if (state != CrowdMath::STATE_CALM && state != CrowdMath::STATE_CROSSWALK_WAIT) {
			return false;
		}
		int const cx = static_cast<int>(std::floor(next_x));
		int const cy = static_cast<int>(std::floor(next_y));
		{
			std::vector<Cell> warned;
			RailTraffic::Collect_Warning_Crossings(warned);
			for (Cell const & wc : warned) {
				if (std::max(std::abs(cx - static_cast<int>(wc.X)), std::abs(cy - static_cast<int>(wc.Y))) <= 1) {
					return true;
				}
			}
		}
		if ((Static_Flags_At(cx, cy) & CELL_ROAD) == 0u) {
			return false;
		}
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				Cell const where(cx + dx, cy + dy);
				if (!Map.Is_Valid(where)) {
					continue;
				}
				TerrainClass const * t = Map[where].Cell_Terrain();
				if (t == nullptr || t->Class == nullptr || !t->Class->Has_Traffic_Signal()) {
					continue;
				}
				TrafficSignal::Mode const mode = t->Class->TrafficSignalMode;
				if (!TrafficSignal::Is_Active_Mode(mode)) {
					continue;
				}
				bool const is_ped = (mode == TrafficSignal::Mode::BC_PED_EW || mode == TrafficSignal::Mode::BC_PED_NS);
				bool const is_cycle = (mode == TrafficSignal::Mode::CYCLE_EW || mode == TrafficSignal::Mode::CYCLE_NS);
				if (!is_ped && !is_cycle) {
					continue;
				}
				int const frames = is_ped ? 6 : 4;
				int const frame = TrafficSignal::Frame_Of(mode, now_s, static_cast<int>(where.X), static_cast<int>(where.Y), frames, false, 1.0f);
				return CrowdMath::Crosswalk_Must_Wait(frame, is_ped, state);
			}
		}
		return false;
	}

	void Send_To_Flee(Pedestrian & p, float threat_x, float threat_y, bool immediate_sprint)
	{
		if (p.State == CrowdMath::STATE_DYING || p.State == CrowdMath::STATE_CORPSE || p.State == CrowdMath::STATE_SHELTERING) {
			return;
		}
		p.ThreatX = threat_x;
		p.ThreatY = threat_y;
		p.ShelterBuildingID = -1;
		float sx = 0.0f;
		float sy = 0.0f;
		int sid = -1;
		if (Pick_Best_Shelter(p.X, p.Y, threat_x, threat_y, sx, sy, sid)) {
			p.GoalX = sx;
			p.GoalY = sy;
			p.ShelterBuildingID = sid;
		} else {
			float dx = p.X - threat_x;
			float dy = p.Y - threat_y;
			float const len = std::hypot(dx, dy);
			if (len < 0.05f) {
				float const ang = p.Seed * CrowdMath::TWO_PI;
				dx = std::cos(ang);
				dy = std::sin(ang);
			} else {
				dx /= len;
				dy /= len;
			}
			p.GoalX = p.X + dx * 9.0f;
			p.GoalY = p.Y + dy * 9.0f;
		}
		if (immediate_sprint) {
			p.State = CrowdMath::STATE_FLEE;
			p.StateTimer = 0.0f;
			p.StateDuration = Rand_Range(7.0f, 11.0f);
		} else if (p.State != CrowdMath::STATE_FLEE) {
			p.State = CrowdMath::STATE_STARTLED;
			p.StateTimer = 0.0f;
			p.StateDuration = Rand_Range(0.20f, 0.48f);
		}
	}

	void Spawn_Pedestrian(WardBlock & blk, EnvironmentState const & env, bool emerging_from_shelter, float custom_x = 0.0f, float custom_y = 0.0f, bool panicked = false, float threat_x = 0.0f, float threat_y = 0.0f)
	{
		int const slot = Allocate_Slot(panicked);
		if (slot < 0) {
			return;
		}

		float sx = custom_x;
		float sy = custom_y;
		if (!panicked && (custom_x <= 0.0f && custom_y <= 0.0f)) {
			if (emerging_from_shelter && blk.SampleShelterX > 0.0f) {
				sx = blk.SampleShelterX + Rand_Range(-0.30f, 0.30f);
				sy = blk.SampleShelterY + Rand_Range(-0.30f, 0.30f);
			} else if (blk.SampleHubX > 0.0f && Next_Rand() < 0.60f) {
				sx = blk.SampleHubX + Rand_Range(-0.45f, 0.45f);
				sy = blk.SampleHubY + Rand_Range(-0.45f, 0.45f);
			} else if (blk.SampleSpawnX > 0.0f) {
				sx = blk.SampleSpawnX + Rand_Range(-0.32f, 0.32f);
				sy = blk.SampleSpawnY + Rand_Range(-0.32f, 0.32f);
			} else {
				return;
			}
		}

		Coord const sc = Cell_Float_To_Coord(sx, sy, 0.0f);
		if (!Is_Crowd_Visible(sc)) {
			return;
		}

		Pedestrian & p = _Peds[slot];
		p = Pedestrian();
		p.Active = true;
		p.X = sx;
		p.Y = sy;
		p.SeedU = Next_U32();
		p.Seed = CrowdMath::Hash_Float(p.SeedU);
		if (_HasTokyoPersonas) {
			int const dark_1024 = std::clamp(static_cast<int>(env.Moon * 1024.0f), 0, 1024);
			CrowdMath::TokyoPersona const persona = CrowdMath::Pick_Tokyo_Persona(
				static_cast<CrowdMath::UrbanZone>(blk.DominantZone), dark_1024, p.SeedU);
			p.ArchetypeIdx = static_cast<uint8_t>(persona);
			p.ColorSlot = CrowdMath::Tokyo_Muted_Color_Slot(p.SeedU);
		} else {
			p.ArchetypeIdx = _CivTypes.empty()
				? 0u
				: static_cast<uint8_t>(CrowdMath::Hash_U32(p.SeedU ^ 0x43495631u) % static_cast<uint32_t>(_CivTypes.size()));
			p.ColorSlot = static_cast<uint8_t>(CivilianPaint::Colour_Slot(static_cast<int>(p.SeedU & 0x7FFFFFFFu)));
		}
		p.HeightPx = Rand_Range(15.0f, 17.5f);
		p.Speed = Rand_Range(0.74f, 1.02f);
		p.StridePhase = p.Seed * CrowdMath::TWO_PI;
		p.Life = Rand_Range(28.0f, 52.0f);
		bool const persona_umb = !_HasTokyoPersonas
			|| CrowdMath::Persona_Uses_Umbrella(static_cast<CrowdMath::TokyoPersona>(p.ArchetypeIdx % CrowdMath::TPERS_COUNT));
		p.HasUmbrella = persona_umb && CrowdMath::Should_Carry_Umbrella(env, CrowdMath::Hash_Float(p.SeedU ^ 0xA1B2C3D4u));
		p.ShroudFade = 1.0f;

		if (panicked) {
			Send_To_Flee(p, threat_x, threat_y, true);
			return;
		}

		p.State = CrowdMath::STATE_CALM;
		if (!Pick_Calm_Destination(p.X, p.Y, p.GoalX, p.GoalY)) {
			p.GoalX = p.X + Rand_Range(-3.0f, 3.0f);
			p.GoalY = p.Y + Rand_Range(-3.0f, 3.0f);
		}
		if (emerging_from_shelter && blk.ShelteredPeople > 0u) {
			--blk.ShelteredPeople;
		}
	}

	void Check_Shelter_Evictions(EnvironmentState const & env)
	{
		for (int i = static_cast<int>(_Map.Shelters.size()) - 1; i >= 0; --i) {
			ShelterSite & s = _Map.Shelters[i];
			BuildingClass const * b = Find_Building_By_ID(s.BuildingID);
			if (Building_Is_Valid_Shelter(b)) {
				continue;
			}
			int const evict_count = std::min<int>(static_cast<int>(s.Sheltered), 6);
			if (evict_count > 0) {
				float tx = s.DoorX;
				float ty = s.DoorY;
				if (b != nullptr) {
					Coord const bc = b->Center_Coord();
					tx = static_cast<float>(bc.X) / static_cast<float>(CELL_LEPTON_W);
					ty = static_cast<float>(bc.Y) / static_cast<float>(CELL_LEPTON_H);
				}
				int const bx = std::clamp((static_cast<int>(std::floor(s.DoorX)) - _Map.X0) / BLOCK_CELLS, 0, std::max(0, _Map.BW - 1));
				int const by = std::clamp((static_cast<int>(std::floor(s.DoorY)) - _Map.Y0) / BLOCK_CELLS, 0, std::max(0, _Map.BH - 1));
				WardBlock & blk = _Map.Blocks[by * _Map.BW + bx];
				blk.ShelteredPeople = (blk.ShelteredPeople > s.Sheltered) ? static_cast<uint16_t>(blk.ShelteredPeople - s.Sheltered) : 0u;
				for (int k = 0; k < evict_count; ++k) {
					float const ox = s.DoorX + Rand_Range(-0.35f, 0.35f);
					float const oy = s.DoorY + Rand_Range(-0.35f, 0.35f);
					Spawn_Pedestrian(blk, env, false, ox, oy, true, tx, ty);
				}
			}
			_Map.Shelters.erase(_Map.Shelters.begin() + i);
		}
	}

	void Gather_Visible_Crushers(std::vector<CrusherSample> & out)
	{
		out.clear();
		for (int i = 0; i < Units.Count() && static_cast<int>(out.size()) < MAX_VISIBLE_CRUSHERS; ++i) {
			UnitClass * u = Units[i];
			if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == nullptr) {
				continue;
			}
			if (!(u->Class->IsCrusher || u->Has_Ability(ABILITY_CRUSHER))) {
				continue;
			}
			if (u->Locomotion == nullptr || !u->Locomotion->Is_Moving()) {
				continue;
			}
			if (u->Cloak != UNCLOAKED) {
				continue;
			}
			if (MainWindow && !Debug_Map && u->Visual_Character() == VISUAL_HIDDEN) {
				continue;
			}
			if (!Is_Crowd_Visible(u->PositionCoord)) {
				continue;
			}
			CrusherSample cs;
			cs.X = static_cast<float>(u->PositionCoord.X) / static_cast<float>(CELL_LEPTON_W);
			cs.Y = static_cast<float>(u->PositionCoord.Y) / static_cast<float>(CELL_LEPTON_H);
			FacingType const dir8 = u->PrimaryFacing.Current().As_Dir8();
			static constexpr float DX8[8] = { 0.0f, 0.707f, 1.0f, 0.707f, 0.0f, -0.707f, -1.0f, -0.707f };
			static constexpr float DY8[8] = { -1.0f, -0.707f, 0.0f, 0.707f, 1.0f, 0.707f, 0.0f, -0.707f };
			int const d_idx = std::clamp(static_cast<int>(dir8), 0, 7);
			cs.Vx = DX8[d_idx];
			cs.Vy = DY8[d_idx];
			cs.CrushRadius = 0.54f;
			cs.DodgeRadius = 1.95f;
			out.push_back(cs);
		}
	}

	void Process_Crushers(std::vector<CrusherSample> const & crushers, double now_s)
	{
		if (crushers.empty()) {
			return;
		}
		for (Pedestrian & p : _Peds) {
			if (!p.Active || p.State == CrowdMath::STATE_DYING || p.State == CrowdMath::STATE_CORPSE || p.State == CrowdMath::STATE_SHELTERING) {
				continue;
			}
			for (CrusherSample const & c : crushers) {
				CrowdMath::CrusherOutcome const res = CrowdMath::Evaluate_Crusher(p.X, p.Y, c.X, c.Y, c.Vx, c.Vy, c.CrushRadius, c.DodgeRadius);
				if (res.Kind == CrowdMath::CRUSHER_SQUISH) {
					p.State = CrowdMath::STATE_CORPSE;
					p.Death = CrowdMath::DEATH_SQUISH;
					p.Age = 0.0f;
					p.Life = Rand_Range(6.5f, 9.5f);
					p.Vx = 0.0f;
					p.Vy = 0.0f;
					p.Alt = 0.0f;
					p.HasUmbrella = false;
					Play_Death_Sfx(Cell_Float_To_Coord(p.X, p.Y, 0.0f), true, now_s);
					break;
				}
				if (res.Kind == CrowdMath::CRUSHER_DODGE) {
					p.State = CrowdMath::STATE_FLEE;
					p.ThreatX = c.X;
					p.ThreatY = c.Y;
					p.GoalX = p.X + res.DodgeX * 2.4f;
					p.GoalY = p.Y + res.DodgeY * 2.4f;
					p.ShelterBuildingID = -1;
					p.StateTimer = 0.0f;
					p.StateDuration = 2.0f;
					break;
				}
			}
		}
	}

	void Update_Pedestrian(Pedestrian & p, EnvironmentState const & env, float dt_s, double now_s)
	{
		p.Age += dt_s;

		if (p.State == CrowdMath::STATE_CORPSE) {
			if (p.Age >= p.Life) {
				p.Active = false;
			}
			return;
		}

		if (p.State == CrowdMath::STATE_DYING) {
			p.StateTimer += dt_s;
			if (p.Death == CrowdMath::DEATH_FLING) {
				p.X += p.Vx * dt_s;
				p.Y += p.Vy * dt_s;
				p.Alt += p.Vz * dt_s;
				p.Vz -= 1150.0f * dt_s;
				if (p.Alt <= 0.0f) {
					p.Alt = 0.0f;
					p.Vx = 0.0f;
					p.Vy = 0.0f;
					p.State = CrowdMath::STATE_CORPSE;
					p.Age = 0.0f;
					p.Life = Rand_Range(7.0f, 10.5f);
				}
				return;
			}
			if (p.Death == CrowdMath::DEATH_BURN) {
				float const steer = std::sin(p.Age * 5.0f + p.Seed * 19.0f) * 0.45f;
				float const spd = 1.65f;
				float const nx = p.X + (p.FacingX * std::cos(steer) - p.FacingY * std::sin(steer)) * spd * dt_s;
				float const ny = p.Y + (p.FacingX * std::sin(steer) + p.FacingY * std::cos(steer)) * spd * dt_s;
				if (Is_Cell_Passable_For_Crowd(static_cast<int>(std::floor(nx)), static_cast<int>(std::floor(ny)))) {
					p.X = nx;
					p.Y = ny;
				}
				p.StridePhase += dt_s * 14.0f;
			}
			if (p.StateTimer >= p.StateDuration) {
				p.State = CrowdMath::STATE_CORPSE;
				p.Age = 0.0f;
				p.Life = Rand_Range(6.5f, 10.0f);
			}
			return;
		}

		if (p.State == CrowdMath::STATE_SHELTERING) {
			p.StateTimer += dt_s;
			if (p.StateTimer >= p.StateDuration) {
				if (p.ShelterBuildingID >= 0) {
					for (ShelterSite & s : _Map.Shelters) {
						if (s.BuildingID == p.ShelterBuildingID) {
							s.Sheltered = static_cast<uint16_t>(std::min<int>(32, static_cast<int>(s.Sheltered) + 1));
							break;
						}
					}
					int const bx = std::clamp((static_cast<int>(std::floor(p.X)) - _Map.X0) / BLOCK_CELLS, 0, std::max(0, _Map.BW - 1));
					int const by = std::clamp((static_cast<int>(std::floor(p.Y)) - _Map.Y0) / BLOCK_CELLS, 0, std::max(0, _Map.BH - 1));
					WardBlock & blk = _Map.Blocks[by * _Map.BW + bx];
					blk.ShelteredPeople = static_cast<uint16_t>(std::min<int>(48, static_cast<int>(blk.ShelteredPeople) + 1));
				}
				p.Active = false;
			}
			return;
		}

		if (p.Age >= p.Life && p.State == CrowdMath::STATE_CALM) {
			p.Active = false;
			return;
		}

		if (p.State == CrowdMath::STATE_STARTLED) {
			p.StateTimer += dt_s;
			if (p.StateTimer >= p.StateDuration) {
				p.State = CrowdMath::STATE_FLEE;
				p.StateTimer = 0.0f;
				p.StateDuration = Rand_Range(6.5f, 11.0f);
			}
			return;
		}

		if (p.State == CrowdMath::STATE_CROSSWALK_WAIT) {
			p.StateTimer += dt_s;
			if (p.StateTimer >= 8.0f || !Check_Crosswalk_Signal_Wait(p.GoalX, p.GoalY, now_s, p.State)) {
				p.State = CrowdMath::STATE_CALM;
				p.StateTimer = 0.0f;
			}
			return;
		}

		float const dx = p.GoalX - p.X;
		float const dy = p.GoalY - p.Y;
		float const dist = std::hypot(dx, dy);

		if (p.State == CrowdMath::STATE_FLEE) {
			p.StateTimer += dt_s;
			if (p.ShelterBuildingID >= 0 && dist < 0.72f) {
				p.State = CrowdMath::STATE_SHELTERING;
				p.StateTimer = 0.0f;
				p.StateDuration = 0.32f;
				return;
			}
			if (dist < 0.55f || p.StateTimer >= p.StateDuration) {
				if (CrowdMath::Is_Ion_Danger(env)) {
					// Never relax back onto open streets before or during an ion storm: duck into cover/indoors.
					p.State = CrowdMath::STATE_SHELTERING;
					p.StateTimer = 0.0f;
					p.StateDuration = 0.50f;
					return;
				}
				int const bx = std::clamp((static_cast<int>(std::floor(p.X)) - _Map.X0) / BLOCK_CELLS, 0, std::max(0, _Map.BW - 1));
				int const by = std::clamp((static_cast<int>(std::floor(p.Y)) - _Map.Y0) / BLOCK_CELLS, 0, std::max(0, _Map.BH - 1));
				if (_Map.Blocks[by * _Map.BW + bx].Heat > 0.25f) {
					Send_To_Flee(p, p.ThreatX, p.ThreatY, true);
				} else {
					p.State = CrowdMath::STATE_CALM;
					p.ShelterBuildingID = -1;
					Pick_Calm_Destination(p.X, p.Y, p.GoalX, p.GoalY);
				}
				return;
			}
		} else if (dist < 0.45f) {
			if (!Pick_Calm_Destination(p.X, p.Y, p.GoalX, p.GoalY)) {
				p.Active = false;
				return;
			}
			return;
		}

		float const ux = dx / std::max(dist, 1.0e-3f);
		float const uy = dy / std::max(dist, 1.0e-3f);
		p.FacingX = ux;
		p.FacingY = uy;

		float spd = p.Speed;
		if (p.State == CrowdMath::STATE_FLEE) {
			spd *= (env.IonActive || env.IonLevel >= 0.35f) ? 2.15f : 1.85f;
		} else if (env.Rain > 0.12f) {
			spd *= 1.18f;
		}

		float const nx = p.X + ux * spd * dt_s;
		float const ny = p.Y + uy * spd * dt_s;

		if (p.State == CrowdMath::STATE_CALM) {
			int const cur_cx = static_cast<int>(std::floor(p.X));
			int const cur_cy = static_cast<int>(std::floor(p.Y));
			int const nxt_cx = static_cast<int>(std::floor(nx));
			int const nxt_cy = static_cast<int>(std::floor(ny));
			if ((cur_cx != nxt_cx || cur_cy != nxt_cy)
				&& (Static_Flags_At(cur_cx, cur_cy) & CELL_ROAD) == 0u
				&& Check_Crosswalk_Signal_Wait(nx, ny, now_s, p.State)) {
				p.State = CrowdMath::STATE_CROSSWALK_WAIT;
				p.StateTimer = 0.0f;
				return;
			}
		}

		if (Is_Cell_Passable_For_Crowd(static_cast<int>(std::floor(nx)), static_cast<int>(std::floor(ny)))) {
			p.X = nx;
			p.Y = ny;
			p.Vx = ux * spd;
			p.Vy = uy * spd;
			p.StridePhase += dt_s * (p.State == CrowdMath::STATE_FLEE ? 13.5f : 7.8f);
		} else {
			bool moved = false;
			if (Is_Cell_Passable_For_Crowd(static_cast<int>(std::floor(nx)), static_cast<int>(std::floor(p.Y)))) {
				p.X = nx;
				moved = true;
			} else if (Is_Cell_Passable_For_Crowd(static_cast<int>(std::floor(p.X)), static_cast<int>(std::floor(ny)))) {
				p.Y = ny;
				moved = true;
			}
			if (moved) {
				p.StridePhase += dt_s * 7.5f;
			} else if (p.State == CrowdMath::STATE_FLEE && p.ShelterBuildingID >= 0 && dist < 1.35f) {
				p.State = CrowdMath::STATE_SHELTERING;
				p.StateTimer = 0.0f;
				p.StateDuration = 0.30f;
			} else if (!Pick_Calm_Destination(p.X, p.Y, p.GoalX, p.GoalY)) {
				p.Active = false;
			}
		}

		bool const allow_umb = !_HasTokyoPersonas
			|| CrowdMath::Persona_Uses_Umbrella(static_cast<CrowdMath::TokyoPersona>(p.ArchetypeIdx % CrowdMath::TPERS_COUNT));
		p.HasUmbrella = allow_umb
			&& (p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT)
			&& CrowdMath::Should_Carry_Umbrella(env, CrowdMath::Hash_Float(p.SeedU ^ 0xA1B2C3D4u));
	}

	bool Pick_Block_Walkable_Point(int block_idx, float & out_x, float & out_y)
	{
		if (block_idx < 0 || block_idx >= static_cast<int>(_Map.Blocks.size())) {
			return false;
		}
		int const bx = (block_idx % _Map.BW) * BLOCK_CELLS;
		int const by = (block_idx / _Map.BW) * BLOCK_CELLS;
		int const x_end = std::min(bx + BLOCK_CELLS, _Map.W);
		int const y_end = std::min(by + BLOCK_CELLS, _Map.H);
		if (x_end <= bx || y_end <= by) {
			return false;
		}
		int const w = x_end - bx;
		int const h = y_end - by;
		int best_x = -1;
		int best_y = -1;
		int best_pri = -1;
		for (int attempt = 0; attempt < 10; ++attempt) {
			int const cx = _Map.X0 + bx + static_cast<int>(Next_U32() % static_cast<uint32_t>(w));
			int const cy = _Map.Y0 + by + static_cast<int>(Next_U32() % static_cast<uint32_t>(h));
			if (!Is_Cell_Passable_For_Crowd(cx, cy)) {
				continue;
			}
			int const pri = ((Static_Flags_At(cx, cy) & CELL_SIDEWALK) != 0u) ? 2 : 1;
			if (pri > best_pri) {
				best_pri = pri;
				best_x = cx;
				best_y = cy;
				if (pri == 2) {
					break;
				}
			}
		}
		if (best_x < 0) {
			return false;
		}
		out_x = static_cast<float>(best_x) + Rand_Range(0.18f, 0.82f);
		out_y = static_cast<float>(best_y) + Rand_Range(0.18f, 0.82f);
		return true;
	}

	void Spawn_Tick(EnvironmentState const & env, std::vector<int> const & visible_blocks, float dt_s)
	{
		if (visible_blocks.empty() || CrowdMath::Is_Ion_Danger(env)) {
			return;
		}
		int base_cap = CrowdMath::Target_Cap(env.Density, env.Mode);
		if (RoadTraffic::Is_Active()) {
			base_cap = (base_cap * RoadTrafficMath::Alert_Cap_Percent(RoadTraffic::Civic_Alert_Level())) / 100;
		}
		int const cap = std::max(0, base_cap - SimCrowd::Live_Count_In_View());
		if (cap <= 0) {
			return;
		}

		int live_count = 0;
		int in_view_count = 0;
		for (Pedestrian & p : _Peds) {
			if (!p.Active) {
				continue;
			}
			bool const in_vis = (p.X >= static_cast<float>(_Map.VisMinX) && p.X <= static_cast<float>(_Map.VisMaxX)
				&& p.Y >= static_cast<float>(_Map.VisMinY) && p.Y <= static_cast<float>(_Map.VisMaxY));
			if (!in_vis && p.State == CrowdMath::STATE_CALM) {
				p.Active = false;
				continue;
			}
			if (p.State != CrowdMath::STATE_CORPSE) {
				++live_count;
				if (in_vis) {
					++in_view_count;
				}
			}
		}
		if (live_count >= cap) {
			return;
		}

		_SpawnTimer -= dt_s;
		if (_SpawnTimer > 0.0f) {
			return;
		}

		bool const fast_fill = in_view_count < (cap / 2);
		int const burst = fast_fill ? 6 : 2;
		_SpawnTimer = fast_fill ? 0.08f : 0.25f;

		int const n_vis = static_cast<int>(visible_blocks.size());
		for (int b_i = 0; b_i < burst && live_count < cap; ++b_i) {
			int best_idx = -1;
			float best_w = 0.0f;
			int const start = static_cast<int>(Next_U32() % static_cast<uint32_t>(n_vis));
			for (int probe = 0; probe < std::min(6, n_vis); ++probe) {
				int const idx = visible_blocks[(start + probe) % n_vis];
				float const w = CrowdMath::Block_Spawn_Weight(_Map.Blocks[idx], env);
				if (w > best_w) {
					best_w = w;
					best_idx = idx;
				}
			}
			if (best_idx < 0 || best_w <= 0.02f) {
				break;
			}
			WardBlock & blk = _Map.Blocks[best_idx];
			bool const re_emerge = blk.ShelteredPeople > 0u && blk.AllClearTimer >= 40.0f;
			float sx = 0.0f;
			float sy = 0.0f;
			if (!re_emerge && Pick_Block_Walkable_Point(best_idx, sx, sy)) {
				Spawn_Pedestrian(blk, env, false, sx, sy, false);
			} else {
				Spawn_Pedestrian(blk, env, re_emerge);
			}
			++live_count;
		}
	}

	void Enforce_Ion_Evacuation(EnvironmentState const & env)
	{
		bool const full_storm = env.IonActive || env.IonLevel >= 0.35f;
		for (Pedestrian & p : _Peds) {
			if (!p.Active || p.State == CrowdMath::STATE_DYING || p.State == CrowdMath::STATE_CORPSE || p.State == CrowdMath::STATE_SHELTERING) {
				continue;
			}
			p.HasUmbrella = false;
			if (p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT || p.State == CrowdMath::STATE_STARTLED) {
				// Sprint straight into the nearest intact shelter door (or duck off-street if none is close).
				float sx = 0.0f;
				float sy = 0.0f;
				int sid = -1;
				if (Pick_Best_Shelter(p.X, p.Y, p.X, p.Y, sx, sy, sid)) {
					p.GoalX = sx;
					p.GoalY = sy;
					p.ShelterBuildingID = sid;
					p.State = CrowdMath::STATE_FLEE;
					p.StateTimer = 0.0f;
					p.StateDuration = full_storm ? Rand_Range(2.2f, 3.8f) : Rand_Range(6.5f, 10.5f);
				} else if (full_storm) {
					p.State = CrowdMath::STATE_SHELTERING;
					p.StateTimer = 0.0f;
					p.StateDuration = 0.55f;
				} else {
					Send_To_Flee(p, p.X + 4.0f, p.Y + 4.0f, true);
					p.StateDuration = Rand_Range(2.2f, 3.6f);
				}
			} else if (full_storm && p.State == CrowdMath::STATE_FLEE && p.StateDuration > 3.5f) {
				// Storm broke while still outdoors: cap remaining open-street time so streets empty rapidly.
				p.StateDuration = std::min(p.StateDuration, p.StateTimer + 2.4f);
			}
		}
	}

	int Pick_Facing_Slot(float fx, float fy)
	{
		int const dx = static_cast<int>(std::lround(fx * 256.0f));
		int const dy = static_cast<int>(std::lround(fy * 256.0f));
		if (dx == 0 && dy == 0) {
			return 0;
		}
		DirType const dir = ::Direction(Coord(0, 0, 0), Coord(dx, dy, 0));
		int const d32 = std::clamp(static_cast<int>(dir.As_Dir32()), 0, 31);
		return InfantryClass::HumanShape[d32];
	}

	int Select_Sprite_Frame(InfantryTypeClass const * it, ShapeSet const * shapefile, InfantryFrames::Table const * in_betweens, Pedestrian const & p)
	{
		int const half_frames = std::max(1, shapefile->Get_Count() / 2);
		DoType doit = DO_WALK;
		float anim_progress = -1.0f;

		if (p.State == CrowdMath::STATE_CROSSWALK_WAIT) {
			doit = DO_STAND_READY;
		} else if (p.State == CrowdMath::STATE_STARTLED) {
			doit = (it->DoControls[DO_PRONE].Count > 0) ? DO_PRONE : DO_STAND_READY;
		} else if (p.State == CrowdMath::STATE_DYING || p.State == CrowdMath::STATE_CORPSE) {
			if (p.Death == CrowdMath::DEATH_BURN && it->DoControls[DO_FIRE_DEATH].Count > 0) {
				doit = DO_FIRE_DEATH;
			} else if ((p.Death == CrowdMath::DEATH_FLING || p.Death == CrowdMath::DEATH_ZAP) && it->DoControls[DO_EXPLOSION_DEATH].Count > 0) {
				doit = DO_EXPLOSION_DEATH;
			} else if (it->DoControls[DO_GUN_DEATH].Count > 0) {
				doit = DO_GUN_DEATH;
			} else {
				doit = DO_PRONE;
			}
			anim_progress = (p.State == CrowdMath::STATE_CORPSE)
				? 1.0f
				: std::clamp(p.StateTimer / std::max(p.StateDuration, 0.1f), 0.0f, 1.0f);
		} else {
			doit = (it->DoControls[DO_WALK].Count > 0) ? DO_WALK : DO_STAND_READY;
		}

		DoInfoStruct const & seq = it->DoControls[doit];
		int const count = std::max(1, static_cast<int>(seq.Count));
		float stage_f = 0.0f;
		if (anim_progress >= 0.0f) {
			stage_f = std::clamp(anim_progress, 0.0f, 0.9999f) * static_cast<float>(count);
		} else if (count > 1) {
			stage_f = std::fmod(std::max(0.0f, p.StridePhase / CrowdMath::TWO_PI) * static_cast<float>(count), static_cast<float>(count));
		}
		int const stage = std::clamp(static_cast<int>(std::floor(stage_f)), 0, count - 1);
		float const sub_frac = std::clamp(stage_f - static_cast<float>(stage), 0.0f, 0.9999f);
		int const slot = (seq.Jump > 0) ? Pick_Facing_Slot(p.FacingX, p.FacingY) : 0;

		if (in_betweens != nullptr) {
			InfantryFrames::RunType const rtype = InfantryFrames::Run_Of(doit);
			if (rtype != InfantryFrames::RUN_NONE) {
				InfantryFrames::Run const & run = in_betweens->Runs[rtype];
				if (run.Sub > 1 && count > 0) {
					int const part = static_cast<int>(sub_frac * static_cast<float>(run.Sub));
					if (part > 0 && !(stage == count - 1 && !InfantryFrames::Plays_On(doit))) {
						int const ib_frame = run.First + (slot * count + stage) * (run.Sub - 1) + std::min(part, run.Sub - 1) - 1;
						return std::clamp(ib_frame, 0, half_frames - 1);
					}
				}
			}
		}

		int shapenum = static_cast<int>(seq.Frame) + stage;
		if (seq.Jump > 0) {
			shapenum += slot * static_cast<int>(seq.Jump);
		}
		return std::clamp(shapenum, 0, half_frames - 1);
	}

	void Submit_Pedestrian_Sprite(Pedestrian const & p, Rect const & cliprect)
	{
		if (_CivTypes.empty() || LogicalSurface == nullptr) {
			return;
		}
		// Squish stains and melt puddles draw exclusively through the ground CFX pass.
		if (p.State == CrowdMath::STATE_CORPSE && (p.Death == CrowdMath::DEATH_SQUISH || p.Death == CrowdMath::DEATH_MELT)) {
			return;
		}

		Coord const ground = Cell_Float_To_Coord(p.X, p.Y, 0.0f);
		if (!Is_Crowd_Visible(ground)) {
			return;
		}
		Coord const pos(ground.X, ground.Y, ground.Z + static_cast<int>(std::lround(p.Alt)));

		Point2D gp(0, 0);
		Point2D pp(0, 0);
		if (!TacticalMap->Coord_To_Pixel(ground, gp)) {
			return;
		}
		TacticalMap->Coord_To_Pixel(pos, pp);

		Rect const shown = Camera_Zoom_Shown_Rect();
		int const vx0 = shown.X - TacticalRect.X;
		int const vy0 = shown.Y - TacticalRect.Y;
		int const vx1 = vx0 + shown.Width;
		int const vy1 = vy0 + shown.Height;
		if (pp.X < vx0 - 48 || pp.X > vx1 + 48 || pp.Y < vy0 - 48 || pp.Y > vy1 + 48) {
			return;
		}

		InfantryTypeClass const * it = _CivTypes[p.ArchetypeIdx % _CivTypes.size()];
		int const wearer_id = static_cast<int>(p.SeedU & 0x7FFFFFFFu);
		Tc32WearerScope const wearer(wearer_id);
		InfantryFrames::Table const * in_betweens = nullptr;
		ShapeSet const * hd_sheet = Infantry_Visual_Sheet(*it, wearer_id, &in_betweens);
		ShapeSet const * shapefile = (hd_sheet != nullptr) ? hd_sheet : static_cast<ShapeSet const *>(it->Get_Image_Data());
		if (shapefile == nullptr || shapefile->Get_Count() < 2) {
			return;
		}

		Cell const cell_id = ground.As_Cell();
		if (!Map.Is_Valid(cell_id)) {
			return;
		}
		CellClass const & cell = Map[cell_id];

		// Extrapolate outfit palette procedurally using the 11 CivilianPaint color schemes + cell tint.
		int scheme_idx = _CivSchemes[p.ColorSlot % CivilianPaint::COLOURS];
		if (scheme_idx < 0 || scheme_idx >= ColorSchemes.Count()) {
			scheme_idx = (ColorSchemes.Count() > 0) ? 0 : -1;
		}
		if (scheme_idx < 0 || ColorSchemes[scheme_idx] == nullptr) {
			return;
		}
		int r_tint = 1000, g_tint = 1000, b_tint = 1000;
		cell.Display_Tint(r_tint, g_tint, b_tint);
		ConvertClass * converter = ColorSchemes[scheme_idx]->Converter_For_Tint(r_tint, g_tint, b_tint);
		if (converter == nullptr) {
			return;
		}

		int const shapenum = Select_Sprite_Frame(it, shapefile, in_betweens, p);
		int const shadow_frame = shapenum + shapefile->Get_Count() / 2;

		int brightness = cell.Display_Object_Brightness() + (cell.IsOvershadowed ? -500 : 0);
		if (Rule != nullptr) {
			brightness += Rule->ExtraInfantryLight;
		}
		brightness = IonStormClass::Night_Object_Brightness(brightness);

		// Soft translucency transitions when entering shelter doors, spawning, or fading out as a corpse.
		float fade = CrowdMath::Smoothstep(0.0f, 0.35f, p.Age);
		if (p.State == CrowdMath::STATE_SHELTERING) {
			fade = 1.0f - CrowdMath::Smoothstep(0.0f, std::max(p.StateDuration, 0.05f), p.StateTimer);
		} else if (p.State == CrowdMath::STATE_CORPSE) {
			fade = 1.0f - CrowdMath::Smoothstep(0.68f, 1.0f, p.Age / std::max(p.Life, 0.5f));
		} else if (p.State == CrowdMath::STATE_CALM && p.Age > p.Life - 1.0f) {
			fade *= 1.0f - CrowdMath::Smoothstep(p.Life - 1.0f, p.Life, p.Age);
		}
		if (fade <= 0.04f) {
			return;
		}

		ShapeFlags_Type const sidecar_flags = Tc32_Is_Shown() ? SHAPE_NORMAL : SHAPE_NO_TC32;
		ShapeFlags_Type flags = ShapeFlags_Type(SHAPE_NORMAL | SHAPE_ZGRAD | SHAPE_ALPHA | SHAPE_CENTER | SHAPE_WIN_REL | sidecar_flags);
		if (fade < 0.45f) {
			flags = ShapeFlags_Type(flags | SHAPE_TRANSLUCENT50);
		} else if (fade < 0.78f) {
			flags = ShapeFlags_Type(flags | SHAPE_TRANSLUCENT25);
		}

		int const ground_z_px = TacticalMap->Z_Lepton_To_Pixel(ground.Z);
		int const body_zadjust = -10 - TacticalMap->Z_Lepton_To_Pixel(pos.Z);
		int shadow_zadjust = -2 - ground_z_px;
		if (cell.Ramp != 0) {
			shadow_zadjust -= 12;
		}

		bool const has_own_shadows = (hd_sheet != nullptr && in_betweens != nullptr);
		bool const proj_shadow = (p.Alt <= 2.0f && Backend_Get_Visual_Mode() == VISUAL_MODE_MODERN_HD);
		if (DrawShapeShadows && fade >= 0.45f) {
			ProjectedShadowScope proj_scope(shapefile, shapenum, proj_shadow && !has_own_shadows);
			Draw_Shape(
				*LogicalSurface,
				*converter,
				shapefile,
				shadow_frame,
				gp,
				cliprect,
				ShapeFlags_Type(SHAPE_ZGRAD | SHAPE_ALPHA | SHAPE_DARKEN | SHAPE_CENTER | SHAPE_WIN_REL | sidecar_flags),
				nullptr,
				shadow_zadjust - 2
			);
		}

		Draw_Shape(
			*LogicalSurface,
			*converter,
			shapefile,
			shapenum,
			pp,
			cliprect,
			flags,
			nullptr,
			body_zadjust - 2,
			ZGRAD_90DEG,
			brightness
		);
		++_FrameSprites;
		if (hd_sheet != nullptr) {
			++_FrameHdSprites;
		}
	}

	float Ground_Shadow_Depth(Coord const & ground, float gx, float gy)
	{
		Cell cell = ground.As_Cell();
		if (TacticalMap != nullptr) {
			Coord const under = TacticalMap->Pixel_To_Coord(Point2D(static_cast<int>(std::lround(gx)), static_cast<int>(std::lround(gy))));
			Cell const projected = under.As_Cell();
			if (Map.In_Radar(projected)) {
				cell = projected;
			}
		}
		int stored = 0;
		if (GpuTerrain_Ground_Depth(cell.X, cell.Y, static_cast<int>(gx), static_cast<int>(gy), &stored)) {
			return static_cast<float>(stored) - (32768.0f - std::floor(gy)) - 1.0f;
		}
		return -static_cast<float>(Tactical::Z_Lepton_To_Pixel(ground.Z)) - 1.0f;
	}

	void Submit_Pedestrian_Accessory(Pedestrian const & p, DaylightLookType const & look, EnvironmentState const & env, float now_s)
	{
		bool const want_ground_stain = (p.State == CrowdMath::STATE_CORPSE)
			&& (p.Death == CrowdMath::DEATH_SQUISH || p.Death == CrowdMath::DEATH_MELT);
		bool const want_burn_flame = (p.State == CrowdMath::STATE_DYING && p.Death == CrowdMath::DEATH_BURN);
		bool const want_umbrella = p.HasUmbrella
			&& (p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT);
		if (!want_ground_stain && !want_burn_flame && !want_umbrella) {
			return;
		}

		Coord const ground = Cell_Float_To_Coord(p.X, p.Y, 0.0f);
		if (!Is_Crowd_Visible(ground)) {
			return;
		}
		Coord const pos(ground.X, ground.Y, ground.Z + static_cast<int>(std::lround(p.Alt)));

		Point2D gp(0, 0);
		Point2D pp(0, 0);
		if (!TacticalMap->Coord_To_Pixel(ground, gp)) {
			return;
		}
		TacticalMap->Coord_To_Pixel(pos, pp);

		Rect const shown = Camera_Zoom_Shown_Rect();
		int const vx0 = shown.X - TacticalRect.X;
		int const vy0 = shown.Y - TacticalRect.Y;
		int const vx1 = vx0 + shown.Width;
		int const vy1 = vy0 + shown.Height;
		if (pp.X < vx0 - 32 || pp.X > vx1 + 32 || pp.Y < vy0 - 32 || pp.Y > vy1 + 32) {
			return;
		}

		float const sx = static_cast<float>(pp.X);
		float const sy = static_cast<float>(pp.Y);
		float const gx = static_cast<float>(gp.X);
		float const gy = static_cast<float>(gp.Y);
		float const ground_z = Ground_Shadow_Depth(ground, gx, gy);

		if (want_ground_stain) {
			float const age_norm = std::clamp(p.Age / std::max(p.Life, 0.5f), 0.0f, 1.0f);
			float const radius = (p.Death == CrowdMath::DEATH_SQUISH) ? 5.2f : 6.4f;
			float const ang = std::atan2(p.FacingY, p.FacingX);
			float const ux = std::cos(ang);
			float const uy = std::sin(ang);
			float const nx = -uy;
			float const ny = ux;
			float const qx[4] = {
				gx + (-nx - ux) * radius, gx + (nx - ux) * radius,
				gx + (nx + ux) * radius,  gx + (-nx + ux) * radius
			};
			float const qy[4] = {
				gy + (-ny - uy) * radius * 0.65f, gy + (ny - uy) * radius * 0.65f,
				gy + (ny + uy) * radius * 0.65f,  gy + (-ny + uy) * radius * 0.65f
			};
			static constexpr float LX[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
			static constexpr float LY[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
			float const qz[4] = { ground_z, ground_z, ground_z, ground_z };

			GpuCfxShape cs;
			cs.List = GPU_CFX_GROUND;
			cs.Blend = GPU_CFX_ALPHA;
			cs.Kind = GPU_CFX_CROWD;
			cs.Seed = p.Seed;
			cs.Age = age_norm;
			cs.Time = now_s;
			cs.R = 0.30f;
			cs.G = 0.25f;
			cs.B = 0.25f;
			cs.A = 0.90f;
			cs.P[0] = radius * 2.0f;
			cs.P[1] = 0.0f;
			cs.P[2] = 2.0f;
			cs.P[3] = static_cast<float>(p.Death);
			cs.P[4] = 0.0f;
			GpuCfx_Quad(cs, qx, qy, LX, LY, qz);
			++_FrameAccessories;
			return;
		}

		// Mode 3: rain umbrella canopy (3D ray-cast for 4x HD sprites, crisp 1x pixel-art for original 8-bit sprites)
		// or flickering burn flames layered over the real sprite.
		bool use_hd_umbrella = false;
		if (want_umbrella && !want_burn_flame && Tc32_Is_Shown() && !_CivTypes.empty()) {
			InfantryTypeClass const * it = _CivTypes[p.ArchetypeIdx % _CivTypes.size()];
			if (it != nullptr) {
				int const wearer_id = static_cast<int>(p.SeedU & 0x7FFFFFFFu);
				Tc32WearerScope const wearer(wearer_id);
				use_hd_umbrella = (Infantry_Visual_Sheet(*it, wearer_id, nullptr) != nullptr);
			}
		}
		// Isometric screen axes: screen X = fx - fy (right), screen Y = fx + fy (down/toward camera).
		float const screen_dx = p.FacingX - p.FacingY;
		float const screen_dy = p.FacingX + p.FacingY;
		float const screen_len = std::max(std::hypot(screen_dx, screen_dy), 1.0e-3f);
		float const tilt_x = std::clamp(screen_dx / screen_len, -1.0f, 1.0f);
		float const tilt_y = std::clamp(screen_dy / screen_len, -1.0f, 1.0f);
		float const stride_bob = (p.State == CrowdMath::STATE_CROSSWALK_WAIT) ? 0.0f : (std::sin(p.StridePhase * 2.0f) * 0.45f);
		float const night_dim = 1.0f - 0.28f * look.Moon;
		float const h = want_burn_flame ? (p.HeightPx * 1.25f) : (p.HeightPx * 1.50f);
		float const half_w = want_burn_flame ? (h * 0.48f) : (h * 0.45f);
		bool const classic_8bit = !want_burn_flame && !use_hd_umbrella;
		float const draw_x = classic_8bit ? std::floor(sx + 0.5f) : sx;
		float const base_y = want_burn_flame ? (sy + 2.0f)
			: (classic_8bit ? std::floor(sy - 1.0f + stride_bob + 0.5f) : (sy - 1.0f + stride_bob));
		float const depth_bias = want_burn_flame ? 13.0f : 15.0f;

		GpuCfxShape ov;
		ov.List = GPU_CFX_WORLD;
		ov.Blend = GPU_CFX_ALPHA;
		ov.Kind = GPU_CFX_CROWD;
		ov.Seed = p.Seed;
		ov.Age = 0.0f;
		ov.Time = now_s;
		ov.R = night_dim;
		ov.G = night_dim;
		ov.B = night_dim;
		ov.A = CrowdMath::Crowd_Alpha(CrowdMath::Smoothstep(0.0f, 0.35f, p.Age), p.ShroudFade, env.Zoom);
		ov.P[0] = h;
		ov.P[1] = want_burn_flame ? 0.0f : tilt_y;
		ov.P[2] = 3.0f;		// Mode 3: sprite accessory overlay.
		ov.P[3] = CrowdMath::Accessory_Style_Param(want_burn_flame, use_hd_umbrella);
		ov.P[4] = tilt_x;
		// Bias just nearer than the sprite's head depth (ZGRAD_90DEG) so the umbrella clears hair cleanly while staying behind buildings.
		GpuCfx_Upright(ov, draw_x, base_y, half_w, h, ground_z - depth_bias);
		++_FrameAccessories;
	}

	void Advance_Frame(EnvironmentState const & env, double raw_now)
	{
		float dt_s = 0.0f;
		if (_LastClockS < 0.0) {
			_LastClockS = raw_now;
		} else {
			dt_s = static_cast<float>(std::clamp(raw_now - _LastClockS, 0.0, 0.10));
			_LastClockS = raw_now;
		}

		static std::vector<int> visible_blocks;
		Ensure_Map_And_Refresh(visible_blocks);
		if (_Map.Blocks.empty()) {
			return;
		}

		if (dt_s > 0.0f) {
			CrowdMath::Decay_Heat(_Map.Blocks.data(), static_cast<int>(_Map.Blocks.size()), dt_s);
			Check_Shelter_Evictions(env);
		}

		bool const ion_danger = CrowdMath::Is_Ion_Danger(env);
		if (ion_danger) {
			Enforce_Ion_Evacuation(env);
		}
		_PrevIonWarning = ion_danger;

		if (dt_s > 0.0f) {
			Spawn_Tick(env, visible_blocks, dt_s);
			static std::vector<CrusherSample> crushers;
			Gather_Visible_Crushers(crushers);
			Process_Crushers(crushers, raw_now);
			for (Pedestrian & p : _Peds) {
				if (p.Active) {
					Update_Pedestrian(p, env, dt_s, raw_now);
				}
			}
		}

		if (Spawner_Background() && static_cast<int>(Frame) - _DiagFrame >= 60) {
			_DiagFrame = static_cast<int>(Frame);
			int viable = 0;
			for (int idx : visible_blocks) {
				if (CrowdMath::Block_Is_Urban_Viable(_Map.Blocks[idx])) {
					++viable;
				}
			}
			int active_count = 0;
			int fleeing = 0;
			int casualties = 0;
			for (Pedestrian const & p : _Peds) {
				if (p.Active) {
					++active_count;
					if (p.State == CrowdMath::STATE_FLEE || p.State == CrowdMath::STATE_STARTLED) {
						++fleeing;
					} else if (p.State == CrowdMath::STATE_DYING || p.State == CrowdMath::STATE_CORPSE) {
						++casualties;
					}
				}
			}
			DebugString("[GPUCROWDS] frame=%d types=%d vis_blocks=%d viable=%d shelters=%d active=%d sprites=%d hd=%d fx=%d flee=%d cas=%d density=%d rain=%.2f\n",
				static_cast<int>(Frame), static_cast<int>(_CivTypes.size()), static_cast<int>(visible_blocks.size()), viable,
				static_cast<int>(_Map.Shelters.size()), active_count, _FrameSprites, _FrameHdSprites, _FrameAccessories,
				fleeing, casualties, static_cast<int>(env.Density), env.Rain);
		}
	}

} // namespace


void GpuCrowds::Clear(void)
{
	for (Pedestrian & p : _Peds) {
		p = Pedestrian();
	}
	_Map = UrbanMap();
	_LastClockS = -1.0;
	_PrevIonWarning = false;
	_SpawnTimer = 0.25f;
	_DiagFrame = -1000;
	_FrameSprites = 0;
	_FrameHdSprites = 0;
	_FrameAccessories = 0;
	_LastDeathSfxS = -10.0;
	_LastSquishSfxS = -10.0;
	_CivTypes.clear();
	_CivTypesCountSnap = -1;
	_CivTypesTheaterSnap = -2;
}


void GpuCrowds::Disturb(Coord const & at, float strength, float radius_cells)
{
	if (!_Map.Built || _Map.Blocks.empty() || TacticalMap == nullptr || Options.CrowdDensity <= 0) {
		return;
	}
	if (!Is_Crowd_Visible(at)) {
		return;
	}
	EnvironmentState const env = Sample_Environment();
	if (env.Mode == CrowdMath::MODE_NONE) {
		return;
	}

	float const cx = static_cast<float>(at.X) / static_cast<float>(CELL_LEPTON_W);
	float const cy = static_cast<float>(at.Y) / static_cast<float>(CELL_LEPTON_H);
	CrowdMath::Apply_Disturbance(_Map.Blocks.data(), _Map.BW, _Map.BH, _Map.X0, _Map.Y0, BLOCK_CELLS, cx, cy, radius_cells, strength);

	for (Pedestrian & p : _Peds) {
		if (!p.Active || p.State == CrowdMath::STATE_DYING || p.State == CrowdMath::STATE_CORPSE || p.State == CrowdMath::STATE_SHELTERING) {
			continue;
		}
		if (std::hypot(p.X - cx, p.Y - cy) <= radius_cells) {
			Send_To_Flee(p, cx, cy, strength >= 0.70f);
		}
	}
}


void GpuCrowds::Blast(Coord const & at, int damage, WarheadTypeClass const * warhead)
{
	if (!GpuCfx_Recording() || !_Map.Built || _Map.Blocks.empty() || TacticalMap == nullptr || Options.CrowdDensity <= 0 || damage <= 0) {
		return;
	}
	if (!Is_Crowd_Visible(at)) {
		return;
	}
	EnvironmentState const env = Sample_Environment();
	if (env.Mode == CrowdMath::MODE_NONE) {
		return;
	}

	float const bx = static_cast<float>(at.X) / static_cast<float>(CELL_LEPTON_W);
	float const by = static_cast<float>(at.Y) / static_cast<float>(CELL_LEPTON_H);

	int const inf_death = (warhead != nullptr) ? warhead->InfantryDeath : 0;
	int const spread_factor = (warhead != nullptr) ? warhead->SpreadFactor : 3;
	float const cell_spread = (warhead != nullptr) ? static_cast<float>(warhead->CellSpread) : 0.0f;
	float const armor_mod = (warhead != nullptr) ? static_cast<float>(warhead->Armor_Modifier(ARMOR_NONE)) : 1.0f;
	bool const is_electric = (warhead != nullptr) && (warhead->IsEMEffect || inf_death == 5);
	bool const is_flame = (warhead != nullptr) && (inf_death == 4 || CrowdMath::Starts_With_NoCase(warhead->IniName, "Fire"));
	bool const is_tib = (warhead != nullptr) && (inf_death >= 6 || CrowdMath::Starts_With_NoCase(warhead->IniName, "Chem") || CrowdMath::Starts_With_NoCase(warhead->IniName, "Tib"));

	float const lethal_r = CrowdMath::Blast_Lethal_Radius(damage, spread_factor, cell_spread, armor_mod);
	float const panic_r = std::max(lethal_r + 5.0f, 7.5f);
	DeathKind const dkind = CrowdMath::Death_Kind_From_Warhead(inf_death, damage, is_flame, is_electric, is_tib);

	CrowdMath::Apply_Disturbance(_Map.Blocks.data(), _Map.BW, _Map.BH, _Map.X0, _Map.Y0, BLOCK_CELLS, bx, by, panic_r, std::clamp(static_cast<float>(damage) / 55.0f, 0.30f, 1.0f));

	double const now_s = RenderInterp::Game_Seconds();
	bool killed_any = false;
	for (Pedestrian & p : _Peds) {
		if (!p.Active || p.State == CrowdMath::STATE_DYING || p.State == CrowdMath::STATE_CORPSE || p.State == CrowdMath::STATE_SHELTERING) {
			continue;
		}
		CrowdMath::BlastOutcome const out = CrowdMath::Evaluate_Blast(p.X, p.Y, bx, by, lethal_r, panic_r, Next_Rand());
		if (out.Kind == CrowdMath::BLAST_KILL) {
			p.State = CrowdMath::STATE_DYING;
			p.Death = dkind;
			p.StateTimer = 0.0f;
			p.HasUmbrella = false;
			p.FacingX = out.DirX;
			p.FacingY = out.DirY;
			if (dkind == CrowdMath::DEATH_FLING) {
				float const spd = 2.6f + 3.4f * out.Impulse;
				p.Vx = out.DirX * spd;
				p.Vy = out.DirY * spd;
				p.Alt = 14.0f;
				p.Vz = 280.0f + 240.0f * out.Impulse;
				p.StateDuration = 1.4f;
			} else if (dkind == CrowdMath::DEATH_BURN) {
				p.StateDuration = Rand_Range(1.4f, 2.3f);
			} else if (dkind == CrowdMath::DEATH_ZAP) {
				p.StateDuration = env.ReduceFlashes ? 0.35f : 0.72f;
			} else if (dkind == CrowdMath::DEATH_MELT) {
				p.StateDuration = 1.05f;
			} else {
				p.StateDuration = 0.55f;
			}
			killed_any = true;
		} else if (out.Kind == CrowdMath::BLAST_PANIC) {
			Send_To_Flee(p, bx, by, out.Impulse >= 0.45f);
		}
	}
	if (killed_any) {
		Play_Death_Sfx(at, false, now_s);
	}
}


void GpuCrowds::Draw_Sprites(Rect const & cliprect)
{
	if (TacticalMap == nullptr || Scen == nullptr) {
		return;
	}

	EnvironmentState const env = Sample_Environment();
	if (env.Density == CrowdMath::DENSITY_OFF || env.Mode == CrowdMath::MODE_NONE) {
		for (Pedestrian & p : _Peds) {
			p.Active = false;
		}
		_LastClockS = RenderInterp::Game_Seconds();
		return;
	}

	Resolve_Civilian_Types(env.IsUrbanTheater);
	Resolve_Color_Schemes();
	Advance_Frame(env, RenderInterp::Game_Seconds());

	_FrameSprites = 0;
	_FrameHdSprites = 0;
	for (Pedestrian const & p : _Peds) {
		if (p.Active) {
			Submit_Pedestrian_Sprite(p, cliprect);
		}
	}
}


void GpuCrowds::Render(void)
{
	if (!GpuCfx_Recording() || TacticalMap == nullptr || Scen == nullptr) {
		return;
	}

	EnvironmentState const env = Sample_Environment();
	if (env.Density == CrowdMath::DENSITY_OFF || env.Mode == CrowdMath::MODE_NONE) {
		return;
	}

	float const now_s = static_cast<float>(std::fmod(std::max(0.0, RenderInterp::Game_Seconds()), 10000.0));
	DaylightLookType look;
	IonStormClass::Render_Daylight_Look(look);
	_FrameAccessories = 0;
	for (Pedestrian const & p : _Peds) {
		if (p.Active) {
			Submit_Pedestrian_Accessory(p, look, env, now_s);
		}
	}
}
