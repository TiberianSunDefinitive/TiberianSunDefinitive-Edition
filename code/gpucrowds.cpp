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
#include "cloak.hh"
#include "crowdmath.h"
#include "crowdschedule.h"
#include "crowdsteer.h"
#include "do.hh"
#include "draw.h"
#include "elevrail.h"
#include "fog.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infantry3d.h"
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
#include "urbandirector.h"
#include "urbandirectormath.h"
#include "urbangeofence.h"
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
	constexpr int MAX_SHELTER_SITES = 384;
	constexpr int MAX_VISIBLE_CRUSHERS = 64;
	constexpr int MAX_VISIBLE_AMBIENT_CARS = 32;

	constexpr uint8_t CELL_VOID = CrowdSteer::WCELL_VOID;
	constexpr uint8_t CELL_WALKABLE = CrowdSteer::WCELL_WALKABLE;
	constexpr uint8_t CELL_SIDEWALK = CrowdSteer::WCELL_SIDEWALK;
	constexpr uint8_t CELL_ROAD = CrowdSteer::WCELL_ROAD;
	constexpr uint8_t CELL_CONTAM = CrowdSteer::WCELL_CONTAM;
	constexpr uint8_t CELL_CROSSWALK = CrowdSteer::WCELL_CROSSWALK;
	constexpr uint8_t CELL_RAIL_XING = CrowdSteer::WCELL_RAIL_XING;
	constexpr uint8_t CELL_KOSENKYO = CrowdSteer::WCELL_KOSENKYO;

	struct Pedestrian {
		bool Active = false;
		ActorState State = CrowdMath::STATE_CALM;
		DeathKind Death = CrowdMath::DEATH_COLLAPSE;
		bool HasUmbrella = false;
		bool WaitingRail = false;
		bool EgressingBase = false;
		bool ShisaKanko = false;
		bool AtRainAwning = false;
		uint8_t PoiKind = CrowdSchedule::POI_NONE;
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
		float GlanceX = -1.0f;			// Directional glance target cell X (< 0 = none).
		float GlanceY = -1.0f;
		float GlanceTimer = 0.0f;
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
		CrowdSteer::WaypointRing Waypoints{};
	};

	struct ShelterSite {
		int Block = -1;
		int BuildingID = -1;
		int BuildingTypeID = -1;
		float DoorX = 0.0f;
		float DoorY = 0.0f;
		float DoorOutX = 0.0f;			// Facing-aware doorway threshold flush with wall.
		float DoorOutY = 0.0f;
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
		int32_t Z = 0;
		float Vx = 0.0f;
		float Vy = 0.0f;
		float CrushRadius = 0.55f;
		float DodgeRadius = 1.85f;
		bool IsCrusher = true;
	};

	struct VisibleTrainSample {
		float X = 0.0f;
		float Y = 0.0f;
		int32_t Z = 0;
	};

	// Safe POD value snapshot of a BuildingClass for the active render pass (ZERO raw pointers cached!).
	struct BuildingSnapshot {
		int ID = -1;
		int TypeID = -1;
		int HouseID = -1;
		int16_t OriginX = 0;
		int16_t OriginY = 0;
		int16_t Width = 1;
		int16_t Height = 1;
		float CenterX = 0.0f;
		float CenterY = 0.0f;
		bool ActiveFire = false;
		bool ValidShelter = false;
		bool HubValid = false;
		bool VisuallyVisible = false;
	};

	struct BaseMemberBox {
		int16_t MinX = 0;
		int16_t MinY = 0;
		int16_t MaxX = 0;
		int16_t MaxY = 0;
		int8_t HouseID = -1;
	};

	struct ShelterIdEntry {
		int BuildingID = -1;
		int Index = -1;
	};

	struct PendingGpuAccessory {
		uint8_t Kind = 0u;				// 0=ground stain, 1=burn flame, 2=umbrella
		uint8_t Death = 0u;
		bool UseHdUmbrella = false;
		bool StaticStance = false;
		float Sx = 0.0f;
		float Sy = 0.0f;
		float Gx = 0.0f;
		float Gy = 0.0f;
		float GroundZ = 0.0f;
		float Seed = 0.0f;
		float AgeNorm = 0.0f;
		float FadeAlpha = 1.0f;
		float FacingX = 1.0f;
		float FacingY = 0.0f;
		float StridePhase = 0.0f;
		float HeightPx = 16.0f;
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
		int ScreenMinX = 0;
		int ScreenMinY = 0;
		int ScreenMaxX = 0;
		int ScreenMaxY = 0;
		int VisMinX = 0;
		int VisMinY = 0;
		int VisMaxX = 0;
		int VisMaxY = 0;
		uint32_t Stamp = 0;
		bool HasUrbanPresence = false;
		std::vector<uint8_t> Static;
		std::vector<uint8_t> KosenkyoKind;	// 0=none, 1=JPRP11 stair, 2=JPRP10 span
		std::vector<WardBlock> Blocks;
		std::vector<ShelterSite> Shelters;
		uint16_t PoiCount = 0u;
		std::array<CrowdSchedule::PoiEntry, CrowdSchedule::MAX_POIS> Pois{};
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

	// Per-pass POD building/fire/base caches (flat reusable vectors, zero raw pointers, invalidated on scope exit).
	std::vector<BuildingSnapshot> _FrameBuildings;
	std::vector<int> _FrameBurningBuildingIDs;
	std::vector<BaseMemberBox> _FrameVisibleBaseMembers;
	std::vector<Cell> _FrameWarnedCrossings;
	bool _FrameCachesReady = false;
	// Spatial shelter hash + per-frame cached inbound counts (eliminates O(N * 384) blast spike).
	CrowdSteer::SpatialHash<MAX_SHELTER_SITES, 128> _ShelterGrid{};
	std::array<ShelterIdEntry, MAX_SHELTER_SITES> _ShelterByID{};
	int _ShelterByIDCount = 0;
	uint32_t _ShelterGridGen = 0u;
	uint32_t _ShelterListGen = 1u;
	std::array<uint8_t, MAX_SHELTER_SITES> _FrameShelterInbound{};
	unsigned _FrameShelterInboundPic = ~0u;
	CrowdSteer::WalkPlannerScratch _WalkScratch{};
	int _ReplansThisFrame = 0;
	std::array<PendingGpuAccessory, MAX_PEDESTRIANS> _PendingAccessories{};
	int _PendingAccessoryCount = 0;
	unsigned _PendingAccessoryPicture = ~0u;

	bool Is_Building_Visible_To_Player(BuildingClass const * b)
	{
		if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
			return false;
		}
		if (Debug_Map || Debug_Unshroud) {
			return true;
		}
		if (b->Visual_Character(false, PlayerPtr) == VISUAL_HIDDEN) {
			return false;
		}
		bool const friendly = b->IsOwnedByPlayer
			|| (PlayerPtr != nullptr && b->House != nullptr && PlayerPtr->Is_Ally(b->House));
		if (!friendly && ((b->TranslucencyLevel == 15 && !b->Is_Sensed_By_Player()) || b->Class->IsInvisibleInGame)) {
			return false;
		}
		return true;
	}

	bool Is_Coord_Locally_Visible_Crowd(Coord const & c)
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

	bool Has_Cached_Fire_ID(int building_id)
	{
		return std::binary_search(_FrameBurningBuildingIDs.begin(), _FrameBurningBuildingIDs.end(), building_id);
	}

	BuildingSnapshot Make_Building_Snapshot(BuildingClass const * b, bool use_fire_cache)
	{
		BuildingSnapshot snap{};
		if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
			return snap;
		}
		snap.ID = b->Fetch_ID();
		snap.TypeID = static_cast<int>(b->Class->HeapID);
		snap.HouseID = (b->House != nullptr) ? static_cast<int>(b->House->HeapID) : -1;
		snap.OriginX = static_cast<int16_t>(b->PositionCell.X);
		snap.OriginY = static_cast<int16_t>(b->PositionCell.Y);
		snap.Width = static_cast<int16_t>(std::max(1, static_cast<int>(b->Class->Width())));
		snap.Height = static_cast<int16_t>(std::max(1, static_cast<int>(b->Class->Height())));
		Coord const bc = b->Center_Coord();
		snap.CenterX = static_cast<float>(bc.X) / static_cast<float>(CELL_LEPTON_W);
		snap.CenterY = static_cast<float>(bc.Y) / static_cast<float>(CELL_LEPTON_H);

		bool const vis = Is_Building_Visible_To_Player(b);
		bool const coord_vis = Is_Coord_Locally_Visible_Crowd(bc) || Is_Coord_Locally_Visible_Crowd(b->PositionCell.As_Coord());
		snap.VisuallyVisible = vis && coord_vis;

		// Rule S1 & S5: NEVER inspect live ActiveFire, Cargo, or live Health for hidden/cloaked or fogged buildings!
		if (!snap.VisuallyVisible) {
			snap.ActiveFire = false;
			snap.HubValid = false;
			snap.ValidShelter = false;
			return snap;
		}

		bool active_fire = false;
		if (use_fire_cache) {
			active_fire = Has_Cached_Fire_ID(snap.ID);
		} else {
			for (int i = 0; i < Anims.Count(); ++i) {
				AnimClass const * anim = Anims[i];
				if (anim == nullptr || !anim->IsActive || anim->IsInLimbo || anim->Class == nullptr) continue;
				if (anim->Class->Damage <= 0.0) continue;
				if (anim->xObject == b || anim->BuildingOwner == b) {
					active_fire = true;
					break;
				}
			}
		}
		snap.ActiveFire = active_fire;

		bool comm = false;
		bool subway = false;
		uint16_t const hub = CrowdMath::Building_Hub_Score(b->Class->IniName, b->Class->CanBeOccupied, b->Class->IsTechBuilding, comm, subway);
		snap.HubValid = (hub > 0u);
		bool const healthy = (Rule == nullptr) || (b->Get_Health_Ratio() > Rule->ConditionYellow);
		snap.ValidShelter = snap.HubValid
			&& !b->Class->IsInvisibleInGame
			&& !b->Class->IsWall
			&& healthy
			&& (b->Cargo.How_Many() == 0)
			&& !active_fire;
		return snap;
	}

	struct FrameCacheScope {
		FrameCacheScope(void) {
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
					_FrameBurningBuildingIDs.push_back(anim->xObject->Fetch_ID());
				}
				if (anim->BuildingOwner != nullptr) {
					_FrameBurningBuildingIDs.push_back(anim->BuildingOwner->Fetch_ID());
				}
			}
			std::sort(_FrameBurningBuildingIDs.begin(), _FrameBurningBuildingIDs.end());
			_FrameBurningBuildingIDs.erase(
				std::unique(_FrameBurningBuildingIDs.begin(), _FrameBurningBuildingIDs.end()),
				_FrameBurningBuildingIDs.end());

			_FrameBuildings.clear();
			_FrameVisibleBaseMembers.clear();
			int const bcount = std::max(Buildings.Count(), 0);
			if (static_cast<int>(_FrameBuildings.capacity()) < bcount) {
				_FrameBuildings.reserve(static_cast<size_t>(bcount));
			}
			for (int i = 0; i < bcount; ++i) {
				BuildingClass const * b = Buildings[i];
				if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
					continue;
				}
				BuildingSnapshot const snap = Make_Building_Snapshot(b, true);
				if (snap.ID >= 0) {
					_FrameBuildings.push_back(snap);
					bool const combat_house = (b->House != nullptr && b->House->Class != nullptr && !b->House->Class->IsMultiplayPassive);
					if (snap.VisuallyVisible && combat_house && snap.HouseID >= 0 && snap.HouseID < 127) {
						BaseMemberBox m;
						m.MinX = snap.OriginX;
						m.MinY = snap.OriginY;
						m.MaxX = static_cast<int16_t>(snap.OriginX + snap.Width - 1);
						m.MaxY = static_cast<int16_t>(snap.OriginY + snap.Height - 1);
						m.HouseID = static_cast<int8_t>(snap.HouseID);
						_FrameVisibleBaseMembers.push_back(m);
					}
				}
			}
			std::sort(_FrameBuildings.begin(), _FrameBuildings.end(),
				[](BuildingSnapshot const & a, BuildingSnapshot const & b) { return a.ID < b.ID; });

			// Also include FoggedObjectClass building ghosts so fogged known enemy bases avoid L-shaped AABB bleed.
			if (Scen != nullptr && Scen->Special.IsFogOfWar && !Debug_Map && !Debug_Unshroud) {
				for (int i = 0; i < FoggedObjectClass::FoggyObjects.Count(); ++i) {
					FoggedObjectClass * f = FoggedObjectClass::FoggyObjects[i];
					if (f == nullptr || !f->CanDraw || f->RTTI != RTTI_BUILDING
						|| f->House == nullptr || f->House->Class == nullptr || f->House->Class->IsMultiplayPassive) {
						continue;
					}
					int const hid = static_cast<int>(f->House->HeapID);
					if (hid < 0 || hid >= 127) {
						continue;
					}
					Cell const fc = f->Position.As_Cell();
					int bw = 1;
					int bh = 1;
					ObjectTypeClass const * head_type = f->Get_Head_Record_Object_Type();
					if (head_type != nullptr && head_type->RTTI == RTTI_BUILDINGTYPE) {
						BuildingTypeClass const * bt = static_cast<BuildingTypeClass const *>(head_type);
						bw = std::max(1, static_cast<int>(bt->Width()));
						bh = std::max(1, static_cast<int>(bt->Height()));
					}
					BaseMemberBox m;
					m.MinX = static_cast<int16_t>(fc.X);
					m.MinY = static_cast<int16_t>(fc.Y);
					m.MaxX = static_cast<int16_t>(fc.X + bw - 1);
					m.MaxY = static_cast<int16_t>(fc.Y + bh - 1);
					m.HouseID = static_cast<int8_t>(hid);
					_FrameVisibleBaseMembers.push_back(m);
				}
			}

			if (UrbanDirector::Get_Presentation_Snapshot().Cap == UrbanDirectorMath::Capability::Disabled) {
				_FrameWarnedCrossings.clear();
				RailTraffic::Collect_Warning_Crossings(_FrameWarnedCrossings);
			}
			_FrameCachesReady = true;
		}
		~FrameCacheScope(void) {
			// Unconditionally invalidate on scope exit so snapshots never outlive the render pass across Logic.AI/Queue_AI!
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
			if ((img == nullptr || img->Get_Count() < 16) && !Infantry3D::Has_Model(*it)) {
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

	uint8_t Static_Flags_At(int cx, int cy)
	{
		int const lx = cx - _Map.X0;
		int const ly = cy - _Map.Y0;
		if (lx < 0 || ly < 0 || lx >= _Map.W || ly >= _Map.H) {
			return CELL_VOID;
		}
		return _Map.Static[static_cast<size_t>(ly) * static_cast<size_t>(_Map.W) + static_cast<size_t>(lx)];
	}

	uint8_t Kosenkyo_Kind_At(int cx, int cy)
	{
		int const lx = cx - _Map.X0;
		int const ly = cy - _Map.Y0;
		if (lx < 0 || ly < 0 || lx >= _Map.W || ly >= _Map.H || _Map.KosenkyoKind.empty()) {
			return 0u;
		}
		return _Map.KosenkyoKind[static_cast<size_t>(ly) * static_cast<size_t>(_Map.W) + static_cast<size_t>(lx)];
	}

	int Base_Terrain_Z_At(float cx, float cy)
	{
		int const ix = std::clamp(static_cast<int>(std::floor(cx)), 0, MAP_CELL_W - 1);
		int const iy = std::clamp(static_cast<int>(std::floor(cy)), 0, MAP_CELL_H - 1);
		int const wx = std::clamp(static_cast<int>(cx * static_cast<float>(CELL_LEPTON_W)), 0, MAP_CELL_W * CELL_LEPTON_W - 1);
		int const wy = std::clamp(static_cast<int>(cy * static_cast<float>(CELL_LEPTON_H)), 0, MAP_CELL_H * CELL_LEPTON_H - 1);
		Coord ground(wx, wy, 0);
		int gz = Map.Get_Height_GL(ground);
		if (gz == 0 && Map.Is_Valid(Cell(ix, iy))) {
			gz = Map[Cell(ix, iy)].Cell_Coord().Z;
		}
		return gz;
	}

	Coord Cell_Float_To_Coord(float cx, float cy, float alt_leptons = 0.0f)
	{
		int const ix = std::clamp(static_cast<int>(std::floor(cx)), 0, MAP_CELL_W - 1);
		int const iy = std::clamp(static_cast<int>(std::floor(cy)), 0, MAP_CELL_H - 1);
		int const wx = std::clamp(static_cast<int>(cx * static_cast<float>(CELL_LEPTON_W)), 0, MAP_CELL_W * CELL_LEPTON_W - 1);
		int const wy = std::clamp(static_cast<int>(cy * static_cast<float>(CELL_LEPTON_H)), 0, MAP_CELL_H * CELL_LEPTON_H - 1);
		Coord ground(wx, wy, Base_Terrain_Z_At(cx, cy));
		uint8_t const kk = Kosenkyo_Kind_At(ix, iy);
		if (kk != 0u) {
			int32_t const rx = std::clamp(static_cast<int32_t>((cx - static_cast<float>(ix)) * 256.0f), 0, 256);
			int32_t const ry = std::clamp(static_cast<int32_t>((cy - static_cast<float>(iy)) * 256.0f), 0, 256);
			auto const is_ground_exit = [](int nx, int ny) -> bool {
				return Kosenkyo_Kind_At(nx, ny) == 0u
					&& (Static_Flags_At(nx, ny) & CELL_SIDEWALK) != 0u;
			};
			ground.Z += CrowdSteer::Compute_Kosenkyo_Cell_Lift(
				kk,
				Kosenkyo_Kind_At(ix + 1, iy),
				Kosenkyo_Kind_At(ix - 1, iy),
				Kosenkyo_Kind_At(ix, iy + 1),
				Kosenkyo_Kind_At(ix, iy - 1),
				is_ground_exit(ix + 1, iy),
				is_ground_exit(ix - 1, iy),
				is_ground_exit(ix, iy + 1),
				is_ground_exit(ix, iy - 1),
				rx, ry);
		}
		ground.Z += static_cast<int>(std::lround(alt_leptons));
		return ground;
	}

	bool Cell_Has_Building_For_Crowd(int cx, int cy)
	{
		Cell const where(cx, cy);
		if (!Map.Is_Valid(where)) {
			return false;
		}
		CellClass const & cell = Map[where];
		// Rule S1: treat hidden/cloaked enemy buildings as absent so visual crowds never steer around invisible bases.
		BuildingClass const * b = cell.Cell_Building();
		return b != nullptr && Is_Building_Visible_To_Player(b);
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
		if ((f & CELL_KOSENKYO) != 0u) {
			return !Cell_Has_Building_For_Crowd(cx, cy) && cell.Land_Type() != LAND_WALL;
		}
		if (Cell_Has_Building_For_Crowd(cx, cy) || cell.Land_Type() == LAND_WALL) {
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

	bool Is_Unsealed_Eviction_Cell_Crowd(int cx, int cy)
	{
		if (!Is_Cell_Passable_For_Crowd(cx, cy)) {
			return false;
		}
		static constexpr int DX4[4] = { 0, 1, 0, -1 };
		static constexpr int DY4[4] = { -1, 0, 1, 0 };
		for (int d = 0; d < 4; ++d) {
			if (Is_Cell_Passable_For_Crowd(cx + DX4[d], cy + DY4[d])) {
				return true;
			}
		}
		return false;
	}

	// Shared cliff/diagonal/forbid_road parity with SimCrowd (C-04..05).
	bool Can_Step_Crowd(float from_x, float from_y, float to_x, float to_y, bool forbid_road = false)
	{
		int const from_cx = static_cast<int>(std::floor(from_x));
		int const from_cy = static_cast<int>(std::floor(from_y));
		int const to_cx = static_cast<int>(std::floor(to_x));
		int const to_cy = static_cast<int>(std::floor(to_y));
		if (!Is_Cell_Passable_For_Crowd(to_cx, to_cy)) {
			return false;
		}
		if (forbid_road && (Static_Flags_At(to_cx, to_cy) & CELL_ROAD) != 0u) {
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
		int const from_z = Base_Terrain_Z_At(from_x, from_y);
		int const to_z = Base_Terrain_Z_At(to_x, to_y);
		if (CrowdSteer::Has_Cliff_Delta(from_z, to_z, LEVEL_LEPTON_H)) {
			return false;
		}
		if (from_cx != to_cx && from_cy != to_cy) {
			if (!Is_Cell_Passable_For_Crowd(to_cx, from_cy) || !Is_Cell_Passable_For_Crowd(from_cx, to_cy)) {
				return false;
			}
			if (forbid_road && (((Static_Flags_At(to_cx, from_cy) & CELL_ROAD) != 0u)
				|| ((Static_Flags_At(from_cx, to_cy) & CELL_ROAD) != 0u))) {
				return false;
			}
			int const f1z = Base_Terrain_Z_At(static_cast<float>(to_cx) + 0.5f, static_cast<float>(from_cy) + 0.5f);
			int const f2z = Base_Terrain_Z_At(static_cast<float>(from_cx) + 0.5f, static_cast<float>(to_cy) + 0.5f);
			if (CrowdSteer::Has_Cliff_Delta(from_z, f1z, LEVEL_LEPTON_H)
				|| CrowdSteer::Has_Cliff_Delta(from_z, f2z, LEVEL_LEPTON_H)) {
				return false;
			}
		}
		return true;
	}

	// Rule S5: Client-local shroud/fog-filtered geofence & threat query via PresentationSnapshot::LocalGeo.
	struct LocalGeoCellInfo {
		bool InKnownBase = false;
		float BaseEgressX = 0.0f;
		float BaseEgressY = 0.0f;
		uint16_t VisibleCombatHeat = 0u;
		uint16_t VisibleFireHeat = 0u;
		uint8_t VisibleDistrictAlert = 0u;
		uint16_t VisibleLayerBits = 0u;
	};

	LocalGeoCellInfo Query_Local_Geo(int cx, int cy)
	{
		LocalGeoCellInfo info{};
		UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
		if (snap.Cap == UrbanDirectorMath::Capability::Disabled) {
			return info;
		}
		UrbanDirectorMath::LocalGeoView const & lg = snap.LocalGeo;

		// Check locally-known military bases ONLY (shrouded enemy bases are absent from VisibleBases).
		// Test against chamfered visible/fog-known building footprints to eliminate L-shaped AABB courtyard bleed!
		for (uint8_t i = 0u; i < lg.BaseBoxCount; ++i) {
			UrbanDirectorMath::LocalBaseBox const & b = lg.VisibleBases[i];
			if (cx < b.MinX - 2 || cx > b.MaxX + 2 || cy < b.MinY - 2 || cy > b.MaxY + 2) {
				continue;
			}
			bool found_any_member = false;
			bool in_member = false;
			float best_d2 = 1.0e9f;
			float best_cx = 0.5f * static_cast<float>(b.MinX + b.MaxX);
			float best_cy = 0.5f * static_cast<float>(b.MinY + b.MaxY);
			for (BaseMemberBox const & m : _FrameVisibleBaseMembers) {
				if (m.HouseID != b.HouseIndex) {
					continue;
				}
				if (m.MaxX < b.MinX || m.MinX > b.MaxX || m.MaxY < b.MinY || m.MinY > b.MaxY) {
					continue;
				}
				found_any_member = true;
				if (CrowdMath::Point_In_Chamfer_Footprint(cx, cy, m.MinX, m.MinY, m.MaxX, m.MaxY, 2)) {
					in_member = true;
					float const mcx = 0.5f * static_cast<float>(m.MinX + m.MaxX);
					float const mcy = 0.5f * static_cast<float>(m.MinY + m.MaxY);
					float const mdx = static_cast<float>(cx) - mcx;
					float const mdy = static_cast<float>(cy) - mcy;
					float const d2 = mdx * mdx + mdy * mdy;
					if (d2 < best_d2) {
						best_d2 = d2;
						best_cx = mcx;
						best_cy = mcy;
					}
				}
			}
			bool const hit = found_any_member
				? in_member
				: CrowdMath::Point_In_Chamfer_Footprint(cx, cy, b.MinX, b.MinY, b.MaxX, b.MaxY, 2);
			if (hit) {
				info.InKnownBase = true;
				float dx = static_cast<float>(cx) - best_cx;
				float dy = static_cast<float>(cy) - best_cy;
				float const len = std::hypot(dx, dy);
				if (len > 0.01f) {
					info.BaseEgressX = dx / len;
					info.BaseEgressY = dy / len;
				} else {
					info.BaseEgressX = 1.0f;
					info.BaseEgressY = 0.0f;
				}
				break;
			}
		}

		Rect const & area = Map.MapRect;
		int const ox = std::max(0, area.X);
		int const oy = std::max(0, area.Y);
		int const sx = (cx - ox) / UrbanDirectorMath::SECTOR_CELLS;
		int const sy = (cy - oy) / UrbanDirectorMath::SECTOR_CELLS;
		for (uint8_t i = 0u; i < lg.SectorCount; ++i) {
			UrbanDirectorMath::LocalGeoSectorSummary const & s = lg.Sectors[i];
			if (s.Valid && s.SectorX == sx && s.SectorY == sy) {
				info.VisibleLayerBits = s.VisibleLayerBits;
				info.VisibleCombatHeat = s.VisibleCombatHeat;
				info.VisibleFireHeat = s.VisibleFireHeat;
				info.VisibleDistrictAlert = s.VisibleDistrictAlert;
				break;
			}
		}
		return info;
	}

	bool Building_Has_Active_Fire(BuildingClass const * b)
	{
		if (b == nullptr) {
			return false;
		}
		if (_FrameCachesReady) {
			return Has_Cached_Fire_ID(b->Fetch_ID());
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
		if (!Is_Building_Visible_To_Player(b)) {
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

	bool Lookup_Building_Snapshot(int id, BuildingSnapshot & out)
	{
		if (id < 0) {
			return false;
		}
		if (_FrameCachesReady) {
			auto const it = std::lower_bound(_FrameBuildings.begin(), _FrameBuildings.end(), id,
				[](BuildingSnapshot const & s, int key) { return s.ID < key; });
			if (it != _FrameBuildings.end() && it->ID == id) {
				out = *it;
				return true;
			}
			return false;
		}
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b != nullptr && b->IsActive && !b->IsInLimbo && b->Fetch_ID() == id) {
				out = Make_Building_Snapshot(b, false);
				return out.ID >= 0;
			}
		}
		return false;
	}

	bool Building_Is_Valid_Shelter_By_ID(int id, int expected_type_id = -1, BuildingSnapshot * out_snap = nullptr)
	{
		BuildingSnapshot snap{};
		if (!Lookup_Building_Snapshot(id, snap)) {
			return false;
		}
		if (out_snap != nullptr) {
			*out_snap = snap;
		}
		if (expected_type_id >= 0 && snap.TypeID != expected_type_id) {
			return false;
		}
		return snap.ValidShelter;
	}

	bool Find_Building_Door_Cell(BuildingClass const * b, float & door_x, float & door_y, float & out_x, float & out_y)
	{
		if (b == nullptr || b->Class == nullptr) {
			return false;
		}
		int const bw = std::max(1, static_cast<int>(b->Class->Width()));
		int const bh = std::max(1, static_cast<int>(b->Class->Height()));
		int const x0 = static_cast<int>(b->PositionCell.X);
		int const y0 = static_cast<int>(b->PositionCell.Y);
		CrowdSteer::DoorFacing const facing = CrowdSteer::Parse_Building_Facing(b->Class->IniName);
		int fdx = 0;
		int fdy = 0;
		CrowdSteer::Facing_Outward_Delta(facing, fdx, fdy);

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
				bool const matches_facing = (fdy > 0 && dy == bh) || (fdy < 0 && dy == -1)
					|| (fdx > 0 && dx == bw) || (fdx < 0 && dx == -1);
				if (matches_facing) {
					score += 16;
				} else if (facing == CrowdSteer::DFACE_NONE && (dy == bh || dx == bw)) {
					score += 4;
				}
				if ((dy == bh || dy == -1) && dx == bw / 2) score += 2;
				if ((dx == bw || dx == -1) && dy == bh / 2) score += 2;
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
		int32_t dlx = 0, dly = 0, tlx = 0, tly = 0;
		CrowdSteer::Compute_Door_Threshold_Leptons(x0, y0, bw, bh, best_x, best_y, dlx, dly, tlx, tly);
		door_x = static_cast<float>(dlx) / static_cast<float>(CELL_LEPTON_W);
		door_y = static_cast<float>(dly) / static_cast<float>(CELL_LEPTON_H);
		out_x = static_cast<float>(tlx) / static_cast<float>(CELL_LEPTON_W);
		out_y = static_cast<float>(tly) / static_cast<float>(CELL_LEPTON_H);
		return true;
	}

	ShelterSite * Find_Or_Add_Shelter(BuildingClass const * b, float door_x, float door_y, float out_x, float out_y, float weight, bool is_commercial, bool is_subway)
	{
		int const id = b->Fetch_ID();
		int const type_id = (b->Class != nullptr) ? static_cast<int>(b->Class->HeapID) : -1;
		for (ShelterSite & s : _Map.Shelters) {
			if (s.BuildingID == id) {
				s.BuildingTypeID = type_id;
				s.DoorX = door_x;
				s.DoorY = door_y;
				s.DoorOutX = out_x;
				s.DoorOutY = out_y;
				s.Weight = weight;
				s.IsCommercial = is_commercial;
				s.IsSubway = is_subway;
				s.HubValid = true;
				s.LastSeenStamp = _Map.Stamp;
				++_ShelterListGen;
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
			s.DoorOutX = out_x;
			s.DoorOutY = out_y;
			s.Weight = weight;
			s.IsCommercial = is_commercial;
			s.IsSubway = is_subway;
			s.HubValid = true;
			s.LastSeenStamp = _Map.Stamp;
			++_ShelterListGen;
			return &s;
		}
		ShelterSite s;
		s.BuildingID = id;
		s.BuildingTypeID = type_id;
		s.DoorX = door_x;
		s.DoorY = door_y;
		s.DoorOutX = out_x;
		s.DoorOutY = out_y;
		s.Weight = weight;
		s.IsCommercial = is_commercial;
		s.IsSubway = is_subway;
		s.HubValid = true;
		s.LastSeenStamp = _Map.Stamp;
		_Map.Shelters.push_back(s);
		++_ShelterListGen;
		return &_Map.Shelters.back();
	}

	int32_t Effective_Unit_Z(UnitClass const * u)
	{
		int32_t uz = u->PositionCoord.Z;
		if (u->IsOnBridge) {
			Cell const uc = u->PositionCoord.As_Cell();
			if (Map.Is_Valid(uc)) {
				int32_t const bz = Map.Get_Height_GL(u->PositionCoord) + Map[uc].Bridge_Height_Leptons(u->PositionCoord);
				if (bz > uz) {
					uz = bz;
				}
			}
		}
		return uz;
	}

	void Ensure_Shelter_Spatial_Index(void)
	{
		if (_ShelterGridGen == _ShelterListGen) {
			return;
		}
		_ShelterGridGen = _ShelterListGen;
		_ShelterGrid.Clear();
		_ShelterByIDCount = 0;
		int const num_shelters = std::min<int>(static_cast<int>(_Map.Shelters.size()), MAX_SHELTER_SITES);
		for (int i = 0; i < num_shelters; ++i) {
			ShelterSite const & s = _Map.Shelters[static_cast<size_t>(i)];
			if (s.BuildingID < 0) {
				continue;
			}
			int const bx = static_cast<int>(std::floor(s.DoorX)) >> 4;
			int const by = static_cast<int>(std::floor(s.DoorY)) >> 4;
			_ShelterGrid.Insert(i, bx, by);
			_ShelterByID[static_cast<size_t>(_ShelterByIDCount++)] = { s.BuildingID, i };
		}
		std::sort(_ShelterByID.begin(), _ShelterByID.begin() + _ShelterByIDCount,
			[](ShelterIdEntry const & a, ShelterIdEntry const & b) {
				return (a.BuildingID != b.BuildingID) ? (a.BuildingID < b.BuildingID) : (a.Index < b.Index);
			});
		_FrameShelterInboundPic = ~0u;
	}

	int Lookup_Shelter_Index_By_ID(int building_id)
	{
		if (building_id < 0 || _ShelterByIDCount <= 0) {
			return -1;
		}
		auto const begin = _ShelterByID.begin();
		auto const end = begin + _ShelterByIDCount;
		auto const it = std::lower_bound(begin, end, building_id,
			[](ShelterIdEntry const & e, int id) { return e.BuildingID < id; });
		if (it != end && it->BuildingID == building_id) {
			return it->Index;
		}
		return -1;
	}

	void Ensure_Frame_Shelter_Inbound(void)
	{
		Ensure_Shelter_Spatial_Index();
		unsigned const pic = GpuMesh_Picture();
		if (_FrameShelterInboundPic == pic) {
			return;
		}
		_FrameShelterInboundPic = pic;
		_FrameShelterInbound.fill(0u);
		for (Pedestrian const & other : _Peds) {
			if (!other.Active || other.ShelterBuildingID < 0) {
				continue;
			}
			if (other.State != CrowdMath::STATE_FLEE && other.State != CrowdMath::STATE_STARTLED) {
				continue;
			}
			int const sidx = Lookup_Shelter_Index_By_ID(other.ShelterBuildingID);
			if (sidx >= 0 && _FrameShelterInbound[static_cast<size_t>(sidx)] < 250u) {
				++_FrameShelterInbound[static_cast<size_t>(sidx)];
			}
		}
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
		_Map.KosenkyoKind.assign(total, 0u);
		_Map.PoiCount = 0u;

		auto is_ground_rail_cell = [](CellClass const & cell) -> bool {
			if (cell.Is_Overlay_Rail_Bridge() || Overlay_Is_Elevated_Rail(cell.Overlay)) {
				return false;
			}
			return cell.Land_Type() == LAND_RAILROAD
				|| (cell.Overlay >= OVERLAY_TRAIN_01 && cell.Overlay <= OVERLAY_TRAIN_12);
		};

		auto is_road_or_pave_cell = [](Cell const & c) -> bool {
			if (!Map.Is_Valid(c)) return false;
			CellClass const & cell = Map[c];
			if (cell.Is_Tile_Dirt_Road()) return false;
			return cell.Land_Type() == LAND_ROAD
				|| cell.Is_Tile_Paved_Road() || cell.Is_Tile_Paved_Road_End()
				|| cell.Is_Tile_Paved_Road_Slope() || cell.Is_Tile_Narrow_Road()
				|| cell.Is_Tile_Road_Median()
				|| cell.Is_Tile_Pavement() || cell.Is_Tile_Misc_Pavement() || cell.Is_Tile_Footpath();
		};

		for (int y = 0; y < _Map.H; ++y) {
			for (int x = 0; x < _Map.W; ++x) {
				Cell const where(_Map.X0 + x, _Map.Y0 + y);
				if (!Map.Is_Valid(where)) {
					continue;
				}
				CellClass const & cell = Map[where];
				size_t const idx = static_cast<size_t>(y) * static_cast<size_t>(_Map.W) + static_cast<size_t>(x);
				uint8_t flags = 0u;

				bool const is_g_rail = is_ground_rail_cell(cell);
				bool is_open_rail_xing = false;
				if (is_g_rail) {
					auto check_axis = [&](int dx, int dy) -> bool {
						int neg = 0, pos = 0;
						while (neg < 3) {
							Cell const nc(where.X - dx * (neg + 1), where.Y - dy * (neg + 1));
							if (Map.Is_Valid(nc) && is_ground_rail_cell(Map[nc])) ++neg;
							else break;
						}
						while (pos < 3) {
							Cell const nc(where.X + dx * (pos + 1), where.Y + dy * (pos + 1));
							if (Map.Is_Valid(nc) && is_ground_rail_cell(Map[nc])) ++pos;
							else break;
						}
						if (neg + 1 + pos > 3) return false;
						return is_road_or_pave_cell(Cell(where.X - dx * (neg + 1), where.Y - dy * (neg + 1)))
							&& is_road_or_pave_cell(Cell(where.X + dx * (pos + 1), where.Y + dy * (pos + 1)));
					};
					is_open_rail_xing = check_axis(0, 1) || check_axis(1, 0);
				}

				bool const is_rail = (is_g_rail && !is_open_rail_xing) || cell.Is_Overlay_Rail_Bridge();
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

					if (is_open_rail_xing) {
						flags |= CELL_WALKABLE | CELL_RAIL_XING;
					} else if (is_pave) {
						flags |= CELL_WALKABLE | CELL_SIDEWALK;
					} else if (is_road) {
						flags |= CELL_WALKABLE | CELL_ROAD;
						int const fset = IsometricTileTypeClass::Further_Set(cell.ITType);
						if (fset >= 0 && HalfCliff::Is_Crosswalk_Set(fset)) {
							flags |= CELL_CROSSWALK;
						}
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

		// Mark JPRP10/11 Kosenkyo pedestrian overpasses and discover shipped Tokyo street POIs.
		for (int i = 0; i < Terrains.Count(); ++i) {
			TerrainClass const * t = Terrains[i];
			if (t == nullptr || !t->IsActive || t->IsInLimbo || t->Class == nullptr) {
				continue;
			}
			char const * tname = t->Class->IniName;
			Cell const tc = t->Get_Cell();
			int const lx = tc.X - _Map.X0;
			int const ly = tc.Y - _Map.Y0;
			if (lx < 0 || ly < 0 || lx >= _Map.W || ly >= _Map.H) {
				continue;
			}
			size_t const idx = static_cast<size_t>(ly) * static_cast<size_t>(_Map.W) + static_cast<size_t>(lx);
			if (CrowdMath::Starts_With_NoCase(tname, "JPRP10")) {
				if ((_Map.Static[idx] & CELL_CONTAM) == 0u) {
					_Map.Static[idx] = static_cast<uint8_t>((_Map.Static[idx] & ~CELL_VOID) | CELL_WALKABLE | CELL_SIDEWALK | CELL_KOSENKYO);
					_Map.KosenkyoKind[idx] = 2u;
				}
				continue;
			}
			if (CrowdMath::Starts_With_NoCase(tname, "JPRP11")) {
				if ((_Map.Static[idx] & CELL_CONTAM) == 0u) {
					_Map.Static[idx] = static_cast<uint8_t>((_Map.Static[idx] & ~CELL_VOID) | CELL_WALKABLE | CELL_SIDEWALK | CELL_KOSENKYO);
					_Map.KosenkyoKind[idx] = 1u;
				}
				continue;
			}
			if (_Map.PoiCount < static_cast<uint16_t>(CrowdSchedule::MAX_POIS)) {
				bool rain_shelter = false;
				CrowdSchedule::PoiKind const pk = CrowdSchedule::Classify_Prop_Poi(tname, rain_shelter);
				if (pk != CrowdSchedule::POI_NONE) {
					static constexpr int DX4[4] = { 0, 1, 0, -1 };
					static constexpr int DY4[4] = { 1, 0, -1, 0 };
					int stand_cx = -1;
					int stand_cy = -1;
					for (int d = 0; d < 4; ++d) {
						int const nx = tc.X + DX4[d];
						int const ny = tc.Y + DY4[d];
						int const nlx = nx - _Map.X0;
						int const nly = ny - _Map.Y0;
						if (nlx < 0 || nly < 0 || nlx >= _Map.W || nly >= _Map.H) continue;
						uint8_t const nf = _Map.Static[static_cast<size_t>(nly) * static_cast<size_t>(_Map.W) + static_cast<size_t>(nlx)];
						if ((nf & CELL_WALKABLE) != 0u && (nf & (CELL_CONTAM | CELL_ROAD)) == 0u) {
							stand_cx = nx;
							stand_cy = ny;
							break;
						}
					}
					if (stand_cx >= 0) {
						CrowdSchedule::PoiEntry & poi = _Map.Pois[_Map.PoiCount++];
						poi.X = stand_cx * CELL_LEPTON_W + (CELL_LEPTON_W / 2);
						poi.Y = stand_cy * CELL_LEPTON_H + (CELL_LEPTON_H / 2);
						CrowdSteer::Normalize_Dir256((tc.X - stand_cx) * 256, (tc.Y - stand_cy) * 256, poi.FaceX, poi.FaceY);
						poi.Kind = static_cast<uint8_t>(pk);
						poi.Flags = static_cast<uint8_t>(CrowdSchedule::POIF_ACTIVE
							| (rain_shelter ? CrowdSchedule::POIF_RAIN_SHELTER : 0u));
					}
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
				Coord const cell_coord = cell.Cell_Coord();
				if (Map.Is_Shrouded_Apparent(cell_coord)) {
					continue;
				}
				bool const is_fogged = (Scen != nullptr && Scen->Special.IsFogOfWar
					&& !Debug_Map && !Debug_Unshroud && Map.Is_Fogged_Apparent(cell_coord));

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

				// Rule S1 & S5: never inspect live ActiveFire, Cargo, Health, or Strength for fogged or cloaked/hidden buildings!
				if (is_fogged) {
					continue;
				}
				BuildingClass const * b = cell.Cell_Building();
				if (b != nullptr && b->PositionCell == where && Is_Building_Visible_To_Player(b)) {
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
							float out_x = 0.0f;
							float out_y = 0.0f;
							if (Find_Building_Door_Cell(b, door_x, door_y, out_x, out_y)) {
								float const w = static_cast<float>(hub) * 0.4f;
								if (ShelterSite * site = Find_Or_Add_Shelter(b, door_x, door_y, out_x, out_y, w, comm, subway)) {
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
		_Map.ScreenMinX = cmin_x;
		_Map.ScreenMinY = cmin_y;
		_Map.ScreenMaxX = cmax_x;
		_Map.ScreenMaxY = cmax_y;
		// Generous pan-cull margin strictly outside the visible viewport so pan-cull never pops inside the screen.
		_Map.VisMinX = cmin_x - BLOCK_CELLS - 4;
		_Map.VisMinY = cmin_y - BLOCK_CELLS - 4;
		_Map.VisMaxX = cmax_x + BLOCK_CELLS + 4;
		_Map.VisMaxY = cmax_y + BLOCK_CELLS + 4;

		// Keep client-local LocalGeoView fresh on paused camera pans and 144 Hz rapid panning (read-only snapshot export).
		UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
		if (snap.Cap != UrbanDirectorMath::Capability::Disabled) {
			UrbanDirectorMath::LocalGeoView const & lg = snap.LocalGeo;
			if (lg.SectorCount == 0u
				|| _Map.ScreenMinX < lg.CamMinCellX || _Map.ScreenMaxX > lg.CamMaxCellX
				|| _Map.ScreenMinY < lg.CamMinCellY || _Map.ScreenMaxY > lg.CamMaxCellY) {
				UrbanDirector::Export_Presentation_Snapshot();
			}
		}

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
		UrbanDirectorMath::ScenarioOverrides const & ovr = UrbanDirector::Scenario_Overrides();
		env.Mode = (ovr.CrowdModeOverride >= 0 && ovr.CrowdModeOverride <= 3)
			? static_cast<CrowdMath::ModeOverride>(ovr.CrowdModeOverride)
			: static_cast<CrowdMath::ModeOverride>(std::clamp(IonStormClass::Render_Crowds_Mode(), 0, 3));
		if (ovr.Enabled == UrbanDirectorMath::EnabledOverride::No) {
			env.Mode = CrowdMath::MODE_NONE;
		}
		// Gate urban crowds strictly to Tokyo urban environments (never Temperate/Snow/Desert/PNW maps).
		bool const enabled = (ovr.Enabled == UrbanDirectorMath::EnabledOverride::Yes)
			|| (env.IsUrbanTheater && RuleGate::Interactive_Crowds() && (Session.Type == GAME_NORMAL
				? (env.Mode == CrowdMath::MODE_SPARSE || env.Mode == CrowdMath::MODE_RICH)
				: Session.Options.UrbanCivilians));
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
		// Spatial 16-cell coarse hash + per-frame cached inbound counts (eliminates O(288 * 384) blast spike).
		Ensure_Frame_Shelter_Inbound();

		int32_t const px_lep = static_cast<int32_t>(std::lround(ped_x * static_cast<float>(CELL_LEPTON_W)));
		int32_t const py_lep = static_cast<int32_t>(std::lround(ped_y * static_cast<float>(CELL_LEPTON_H)));
		int32_t const tx_lep = static_cast<int32_t>(std::lround(threat_x * static_cast<float>(CELL_LEPTON_W)));
		int32_t const ty_lep = static_cast<int32_t>(std::lround(threat_y * static_cast<float>(CELL_LEPTON_H)));

		int const cbx = static_cast<int>(std::floor(ped_x)) >> 4;
		int const cby = static_cast<int>(std::floor(ped_y)) >> 4;
		int32_t best_score = -99999;
		int best_idx = -1;
		for (int oy = -1; oy <= 1; ++oy) {
			for (int ox = -1; ox <= 1; ++ox) {
				int const nbx = cbx + ox;
				int const nby = cby + oy;
				int const bucket = CrowdSteer::SpatialHash<MAX_SHELTER_SITES, 128>::Hash_Cell(nbx, nby);
				for (int16_t si = _ShelterGrid.Head[bucket]; si >= 0; si = _ShelterGrid.Next[si]) {
					if (_ShelterGrid.CellX[si] != nbx || _ShelterGrid.CellY[si] != nby) {
						continue;
					}
					int const idx = static_cast<int>(si);
					if (idx >= static_cast<int>(_Map.Shelters.size())) {
						continue;
					}
					ShelterSite const & s = _Map.Shelters[static_cast<size_t>(idx)];
					int const dcx = static_cast<int>(std::floor(s.DoorX));
					int const dcy = static_cast<int>(std::floor(s.DoorY));
					if (s.BuildingID < 0 || !Is_Cell_Passable_For_Crowd(dcx, dcy)) {
						continue;
					}
					LocalGeoCellInfo const lg = Query_Local_Geo(dcx, dcy);
					if (lg.InKnownBase) {
						continue;
					}
					int32_t const sx_lep = static_cast<int32_t>(std::lround(s.DoorX * static_cast<float>(CELL_LEPTON_W)));
					int32_t const sy_lep = static_cast<int32_t>(std::lround(s.DoorY * static_cast<float>(CELL_LEPTON_H)));
					uint16_t const hub_w = static_cast<uint16_t>(std::clamp(static_cast<int>(std::lround(s.Weight * 2.5f)), 1, 20));
					int32_t const sc = CrowdSteer::Score_Shelter_Balanced(
						px_lep, py_lep, tx_lep, ty_lep,
						sx_lep, sy_lep, hub_w, s.IsSubway,
						_FrameShelterInbound[static_cast<size_t>(idx)], lg.VisibleCombatHeat,
						false, tx_lep, ty_lep);
					if (sc > best_score) {
						best_score = sc;
						best_idx = idx;
					}
				}
			}
		}
		if (best_idx < 0 || best_score < -2500) {
			return false;
		}
		if (_FrameShelterInbound[static_cast<size_t>(best_idx)] < 250u) {
			++_FrameShelterInbound[static_cast<size_t>(best_idx)];
		}
		out_x = _Map.Shelters[static_cast<size_t>(best_idx)].DoorX;
		out_y = _Map.Shelters[static_cast<size_t>(best_idx)].DoorY;
		out_id = _Map.Shelters[static_cast<size_t>(best_idx)].BuildingID;
		return true;
	}

	void Loiter(Pedestrian & p, bool keep_poi = false, float custom_duration_s = -1.0f)
	{
		p.State = CrowdMath::STATE_IDLE;
		p.StateTimer = 0.0f;
		p.StateDuration = (custom_duration_s > 0.0f)
			? custom_duration_s
			: (keep_poi ? Rand_Range(2.4f, 5.2f) : Rand_Range(1.8f, 5.5f));
		p.Vx = p.Vy = 0.0f;
		p.Waypoints.Clear();
		if (!keep_poi) {
			p.PoiKind = CrowdSchedule::POI_NONE;
			p.ShisaKanko = false;
			p.AtRainAwning = false;
			p.GlanceX = -1.0f;
			p.GlanceY = -1.0f;
			p.GlanceTimer = 0.0f;
		}
	}

	void Apply_Sidewalk_Lane_Spread(float from_x, float from_y, float goal_x, float goal_y, uint32_t seed_u, bool is_urban_tokyo, float & out_x, float & out_y)
	{
		float const dx = goal_x - from_x;
		float const dy = goal_y - from_y;
		float const len = std::hypot(dx, dy);
		int16_t fx256 = 256;
		int16_t fy256 = 0;
		if (len > 1.0e-3f) {
			fx256 = static_cast<int16_t>(std::lround((dx / len) * 256.0f));
			fy256 = static_cast<int16_t>(std::lround((dy / len) * 256.0f));
		}
		int32_t off_x_lep = 0;
		int32_t off_y_lep = 0;
		CrowdSteer::Compute_LHT_Sublane_Offset(fx256, fy256, seed_u, CrowdSteer::Pass_Sign(is_urban_tokyo), off_x_lep, off_y_lep);
		float const cx = goal_x + static_cast<float>(off_x_lep) / static_cast<float>(CELL_LEPTON_W);
		float const cy = goal_y + static_cast<float>(off_y_lep) / static_cast<float>(CELL_LEPTON_H);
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
		int const cur_cx = static_cast<int>(std::floor(p.X));
		int const cur_cy = static_cast<int>(std::floor(p.Y));
		bool const forbid_road = (p.State == CrowdMath::STATE_CROSSWALK_WAIT)
			&& ((Static_Flags_At(cur_cx, cur_cy) & CELL_ROAD) == 0u);
		float const tx = p.X + ox;
		float const ty = p.Y + oy;
		if (Can_Step_Crowd(p.X, p.Y, tx, ty, forbid_road)) {
			p.X = tx;
			p.Y = ty;
		} else if (std::fabs(ox) > 1.0e-5f && Can_Step_Crowd(p.X, p.Y, tx, p.Y, forbid_road)) {
			p.X = tx;
		} else if (std::fabs(oy) > 1.0e-5f && Can_Step_Crowd(p.X, p.Y, p.X, ty, forbid_road)) {
			p.Y = ty;
		}
	}

	bool Try_Plan_Ped_Waypoints(Pedestrian & p, int goal_cx, int goal_cy, bool fleeing)
	{
		p.Waypoints.Clear();
		if (_ReplansThisFrame >= CrowdSteer::MAX_REPLANS_PER_TICK) {
			return false;
		}
		int const start_cx = static_cast<int>(std::floor(p.X));
		int const start_cy = static_cast<int>(std::floor(p.Y));
		if (start_cx == goal_cx && start_cy == goal_cy) {
			return false;
		}
		++_ReplansThisFrame;

		int const threat_cx = static_cast<int>(std::floor(p.ThreatX));
		int const threat_cy = static_cast<int>(std::floor(p.ThreatY));
		bool const allow_base = p.EgressingBase;

		auto passable = [allow_base](int fx, int fy, int tx, int ty) -> bool {
			if (!Can_Step_Crowd(static_cast<float>(fx) + 0.5f, static_cast<float>(fy) + 0.5f,
				static_cast<float>(tx) + 0.5f, static_cast<float>(ty) + 0.5f, false)) {
				return false;
			}
			if (!allow_base && Query_Local_Geo(tx, ty).InKnownBase) {
				return false;
			}
			return true;
		};
		auto step_cost = [fleeing, threat_cx, threat_cy](int fx, int fy, int tx, int ty) -> int32_t {
			uint8_t const f = Static_Flags_At(tx, ty);
			int32_t base = ((fx != tx) && (fy != ty)) ? 14 : 10;
			if ((f & CELL_KOSENKYO) != 0u) {
				base += 1;
			} else if ((f & CELL_SIDEWALK) != 0u) {
				base += 0;
			} else if ((f & CELL_CROSSWALK) != 0u) {
				base += 3;
			} else if ((f & CELL_RAIL_XING) != 0u) {
				base += 4;
			} else if ((f & CELL_ROAD) != 0u) {
				base += fleeing ? 6 : 16;
			} else {
				base += 4;
			}
			LocalGeoCellInfo const lg = Query_Local_Geo(tx, ty);
			base += static_cast<int32_t>(lg.VisibleCombatHeat / 25u) + static_cast<int32_t>(lg.VisibleFireHeat / 15u);
			if (fleeing && CrowdSteer::Is_Leeward_Cover_Cell(tx, ty, threat_cx, threat_cy,
				[](int wx, int wy) { return Cell_Has_Building_For_Crowd(wx, wy); })) {
				base = std::max<int32_t>(4, (base * CrowdSteer::LEEWARD_COVER_COST_PCT) / 100);
			}
			return base;
		};

		return CrowdSteer::Plan_Walk_Waypoints(_WalkScratch, start_cx, start_cy, goal_cx, goal_cy,
			passable, step_cost, p.Waypoints, CrowdSteer::MAX_ASTAR_POPS);
	}

	void Resolve_Pedestrian_Anti_Clipping(float dt_s, bool is_urban_tokyo)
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
		float const ttc_r2 = (avoid_r * 2.0f) * (avoid_r * 2.0f);
		float const min_sep = CrowdMath::MIN_PED_SEP_CELLS;
		float const sim_sep = CrowdMath::SIM_CROWD_SEP_CELLS;
		// Keep-left (-1.0f) in Tokyo urban theaters matching SimCrowd (C-04 parity!).
		float const pass_sign = static_cast<float>(CrowdSteer::Pass_Sign(is_urban_tokyo));

		// Pass 1: Soft neighbor repulsion (0.70 cell radius) + ORCA-lite TTC lookahead + LHT tangential side-pass.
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
						// Preserve tight Shibuya-style crosswalk curb clumps behind TKYPED curbs.
						if (a.State == CrowdMath::STATE_CROSSWALK_WAIT && b.State == CrowdMath::STATE_CROSSWALK_WAIT) {
							continue;
						}
						float const dx = a.X - b.X;
						float const dy = a.Y - b.Y;
						float const d2 = dx * dx + dy * dy;
						if (d2 >= ttc_r2) {
							continue;
						}
						if (d2 < avoid_r2) {
							float const dist = std::sqrt(d2);
							float const w = (avoid_r - dist) / avoid_r;
							if (dist > 1.0e-4f) {
								sx += (dx / dist) * w;
								sy += (dy / dist) * w;
							}
							float const dot = a.FacingX * b.FacingX + a.FacingY * b.FacingY;
							if (dot < -0.25f) {
								sx += (-a.FacingY * pass_sign) * w * 0.72f;
								sy += (a.FacingX * pass_sign) * w * 0.72f;
							}
						} else {
							// Predictive 1.0 s ORCA-lite TTC lookahead.
							float const rvx = a.Vx - b.Vx;
							float const rvy = a.Vy - b.Vy;
							float const rv2 = rvx * rvx + rvy * rvy;
							float const p_dot_rv = dx * rvx + dy * rvy;
							if (rv2 > 0.04f && p_dot_rv < 0.0f) {
								float const t_ca = std::clamp(-p_dot_rv / rv2, 0.0f, 1.0f);
								float const pdx = dx + rvx * t_ca;
								float const pdy = dy + rvy * t_ca;
								float const pdist = std::hypot(pdx, pdy);
								if (pdist < avoid_r) {
									float const urg = (1.0f - t_ca * 0.75f) * ((avoid_r - pdist) / avoid_r);
									sx += (-a.FacingY * pass_sign) * urg * 0.60f;
									sy += (a.FacingX * pass_sign) * urg * 0.60f;
								}
							}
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
						float const pair_sep = (a.State == CrowdMath::STATE_CROSSWALK_WAIT && b.State == CrowdMath::STATE_CROSSWALK_WAIT)
							? 0.28f : min_sep;
						float const dx = a.X - b.X;
						float const dy = a.Y - b.Y;
						float const d2 = dx * dx + dy * dy;
						if (d2 >= pair_sep * pair_sep) {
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
						float const push = (pair_sep - dist) * 0.5f;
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

	bool Pick_Calm_Destination(Pedestrian & p, EnvironmentState const & env)
	{
		p.PoiKind = CrowdSchedule::POI_NONE;
		p.ShisaKanko = false;
		p.AtRainAwning = false;
		p.GlanceX = -1.0f;
		p.GlanceY = -1.0f;
		p.GlanceTimer = 0.0f;
		p.Waypoints.Clear();

		// 1. Occasionally visit a nearby shipped Tokyo street POI; in heavy rain without an umbrella, huddle strongly under awnings!
		int const rain_1024 = std::clamp(static_cast<int>(env.Rain * 1024.0f), 0, 1024);
		uint32_t const poi_chance = (rain_1024 >= 450 && !p.HasUmbrella) ? 78u : (rain_1024 >= 120 ? 48u : 32u);
		if (p.Age < p.Life && _Map.PoiCount > 0u && (Next_U32() % 100u) < poi_chance) {
			int best_poi = -1;
			int best_poi_score = -10000;
			uint8_t const pers = _HasTokyoPersonas ? static_cast<uint8_t>(p.ArchetypeIdx % CrowdMath::TPERS_COUNT) : 0u;
			int const probes = std::min<int>(static_cast<int>(_Map.PoiCount), 16);
			int const start_i = static_cast<int>(Next_U32() % _Map.PoiCount);
			for (int k = 0; k < probes; ++k) {
				int const idx = (start_i + k) % static_cast<int>(_Map.PoiCount);
				CrowdSchedule::PoiEntry const & poi = _Map.Pois[idx];
				if ((poi.Flags & CrowdSchedule::POIF_ACTIVE) == 0u) {
					continue;
				}
				float const px = static_cast<float>(poi.X) / static_cast<float>(CELL_LEPTON_W);
				float const py = static_cast<float>(poi.Y) / static_cast<float>(CELL_LEPTON_H);
				float const d = std::hypot(px - p.X, py - p.Y);
				if (d < 1.2f || d > 11.0f) {
					continue;
				}
				int const pcx = static_cast<int>(std::floor(px));
				int const pcy = static_cast<int>(std::floor(py));
				if (!Is_Cell_Passable_For_Crowd(pcx, pcy)) {
					continue;
				}
				LocalGeoCellInfo const lg = Query_Local_Geo(pcx, pcy);
				if (lg.InKnownBase || lg.VisibleCombatHeat >= 220u || lg.VisibleFireHeat >= 100u) {
					continue;
				}
				int sc = 300 - static_cast<int>(d * 20.0f)
					+ CrowdSchedule::Rain_Poi_Weight_Bonus((poi.Flags & CrowdSchedule::POIF_RAIN_SHELTER) != 0u, rain_1024, p.HasUmbrella);
				if (pers == CrowdSchedule::PERS_STATION_STAFF && poi.Kind == CrowdSchedule::POI_PLATFORM_BOARD) sc += 260;
				else if (pers == CrowdSchedule::PERS_POSTAL && poi.Kind == CrowdSchedule::POI_POSTBOX) sc += 240;
				else if ((pers == CrowdSchedule::PERS_SHOP_CLERK || pers == CrowdSchedule::PERS_CHEF) && poi.Kind == CrowdSchedule::POI_SHOPFRONT) sc += 200;
				else if ((pers == CrowdSchedule::PERS_MAINTENANCE || pers == CrowdSchedule::PERS_CONSTRUCTION) && poi.Kind == CrowdSchedule::POI_UTILITY_WORK) sc += 240;
				if (sc > best_poi_score) {
					best_poi_score = sc;
					best_poi = idx;
				}
			}
			if (best_poi >= 0 && best_poi_score > 0) {
				CrowdSchedule::PoiEntry const & poi = _Map.Pois[best_poi];
				p.GoalX = static_cast<float>(poi.X) / static_cast<float>(CELL_LEPTON_W);
				p.GoalY = static_cast<float>(poi.Y) / static_cast<float>(CELL_LEPTON_H);
				p.GlanceX = p.GoalX + static_cast<float>(poi.FaceX) / 256.0f;
				p.GlanceY = p.GoalY + static_cast<float>(poi.FaceY) / 256.0f;
				p.GlanceTimer = 6.0f;
				p.PoiKind = poi.Kind;
				p.AtRainAwning = (poi.Flags & CrowdSchedule::POIF_RAIN_SHELTER) != 0u;
				p.ShelterBuildingID = -1;
				Try_Plan_Ped_Waypoints(p, static_cast<int>(std::floor(p.GoalX)), static_cast<int>(std::floor(p.GoalY)), false);
				return true;
			}
		}

		// 2. Otherwise walk toward a calm urban doorway, avoiding locally-known bases and visible combat heat.
		float const max_range = (p.Age >= p.Life * 1.5f) ? 24.0f : 12.0f;
		float best = -1.0f;
		for (ShelterSite const & site : _Map.Shelters) {
			float const dx = site.DoorX - p.X;
			float const dy = site.DoorY - p.Y;
			float const d = std::hypot(dx, dy);
			if (d > max_range || site.Block < 0 || site.Block >= static_cast<int>(_Map.Blocks.size())) {
				continue;
			}
			WardBlock const & block = _Map.Blocks[site.Block];
			if (block.ActiveFires || (block.Heat >= 0.30f && p.Age < p.Life)) {
				continue;
			}
			int const dcx = static_cast<int>(std::floor(site.DoorX));
			int const dcy = static_cast<int>(std::floor(site.DoorY));
			LocalGeoCellInfo const lg = Query_Local_Geo(dcx, dcy);
			if (lg.InKnownBase || (lg.VisibleCombatHeat >= 220u && p.Age < p.Life)) {
				continue;
			}
			float const score = p.Age >= p.Life ? ((max_range + 1.0f) - d) : (d < 0.8f ? 0.0f : 1.0f + Next_Rand());
			if (score > best) {
				best = score;
				Apply_Sidewalk_Lane_Spread(p.X, p.Y, site.DoorX, site.DoorY, p.SeedU, env.IsUrbanTheater, p.GoalX, p.GoalY);
				p.ShelterBuildingID = site.BuildingID;
			}
		}
		if (best > 0.0f) {
			Try_Plan_Ped_Waypoints(p, static_cast<int>(std::floor(p.GoalX)), static_cast<int>(std::floor(p.GoalY)), false);
		} else if (best == 0.0f) {
			// A lone building still has a short walk around its entrance.
			for (int i = 0; i < 8; ++i) {
				int const x = static_cast<int>(p.X) + static_cast<int>(Next_U32() % 3u) - 1;
				int const y = static_cast<int>(p.Y) + static_cast<int>(Next_U32() % 3u) - 1;
				if ((Static_Flags_At(x, y) & CELL_SIDEWALK) && Is_Cell_Passable_For_Crowd(x, y)
					&& !Query_Local_Geo(x, y).InKnownBase) {
					p.GoalX = x + 0.5f;
					p.GoalY = y + 0.5f;
					p.ShelterBuildingID = -1;
					break;
				}
			}
		}
		return best >= 0.0f;
	}

	// Must this one wait before stepping on that cell? Shared rail crossing O(1) + road signal speed parity (C-04).
	bool Check_Crosswalk_Signal_Wait(Pedestrian const & p, float next_x, float next_y, EnvironmentState const & env, bool & out_is_rail)
	{
		out_is_rail = false;
		int const cur_cx = static_cast<int>(std::floor(p.X));
		int const cur_cy = static_cast<int>(std::floor(p.Y));
		// If already on tracks, never freeze mid-crossing — hurry off!
		if ((Static_Flags_At(cur_cx, cur_cy) & CELL_RAIL_XING) != 0u) {
			return false;
		}
		int const cx = static_cast<int>(std::floor(next_x));
		int const cy = static_cast<int>(std::floor(next_y));

		UrbanDirectorMath::PresentationSnapshot const & snap = UrbanDirector::Get_Presentation_Snapshot();
		if (snap.Cap != UrbanDirectorMath::Capability::Disabled) {
			for (uint8_t i = 0u; i < snap.CrossingCount; ++i) {
				if ((snap.CrossingStates[i].Flags & UrbanDirectorMath::XFLAG_ACTIVE) == 0u) {
					continue;
				}
				UrbanDirectorMath::GradeCrossingDef const & def = snap.Crossings[i];
				if (cx >= def.SpanMinX - 1 && cx <= def.SpanMaxX + 1
					&& cy >= def.SpanMinY - 1 && cy <= def.SpanMaxY + 1) {
					out_is_rail = true;
					return true;
				}
			}
		} else {
			std::vector<Cell> const * warned_ptr = &_FrameWarnedCrossings;
			std::vector<Cell> fallback_warned;
			if (!_FrameCachesReady) {
				RailTraffic::Collect_Warning_Crossings(fallback_warned);
				warned_ptr = &fallback_warned;
			}
			for (Cell const & wc : *warned_ptr) {
				if (std::max(std::abs(cx - static_cast<int>(wc.X)), std::abs(cy - static_cast<int>(wc.Y))) <= 1) {
					out_is_rail = true;
					return true;
				}
			}
		}
		if ((Static_Flags_At(cx, cy) & CELL_ROAD) == 0u) {
			return false;
		}
		float const speed = CrowdMath::Pedestrian_Speed(p.Speed, false, false, env.Rain > 0.12f);
		int const speed_lep = std::max(4, static_cast<int>(std::lround(speed * static_cast<float>(CELL_LEPTON_W) / 15.0f)));
		int const ticks_per_cell = CrowdSteer::Compute_Walker_Ticks_Per_Cell(speed_lep);
		return RoadSignals::Walker_Must_Wait(cx, cy, static_cast<int>(p.FacingX * 256.0f), static_cast<int>(p.FacingY * 256.0f),
			ticks_per_cell, RoadSignals::Shown_Tick(), speed_lep);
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
		p.GlanceX = threat_x;
		p.GlanceY = threat_y;
		p.GlanceTimer = 2.0f;
		p.PoiKind = CrowdSchedule::POI_NONE;
		p.ShisaKanko = false;
		p.AtRainAwning = false;
		p.EgressingBase = false;
		p.ShelterBuildingID = -1;
		p.Waypoints.Clear();

		float sx = 0.0f;
		float sy = 0.0f;
		int sid = -1;
		if (Pick_Best_Shelter(p.X, p.Y, threat_x, threat_y, sx, sy, sid)) {
			Apply_Sidewalk_Lane_Spread(p.X, p.Y, sx, sy, p.SeedU, true, p.GoalX, p.GoalY);
			p.ShelterBuildingID = sid;
		} else {
			// Orthogonal LOF alley-dive (70% perpendicular + 30% away).
			int16_t dfx = 256, dfy = 0;
			CrowdSteer::Compute_LOF_Alley_Dive_Dir(
				static_cast<int32_t>(p.X * 256.0f), static_cast<int32_t>(p.Y * 256.0f),
				static_cast<int32_t>(threat_x * 256.0f), static_cast<int32_t>(threat_y * 256.0f),
				static_cast<int32_t>(p.X * 256.0f), static_cast<int32_t>(p.Y * 256.0f),
				p.SeedU, dfx, dfy);
			p.GoalX = p.X + (static_cast<float>(dfx) / 256.0f) * 9.0f;
			p.GoalY = p.Y + (static_cast<float>(dfy) / 256.0f) * 9.0f;
		}
		Try_Plan_Ped_Waypoints(p, static_cast<int>(std::floor(p.GoalX)), static_cast<int>(std::floor(p.GoalY)), true);
		if (immediate_sprint) {
			p.State = CrowdMath::STATE_FLEE;
			p.StateTimer = 0.0f;
			p.StateDuration = Rand_Range(3.5f, 6.0f);
		} else if (p.State != CrowdMath::STATE_FLEE) {
			p.State = CrowdMath::STATE_STARTLED;
			p.StateTimer = 0.0f;
			p.StateDuration = Rand_Range(0.28f, 0.42f);
		}
	}

	bool Spawn_Pedestrian(WardBlock & blk, EnvironmentState const & env, float sx, float sy, bool panicked = false, float threat_x = 0.0f, float threat_y = 0.0f, float step_out_x = -1.0f, float step_out_y = -1.0f)
	{
		int const slot = Allocate_Slot(panicked);
		if (slot < 0 || !Is_Cell_Passable_For_Crowd(static_cast<int>(std::floor(sx)), static_cast<int>(std::floor(sy)))) {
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
		if (p.SeedU == 0u) {
			p.SeedU = 1u;
		}
		p.Seed = CrowdMath::Hash_Float(p.SeedU);
		if (_HasTokyoPersonas) {
			int const hour_min = IonStormClass::Sim_Hour_Minutes();
			CrowdMath::TokyoPersona const persona = CrowdMath::Pick_Tokyo_Persona_Diurnal(
				static_cast<CrowdMath::UrbanZone>(blk.DominantZone), hour_min, p.SeedU);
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
		p.HasUmbrella = persona_umb && CrowdMath::Should_Carry_Umbrella_Seeded(env, p.SeedU);
		p.ShroudFade = 1.0f;

		if (panicked) {
			Send_To_Flee(p, threat_x, threat_y, true);
		} else if (step_out_x >= 0.0f && step_out_y >= 0.0f) {
			// Emerge cleanly OUT of doorway threshold onto the sidewalk toward a real street/POI goal
			// instead of stalling against the wall (DoorOut -> Door is 0.297 cells < 0.45f arrival!).
			float const dx = step_out_x - sx;
			float const dy = step_out_y - sy;
			float const len = std::hypot(dx, dy);
			if (len > 0.02f) {
				p.FacingX = dx / len;
				p.FacingY = dy / len;
			}
			p.State = CrowdMath::STATE_CALM;
			p.StateTimer = 0.0f;
			p.StateDuration = 1.0f;
			if (!Pick_Calm_Destination(p, env)) {
				p.GoalX = step_out_x;
				p.GoalY = step_out_y;
			}
		} else {
			Loiter(p);
		}
		return true;
	}

	void Check_Shelter_Evictions(EnvironmentState const & env)
	{
		bool erased_any = false;
		for (int i = static_cast<int>(_Map.Shelters.size()) - 1; i >= 0; --i) {
			ShelterSite & s = _Map.Shelters[i];
			BuildingSnapshot snap{};
			int const expected_type = s.HubValid ? s.BuildingTypeID : -1;
			if (Building_Is_Valid_Shelter_By_ID(s.BuildingID, expected_type, &snap)) {
				continue;
			}
			s.BuildingID = -1;
			int const evict_count = std::min<int>(static_cast<int>(s.Sheltered), 6);
			int const dcx = static_cast<int>(std::floor(s.DoorX));
			int const dcy = static_cast<int>(std::floor(s.DoorY));
			// Sealed-subway eviction fix: never dump pedestrians into an impassable or isolated cell!
			if (evict_count > 0 && Is_Unsealed_Eviction_Cell_Crowd(dcx, dcy)) {
				float tx = (snap.ID >= 0) ? snap.CenterX : s.DoorX;
				float ty = (snap.ID >= 0) ? snap.CenterY : s.DoorY;
				WardBlock & blk = _Map.Blocks[s.Block];
				blk.ShelteredPeople = (blk.ShelteredPeople > s.Sheltered) ? static_cast<uint16_t>(blk.ShelteredPeople - s.Sheltered) : 0u;
				for (int k = 0; k < evict_count; ++k) {
					float const ox = s.DoorX + Rand_Range(-0.25f, 0.25f);
					float const oy = s.DoorY + Rand_Range(-0.25f, 0.25f);
					Spawn_Pedestrian(blk, env, ox, oy, true, tx, ty);
				}
			}
			_Map.Shelters.erase(_Map.Shelters.begin() + i);
			erased_any = true;
		}
		if (erased_any) {
			++_ShelterListGen;
		}
	}

	void Gather_Visible_Crushers(std::vector<CrusherSample> & out, std::vector<VisibleTrainSample> & out_trains)
	{
		out.clear();
		out_trains.clear();
		int ambient_count = 0;
		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass * u = Units[i];
			if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == nullptr) {
				continue;
			}
			if (u->Locomotion == nullptr || !u->Locomotion->Is_Moving()) {
				continue;
			}
			// Rule S1 (L-1): Complete stealth/cloak blindness in visual crowds too.
			if (u->Cloak != UNCLOAKED || u->Is_Using_Stealth()) {
				continue;
			}
			if (MainWindow && !Debug_Map && u->Visual_Character() == VISUAL_HIDDEN) {
				continue;
			}
			if (!Is_Crowd_Visible(u->PositionCoord)) {
				continue;
			}
			int32_t const uz = Effective_Unit_Z(u);
			float const ux_c = static_cast<float>(u->PositionCoord.X) / static_cast<float>(CELL_LEPTON_W);
			float const uy_c = static_cast<float>(u->PositionCoord.Y) / static_cast<float>(CELL_LEPTON_H);

			// Collect visible moving trains for Tier 2C platform watching & pre-arrival/departure shisa kanko.
			if (u->Class->IsTrain && out_trains.size() < 16u) {
				out_trains.push_back(VisibleTrainSample{ ux_c, uy_c, uz });
			}

			// Skip airborne / high-hovering units for ground crusher & car sidestep checks.
			if (u->HeightAGL > CrowdSteer::CRUSHER_MAX_AGL_LEP) {
				continue;
			}
			if (static_cast<int>(out.size()) >= (MAX_VISIBLE_CRUSHERS + MAX_VISIBLE_AMBIENT_CARS)) {
				continue;
			}
			bool const is_crusher = (u->Class->IsCrusher || u->Has_Ability(ABILITY_CRUSHER));
			if (!is_crusher) {
				// Exclude trains from non-crusher ambient-car sidestepping!
				if (u->Class->IsTrain || ambient_count >= MAX_VISIBLE_AMBIENT_CARS) {
					continue;
				}
				++ambient_count;
			} else if (static_cast<int>(out.size()) - ambient_count >= MAX_VISIBLE_CRUSHERS) {
				continue;
			}
			CrusherSample cs;
			cs.X = ux_c;
			cs.Y = uy_c;
			cs.Z = uz;
			FacingType const dir8 = u->PrimaryFacing.Current().As_Dir8();
			static constexpr float DX8[8] = { 0.0f, 0.707f, 1.0f, 0.707f, 0.0f, -0.707f, -1.0f, -0.707f };
			static constexpr float DY8[8] = { -1.0f, -0.707f, 0.0f, 0.707f, 1.0f, 0.707f, 0.0f, -0.707f };
			int const d_idx = std::clamp(static_cast<int>(dir8), 0, 7);
			cs.Vx = DX8[d_idx];
			cs.Vy = DY8[d_idx];
			cs.CrushRadius = 0.54f;
			cs.DodgeRadius = 1.95f;
			cs.IsCrusher = is_crusher;
			out.push_back(cs);
		}
	}

	void Process_Crushers(std::vector<CrusherSample> const & crushers, std::vector<VisibleTrainSample> const & trains, double now_s, bool is_urban_tokyo)
	{
		if (crushers.empty() && trains.empty()) {
			return;
		}
		int32_t const pass_sign = CrowdSteer::Pass_Sign(is_urban_tokyo);
		for (Pedestrian & p : _Peds) {
			if (!p.Active || p.State == CrowdMath::STATE_DYING || p.State == CrowdMath::STATE_CORPSE || p.State == CrowdMath::STATE_SHELTERING) {
				continue;
			}

			// Tier 2C: Platform train-watching & pre-arrival/departure TKCIV7 shisa kanko.
			if (!trains.empty() && (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CALM)) {
				for (VisibleTrainSample const & tr : trains) {
					float const td = std::hypot(p.X - tr.X, p.Y - tr.Y);
					if (td > 6.5f) {
						continue;
					}
					if (p.PoiKind == CrowdSchedule::POI_PLATFORM_BOARD) {
						p.GlanceX = tr.X;
						p.GlanceY = tr.Y;
						p.GlanceTimer = 1.0f;
					}
					if (_HasTokyoPersonas
						&& p.ArchetypeIdx == static_cast<uint8_t>(CrowdMath::TPERS_STATION_STAFF)
						&& !p.ShisaKanko
						&& p.State == CrowdMath::STATE_CALM
						&& td >= 3.0f) {
						p.ShisaKanko = true;
						p.PoiKind = CrowdSchedule::POI_PLATFORM_BOARD;
						p.GlanceX = tr.X;
						p.GlanceY = tr.Y;
						p.GlanceTimer = 3.0f;
						p.State = CrowdMath::STATE_IDLE;
						p.StateTimer = 0.0f;
						p.StateDuration = 3.0f;
						p.Vx = p.Vy = 0.0f;
						p.Waypoints.Clear();
						float const fdx = tr.X - p.X;
						float const fdy = tr.Y - p.Y;
						float const flen = std::hypot(fdx, fdy);
						if (flen > 0.05f) {
							p.FacingX = fdx / flen;
							p.FacingY = fdy / flen;
						}
						break;
					}
				}
			}

			if (crushers.empty()) {
				continue;
			}
			int32_t const ped_z = Cell_Float_To_Coord(p.X, p.Y, p.Alt).Z;
			for (CrusherSample const & c : crushers) {
				// P0 3D elevation-aware check: elevated monorails never squish ground crowds,
				// and ground JR trains never squish +2.5-level JPRP10/11 Kosenkyo overpass walkers!
				if (!CrowdSteer::Is_Crusher_Z_Aligned(ped_z, c.Z)) {
					continue;
				}
				if (!c.IsCrusher) {
					// Ambient civilian car sidestepping so cars never clip pedestrians (C-05).
					int16_t sfx = 0, sfy = 0;
					if (CrowdSteer::Compute_Ambient_Car_Sidestep(
						static_cast<int32_t>(p.X * 256.0f), static_cast<int32_t>(p.Y * 256.0f),
						static_cast<int32_t>(c.X * 256.0f), static_cast<int32_t>(c.Y * 256.0f),
						static_cast<int16_t>(std::lround(c.Vx * 256.0f)),
						static_cast<int16_t>(std::lround(c.Vy * 256.0f)),
						pass_sign, sfx, sfy)) {
						Try_Nudge_Ped(p, (static_cast<float>(sfx) / 256.0f) * 0.14f, (static_cast<float>(sfy) / 256.0f) * 0.14f);
						p.GlanceX = c.X;
						p.GlanceY = c.Y;
						p.GlanceTimer = 1.2f;
					}
					continue;
				}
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
					p.GlanceX = c.X;
					p.GlanceY = c.Y;
					p.GlanceTimer = 2.0f;
					p.GoalX = p.X + res.DodgeX * 2.4f;
					p.GoalY = p.Y + res.DodgeY * 2.4f;
					p.ShelterBuildingID = -1;
					p.Waypoints.Clear();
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
		if (p.GlanceTimer > 0.0f) {
			p.GlanceTimer -= dt_s;
			if (p.GlanceTimer <= 0.0f) {
				p.GlanceTimer = 0.0f;
				if (!(p.State == CrowdMath::STATE_IDLE && (p.PoiKind != CrowdSchedule::POI_NONE || p.ShisaKanko))) {
					p.GlanceX = -1.0f;
					p.GlanceY = -1.0f;
				}
			}
		}

		// Smoothly update p.ShroudFade for shroud/fog transitions and gentle off-view despawn of calm/idle pedestrians
		// (eliminates hard pop when crossing shroud/fog or the +/-8 cell visibility margin).
		{
			Coord const cur_ground = Cell_Float_To_Coord(p.X, p.Y, 0.0f);
			bool const vis_now = Is_Crowd_Visible(cur_ground);
			bool const in_vis = (p.X >= static_cast<float>(_Map.VisMinX) && p.X <= static_cast<float>(_Map.VisMaxX)
				&& p.Y >= static_cast<float>(_Map.VisMinY) && p.Y <= static_cast<float>(_Map.VisMaxY));
			bool const far_off = (p.X < static_cast<float>(_Map.VisMinX - BLOCK_CELLS) || p.X > static_cast<float>(_Map.VisMaxX + BLOCK_CELLS)
				|| p.Y < static_cast<float>(_Map.VisMinY - BLOCK_CELLS) || p.Y > static_cast<float>(_Map.VisMaxY + BLOCK_CELLS));
			bool const calm_off_margin = !in_vis && (p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_IDLE);
			if (far_off && (p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_IDLE)) {
				p.Active = false;
				return;
			}
			float const target_fade = (vis_now && !calm_off_margin) ? 1.0f : 0.0f;
			float const fade_rate = (target_fade > p.ShroudFade) ? 4.5f : (vis_now ? 3.0f : 9.0f);
			p.ShroudFade += (target_fade - p.ShroudFade) * std::min(1.0f, dt_s * fade_rate);
			if (target_fade <= 0.0f && p.ShroudFade <= 0.02f) {
				if (calm_off_margin || !vis_now) {
					p.Active = false;
					return;
				}
			}
		}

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
			// Step smoothly INTO facing-aware doorway threshold (DoorOutX, DoorOutY) while fading out.
			if (p.ShelterBuildingID >= 0) {
				for (ShelterSite const & s : _Map.Shelters) {
					if (s.BuildingID == p.ShelterBuildingID) {
						float const ddx = s.DoorOutX - p.X;
						float const ddy = s.DoorOutY - p.Y;
						float const dlen = std::hypot(ddx, ddy);
						if (dlen > 0.02f) {
							float const step = std::min(dlen, dt_s * 1.1f);
							p.FacingX = ddx / dlen;
							p.FacingY = ddy / dlen;
							p.X += p.FacingX * step;
							p.Y += p.FacingY * step;
							p.StridePhase += dt_s * 6.0f;
						}
						break;
					}
				}
			}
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

		int const cur_cx = static_cast<int>(std::floor(p.X));
		int const cur_cy = static_cast<int>(std::floor(p.Y));

		// Rule S5 (LocalGeoView): Visual crowds react ONLY to bases/heat/alerts visible to PlayerPtr!
		if (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT) {
			LocalGeoCellInfo const lg = Query_Local_Geo(cur_cx, cur_cy);
			if (lg.InKnownBase) {
				// Rule S2: Calm egress out of locally-known base core (zero panic/flee tells).
				if (!p.EgressingBase) {
					p.EgressingBase = true;
					p.PoiKind = CrowdSchedule::POI_NONE;
					p.ShisaKanko = false;
					p.ShelterBuildingID = -1;
					p.Waypoints.Clear();
					p.State = CrowdMath::STATE_CALM;
					p.StateTimer = 0.0f;
				}
				p.GoalX = p.X + lg.BaseEgressX * 6.0f;
				p.GoalY = p.Y + lg.BaseEgressY * 6.0f;
			} else {
				p.EgressingBase = false;
				int const bx = std::clamp((cur_cx - _Map.X0) / BLOCK_CELLS, 0, _Map.BW - 1);
				int const by = std::clamp((cur_cy - _Map.Y0) / BLOCK_CELLS, 0, _Map.BH - 1);
				WardBlock const & block = _Map.Blocks[by * _Map.BW + bx];
				bool const local_hot = (block.Heat >= 0.30f || block.ActiveFires
					|| lg.VisibleCombatHeat >= 280u || lg.VisibleFireHeat >= 160u);
				if (local_hot && p.PanicCooldown <= 0.0f) {
					Send_To_Flee(p, p.X, p.Y, false);
					return;
				}
				if (lg.VisibleCombatHeat >= 80u || lg.VisibleFireHeat >= 60u) {
					// Band 1 curiosity: glance cautiously without fleeing.
					p.GlanceX = p.X - p.FacingY * 2.0f;
					p.GlanceY = p.Y + p.FacingX * 2.0f;
					p.GlanceTimer = 1.5f;
				} else if (p.State == CrowdMath::STATE_CALM && p.PoiKind == CrowdSchedule::POI_NONE
					&& (lg.VisibleLayerBits & UrbanGeofence::GF_POLICE_CORDON) != 0u
					&& lg.VisibleDistrictAlert <= 1u && lg.VisibleCombatHeat < 220u && lg.VisibleFireHeat < 120u
					&& CrowdSchedule::Should_Rubberneck_Cordon(5, lg.VisibleDistrictAlert, lg.VisibleDistrictAlert,
						lg.VisibleCombatHeat, lg.VisibleFireHeat, p.SeedU)
					&& p.GlanceTimer <= 0.0f && p.Age > 2.0f) {
					// Tier 2C: Safe-distance emergency rubbernecking behind visible TKPOLC cordons (calm/caution only).
					Loiter(p, false, Rand_Range(2.5f, 4.5f));
					p.GlanceX = p.X + p.FacingX * 3.0f;
					p.GlanceY = p.Y + p.FacingY * 3.0f;
					p.GlanceTimer = p.StateDuration;
					return;
				}
			}
		}

		if (p.State == CrowdMath::STATE_IDLE) {
			p.StateTimer += dt_s;
			if (p.StateTimer >= p.StateDuration) {
				if (Pick_Calm_Destination(p, env)) {
					p.State = CrowdMath::STATE_CALM;
					p.StateTimer = 0.0f;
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
			bool still_rail = false;
			if (!Check_Crosswalk_Signal_Wait(p, p.ThreatX, p.ThreatY, env, still_rail)) {
				p.WaitingRail = false;
				p.State = CrowdMath::STATE_CALM;
				p.StateTimer = 0.0f;
				return;
			}
			p.WaitingRail = still_rail;
			// Bounded wait timeouts (12 s road / 15 s rail -> clean detour).
			float const max_wait = p.WaitingRail ? 15.0f : 12.0f;
			if (p.StateTimer >= max_wait) {
				p.WaitingRail = false;
				p.StateTimer = 0.0f;
				if (Pick_Calm_Destination(p, env)) {
					p.State = CrowdMath::STATE_CALM;
				} else {
					Loiter(p);
				}
			}
			return;
		}

		// Advance 4-waypoint lookahead ring when close to the current corner waypoint.
		float target_x = p.GoalX;
		float target_y = p.GoalY;
		int16_t wp_cx = 0;
		int16_t wp_cy = 0;
		while (p.Waypoints.Front(wp_cx, wp_cy)) {
			float const wx = static_cast<float>(wp_cx) + 0.5f;
			float const wy = static_cast<float>(wp_cy) + 0.5f;
			if (std::hypot(wx - p.X, wy - p.Y) < 0.55f) {
				p.Waypoints.Pop();
				continue;
			}
			target_x = wx;
			target_y = wy;
			break;
		}

		float const goal_dist = std::hypot(p.GoalX - p.X, p.GoalY - p.Y);

		if (p.State == CrowdMath::STATE_FLEE) {
			p.StateTimer += dt_s;
			if (p.ShelterBuildingID >= 0 && goal_dist < 0.72f && Building_Is_Valid_Shelter_By_ID(p.ShelterBuildingID)) {
				p.State = CrowdMath::STATE_SHELTERING;
				p.StateTimer = 0.0f;
				p.StateDuration = 0.32f;
				return;
			}
			if (goal_dist < 0.55f || p.StateTimer >= p.StateDuration) {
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
		} else if (!p.EgressingBase && goal_dist < (p.Age < 1.5f ? 0.15f : 0.45f)) {
			if (p.PoiKind != CrowdSchedule::POI_NONE) {
				// Dwell at shipped Tokyo POI prop, facing it so DO_IDLE1/DO_IDLE2 play cleanly!
				if (p.GlanceX >= 0.0f && p.GlanceY >= 0.0f) {
					float const gdx = p.GlanceX - p.X;
					float const gdy = p.GlanceY - p.Y;
					float const glen = std::hypot(gdx, gdy);
					if (glen > 0.05f) {
						p.FacingX = gdx / glen;
						p.FacingY = gdy / glen;
					}
				}
				bool const awning_huddle = p.AtRainAwning && env.Rain >= (450.0f / 1024.0f) && !p.HasUmbrella;
				Loiter(p, true, awning_huddle ? Rand_Range(4.0f, 9.3f) : -1.0f);
				return;
			}
			if (p.Age >= p.Life && p.ShelterBuildingID >= 0
				&& Building_Is_Valid_Shelter_By_ID(p.ShelterBuildingID)) {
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
		} else if (!p.EgressingBase && p.State == CrowdMath::STATE_CALM && p.Age >= p.Life * 3.0f) {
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

		// Apply continuous Tokyo LHT sub-lane offset (-44..-68 lep left) to intermediate waypoints when calm.
		float steer_tx = target_x;
		float steer_ty = target_y;
		float const tdx = steer_tx - p.X;
		float const tdy = steer_ty - p.Y;
		float const tdist = std::hypot(tdx, tdy);
		if (p.State == CrowdMath::STATE_CALM && !p.Waypoints.Empty() && tdist > 0.35f) {
			int16_t const dfx = static_cast<int16_t>(std::lround((tdx / tdist) * 256.0f));
			int16_t const dfy = static_cast<int16_t>(std::lround((tdy / tdist) * 256.0f));
			int32_t off_x = 0, off_y = 0;
			CrowdSteer::Compute_LHT_Sublane_Offset(dfx, dfy, p.SeedU, CrowdSteer::Pass_Sign(env.IsUrbanTheater), off_x, off_y);
			float const lx = steer_tx + static_cast<float>(off_x) / static_cast<float>(CELL_LEPTON_W);
			float const ly = steer_ty + static_cast<float>(off_y) / static_cast<float>(CELL_LEPTON_H);
			if (Is_Cell_Passable_For_Crowd(static_cast<int>(std::floor(lx)), static_cast<int>(std::floor(ly)))) {
				steer_tx = lx;
				steer_ty = ly;
			}
		}

		float const dx = steer_tx - p.X;
		float const dy = steer_ty - p.Y;
		float const dist = std::hypot(dx, dy);
		float const des_ux = dx / std::max(dist, 1.0e-3f);
		float const des_uy = dy / std::max(dist, 1.0e-3f);

		// Pure-pursuit curved cornering: rate-limit turn speed (<= 24 deg/tick calm, <= 55 deg/tick flee).
		bool const fleeing = (p.State == CrowdMath::STATE_FLEE);
		float const max_turn_rad = (fleeing ? (55.0f * 15.0f) : (24.0f * 15.0f)) * (3.14159265f / 180.0f) * dt_s;
		float const cur_ang = std::atan2(p.FacingY, p.FacingX);
		float const des_ang = std::atan2(des_uy, des_ux);
		float delta_ang = des_ang - cur_ang;
		while (delta_ang > 3.14159265f) delta_ang -= CrowdMath::TWO_PI;
		while (delta_ang < -3.14159265f) delta_ang += CrowdMath::TWO_PI;
		float const clamped_ang = cur_ang + std::clamp(delta_ang, -max_turn_rad, max_turn_rad);
		float const ux = std::cos(clamped_ang);
		float const uy = std::sin(clamped_ang);
		p.FacingX = ux;
		p.FacingY = uy;

		bool const on_crosswalk = (p.State == CrowdMath::STATE_CALM) && ((Static_Flags_At(cur_cx, cur_cy) & CELL_CROSSWALK) != 0u);
		float const spd = CrowdMath::Pedestrian_Speed_Crosswalk(
			p.Speed, fleeing, env.IonActive || env.IonLevel >= 0.35f, env.Rain > 0.12f, on_crosswalk);
		float const cadence = CrowdMath::Stride_Radians_Per_Second(spd, fleeing, p.SeedU);

		float const nx = p.X + ux * spd * dt_s;
		float const ny = p.Y + uy * spd * dt_s;

		if (p.State == CrowdMath::STATE_CALM) {
			int const nxt_cx = static_cast<int>(std::floor(nx));
			int const nxt_cy = static_cast<int>(std::floor(ny));
			bool is_rail_wait = false;
			if ((cur_cx != nxt_cx || cur_cy != nxt_cy)
				&& (Static_Flags_At(cur_cx, cur_cy) & CELL_ROAD) == 0u
				&& Check_Crosswalk_Signal_Wait(p, nx, ny, env, is_rail_wait)) {
				// Tier 2C: Shibuya-style 2-abreast crosswalk curb clumping matching SimCrowd!
				int queue_rank = 0;
				for (Pedestrian const & other : _Peds) {
					if (&other != &p && other.Active && other.State == CrowdMath::STATE_CROSSWALK_WAIT
						&& std::abs(other.X - p.X) <= 1.5f && std::abs(other.Y - p.Y) <= 1.5f) {
						++queue_rank;
					}
				}
				int32_t qdx = 0;
				int32_t qdy = 0;
				CrowdSteer::Compute_Crosswalk_Queue_Offset_Int(
					static_cast<int16_t>(std::lround(p.FacingX * 256.0f)),
					static_cast<int16_t>(std::lround(p.FacingY * 256.0f)),
					p.SeedU, queue_rank, qdx, qdy);
				float const qx = p.X + static_cast<float>(qdx) / static_cast<float>(CELL_LEPTON_W);
				float const qy = p.Y + static_cast<float>(qdy) / static_cast<float>(CELL_LEPTON_H);
				if (Can_Step_Crowd(p.X, p.Y, qx, qy, true)) {
					p.X = qx;
					p.Y = qy;
				}
				// The place on the road/rail crossing they wait for; the goal is further on.
				p.ThreatX = nx;
				p.ThreatY = ny;
				p.WaitingRail = is_rail_wait;
				if (is_rail_wait) {
					p.GlanceX = nx;
					p.GlanceY = ny;
					p.GlanceTimer = 3.0f;
				}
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
			if (p.EgressingBase) {
				p.StateTimer = 0.0f;
			}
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
				if (p.EgressingBase) {
					p.StateTimer = 0.0f;
				}
			} else if (p.EgressingBase) {
				// Rule S2: Boxed-in ped inside base core fades smoothly to STATE_SHELTERING after 4 s (60 ticks).
				p.StateTimer += dt_s;
				if (p.StateTimer >= 4.0f) {
					p.ShelterBuildingID = -1;
					p.State = CrowdMath::STATE_SHELTERING;
					p.StateTimer = 0.0f;
					p.StateDuration = 0.45f;
					return;
				}
				Try_Plan_Ped_Waypoints(p, static_cast<int>(std::floor(p.GoalX)), static_cast<int>(std::floor(p.GoalY)), false);
			} else if (p.State == CrowdMath::STATE_FLEE && p.ShelterBuildingID >= 0 && goal_dist < 0.85f
				&& Is_Cell_Passable_For_Crowd(cur_cx, cur_cy)
				&& Building_Is_Valid_Shelter_By_ID(p.ShelterBuildingID)) {
				p.State = CrowdMath::STATE_SHELTERING;
				p.StateTimer = 0.0f;
				p.StateDuration = 0.30f;
			} else if (!Try_Plan_Ped_Waypoints(p, static_cast<int>(std::floor(p.GoalX)), static_cast<int>(std::floor(p.GoalY)), fleeing)) {
				Loiter(p);
			}
		}

		bool const allow_umb = !_HasTokyoPersonas
			|| CrowdMath::Persona_Uses_Umbrella(static_cast<CrowdMath::TokyoPersona>(p.ArchetypeIdx % CrowdMath::TPERS_COUNT));
		p.HasUmbrella = allow_umb
			&& (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT)
			&& CrowdMath::Should_Carry_Umbrella_Seeded(env, p.SeedU);
	}

	void Spawn_Tick(EnvironmentState const & env, std::vector<int> const & visible_blocks, float dt_s)
	{
		if (!_Map.HasUrbanPresence || _Map.Shelters.empty() || visible_blocks.empty() || CrowdMath::Is_Ion_Danger(env)) {
			return;
		}
		int base_cap = CrowdMath::Target_Cap(env.Density, env.Mode);
		UrbanDirectorMath::ScenarioOverrides const & ovr = UrbanDirector::Scenario_Overrides();
		if (base_cap > 0 && ovr.DensityPercent >= 0) {
			base_cap = std::clamp((base_cap * static_cast<int>(ovr.DensityPercent) + 50) / 100, 0, MAX_PEDESTRIANS);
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
			// Pan-cull strictly OUTSIDE outer viewport margin (VisMin..VisMax = Screen +- BLOCK_CELLS - 4).
			bool const in_vis = (p.X >= static_cast<float>(_Map.VisMinX) && p.X <= static_cast<float>(_Map.VisMaxX)
				&& p.Y >= static_cast<float>(_Map.VisMinY) && p.Y <= static_cast<float>(_Map.VisMaxY));
			bool const far_off = (p.X < static_cast<float>(_Map.VisMinX - BLOCK_CELLS) || p.X > static_cast<float>(_Map.VisMaxX + BLOCK_CELLS)
				|| p.Y < static_cast<float>(_Map.VisMinY - BLOCK_CELLS) || p.Y > static_cast<float>(_Map.VisMaxY + BLOCK_CELLS));
			if (far_off && (p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_IDLE)) {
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

		// Synchronized transit arrival waves: pop events already consumed in lockstep by SimCrowd::Tick
		// (never mutates UrbanDirector::CRC() state from render tier!).
		int ev_cx = 0, ev_cy = 0, ev_passengers = 0;
		uint8_t ev_kind = 0u;
		while (SimCrowd::Pop_Visual_Transit_Arrival(ev_cx, ev_cy, ev_passengers, ev_kind)) {
			Coord const ev_coord = Cell(ev_cx, ev_cy).As_Coord();
			if (!Is_Crowd_Visible(ev_coord)) {
				continue;
			}
			LocalGeoCellInfo const lg = Query_Local_Geo(ev_cx, ev_cy);
			if (lg.InKnownBase || lg.VisibleCombatHeat >= 240u || lg.VisibleFireHeat >= 120u) {
				continue;
			}
			// Nearby visual TKCIV7 station staff perform shisa kanko (EI1) on train/subway arrival (not road taxis).
			if (ev_kind != 2u) {
				for (Pedestrian & p : _Peds) {
					if (!p.Active || !_HasTokyoPersonas) {
						continue;
					}
					if (p.ArchetypeIdx == static_cast<uint8_t>(CrowdMath::TPERS_STATION_STAFF)
						&& (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CALM)) {
						float const d = std::hypot(p.X - (static_cast<float>(ev_cx) + 0.5f), p.Y - (static_cast<float>(ev_cy) + 0.5f));
						if (d <= 6.0f) {
							p.ShisaKanko = true;
							p.PoiKind = CrowdSchedule::POI_PLATFORM_BOARD;
							p.GlanceX = static_cast<float>(ev_cx) + 0.5f;
							p.GlanceY = static_cast<float>(ev_cy) + 0.5f;
							p.GlanceTimer = 3.2f;
							p.State = CrowdMath::STATE_IDLE;
							p.StateTimer = 0.0f;
							p.StateDuration = 3.2f;
							p.Vx = p.Vy = 0.0f;
						}
					}
				}
			}
			if (live_count >= cap) {
				continue;
			}
			// SimCrowd::Tick already sized ev_passengers as the visual wave count (do NOT double-map through Compute_Transit_Wave_Counts!).
			int const gpu_wave = std::clamp(ev_passengers, 1, 8);
			// Find nearest intact station doorway within 6 cells so commuters emerge cleanly out of real doors.
			ShelterSite * best_door = nullptr;
			float best_d = 7.0f;
			for (ShelterSite & s : _Map.Shelters) {
				if (s.BuildingID < 0 || s.Block < 0 || s.Block >= static_cast<int>(_Map.Blocks.size())) {
					continue;
				}
				float const d = std::hypot(s.DoorX - (static_cast<float>(ev_cx) + 0.5f), s.DoorY - (static_cast<float>(ev_cy) + 0.5f));
				if (d < best_d) {
					best_d = d;
					best_door = &s;
				}
			}
			if (best_door != nullptr) {
				WardBlock & blk = _Map.Blocks[best_door->Block];
				int32_t const dlx = static_cast<int32_t>(std::lround(best_door->DoorX * static_cast<float>(CELL_LEPTON_W)));
				int32_t const dly = static_cast<int32_t>(std::lround(best_door->DoorY * static_cast<float>(CELL_LEPTON_H)));
				int32_t const olx = static_cast<int32_t>(std::lround(best_door->DoorOutX * static_cast<float>(CELL_LEPTON_W)));
				int32_t const oly = static_cast<int32_t>(std::lround(best_door->DoorOutY * static_cast<float>(CELL_LEPTON_H)));
				for (int k = 0; k < gpu_wave && live_count < cap; ++k) {
					// Strictly tangential jitter parallel to the building wall so DoorOut spawns never clip WALL_MARGIN.
					int32_t const jlep = static_cast<int32_t>(std::lround(Rand_Range(-36.0f, 36.0f)));
					int32_t jdx = 0;
					int32_t jdy = 0;
					CrowdSteer::Compute_Tangential_Door_Jitter_Leptons(dlx, dly, olx, oly, jlep, jdx, jdy);
					float const ox = best_door->DoorOutX + static_cast<float>(jdx) / static_cast<float>(CELL_LEPTON_W);
					float const oy = best_door->DoorOutY + static_cast<float>(jdy) / static_cast<float>(CELL_LEPTON_H);
					float const sx = best_door->DoorX + static_cast<float>(jdx) / static_cast<float>(CELL_LEPTON_W);
					float const sy = best_door->DoorY + static_cast<float>(jdy) / static_cast<float>(CELL_LEPTON_H);
					if (Spawn_Pedestrian(blk, env, ox, oy, false, 0.0f, 0.0f, sx, sy)) {
						++live_count;
					}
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

		int const hour_min = IonStormClass::Sim_Hour_Minutes();
		int const n_vis = static_cast<int>(visible_blocks.size());
		for (int b_i = 0; b_i < burst && live_count < cap; ++b_i) {
			int best_idx = -1;
			float best_w = 0.0f;
			int const start = static_cast<int>(Next_U32() % static_cast<uint32_t>(n_vis));
			for (int probe = 0; probe < std::min(6, n_vis); ++probe) {
				int const idx = visible_blocks[(start + probe) % n_vis];
				WardBlock const & cand = _Map.Blocks[idx];
				int const b_cx = _Map.X0 + (idx % _Map.BW) * BLOCK_CELLS + (BLOCK_CELLS / 2);
				int const b_cy = _Map.Y0 + (idx / _Map.BW) * BLOCK_CELLS + (BLOCK_CELLS / 2);
				LocalGeoCellInfo const lg = Query_Local_Geo(b_cx, b_cy);
				if (lg.InKnownBase || lg.VisibleCombatHeat >= 220u || lg.VisibleFireHeat >= 100u) {
					continue;
				}
				int const dist_pct = CrowdSchedule::District_Alert_Crowd_Percent(lg.VisibleDistrictAlert);
				if (dist_pct <= 0) {
					continue;
				}
				int const diur_pct = CrowdSchedule::Diurnal_Density_Percent(hour_min, env.IsUrbanTheater, cand.CommercialScore > 0u);
				float const w = CrowdMath::Block_Spawn_Weight(cand, env)
					* (static_cast<float>(dist_pct) / 100.0f)
					* (static_cast<float>(diur_pct) / 100.0f);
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
				int const dcx = static_cast<int>(std::floor(s.DoorX));
				int const dcy = static_cast<int>(std::floor(s.DoorY));
				if (Query_Local_Geo(dcx, dcy).InKnownBase) {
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
			// Spawn strictly at facing-aware doorway threshold (DoorOutX, DoorOutY) with tangential-only jitter
			// so spawns never penetrate WALL_MARGIN, stepping cleanly out onto sidewalk (DoorX, DoorY).
			if (door != nullptr) {
				int32_t const dlx = static_cast<int32_t>(std::lround(door->DoorX * static_cast<float>(CELL_LEPTON_W)));
				int32_t const dly = static_cast<int32_t>(std::lround(door->DoorY * static_cast<float>(CELL_LEPTON_H)));
				int32_t const olx = static_cast<int32_t>(std::lround(door->DoorOutX * static_cast<float>(CELL_LEPTON_W)));
				int32_t const oly = static_cast<int32_t>(std::lround(door->DoorOutY * static_cast<float>(CELL_LEPTON_H)));
				int32_t const jlep = static_cast<int32_t>(std::lround(Rand_Range(-34.0f, 34.0f)));
				int32_t jdx = 0;
				int32_t jdy = 0;
				CrowdSteer::Compute_Tangential_Door_Jitter_Leptons(dlx, dly, olx, oly, jlep, jdx, jdy);
				float const ox = door->DoorOutX + static_cast<float>(jdx) / static_cast<float>(CELL_LEPTON_W);
				float const oy = door->DoorOutY + static_cast<float>(jdy) / static_cast<float>(CELL_LEPTON_H);
				float const sx = door->DoorX + static_cast<float>(jdx) / static_cast<float>(CELL_LEPTON_W);
				float const sy = door->DoorY + static_cast<float>(jdy) / static_cast<float>(CELL_LEPTON_H);
				if (Spawn_Pedestrian(blk, env, ox, oy, false, 0.0f, 0.0f, sx, sy)) {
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
			if (p.State == CrowdMath::STATE_IDLE && (p.PoiKind != CrowdSchedule::POI_NONE || p.ShisaKanko)) {
				uint16_t const dwell_ticks = static_cast<uint16_t>(std::clamp(static_cast<int>(p.StateTimer * 15.0f), 0, 60000));
				int const sub_milli = std::clamp(static_cast<int>(std::fmod(std::max(0.0f, p.StateTimer * 15.0f), 1.0f) * 1000.0f), 0, 999);
				uint8_t const pers = _HasTokyoPersonas ? static_cast<uint8_t>(p.ArchetypeIdx % CrowdMath::TPERS_COUNT) : 0u;
				CrowdSchedule::ClipPick const cp = CrowdSchedule::Select_Poi_Clip(
					p.PoiKind, pers, p.SeedU, dwell_ticks, sub_milli,
					it->DoControls[DO_IDLE1].Count, it->DoControls[DO_IDLE2].Count, p.ShisaKanko);
				if (cp.ActionDo == CrowdSchedule::ACT_IDLE1) doit = DO_IDLE1;
				else if (cp.ActionDo == CrowdSchedule::ACT_IDLE2) doit = DO_IDLE2;
				anim_progress = (cp.ProgressPermille >= 0) ? (static_cast<float>(cp.ProgressPermille) / 1000.0f) : -1.0f;
			} else if (!p.HasUmbrella && (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CROSSWALK_WAIT)) {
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

	void Queue_Pedestrian_Accessory(
		Pedestrian const & p,
		InfantryTypeClass const * it,
		Coord const & ground,
		Point2D const & gp,
		Point2D const & pp,
		EnvironmentState const & env,
		bool is_hd_model)
	{
		if (_PendingAccessoryCount >= MAX_PEDESTRIANS) {
			return;
		}
		bool const want_ground_stain = (p.State == CrowdMath::STATE_CORPSE)
			&& (p.Death == CrowdMath::DEATH_SQUISH || p.Death == CrowdMath::DEATH_MELT);
		bool const want_burn_flame = (p.State == CrowdMath::STATE_DYING && p.Death == CrowdMath::DEATH_BURN);
		bool const want_umbrella = p.HasUmbrella
			&& (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT);
		if (!want_ground_stain && !want_burn_flame && !want_umbrella) {
			return;
		}

		PendingGpuAccessory & qa = _PendingAccessories[_PendingAccessoryCount++];
		qa.Kind = want_ground_stain ? 0u : (want_burn_flame ? 1u : 2u);
		qa.Death = static_cast<uint8_t>(p.Death);
		qa.Sx = static_cast<float>(pp.X);
		qa.Sy = static_cast<float>(pp.Y);
		qa.Gx = static_cast<float>(gp.X);
		qa.Gy = static_cast<float>(gp.Y);
		qa.GroundZ = Ground_Shadow_Depth(ground, qa.Gx, qa.Gy);
		qa.Seed = p.Seed;
		qa.AgeNorm = std::clamp(p.Age / std::max(p.Life, 0.5f), 0.0f, 1.0f);
		qa.FadeAlpha = CrowdMath::Crowd_Alpha(CrowdMath::Smoothstep(0.0f, 0.35f, p.Age), p.ShroudFade, env.Zoom);
		qa.FacingX = p.FacingX;
		qa.FacingY = p.FacingY;
		qa.StridePhase = p.StridePhase;
		qa.HeightPx = p.HeightPx;
		qa.StaticStance = (p.State == CrowdMath::STATE_CROSSWALK_WAIT || p.State == CrowdMath::STATE_IDLE);
		bool use_hd = is_hd_model;
		if (want_umbrella && !use_hd && Tc32_Is_Shown() && it != nullptr) {
			int const wearer_id = static_cast<int>(p.SeedU & 0x7FFFFFFFu);
			Tc32WearerScope const wearer(wearer_id);
			use_hd = Infantry_Visual_Sheet(*it, wearer_id, nullptr) != nullptr;
		}
		qa.UseHdUmbrella = use_hd;
	}

	void Emit_Pending_Accessory(PendingGpuAccessory const & qa, DaylightLookType const & look, float now_s)
	{
		if (qa.Kind == 0u) {
			float const radius = (qa.Death == static_cast<uint8_t>(CrowdMath::DEATH_SQUISH)) ? 5.2f : 6.4f;
			float const ang = std::atan2(qa.FacingY, qa.FacingX);
			float const ux = std::cos(ang);
			float const uy = std::sin(ang);
			float const nx = -uy;
			float const ny = ux;
			float const qx[4] = {
				qa.Gx + (-nx - ux) * radius, qa.Gx + (nx - ux) * radius,
				qa.Gx + (nx + ux) * radius,  qa.Gx + (-nx + ux) * radius
			};
			float const qy[4] = {
				qa.Gy + (-ny - uy) * radius * 0.65f, qa.Gy + (ny - uy) * radius * 0.65f,
				qa.Gy + (ny + uy) * radius * 0.65f,  qa.Gy + (-ny + uy) * radius * 0.65f
			};
			static constexpr float LX[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
			static constexpr float LY[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
			float const qz[4] = { qa.GroundZ, qa.GroundZ, qa.GroundZ, qa.GroundZ };

			GpuCfxShape cs;
			cs.List = GPU_CFX_GROUND;
			cs.Blend = GPU_CFX_ALPHA;
			cs.Kind = GPU_CFX_CROWD;
			cs.Seed = qa.Seed;
			cs.Age = qa.AgeNorm;
			cs.Time = now_s;
			cs.R = 0.30f;
			cs.G = 0.25f;
			cs.B = 0.25f;
			cs.A = 0.90f;
			cs.P[0] = radius * 2.0f;
			cs.P[1] = 0.0f;
			cs.P[2] = 2.0f;
			cs.P[3] = static_cast<float>(qa.Death);
			cs.P[4] = 0.0f;
			GpuCfx_Quad(cs, qx, qy, LX, LY, qz);
			++_FrameAccessories;
			return;
		}

		bool const want_burn_flame = (qa.Kind == 1u);
		float const screen_dx = qa.FacingX - qa.FacingY;
		float const screen_dy = qa.FacingX + qa.FacingY;
		float const screen_len = std::max(std::hypot(screen_dx, screen_dy), 1.0e-3f);
		float const tilt_x = std::clamp(screen_dx / screen_len, -1.0f, 1.0f);
		float const tilt_y = std::clamp(screen_dy / screen_len, -1.0f, 1.0f);
		float const stride_bob = qa.StaticStance ? 0.0f : (std::sin(qa.StridePhase * 2.0f) * 0.45f);
		float const night_dim = 1.0f - 0.28f * look.Moon;
		float const h = want_burn_flame ? (qa.HeightPx * 1.25f) : (qa.HeightPx * 1.50f);
		float const half_w = want_burn_flame ? (h * 0.48f) : (h * 0.45f);
		bool const classic_8bit = !want_burn_flame && !qa.UseHdUmbrella;
		float const draw_x = classic_8bit ? std::floor(qa.Sx + 0.5f) : qa.Sx;
		float const base_y = want_burn_flame ? (qa.Sy + 2.0f)
			: (classic_8bit ? std::floor(qa.Sy - 1.0f + stride_bob + 0.5f) : (qa.Sy - 1.0f + stride_bob));
		float const depth_bias = want_burn_flame ? 13.0f : 15.0f;

		GpuCfxShape ov;
		ov.List = GPU_CFX_WORLD;
		ov.Blend = GPU_CFX_ALPHA;
		ov.Kind = GPU_CFX_CROWD;
		ov.Seed = qa.Seed;
		ov.Age = 0.0f;
		ov.Time = now_s;
		ov.R = night_dim;
		ov.G = night_dim;
		ov.B = night_dim;
		ov.A = qa.FadeAlpha;
		ov.P[0] = h;
		ov.P[1] = want_burn_flame ? 0.0f : tilt_y;
		ov.P[2] = 3.0f;
		ov.P[3] = CrowdMath::Accessory_Style_Param(want_burn_flame, qa.UseHdUmbrella);
		ov.P[4] = tilt_x;
		GpuCfx_Upright(ov, draw_x, base_y, half_w, h, qa.GroundZ - depth_bias);
		++_FrameAccessories;
	}

	void Submit_Pedestrian_Sprite(int slot_idx, Pedestrian const & p, Rect const & cliprect, EnvironmentState const & env)
	{
		if (_CivTypes.empty() || LogicalSurface == nullptr) {
			return;
		}

		if (p.ShroudFade <= 0.02f) {
			return;
		}
		Coord const ground = Cell_Float_To_Coord(p.X, p.Y, 0.0f);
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

		// Squish stains and melt puddles draw exclusively through the ground CFX pass (queued here in single pass).
		if (p.State == CrowdMath::STATE_CORPSE && (p.Death == CrowdMath::DEATH_SQUISH || p.Death == CrowdMath::DEATH_MELT)) {
			Queue_Pedestrian_Accessory(p, nullptr, ground, gp, pp, env, false);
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

		// Soft translucency transitions when entering shelter doors, spawning, crossing shroud/fog, or fading out.
		float fade = CrowdMath::Smoothstep(0.0f, 0.35f, p.Age) * std::clamp(p.ShroudFade, 0.0f, 1.0f);
		if (p.State == CrowdMath::STATE_SHELTERING) {
			fade = (1.0f - CrowdMath::Smoothstep(0.0f, std::max(p.StateDuration, 0.05f), p.StateTimer)) * std::clamp(p.ShroudFade, 0.0f, 1.0f);
		} else if (p.State == CrowdMath::STATE_CORPSE) {
			fade = (1.0f - CrowdMath::Smoothstep(0.68f, 1.0f, p.Age / std::max(p.Life, 0.5f))) * std::clamp(p.ShroudFade, 0.0f, 1.0f);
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
		who.HoldingUmbrella = p.HasUmbrella
			&& (p.State == CrowdMath::STATE_IDLE || p.State == CrowdMath::STATE_CALM || p.State == CrowdMath::STATE_CROSSWALK_WAIT);
		if (p.GlanceX >= 0.0f && p.GlanceY >= 0.0f) {
			float const gdx = p.GlanceX - p.X;
			float const gdy = p.GlanceY - p.Y;
			if (gdx * gdx + gdy * gdy > 0.04f) {
				// Negated-Y right-handed mesh yaw so peds look AT cars/threats/trains instead of away!
				who.HasGlance = true;
				who.GlanceRad = CrowdMath::Compute_Glance_Rad(p.FacingX, p.FacingY, gdx, gdy);
			}
		}
		if (p.State == CrowdMath::STATE_STARTLED) {
			float const t = std::clamp(p.StateTimer / std::max(p.StateDuration, 0.05f), 0.0f, 1.0f);
			who.StartleRecoil = std::sin(t * 3.14159265f);
		}
		// Deterministic flat-slot Motion index disjoint from SimCrowd (0..95 -> GpuCrowds uses 96..383).
		who.SlotIndex = SimCrowdMath::MAX_SIM_ACTORS + slot_idx;

		if (Infantry3D::Draw_Passerby(who)) {
			++_FrameSprites;
			++_FrameHdSprites;
			Queue_Pedestrian_Accessory(p, it, ground, gp, pp, env, true);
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
		Queue_Pedestrian_Accessory(p, it, ground, gp, pp, env, hd_sheet != nullptr);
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

		if (p.ShroudFade <= 0.02f) {
			return;
		}
		Coord const ground = Cell_Float_To_Coord(p.X, p.Y, 0.0f);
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

		InfantryTypeClass const * it = _CivTypes.empty() ? nullptr : _CivTypes[p.ArchetypeIdx % _CivTypes.size()];
		bool const is_hd = (it != nullptr && Tc32_Is_Shown() && Infantry3D::Has_Model(*it));
		int const saved_count = _PendingAccessoryCount;
		_PendingAccessoryCount = 0;
		Queue_Pedestrian_Accessory(p, it, ground, gp, pp, env, is_hd);
		if (_PendingAccessoryCount > 0) {
			Emit_Pending_Accessory(_PendingAccessories[0], look, now_s);
		}
		_PendingAccessoryCount = saved_count;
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
		_ReplansThisFrame = 0;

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
			static std::vector<VisibleTrainSample> trains;
			Gather_Visible_Crushers(crushers, trains);
			Process_Crushers(crushers, trains, raw_now, env.IsUrbanTheater);
			for (int step = 0; step < steps; ++step) {
				for (Pedestrian & p : _Peds) {
					if (p.Active) {
						Update_Pedestrian(p, env, dt_s / static_cast<float>(steps));
					}
				}
				Resolve_Pedestrian_Anti_Clipping(dt_s / static_cast<float>(steps), env.IsUrbanTheater);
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
	_FrameBuildings.clear();
	_FrameBurningBuildingIDs.clear();
	_FrameVisibleBaseMembers.clear();
	_FrameWarnedCrossings.clear();
	_FrameCachesReady = false;
	_ShelterGrid.Clear();
	_ShelterByIDCount = 0;
	_ShelterGridGen = 0u;
	_ShelterListGen = 1u;
	_FrameShelterInbound.fill(0u);
	_FrameShelterInboundPic = ~0u;
	_ReplansThisFrame = 0;
	_PendingAccessoryCount = 0;
	_PendingAccessoryPicture = ~0u;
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
		UrbanDirector::Report_Active_Gpu_Peds(0);
		_PendingAccessoryCount = 0;
		_PendingAccessoryPicture = ~0u;
		_LastClockS = RenderInterp::Game_Seconds();
		return;
	}

	Infantry3D::Begin_Frame();
	Resolve_Civilian_Types(env.IsUrbanTheater);
	Resolve_Color_Schemes();
	Advance_Frame(env, RenderInterp::Game_Seconds());

	_FrameSprites = 0;
	_FrameHdSprites = 0;
	_PendingAccessoryCount = 0;
	_PendingAccessoryPicture = GpuMesh_Picture();
	int active_gpu_peds = 0;
	for (int i = 0; i < MAX_PEDESTRIANS; ++i) {
		if (_Peds[i].Active) {
			++active_gpu_peds;
			Submit_Pedestrian_Sprite(i, Drawn_Pedestrian(i), cliprect, env);
		}
	}
	UrbanDirector::Report_Active_Gpu_Peds(active_gpu_peds);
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
	// Single-pass accessory emission using quads pre-projected during Draw_Sprites (-0.25 ms Main CPU, C-11).
	if (_PendingAccessoryPicture == GpuMesh_Picture()) {
		for (int i = 0; i < _PendingAccessoryCount; ++i) {
			Emit_Pending_Accessory(_PendingAccessories[i], look, now_s);
		}
		return;
	}
	for (int i = 0; i < MAX_PEDESTRIANS; ++i) {
		if (_Peds[i].Active) {
			Submit_Pedestrian_Accessory(Drawn_Pedestrian(i), look, env, now_s);
		}
	}
}
