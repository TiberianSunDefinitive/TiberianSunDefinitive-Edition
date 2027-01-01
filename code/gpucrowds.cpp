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
#include "atmosphere.h"
#include "rulegate.h"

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
#include "infantry3d.h"
#include "infantryframes.h"
#include "lightcon.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "isotype.h"
#include "lightcon.h"
#include "observerzoom.h"
#include "options.h"
#include "overlay.h"
#include "overlay.hh"
#include "overtype.h"
#include "railtraffic.h"
#include "renderinterp.h"
#include "roadsignals.h"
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
#include <unordered_map>
#include <unordered_set>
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
		float PanicCooldown = 0.0f;
		float Age = 0.0f;
		float Life = 35.0f;
		float ShroudFade = 1.0f;
		float Seed = 0.0f;
		uint32_t SeedU = 1u;
		int ShelterBuildingID = -1;
	};

	struct ShelterSite {
		int Block = -1;
		int BuildingID = -1;
		int BuildingTypeID = -1;
		float DoorX = 0.0f;
		float DoorY = 0.0f;
		float Weight = 1.0f;
		bool IsSubway = false;
		bool IsCommercial = false;
		bool HubValid = false;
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
	std::array<CrowdMath::CrosswalkStart, MAX_PEDESTRIANS> _Crossings{};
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

	// Per-frame lookup caches built once in Advance_Frame (int-keyed for simlint compliance).
	std::unordered_map<int, BuildingClass const *> _FrameBuildingsByID;
	std::unordered_set<int> _FrameBurningBuildingIDs;
	std::vector<Cell> _FrameWarnedCrossings;
	bool _FrameCachesReady = false;

	struct FrameCacheScope {
		FrameCacheScope(void) {
			_FrameBuildingsByID.clear();
			_FrameBuildingsByID.reserve(static_cast<size_t>(std::max(Buildings.Count(), 0)));
			for (int i = 0; i < Buildings.Count(); ++i) {
				BuildingClass const * b = Buildings[i];
				if (b != nullptr && b->IsActive && !b->IsInLimbo) {
					_FrameBuildingsByID[b->Fetch_ID()] = b;
				}
			}

			_FrameBurningBuildingIDs.clear();
			for (int i = 0; i < Anims.Count(); ++i) {
				AnimClass const * anim = Anims[i];
				if (anim == nullptr || !anim->IsActive || anim->IsInLimbo || anim->Class == nullptr) {
					continue;
				}
				if (anim->Class->Damage <= 0.0) {
					continue;
				}
				if (anim->xObject != nullptr && anim->xObject->RTTI == RTTI_BUILDING) {
					_FrameBurningBuildingIDs.insert(anim->xObject->Fetch_ID());
				}
				if (anim->BuildingOwner != nullptr) {
					_FrameBurningBuildingIDs.insert(anim->BuildingOwner->Fetch_ID());
				}
			}

			_FrameWarnedCrossings.clear();
			RailTraffic::Collect_Warning_Crossings(_FrameWarnedCrossings);
			_FrameCachesReady = true;
		}
		~FrameCacheScope(void) {
			_FrameCachesReady = false;
		}
	};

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

	bool Cell_Has_Building_For_Crowd(int cx, int cy)
	{
		Cell const where(cx, cy);
		if (!Map.Is_Valid(where)) {
			return false;
		}
		CellClass const & cell = Map[where];
		return cell.Cell_Building() != nullptr || cell.Flag.Occupy.Building;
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
		if (cell.Cell_Building() != nullptr || cell.Flag.Occupy.Building || cell.Land_Type() == LAND_WALL) {
			return false;
		}
		if (cell.Overlay != OVERLAY_NONE) {
			if (Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE
				|| cell.Overlay == OVERLAY_VEINS || cell.Overlay == OVERLAY_VEINHOLE || cell.Overlay == OVERLAY_VEINHOLE_DUMMY
				|| (cell.Overlay < OverlayTypes.Count() && OverlayTypes[cell.Overlay] != nullptr && OverlayTypes[cell.Overlay]->IsWall)) {
				return false;
			}
		}
		return true;
	}

	bool Can_Step_Crowd(float from_x, float from_y, float to_x, float to_y)
	{
		int const to_cx = static_cast<int>(std::floor(to_x));
		int const to_cy = static_cast<int>(std::floor(to_y));
		if (!Is_Cell_Passable_For_Crowd(to_cx, to_cy)) {
			return false;
		}
		constexpr float WALL_MARGIN = 0.19f;
		float const fx = to_x - static_cast<float>(to_cx);
		float const fy = to_y - static_cast<float>(to_cy);
		if (fx < WALL_MARGIN && Cell_Has_Building_For_Crowd(to_cx - 1, to_cy) && to_x <= from_x) {
			return false;
		}
		if (fx > (1.0f - WALL_MARGIN) && Cell_Has_Building_For_Crowd(to_cx + 1, to_cy) && to_x >= from_x) {
			return false;
		}
		if (fy < WALL_MARGIN && Cell_Has_Building_For_Crowd(to_cx, to_cy - 1) && to_y <= from_y) {
			return false;
		}
		if (fy > (1.0f - WALL_MARGIN) && Cell_Has_Building_For_Crowd(to_cx, to_cy + 1) && to_y >= from_y) {
			return false;
		}
		return true;
	}

	bool Building_Has_Active_Fire(BuildingClass const * b)
	{
		if (b == nullptr) {
			return false;
		}
		if (_FrameCachesReady) {
			return _FrameBurningBuildingIDs.find(b->Fetch_ID()) != _FrameBurningBuildingIDs.end();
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

	bool Building_Is_Valid_Shelter(BuildingClass const * b, bool hub_already_valid = false)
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
		if (hub_already_valid) {
			return true;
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
				// Require an orthogonal doorway cell flush with a building face, never a diagonal corner.
				if ((dx == -1 || dx == bw) && (dy == -1 || dy == bh)) {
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
					score += 4;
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
		int const type_id = (b->Class != nullptr) ? static_cast<int>(b->Class->HeapID) : -1;
		for (ShelterSite & s : _Map.Shelters) {
			if (s.BuildingID == id) {
				s.BuildingTypeID = type_id;
				s.DoorX = door_x;
				s.DoorY = door_y;
				s.Weight = weight;
				s.IsCommercial = is_commercial;
				s.IsSubway = is_subway;
				s.HubValid = true;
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
			s.BuildingTypeID = type_id;
			s.DoorX = door_x;
			s.DoorY = door_y;
			s.Weight = weight;
			s.IsCommercial = is_commercial;
			s.IsSubway = is_subway;
			s.HubValid = true;
			s.LastSeenStamp = _Map.Stamp;
			return &s;
		}
		ShelterSite s;
		s.BuildingID = id;
		s.BuildingTypeID = type_id;
		s.DoorX = door_x;
		s.DoorY = door_y;
		s.Weight = weight;
		s.IsCommercial = is_commercial;
		s.IsSubway = is_subway;
		s.HubValid = true;
		s.LastSeenStamp = _Map.Stamp;
		_Map.Shelters.push_back(s);
		return &_Map.Shelters.back();
	}

	BuildingClass const * Find_Building_By_ID(int id)
	{
		if (id < 0) {
			return nullptr;
		}
		if (_FrameCachesReady) {
			auto const it = _FrameBuildingsByID.find(id);
			return (it != _FrameBuildingsByID.end()) ? it->second : nullptr;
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
					bool const is_road = !cell.Is_Tile_Dirt_Road() && (cell.Land_Type() == LAND_ROAD
						|| cell.Is_Tile_Paved_Road()
						|| cell.Is_Tile_Paved_Road_End()
						|| cell.Is_Tile_Paved_Road_Slope()
						|| cell.Is_Tile_Narrow_Road()
						|| cell.Is_Tile_Road_Median());

					if (is_pave) {
						flags |= CELL_WALKABLE | CELL_SIDEWALK;
					} else if (is_road) {
						flags |= CELL_WALKABLE | CELL_ROAD;
					}
				}
				_Map.Static[idx] = flags;
			}
		}

		auto const paved = _Map.Static;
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
				if (cell.Is_Tile_Dirt_Road() || cell.Ramp != 0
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
						uint8_t const nf = paved[static_cast<size_t>(ny) * static_cast<size_t>(_Map.W) + static_cast<size_t>(nx)];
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
				}

				BuildingClass const * b = cell.Cell_Building();
				if (b != nullptr && b->Class != nullptr && b->PositionCell == where
					&& b->IsActive && !b->IsInLimbo && b->Strength > 0) {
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
						if (Building_Is_Valid_Shelter(b, true)) {
							float door_x = 0.0f;
							float door_y = 0.0f;
							if (Find_Building_Door_Cell(b, door_x, door_y)) {
								float const w = static_cast<float>(hub) * 0.4f;
								if (ShelterSite * site = Find_Or_Add_Shelter(b, door_x, door_y, w, comm, subway)) {
									site->Block = index;
									++blk.ShelterCount;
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
		env.IsUrbanTheater = (env.Env == Atmosphere::ENV_TOKYO) || (Scen != nullptr && Scen->Theater == THEATER_TOKYO);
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
		// Gate urban crowds strictly to Tokyo urban environments (never Temperate/Snow/Desert/PNW maps).
		bool const enabled = env.IsUrbanTheater && RuleGate::Interactive_Crowds() && (Session.Type == GAME_NORMAL
			? (env.Mode == CrowdMath::MODE_SPARSE || env.Mode == CrowdMath::MODE_RICH)
			: Session.Options.UrbanCivilians);
		if (Session.IsWDT || Debug_Map || !enabled) {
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
			if (s.BuildingID < 0 || !Is_Cell_Passable_For_Crowd(static_cast<int>(s.DoorX), static_cast<int>(s.DoorY))) {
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

	void Loiter(Pedestrian & p)
	{
		p.State = CrowdMath::STATE_IDLE;
		p.StateTimer = 0.0f;
		p.StateDuration = Rand_Range(1.8f, 5.5f);
		p.Vx = p.Vy = 0.0f;
	}


	void Apply_Sidewalk_Lane_Spread(float from_x, float from_y, float goal_x, float goal_y, uint32_t seed_u, float & out_x, float & out_y)
	{
		float const dx = goal_x - from_x;
		float const dy = goal_y - from_y;
		float const len = std::hypot(dx, dy);
		float const ux = (len > 1.0e-3f) ? (dx / len) : 1.0f;
		float const uy = (len > 1.0e-3f) ? (dy / len) : 0.0f;
		float const lat = (CrowdMath::Hash_Float(seed_u ^ 0x4C414E45u) * 2.0f - 1.0f) * CrowdMath::SIDEWALK_LANE_SPREAD_CELLS;
		float const cx = goal_x - uy * lat;
		float const cy = goal_y + ux * lat;
		if (Can_Step_Crowd(goal_x, goal_y, cx, cy)) {
			out_x = cx;
			out_y = cy;
		} else {
			out_x = goal_x;
			out_y = goal_y;
		}
	}

	bool Is_Ped_Grounded_Live(Pedestrian const & p)
	{
		return p.Active && p.State != CrowdMath::STATE_DYING && p.State != CrowdMath::STATE_CORPSE
			&& p.State != CrowdMath::STATE_SHELTERING;
	}

	void Try_Nudge_Ped(Pedestrian & p, float ox, float oy)
	{
		float const tx = p.X + ox;
		float const ty = p.Y + oy;
		if (Can_Step_Crowd(p.X, p.Y, tx, ty)) {
			p.X = tx;
			p.Y = ty;
		} else if (std::fabs(ox) > 1.0e-5f && Can_Step_Crowd(p.X, p.Y, tx, p.Y)) {
			p.X = tx;
		} else if (std::fabs(oy) > 1.0e-5f && Can_Step_Crowd(p.X, p.Y, p.X, ty)) {
			p.Y = ty;
		}
	}

	void Resolve_Pedestrian_Anti_Clipping(float dt_s)
	{
		// O(N) 1-cell spatial hash grid over active grounded GpuCrowds pedestrians (zero per-frame heap alloc).
		constexpr int HASH_SIZE = 256;
		constexpr int HASH_MASK = HASH_SIZE - 1;
		int head[HASH_SIZE];
		int next[MAX_PEDESTRIANS];
		int ped_cx[MAX_PEDESTRIANS];
		int ped_cy[MAX_PEDESTRIANS];

		auto hash_cell = [](int cx, int cy) -> int {
			return static_cast<int>(((static_cast<uint32_t>(cx) * 73856093u) ^ (static_cast<uint32_t>(cy) * 19349663u)) & static_cast<uint32_t>(HASH_MASK));
		};

		auto rebuild_grid = [&]() {
			std::fill(std::begin(head), std::end(head), -1);
			for (int i = 0; i < MAX_PEDESTRIANS; ++i) {
				next[i] = -1;
				if (!Is_Ped_Grounded_Live(_Peds[i])) {
					ped_cx[i] = 0;
					ped_cy[i] = 0;
					continue;
				}
				int const cx = static_cast<int>(std::floor(_Peds[i].X));
				int const cy = static_cast<int>(std::floor(_Peds[i].Y));
				ped_cx[i] = cx;
				ped_cy[i] = cy;
				int const b = hash_cell(cx, cy);
				next[i] = head[b];
				head[b] = i;
			}
		};

		rebuild_grid();

		// Strictly one-way read-only snapshot of live SimCrowd actor coordinates (never mutates SimCrowd).
		int32_t sim_xy[SimCrowdMath::MAX_SIM_ACTORS * 2];
		int const sim_count = SimCrowd::Gather_Live_Ground_Coords(sim_xy, SimCrowdMath::MAX_SIM_ACTORS);
		float sim_cx[SimCrowdMath::MAX_SIM_ACTORS];
		float sim_cy[SimCrowdMath::MAX_SIM_ACTORS];
		for (int k = 0; k < sim_count; ++k) {
			sim_cx[k] = static_cast<float>(sim_xy[k * 2]) / static_cast<float>(CELL_LEPTON_W);
			sim_cy[k] = static_cast<float>(sim_xy[k * 2 + 1]) / static_cast<float>(CELL_LEPTON_H);
		}

		float const avoid_r = CrowdMath::PED_AVOID_RADIUS_CELLS;
		float const avoid_r2 = avoid_r * avoid_r;
		float const min_sep = CrowdMath::MIN_PED_SEP_CELLS;
		float const sim_sep = CrowdMath::SIM_CROWD_SEP_CELLS;

		// Pass 1: Soft neighbor repulsion (0.70 cell radius) + oncoming tangential side-pass.
		float steer_x[MAX_PEDESTRIANS] = {};
		float steer_y[MAX_PEDESTRIANS] = {};
		for (int i = 0; i < MAX_PEDESTRIANS; ++i) {
			Pedestrian const & a = _Peds[i];
			if (!Is_Ped_Grounded_Live(a)) {
				continue;
			}
			int const cx = ped_cx[i];
			int const cy = ped_cy[i];
			float sx = 0.0f;
			float sy = 0.0f;
			for (int oy = -1; oy <= 1; ++oy) {
				for (int ox = -1; ox <= 1; ++ox) {
					int const ncx = cx + ox;
					int const ncy = cy + oy;
					for (int j = head[hash_cell(ncx, ncy)]; j >= 0; j = next[j]) {
						if (j == i || ped_cx[j] != ncx || ped_cy[j] != ncy) {
							continue;
						}
						Pedestrian const & b = _Peds[j];
						float const dx = a.X - b.X;
						float const dy = a.Y - b.Y;
						float const d2 = dx * dx + dy * dy;
						if (d2 >= avoid_r2) {
							continue;
						}
						float const dist = std::sqrt(d2);
						float const w = (avoid_r - dist) / avoid_r;
						if (dist > 1.0e-4f) {
							sx += (dx / dist) * w;
							sy += (dy / dist) * w;
						}
						float const dot = a.FacingX * b.FacingX + a.FacingY * b.FacingY;
						if (dot < -0.25f) {
							sx += (-a.FacingY) * w * 0.65f;
							sy += (a.FacingX) * w * 0.65f;
						}
					}
				}
			}
			for (int k = 0; k < sim_count; ++k) {
				float const dx = a.X - sim_cx[k];
				float const dy = a.Y - sim_cy[k];
				float const d2 = dx * dx + dy * dy;
				if (d2 < avoid_r2 && d2 > 1.0e-8f) {
					float const dist = std::sqrt(d2);
					float const w = (avoid_r - dist) / avoid_r;
					sx += (dx / dist) * w * 1.25f;
					sy += (dy / dist) * w * 1.25f;
				}
			}
			steer_x[i] = sx;
			steer_y[i] = sy;
		}
		float const steer_step = std::min(dt_s * 0.95f, 0.12f);
		for (int i = 0; i < MAX_PEDESTRIANS; ++i) {
			if (!Is_Ped_Grounded_Live(_Peds[i])) {
				continue;
			}
			float const slen = std::hypot(steer_x[i], steer_y[i]);
			if (slen > 1.0e-3f) {
				float const scale = std::min(slen, 1.5f) * steer_step / slen;
				Try_Nudge_Ped(_Peds[i], steer_x[i] * scale, steer_y[i] * scale);
			}
		}

		// Rebuild spatial hash grid after Pass 1 displacement so Pass 2 sees up-to-date cell membership.
		rebuild_grid();

		// Pass 2: Hard pairwise minimum-distance projection (MIN_PED_SEP_CELLS = 0.34f) using the rebuilt spatial hash grid.
		for (int i = 0; i < MAX_PEDESTRIANS; ++i) {
			Pedestrian & a = _Peds[i];
			if (!Is_Ped_Grounded_Live(a)) {
				continue;
			}
			int const cx = ped_cx[i];
			int const cy = ped_cy[i];
			for (int oy = -1; oy <= 1; ++oy) {
				for (int ox = -1; ox <= 1; ++ox) {
					int const ncx = cx + ox;
					int const ncy = cy + oy;
					for (int j = head[hash_cell(ncx, ncy)]; j >= 0; j = next[j]) {
						if (j <= i || ped_cx[j] != ncx || ped_cy[j] != ncy) {
							continue;
						}
						Pedestrian & b = _Peds[j];
						float const dx = a.X - b.X;
						float const dy = a.Y - b.Y;
						float const d2 = dx * dx + dy * dy;
						if (d2 >= min_sep * min_sep) {
							continue;
						}
						float nx = 1.0f;
						float ny = 0.0f;
						float const dist = std::sqrt(d2);
						if (dist > 1.0e-4f) {
							nx = dx / dist;
							ny = dy / dist;
						} else {
							float const ang = CrowdMath::Hash_Float(a.SeedU ^ b.SeedU) * CrowdMath::TWO_PI;
							nx = std::cos(ang);
							ny = std::sin(ang);
						}
						float const push = (min_sep - dist) * 0.5f;
						Try_Nudge_Ped(a, nx * push, ny * push);
						Try_Nudge_Ped(b, -nx * push, -ny * push);
					}
				}
			}

			// Pass 3: Strictly one-way projection away from SimCrowd actors (0.36f cells; never moves SimCrowd).
			for (int k = 0; k < sim_count; ++k) {
				float const dx = a.X - sim_cx[k];
				float const dy = a.Y - sim_cy[k];
				float const d2 = dx * dx + dy * dy;
				if (d2 >= sim_sep * sim_sep) {
					continue;
				}
				float nx = 1.0f;
				float ny = 0.0f;
				float const dist = std::sqrt(d2);
				if (dist > 1.0e-4f) {
					nx = dx / dist;
					ny = dy / dist;
				} else {
					float const ang = a.Seed * CrowdMath::TWO_PI;
					nx = std::cos(ang);
					ny = std::sin(ang);
				}
				float const push = sim_sep - dist;
				Try_Nudge_Ped(a, nx * push, ny * push);
			}
		}
	}

	bool Pick_Calm_Destination(Pedestrian & p)
	{
		float const max_range = (p.Age >= p.Life * 1.5f) ? 24.0f : 10.0f;
		float best = -1.0f;
		for (ShelterSite const & site : _Map.Shelters) {
			float const dx = site.DoorX - p.X;
			float const dy = site.DoorY - p.Y;
			float const d = std::hypot(dx, dy);
			if (d > max_range || site.Block < 0) {
				continue;
			}
			WardBlock const & block = _Map.Blocks[site.Block];
			if (block.ActiveFires || (block.Heat >= 0.30f && p.Age < p.Life)) {
				continue;
			}
			int const steps = std::max(1, static_cast<int>(std::ceil(d * 3.0f)));
			bool clear = true;
			for (int i = 1; i <= steps; ++i) {
				float const t = static_cast<float>(i) / steps;
				if (!Is_Cell_Passable_For_Crowd(static_cast<int>(p.X + dx * t), static_cast<int>(p.Y + dy * t))) {
					clear = false;
					break;
				}
			}
			if (!clear) {
				continue;
			}
			float const score = p.Age >= p.Life ? ((max_range + 1.0f) - d) : (d < 0.6f ? 0.0f : 1.0f + Next_Rand());
			if (score > best) {
				best = score;
				Apply_Sidewalk_Lane_Spread(p.X, p.Y, site.DoorX, site.DoorY, p.SeedU, p.GoalX, p.GoalY);
				p.ShelterBuildingID = site.BuildingID;
			}
		}
		if (best == 0.0f) {
			// A lone building still has a short walk around its entrance.
			for (int i = 0; i < 8; ++i) {
				int const x = static_cast<int>(p.X) + static_cast<int>(Next_U32() % 3u) - 1;
				int const y = static_cast<int>(p.Y) + static_cast<int>(Next_U32() % 3u) - 1;
				if ((Static_Flags_At(x, y) & CELL_SIDEWALK) && Is_Cell_Passable_For_Crowd(x, y)) {
					p.GoalX = x + 0.5f;
					p.GoalY = y + 0.5f;
					p.ShelterBuildingID = -1;
					break;
				}
			}
		}
		return best >= 0.0f;
	}


	// Must this one wait before stepping on that cell? The way they go is the way they face.
	bool Check_Crosswalk_Signal_Wait(Pedestrian const & p, float next_x, float next_y, EnvironmentState const & env)
	{
		int const cx = static_cast<int>(std::floor(next_x));
		int const cy = static_cast<int>(std::floor(next_y));
		{
			std::vector<Cell> const * warned_ptr = &_FrameWarnedCrossings;
			std::vector<Cell> fallback_warned;
			if (!_FrameCachesReady) {
				RailTraffic::Collect_Warning_Crossings(fallback_warned);
				warned_ptr = &fallback_warned;
			}
			for (Cell const & wc : *warned_ptr) {
				if (std::max(std::abs(cx - static_cast<int>(wc.X)), std::abs(cy - static_cast<int>(wc.Y))) <= 1) {
					return true;
				}
			}
		}
		if ((Static_Flags_At(cx, cy) & CELL_ROAD) == 0u) {
			return false;
		}
		float const speed = CrowdMath::Pedestrian_Speed(p.Speed, false, false, env.Rain > 0.12f);
		int const ticks_per_cell = static_cast<int>(std::ceil(static_cast<float>(TrafficSignal::CLOCK_TICKS) / std::max(speed, 0.1f)));
		return RoadSignals::Walker_Must_Wait(cx, cy, static_cast<int>(p.FacingX * 256.0f), static_cast<int>(p.FacingY * 256.0f),
			ticks_per_cell, RoadSignals::Shown_Tick());
	}

	void Send_To_Flee(Pedestrian & p, float threat_x, float threat_y, bool immediate_sprint)
	{
		if (p.State == CrowdMath::STATE_DYING || p.State == CrowdMath::STATE_CORPSE || p.State == CrowdMath::STATE_SHELTERING) {
			return;
		}
		if (p.PanicCooldown > 0.0f || p.State == CrowdMath::STATE_FLEE || p.State == CrowdMath::STATE_STARTLED) {
			return;
		}
		p.PanicCooldown = 10.0f;
		p.ThreatX = threat_x;
		p.ThreatY = threat_y;
		p.ShelterBuildingID = -1;
		float sx = 0.0f;
		float sy = 0.0f;
		int sid = -1;
		if (Pick_Best_Shelter(p.X, p.Y, threat_x, threat_y, sx, sy, sid)) {
			Apply_Sidewalk_Lane_Spread(p.X, p.Y, sx, sy, p.SeedU, p.GoalX, p.GoalY);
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
			p.StateDuration = Rand_Range(3.5f, 6.0f);
		} else if (p.State != CrowdMath::STATE_FLEE) {
			p.State = CrowdMath::STATE_STARTLED;
			p.StateTimer = 0.0f;
			p.StateDuration = Rand_Range(0.20f, 0.48f);
		}
	}

	bool Spawn_Pedestrian(WardBlock & blk, EnvironmentState const & env, float sx, float sy, bool panicked = false, float threat_x = 0.0f, float threat_y = 0.0f)
	{
		int const slot = Allocate_Slot(panicked);
		if (slot < 0 || !Is_Cell_Passable_For_Crowd(static_cast<int>(sx), static_cast<int>(sy))) {
			return false;
		}

		Coord const sc = Cell_Float_To_Coord(sx, sy, 0.0f);
		if (!Is_Crowd_Visible(sc)) {
			return false;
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
		p.Speed = Rand_Range(0.52f, 0.82f);
		p.StridePhase = p.Seed * CrowdMath::TWO_PI;
		p.Life = Rand_Range(28.0f, 52.0f);
		bool const persona_umb = !_HasTokyoPersonas
			|| CrowdMath::Persona_Uses_Umbrella(static_cast<CrowdMath::TokyoPersona>(p.ArchetypeIdx % CrowdMath::TPERS_COUNT));
		p.HasUmbrella = persona_umb && CrowdMath::Should_Carry_Umbrella(env, CrowdMath::Hash_Float(p.SeedU ^ 0xA1B2C3D4u));
		p.ShroudFade = 1.0f;

		if (panicked) {
			Send_To_Flee(p, threat_x, threat_y, true);
		} else {
			Loiter(p);
		}
		return true;
	}

	void Check_Shelter_Evictions(EnvironmentState const & env)
	{
		for (int i = static_cast<int>(_Map.Shelters.size()) - 1; i >= 0; --i) {
			ShelterSite & s = _Map.Shelters[i];
			BuildingClass const * b = Find_Building_By_ID(s.BuildingID);
			bool const hub_ok = s.HubValid && b != nullptr && b->Class != nullptr
				&& static_cast<int>(b->Class->HeapID) == s.BuildingTypeID;
			if (Building_Is_Valid_Shelter(b, hub_ok)) {
				continue;
			}
			s.BuildingID = -1;
			int const evict_count = std::min<int>(static_cast<int>(s.Sheltered), 6);
			if (evict_count > 0) {
				float tx = s.DoorX;
				float ty = s.DoorY;
				if (b != nullptr) {
					Coord const bc = b->Center_Coord();
					tx = static_cast<float>(bc.X) / static_cast<float>(CELL_LEPTON_W);
					ty = static_cast<float>(bc.Y) / static_cast<float>(CELL_LEPTON_H);
				}
				WardBlock & blk = _Map.Blocks[s.Block];
				blk.ShelteredPeople = (blk.ShelteredPeople > s.Sheltered) ? static_cast<uint16_t>(blk.ShelteredPeople - s.Sheltered) : 0u;
				for (int k = 0; k < evict_count; ++k) {
					float const ox = s.DoorX + Rand_Range(-0.35f, 0.35f);
					float const oy = s.DoorY + Rand_Range(-0.35f, 0.35f);
					Spawn_Pedestrian(blk, env, ox, oy, true, tx, ty);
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
				if (res.Kind == CrowdMath::CRUSHER_DODGE && p.State != CrowdMath::STATE_FLEE) {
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

	void Update_Pedestrian(Pedestrian & p, EnvironmentState const & env, float dt_s)
	{
		p.Age += dt_s;
		p.PanicCooldown = std::max(0.0f, p.PanicCooldown - dt_s);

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
				if (Can_Step_Crowd(p.X, p.Y, nx, ny)) {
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
							if (s.Sheltered < 32u) {
								++s.Sheltered;
								++_Map.Blocks[s.Block].ShelteredPeople;
							}
							break;
						}
					}
				}
				p.Active = false;
			}
			return;
		}

		if (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT) {
			int const bx = std::clamp((static_cast<int>(p.X) - _Map.X0) / BLOCK_CELLS, 0, _Map.BW - 1);
			int const by = std::clamp((static_cast<int>(p.Y) - _Map.Y0) / BLOCK_CELLS, 0, _Map.BH - 1);
			WardBlock const & block = _Map.Blocks[by * _Map.BW + bx];
			if ((block.Heat >= 0.30f || block.ActiveFires) && p.PanicCooldown <= 0.0f) {
				Send_To_Flee(p, p.X, p.Y, false);
				return;
			}
		}
		if (p.State == CrowdMath::STATE_IDLE) {
			p.StateTimer += dt_s;
			if (p.StateTimer >= p.StateDuration) {
				if (Pick_Calm_Destination(p)) {
					p.State = CrowdMath::STATE_CALM;
				} else if (p.Age >= p.Life * 2.0f) {
					bool const in_vis = (p.X >= static_cast<float>(_Map.VisMinX) && p.X <= static_cast<float>(_Map.VisMaxX)
						&& p.Y >= static_cast<float>(_Map.VisMinY) && p.Y <= static_cast<float>(_Map.VisMaxY));
					if (!in_vis) {
						p.Active = false;
					} else {
						p.ShelterBuildingID = -1;
						p.State = CrowdMath::STATE_SHELTERING;
						p.StateTimer = 0.0f;
						p.StateDuration = 0.45f;
					}
				} else {
					Loiter(p);
				}
			}
			return;
		}

		if (p.State == CrowdMath::STATE_STARTLED) {
			p.StateTimer += dt_s;
			if (p.StateTimer >= p.StateDuration) {
				p.State = CrowdMath::STATE_FLEE;
				p.StateTimer = 0.0f;
				p.StateDuration = Rand_Range(3.5f, 6.0f);
			}
			return;
		}

		if (p.State == CrowdMath::STATE_CROSSWALK_WAIT) {
			p.StateTimer += dt_s;
			if (!Check_Crosswalk_Signal_Wait(p, p.ThreatX, p.ThreatY, env)) {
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
			if (p.ShelterBuildingID >= 0 && dist < 0.72f && Building_Is_Valid_Shelter(Find_Building_By_ID(p.ShelterBuildingID))) {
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
				Loiter(p);
				return;
			}
		} else if (dist < 0.45f) {
			if (p.Age >= p.Life && p.ShelterBuildingID >= 0
				&& Building_Is_Valid_Shelter(Find_Building_By_ID(p.ShelterBuildingID))) {
				p.State = CrowdMath::STATE_SHELTERING;
				p.StateTimer = 0.0f;
				p.StateDuration = 0.45f;
			} else if (p.Age >= p.Life * 2.0f) {
				bool const in_vis = (p.X >= static_cast<float>(_Map.VisMinX) && p.X <= static_cast<float>(_Map.VisMaxX)
					&& p.Y >= static_cast<float>(_Map.VisMinY) && p.Y <= static_cast<float>(_Map.VisMaxY));
				if (!in_vis) {
					p.Active = false;
				} else {
					float sx = 0.0f;
					float sy = 0.0f;
					int sid = -1;
					if (p.Age < p.Life * 3.0f && Pick_Best_Shelter(p.X, p.Y, p.X, p.Y, sx, sy, sid)) {
						p.GoalX = sx;
						p.GoalY = sy;
						p.ShelterBuildingID = sid;
						p.State = CrowdMath::STATE_CALM;
					} else {
						p.ShelterBuildingID = -1;
						p.State = CrowdMath::STATE_SHELTERING;
						p.StateTimer = 0.0f;
						p.StateDuration = 0.45f;
					}
				}
			} else {
				Loiter(p);
			}
			return;
		} else if (p.State == CrowdMath::STATE_CALM && p.Age >= p.Life * 3.0f) {
			bool const in_vis = (p.X >= static_cast<float>(_Map.VisMinX) && p.X <= static_cast<float>(_Map.VisMaxX)
				&& p.Y >= static_cast<float>(_Map.VisMinY) && p.Y <= static_cast<float>(_Map.VisMaxY));
			if (!in_vis) {
				p.Active = false;
			} else {
				p.ShelterBuildingID = -1;
				p.State = CrowdMath::STATE_SHELTERING;
				p.StateTimer = 0.0f;
				p.StateDuration = 0.45f;
			}
			return;
		}

		float const ux = dx / std::max(dist, 1.0e-3f);
		float const uy = dy / std::max(dist, 1.0e-3f);
		p.FacingX = ux;
		p.FacingY = uy;

		bool const fleeing = p.State == CrowdMath::STATE_FLEE;
		float const spd = CrowdMath::Pedestrian_Speed(p.Speed, fleeing, env.IonActive || env.IonLevel >= 0.35f, env.Rain > 0.12f);
		float const cadence = CrowdMath::Stride_Radians_Per_Second(spd, fleeing, p.SeedU);

		float const nx = p.X + ux * spd * dt_s;
		float const ny = p.Y + uy * spd * dt_s;

		if (p.State == CrowdMath::STATE_CALM) {
			int const cur_cx = static_cast<int>(std::floor(p.X));
			int const cur_cy = static_cast<int>(std::floor(p.Y));
			int const nxt_cx = static_cast<int>(std::floor(nx));
			int const nxt_cy = static_cast<int>(std::floor(ny));
			if ((cur_cx != nxt_cx || cur_cy != nxt_cy)
				&& (Static_Flags_At(cur_cx, cur_cy) & CELL_ROAD) == 0u
				&& Check_Crosswalk_Signal_Wait(p, nx, ny, env)) {
				// The place on the road they wait for; the goal is a door further on.
				p.ThreatX = nx;
				p.ThreatY = ny;
				p.State = CrowdMath::STATE_CROSSWALK_WAIT;
				p.StateTimer = 0.0f;
				return;
			}
		}

		if (Can_Step_Crowd(p.X, p.Y, nx, ny)) {
			p.X = nx;
			p.Y = ny;
			p.Vx = ux * spd;
			p.Vy = uy * spd;
			p.StridePhase += dt_s * cadence;
		} else {
			float slide = 0.0f;
			if (std::abs(nx - p.X) > 0.0001f && Can_Step_Crowd(p.X, p.Y, nx, p.Y)) {
				p.X = nx;
				slide = std::abs(ux);
			} else if (std::abs(ny - p.Y) > 0.0001f && Can_Step_Crowd(p.X, p.Y, p.X, ny)) {
				p.Y = ny;
				slide = std::abs(uy);
			}
			if (slide > 0.0f) {
				p.StridePhase += dt_s * cadence * slide;
			} else if (p.State == CrowdMath::STATE_FLEE && p.ShelterBuildingID >= 0 && dist < 0.85f
				&& Is_Cell_Passable_For_Crowd(static_cast<int>(std::floor(p.X)), static_cast<int>(std::floor(p.Y)))
				&& Building_Is_Valid_Shelter(Find_Building_By_ID(p.ShelterBuildingID))) {
				p.State = CrowdMath::STATE_SHELTERING;
				p.StateTimer = 0.0f;
				p.StateDuration = 0.30f;
			} else {
				Loiter(p);
			}
		}

		bool const allow_umb = !_HasTokyoPersonas
			|| CrowdMath::Persona_Uses_Umbrella(static_cast<CrowdMath::TokyoPersona>(p.ArchetypeIdx % CrowdMath::TPERS_COUNT));
		p.HasUmbrella = allow_umb
			&& (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT)
			&& CrowdMath::Should_Carry_Umbrella(env, CrowdMath::Hash_Float(p.SeedU ^ 0xA1B2C3D4u));
	}

	void Spawn_Tick(EnvironmentState const & env, std::vector<int> const & visible_blocks, float dt_s)
	{
		if (!_Map.HasUrbanPresence || _Map.Shelters.empty() || visible_blocks.empty() || CrowdMath::Is_Ion_Danger(env)) {
			return;
		}
		int base_cap = CrowdMath::Target_Cap(env.Density, env.Mode);
		if (base_cap > 0 && RoadTraffic::Is_Active()) {
			int const pct = RoadTrafficMath::Alert_Crowd_Percent(RoadTraffic::Civic_Alert_Level());
			base_cap = (pct > 0) ? ((base_cap * pct + 99) / 100) : 0;
		}
		int doors = 0;
		for (int index : visible_blocks) {
			WardBlock const & block = _Map.Blocks[index];
			if (CrowdMath::Block_Is_Urban_Viable(block)) {
				doors += block.ShelterCount;
			}
		}
		int const cap = std::max(0, std::min(base_cap, doors * 5) - SimCrowd::Live_Count_In_View());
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
			if (!in_vis && (p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_IDLE)) {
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
			ShelterSite * door = nullptr;
			uint32_t choices = 0;
			for (ShelterSite & s : _Map.Shelters) {
				if (s.Block != best_idx || (s.Sheltered && blk.AllClearTimer < 40.0f)) {
					continue;
				}
				int nearby = 0;
				for (Pedestrian const & other : _Peds) {
					if (other.Active && std::abs(other.X - s.DoorX) < 1.0f && std::abs(other.Y - s.DoorY) < 1.0f) {
						++nearby;
					}
				}
				if (nearby == 0 && (Next_U32() % ++choices) == 0u) {
					door = &s;
				}
			}
			if (door != nullptr && Spawn_Pedestrian(blk, env, door->DoorX + Rand_Range(-0.30f, 0.30f), door->DoorY + Rand_Range(-0.30f, 0.30f))) {
				if (door->Sheltered > 0u) {
					--door->Sheltered;
					if (blk.ShelteredPeople > 0u) {
						--blk.ShelteredPeople;
					}
				}
				++live_count;
			}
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
			if (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT || p.State == CrowdMath::STATE_STARTLED) {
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


	Pedestrian Drawn_Pedestrian(int slot)
	{
		Pedestrian p = _Peds[slot];
		auto & curb = _Crossings[slot];
		double const now = RenderInterp::Game_Seconds();
		if (p.State == CrowdMath::STATE_CROSSWALK_WAIT) {
			curb = { p.SeedU, now, p.X, p.Y, 0.0, p.StridePhase };
		} else {
			float const share = float(curb.Share(p.SeedU, now, p.State == CrowdMath::STATE_CALM));
			if (share < 1.0f) {
				p.X = std::lerp(float(curb.X), p.X, share);
				p.Y = std::lerp(float(curb.Y), p.Y, share);
				p.StridePhase = std::lerp(float(curb.Stride), p.StridePhase, share);
				if (share == 0.0f || p.StridePhase == float(curb.Stride)) p.State = CrowdMath::STATE_CROSSWALK_WAIT;
			}
		}
		if (p.State == CrowdMath::STATE_CROSSWALK_WAIT) p.Vx = p.Vy = 0.0f;
		return p;
	}


	/// What a pedestrian does, and how much of it is over where it is an action that ends (else below 0).
	DoType Select_Action(InfantryTypeClass const * it, Pedestrian const & p, float & anim_progress)
	{
		DoType doit = DO_WALK;
		anim_progress = -1.0f;

		CrowdMath::Gait const gait = CrowdMath::Pedestrian_Gait(p.State, it->IsCivilian);
		if (gait == CrowdMath::Gait::Ready) {
			doit = DO_STAND_READY;
			if (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CROSSWALK_WAIT) {
				auto const idle = CrowdMath::Idle_Clip(p.SeedU, RenderInterp::Seen_Seconds(),
					it->DoControls[DO_IDLE1].Count, it->DoControls[DO_IDLE2].Count, anim_progress);
				if (idle == CrowdMath::Idle::First) doit = DO_IDLE1;
				if (idle == CrowdMath::Idle::Second) doit = DO_IDLE2;
			}
		} else if (gait == CrowdMath::Gait::Prone) {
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
		} else if (gait == CrowdMath::Gait::Run && it->DoControls[DO_CRAWL].Count > 0) {
			// Civilian sheets store their upright panic run in the crawl slot.
			doit = DO_CRAWL;
		} else {
			doit = (it->DoControls[DO_WALK].Count > 0) ? DO_WALK : DO_STAND_READY;
		}
		return doit;
	}

	int Select_Sprite_Frame(InfantryTypeClass const * it, ShapeSet const * shapefile, InfantryFrames::Table const * in_betweens, Pedestrian const & p)
	{
		int const half_frames = std::max(1, shapefile->Get_Count() / 2);
		float anim_progress = -1.0f;
		DoType const doit = Select_Action(it, p, anim_progress);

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
		LightConvertClass * converter = ColorSchemes[scheme_idx]->Converter_For_Tint(r_tint, g_tint, b_tint);
		if (converter == nullptr) {
			return;
		}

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
		}
		if (fade <= 0.04f) {
			return;
		}

		Infantry3D::Passerby who;
		float progress = -1.0f;
		who.Type = it;
		who.Colours = converter;
		who.ID = p.SeedU;
		who.X = p.X;
		who.Y = p.Y;
		double const tick = RenderInterp::Tick_Ms() / 1000.0;
		who.GoesX = p.Vx * tick;
		who.GoesY = p.Vy * tick;
		who.Z = pos.Z;
		who.GroundZ = ground.Z;
		who.FacingX = p.FacingX;
		who.FacingY = p.FacingY;
		who.Doing = Select_Action(it, p, progress);
		who.Done = progress;
		who.Cycles = p.StridePhase / CrowdMath::TWO_PI;
		who.UnwrappedCycles = true;
		who.Brightness = brightness;
		who.Shown = fade;
		if (Infantry3D::Draw_Passerby(who)) {
			++_FrameSprites;
			++_FrameHdSprites;
			return;
		}

		int const wearer_id = static_cast<int>(p.SeedU & 0x7FFFFFFFu);
		Tc32WearerScope const wearer(wearer_id);
		InfantryFrames::Table const * in_betweens = nullptr;
		ShapeSet const * hd_sheet = Infantry_Visual_Sheet(*it, wearer_id, &in_betweens);
		ShapeSet const * shapefile = (hd_sheet != nullptr) ? hd_sheet : static_cast<ShapeSet const *>(it->Get_Image_Data());
		if (shapefile == nullptr || shapefile->Get_Count() < 2) {
			return;
		}
		int const shapenum = Select_Sprite_Frame(it, shapefile, in_betweens, p);
		int const shadow_frame = shapenum + shapefile->Get_Count() / 2;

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
		bool const proj_shadow = (p.Alt <= 2.0f);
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
			&& (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT);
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
				use_hd_umbrella = Infantry3D::Has_Model(*it) || Infantry_Visual_Sheet(*it, wearer_id, nullptr) != nullptr;
			}
		}
		// Isometric screen axes: screen X = fx - fy (right), screen Y = fx + fy (down/toward camera).
		float const screen_dx = p.FacingX - p.FacingY;
		float const screen_dy = p.FacingX + p.FacingY;
		float const screen_len = std::max(std::hypot(screen_dx, screen_dy), 1.0e-3f);
		float const tilt_x = std::clamp(screen_dx / screen_len, -1.0f, 1.0f);
		float const tilt_y = std::clamp(screen_dy / screen_len, -1.0f, 1.0f);
		float const stride_bob = (p.State == CrowdMath::STATE_CROSSWALK_WAIT || p.State == CrowdMath::STATE_IDLE) ? 0.0f : (std::sin(p.StridePhase * 2.0f) * 0.45f);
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
			dt_s = static_cast<float>(std::clamp(raw_now - _LastClockS, 0.0, 0.50));
			_LastClockS = raw_now;
		}
		// At the fast game speeds a frame is longer than a stride may be. In one step they would fall behind the traffic lights.
		int const steps = std::max(1, static_cast<int>(std::ceil(dt_s / 0.10f - 0.001f)));

		FrameCacheScope const frame_caches;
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
			for (int step = 0; step < steps; ++step) {
				for (Pedestrian & p : _Peds) {
					if (p.Active) {
						Update_Pedestrian(p, env, dt_s / static_cast<float>(steps));
					}
				}
				Resolve_Pedestrian_Anti_Clipping(dt_s / static_cast<float>(steps));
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
	_Crossings = {};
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
	_FrameBuildingsByID.clear();
	_FrameBurningBuildingIDs.clear();
	_FrameWarnedCrossings.clear();
	_FrameCachesReady = false;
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


void GpuCrowds::Preload_Models(void)
{
	if (Scen == nullptr) {
		return;
	}
	EnvironmentState const env = Sample_Environment();
	if (env.Density != CrowdMath::DENSITY_OFF && env.Mode != CrowdMath::MODE_NONE) {
		Resolve_Civilian_Types(env.IsUrbanTheater);
		for (InfantryTypeClass const * type : _CivTypes) {
			Infantry3D::Has_Model(*type);
		}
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
	for (int i = 0; i < MAX_PEDESTRIANS; ++i) {
		if (_Peds[i].Active) {
			Submit_Pedestrian_Sprite(Drawn_Pedestrian(i), cliprect);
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
	for (int i = 0; i < MAX_PEDESTRIANS; ++i) {
		if (_Peds[i].Active) {
			Submit_Pedestrian_Accessory(Drawn_Pedestrian(i), look, env, now_s);
		}
	}
}
