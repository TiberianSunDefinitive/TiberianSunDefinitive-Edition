/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "simcrowd.h"
#include "atmosphere.h"

#include "_infantr.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_weapon.h"
#include "_xmouse.h"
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
#include "gamemode.h"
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
#include "lightcon.h"
#include "infatype.h"
#include "inline.h"
#include "ion.h"
#include "isotype.h"
#include "lightcon.h"
#include "moveprev.h"
#include "observerzoom.h"
#include "options.h"
#include "overlay.h"
#include "overlay.hh"
#include "overtype.h"
#include "quarantine.h"
#include "railtraffic.h"
#include "renderinterp.h"
#include "roadsignals.h"
#include "roadtraffic.h"
#include "rulegate.h"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "scheme.h"
#include "session.h"
#include "shapeset.h"
#include "simcrowdmath.h"
#include "spawner.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "techno.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "unit.h"
#include "unitind.h"
#include "unittype.h"
#include "urbandirector.h"
#include "urbandirectormath.h"
#include "urbangeofence.h"
#include "visceroidchance.h"
#include "voc.h"
#include "warhead.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

	using namespace SimCrowdMath;
	using CrowdSteer::WCELL_CONTAM;
	using CrowdSteer::WCELL_CROSSWALK;
	using CrowdSteer::WCELL_KOSENKYO;
	using CrowdSteer::WCELL_RAIL_XING;
	using CrowdSteer::WCELL_ROAD;
	using CrowdSteer::WCELL_SIDEWALK;
	using CrowdSteer::WCELL_VOID;
	using CrowdSteer::WCELL_WALKABLE;

	constexpr uint8_t SCELL_VOID = WCELL_VOID;
	constexpr uint8_t SCELL_WALKABLE = WCELL_WALKABLE;
	constexpr uint8_t SCELL_SIDEWALK = WCELL_SIDEWALK;
	constexpr uint8_t SCELL_ROAD = WCELL_ROAD;
	constexpr uint8_t SCELL_CONTAM = WCELL_CONTAM;
	constexpr uint8_t SCELL_CROSSWALK = WCELL_CROSSWALK;
	constexpr uint8_t SCELL_RAIL_XING = WCELL_RAIL_XING;
	constexpr uint8_t SCELL_KOSENKYO = WCELL_KOSENKYO;

	constexpr uint32_t RNG_SALT = 0xC20D51A7u;

	struct DirectorState {
		bool Active = false;
		uint8_t Mode = static_cast<uint8_t>(CrowdMath::MODE_AUTO);
		bool IsUrbanTheater = false;
		uint32_t RngState = 1u;
		uint32_t TickCount = 0u;
		uint16_t SpawnCooldown = 0u;
		uint16_t VisceroidCooldown = 0u;
		uint16_t ShelterCount = 0u;
		uint16_t IncidentHead = 0u;
		uint16_t IncidentCount = 0u;
		std::array<SimActor, MAX_SIM_ACTORS> Actors{};
		std::array<SimShelter, MAX_SIM_SHELTERS> Shelters{};
		std::array<SimIncident, MAX_INCIDENTS> Incidents{};
		std::array<HouseCollateral, MAX_HOUSES> Collateral{};
	};

	struct StaticGrid {
		bool Built = false;
		int X0 = 0;
		int Y0 = 0;
		int W = 0;
		int H = 0;
		std::vector<uint8_t> Cells;
		std::vector<uint8_t> KosenkyoKind;	// 0=none, 1=JPRP11 stair tower, 2=JPRP10 overpass span
		uint16_t PoiCount = 0u;
		std::array<CrowdSchedule::PoiEntry, CrowdSchedule::MAX_POIS> Pois{};
	};

	struct AmbientCarSample {
		int32_t X = 0;
		int32_t Y = 0;
		int32_t Z = 0;
		int16_t Fx = 256;
		int16_t Fy = 0;
	};

	struct VisualTransitItem {
		int CellX = 0;
		int CellY = 0;
		int Passengers = 0;
		uint32_t Frame = 0u;
		uint8_t Kind = 0u;
		bool Active = false;
	};

	struct ShelterIdEntry {
		int32_t BuildingID = -1;
		uint16_t Index = 0u;
	};

	struct ChimeStamp {
		int16_t CellX = -100;
		int16_t CellY = -100;
		int Frame = -1000;
	};

	struct PendingSimAccessory {
		uint8_t Kind = 0u;		// 0=stain, 1=burn, 2=umbrella
		uint8_t Death = 0u;
		bool UseHdUmbrella = false;
		bool StaticStance = false;
		float Sx = 0.0f;
		float Sy = 0.0f;
		float Gx = 0.0f;
		float Gy = 0.0f;
		float GroundZ = 0.0f;
		float SeedF = 0.0f;
		float AgeNorm = 0.0f;
		float FadeAlpha = 1.0f;
		float FacingX = 1.0f;
		float FacingY = 0.0f;
		float StridePhaseRad = 0.0f;
		float HeightPx = 16.0f;
	};

	constexpr uint8_t INCIDENT_ESCALATION_CONSUMED_BIT = 0x80u;

	DirectorState _State;
	StaticGrid _Grid;

	// Pre-allocated tick-local sim scratch buffers (zero per-tick heap allocations, never serialized).
	CrowdSteer::WalkPlannerScratch _WalkScratch{};
	CrowdSteer::SpatialHash<MAX_SIM_ACTORS, 128> _ActorHash{};
	CrowdSteer::SpatialHash<MAX_SIM_SHELTERS, 128> _ShelterGrid{};
	std::array<ShelterIdEntry, MAX_SIM_SHELTERS> _ShelterByID{};
	uint16_t _ShelterByIDCount = 0u;
	bool _ShelterIndexBuilt = false;
	std::array<uint8_t, MAX_SIM_SHELTERS> _TickShelterInbound{};
	uint32_t _TickShelterInboundTick = ~0u;
	std::array<AmbientCarSample, 32> _TickAmbientCars{};
	int _TickAmbientCarCount = 0;
	std::vector<Cell> _TickWarnedCrossingsFallback;
	int _ReplansThisTick = 0;

	// Presentation-only caches (never read by simulation, never saved or CRC'd).
	std::array<CrowdMath::CrosswalkStart, MAX_SIM_ACTORS> _Crossings{};
	std::array<ChimeStamp, 8> _ChimeHistory{};
	uint8_t _ChimeCursor = 0u;
	std::array<VisualTransitItem, 8> _VisualTransitQueue{};
	uint8_t _VisualTransitHead = 0u;
	uint8_t _VisualTransitTail = 0u;
	std::array<PendingSimAccessory, MAX_SIM_ACTORS> _PendingAccessories{};
	int _PendingAccessoryCount = 0;
	unsigned _PendingAccessoryPicture = ~0u;
	std::vector<InfantryTypeClass const *> _CivTypes;
	bool _HasTokyoPersonas = false;
	InfantryTypeClass const * _MedicType = nullptr;
	InfantryTypeClass const * _PoliceType = nullptr;
	InfantryTypeClass const * _FireType = nullptr;
	InfantryTypeClass const * _MaintType = nullptr;
	InfantryTypeClass const * _UniformType = nullptr;
	int _CivTypesCountSnap = -1;
	int _CivTypesTheaterSnap = -2;
	int _CivSchemes[CivilianPaint::COLOURS] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
	int _CivSchemeCountSnap = -1;
	ColorScheme const * _CivSchemeFirstSnap = nullptr;
	VocType _VocDeath[6] = { VOC_NONE, VOC_NONE, VOC_NONE, VOC_NONE, VOC_NONE, VOC_NONE };
	VocType _VocSquish[2] = { VOC_NONE, VOC_NONE };
	bool _VocsResolved = false;
	int _LastDeathSfxFrame = -100;
	int _LastSquishSfxFrame = -100;
	int _LastInViewCount = 0;
	int _FrameSprites = 0;
	int _FrameHdSprites = 0;
	int _FrameAccessories = 0;
	int _DiagFrame = -1000;
	void (*_EventSink)(SimCrowd::EventKind, Coord const &) = nullptr;

	void Emit_Event(SimCrowd::EventKind kind, Coord const & at)
	{
		if (_EventSink != nullptr) {
			_EventSink(kind, at);
		}
	}

	// Presentation-only per-intersection CrosswalkChime throttling (~60 ticks / 4 s cooldown)
	// so Shibuya crosswalk groups stepping off together emit one crisp chime instead of 8 stacked chimes.
	void Emit_Crosswalk_Chime_Throttled(Coord const & at)
	{
		if (_EventSink == nullptr) {
			return;
		}
		int const cx = at.X / LEPTONS_PER_CELL;
		int const cy = at.Y / LEPTONS_PER_CELL;
		int const cur_frame = static_cast<int>(Frame);
		for (ChimeStamp const & cs : _ChimeHistory) {
			if (cur_frame >= cs.Frame && (cur_frame - cs.Frame) < 60
				&& std::abs(cx - static_cast<int>(cs.CellX)) <= 2
				&& std::abs(cy - static_cast<int>(cs.CellY)) <= 2) {
				return;
			}
		}
		ChimeStamp & slot = _ChimeHistory[_ChimeCursor & 7u];
		slot.CellX = static_cast<int16_t>(cx);
		slot.CellY = static_cast<int16_t>(cy);
		slot.Frame = cur_frame;
		_ChimeCursor = static_cast<uint8_t>((_ChimeCursor + 1u) & 7u);
		_EventSink(SimCrowd::EventKind::CrosswalkChime, at);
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

	// Rule S1: Absolute Stealth Blindness — cloaked/stealthed units are 100% invisible to synced crowds.
	bool Is_Stealthed_Sim(TechnoClass const * t)
	{
		return t == nullptr || t->Cloak != UNCLOAKED || t->Is_Using_Stealth();
	}

	uint8_t Grid_Flags_At(int cx, int cy)
	{
		int const lx = cx - _Grid.X0;
		int const ly = cy - _Grid.Y0;
		if (!_Grid.Built || lx < 0 || ly < 0 || lx >= _Grid.W || ly >= _Grid.H) {
			return SCELL_VOID;
		}
		return _Grid.Cells[static_cast<size_t>(ly) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(lx)];
	}

	uint8_t Kosenkyo_Kind_At(int cx, int cy)
	{
		int const lx = cx - _Grid.X0;
		int const ly = cy - _Grid.Y0;
		if (!_Grid.Built || lx < 0 || ly < 0 || lx >= _Grid.W || ly >= _Grid.H || _Grid.KosenkyoKind.empty()) {
			return 0u;
		}
		return _Grid.KosenkyoKind[static_cast<size_t>(ly) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(lx)];
	}

	bool Cell_Has_Building_Sim(int cx, int cy)
	{
		Cell const where(cx, cy);
		if (!Map.Is_Valid(where)) {
			return false;
		}
		CellClass const & cell = Map[where];
		return cell.Cell_Building() != nullptr || cell.Flag.Occupy.Building;
	}

	bool Is_Cell_Passable_Sim(int cx, int cy)
	{
		uint8_t const f = Grid_Flags_At(cx, cy);
		if ((f & SCELL_VOID) != 0u || (f & SCELL_WALKABLE) == 0u || (f & SCELL_CONTAM) != 0u) {
			return false;
		}
		Cell const where(cx, cy);
		if (!Map.Is_Valid(where)) {
			return false;
		}
		CellClass const & cell = Map[where];
		if ((f & SCELL_KOSENKYO) != 0u) {
			// Kosenkyo pedestrian overpass spans freely above ground rails.
			return cell.Cell_Building() == nullptr && !cell.Flag.Occupy.Building && cell.Land_Type() != LAND_WALL;
		}
		if (cell.Cell_Building() != nullptr || cell.Flag.Occupy.Building || cell.Land_Type() == LAND_WALL) {
			return false;
		}
		if (cell.Overlay != OVERLAY_NONE) {
			if (Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE
				|| cell.Overlay == OVERLAY_VEINS
				|| cell.Overlay == OVERLAY_VEINHOLE
				|| cell.Overlay == OVERLAY_VEINHOLE_DUMMY
				|| (cell.Overlay < OverlayTypes.Count() && OverlayTypes[cell.Overlay] != nullptr && OverlayTypes[cell.Overlay]->IsWall)) {
				return false;
			}
		}
		return true;
	}

	bool Is_Unsealed_Eviction_Cell_Sim(int cx, int cy)
	{
		if (!Is_Cell_Passable_Sim(cx, cy)) {
			return false;
		}
		Cell const where(cx, cy);
		if (UrbanDirector::Is_Active()) {
			if (UrbanDirector::Walk_Island(where) == 0u) {
				return false;
			}
			UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(where);
			if ((gq.LayerBits & (UrbanGeofence::GF_BASE_CORE | UrbanGeofence::GF_HARD_CIV_EXCLUDE | UrbanGeofence::GF_MAP_EXCLUDE)) != 0u) {
				return false;
			}
		}
		static constexpr int DX4[4] = { 0, 1, 0, -1 };
		static constexpr int DY4[4] = { -1, 0, 1, 0 };
		int degree = 0;
		for (int d = 0; d < 4; ++d) {
			int const nx = cx + DX4[d];
			int const ny = cy + DY4[d];
			if (!Is_Cell_Passable_Sim(nx, ny)) {
				continue;
			}
			if (UrbanDirector::Is_Active()
				&& UrbanDirector::Evaluate_Move(where, Cell(nx, ny), UrbanGeofence::AGENT_PED_FLEE) == UrbanGeofence::MovePermit::Deny) {
				continue;
			}
			++degree;
		}
		return degree > 0;
	}

	bool Inside_Building_Wall_Margin_Sim(int32_t lx, int32_t ly, int32_t from_x, int32_t from_y)
	{
		constexpr int32_t WALL_MARGIN = 48;
		int const cx = lx / LEPTONS_PER_CELL;
		int const cy = ly / LEPTONS_PER_CELL;
		int32_t const rx = lx - cx * LEPTONS_PER_CELL;
		int32_t const ry = ly - cy * LEPTONS_PER_CELL;
		if (rx < WALL_MARGIN && Cell_Has_Building_Sim(cx - 1, cy) && lx <= from_x) {
			return true;
		}
		if (rx > (LEPTONS_PER_CELL - WALL_MARGIN) && Cell_Has_Building_Sim(cx + 1, cy) && lx >= from_x) {
			return true;
		}
		if (ry < WALL_MARGIN && Cell_Has_Building_Sim(cx, cy - 1) && ly <= from_y) {
			return true;
		}
		if (ry > (LEPTONS_PER_CELL - WALL_MARGIN) && Cell_Has_Building_Sim(cx, cy + 1) && ly >= from_y) {
			return true;
		}
		return false;
	}

	int32_t Base_Terrain_Z_At(int32_t lx, int32_t ly)
	{
		int32_t const wx = std::clamp(lx, 0, MAP_CELL_W * LEPTONS_PER_CELL - 1);
		int32_t const wy = std::clamp(ly, 0, MAP_CELL_H * LEPTONS_PER_CELL - 1);
		Coord c(wx, wy, 0);
		int32_t gz = Map.Get_Height_GL(c);
		if (gz == 0) {
			Cell const cell(wx / LEPTONS_PER_CELL, wy / LEPTONS_PER_CELL);
			if (Map.Is_Valid(cell)) {
				gz = Map[cell].Cell_Coord().Z;
			}
		}
		return gz;
	}

	int32_t Ground_Z_At(int32_t lx, int32_t ly)
	{
		int32_t gz = Base_Terrain_Z_At(lx, ly);
		int const cx = lx / LEPTONS_PER_CELL;
		int const cy = ly / LEPTONS_PER_CELL;
		uint8_t const kk = Kosenkyo_Kind_At(cx, cy);
		if (kk != 0u) {
			int32_t const rx = lx - cx * LEPTONS_PER_CELL;
			int32_t const ry = ly - cy * LEPTONS_PER_CELL;
			auto const is_ground_exit = [](int nx, int ny) -> bool {
				return Kosenkyo_Kind_At(nx, ny) == 0u
					&& (Grid_Flags_At(nx, ny) & SCELL_SIDEWALK) != 0u;
			};
			gz += CrowdSteer::Compute_Kosenkyo_Cell_Lift(
				kk,
				Kosenkyo_Kind_At(cx + 1, cy),
				Kosenkyo_Kind_At(cx - 1, cy),
				Kosenkyo_Kind_At(cx, cy + 1),
				Kosenkyo_Kind_At(cx, cy - 1),
				is_ground_exit(cx + 1, cy),
				is_ground_exit(cx - 1, cy),
				is_ground_exit(cx, cy + 1),
				is_ground_exit(cx, cy - 1),
				rx, ry);
		}
		return gz;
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

	bool Can_Step_Sim(int32_t from_x, int32_t from_y, int32_t to_x, int32_t to_y, bool forbid_road, uint8_t agent_mask = UrbanGeofence::AGENT_PED_CALM)
	{
		int const from_cx = from_x / LEPTONS_PER_CELL;
		int const from_cy = from_y / LEPTONS_PER_CELL;
		int const to_cx = to_x / LEPTONS_PER_CELL;
		int const to_cy = to_y / LEPTONS_PER_CELL;

		if (!Is_Cell_Passable_Sim(to_cx, to_cy)) {
			return false;
		}
		if (Inside_Building_Wall_Margin_Sim(to_x, to_y, from_x, from_y)) {
			return false;
		}
		if (forbid_road && (Grid_Flags_At(to_cx, to_cy) & SCELL_ROAD) != 0u) {
			return false;
		}
		if (UrbanDirector::Is_Active() && (from_cx != to_cx || from_cy != to_cy)) {
			if (UrbanDirector::Evaluate_Move(Cell(from_cx, from_cy), Cell(to_cx, to_cy), agent_mask) == UrbanGeofence::MovePermit::Deny) {
				return false;
			}
		}
		int32_t const from_z = Base_Terrain_Z_At(from_x, from_y);
		int32_t const to_z = Base_Terrain_Z_At(to_x, to_y);
		if (CrowdSteer::Has_Cliff_Delta(from_z, to_z, LEVEL_LEPTON_H)) {
			return false;
		}
		if (from_cx == to_cx && from_cy == to_cy) {
			return true;
		}

		// Validate intervening cells along longer steps and diagonal corner flanks against walls/cliffs/curbs/geofences.
		int const dcx = to_cx - from_cx;
		int const dcy = to_cy - from_cy;
		int const steps = std::max(std::abs(dcx), std::abs(dcy));
		int prev_cx = from_cx;
		int prev_cy = from_cy;
		int32_t prev_z = from_z;
		for (int s = 1; s <= steps; ++s) {
			int const cur_cx = from_cx + (dcx * s) / steps;
			int const cur_cy = from_cy + (dcy * s) / steps;
			if (!Is_Cell_Passable_Sim(cur_cx, cur_cy)) {
				return false;
			}
			if (forbid_road && (Grid_Flags_At(cur_cx, cur_cy) & SCELL_ROAD) != 0u) {
				return false;
			}
			if (UrbanDirector::Is_Active() && (cur_cx != prev_cx || cur_cy != prev_cy)) {
				if (UrbanDirector::Evaluate_Move(Cell(prev_cx, prev_cy), Cell(cur_cx, cur_cy), agent_mask) == UrbanGeofence::MovePermit::Deny) {
					return false;
				}
			}
			int32_t const cur_z = Base_Terrain_Z_At(cur_cx * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2),
				cur_cy * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2));
			if (CrowdSteer::Has_Cliff_Delta(prev_z, cur_z, LEVEL_LEPTON_H)) {
				return false;
			}
			if (cur_cx != prev_cx && cur_cy != prev_cy) {
				// Diagonal crossing: both flanking cells must be passable, curb-compliant, and within elevation delta.
				int const flank1_x = cur_cx;
				int const flank1_y = prev_cy;
				int const flank2_x = prev_cx;
				int const flank2_y = cur_cy;
				if (!Is_Cell_Passable_Sim(flank1_x, flank1_y) || !Is_Cell_Passable_Sim(flank2_x, flank2_y)) {
					return false;
				}
				if (forbid_road && (((Grid_Flags_At(flank1_x, flank1_y) & SCELL_ROAD) != 0u)
					|| ((Grid_Flags_At(flank2_x, flank2_y) & SCELL_ROAD) != 0u))) {
					return false;
				}
				int32_t const f1_z = Base_Terrain_Z_At(flank1_x * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2),
					flank1_y * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2));
				int32_t const f2_z = Base_Terrain_Z_At(flank2_x * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2),
					flank2_y * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2));
				if (CrowdSteer::Has_Cliff_Delta(prev_z, f1_z, LEVEL_LEPTON_H) || CrowdSteer::Has_Cliff_Delta(prev_z, f2_z, LEVEL_LEPTON_H)) {
					return false;
				}
			}
			prev_cx = cur_cx;
			prev_cy = cur_cy;
			prev_z = cur_z;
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

	bool Building_Is_Near_Tiberium_Sim(BuildingClass const * b)
	{
		if (b == nullptr || b->Class == nullptr) {
			return false;
		}
		Cell const origin = b->Get_Cell();
		int const bw = std::max(1, static_cast<int>(b->Class->Width()));
		int const bh = std::max(1, static_cast<int>(b->Class->Height()));
		int const r = Quarantine::CROWD_EXCLUSION_REACH;
		for (int dy = -r; dy < bh + r; ++dy) {
			for (int dx = -r; dx < bw + r; ++dx) {
				Cell const nc(static_cast<int>(origin.X) + dx, static_cast<int>(origin.Y) + dy);
				if (Map.In_Radar(nc) && Map[nc].Tiberium_Type_Here() != TIBERIUM_NONE) {
					return true;
				}
			}
		}
		return false;
	}

	bool Building_Is_Valid_Shelter_Sim(BuildingClass const * b)
	{
		if (b == nullptr || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->Class == nullptr) {
			return false;
		}
		if (b->Class->IsInvisibleInGame || b->Class->IsWall) {
			return false;
		}
		// Pure integer yellow-health test (strength * 2 > max_strength avoids float health ratio).
		int const max_hp = std::max(1, static_cast<int>(b->Class->MaxStrength));
		if (b->Strength * 2 <= max_hp) {
			return false;
		}
		if (b->Cargo.How_Many() > 0) {
			return false;
		}
		if (Building_Has_Active_Fire(b) || Building_Is_Near_Tiberium_Sim(b)) {
			return false;
		}
		bool comm = false;
		bool subway = false;
		uint16_t const hub = CrowdMath::Building_Hub_Score(b->Class->IniName, b->Class->CanBeOccupied, b->Class->IsTechBuilding, comm, subway);
		return hub > 0u;
	}

	bool Find_Building_Door_Sim(BuildingClass const * b, int32_t & out_lx, int32_t & out_ly, int32_t & out_thresh_x, int32_t & out_thresh_y)
	{
		if (b == nullptr || b->Class == nullptr) {
			return false;
		}
		int const bw = std::max(1, static_cast<int>(b->Class->Width()));
		int const bh = std::max(1, static_cast<int>(b->Class->Height()));
		Cell const origin = b->PositionCell;
		CrowdSteer::DoorFacing const facing = CrowdSteer::Parse_Building_Facing(b->Class->IniName);
		int fdx = 0;
		int fdy = 0;
		CrowdSteer::Facing_Outward_Delta(facing, fdx, fdy);
		int best_cx = -1;
		int best_cy = -1;
		int best_pri = -1;

		for (int dy = -1; dy <= bh; ++dy) {
			for (int dx = -1; dx <= bw; ++dx) {
				if (dx >= 0 && dx < bw && dy >= 0 && dy < bh) {
					continue;
				}
				// Require an orthogonal doorway cell flush with a building face, never a diagonal corner.
				if ((dx == -1 || dx == bw) && (dy == -1 || dy == bh)) {
					continue;
				}
				int const cx = static_cast<int>(origin.X) + dx;
				int const cy = static_cast<int>(origin.Y) + dy;
				if (!Is_Cell_Passable_Sim(cx, cy)) {
					continue;
				}
				uint8_t const f = Grid_Flags_At(cx, cy);
				int pri = ((f & SCELL_SIDEWALK) != 0u) ? 4 : (((f & SCELL_ROAD) != 0u) ? 2 : 1);
				// Facing-aware doorway matching (_S/_E/_N/_W and directional Tokyo suffixes).
				bool const matches_facing = (fdy > 0 && dy == bh) || (fdy < 0 && dy == -1)
					|| (fdx > 0 && dx == bw) || (fdx < 0 && dx == -1);
				if (matches_facing) {
					pri += 16;
				} else if (facing == CrowdSteer::DFACE_NONE && (dy == bh || dx == bw)) {
					pri += 4;
				}
				// Prefer centered doorway cells along the matching face.
				if ((dy == bh || dy == -1) && dx == bw / 2) pri += 2;
				if ((dx == bw || dx == -1) && dy == bh / 2) pri += 2;
				if (UrbanDirector::Is_Active() && UrbanDirector::Walk_Island(Cell(cx, cy)) != 0u) {
					pri += 4;
				}
				if (pri > best_pri) {
					best_pri = pri;
					best_cx = cx;
					best_cy = cy;
				}
			}
		}
		if (best_cx < 0) {
			return false;
		}
		CrowdSteer::Compute_Door_Threshold_Leptons(
			static_cast<int>(origin.X), static_cast<int>(origin.Y), bw, bh,
			best_cx, best_cy, out_lx, out_ly, out_thresh_x, out_thresh_y);
		return true;
	}

	BuildingClass const * Find_Building_By_ID(int32_t id)
	{
		if (id < 0) {
			return nullptr;
		}
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (b != nullptr && b->Fetch_ID() == id) {
				return b;
			}
		}
		return nullptr;
	}

	bool Is_At_Valid_Doorway_Sim(int32_t lx, int32_t ly, int32_t building_id, int32_t max_dist_leptons)
	{
		if (building_id < 0 || !Is_Cell_Passable_Sim(lx / LEPTONS_PER_CELL, ly / LEPTONS_PER_CELL)) {
			return false;
		}
		if (!Building_Is_Valid_Shelter_Sim(Find_Building_By_ID(building_id))) {
			return false;
		}
		for (uint16_t i = 0u; i < _State.ShelterCount; ++i) {
			SimShelter const & s = _State.Shelters[i];
			if (s.BuildingID == building_id && (s.Flags & SFLAG_VALID) != 0u) {
				return Dist2D_Leptons(lx - s.DoorX, ly - s.DoorY) <= max_dist_leptons;
			}
		}
		return false;
	}

	int House_Index_Of(TechnoClass const * source)
	{
		if (source == nullptr || source->House == nullptr) {
			return -1;
		}
		int const hid = static_cast<int>(source->House->HeapID);
		return (hid >= 0 && hid < MAX_HOUSES) ? hid : -1;
	}

	bool Is_Combat_House(HouseClass const * h)
	{
		if (h == nullptr || h->Class == nullptr || h->Class->IsMultiplayPassive) {
			return false;
		}
		return !CrowdMath::Str_Eq_NoCase(h->Class->IniName, "Neutral")
			&& !CrowdMath::Str_Eq_NoCase(h->Class->IniName, "Special");
	}

	bool Is_Actor_Grounded_Live(SimActor const & a)
	{
		return a.State != SIM_INACTIVE && a.State != SIM_DYING && a.State != SIM_CORPSE
			&& a.State != SIM_SHELTERING && a.State != SIM_WOUNDED;
	}

	void Apply_Door_Goal_Spread_Sim(int32_t from_x, int32_t from_y, int32_t door_x, int32_t door_y, uint32_t seed_u, int32_t & out_x, int32_t & out_y)
	{
		int16_t fx = 256;
		int16_t fy = 0;
		Normalize_Dir256(door_x - from_x, door_y - from_y, fx, fy);
		int32_t ldx = 0;
		int32_t ldy = 0;
		Compute_Lateral_Offset_Int(fx, fy, seed_u, DOOR_SPREAD_LEPTONS, ldx, ldy);
		int32_t const cx = door_x + ldx;
		int32_t const cy = door_y + ldy;
		if (Can_Step_Sim(door_x, door_y, cx, cy, false)) {
			out_x = cx;
			out_y = cy;
		} else {
			out_x = door_x;
			out_y = door_y;
		}
	}

	bool Find_Passable_Near_Sim(int32_t lx, int32_t ly, int max_radius_cells, int32_t & out_x, int32_t & out_y);

	void Dispatch_Beat_Cop_To_Scene(SimActor & cop, int32_t scene_x, int32_t scene_y)
	{
		cop.Flags &= static_cast<uint8_t>(~AFLAG_UMBRELLA);
		cop.ThreatX = scene_x;
		cop.ThreatY = scene_y;
		int32_t post_x = scene_x;
		int32_t post_y = scene_y;
		Compute_Crew_Post_Leptons(cop.X, cop.Y, scene_x, scene_y, static_cast<int>(cop.SeedU & 1u), post_x, post_y);
		Find_Passable_Near_Sim(post_x, post_y, 2, post_x, post_y);
		cop.GoalX = post_x;
		cop.GoalY = post_y;
		cop.ShelterBuildingID = -1;
		cop.State = SIM_CREW_DEPLOY;
		cop.StateTicks = 0u;
	}

	void Alert_Beat_Cops_At(int32_t scene_x, int32_t scene_y, TechnoClass * attacker)
	{
		bool const on_foot = (attacker != nullptr && !Is_Stealthed_Sim(attacker) && attacker->RTTI == RTTI_INFANTRY
			&& attacker->IsActive && !attacker->IsInLimbo && attacker->Strength > 0 && attacker->HeightAGL == 0);
		Coord const att_pos = on_foot ? attacker->Center_Coord() : Coord(scene_x, scene_y, Ground_Z_At(scene_x, scene_y));
		for (SimActor & officer : _State.Actors) {
			if (officer.Role != SROLE_POLICE || (officer.State != SIM_CALM && officer.State != SIM_CROSSWALK_WAIT)) {
				continue;
			}
			int32_t const dist_scene = Dist2D_Leptons(scene_x - officer.X, scene_y - officer.Y);
			int32_t const dist_att = Dist2D_Leptons(att_pos.X - officer.X, att_pos.Y - officer.Y);
			if (std::min(dist_scene, dist_att) <= BEAT_COP_WITNESS_RADIUS_LEPTONS) {
				Dispatch_Beat_Cop_To_Scene(officer, scene_x, scene_y);
			}
		}
	}

	void Resolve_Actor_Overlaps_Sim(void)
	{
		auto try_nudge = [](SimActor & actor, int32_t ox, int32_t oy) {
			if (ox == 0 && oy == 0) {
				return;
			}
			// Keep crosswalk-waiting pedestrians on the curb: never shove them onto the roadway.
			bool const forbid_road = (actor.State == SIM_CROSSWALK_WAIT)
				&& ((Grid_Flags_At(actor.X / LEPTONS_PER_CELL, actor.Y / LEPTONS_PER_CELL) & SCELL_ROAD) == 0u);
			uint8_t const mask = (actor.Role != SROLE_CIVILIAN) ? UrbanGeofence::AGENT_RESPONDER
				: ((actor.State == SIM_FLEE) ? UrbanGeofence::AGENT_PED_FLEE : UrbanGeofence::AGENT_PED_CALM);
			int32_t const tx = std::clamp(actor.X + ox, 256, (MAP_CELL_W - 2) * LEPTONS_PER_CELL);
			int32_t const ty = std::clamp(actor.Y + oy, 256, (MAP_CELL_H - 2) * LEPTONS_PER_CELL);
			if (Can_Step_Sim(actor.X, actor.Y, tx, ty, forbid_road, mask)) {
				actor.X = tx;
				actor.Y = ty;
				actor.Z = Ground_Z_At(actor.X, actor.Y);
			} else if (ox != 0 && Can_Step_Sim(actor.X, actor.Y, tx, actor.Y, forbid_road, mask)) {
				actor.X = tx;
				actor.Z = Ground_Z_At(actor.X, actor.Y);
			} else if (oy != 0 && Can_Step_Sim(actor.X, actor.Y, actor.X, ty, forbid_road, mask)) {
				actor.Y = ty;
				actor.Z = Ground_Z_At(actor.X, actor.Y);
			}
		};

		// Two bounded deterministic projection passes cleanly reduce residual overlap without crossing corners or curbs.
		for (int pass = 0; pass < 2; ++pass) {
			for (int i = 0; i < MAX_SIM_ACTORS; ++i) {
				SimActor & a = _State.Actors[i];
				if (!Is_Actor_Grounded_Live(a)) {
					continue;
				}
				for (int j = i + 1; j < MAX_SIM_ACTORS; ++j) {
					SimActor & b = _State.Actors[j];
					if (!Is_Actor_Grounded_Live(b)) {
						continue;
					}
					int32_t const min_sep = (a.State == SIM_CROSSWALK_WAIT && b.State == SIM_CROSSWALK_WAIT)
						? 72
						: ((a.State == SIM_FLEE || b.State == SIM_FLEE) ? MIN_FLEE_SEP_LEPTONS : MIN_ACTOR_SEP_LEPTONS);
					int32_t const dx = a.X - b.X;
					int32_t const dy = a.Y - b.Y;
					if (dx >= min_sep || dx <= -min_sep || dy >= min_sep || dy <= -min_sep) {
						continue;
					}
					int32_t const dist = Dist2D_Leptons(dx, dy);
					if (dist >= min_sep) {
						continue;
					}
					int16_t nx256 = 256;
					int16_t ny256 = 0;
					if (dist > 0) {
						Normalize_Dir256(dx, dy, nx256, ny256);
					} else {
						static int16_t const SEP_DX[8] = { 256, 181, 0, -181, -256, -181, 0, 181 };
						static int16_t const SEP_DY[8] = { 0, 181, 256, 181, 0, -181, -256, -181 };
						uint32_t const dir_idx = CrowdMath::Hash_U32(a.SeedU ^ b.SeedU ^ (static_cast<uint32_t>(i) * 31u + static_cast<uint32_t>(j))) & 7u;
						nx256 = SEP_DX[dir_idx];
						ny256 = SEP_DY[dir_idx];
					}
					int32_t const push = (min_sep - dist + 1) / 2;
					int32_t const px = (static_cast<int32_t>(nx256) * push) / 256;
					int32_t const py = (static_cast<int32_t>(ny256) * push) / 256;
					try_nudge(a, px, py);
					try_nudge(b, -px, -py);
				}
			}
		}
	}

	void Record_Incident(IncidentKind kind, int32_t lx, int32_t ly, int house_idx, uint8_t severity, TechnoClass * attacker = nullptr, uint8_t extra_flags = 0u)
	{
		// Rule S1: never leak cloaked/stealthed attacker identity into synced civilian incidents.
		TechnoClass const * const safe_attacker = (attacker != nullptr && !Is_Stealthed_Sim(attacker)) ? attacker : nullptr;
		uint8_t uinc_flags = extra_flags;
		if (kind == INC_FATALITY || kind == INC_TIB_MELT || kind == INC_COLLAPSE) {
			uinc_flags |= UrbanDirectorMath::UINC_FATAL;
		}
		if (kind == INC_BURN) {
			uinc_flags |= UrbanDirectorMath::UINC_FIRE;
		}

		size_t const slot = static_cast<size_t>(_State.IncidentHead % MAX_INCIDENTS);
		SimIncident & inc = _State.Incidents[slot];
		inc.Kind = static_cast<uint8_t>(kind);
		inc.Severity = static_cast<uint8_t>(severity & ~INCIDENT_ESCALATION_CONSUMED_BIT);
		if ((uinc_flags & UrbanDirectorMath::UINC_AI_ACCIDENTAL) != 0u) {
			inc.Severity |= INCIDENT_ESCALATION_CONSUMED_BIT;
		}
		inc.Flags = uinc_flags;
		inc.InstigatorHouse = static_cast<int16_t>(house_idx);
		inc.AttackerRTTI = (safe_attacker != nullptr) ? static_cast<int16_t>(safe_attacker->Fetch_RTTI()) : static_cast<int16_t>(RTTI_NONE);
		inc.AttackerID = (safe_attacker != nullptr) ? safe_attacker->Fetch_ID() : -1;
		inc.X = lx;
		inc.Y = ly;
		inc.Frame = static_cast<uint32_t>(Frame);

		_State.IncidentHead = static_cast<uint16_t>((_State.IncidentHead + 1u) % MAX_INCIDENTS);
		if (_State.IncidentCount < MAX_INCIDENTS) {
			++_State.IncidentCount;
		}

		if (UrbanDirector::Is_Active()) {
			UrbanDirector::Record_Incident(
				static_cast<uint8_t>(kind),
				Coord(lx, ly, Ground_Z_At(lx, ly)),
				house_idx,
				safe_attacker,
				severity,
				uinc_flags);
		}
	}

	bool Is_Locally_Visible(Coord const & c)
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

	void Play_Local_Sfx(Coord const & at, bool squish, uint32_t seed)
	{
		if (Debug_Quiet || Options.SoundVolume <= 0.0f || !Is_Locally_Visible(at)) {
			return;
		}
		Resolve_Vocs();
		int const cur_frame = static_cast<int>(Frame);
		if (squish) {
			if (cur_frame - _LastSquishSfxFrame < 4) {
				return;
			}
			VocType voc = _VocSquish[seed & 1u];
			if (voc == VOC_NONE) {
				voc = _VocSquish[0];
			}
			if (voc != VOC_NONE) {
				_LastSquishSfxFrame = cur_frame;
				Sound_Effect(voc, at, WORLD_LIFEFORM);
			}
			return;
		}
		if (cur_frame - _LastDeathSfxFrame < 4) {
			return;
		}
		for (int attempt = 0; attempt < 6; ++attempt) {
			VocType const voc = _VocDeath[(seed + static_cast<uint32_t>(attempt)) % 6u];
			if (voc != VOC_NONE) {
				_LastDeathSfxFrame = cur_frame;
				Sound_Effect(voc, at, WORLD_LIFEFORM);
				return;
			}
		}
	}

	void Rebuild_Static_Map(void)
	{
		_Grid = StaticGrid();
		if (Scen == nullptr) {
			return;
		}
		Rect const & area = Map.MapRect;
		_Grid.X0 = std::max(0, area.X);
		_Grid.Y0 = std::max(0, area.Y);
		_Grid.W = std::max(0, std::min(MAP_CELL_W, area.X + area.Width) - _Grid.X0);
		_Grid.H = std::max(0, std::min(MAP_CELL_H, area.Y + area.Height) - _Grid.Y0);
		if (_Grid.W <= 0 || _Grid.H <= 0) {
			return;
		}
		size_t const total = static_cast<size_t>(_Grid.W) * static_cast<size_t>(_Grid.H);
		_Grid.Cells.assign(total, SCELL_VOID);
		_Grid.KosenkyoKind.assign(total, 0u);
		_Grid.PoiCount = 0u;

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

		for (int y = 0; y < _Grid.H; ++y) {
			for (int x = 0; x < _Grid.W; ++x) {
				Cell const where(_Grid.X0 + x, _Grid.Y0 + y);
				if (!Map.Is_Valid(where)) {
					continue;
				}
				CellClass const & cell = Map[where];
				size_t const idx = static_cast<size_t>(y) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(x);
				uint8_t flags = 0u;

				bool const is_g_rail = is_ground_rail_cell(cell);
				bool is_open_rail_xing = false;
				if (is_g_rail) {
					if (UrbanDirector::Is_Active()
						&& (UrbanDirector::Query_Geofence(where).StaticBits & UrbanGeofence::SGF_RAIL_XING_PORTAL) != 0u) {
						is_open_rail_xing = true;
					} else {
						// Fallback 1..3-track crossing check when UrbanDirector is not yet rasterized.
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
				}

				bool const is_rail = (is_g_rail && !is_open_rail_xing) || cell.Is_Overlay_Rail_Bridge();
				bool const blocked = cell.Land_Type() == LAND_WATER
					|| cell.Land_Type() == LAND_ROCK
					|| cell.Land_Type() == LAND_WALL
					|| cell.Land_Type() == LAND_ICE
					|| is_rail
					|| cell.Is_Tile_Water()
					|| cell.Is_Tile_Cliff()
					|| cell.Is_Tile_Swamp();

				if (Is_Poisoned_Tile(cell) || cell.Is_Tile_Swamp()) {
					flags |= SCELL_CONTAM;
				}
				if (!blocked) {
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
						flags |= SCELL_WALKABLE | SCELL_RAIL_XING;
					} else if (is_pave) {
						flags |= SCELL_WALKABLE | SCELL_SIDEWALK;
					} else if (is_road) {
						flags |= SCELL_WALKABLE | SCELL_ROAD;
						int const fset = IsometricTileTypeClass::Further_Set(cell.ITType);
						if (fset >= 0 && HalfCliff::Is_Crosswalk_Set(fset)) {
							flags |= SCELL_CROSSWALK;
						}
					}
				}
				_Grid.Cells[idx] = flags;
			}
		}

		// Exclude pedestrian sidewalks and spawn cells within Quarantine::CROWD_EXCLUSION_REACH of live Tiberium.
		int const excl_r = Quarantine::CROWD_EXCLUSION_REACH;
		int const scan_y0 = std::max(0, _Grid.Y0 - excl_r);
		int const scan_y1 = std::min(MAP_CELL_H - 1, _Grid.Y0 + _Grid.H - 1 + excl_r);
		int const scan_x0 = std::max(0, _Grid.X0 - excl_r);
		int const scan_x1 = std::min(MAP_CELL_W - 1, _Grid.X0 + _Grid.W - 1 + excl_r);
		for (int cy = scan_y0; cy <= scan_y1; ++cy) {
			for (int cx = scan_x0; cx <= scan_x1; ++cx) {
				Cell const tc(cx, cy);
				if (!Map.In_Radar(tc) || Map[tc].Tiberium_Type_Here() == TIBERIUM_NONE) {
					continue;
				}
				for (int dy = -excl_r; dy <= excl_r; ++dy) {
					int const gy = (cy + dy) - _Grid.Y0;
					if (gy < 0 || gy >= _Grid.H) {
						continue;
					}
					for (int dx = -excl_r; dx <= excl_r; ++dx) {
						int const gx = (cx + dx) - _Grid.X0;
						if (gx < 0 || gx >= _Grid.W) {
							continue;
						}
						size_t const nidx = static_cast<size_t>(gy) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(gx);
						uint8_t & nf = _Grid.Cells[nidx];
						nf = static_cast<uint8_t>((nf & ~(SCELL_WALKABLE | SCELL_SIDEWALK | SCELL_ROAD)) | SCELL_CONTAM);
					}
				}
			}
		}

		// Extend sidewalk walkability 1 cell around paved roads, plazas, and urban hubs on flat clear ground.
		auto const paved = _Grid.Cells;
		for (int y = 0; y < _Grid.H; ++y) {
			for (int x = 0; x < _Grid.W; ++x) {
				size_t const idx = static_cast<size_t>(y) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(x);
				uint8_t const f = _Grid.Cells[idx];
				if ((f & (SCELL_VOID | SCELL_WALKABLE | SCELL_CONTAM)) != 0u) {
					continue;
				}
				Cell const where(_Grid.X0 + x, _Grid.Y0 + y);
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
						if (nx < 0 || ny < 0 || nx >= _Grid.W || ny >= _Grid.H) {
							continue;
						}
						uint8_t const nf = paved[static_cast<size_t>(ny) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(nx)];
						if ((nf & (SCELL_ROAD | SCELL_SIDEWALK)) != 0u) {
							near_urban = true;
							break;
						}
						Cell const nb(_Grid.X0 + nx, _Grid.Y0 + ny);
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
					_Grid.Cells[idx] |= SCELL_WALKABLE | SCELL_SIDEWALK;
				}
			}
		}

		// Mark JPRP10/10B & JPRP11/11B Kosenkyo pedestrian overpasses as walkable +2.5-level Z spans,
		// and populate PoiRegistry from shipped Tokyo street furniture props.
		for (int i = 0; i < Terrains.Count(); ++i) {
			TerrainClass const * t = Terrains[i];
			if (t == nullptr || !t->IsActive || t->IsInLimbo || t->Class == nullptr) {
				continue;
			}
			char const * tname = t->Class->IniName;
			Cell const tc = t->Get_Cell();
			int const lx = tc.X - _Grid.X0;
			int const ly = tc.Y - _Grid.Y0;
			if (lx < 0 || ly < 0 || lx >= _Grid.W || ly >= _Grid.H) {
				continue;
			}
			size_t const idx = static_cast<size_t>(ly) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(lx);

			if (CrowdMath::Starts_With_NoCase(tname, "JPRP10")) {
				if ((_Grid.Cells[idx] & SCELL_CONTAM) == 0u) {
					_Grid.Cells[idx] = static_cast<uint8_t>((_Grid.Cells[idx] & ~SCELL_VOID) | SCELL_WALKABLE | SCELL_SIDEWALK | SCELL_KOSENKYO);
					_Grid.KosenkyoKind[idx] = 2u;
				}
				continue;
			}
			if (CrowdMath::Starts_With_NoCase(tname, "JPRP11")) {
				if ((_Grid.Cells[idx] & SCELL_CONTAM) == 0u) {
					_Grid.Cells[idx] = static_cast<uint8_t>((_Grid.Cells[idx] & ~SCELL_VOID) | SCELL_WALKABLE | SCELL_SIDEWALK | SCELL_KOSENKYO);
					_Grid.KosenkyoKind[idx] = 1u;
				}
				continue;
			}

			if (_Grid.PoiCount < static_cast<uint16_t>(CrowdSchedule::MAX_POIS)) {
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
						int const nlx = nx - _Grid.X0;
						int const nly = ny - _Grid.Y0;
						if (nlx < 0 || nly < 0 || nlx >= _Grid.W || nly >= _Grid.H) continue;
						uint8_t const nf = _Grid.Cells[static_cast<size_t>(nly) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(nlx)];
						if ((nf & SCELL_WALKABLE) != 0u && (nf & (SCELL_CONTAM | SCELL_ROAD)) == 0u) {
							stand_cx = nx;
							stand_cy = ny;
							break;
						}
					}
					if (stand_cx >= 0) {
						CrowdSchedule::PoiEntry & poi = _Grid.Pois[_Grid.PoiCount++];
						poi.X = stand_cx * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
						poi.Y = stand_cy * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
						Normalize_Dir256((tc.X - stand_cx) * 256, (tc.Y - stand_cy) * 256, poi.FaceX, poi.FaceY);
						poi.Kind = static_cast<uint8_t>(pk);
						poi.Flags = static_cast<uint8_t>(CrowdSchedule::POIF_ACTIVE
							| (rain_shelter ? CrowdSchedule::POIF_RAIN_SHELTER : 0u)
							| (pk == CrowdSchedule::POI_PLATFORM_BOARD ? CrowdSchedule::POIF_STATION_PROP : 0u));
						poi.WardID = UrbanDirector::Is_Active() ? UrbanDirector::Query_Geofence(Cell(stand_cx, stand_cy)).WardID : 0u;
						poi.Occupants = 0u;
					}
				}
			}
		}

		_Grid.Built = true;
	}

	bool Is_Tokyo(void)
	{
		return Scen != nullptr && (IonStormClass::Sim_Env() == Atmosphere::ENV_TOKYO || Scen->Theater == THEATER_TOKYO);
	}

	CrowdMath::ModeOverride Effective_Crowd_Mode(CrowdMath::ModeOverride fallback_mode)
	{
		UrbanDirectorMath::ScenarioOverrides const & ovr = UrbanDirector::Scenario_Overrides();
		if (ovr.CrowdModeOverride >= 0 && ovr.CrowdModeOverride <= 3) {
			return static_cast<CrowdMath::ModeOverride>(ovr.CrowdModeOverride);
		}
		return fallback_mode;
	}

	bool Is_Eligible_Match(CrowdMath::ModeOverride mode)
	{
		mode = Effective_Crowd_Mode(mode);
		UrbanDirectorMath::ScenarioOverrides const & ovr = UrbanDirector::Scenario_Overrides();
		if (ovr.Enabled == UrbanDirectorMath::EnabledOverride::No) {
			return false;
		}
		if (mode == CrowdMath::MODE_NONE || Debug_Map || Scen == nullptr) {
			return false;
		}
		if (!RuleGate::Interactive_Crowds() || Session.IsWDT) {
			return false;
		}
		if (ovr.Enabled == UrbanDirectorMath::EnabledOverride::Yes) {
			return true;
		}
		bool const is_tokyo = Is_Tokyo();
		// Campaign scenarios may explicitly opt in via Crowds=Sparse|Rich; skirmish/MP urban crowds are strictly Tokyo-only.
		if (Session.Type == GAME_NORMAL) {
			return (mode == CrowdMath::MODE_RICH || mode == CrowdMath::MODE_SPARSE) && is_tokyo;
		}
		return is_tokyo && Session.Options.UrbanCivilians;
	}

	bool Is_Crew_State(uint8_t state)
	{
		return state == SIM_CREW_DEPLOY || state == SIM_CREW_WORK || state == SIM_CREW_REBOARD;
	}

	bool Find_Passable_Near_Sim(int32_t lx, int32_t ly, int max_radius_cells, int32_t & out_x, int32_t & out_y)
	{
		int const cx0 = lx / LEPTONS_PER_CELL;
		int const cy0 = ly / LEPTONS_PER_CELL;
		if (Is_Cell_Passable_Sim(cx0, cy0)) {
			out_x = lx;
			out_y = ly;
			return true;
		}
		for (int r = 1; r <= max_radius_cells; ++r) {
			for (int dy = -r; dy <= r; ++dy) {
				for (int dx = -r; dx <= r; ++dx) {
					if (std::abs(dx) != r && std::abs(dy) != r) {
						continue;
					}
					if (Is_Cell_Passable_Sim(cx0 + dx, cy0 + dy)) {
						out_x = (cx0 + dx) * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
						out_y = (cy0 + dy) * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
						return true;
					}
				}
			}
		}
		return false;
	}

	void Rebuild_Shelter_Spatial_Index(void)
	{
		_ShelterGrid.Clear();
		_ShelterByIDCount = 0u;
		uint16_t const count = std::min<uint16_t>(_State.ShelterCount, static_cast<uint16_t>(MAX_SIM_SHELTERS));
		for (uint16_t i = 0u; i < count; ++i) {
			SimShelter const & s = _State.Shelters[i];
			if (s.BuildingID < 0) {
				continue;
			}
			int const bx = (s.DoorX / LEPTONS_PER_CELL) >> 4;
			int const by = (s.DoorY / LEPTONS_PER_CELL) >> 4;
			_ShelterGrid.Insert(static_cast<int>(i), bx, by);
			_ShelterByID[_ShelterByIDCount++] = { s.BuildingID, i };
		}
		std::sort(_ShelterByID.begin(), _ShelterByID.begin() + _ShelterByIDCount,
			[](ShelterIdEntry const & a, ShelterIdEntry const & b) {
				return (a.BuildingID != b.BuildingID) ? (a.BuildingID < b.BuildingID) : (a.Index < b.Index);
			});
		_ShelterIndexBuilt = true;
		_TickShelterInboundTick = ~0u;
	}

	int Lookup_Shelter_Index_By_ID(int32_t building_id)
	{
		if (building_id < 0 || _ShelterByIDCount == 0u) {
			return -1;
		}
		auto const begin = _ShelterByID.begin();
		auto const end = begin + _ShelterByIDCount;
		auto const it = std::lower_bound(begin, end, building_id,
			[](ShelterIdEntry const & e, int32_t id) { return e.BuildingID < id; });
		if (it != end && it->BuildingID == building_id) {
			return static_cast<int>(it->Index);
		}
		return -1;
	}

	void Ensure_Tick_Shelter_Inbound(void)
	{
		if (!_ShelterIndexBuilt) {
			Rebuild_Shelter_Spatial_Index();
		}
		if (_TickShelterInboundTick == _State.TickCount) {
			return;
		}
		_TickShelterInboundTick = _State.TickCount;
		_TickShelterInbound.fill(0u);
		for (SimActor const & other : _State.Actors) {
			if (other.ShelterBuildingID < 0
				|| (other.State != SIM_FLEE && other.State != SIM_STARTLED && other.State != SIM_SHELTERING)) {
				continue;
			}
			int const sidx = Lookup_Shelter_Index_By_ID(other.ShelterBuildingID);
			if (sidx >= 0 && _TickShelterInbound[static_cast<size_t>(sidx)] < 255u) {
				++_TickShelterInbound[static_cast<size_t>(sidx)];
			}
		}
	}

	void Populate_Initial_Shelters(void)
	{
		_State.ShelterCount = 0u;

		// Ward-stratified shelter selection up to MAX_SIM_SHELTERS (384) so Giant Tokyo maps
		// never truncate distant wards. Init-time only (never per tick).
		struct ShelterCand {
			SimShelter Data{};
			uint8_t Bucket = 0u;
		};
		std::vector<ShelterCand> cands;
		cands.reserve(static_cast<size_t>(std::min(Buildings.Count(), 1024)));

		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass const * b = Buildings[i];
			if (!Building_Is_Valid_Shelter_Sim(b)) {
				continue;
			}
			int32_t door_x = 0;
			int32_t door_y = 0;
			int32_t thresh_x = 0;
			int32_t thresh_y = 0;
			if (!Find_Building_Door_Sim(b, door_x, door_y, thresh_x, thresh_y)) {
				continue;
			}
			bool comm = false;
			bool subway = false;
			uint16_t const hub = CrowdMath::Building_Hub_Score(b->Class->IniName, b->Class->CanBeOccupied, b->Class->IsTechBuilding, comm, subway);
			ShelterCand c;
			c.Data.BuildingID = b->Fetch_ID();
			c.Data.DoorX = door_x;
			c.Data.DoorY = door_y;
			c.Data.DoorOutX = thresh_x;
			c.Data.DoorOutY = thresh_y;
			c.Data.HubWeight = hub;
			c.Data.Sheltered = 0u;
			c.Data.Flags = SFLAG_VALID | (subway ? SFLAG_SUBWAY : 0u) | (comm ? SFLAG_COMMERCIAL : 0u);
			c.Data.Zone = static_cast<uint8_t>(CrowdMath::Classify_Building_Zone(b->Class->IniName, b->Class->IsHospital));
			int const dcx = door_x / LEPTONS_PER_CELL;
			int const dcy = door_y / LEPTONS_PER_CELL;
			c.Data.WardID = UrbanDirector::Is_Active() ? UrbanDirector::Query_Geofence(Cell(dcx, dcy)).WardID : 0u;
			// Spatial 4x4 ward quadrant stratification bucket (0..15) guarantees whole-map balance.
			int const qx = (_Grid.W > 0) ? std::clamp(((dcx - _Grid.X0) * 4) / _Grid.W, 0, 3) : 0;
			int const qy = (_Grid.H > 0) ? std::clamp(((dcy - _Grid.Y0) * 4) / _Grid.H, 0, 3) : 0;
			c.Bucket = static_cast<uint8_t>(qy * 4 + qx);
			cands.push_back(c);
		}

		// Deterministic ordering inside each spatial bucket: higher hub weight first, then lower BuildingID.
		std::array<std::vector<int>, 16> buckets;
		for (int i = 0; i < static_cast<int>(cands.size()); ++i) {
			buckets[cands[static_cast<size_t>(i)].Bucket & 15u].push_back(i);
		}
		for (int b = 0; b < 16; ++b) {
			std::sort(buckets[b].begin(), buckets[b].end(), [&](int a, int bi) {
				SimShelter const & sa = cands[static_cast<size_t>(a)].Data;
				SimShelter const & sb = cands[static_cast<size_t>(bi)].Data;
				if (sa.HubWeight != sb.HubWeight) return sa.HubWeight > sb.HubWeight;
				return sa.BuildingID < sb.BuildingID;
			});
		}

		// Round-robin fill across all 16 spatial ward buckets up to MAX_SIM_SHELTERS (384).
		std::array<size_t, 16> cursors{};
		bool progressed = true;
		while (_State.ShelterCount < MAX_SIM_SHELTERS && progressed) {
			progressed = false;
			for (int b = 0; b < 16 && _State.ShelterCount < MAX_SIM_SHELTERS; ++b) {
				if (cursors[b] < buckets[b].size()) {
					int const ci = buckets[b][cursors[b]++];
					_State.Shelters[_State.ShelterCount++] = cands[static_cast<size_t>(ci)].Data;
					progressed = true;
				}
			}
		}
		Rebuild_Shelter_Spatial_Index();
	}

	CrowdMath::UrbanZone Nearest_Urban_Zone_Sim(int32_t lx, int32_t ly)
	{
		int32_t best_dist = 10 * LEPTONS_PER_CELL + 1;
		uint8_t best_zone = CrowdMath::UZONE_GENERAL;
		for (uint16_t i = 0u; i < _State.ShelterCount; ++i) {
			SimShelter const & s = _State.Shelters[i];
			if (s.BuildingID < 0) {
				continue;
			}
			int32_t const d = std::abs(s.DoorX - lx) + std::abs(s.DoorY - ly);
			// Municipal/service facilities have slightly tighter local pull so their immediate blocks feature their staff.
			int32_t const adj_d = (s.Zone >= CrowdMath::UZONE_POSTAL) ? ((d * 2) / 3) : d;
			if (adj_d < best_dist) {
				best_dist = adj_d;
				best_zone = s.Zone;
			}
		}
		return static_cast<CrowdMath::UrbanZone>(best_zone);
	}

	int Allocate_Actor_Slot(bool allow_replace_corpse, bool allow_replace_calm = false)
	{
		for (int i = 0; i < MAX_SIM_ACTORS; ++i) {
			if (_State.Actors[i].State == SIM_INACTIVE) {
				return i;
			}
		}
		if (allow_replace_corpse) {
			int best = -1;
			uint16_t oldest = 0u;
			for (int i = 0; i < MAX_SIM_ACTORS; ++i) {
				if (_State.Actors[i].State == SIM_CORPSE && _State.Actors[i].AgeTicks >= oldest) {
					oldest = _State.Actors[i].AgeTicks;
					best = i;
				}
			}
			if (best >= 0) {
				return best;
			}
		}
		if (allow_replace_calm) {
			int best = -1;
			uint16_t oldest = 0u;
			for (int i = 0; i < MAX_SIM_ACTORS; ++i) {
				SimActor const & a = _State.Actors[i];
				if (a.Role == SROLE_CIVILIAN && (a.State == SIM_CALM || a.State == SIM_CROSSWALK_WAIT) && a.AgeTicks >= oldest) {
					oldest = a.AgeTicks;
					best = i;
				}
			}
			return best;
		}
		return -1;
	}

	bool Try_Plan_Actor_Waypoints(SimActor & a, int goal_cx, int goal_cy, bool fleeing, uint8_t agent_mask)
	{
		a.Waypoints.Clear();
		if (_ReplansThisTick >= CrowdSteer::MAX_REPLANS_PER_TICK) {
			return false;
		}
		int const start_cx = a.X / LEPTONS_PER_CELL;
		int const start_cy = a.Y / LEPTONS_PER_CELL;
		if (start_cx == goal_cx && start_cy == goal_cy) {
			return false;
		}
		// O(1) UrbanDirector::Walk_Island pre-check prevents wasted A* pops across severed islands.
		if (UrbanDirector::Is_Active()) {
			uint16_t const is_start = UrbanDirector::Walk_Island(Cell(start_cx, start_cy));
			uint16_t const is_goal = UrbanDirector::Walk_Island(Cell(goal_cx, goal_cy));
			if (is_start != 0u && is_goal != 0u && is_start != is_goal) {
				return false;
			}
		}

		++_ReplansThisTick;
		int const threat_cx = a.ThreatX / LEPTONS_PER_CELL;
		int const threat_cy = a.ThreatY / LEPTONS_PER_CELL;
		bool const has_threat = fleeing && (a.ThreatX > 0 || a.ThreatY > 0);

		auto passable_fn = [agent_mask](int fcx, int fcy, int tcx, int tcy) -> bool {
			if (!Is_Cell_Passable_Sim(tcx, tcy)) {
				return false;
			}
			int32_t const fz = Base_Terrain_Z_At(fcx * LEPTONS_PER_CELL + 128, fcy * LEPTONS_PER_CELL + 128);
			int32_t const tz = Base_Terrain_Z_At(tcx * LEPTONS_PER_CELL + 128, tcy * LEPTONS_PER_CELL + 128);
			if (CrowdSteer::Has_Cliff_Delta(fz, tz, LEVEL_LEPTON_H)) {
				return false;
			}
			if (fcx != tcx && fcy != tcy) {
				if (!Is_Cell_Passable_Sim(tcx, fcy) || !Is_Cell_Passable_Sim(fcx, tcy)) {
					return false;
				}
			}
			if (UrbanDirector::Is_Active()) {
				if (UrbanDirector::Evaluate_Move(Cell(fcx, fcy), Cell(tcx, tcy), agent_mask) == UrbanGeofence::MovePermit::Deny) {
					return false;
				}
			}
			return true;
		};

		auto cost_fn = [agent_mask, has_threat, threat_cx, threat_cy](int fcx, int fcy, int tcx, int tcy) -> int32_t {
			uint8_t const tf = Grid_Flags_At(tcx, tcy);
			int32_t base = 10;
			if ((tf & SCELL_KOSENKYO) != 0u) {
				base = 14;
			} else if ((tf & SCELL_CROSSWALK) != 0u) {
				base = 16;
			} else if ((tf & SCELL_RAIL_XING) != 0u) {
				base = UrbanDirector::Has_Crossing_Warning_At(Cell(tcx, tcy)) ? 120 : 24;
			} else if ((tf & SCELL_ROAD) != 0u) {
				base = 32;
			}
			if (UrbanDirector::Is_Active()) {
				int const geo_cost = UrbanDirector::Ped_Node_Cost(Cell(fcx, fcy), Cell(tcx, tcy), agent_mask);
				if (geo_cost >= UrbanGeofence::COST_IMPASSABLE) {
					return 0x1FFFFFFF;
				}
				base += geo_cost;
			}
			// Leeward wall cover-hugging (-35% walk-graph edge cost) while fleeing combat threats.
			if (has_threat && (tf & SCELL_SIDEWALK) != 0u
				&& CrowdSteer::Is_Leeward_Cover_Cell(tcx, tcy, threat_cx, threat_cy, Cell_Has_Building_Sim)) {
				base = std::max<int32_t>(4, (base * CrowdSteer::LEEWARD_COVER_COST_PCT) / 100);
			}
			return base;
		};

		return CrowdSteer::Plan_Walk_Waypoints(_WalkScratch, start_cx, start_cy, goal_cx, goal_cy,
			passable_fn, cost_fn, a.Waypoints, CrowdSteer::MAX_ASTAR_POPS);
	}

	bool Pick_Best_Shelter_Sim(
		int32_t px, int32_t py, int32_t tx, int32_t ty,
		int32_t & out_x, int32_t & out_y, int32_t & out_bid,
		bool has_lof = false, int32_t lof_src_x = 0, int32_t lof_src_y = 0)
	{
		// Spatial 16-cell coarse hash + per-tick cached inbound counts (replaces O(N * 384) blast spike).
		Ensure_Tick_Shelter_Inbound();

		int const pcx = px / LEPTONS_PER_CELL;
		int const pcy = py / LEPTONS_PER_CELL;
		uint16_t const actor_island = UrbanDirector::Is_Active()
			? UrbanDirector::Walk_Island(Cell(pcx, pcy))
			: 0u;

		int const cbx = pcx >> 4;
		int const cby = pcy >> 4;
		int32_t best_score = -99999;
		int best_idx = -1;
		for (int oy = -1; oy <= 1; ++oy) {
			for (int ox = -1; ox <= 1; ++ox) {
				int const nbx = cbx + ox;
				int const nby = cby + oy;
				int const bucket = CrowdSteer::SpatialHash<MAX_SIM_SHELTERS, 128>::Hash_Cell(nbx, nby);
				for (int16_t si = _ShelterGrid.Head[bucket]; si >= 0; si = _ShelterGrid.Next[si]) {
					if (_ShelterGrid.CellX[si] != nbx || _ShelterGrid.CellY[si] != nby) {
						continue;
					}
					int const idx = static_cast<int>(si);
					SimShelter const & s = _State.Shelters[static_cast<size_t>(idx)];
					if ((s.Flags & SFLAG_VALID) == 0u || s.BuildingID < 0) {
						continue;
					}
					Cell const scell(s.DoorX / LEPTONS_PER_CELL, s.DoorY / LEPTONS_PER_CELL);
					uint16_t sector_heat = 0u;
					if (UrbanDirector::Is_Active()) {
						UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(scell);
						if ((gq.LayerBits & (UrbanGeofence::GF_BASE_CORE | UrbanGeofence::GF_HARD_CIV_EXCLUDE | UrbanGeofence::GF_MAP_EXCLUDE)) != 0u) {
							continue;
						}
						uint16_t const sisland = UrbanDirector::Walk_Island(scell);
						if (actor_island != 0u && sisland != 0u && actor_island != sisland) {
							continue;
						}
						sector_heat = UrbanDirector::Sector_At(scell).CombatHeat;
					}
					int32_t const sc = CrowdSteer::Score_Shelter_Balanced(
						px, py, tx, ty, s.DoorX, s.DoorY, s.HubWeight, (s.Flags & SFLAG_SUBWAY) != 0u,
						_TickShelterInbound[static_cast<size_t>(idx)], sector_heat, has_lof, lof_src_x, lof_src_y);
					if (sc > best_score || (sc == best_score && (best_idx < 0 || idx < best_idx))) {
						best_score = sc;
						best_idx = idx;
					}
				}
			}
		}
		if (best_idx < 0 || best_score < -10000) {
			return false;
		}
		if (_TickShelterInbound[static_cast<size_t>(best_idx)] < 255u) {
			++_TickShelterInbound[static_cast<size_t>(best_idx)];
		}
		out_x = _State.Shelters[static_cast<size_t>(best_idx)].DoorX;
		out_y = _State.Shelters[static_cast<size_t>(best_idx)].DoorY;
		out_bid = _State.Shelters[static_cast<size_t>(best_idx)].BuildingID;
		return true;
	}

	void Pause_Near_Door(SimActor & a)
	{
		a.State = SIM_CALM;
		a.StateTicks = static_cast<uint16_t>(Lcg_Range(_State.RngState, 25, 75));
		a.StateDuration = a.StateTicks;
		a.ShelterBuildingID = -1;
		a.Waypoints.Clear();
		a.Flags &= static_cast<uint8_t>(~(AFLAG_POI_DWELL | AFLAG_SHISA_KANKO));
		a.PoiKind = CrowdSchedule::POI_NONE;
	}

	bool Pick_Poi_Goal_Sim(SimActor & a, int rain_1024)
	{
		if (_Grid.PoiCount == 0u || a.AgeTicks >= a.LifeTicks) {
			return false;
		}
		int const cur_cx = a.X / LEPTONS_PER_CELL;
		int const cur_cy = a.Y / LEPTONS_PER_CELL;
		uint16_t const cur_island = UrbanDirector::Is_Active() ? UrbanDirector::Walk_Island(Cell(cur_cx, cur_cy)) : 0u;
		uint8_t const cur_ward = UrbanDirector::Is_Active() ? UrbanDirector::Query_Geofence(Cell(cur_cx, cur_cy)).WardID : 0u;

		int best_idx = -1;
		int32_t best_score = -100000;
		uint32_t const start = Lcg_Next(_State.RngState) % _Grid.PoiCount;
		int const probes = std::min<int>(static_cast<int>(_Grid.PoiCount), 16);
		for (int p = 0; p < probes; ++p) {
			int const idx = static_cast<int>((start + static_cast<uint32_t>(p)) % _Grid.PoiCount);
			CrowdSchedule::PoiEntry const & poi = _Grid.Pois[idx];
			if ((poi.Flags & CrowdSchedule::POIF_ACTIVE) == 0u) continue;
			int32_t const d = Dist2D_Leptons(poi.X - a.X, poi.Y - a.Y);
			if (d < 160 || d > 11 * LEPTONS_PER_CELL) continue;
			Cell const pcell(poi.X / LEPTONS_PER_CELL, poi.Y / LEPTONS_PER_CELL);
			if (!Is_Cell_Passable_Sim(pcell.X, pcell.Y)) continue;
			if (UrbanDirector::Is_Active()) {
				UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(pcell);
				if ((gq.LayerBits & (UrbanGeofence::GF_BASE_CORE | UrbanGeofence::GF_BASE_BUFFER | UrbanGeofence::GF_HARD_CIV_EXCLUDE | UrbanGeofence::GF_MAP_EXCLUDE)) != 0u) {
					continue;
				}
				uint16_t const pi = UrbanDirector::Walk_Island(pcell);
				if (cur_island != 0u && pi != 0u && cur_island != pi) continue;
				if (UrbanDirector::Sector_At(pcell).CombatHeat >= 120u) continue;
			}
			// Check local POI crowding (allow up to 4 huddling under sheltered awnings during heavy rain).
			bool const is_rain_shelter = (poi.Flags & CrowdSchedule::POIF_RAIN_SHELTER) != 0u;
			int const max_occ = (rain_1024 >= 450 && is_rain_shelter) ? 4 : 2;
			int occ = 0;
			for (SimActor const & o : _State.Actors) {
				if (o.State != SIM_INACTIVE && std::abs(o.X - poi.X) < 192 && std::abs(o.Y - poi.Y) < 192) {
					++occ;
				}
			}
			if (occ >= max_occ) continue;

			bool const has_umbrella = (a.Flags & AFLAG_UMBRELLA) != 0u;
			int32_t score = 1000 - d / 4 + CrowdSchedule::Rain_Poi_Weight_Bonus(is_rain_shelter, rain_1024, has_umbrella);
			if (poi.WardID == cur_ward) score += 120;
			// Persona-to-POI affinity.
			if (a.ArchetypeIdx == CrowdMath::TPERS_STATION_STAFF && poi.Kind == CrowdSchedule::POI_PLATFORM_BOARD) score += 400;
			else if (a.ArchetypeIdx == CrowdMath::TPERS_POSTAL && poi.Kind == CrowdSchedule::POI_POSTBOX) score += 350;
			else if ((a.ArchetypeIdx == CrowdMath::TPERS_SHOP_CLERK || a.ArchetypeIdx == CrowdMath::TPERS_CHEF) && poi.Kind == CrowdSchedule::POI_SHOPFRONT) score += 320;
			else if ((a.ArchetypeIdx == CrowdMath::TPERS_MAINTENANCE || a.ArchetypeIdx == CrowdMath::TPERS_CONSTRUCTION) && poi.Kind == CrowdSchedule::POI_UTILITY_WORK) score += 320;
			if (score > best_score) {
				best_score = score;
				best_idx = idx;
			}
		}
		if (best_idx < 0) {
			return false;
		}
		CrowdSchedule::PoiEntry const & chosen = _Grid.Pois[best_idx];
		a.GoalX = chosen.X;
		a.GoalY = chosen.Y;
		a.ShelterBuildingID = -1;
		a.PoiKind = chosen.Kind;
		a.Flags |= AFLAG_POI_DWELL;
		Try_Plan_Actor_Waypoints(a, chosen.X / LEPTONS_PER_CELL, chosen.Y / LEPTONS_PER_CELL, false, UrbanGeofence::AGENT_PED_CALM);
		return true;
	}

	void Pick_Calm_Goal_Sim(SimActor & a, int rain_1024 = 0)
	{
		a.Flags &= static_cast<uint8_t>(~(AFLAG_POI_DWELL | AFLAG_SHISA_KANKO | AFLAG_CURIOUS));
		a.PoiKind = CrowdSchedule::POI_NONE;
		a.GlanceCellX = -1;
		a.GlanceCellY = -1;
		bool const overdue = (a.AgeTicks >= a.LifeTicks);
		bool const stranded = (static_cast<uint32_t>(a.AgeTicks) >= static_cast<uint32_t>(a.LifeTicks) * 2u);

		// Stroll to a shipped Tokyo POI micro-state; in heavy rain, non-umbrella pedestrians strongly seek rain awnings!
		if (!overdue && _State.IsUrbanTheater && _Grid.PoiCount > 0u) {
			bool const no_umb_heavy_rain = (rain_1024 >= 450) && ((a.Flags & AFLAG_UMBRELLA) == 0u);
			int const poi_chance = no_umb_heavy_rain ? 80 : ((rain_1024 >= 120) ? 50 : 35);
			if (Lcg_Range(_State.RngState, 0, 99) < poi_chance && Pick_Poi_Goal_Sim(a, rain_1024)) {
				return;
			}
		}

		int const max_range = overdue ? (24 * LEPTONS_PER_CELL) : (12 * LEPTONS_PER_CELL);
		int const cur_cx = a.X / LEPTONS_PER_CELL;
		int const cur_cy = a.Y / LEPTONS_PER_CELL;
		uint16_t const cur_island = UrbanDirector::Is_Active() ? UrbanDirector::Walk_Island(Cell(cur_cx, cur_cy)) : 0u;
		uint8_t const cur_ward = UrbanDirector::Is_Active() ? UrbanDirector::Query_Geofence(Cell(cur_cx, cur_cy)).WardID : 0u;

		int best = -1;
		int best_idx = -1;
		for (uint16_t i = 0; i < _State.ShelterCount; ++i) {
			SimShelter const & s = _State.Shelters[i];
			if (!(s.Flags & SFLAG_VALID)) {
				continue;
			}
			int const dx = s.DoorX - a.X;
			int const dy = s.DoorY - a.Y;
			int const d = Dist2D_Leptons(dx, dy);
			if (d > max_range) {
				continue;
			}
			Cell const scell(s.DoorX / LEPTONS_PER_CELL, s.DoorY / LEPTONS_PER_CELL);
			if (UrbanDirector::Is_Active()) {
				UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(scell);
				if ((gq.LayerBits & (UrbanGeofence::GF_BASE_CORE | UrbanGeofence::GF_BASE_BUFFER | UrbanGeofence::GF_HARD_CIV_EXCLUDE | UrbanGeofence::GF_MAP_EXCLUDE)) != 0u) {
					continue;
				}
				uint16_t const sisland = UrbanDirector::Walk_Island(scell);
				if (cur_island != 0u && sisland != 0u && cur_island != sisland) {
					continue;
				}
				if (!overdue && UrbanDirector::Sector_At(scell).CombatHeat >= 120u) {
					continue;
				}
			}
			// Check straight ray OR trust Walk_Island connectivity for UrbanWalkGraph cornering.
			bool reachable = (cur_island != 0u && UrbanDirector::Is_Active());
			if (!reachable) {
				int const steps = 1 + d / 80;
				reachable = true;
				for (int j = 1; j <= steps; ++j) {
					if (!Is_Cell_Passable_Sim((a.X + j * dx / steps) / LEPTONS_PER_CELL, (a.Y + j * dy / steps) / LEPTONS_PER_CELL)) {
						reachable = false;
						break;
					}
				}
			}
			if (!reachable) {
				continue;
			}
			int score = overdue ? ((max_range + LEPTONS_PER_CELL) - d)
				: (d < 160 ? 0 : Lcg_Range(_State.RngState, 1, 100) + (s.WardID == cur_ward ? 30 : 0));
			if (score > best) {
				best = score;
				best_idx = static_cast<int>(i);
			}
		}
		if (best_idx >= 0 && best > 0) {
			SimShelter const & s = _State.Shelters[best_idx];
			Apply_Door_Goal_Spread_Sim(a.X, a.Y, s.DoorX, s.DoorY, a.SeedU, a.GoalX, a.GoalY);
			a.ShelterBuildingID = s.BuildingID;
			Try_Plan_Actor_Waypoints(a, a.GoalX / LEPTONS_PER_CELL, a.GoalY / LEPTONS_PER_CELL, false, UrbanGeofence::AGENT_PED_CALM);
			return;
		}
		if (best <= 0) {
			if (stranded) {
				int32_t sx = 0;
				int32_t sy = 0;
				int32_t sid = -1;
				if (static_cast<uint32_t>(a.AgeTicks) < static_cast<uint32_t>(a.LifeTicks) * 3u
					&& Pick_Best_Shelter_Sim(a.X, a.Y, a.X, a.Y, sx, sy, sid)) {
					a.GoalX = sx;
					a.GoalY = sy;
					a.ShelterBuildingID = sid;
					Try_Plan_Actor_Waypoints(a, sx / LEPTONS_PER_CELL, sy / LEPTONS_PER_CELL, false, UrbanGeofence::AGENT_PED_CALM);
					return;
				}
				a.ShelterBuildingID = -1;
				a.State = SIM_SHELTERING;
				a.StateTicks = 0u;
				a.StateDuration = 6u;
				return;
			}
			for (int i = 0; i < 8; ++i) {
				int const x = a.X / LEPTONS_PER_CELL + Lcg_Range(_State.RngState, -1, 1);
				int const y = a.Y / LEPTONS_PER_CELL + Lcg_Range(_State.RngState, -1, 1);
				if (Is_Cell_Passable_Sim(x, y) && (Grid_Flags_At(x, y) & SCELL_SIDEWALK)) {
					a.GoalX = x * LEPTONS_PER_CELL + 128;
					a.GoalY = y * LEPTONS_PER_CELL + 128;
					a.ShelterBuildingID = -1;
					a.Waypoints.Clear();
					return;
				}
			}
			Pause_Near_Door(a);
		}
	}


	bool Should_Carry_Umbrella_Sim(int rain_1024, int snow_1024, bool ion_danger, uint32_t seed_u)
	{
		return CrowdSchedule::Should_Open_Umbrella_Staggered(
			rain_1024, snow_1024, LastTheater == THEATER_SNOW, ion_danger, seed_u);
	}

	void Send_Actor_To_Flee(SimActor & a, int32_t tx, int32_t ty, bool ion_urgent, bool has_lof = false, int32_t lof_src_x = 0, int32_t lof_src_y = 0, bool immediate_sprint = true)
	{
		if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE
			|| a.State == SIM_SHELTERING || a.State == SIM_BURNING || a.State == SIM_WOUNDED
			|| (a.State == SIM_FLEE && !ion_urgent)) {
			return;
		}
		a.Flags &= static_cast<uint8_t>(~(AFLAG_UMBRELLA | AFLAG_CURIOUS | AFLAG_EGRESSING_BASE | AFLAG_POI_DWELL | AFLAG_SHISA_KANKO));
		a.PoiKind = CrowdSchedule::POI_NONE;
		a.ThreatX = tx;
		a.ThreatY = ty;
		a.GlanceCellX = static_cast<int16_t>(tx / LEPTONS_PER_CELL);
		a.GlanceCellY = static_cast<int16_t>(ty / LEPTONS_PER_CELL);
		a.ShelterBuildingID = -1;

		int32_t sx = 0;
		int32_t sy = 0;
		int32_t sid = -1;
		if (Pick_Best_Shelter_Sim(a.X, a.Y, tx, ty, sx, sy, sid, has_lof, lof_src_x, lof_src_y)) {
			Apply_Door_Goal_Spread_Sim(a.X, a.Y, sx, sy, a.SeedU, a.GoalX, a.GoalY);
			a.ShelterBuildingID = sid;
		} else {
			// Orthogonal LOF alley-dive (70% perpendicular to firing line + 30% away from source).
			int16_t fx = 256;
			int16_t fy = 0;
			int32_t const src_x = has_lof ? lof_src_x : tx;
			int32_t const src_y = has_lof ? lof_src_y : ty;
			CrowdSteer::Compute_LOF_Alley_Dive_Dir(a.X, a.Y, src_x, src_y, tx, ty, a.SeedU, fx, fy);
			int32_t const flee_dist = 7 * LEPTONS_PER_CELL;
			a.GoalX = std::clamp(a.X + (static_cast<int32_t>(fx) * flee_dist) / 256, 256, (MAP_CELL_W - 2) * LEPTONS_PER_CELL);
			a.GoalY = std::clamp(a.Y + (static_cast<int32_t>(fy) * flee_dist) / 256, 256, (MAP_CELL_H - 2) * LEPTONS_PER_CELL);
		}
		Try_Plan_Actor_Waypoints(a, a.GoalX / LEPTONS_PER_CELL, a.GoalY / LEPTONS_PER_CELL, true, UrbanGeofence::AGENT_PED_FLEE);
		if (!immediate_sprint && !ion_urgent && a.State != SIM_STARTLED) {
			a.State = SIM_STARTLED;
			a.StateTicks = 0u;
			a.StateDuration = 5u;	// ~0.35 s startled upper-chest recoil before sprint.
			return;
		}
		a.State = SIM_FLEE;
		a.StateTicks = 0u;
		a.StateDuration = static_cast<uint16_t>(ion_urgent ? Lcg_Range(_State.RngState, 36, 65) : Lcg_Range(_State.RngState, 60, 100));
	}

	bool Spawn_Actor_At(
		int32_t lx, int32_t ly,
		bool fleeing, int32_t threat_x, int32_t threat_y,
		int rain_1024, int snow_1024, bool ion_danger,
		int explicit_persona = -1,
		CrowdMath::UrbanZone zone_hint = CrowdMath::UZONE_GENERAL,
		bool has_zone_hint = false,
		int32_t curb_x = -1, int32_t curb_y = -1)
	{
		int const slot = Allocate_Actor_Slot(fleeing);
		if (slot < 0) {
			return false;
		}
		SimActor & a = _State.Actors[slot];
		a = SimActor();
		a.SeedU = Lcg_Next(_State.RngState);
		if (a.SeedU == 0u) {
			a.SeedU = 1u;
		}
		bool allow_umb = true;
		if (_State.IsUrbanTheater) {
			CrowdMath::TokyoPersona persona = CrowdMath::TPERS_RESIDENT;
			if (explicit_persona >= 0 && explicit_persona < CrowdMath::TPERS_COUNT) {
				persona = static_cast<CrowdMath::TokyoPersona>(explicit_persona);
			} else {
				CrowdMath::UrbanZone const zone = has_zone_hint ? zone_hint : Nearest_Urban_Zone_Sim(lx, ly);
				persona = CrowdMath::Pick_Tokyo_Persona_Diurnal(zone, IonStormClass::Sim_Hour_Minutes(), a.SeedU);
			}
			a.ArchetypeIdx = static_cast<uint8_t>(persona);
			a.ColorSlot = CrowdMath::Tokyo_Muted_Color_Slot(a.SeedU);
			allow_umb = CrowdMath::Persona_Uses_Umbrella(persona);
			if (persona == CrowdMath::TPERS_POLICE) {
				a.Role = SROLE_POLICE;
			}
		} else {
			a.ArchetypeIdx = static_cast<uint8_t>(a.SeedU % 6u);
			a.ColorSlot = static_cast<uint8_t>((a.SeedU >> 8) % static_cast<uint32_t>(CivilianPaint::COLOURS));
		}
		a.HP = Role_Max_HP(static_cast<SimRole>(a.Role));
		a.MaxHP = a.HP;
		int32_t spx = lx;
		int32_t spy = ly;
		if (curb_x < 0 || curb_y < 0) {
			int32_t ldx = 0;
			int32_t ldy = 0;
			Compute_Lateral_Offset_Int(256, 0, a.SeedU, DOOR_SPREAD_LEPTONS, ldx, ldy);
			if (Is_Cell_Passable_Sim((lx + ldx) / LEPTONS_PER_CELL, (ly + ldy) / LEPTONS_PER_CELL)) {
				spx = lx + ldx;
				spy = ly + ldy;
			}
		} else {
			// Strictly tangential jitter parallel to the building wall so DoorOut spawns never clip WALL_MARGIN.
			int32_t const jitter = Lcg_Range(_State.RngState, -32, 32);
			int32_t jdx = 0;
			int32_t jdy = 0;
			CrowdSteer::Compute_Tangential_Door_Jitter_Leptons(curb_x, curb_y, lx, ly, jitter, jdx, jdy);
			int32_t const cand_x = lx + jdx;
			int32_t const cand_y = ly + jdy;
			if (Is_Cell_Passable_Sim(cand_x / LEPTONS_PER_CELL, cand_y / LEPTONS_PER_CELL)
				&& !Inside_Building_Wall_Margin_Sim(cand_x, cand_y, curb_x, curb_y)) {
				spx = cand_x;
				spy = cand_y;
			}
		}
		a.X = spx;
		a.Y = spy;
		a.Z = Ground_Z_At(spx, spy);
		a.PrevX = a.X;
		a.PrevY = a.Y;
		a.PrevZ = a.Z;
		a.LifeTicks = static_cast<uint16_t>(Lcg_Range(_State.RngState, 540, 1080));
		a.StrideAccum = static_cast<uint16_t>(a.SeedU & 0xFFFFu);
		a.Flags = (allow_umb && Should_Carry_Umbrella_Sim(rain_1024, snow_1024, ion_danger, a.SeedU)) ? AFLAG_UMBRELLA : AFLAG_NONE;

		if (fleeing) {
			a.State = SIM_CALM;
			Send_Actor_To_Flee(a, threat_x, threat_y, false);
		} else if (curb_x >= 0 && curb_y >= 0) {
			// Emerge cleanly OUT of DoorOut onto the sidewalk toward a real street/POI destination
			// instead of stalling against the wall (DoorOut -> Door is 76 lep < 112 lep arrival).
			a.State = SIM_CALM;
			a.StateTicks = 0u;
			Normalize_Dir256(curb_x - spx, curb_y - spy, a.FacingX, a.FacingY);
			Pick_Calm_Goal_Sim(a, rain_1024);
			if (a.StateTicks > 0u) {
				// Fallback when lone building has no distant goal: still walk all the way out to the curb first.
				a.StateTicks = 0u;
				a.StateDuration = 0u;
				a.GoalX = curb_x;
				a.GoalY = curb_y;
			}
		} else {
			Pause_Near_Door(a);
		}
		return true;
	}

	// Rule S3 (L-5): zero player-proximity bias. Spawn_From_Door uses ward-fair
	// UrbanDirector DistrictAlert, ThreatSectorGrid, and UrbanGeofence checks only.
	bool Spawn_From_Door(int rain, int snow)
	{
		if (_State.ShelterCount == 0u) {
			return false;
		}
		constexpr int ABOUT_LEPTONS = 4 * LEPTONS_PER_CELL;
		uint32_t const first = Lcg_Next(_State.RngState) % _State.ShelterCount;
		SimShelter * door = nullptr;
		int best_rank = -999;
		int const probes = std::min<int>(static_cast<int>(_State.ShelterCount), 48);
		for (int i = 0; i < probes; ++i) {
			SimShelter & s = _State.Shelters[(first + static_cast<uint32_t>(i)) % _State.ShelterCount];
			int const dcx = s.DoorX / LEPTONS_PER_CELL;
			int const dcy = s.DoorY / LEPTONS_PER_CELL;
			if (!(s.Flags & SFLAG_VALID) || !Is_Cell_Passable_Sim(dcx, dcy)) {
				continue;
			}
			Cell const dcell(dcx, dcy);
			uint8_t alert_level = 0u;
			if (UrbanDirector::Is_Active()) {
				UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(dcell);
				if ((gq.LayerBits & (UrbanGeofence::GF_BASE_CORE | UrbanGeofence::GF_BASE_BUFFER
					| UrbanGeofence::GF_NO_SPAWN | UrbanGeofence::GF_MAP_NO_SPAWN
					| UrbanGeofence::GF_HARD_CIV_EXCLUDE | UrbanGeofence::GF_MAP_EXCLUDE
					| UrbanGeofence::GF_TIBERIUM_CONTAM)) != 0u) {
					continue;
				}
				UrbanDirectorMath::DistrictAlert const da = UrbanDirector::District_Alert_At(dcell);
				alert_level = da.Level;
				int const pct = CrowdSchedule::District_Alert_Crowd_Percent(alert_level);
				if (pct <= 0) {
					continue;
				}
				if (pct < 100 && Lcg_Range(_State.RngState, 0, 99) >= pct) {
					continue;
				}
				UrbanDirectorMath::SectorCell const sc = UrbanDirector::Sector_At(dcell);
				if (!CrowdSchedule::Can_Repopulate_Sector(sc.CombatHeat, sc.FireHeat, sc.AllClearTicks)) {
					continue;
				}
			}
			bool unsafe = false;
			for (int k = 0; k < _State.IncidentCount; ++k) {
				SimIncident const & inc = _State.Incidents[k];
				if (static_cast<uint32_t>(Frame) - inc.Frame < 225u
					&& Dist2D_Leptons(s.DoorX - inc.X, s.DoorY - inc.Y) <= 5 * LEPTONS_PER_CELL) {
					unsafe = true;
					break;
				}
			}
			if (unsafe) {
				continue;
			}
			bool occupied = false;
			int about = 0;
			for (SimActor const & other : _State.Actors) {
				if (other.State == SIM_INACTIVE) {
					continue;
				}
				int const apart = std::max(std::abs(other.X - s.DoorX), std::abs(other.Y - s.DoorY));
				occupied |= apart < 160;
				about += apart < ABOUT_LEPTONS ? 1 : 0;
			}
			if (occupied) {
				continue;
			}
			int const this_rank = Door_Rank_Urban(s.Sheltered != 0u, about, s.HubWeight, alert_level);
			if (this_rank > best_rank) {
				door = &s;
				best_rank = this_rank;
			}
		}
		if (door == nullptr) {
			return false;
		}
		int32_t const spawn_x = (door->DoorOutX > 0) ? door->DoorOutX : door->DoorX;
		int32_t const spawn_y = (door->DoorOutY > 0) ? door->DoorOutY : door->DoorY;
		if (!Spawn_Actor_At(spawn_x, spawn_y, false, 0, 0, rain, snow, false, -1,
			static_cast<CrowdMath::UrbanZone>(door->Zone), true, door->DoorX, door->DoorY)) {
			return false;
		}
		if (door->Sheltered) {
			--door->Sheltered;
		}
		return true;
	}

	bool Check_Rail_Crossing_Wait_Sim(int cur_cx, int cur_cy, int nxt_cx, int nxt_cy)
	{
		// Crossing-Clearance Supremacy: already on tracks -> hurry straight off!
		uint8_t const cur_f = Grid_Flags_At(cur_cx, cur_cy);
		if ((cur_f & SCELL_RAIL_XING) != 0u) {
			return false;
		}
		Cell const cur_cell(static_cast<short>(cur_cx), static_cast<short>(cur_cy));
		if (Map.Is_Valid(cur_cell) && Map[cur_cell].Land_Type() == LAND_RAILROAD) {
			return false;
		}
		if (UrbanDirector::Is_Active()) {
			Cell const nxt_cell(static_cast<short>(nxt_cx), static_cast<short>(nxt_cy));
			if (UrbanDirector::Has_Crossing_Warning_At(nxt_cell)) {
				return true;
			}
			if ((Grid_Flags_At(nxt_cx, nxt_cy) & SCELL_RAIL_XING) != 0u) {
				return UrbanDirector::Has_Crossing_Warning_At(Cell(nxt_cx + 1, nxt_cy))
					|| UrbanDirector::Has_Crossing_Warning_At(Cell(nxt_cx - 1, nxt_cy))
					|| UrbanDirector::Has_Crossing_Warning_At(Cell(nxt_cx, nxt_cy + 1))
					|| UrbanDirector::Has_Crossing_Warning_At(Cell(nxt_cx, nxt_cy - 1));
			}
			return false;
		}
		// Zero-allocation tick-cached fallback when UrbanDirector is inactive.
		for (Cell const & wc : _TickWarnedCrossingsFallback) {
			int const dn = std::max(std::abs(nxt_cx - static_cast<int>(wc.X)), std::abs(nxt_cy - static_cast<int>(wc.Y)));
			if (dn <= 1) {
				return true;
			}
		}
		return false;
	}

	bool Check_Crosswalk_Wait_Sim(SimActor const & a, int cx, int cy, int rain_1024)
	{
		if ((Grid_Flags_At(cx, cy) & SCELL_ROAD) == 0u) {
			return false;
		}
		int const speed = rain_1024 > 120 ? RAIN_LEPTONS_PER_TICK : WALK_LEPTONS_PER_TICK;
		return RoadSignals::Walker_Must_Wait(cx, cy, a.FacingX, a.FacingY, (LEPTONS_PER_CELL + speed - 1) / speed, Frame, speed);
	}

	void Try_Spawn_Visceroid_Sim(int32_t lx, int32_t ly, int killer_house)
	{
		if (_State.VisceroidCooldown > 0u || Scen == nullptr || !Scen->Allows_Tiberium_Lifeforms() || Rule == nullptr || Rule->SmallVisceroid == nullptr) {
			return;
		}
		Coord const where(lx, ly, Ground_Z_At(lx, ly));
		Cell const cell = where.As_Cell();
		if (!Map.Is_Valid(cell) || (Map[cell].Flag.Composite & 0x020) != 0) {
			return;
		}
		HouseClass * const neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
		if (neutral == nullptr) {
			return;
		}
		UnitClass * visceroid = new UnitClass(Rule->SmallVisceroid, neutral);
		if (visceroid != nullptr) {
			ScenarioInit++;
			bool const placed = visceroid->Unlimbo(Map[cell].Cell_Coord());
			ScenarioInit--;
			if (placed) {
				_State.VisceroidCooldown = VISCEROID_COOLDOWN_TICKS;
				if (killer_house >= 0 && killer_house < MAX_HOUSES) {
					++_State.Collateral[killer_house].Visceroids;
				}
			} else {
				delete visceroid;
			}
		}
	}

	void Kill_Actor_Sim(SimActor & a, SimDeath death, int32_t src_x, int32_t src_y, int killer_house, bool spawn_visceroid, TechnoClass * attacker = nullptr, uint8_t extra_uinc_flags = 0u)
	{
		if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE) {
			return;
		}
		a.HP = 0;
		a.Death = static_cast<uint8_t>(death);
		a.KillerHouse = static_cast<int16_t>(killer_house);
		a.Flags &= static_cast<uint8_t>(~AFLAG_UMBRELLA);
		if (spawn_visceroid) {
			a.Flags |= AFLAG_VISCEROID_PENDING;
		}
		Normalize_Dir256(a.X - src_x, a.Y - src_y, a.FacingX, a.FacingY);

		if (killer_house >= 0 && killer_house < MAX_HOUSES) {
			if ((a.Flags & AFLAG_ASSAULT_COUNTED) == 0u) {
				++_State.Collateral[killer_house].Killed;
				a.Flags |= AFLAG_ASSAULT_COUNTED;
			}
			if (death == SDEATH_SQUISH) {
				++_State.Collateral[killer_house].Squished;
			} else if (death == SDEATH_COLLAPSE) {
				++_State.Collateral[killer_house].CollapseCasualties;
			}
		}

		IncidentKind const ik = (death == SDEATH_MELT) ? INC_TIB_MELT
			: ((death == SDEATH_BURN) ? INC_BURN
			: ((death == SDEATH_COLLAPSE) ? INC_COLLAPSE : INC_FATALITY));
		uint8_t const sev = (death == SDEATH_COLLAPSE) ? 9u : ((a.Role != SROLE_CIVILIAN) ? 8u : 6u);
		Record_Incident(ik, a.X, a.Y, killer_house, sev, attacker, extra_uinc_flags | UrbanDirectorMath::UINC_FATAL);
		// AI-16: accidental non-human Skirmish AI moving-vehicle squishes do not trigger TKRIOT escalation.
		bool const ai_accidental = (extra_uinc_flags & UrbanDirectorMath::UINC_AI_ACCIDENTAL) != 0u;
		if (!ai_accidental && killer_house >= 0 && killer_house < MAX_HOUSES) {
			TechnoClass * const safe_att = (attacker != nullptr && !Is_Stealthed_Sim(attacker)) ? attacker : nullptr;
			RoadTraffic::Report_Incident(ik, Coord(a.X, a.Y, a.Z), killer_house, safe_att);
		}

		Coord const at(a.X, a.Y, a.Z);
		Play_Local_Sfx(at, death == SDEATH_SQUISH, a.SeedU);

		if (death == SDEATH_SQUISH) {
			a.State = SIM_CORPSE;
			a.AgeTicks = 0u;
			a.LifeTicks = static_cast<uint16_t>(Lcg_Range(_State.RngState, 95, 145));
			a.Vx = 0;
			a.Vy = 0;
			a.Vz = 0;
			return;
		}

		a.State = SIM_DYING;
		a.StateTicks = 0u;
		if (death == SDEATH_FLING) {
			int32_t const spd = Lcg_Range(_State.RngState, 38, 68);
			a.Vx = static_cast<int16_t>((static_cast<int32_t>(a.FacingX) * spd) / 256);
			a.Vy = static_cast<int16_t>((static_cast<int32_t>(a.FacingY) * spd) / 256);
			a.Z += 16;
			a.Vz = static_cast<int16_t>(Lcg_Range(_State.RngState, 120, 210));
			a.StateDuration = 22u;
		} else if (death == SDEATH_BURN) {
			a.Vx = 0;
			a.Vy = 0;
			a.Vz = 0;
			a.StateDuration = 24u;
		} else if (death == SDEATH_ZAP) {
			a.Vx = 0;
			a.Vy = 0;
			a.Vz = 0;
			a.StateDuration = 12u;
		} else if (death == SDEATH_MELT) {
			a.Vx = 0;
			a.Vy = 0;
			a.Vz = 0;
			a.StateDuration = 16u;
		} else {
			a.Vx = 0;
			a.Vy = 0;
			a.Vz = 0;
			a.StateDuration = 10u;
		}
	}

	void Apply_Damage_To_Actor(SimActor & a, int damage, int32_t src_x, int32_t src_y, int killer_house,
		WarheadTypeClass const * warhead, int raw_strength, TechnoClass * source)
	{
		if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE || a.State == SIM_SHELTERING || damage <= 0) {
			return;
		}
		int const inf_death = (warhead != nullptr) ? warhead->InfantryDeath : 0;
		bool const is_electric = (warhead != nullptr) && (warhead->IsEMEffect || inf_death == 5);
		bool const is_flame = (warhead != nullptr) && (inf_death == 4 || CrowdMath::Starts_With_NoCase(warhead->IniName, "Fire"));
		bool const is_tib = (warhead != nullptr) && (inf_death >= 6 || CrowdMath::Starts_With_NoCase(warhead->IniName, "Chem") || CrowdMath::Starts_With_NoCase(warhead->IniName, "Tib"));

		if (a.HP == a.MaxHP && killer_house >= 0 && killer_house < MAX_HOUSES) {
			++_State.Collateral[killer_house].Injured;
		}
		bool const combat_attacker = (source != nullptr && Is_Combat_House(source->House));
		// An officer on his beat within 6 cells of the victim or of an attacker on foot goes to the scene.
		if (a.Role == SROLE_CIVILIAN && combat_attacker) {
			Alert_Beat_Cops_At(a.X, a.Y, source);
		}
		int const remaining = a.HP - damage;
		a.HP = static_cast<int16_t>(std::max(0, remaining));
		if (a.Role == SROLE_CIVILIAN && a.State != SIM_WOUNDED && a.State != SIM_BURNING
			&& !is_electric && !is_tib && !is_flame && remaining <= 0 && remaining >= -BASE_HP / 2) {
			a.HP = 1;
			a.State = SIM_WOUNDED;
			a.StateTicks = 0;
			a.StateDuration = TRIAGE_WINDOW_TICKS;
			a.ThreatX = src_x;
			a.ThreatY = src_y;
			a.KillerHouse = static_cast<int16_t>(killer_house);
			a.Flags &= static_cast<uint8_t>(~AFLAG_UMBRELLA);
			Record_Incident(INC_INJURY, a.X, a.Y, killer_house, 5u, source);
			if (combat_attacker && killer_house >= 0) {
				TechnoClass * const safe_src = (source != nullptr && !Is_Stealthed_Sim(source)) ? source : nullptr;
				RoadTraffic::Report_Incident(INC_INJURY, Coord(a.X, a.Y, a.Z), killer_house, safe_src);
			}
			return;
		}

		if (a.HP <= 0) {
			SimDeath const death = Classify_Death(inf_death, raw_strength, is_flame, is_electric, is_tib);
			bool spawn_visc = false;
			if (warhead != nullptr && Rulesets::Is_Definitive()
				&& VisceroidChance::Eligible(warhead->VisceroidChance, Scen != nullptr && Scen->Allows_Tiberium_Lifeforms(), false, false)) {
				int const roll = Lcg_Range(_State.RngState, 0, 99);
				spawn_visc = VisceroidChance::Succeeds(warhead->VisceroidChance, roll);
			}
			Kill_Actor_Sim(a, death, src_x, src_y, killer_house, spawn_visc, source);
			return;
		}

		TechnoClass * const safe_src = (source != nullptr && !Is_Stealthed_Sim(source)) ? source : nullptr;
		// Survived hit: ignite on fire warheads; disciplined responder crews hold post above 50% HP, others sprint to shelter.
		if (is_flame) {
			a.State = SIM_BURNING;
			a.KillerHouse = static_cast<int16_t>(killer_house);
			a.Flags &= static_cast<uint8_t>(~AFLAG_UMBRELLA);
			a.StateTicks = 0u;
			a.StateDuration = 180u;
			Record_Incident(INC_BURN, a.X, a.Y, killer_house, 5u, source);
			if (combat_attacker && killer_house >= 0) {
				RoadTraffic::Report_Incident(INC_BURN, Coord(a.X, a.Y, a.Z), killer_house, safe_src);
			}
		} else if (a.Role != SROLE_CIVILIAN && Is_Crew_State(a.State) && (a.HP * 2 > a.MaxHP)) {
			Record_Incident(INC_INJURY, a.X, a.Y, killer_house, 4u, source);
			if (combat_attacker && killer_house >= 0) {
				RoadTraffic::Report_Incident(INC_INJURY, Coord(a.X, a.Y, a.Z), killer_house, safe_src);
			}
		} else {
			a.OwnerVehicleID = -1;
			Send_Actor_To_Flee(a, src_x, src_y, false);
			Record_Incident(INC_INJURY, a.X, a.Y, killer_house, 3u, source);
			if (combat_attacker && killer_house >= 0) {
				RoadTraffic::Report_Incident(INC_INJURY, Coord(a.X, a.Y, a.Z), killer_house, safe_src);
			}
		}
	}

	void Refresh_Shelters_Sim(int rain_1024, int snow_1024, bool ion_danger)
	{
		for (uint16_t i = 0u; i < _State.ShelterCount; ++i) {
			SimShelter & s = _State.Shelters[i];
			BuildingClass const * b = Find_Building_By_ID(s.BuildingID);
			int const dcx = s.DoorX / LEPTONS_PER_CELL;
			int const dcy = s.DoorY / LEPTONS_PER_CELL;
			if (Building_Is_Valid_Shelter_Sim(b) && Is_Cell_Passable_Sim(dcx, dcy)) {
				s.Flags |= SFLAG_VALID;
				continue;
			}
			s.Flags &= static_cast<uint8_t>(~SFLAG_VALID);
			int const evict = std::min<int>(static_cast<int>(s.Sheltered), 6);
			s.Sheltered = 0u;
			if (evict > 0 && !ion_danger) {
				// Sealed-subway eviction guard: verify passability + Walk_Island + degree > 0 before evicting.
				int32_t exit_x = s.DoorX;
				int32_t exit_y = s.DoorY;
				bool found_unsealed = Is_Unsealed_Eviction_Cell_Sim(dcx, dcy);
				if (!found_unsealed) {
					for (int r = 1; r <= 2 && !found_unsealed; ++r) {
						for (int dy = -r; dy <= r && !found_unsealed; ++dy) {
							for (int dx = -r; dx <= r && !found_unsealed; ++dx) {
								if (std::abs(dx) != r && std::abs(dy) != r) continue;
								if (Is_Unsealed_Eviction_Cell_Sim(dcx + dx, dcy + dy)) {
									exit_x = (dcx + dx) * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
									exit_y = (dcy + dy) * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
									found_unsealed = true;
								}
							}
						}
					}
				}
				if (!found_unsealed) {
					continue;
				}
				int32_t tx = exit_x;
				int32_t ty = exit_y;
				if (b != nullptr) {
					Coord const bc = b->Center_Coord();
					tx = bc.X;
					ty = bc.Y;
				}
				for (int k = 0; k < evict; ++k) {
					int32_t ox = exit_x + Lcg_Range(_State.RngState, -64, 64);
					int32_t oy = exit_y + Lcg_Range(_State.RngState, -64, 64);
					if (!Is_Unsealed_Eviction_Cell_Sim(ox / LEPTONS_PER_CELL, oy / LEPTONS_PER_CELL)) {
						ox = exit_x;
						oy = exit_y;
					}
					Spawn_Actor_At(ox, oy, true, tx, ty, rain_1024, snow_1024, false, -1, static_cast<CrowdMath::UrbanZone>(s.Zone), true);
				}
			}
		}
	}

	void Enforce_Ion_Evacuation_Sim(bool full_storm)
	{
		for (SimActor & a : _State.Actors) {
			if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE || a.State == SIM_SHELTERING || Is_Crew_State(a.State)) {
				continue;
			}
			a.Flags &= static_cast<uint8_t>(~AFLAG_UMBRELLA);
			if (a.State == SIM_CALM || a.State == SIM_CROSSWALK_WAIT) {
				int32_t sx = 0;
				int32_t sy = 0;
				int32_t sid = -1;
				if (Pick_Best_Shelter_Sim(a.X, a.Y, a.X, a.Y, sx, sy, sid)) {
					a.GoalX = sx;
					a.GoalY = sy;
					a.ShelterBuildingID = sid;
					a.State = SIM_FLEE;
					a.StateTicks = 0u;
					a.StateDuration = static_cast<uint16_t>(full_storm ? Lcg_Range(_State.RngState, 30, 52) : Lcg_Range(_State.RngState, 85, 145));
				} else if (full_storm) {
					a.ShelterBuildingID = -1;
					a.State = SIM_SHELTERING;
					a.StateTicks = 0u;
					a.StateDuration = 8u;
				} else {
					Send_Actor_To_Flee(a, a.X + 1024, a.Y + 1024, true);
				}
			} else if (full_storm && a.State == SIM_FLEE && a.StateDuration > a.StateTicks + 36u) {
				a.StateDuration = static_cast<uint16_t>(a.StateTicks + 36u);
			}
		}
	}

	void Evacuate_Tiberium_Spread_Sim(void)
	{
		if (!_Grid.Built) {
			return;
		}
		int const r = Quarantine::CROWD_EXCLUSION_REACH;
		int const scan_y0 = std::max(0, _Grid.Y0 - r);
		int const scan_y1 = std::min(MAP_CELL_H - 1, _Grid.Y0 + _Grid.H - 1 + r);
		int const scan_x0 = std::max(0, _Grid.X0 - r);
		int const scan_x1 = std::min(MAP_CELL_W - 1, _Grid.X0 + _Grid.W - 1 + r);
		for (int cy = scan_y0; cy <= scan_y1; ++cy) {
			for (int cx = scan_x0; cx <= scan_x1; ++cx) {
				Cell const tc(cx, cy);
				if (!Map.In_Radar(tc) || Map[tc].Tiberium_Type_Here() == TIBERIUM_NONE) {
					continue;
				}
				bool newly_marked = false;
				for (int dy = -r; dy <= r; ++dy) {
					int const gy = (cy + dy) - _Grid.Y0;
					if (gy < 0 || gy >= _Grid.H) {
						continue;
					}
					for (int dx = -r; dx <= r; ++dx) {
						int const gx = (cx + dx) - _Grid.X0;
						if (gx < 0 || gx >= _Grid.W) {
							continue;
						}
						size_t const nidx = static_cast<size_t>(gy) * static_cast<size_t>(_Grid.W) + static_cast<size_t>(gx);
						uint8_t & nf = _Grid.Cells[nidx];
						if ((nf & SCELL_CONTAM) == 0u) {
							nf = static_cast<uint8_t>((nf & ~(SCELL_WALKABLE | SCELL_SIDEWALK | SCELL_ROAD)) | SCELL_CONTAM);
							newly_marked = true;
						}
					}
				}
				if (!newly_marked) {
					continue;
				}
				int32_t const tx = cx * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
				int32_t const ty = cy * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
				for (SimActor & a : _State.Actors) {
					if (a.State != SIM_CALM && a.State != SIM_CROSSWALK_WAIT) {
						continue;
					}
					int const ax = a.X / LEPTONS_PER_CELL;
					int const ay = a.Y / LEPTONS_PER_CELL;
					if (std::abs(ax - cx) <= r && std::abs(ay - cy) <= r) {
						Send_Actor_To_Flee(a, tx, ty, false);
					}
				}
			}
		}
	}

	void Process_Crushers_Sim(void)
	{
		static int16_t const DX8[8] = { 0, 181, 256, 181, 0, -181, -256, -181 };
		static int16_t const DY8[8] = { -256, -181, 0, 181, 256, 181, 0, -181 };

		_TickAmbientCarCount = 0;

		for (int i = 0; i < Units.Count(); ++i) {
			UnitClass * u = Units[i];
			if (u == nullptr || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == nullptr) {
				continue;
			}
			// Rule S1 (L-1): Absolute Stealth Blindness — cloaked/stealthed units never squish, dodge-trigger, or attract glances!
			if (Is_Stealthed_Sim(u)) {
				continue;
			}
			bool const is_moving = (u->Locomotion != nullptr && u->Locomotion->Is_Moving());
			int32_t const ux = u->PositionCoord.X;
			int32_t const uy = u->PositionCoord.Y;
			int32_t const uz = Effective_Unit_Z(u);
			int32_t const unit_agl = u->HeightAGL;
			int const d_idx = std::clamp(static_cast<int>(u->PrimaryFacing.Current().As_Dir8()), 0, 7);
			int16_t const dir_x = DX8[d_idx];
			int16_t const dir_y = DY8[d_idx];
			bool const is_crusher = (u->Class->IsCrusher || u->Has_Ability(ABILITY_CRUSHER));

			// Collect moving non-crusher ambient/civilian cars for smooth sidewalk/curb sidestepping (C-07..10).
			if (!is_crusher && is_moving && !u->Class->IsTrain && unit_agl <= CrowdSteer::CRUSHER_MAX_AGL_LEP
				&& _TickAmbientCarCount < static_cast<int>(_TickAmbientCars.size())) {
				AmbientCarSample & car = _TickAmbientCars[_TickAmbientCarCount++];
				car.X = ux;
				car.Y = uy;
				car.Z = uz;
				car.Fx = dir_x;
				car.Fy = dir_y;
			}

			// Tier 2C: Platform train-watching & pre-arrival/departure TKCIV7 shisa kanko pointing-and-calling.
			if (u->Class->IsTrain && is_moving && (_State.TickCount % 4u) == 0u) {
				int16_t const tcx = static_cast<int16_t>(ux / LEPTONS_PER_CELL);
				int16_t const tcy = static_cast<int16_t>(uy / LEPTONS_PER_CELL);
				for (SimActor & a : _State.Actors) {
					if (a.Role != SROLE_CIVILIAN || a.State != SIM_CALM) {
						continue;
					}
					if (std::abs(a.X - ux) > 6 * LEPTONS_PER_CELL || std::abs(a.Y - uy) > 6 * LEPTONS_PER_CELL) {
						continue;
					}
					int32_t const tr_dist = Dist2D_Leptons(a.X - ux, a.Y - uy);
					if (tr_dist > 6 * LEPTONS_PER_CELL) {
						continue;
					}
					if (a.PoiKind == CrowdSchedule::POI_PLATFORM_BOARD) {
						a.GlanceCellX = tcx;
						a.GlanceCellY = tcy;
					}
					if (_State.IsUrbanTheater
						&& a.ArchetypeIdx == static_cast<uint8_t>(CrowdMath::TPERS_STATION_STAFF)
						&& a.StateTicks == 0u
						&& (a.Flags & AFLAG_SHISA_KANKO) == 0u
						&& tr_dist >= 3 * LEPTONS_PER_CELL) {
						a.Flags |= (AFLAG_SHISA_KANKO | AFLAG_POI_DWELL);
						a.PoiKind = CrowdSchedule::POI_PLATFORM_BOARD;
						a.StateTicks = 45u;
						a.StateDuration = 45u;
						a.GlanceCellX = tcx;
						a.GlanceCellY = tcy;
						Normalize_Dir256(ux - a.X, uy - a.Y, a.FacingX, a.FacingY);
					}
				}
			}

			// Medium-range curiosity/step-back glance for uncloaked armed combat armor (5..9 cells).
			bool const is_combat_armor = is_crusher && Is_Combat_House(u->House) && u->Is_Weapon_Equipped();
			if (is_combat_armor && (_State.TickCount % 4u) == 0u) {
				int const ucx = ux / LEPTONS_PER_CELL;
				int const ucy = uy / LEPTONS_PER_CELL;
				for (SimActor & a : _State.Actors) {
					if (a.Role != SROLE_CIVILIAN || (a.State != SIM_CALM && a.State != SIM_CROSSWALK_WAIT)) {
						continue;
					}
					int32_t const ad = std::max(std::abs(a.X - ux), std::abs(a.Y - uy));
					if (ad >= 4 * LEPTONS_PER_CELL && ad <= 9 * LEPTONS_PER_CELL) {
						a.Flags |= AFLAG_CURIOUS;
						a.GlanceCellX = static_cast<int16_t>(ucx);
						a.GlanceCellY = static_cast<int16_t>(ucy);
					}
				}
			}

			if (!is_crusher || !is_moving || unit_agl > CrowdSteer::CRUSHER_MAX_AGL_LEP) {
				continue;
			}

			int const killer_house = House_Index_Of(u);
			// AI-16: flag non-human Skirmish AI accidental moving-vehicle squishes with UINC_AI_ACCIDENTAL.
			uint8_t const crush_flags = (u->House != nullptr && Is_Combat_House(u->House)
				&& !u->House->IsHuman && !u->House->IsPlayerControl)
				? static_cast<uint8_t>(UrbanDirectorMath::UINC_AI_ACCIDENTAL)
				: 0u;

			for (SimActor & a : _State.Actors) {
				if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE || a.State == SIM_SHELTERING) {
					continue;
				}
				if (std::abs(a.X - ux) > 560 || std::abs(a.Y - uy) > 560) {
					continue;
				}
				// P0 3D elevation-aware crusher check: +2/+4 elevated monorails never squish ground crowds,
				// and ground JR trains never squish +2.5-level JPRP10/11 Kosenkyo overpass walkers!
				if (!CrowdSteer::Is_Crusher_Z_Aligned(a.Z, uz, unit_agl)) {
					continue;
				}
				int16_t dodge_x = 0;
				int16_t dodge_y = 0;
				CrusherHit const hit = Check_Crusher_Hit(a.X, a.Y, ux, uy, dir_x, dir_y, 138, 496, dodge_x, dodge_y);
				if (hit == CHIT_SQUISH) {
					Kill_Actor_Sim(a, SDEATH_SQUISH, ux, uy, killer_house, false, u, crush_flags);
				} else if (hit == CHIT_DODGE && a.State != SIM_BURNING && a.State != SIM_WOUNDED && a.State != SIM_FLEE) {
					a.Flags &= static_cast<uint8_t>(~(AFLAG_UMBRELLA | AFLAG_CURIOUS | AFLAG_POI_DWELL));
					a.State = SIM_FLEE;
					a.ThreatX = ux;
					a.ThreatY = uy;
					a.GlanceCellX = static_cast<int16_t>(ux / LEPTONS_PER_CELL);
					a.GlanceCellY = static_cast<int16_t>(uy / LEPTONS_PER_CELL);
					a.GoalX = std::clamp(a.X + (static_cast<int32_t>(dodge_x) * 600) / 256, 256, (MAP_CELL_W - 2) * LEPTONS_PER_CELL);
					a.GoalY = std::clamp(a.Y + (static_cast<int32_t>(dodge_y) * 600) / 256, 256, (MAP_CELL_H - 2) * LEPTONS_PER_CELL);
					a.ShelterBuildingID = -1;
					a.Waypoints.Clear();
					a.StateTicks = 0u;
					a.StateDuration = 32u;
				}
			}
		}
	}

	int Stabilize_Near_Impl(Coord const & where, int radius_leptons, int heal_hp, int reserve_below_max)
	{
		if (!_State.Active || radius_leptons <= 0 || heal_hp <= 0) {
			return 0;
		}
		int healed = 0;
		for (SimActor & a : _State.Actors) {
			if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE || a.State == SIM_SHELTERING) {
				continue;
			}
			int const cap_hp = std::max<int>(1, static_cast<int>(a.MaxHP) - reserve_below_max);
			if (a.HP >= cap_hp && a.State != SIM_WOUNDED && a.State != SIM_BURNING) {
				continue;
			}
			if (std::abs(a.X - where.X) > radius_leptons || std::abs(a.Y - where.Y) > radius_leptons) {
				continue;
			}
			if (Dist2D_Leptons(a.X - where.X, a.Y - where.Y) <= radius_leptons) {
				if (a.HP < cap_hp) {
					a.HP = static_cast<int16_t>(std::min<int>(cap_hp, static_cast<int>(a.HP) + heal_hp));
				}
				if (a.State == SIM_WOUNDED) {
					a.Flags &= static_cast<uint8_t>(~AFLAG_ASSAULT_COUNTED);
					Pause_Near_Door(a);
				} else if (a.State == SIM_BURNING) {
					a.Flags &= static_cast<uint8_t>(~AFLAG_ASSAULT_COUNTED);
					a.State = SIM_CALM;
					Send_Actor_To_Flee(a, where.X, where.Y, false);
				}
				++healed;
			}
		}
		return healed;
	}

	void End_Of_Duty(SimActor & crew, bool ion_danger)
	{
		if (crew.Role == SROLE_POLICE && crew.OwnerVehicleID < 0 && !ion_danger) {
			Pause_Near_Door(crew);
		} else {
			crew.OwnerVehicleID = -1;
			Send_Actor_To_Flee(crew, crew.ThreatX, crew.ThreatY, false);
		}
	}


	void Work_At_Scene(SimActor & crew)
	{
		Coord const here(crew.X, crew.Y, crew.Z);
		Coord const scene(crew.ThreatX, crew.ThreatY, 0);
		if ((crew.StateTicks % 10u) == 1u) {
			if (crew.Role == SROLE_PARAMEDIC) {
				SimActor const * patient = nullptr;
				int best = 0;
				for (SimActor const & a : _State.Actors) {
					int const field_cap = std::max<int>(1, static_cast<int>(a.MaxHP) - 5);
					if (a.Role != SROLE_CIVILIAN || a.State == SIM_INACTIVE || a.State == SIM_CORPSE || a.State == SIM_DYING
						|| a.State == SIM_SHELTERING || (a.HP >= field_cap && a.State != SIM_WOUNDED && a.State != SIM_BURNING)
						|| Dist2D_Leptons(a.X - scene.X, a.Y - scene.Y) > 6 * LEPTONS_PER_CELL) {
						continue;
					}
					int const score = (a.State == SIM_WOUNDED || a.State == SIM_BURNING ? 8192 : 4096)
						- a.HP * 24 - Dist2D_Leptons(a.X - crew.X, a.Y - crew.Y);
					if (score > best) {
						patient = &a;
						best = score;
					}
				}
				if (patient != nullptr) {
					crew.GoalX = patient->X;
					crew.GoalY = patient->Y;
					crew.CrewEmphasis = 1u;	// Kneeling medical triage (MI1 / DO_IDLE1).
					// Cap field stabilization below MaxHP so stabilized patients remain eligible for ambulance boarding.
					Stabilize_Near_Impl(here, 320, 12, 5);
				} else {
					crew.CrewEmphasis = 0u;	// Wave-over ambulance signal (MI2 / DO_IDLE2).
				}
			} else if (crew.Role == SROLE_POLICE) {
				SimCrowd::Herd_Away_From(scene, here, 3 * LEPTONS_PER_CELL);
				crew.CrewEmphasis = 1u;
				int const side = (crew.SeedU & 1u) ? 1 : -1;
				int const sweep = ((crew.StateTicks / 50u) & 1u) ? 256 : -256;
				Find_Passable_Near_Sim(scene.X + side * 448, scene.Y + sweep, 2, crew.GoalX, crew.GoalY);
			} else if (crew.Role == SROLE_FIREFIGHTER) {
				SimCrowd::Extinguish_Near(here, 3 * LEPTONS_PER_CELL);
				// Align firefighter hose stance directly with nearest active fire/burning structure.
				int32_t fire_x = scene.X;
				int32_t fire_y = scene.Y;
				int32_t best_fd = 6 * LEPTONS_PER_CELL;
				bool found_fire = false;
				for (int i = 0; i < Anims.Count(); ++i) {
					AnimClass const * anim = Anims[i];
					if (anim == nullptr || !anim->IsActive || anim->IsInLimbo || anim->Class == nullptr) continue;
					if (anim->Class->Damage <= 0.0) continue;
					int32_t const fd = Dist2D_Leptons(anim->PositionCoord.X - crew.X, anim->PositionCoord.Y - crew.Y);
					if (fd < best_fd) {
						best_fd = fd;
						fire_x = anim->PositionCoord.X;
						fire_y = anim->PositionCoord.Y;
						found_fire = true;
					}
				}
				if (found_fire) {
					crew.ThreatX = fire_x;
					crew.ThreatY = fire_y;
					crew.CrewEmphasis = 1u;	// Two-handed hose brace (FI1 / DO_IDLE1).
				} else {
					crew.CrewEmphasis = 0u;	// Upper-floor visor scan (FI2 / DO_IDLE2).
				}
			} else if (crew.Role == SROLE_MAINTENANCE) {
				// Utility & rail inspection rounds around nearby POIs / crossings / work site.
				crew.CrewEmphasis = 1u;
				if ((crew.StateTicks % 60u) == 1u) {
					int32_t best_x = scene.X;
					int32_t best_y = scene.Y;
					int32_t best_d = 5 * LEPTONS_PER_CELL;
					for (uint16_t pi = 0u; pi < _Grid.PoiCount; ++pi) {
						CrowdSchedule::PoiEntry const & poi = _Grid.Pois[pi];
						if (poi.Kind != CrowdSchedule::POI_UTILITY_WORK && poi.Kind != CrowdSchedule::POI_PLATFORM_BOARD) continue;
						int32_t const d = Dist2D_Leptons(poi.X - crew.X, poi.Y - crew.Y);
						if (d > 160 && d < best_d) {
							best_d = d;
							best_x = poi.X;
							best_y = poi.Y;
						}
					}
					Find_Passable_Near_Sim(best_x, best_y, 2, crew.GoalX, crew.GoalY);
				}
			}
		}

		int const dx = crew.GoalX - crew.X;
		int const dy = crew.GoalY - crew.Y;
		if (Dist2D_Leptons(dx, dy) > 144) {
			Normalize_Dir256(dx, dy, crew.FacingX, crew.FacingY);
			int const nx = crew.X + crew.FacingX * CREW_LEPTONS_PER_TICK / 256;
			int const ny = crew.Y + crew.FacingY * CREW_LEPTONS_PER_TICK / 256;
			if (Can_Step_Sim(crew.X, crew.Y, nx, crew.Y, false, UrbanGeofence::AGENT_RESPONDER)) {
				crew.X = nx;
			}
			if (Can_Step_Sim(crew.X, crew.Y, crew.X, ny, false, UrbanGeofence::AGENT_RESPONDER)) {
				crew.Y = ny;
			}
			crew.Z = Ground_Z_At(crew.X, crew.Y);
			crew.Vx = static_cast<int16_t>(crew.X - crew.PrevX);
			crew.Vy = static_cast<int16_t>(crew.Y - crew.PrevY);
		} else {
			crew.Vx = 0;
			crew.Vy = 0;
			if (crew.Role == SROLE_POLICE) {
				// Police cordon officers stand facing OUTWARD away from scene to halt approaching crowds (PI1 STOP-hand).
				Normalize_Dir256(crew.X - scene.X, crew.Y - scene.Y, crew.FacingX, crew.FacingY);
			} else {
				// Firefighters face active flames; paramedics face patient/scene; maintenance faces work target.
				Normalize_Dir256(crew.ThreatX - crew.X, crew.ThreatY - crew.Y, crew.FacingX, crew.FacingY);
			}
		}
		crew.StrideAccum = static_cast<uint16_t>(crew.StrideAccum + 5200u);
	}


	void Step_Actor_Sim(int actor_idx, SimActor & a, int rain_1024, int snow_1024, bool ion_danger, bool full_storm)
	{
		a.PrevX = a.X;
		a.PrevY = a.Y;
		a.PrevZ = a.Z;
		if (a.AgeTicks < 65535u) {
			++a.AgeTicks;
		}

		if (a.State == SIM_CORPSE) {
			if (a.AgeTicks >= a.LifeTicks) {
				a.State = SIM_INACTIVE;
			}
			return;
		}

		if (a.State == SIM_DYING) {
			++a.StateTicks;
			if (a.Death == SDEATH_FLING) {
				int32_t const gz = Ground_Z_At(a.X + a.Vx, a.Y + a.Vy);
				if (Step_Fling_Arc(a.X, a.Y, a.Z, a.Vx, a.Vy, a.Vz, gz)) {
					a.State = SIM_CORPSE;
					a.AgeTicks = 0u;
					a.LifeTicks = static_cast<uint16_t>(Lcg_Range(_State.RngState, 110, 165));
					a.Vx = 0;
					a.Vy = 0;
				}
				return;
			}
			if (a.StateTicks >= a.StateDuration) {
				if ((a.Flags & AFLAG_VISCEROID_PENDING) != 0u) {
					a.Flags &= static_cast<uint8_t>(~AFLAG_VISCEROID_PENDING);
					Try_Spawn_Visceroid_Sim(a.X, a.Y, a.KillerHouse);
				}
				a.State = SIM_CORPSE;
				a.AgeTicks = 0u;
				a.LifeTicks = static_cast<uint16_t>(Lcg_Range(_State.RngState, 100, 155));
			}
			return;
		}

		if (a.State == SIM_SHELTERING) {
			++a.StateTicks;
			// Step smoothly inward toward real doorway threshold (DoorOutX, DoorOutY) as we fade indoors.
			if (a.ShelterBuildingID >= 0) {
				for (uint16_t i = 0u; i < _State.ShelterCount; ++i) {
					SimShelter const & s = _State.Shelters[i];
					if (s.BuildingID == a.ShelterBuildingID && s.DoorOutX > 0) {
						a.X += (s.DoorOutX - a.X) / 3;
						a.Y += (s.DoorOutY - a.Y) / 3;
						a.Z = Ground_Z_At(a.X, a.Y);
						break;
					}
				}
			}
			if (a.StateTicks >= a.StateDuration) {
				if (a.ShelterBuildingID >= 0 && Is_At_Valid_Doorway_Sim(a.X, a.Y, a.ShelterBuildingID, 288)) {
					for (uint16_t i = 0u; i < _State.ShelterCount; ++i) {
						if (_State.Shelters[i].BuildingID == a.ShelterBuildingID && (_State.Shelters[i].Flags & SFLAG_VALID) != 0u) {
							if (_State.Shelters[i].Sheltered < 24u) {
								++_State.Shelters[i].Sheltered;
							}
							break;
						}
					}
				}
				a.State = SIM_INACTIVE;
			}
			return;
		}

		if (a.State == SIM_WOUNDED) {
			a.Vx = 0;
			a.Vy = 0;
			if (++a.StateTicks >= a.StateDuration) {
				Kill_Actor_Sim(a, SDEATH_GUN, a.ThreatX, a.ThreatY, a.KillerHouse, false);
			}
			return;
		}

		if (a.State == SIM_STARTLED) {
			a.Vx = 0;
			a.Vy = 0;
			if (++a.StateTicks >= std::max<uint16_t>(a.StateDuration, 5u)) {
				a.State = SIM_FLEE;
				a.StateTicks = 0u;
				a.StateDuration = static_cast<uint16_t>(Lcg_Range(_State.RngState, 60, 100));
			}
			return;
		}

		if (a.State == SIM_BURNING) {
			++a.StateTicks;
			// Burn damage over time + erratic panic running.
			if ((a.StateTicks % 15u) == 0u) {
				a.HP = static_cast<int16_t>(std::max<int>(0, static_cast<int>(a.HP) - 3));
				if (a.HP <= 0 || a.StateTicks >= a.StateDuration) {
					Kill_Actor_Sim(a, SDEATH_BURN, a.X, a.Y, a.KillerHouse, false);
					return;
				}
			}
			if ((a.StateTicks % 8u) == 0u) {
				int const jx = Lcg_Range(_State.RngState, -512, 512);
				int const jy = Lcg_Range(_State.RngState, -512, 512);
				Normalize_Dir256(jx, jy, a.FacingX, a.FacingY);
			}
			int32_t const nx = a.X + (static_cast<int32_t>(a.FacingX) * BURN_LEPTONS_PER_TICK) / 256;
			int32_t const ny = a.Y + (static_cast<int32_t>(a.FacingY) * BURN_LEPTONS_PER_TICK) / 256;
			if (Can_Step_Sim(a.X, a.Y, nx, ny, false, UrbanGeofence::AGENT_PED_FLEE)) {
				a.X = nx;
				a.Y = ny;
				a.Z = Ground_Z_At(a.X, a.Y);
			}
			a.Vx = static_cast<int16_t>(a.X - a.PrevX);
			a.Vy = static_cast<int16_t>(a.Y - a.PrevY);
			a.StrideAccum = static_cast<uint16_t>(a.StrideAccum + 9600u);
			return;
		}

		if (a.State == SIM_CREW_WORK) {
			++a.StateTicks;
			Work_At_Scene(a);
			if (a.StateTicks >= 320u) {
				End_Of_Duty(a, ion_danger);
			}
			return;
		}

		if (a.State == SIM_CREW_DEPLOY) {
			++a.StateTicks;
			int32_t const cdx = a.GoalX - a.X;
			int32_t const cdy = a.GoalY - a.Y;
			int32_t const cdist = Dist2D_Leptons(cdx, cdy);
			if (cdist < 112 || a.StateTicks >= 45u) {
				a.State = SIM_CREW_WORK;
				a.StateTicks = 0u;
				a.Vx = 0;
				a.Vy = 0;
				Normalize_Dir256(a.ThreatX - a.X, a.ThreatY - a.Y, a.FacingX, a.FacingY);
				return;
			}
			Normalize_Dir256(cdx, cdy, a.FacingX, a.FacingY);
			int32_t const cnx = a.X + (static_cast<int32_t>(a.FacingX) * CREW_LEPTONS_PER_TICK) / 256;
			int32_t const cny = a.Y + (static_cast<int32_t>(a.FacingY) * CREW_LEPTONS_PER_TICK) / 256;
			if (Can_Step_Sim(a.X, a.Y, cnx, cny, false, UrbanGeofence::AGENT_RESPONDER)) {
				a.X = cnx;
				a.Y = cny;
				a.Z = Ground_Z_At(a.X, a.Y);
				a.StrideAccum = static_cast<uint16_t>(a.StrideAccum + 6800u);
			} else if (Can_Step_Sim(a.X, a.Y, cnx, a.Y, false, UrbanGeofence::AGENT_RESPONDER)) {
				a.X = cnx;
				a.Z = Ground_Z_At(a.X, a.Y);
				a.StrideAccum = static_cast<uint16_t>(a.StrideAccum + 5400u);
			} else if (Can_Step_Sim(a.X, a.Y, a.X, cny, false, UrbanGeofence::AGENT_RESPONDER)) {
				a.Y = cny;
				a.Z = Ground_Z_At(a.X, a.Y);
				a.StrideAccum = static_cast<uint16_t>(a.StrideAccum + 5400u);
			} else {
				a.State = SIM_CREW_WORK;
				a.StateTicks = 0u;
				Normalize_Dir256(a.ThreatX - a.X, a.ThreatY - a.Y, a.FacingX, a.FacingY);
			}
			a.Vx = static_cast<int16_t>(a.X - a.PrevX);
			a.Vy = static_cast<int16_t>(a.Y - a.PrevY);
			return;
		}

		if (a.State == SIM_CREW_REBOARD) {
			++a.StateTicks;
			int32_t const rdx = a.GoalX - a.X;
			int32_t const rdy = a.GoalY - a.Y;
			int32_t const rdist = Dist2D_Leptons(rdx, rdy);
			if (rdist < 160) {
				a.State = SIM_INACTIVE;
				return;
			}
			if (a.StateTicks >= std::max<int>(34, a.StateDuration)) {
				End_Of_Duty(a, ion_danger);
				return;
			}
			Normalize_Dir256(rdx, rdy, a.FacingX, a.FacingY);
			int32_t const rnx = a.X + (static_cast<int32_t>(a.FacingX) * FLEE_LEPTONS_PER_TICK) / 256;
			int32_t const rny = a.Y + (static_cast<int32_t>(a.FacingY) * FLEE_LEPTONS_PER_TICK) / 256;
			if (Can_Step_Sim(a.X, a.Y, rnx, rny, false, UrbanGeofence::AGENT_RESPONDER)) {
				a.X = rnx;
				a.Y = rny;
				a.Z = Ground_Z_At(a.X, a.Y);
			} else if (Can_Step_Sim(a.X, a.Y, rnx, a.Y, false, UrbanGeofence::AGENT_RESPONDER)) {
				a.X = rnx;
				a.Z = Ground_Z_At(a.X, a.Y);
			} else if (Can_Step_Sim(a.X, a.Y, a.X, rny, false, UrbanGeofence::AGENT_RESPONDER)) {
				a.Y = rny;
				a.Z = Ground_Z_At(a.X, a.Y);
			} else {
				End_Of_Duty(a, ion_danger);
				return;
			}
			a.Vx = static_cast<int16_t>(a.X - a.PrevX);
			a.Vy = static_cast<int16_t>(a.Y - a.PrevY);
			a.StrideAccum = static_cast<uint16_t>(a.StrideAccum + 8600u);
			return;
		}

		int const cur_cx = a.X / LEPTONS_PER_CELL;
		int const cur_cy = a.Y / LEPTONS_PER_CELL;
		uint8_t const agent_mask = (a.Role != SROLE_CIVILIAN) ? UrbanGeofence::AGENT_RESPONDER
			: ((a.State == SIM_FLEE) ? UrbanGeofence::AGENT_PED_FLEE : UrbanGeofence::AGENT_PED_CALM);

		// UrbanDirector spatial threat psychology (3-band curiosity/panic hysteresis) & Rule S2 calm base egress.
		if (UrbanDirector::Is_Active() && a.Role == SROLE_CIVILIAN && (a.State == SIM_CALM || a.State == SIM_CROSSWALK_WAIT)) {
			Cell const cur_cell(cur_cx, cur_cy);
			UrbanDirectorMath::SectorCell const sc = UrbanDirector::Sector_At(cur_cell);
			CrowdSchedule::ThreatBand const prev_band = ((a.Flags & AFLAG_CURIOUS) != 0u)
				? CrowdSchedule::TBAND_CURIOUS
				: CrowdSchedule::TBAND_CALM;
			CrowdSchedule::ThreatBand const band = CrowdSchedule::Evaluate_Threat_Band(sc.CombatHeat, sc.FireHeat, -1, prev_band);
			if (band == CrowdSchedule::TBAND_STARTLED || band == CrowdSchedule::TBAND_FLEE) {
				int32_t const tx = (sc.ThreatOriginX >= 0) ? (sc.ThreatOriginX * LEPTONS_PER_CELL + 128)
					: (a.X + static_cast<int32_t>(sc.ThreatVecX) * 4);
				int32_t const ty = (sc.ThreatOriginY >= 0) ? (sc.ThreatOriginY * LEPTONS_PER_CELL + 128)
					: (a.Y + static_cast<int32_t>(sc.ThreatVecY) * 4);
				Send_Actor_To_Flee(a, tx, ty, false, false, 0, 0, false);
				return;
			}
			if (band == CrowdSchedule::TBAND_CURIOUS) {
				a.Flags |= AFLAG_CURIOUS;
				if (sc.ThreatOriginX >= 0 && sc.ThreatOriginY >= 0) {
					a.GlanceCellX = sc.ThreatOriginX;
					a.GlanceCellY = sc.ThreatOriginY;
				}
			} else if (sc.CombatHeat < 60u && sc.FireHeat == 0u) {
				if (a.StateTicks == 0u) {
					a.Flags &= static_cast<uint8_t>(~AFLAG_CURIOUS);
					if ((a.Flags & AFLAG_SHISA_KANKO) == 0u && a.PoiKind != CrowdSchedule::POI_PLATFORM_BOARD) {
						a.GlanceCellX = -1;
						a.GlanceCellY = -1;
					}
				}
			}

			// Rule S2: calm egress out of newly formed GF_BASE_CORE (SIM_CALM, zero panic/flee tells).
			UrbanGeofence::GeoQueryResult const gq = UrbanDirector::Query_Geofence(cur_cell);
			if ((gq.LayerBits & UrbanGeofence::GF_BASE_CORE) != 0u) {
				a.Flags |= AFLAG_EGRESSING_BASE;
				a.Flags &= static_cast<uint8_t>(~(AFLAG_POI_DWELL | AFLAG_SHISA_KANKO));
				a.State = SIM_CALM;
				a.StateTicks = 0u;
				a.ShelterBuildingID = -1;
				a.Waypoints.Clear();
				if (gq.EgressDir8 < 8u) {
					a.GoalX = std::clamp((cur_cx + UrbanDirectorMath::DIR8_DX[gq.EgressDir8] * 3) * LEPTONS_PER_CELL + 128, 256, (MAP_CELL_W - 2) * LEPTONS_PER_CELL);
					a.GoalY = std::clamp((cur_cy + UrbanDirectorMath::DIR8_DY[gq.EgressDir8] * 3) * LEPTONS_PER_CELL + 128, 256, (MAP_CELL_H - 2) * LEPTONS_PER_CELL);
				} else {
					if (++a.BoxedTicks >= CrowdSteer::BOXED_EGRESS_FADE_TICKS) {
						a.ShelterBuildingID = -1;
						a.State = SIM_SHELTERING;
						a.StateTicks = 0u;
						a.StateDuration = 8u;
						return;
					}
				}
			} else if ((a.Flags & AFLAG_EGRESSING_BASE) != 0u) {
				a.Flags &= static_cast<uint8_t>(~AFLAG_EGRESSING_BASE);
				a.BoxedTicks = 0u;
			}

			// Tier 2C: Safe-distance emergency rubbernecking (4..7 cells behind active TKPOLC cordons, calm/caution only).
			if (a.State == SIM_CALM && a.StateTicks == 0u
				&& (a.Flags & (AFLAG_CURIOUS | AFLAG_POI_DWELL | AFLAG_EGRESSING_BASE)) == 0u
				&& (_State.TickCount % 8u) == (static_cast<uint32_t>(actor_idx) & 7u)) {
				uint8_t const scene_threat = static_cast<uint8_t>(UrbanDirector::Scene_Threat_State(cur_cell));
				uint8_t const dist_alert = UrbanDirector::District_Alert_At(cur_cell).Level;
				if (scene_threat < 2u && dist_alert < 2u && sc.CombatHeat < 220u && sc.FireHeat < 120u) {
					for (SimActor const & cop : _State.Actors) {
						if (cop.Role != SROLE_POLICE || cop.State != SIM_CREW_WORK) {
							continue;
						}
						int const dist_cells = Dist2D_Leptons(a.X - cop.ThreatX, a.Y - cop.ThreatY) / LEPTONS_PER_CELL;
						if (CrowdSchedule::Should_Rubberneck_Cordon(dist_cells, scene_threat, dist_alert, sc.CombatHeat, sc.FireHeat, a.SeedU)) {
							a.Flags |= AFLAG_CURIOUS;
							a.StateTicks = static_cast<uint16_t>(Lcg_Range(_State.RngState, 45, 95));
							a.StateDuration = a.StateTicks;
							a.GlanceCellX = static_cast<int16_t>(cop.ThreatX / LEPTONS_PER_CELL);
							a.GlanceCellY = static_cast<int16_t>(cop.ThreatY / LEPTONS_PER_CELL);
							Normalize_Dir256(cop.ThreatX - a.X, cop.ThreatY - a.Y, a.FacingX, a.FacingY);
							a.Waypoints.Clear();
							a.Vx = 0;
							a.Vy = 0;
							return;
						}
					}
				}
			}
		}

		if (a.State == SIM_CALM && a.StateTicks > 0u) {
			a.Vx = 0;
			a.Vy = 0;
			if (--a.StateTicks == 0u) {
				Pick_Calm_Goal_Sim(a, rain_1024);
			}
			return;
		}

		// Sync umbrella state with current rain/snow (civilians only, never responders, hard-hat crews, or ion danger).
		if (a.State == SIM_CALM || a.State == SIM_CROSSWALK_WAIT) {
			bool const persona_umb = !_State.IsUrbanTheater
				|| CrowdMath::Persona_Uses_Umbrella(static_cast<CrowdMath::TokyoPersona>(a.ArchetypeIdx % CrowdMath::TPERS_COUNT));
			bool const want_umb = (a.Role == SROLE_CIVILIAN)
				&& persona_umb
				&& Should_Carry_Umbrella_Sim(rain_1024, snow_1024, ion_danger, a.SeedU);
			if (want_umb) {
				a.Flags |= AFLAG_UMBRELLA;
			} else {
				a.Flags &= static_cast<uint8_t>(~AFLAG_UMBRELLA);
			}
		}

		if (a.State == SIM_CROSSWALK_WAIT) {
			a.Vx = 0;
			a.Vy = 0;
			++a.StateTicks;
			// Bounded wait timeout (12 s road / 15 s rail -> clean detour so sidewalks never freeze forever).
			if (CrowdSteer::Wait_Timed_Out(a.StateTicks, (a.Flags & AFLAG_RAIL_WAIT) != 0u)) {
				a.Flags &= static_cast<uint8_t>(~AFLAG_RAIL_WAIT);
				a.State = SIM_CALM;
				a.StateTicks = 0u;
				a.Waypoints.Clear();
				Pick_Calm_Goal_Sim(a, rain_1024);
				return;
			}
			int const step_cx = cur_cx + (a.FacingX > 64 ? 1 : (a.FacingX < -64 ? -1 : 0));
			int const step_cy = cur_cy + (a.FacingY > 64 ? 1 : (a.FacingY < -64 ? -1 : 0));
			int const cross_cx = (a.ThreatX > 0 || a.ThreatY > 0) ? (a.ThreatX / LEPTONS_PER_CELL) : step_cx;
			int const cross_cy = (a.ThreatX > 0 || a.ThreatY > 0) ? (a.ThreatY / LEPTONS_PER_CELL) : step_cy;
			bool const rail_warn = Check_Rail_Crossing_Wait_Sim(cur_cx, cur_cy, cross_cx, cross_cy);
			if (!rail_warn && !Check_Crosswalk_Wait_Sim(a, cross_cx, cross_cy, rain_1024)) {
				Emit_Crosswalk_Chime_Throttled(Coord(a.X, a.Y, a.Z));
				a.Flags &= static_cast<uint8_t>(~AFLAG_RAIL_WAIT);
				a.State = SIM_CALM;
				a.StateTicks = 0u;
			}
			return;
		}

		// Advance 4-waypoint UrbanWalkGraph lookahead ring when reaching intermediate corners.
		int32_t target_x = a.GoalX;
		int32_t target_y = a.GoalY;
		int16_t wp_cx = 0;
		int16_t wp_cy = 0;
		while (a.Waypoints.Front(wp_cx, wp_cy)) {
			int32_t const wpx = static_cast<int32_t>(wp_cx) * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
			int32_t const wpy = static_cast<int32_t>(wp_cy) * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
			if (Dist2D_Leptons(wpx - a.X, wpy - a.Y) <= 136) {
				a.Waypoints.Pop();
			} else {
				target_x = wpx;
				target_y = wpy;
				break;
			}
		}

		int32_t const goal_dx = a.GoalX - a.X;
		int32_t const goal_dy = a.GoalY - a.Y;
		int32_t const goal_dist = Dist2D_Leptons(goal_dx, goal_dy);

		if (a.State == SIM_FLEE) {
			++a.StateTicks;
			if (a.ShelterBuildingID >= 0 && goal_dist < 192 && Is_At_Valid_Doorway_Sim(a.X, a.Y, a.ShelterBuildingID, 256)) {
				a.State = SIM_SHELTERING;
				a.StateTicks = 0u;
				a.StateDuration = 6u;
				return;
			}
			if (goal_dist < 140 || a.StateTicks >= a.StateDuration) {
				if (ion_danger || a.Role != SROLE_CIVILIAN) {
					if (a.ShelterBuildingID >= 0 && !Is_At_Valid_Doorway_Sim(a.X, a.Y, a.ShelterBuildingID, 256)) {
						a.ShelterBuildingID = -1;
					}
					a.State = SIM_SHELTERING;
					a.StateTicks = 0u;
					a.StateDuration = 8u;
					return;
				}
				Pause_Near_Door(a);
				return;
			}
		} else if (goal_dist < (a.AgeTicks < 15u ? CrowdSteer::DOOR_EMERGE_ARRIVAL_LEP : 112)) {
			if ((a.Flags & AFLAG_POI_DWELL) != 0u && a.PoiKind != CrowdSchedule::POI_NONE) {
				// Arrived at a shipped Tokyo street POI: rotate to face the prop, record StateDuration
				// for strictly monotonic forward clip progress, and extend dwell if huddling under a rain awning!
				bool is_rain_awning = false;
				int32_t best_poi_d = 192;
				for (uint16_t pi = 0u; pi < _Grid.PoiCount; ++pi) {
					CrowdSchedule::PoiEntry const & poi = _Grid.Pois[pi];
					if (poi.Kind != a.PoiKind) {
						continue;
					}
					int32_t const pd = Dist2D_Leptons(poi.X - a.GoalX, poi.Y - a.GoalY);
					if (pd < best_poi_d) {
						best_poi_d = pd;
						a.FacingX = poi.FaceX;
						a.FacingY = poi.FaceY;
						is_rain_awning = (poi.Flags & CrowdSchedule::POIF_RAIN_SHELTER) != 0u;
					}
				}
				bool const awning_huddle = is_rain_awning && rain_1024 >= 450 && ((a.Flags & AFLAG_UMBRELLA) == 0u);
				a.State = SIM_CALM;
				a.StateTicks = static_cast<uint16_t>(awning_huddle
					? Lcg_Range(_State.RngState, 60, 140)
					: Lcg_Range(_State.RngState, 40, 95));
				a.StateDuration = a.StateTicks;
				a.Waypoints.Clear();
				return;
			}
			if (a.AgeTicks >= a.LifeTicks && a.ShelterBuildingID >= 0
				&& Is_At_Valid_Doorway_Sim(a.X, a.Y, a.ShelterBuildingID, 224)) {
				a.State = SIM_SHELTERING;
				a.StateTicks = 0u;
				a.StateDuration = 6u;
			} else if (static_cast<uint32_t>(a.AgeTicks) >= static_cast<uint32_t>(a.LifeTicks) * 2u) {
				a.ShelterBuildingID = -1;
				a.State = SIM_SHELTERING;
				a.StateTicks = 0u;
				a.StateDuration = 6u;
			} else {
				Pause_Near_Door(a);
			}
			return;
		} else if (a.State == SIM_CALM && static_cast<uint32_t>(a.AgeTicks) >= static_cast<uint32_t>(a.LifeTicks) * 3u) {
			a.ShelterBuildingID = -1;
			a.State = SIM_SHELTERING;
			a.StateTicks = 0u;
			a.StateDuration = 6u;
			return;
		}

		// Apply continuous Tokyo LHT sidewalk sub-lane offset (-44..-68 lep) when calm on sidewalks.
		int32_t const pass_sign = CrowdSteer::Pass_Sign(_State.IsUrbanTheater);
		int16_t raw_fx = 256;
		int16_t raw_fy = 0;
		Normalize_Dir256(target_x - a.X, target_y - a.Y, raw_fx, raw_fy);
		if (a.State == SIM_CALM && _State.IsUrbanTheater && (Grid_Flags_At(cur_cx, cur_cy) & SCELL_SIDEWALK) != 0u
			&& goal_dist > 220) {
			int32_t sdx = 0;
			int32_t sdy = 0;
			CrowdSteer::Compute_LHT_Sublane_Offset(raw_fx, raw_fy, a.SeedU, pass_sign, sdx, sdy);
			Normalize_Dir256((target_x + sdx) - a.X, (target_y + sdy) - a.Y, raw_fx, raw_fy);
		}

		// Pure-pursuit curved cornering (<= 24 deg/tick calm, <= 55 deg/tick flee).
		int16_t desired_fx = raw_fx;
		int16_t desired_fy = raw_fy;
		CrowdSteer::Steer_Heading_Rate_Limited(a.FacingX, a.FacingY, raw_fx, raw_fy, a.State == SIM_CALM, desired_fx, desired_fy);

		// 1-cell spatial hash ORCA-lite TTC avoidance (pass_sign = -1 in Tokyo!).
		int32_t steer_x = static_cast<int32_t>(desired_fx);
		int32_t steer_y = static_cast<int32_t>(desired_fy);
		for (int oy = -1; oy <= 1; ++oy) {
			for (int ox = -1; ox <= 1; ++ox) {
				int const ncx = cur_cx + ox;
				int const ncy = cur_cy + oy;
				for (int16_t j = _ActorHash.Head[CrowdSteer::SpatialHash<MAX_SIM_ACTORS, 128>::Hash_Cell(ncx, ncy)]; j >= 0; j = _ActorHash.Next[j]) {
					if (j == actor_idx || _ActorHash.CellX[j] != ncx || _ActorHash.CellY[j] != ncy) {
						continue;
					}
					SimActor const & other = _State.Actors[j];
					CrowdSteer::Accumulate_Orca_Lite_Avoidance(
						a.X, a.Y, a.Vx, a.Vy, desired_fx, desired_fy,
						other.X, other.Y, other.Vx, other.Vy, other.FacingX, other.FacingY,
						pass_sign, steer_x, steer_y);
				}
			}
		}

		// Smooth sidestepping around non-crusher ambient civilian cars (3D Z-aware).
		for (int c = 0; c < _TickAmbientCarCount; ++c) {
			AmbientCarSample const & car = _TickAmbientCars[c];
			if (!CrowdSteer::Is_Crusher_Z_Aligned(a.Z, car.Z)) {
				continue;
			}
			int16_t sfx = 0, sfy = 0;
			if (CrowdSteer::Compute_Ambient_Car_Sidestep(a.X, a.Y, car.X, car.Y, car.Fx, car.Fy, pass_sign, sfx, sfy)) {
				steer_x += static_cast<int32_t>(sfx) * 2;
				steer_y += static_cast<int32_t>(sfy) * 2;
			}
		}

		int16_t move_fx = desired_fx;
		int16_t move_fy = desired_fy;
		if (steer_x != static_cast<int32_t>(desired_fx) || steer_y != static_cast<int32_t>(desired_fy)) {
			Normalize_Dir256(steer_x, steer_y, move_fx, move_fy);
		}
		a.FacingX = move_fx;
		a.FacingY = move_fy;

		bool const brisk = rain_1024 > 120;
		bool const on_crosswalk = (a.State == SIM_CALM) && ((Grid_Flags_At(cur_cx, cur_cy) & SCELL_CROSSWALK) != 0u);
		int const base_spd = (a.State == SIM_FLEE)
			? (full_storm ? ION_FLEE_LEPTONS_PER_TICK : FLEE_LEPTONS_PER_TICK)
			: (brisk ? RAIN_LEPTONS_PER_TICK : WALK_LEPTONS_PER_TICK);
		int const spd = CrowdSteer::Apply_Crosswalk_Surge_Speed(base_spd, on_crosswalk);
		int32_t const nx = a.X + (static_cast<int32_t>(move_fx) * spd) / 256;
		int32_t const ny = a.Y + (static_cast<int32_t>(move_fy) * spd) / 256;
		int const nxt_cx = nx / LEPTONS_PER_CELL;
		int const nxt_cy = ny / LEPTONS_PER_CELL;

		if (a.State == SIM_CALM && (cur_cx != nxt_cx || cur_cy != nxt_cy)) {
			bool const rail_wait = Check_Rail_Crossing_Wait_Sim(cur_cx, cur_cy, nxt_cx, nxt_cy);
			bool const road_wait = !rail_wait
				&& ((Grid_Flags_At(cur_cx, cur_cy) & SCELL_ROAD) == 0u)
				&& Check_Crosswalk_Wait_Sim(a, nxt_cx, nxt_cy, rain_1024);
			if (rail_wait || road_wait) {
				int queue_rank = 0;
				for (SimActor const & other : _State.Actors) {
					if (&other != &a && other.State == SIM_CROSSWALK_WAIT
						&& std::abs(other.X - a.X) <= 384 && std::abs(other.Y - a.Y) <= 384) {
						++queue_rank;
					}
				}
				int32_t qdx = 0;
				int32_t qdy = 0;
				Compute_Crosswalk_Queue_Offset_Int(a.FacingX, a.FacingY, a.SeedU, queue_rank, qdx, qdy);
				int32_t const qx = std::clamp(a.X + qdx, 256, (MAP_CELL_W - 2) * LEPTONS_PER_CELL);
				int32_t const qy = std::clamp(a.Y + qdy, 256, (MAP_CELL_H - 2) * LEPTONS_PER_CELL);
				if (Can_Step_Sim(a.X, a.Y, qx, qy, true, agent_mask)) {
					a.X = qx;
					a.Y = qy;
					a.Z = Ground_Z_At(a.X, a.Y);
				}
				a.ThreatX = nxt_cx * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
				a.ThreatY = nxt_cy * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
				if (rail_wait) {
					a.Flags |= AFLAG_RAIL_WAIT;
					a.GlanceCellX = static_cast<int16_t>(nxt_cx);
					a.GlanceCellY = static_cast<int16_t>(nxt_cy);
				} else {
					a.Flags &= static_cast<uint8_t>(~AFLAG_RAIL_WAIT);
				}
				a.State = SIM_CROSSWALK_WAIT;
				a.StateTicks = 0u;
				a.Vx = 0;
				a.Vy = 0;
				return;
			}
		}

		int const base_walk_step = a.Role == SROLE_CIVILIAN ? Walk_Stride_Step(brisk) : 5200;
		int const walk_step = on_crosswalk ? ((base_walk_step * CrowdSteer::CROSSWALK_SURGE_PCT + 50) / 100) : base_walk_step;
		if (Can_Step_Sim(a.X, a.Y, nx, ny, false, agent_mask)) {
			a.X = nx;
			a.Y = ny;
			a.Z = Ground_Z_At(a.X, a.Y);
			a.BoxedTicks = 0u;
			a.StrideAccum = static_cast<uint16_t>(a.StrideAccum + (a.State == SIM_FLEE ? 9400 : walk_step));
		} else {
			// Slide along passable axis or replan via UrbanWalkGraph.
			bool moved = false;
			if (nx != a.X && Can_Step_Sim(a.X, a.Y, nx, a.Y, false, agent_mask)) {
				a.X = nx;
				a.Z = Ground_Z_At(a.X, a.Y);
				moved = true;
			} else if (ny != a.Y && Can_Step_Sim(a.X, a.Y, a.X, ny, false, agent_mask)) {
				a.Y = ny;
				a.Z = Ground_Z_At(a.X, a.Y);
				moved = true;
			}
			if (moved) {
				a.BoxedTicks = 0u;
				int const slide_step = a.Role == SROLE_CIVILIAN && a.State == SIM_CALM ? walk_step : 4600;
				a.StrideAccum = static_cast<uint16_t>(a.StrideAccum + slide_step);
			} else if ((a.Flags & AFLAG_EGRESSING_BASE) != 0u) {
				// Rule S2: boxed-in pedestrian inside newly formed GF_BASE_CORE fades smoothly after 60 ticks (4 s).
				if (++a.BoxedTicks >= CrowdSteer::BOXED_EGRESS_FADE_TICKS) {
					a.ShelterBuildingID = -1;
					a.State = SIM_SHELTERING;
					a.StateTicks = 0u;
					a.StateDuration = 8u;
					return;
				}
			} else if (a.State == SIM_FLEE && a.ShelterBuildingID >= 0 && goal_dist < 224
				&& Is_At_Valid_Doorway_Sim(a.X, a.Y, a.ShelterBuildingID, 256)) {
				a.State = SIM_SHELTERING;
				a.StateTicks = 0u;
				a.StateDuration = 6u;
			} else if (Try_Plan_Actor_Waypoints(a, a.GoalX / LEPTONS_PER_CELL, a.GoalY / LEPTONS_PER_CELL, a.State == SIM_FLEE, agent_mask)) {
				// Replanned cleanly around obstacle via UrbanWalkGraph!
			} else {
				Pause_Near_Door(a);
			}
		}

		a.Vx = static_cast<int16_t>(a.X - a.PrevX);
		a.Vy = static_cast<int16_t>(a.Y - a.PrevY);

		// Synced environmental Tiberium hazard: fleeing onto raw Tiberium deals damage and can mutate.
		Cell const standing(a.X / LEPTONS_PER_CELL, a.Y / LEPTONS_PER_CELL);
		if (Map.Is_Valid(standing) && Map[standing].Overlay != OVERLAY_NONE
			&& Which_Tiberium_Type(Map[standing].Overlay) != TIBERIUM_NONE && (a.AgeTicks % 8u) == 0u) {
			a.HP = static_cast<int16_t>(std::max<int>(0, static_cast<int>(a.HP) - 10));
			if (a.HP <= 0) {
				bool const visc = Scen != nullptr && Scen->Allows_Tiberium_Lifeforms() && (Lcg_Range(_State.RngState, 0, 99) < 25);
				Kill_Actor_Sim(a, SDEATH_MELT, a.X, a.Y, -1, visc);
			}
		}
	}

	// =========================================================================
	// Presentation Helpers (Render-only: never touch _State or _State.RngState)
	// =========================================================================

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
		_MedicType = nullptr;
		_PoliceType = nullptr;
		_FireType = nullptr;
		_MaintType = nullptr;
		_UniformType = nullptr;

		InfantryTypeClass const * persona_slots[CrowdMath::TPERS_COUNT] = {};
		InfantryTypeClass const * stock_medic = nullptr;
		InfantryTypeClass const * stock_eng = nullptr;
		std::vector<InfantryTypeClass const *> tokyo_civs;
		std::vector<InfantryTypeClass const *> general_civs;
		for (int i = 0; i < cur_count; ++i) {
			InfantryTypeClass const * it = InfantryTypes[i];
			if (it == nullptr || it->DoControls == nullptr) {
				continue;
			}
			ShapeSet const * img = static_cast<ShapeSet const *>(it->Get_Image_Data());
			if ((img == nullptr || img->Get_Count() < 16) && !Infantry3D::Has_Model(*it)) {
				continue;
			}
			if (stock_medic == nullptr && CrowdMath::Str_Eq_NoCase(it->IniName, "MEDIC")) {
				stock_medic = it;
			}
			if (stock_eng == nullptr && CrowdMath::Str_Eq_NoCase(it->IniName, "ENGINEER")) {
				stock_eng = it;
			}
			if (_UniformType == nullptr && CrowdMath::Str_Eq_NoCase(it->IniName, "CTECH")) {
				_UniformType = it;
			}
			if (!it->IsCivilian) {
				continue;
			}
			WeaponDataStruct const * primary = it->Get_Weapon(0);
			if (primary != nullptr && primary->Weapon != nullptr) {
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
			_PoliceType = (persona_slots[CrowdMath::TPERS_POLICE] != nullptr) ? persona_slots[CrowdMath::TPERS_POLICE] : _UniformType;
			_FireType = (persona_slots[CrowdMath::TPERS_FIREFIGHTER] != nullptr) ? persona_slots[CrowdMath::TPERS_FIREFIGHTER] : _UniformType;
			_MedicType = (persona_slots[CrowdMath::TPERS_PARAMEDIC] != nullptr) ? persona_slots[CrowdMath::TPERS_PARAMEDIC] : stock_medic;
			_MaintType = (persona_slots[CrowdMath::TPERS_MAINTENANCE] != nullptr) ? persona_slots[CrowdMath::TPERS_MAINTENANCE] : (stock_eng != nullptr ? stock_eng : _UniformType);
		} else if (!general_civs.empty()) {
			_CivTypes = std::move(general_civs);
			_MedicType = stock_medic;
			_PoliceType = _UniformType;
			_FireType = _UniformType;
			_MaintType = (stock_eng != nullptr) ? stock_eng : _UniformType;
		} else {
			_CivTypes = std::move(tokyo_civs);
			_MedicType = stock_medic;
		}
		if (_UniformType == nullptr && !_CivTypes.empty()) {
			_UniformType = _CivTypes[0];
		}
		if (_PoliceType == nullptr) {
			_PoliceType = _UniformType;
		}
		if (_FireType == nullptr) {
			_FireType = _UniformType;
		}
		if (_MedicType == nullptr) {
			_MedicType = _UniformType;
		}
		if (_MaintType == nullptr) {
			_MaintType = _UniformType;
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


	float Drawn_Stride_Step(SimActor const & a, bool civilian)
	{
		if (civilian && a.State == SIM_CALM && a.Role == SROLE_CIVILIAN) {
			return static_cast<float>(Walk_Stride_Step(IonStormClass::Sim_Rain_Level() > 120));
		}
		return (a.State == SIM_FLEE || a.State == SIM_BURNING) ? 9400.0f : 5200.0f;
	}


	SimActor Drawn_Actor(int slot, float alpha)
	{
		SimActor a = _State.Actors[slot];
		auto & curb = _Crossings[slot];
		double const now = RenderInterp::Game_Seconds();
		if (a.State == SIM_CROSSWALK_WAIT) {
			curb = { a.SeedU, now, double(a.X), double(a.Y), double(a.Z), double(a.StrideAccum) };
		} else {
			double const share = curb.Share(a.SeedU, now, a.State == SIM_CALM && a.StateTicks == 0u);
			if (share < 1.0) {
				auto const along = [share](double from, int32_t to) { return int32_t(std::lround(std::lerp(from, double(to), share))); };
				a.PrevX = along(curb.X, a.PrevX);
				a.PrevY = along(curb.Y, a.PrevY);
				a.PrevZ = along(curb.Z, a.PrevZ);
				a.X = along(curb.X, a.X);
				a.Y = along(curb.Y, a.Y);
				a.Z = along(curb.Z, a.Z);
				if (share == 0.0 || a.StrideAccum == uint16_t(curb.Stride)) {
					a.State = SIM_CROSSWALK_WAIT;
					a.StrideAccum = uint16_t(curb.Stride);
				} else {
					a.StrideAccum = curb.Drawn_Stride(a.StrideAccum, Drawn_Stride_Step(a, true), alpha, share);
				}
			}
		}
		return a;
	}


	Coord Interpolated_Coord(SimActor const & a, float alpha)
	{
		float const t = std::clamp(alpha, 0.0f, 1.0f);
		int32_t const ix = a.PrevX + static_cast<int32_t>(std::lround(static_cast<float>(a.X - a.PrevX) * t));
		int32_t const iy = a.PrevY + static_cast<int32_t>(std::lround(static_cast<float>(a.Y - a.PrevY) * t));
		int32_t const iz = a.PrevZ + static_cast<int32_t>(std::lround(static_cast<float>(a.Z - a.PrevZ) * t));
		return Coord(ix, iy, iz);
	}

	int Pick_Facing_Slot(int16_t fx, int16_t fy)
	{
		if (fx == 0 && fy == 0) {
			return 0;
		}
		DirType const dir = ::Direction(Coord(0, 0, 0), Coord(fx, fy, 0));
		int const d32 = std::clamp(static_cast<int>(dir.As_Dir32()), 0, 31);
		return InfantryClass::HumanShape[d32];
	}

	/// What an actor does, and how much of it is over where it is an action that ends (else below 0).
	DoType Select_Action(InfantryTypeClass const * it, SimActor const & a, float alpha, float & anim_progress)
	{
		DoType doit = DO_WALK;
		anim_progress = -1.0f;
		int const sub_permille = std::clamp(static_cast<int>(alpha * 1000.0f), 0, 999);

		if (a.State == SIM_WOUNDED) {
			// Fix upright SIM_WOUNDED (C-02): sample DO_GUN_DEATH held collapsed at 0.85..0.98 (pelZ=2.1).
			CrowdSchedule::ClipPick const pick = CrowdSchedule::Select_Wounded_Clip(
				a.StateTicks, it->DoControls[DO_GUN_DEATH].Count, it->DoControls[DO_PRONE].Count);
			doit = static_cast<DoType>(pick.ActionDo);
			anim_progress = (pick.ProgressPermille >= 0) ? (static_cast<float>(pick.ProgressPermille) * 0.001f) : -1.0f;
		} else if (a.State == SIM_STARTLED) {
			doit = DO_STAND_READY;
		} else if (a.State == SIM_CREW_WORK && a.X == a.PrevX && a.Y == a.PrevY) {
			// Unfreeze all bespoke TK*.TSA emergency crew DO_IDLE1/DO_IDLE2 animations (C-02).
			CrowdSchedule::ClipPick const pick = CrowdSchedule::Select_Crew_Work_Clip(
				a.Role, a.SeedU, a.StateTicks, sub_permille,
				it->DoControls[DO_IDLE1].Count, it->DoControls[DO_IDLE2].Count,
				a.CrewEmphasis != 0u);
			doit = static_cast<DoType>(pick.ActionDo);
			if (it->DoControls[doit].Count == 0) {
				doit = DO_STAND_READY;
				anim_progress = -1.0f;
			} else {
				anim_progress = (pick.ProgressPermille >= 0) ? (static_cast<float>(pick.ProgressPermille) * 0.001f) : -1.0f;
			}
		} else if (a.State == SIM_CROSSWALK_WAIT || (a.State == SIM_CALM && a.StateTicks > 0u)) {
			doit = DO_STAND_READY;
			if (a.Role == SROLE_CIVILIAN && (a.Flags & (AFLAG_POI_DWELL | AFLAG_SHISA_KANKO)) != 0u) {
				// Timed POI micro-state / TKCIV7 shisa kanko (EI1) clip playback using strictly
				// monotonic forward elapsed ticks (StateDuration - StateTicks, NEVER countdown StateTicks!).
				uint16_t const elapsed_ticks = CrowdSchedule::Compute_Elapsed_Dwell_Ticks(a.StateDuration, a.StateTicks);
				CrowdSchedule::ClipPick const pick = CrowdSchedule::Select_Poi_Clip(
					a.PoiKind, a.ArchetypeIdx, a.SeedU, elapsed_ticks, sub_permille,
					it->DoControls[DO_IDLE1].Count, it->DoControls[DO_IDLE2].Count,
					(a.Flags & AFLAG_SHISA_KANKO) != 0u);
				doit = static_cast<DoType>(pick.ActionDo);
				if (it->DoControls[doit].Count == 0) {
					doit = DO_STAND_READY;
					anim_progress = -1.0f;
				} else {
					anim_progress = (pick.ProgressPermille >= 0) ? (static_cast<float>(pick.ProgressPermille) * 0.001f) : -1.0f;
				}
			} else if (a.Role == SROLE_CIVILIAN && (a.Flags & AFLAG_UMBRELLA) == 0u) {
				auto const idle = CrowdMath::Idle_Clip(a.SeedU, RenderInterp::Seen_Seconds(),
					it->DoControls[DO_IDLE1].Count, it->DoControls[DO_IDLE2].Count, anim_progress);
				if (idle == CrowdMath::Idle::First) doit = DO_IDLE1;
				if (idle == CrowdMath::Idle::Second) doit = DO_IDLE2;
			}
		} else if (a.State == SIM_DYING || a.State == SIM_CORPSE) {
			if (a.Death == SDEATH_BURN && it->DoControls[DO_FIRE_DEATH].Count > 0) {
				doit = DO_FIRE_DEATH;
			} else if ((a.Death == SDEATH_FLING || a.Death == SDEATH_ZAP) && it->DoControls[DO_EXPLOSION_DEATH].Count > 0) {
				doit = DO_EXPLOSION_DEATH;
			} else if (it->DoControls[DO_GUN_DEATH].Count > 0) {
				doit = DO_GUN_DEATH;
			} else {
				doit = DO_PRONE;
			}
			anim_progress = (a.State == SIM_CORPSE)
				? 1.0f
				: std::clamp((static_cast<float>(a.StateTicks) + alpha) / std::max(static_cast<float>(a.StateDuration), 1.0f), 0.0f, 1.0f);
		} else if (Civilian_Run(a.State, it->IsCivilian) && it->DoControls[DO_CRAWL].Count > 0) {
			doit = DO_CRAWL;
		} else {
			doit = (it->DoControls[DO_WALK].Count > 0) ? DO_WALK : DO_STAND_READY;
		}
		return doit;
	}

	/// How often he has gone through the clip he walks by, its whole turns left out.
	float Stride_Cycles(InfantryTypeClass const * it, SimActor const & a, float alpha)
	{
		float const stride_step = Drawn_Stride_Step(a, it->IsCivilian);
		return std::max(0.0f, (static_cast<float>(a.StrideAccum) + stride_step * alpha) / 65536.0f);
	}

	int Select_Sprite_Frame(InfantryTypeClass const * it, ShapeSet const * shapefile, InfantryFrames::Table const * in_betweens, SimActor const & a, float alpha)
	{
		int const half_frames = std::max(1, shapefile->Get_Count() / 2);
		float anim_progress = -1.0f;
		DoType const doit = Select_Action(it, a, alpha, anim_progress);

		DoInfoStruct const & seq = it->DoControls[doit];
		int const count = std::max(1, static_cast<int>(seq.Count));
		float stage_f = 0.0f;
		if (anim_progress >= 0.0f) {
			stage_f = std::clamp(anim_progress, 0.0f, 0.9999f) * static_cast<float>(count);
		} else if (count > 1) {
			stage_f = std::fmod(Stride_Cycles(it, a, alpha) * static_cast<float>(count), static_cast<float>(count));
		}
		int const stage = std::clamp(static_cast<int>(std::floor(stage_f)), 0, count - 1);
		float const sub_frac = std::clamp(stage_f - static_cast<float>(stage), 0.0f, 0.9999f);
		int const slot = (seq.Jump > 0) ? Pick_Facing_Slot(a.FacingX, a.FacingY) : 0;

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

	void Queue_Sim_Accessory_From_Sprite(
		SimActor const & a, Coord const & ground, Point2D const & pp, Point2D const & gp,
		float alpha, float fade, bool use_hd_umbrella)
	{
		bool const want_stain = (a.State == SIM_CORPSE) && (a.Death == SDEATH_SQUISH || a.Death == SDEATH_MELT);
		bool const want_burn = (a.State == SIM_BURNING) || (a.State == SIM_DYING && a.Death == SDEATH_BURN);
		bool const want_umbrella = ((a.Flags & AFLAG_UMBRELLA) != 0u)
			&& (a.State == SIM_CALM || a.State == SIM_CROSSWALK_WAIT);
		if (!want_stain && !want_burn && !want_umbrella) {
			return;
		}
		if (_PendingAccessoryCount >= MAX_SIM_ACTORS) {
			return;
		}
		PendingSimAccessory & pa = _PendingAccessories[_PendingAccessoryCount++];
		pa.Kind = want_stain ? 0u : (want_burn ? 1u : 2u);
		pa.Death = a.Death;
		pa.UseHdUmbrella = use_hd_umbrella;
		pa.StaticStance = (a.State == SIM_CROSSWALK_WAIT) || (a.State == SIM_CALM && a.StateTicks > 0u);
		pa.Sx = static_cast<float>(pp.X);
		pa.Sy = static_cast<float>(pp.Y);
		pa.Gx = static_cast<float>(gp.X);
		pa.Gy = static_cast<float>(gp.Y);
		pa.GroundZ = Ground_Shadow_Depth(ground, pa.Gx, pa.Gy);
		pa.SeedF = CrowdMath::Hash_Float(a.SeedU ^ 0x51A7u);
		pa.AgeNorm = std::clamp((static_cast<float>(a.AgeTicks) + alpha) / std::max(static_cast<float>(a.LifeTicks), 1.0f), 0.0f, 1.0f);
		pa.FadeAlpha = fade;
		pa.FacingX = static_cast<float>(a.FacingX) / 256.0f;
		pa.FacingY = static_cast<float>(a.FacingY) / 256.0f;
		pa.StridePhaseRad = ((static_cast<float>(a.StrideAccum) + Drawn_Stride_Step(a, true) * alpha) / 65536.0f) * CrowdMath::TWO_PI;
		pa.HeightPx = 15.2f + 1.8f * CrowdMath::Hash_Float(a.SeedU ^ 0x33u);
	}

	void Emit_Pending_Sim_Accessory(PendingSimAccessory const & pa, DaylightLookType const & look, float now_s, float zoom)
	{
		if (pa.Kind == 0u) {
			float const radius = (pa.Death == SDEATH_SQUISH) ? 5.2f : 6.4f;
			float const len = std::max(std::hypot(pa.FacingX, pa.FacingY), 0.01f);
			float const ux = pa.FacingX / len;
			float const uy = pa.FacingY / len;
			float const nx = -uy;
			float const ny = ux;
			float const qx[4] = {
				pa.Gx + (-nx - ux) * radius, pa.Gx + (nx - ux) * radius,
				pa.Gx + (nx + ux) * radius,  pa.Gx + (-nx + ux) * radius
			};
			float const qy[4] = {
				pa.Gy + (-ny - uy) * radius * 0.65f, pa.Gy + (ny - uy) * radius * 0.65f,
				pa.Gy + (ny + uy) * radius * 0.65f,  pa.Gy + (-ny + uy) * radius * 0.65f
			};
			static constexpr float LX[4] = { -1.0f, 1.0f, 1.0f, -1.0f };
			static constexpr float LY[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
			float const qz[4] = { pa.GroundZ, pa.GroundZ, pa.GroundZ, pa.GroundZ };

			GpuCfxShape cs;
			cs.List = GPU_CFX_GROUND;
			cs.Blend = GPU_CFX_ALPHA;
			cs.Kind = GPU_CFX_CROWD;
			cs.Seed = pa.SeedF;
			cs.Age = pa.AgeNorm;
			cs.Time = now_s;
			cs.R = 0.30f;
			cs.G = 0.25f;
			cs.B = 0.25f;
			cs.A = 0.90f;
			cs.P[0] = radius * 2.0f;
			cs.P[1] = 0.0f;
			cs.P[2] = 2.0f;
			cs.P[3] = (pa.Death == SDEATH_SQUISH) ? 5.0f : 4.0f;
			cs.P[4] = 0.0f;
			GpuCfx_Quad(cs, qx, qy, LX, LY, qz);
			++_FrameAccessories;
			return;
		}

		bool const want_burn = (pa.Kind == 1u);
		float const screen_dx = pa.FacingX - pa.FacingY;
		float const screen_dy = pa.FacingX + pa.FacingY;
		float const screen_len = std::max(std::hypot(screen_dx, screen_dy), 1.0e-3f);
		float const tilt_x = std::clamp(screen_dx / screen_len, -1.0f, 1.0f);
		float const tilt_y = std::clamp(screen_dy / screen_len, -1.0f, 1.0f);
		float const stride_bob = pa.StaticStance ? 0.0f : (std::sin(pa.StridePhaseRad * 2.0f) * 0.45f);
		float const night_dim = 1.0f - 0.28f * look.Moon;
		float const h = want_burn ? (pa.HeightPx * 1.25f) : (pa.HeightPx * 1.50f);
		float const half_w = want_burn ? (h * 0.48f) : (h * 0.45f);
		bool const classic_8bit = !want_burn && !pa.UseHdUmbrella;
		float const draw_x = classic_8bit ? std::floor(pa.Sx + 0.5f) : pa.Sx;
		float const base_y = want_burn ? (pa.Sy + 2.0f)
			: (classic_8bit ? std::floor(pa.Sy - 1.0f + stride_bob + 0.5f) : (pa.Sy - 1.0f + stride_bob));
		float const depth_bias = want_burn ? 13.0f : 15.0f;

		GpuCfxShape ov;
		ov.List = GPU_CFX_WORLD;
		ov.Blend = GPU_CFX_ALPHA;
		ov.Kind = GPU_CFX_CROWD;
		ov.Seed = pa.SeedF;
		ov.Age = 0.0f;
		ov.Time = now_s;
		ov.R = night_dim;
		ov.G = night_dim;
		ov.B = night_dim;
		ov.A = CrowdMath::Crowd_Alpha(pa.FadeAlpha, 1.0f, zoom);
		ov.P[0] = h;
		ov.P[1] = want_burn ? 0.0f : tilt_y;
		ov.P[2] = 3.0f;
		ov.P[3] = CrowdMath::Accessory_Style_Param(want_burn, pa.UseHdUmbrella);
		ov.P[4] = tilt_x;
		GpuCfx_Upright(ov, draw_x, base_y, half_w, h, pa.GroundZ - depth_bias);
		++_FrameAccessories;
	}

	void Submit_Sim_Sprite(int slot_idx, SimActor const & a, Rect const & cliprect, float alpha)
	{
		if (_CivTypes.empty() || LogicalSurface == nullptr) {
			return;
		}
		Coord const pos = Interpolated_Coord(a, alpha);
		Coord const ground(pos.X, pos.Y, Ground_Z_At(pos.X, pos.Y));
		if (!Is_Locally_Visible(ground)) {
			return;
		}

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
		if (a.State == SIM_CORPSE && (a.Death == SDEATH_SQUISH || a.Death == SDEATH_MELT)) {
			Queue_Sim_Accessory_From_Sprite(a, ground, pp, gp, alpha, 1.0f, false);
			return;
		}
		if (a.State != SIM_CORPSE) {
			++_LastInViewCount;
		}

		InfantryTypeClass const * it = _CivTypes[a.ArchetypeIdx % _CivTypes.size()];
		if (a.Role == SROLE_PARAMEDIC && _MedicType != nullptr) {
			it = _MedicType;
		} else if (a.Role == SROLE_FIREFIGHTER && _FireType != nullptr) {
			it = _FireType;
		} else if (a.Role == SROLE_POLICE && _PoliceType != nullptr) {
			it = _PoliceType;
		} else if (a.Role == SROLE_MAINTENANCE && _MaintType != nullptr) {
			it = _MaintType;
		}

		Cell const cell_id = ground.As_Cell();
		if (!Map.Is_Valid(cell_id)) {
			return;
		}
		CellClass const & cell = Map[cell_id];

		int scheme_idx = _CivSchemes[a.ColorSlot % CivilianPaint::COLOURS];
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

		float fade = CrowdMath::Smoothstep(0.0f, 5.0f, static_cast<float>(a.AgeTicks) + alpha);
		if (a.State == SIM_SHELTERING) {
			fade = 1.0f - CrowdMath::Smoothstep(0.0f, std::max(static_cast<float>(a.StateDuration), 1.0f), static_cast<float>(a.StateTicks) + alpha);
		} else if (a.State == SIM_CORPSE) {
			fade = 1.0f - CrowdMath::Smoothstep(0.68f, 1.0f, (static_cast<float>(a.AgeTicks) + alpha) / std::max(static_cast<float>(a.LifeTicks), 1.0f));
		}
		if (fade <= 0.04f) {
			return;
		}

		bool const holding_umb = ((a.Flags & AFLAG_UMBRELLA) != 0u)
			&& (a.State == SIM_CALM || a.State == SIM_CROSSWALK_WAIT);

		Infantry3D::Passerby who;
		float progress = -1.0f;
		double const along = std::clamp(alpha, 0.0f, 1.0f);
		who.Type = it;
		who.Colours = converter;
		who.ID = a.SeedU;
		who.GoesX = double(a.X - a.PrevX) / CELL_LEPTON_W;
		who.GoesY = double(a.Y - a.PrevY) / CELL_LEPTON_H;
		who.X = double(a.PrevX) / CELL_LEPTON_W + who.GoesX * along;
		who.Y = double(a.PrevY) / CELL_LEPTON_H + who.GoesY * along;
		who.Z = pos.Z;
		who.GroundZ = ground.Z;
		who.FacingX = a.FacingX;
		who.FacingY = a.FacingY;
		who.Doing = Select_Action(it, a, alpha, progress);
		who.Done = progress;
		who.Cycles = Stride_Cycles(it, a, alpha);
		who.Brightness = brightness;
		who.Shown = fade;
		who.HoldingUmbrella = holding_umb;
		who.SlotIndex = slot_idx;
		if (a.GlanceCellX >= 0 && a.GlanceCellY >= 0) {
			int32_t const gx = a.GlanceCellX * LEPTONS_PER_CELL + 128;
			int32_t const gy = a.GlanceCellY * LEPTONS_PER_CELL + 128;
			Coord const glance_coord(gx, gy, Ground_Z_At(gx, gy));
			// Rule S1/S5: gate directional head-glance targets on local visibility and non-hidden stealth state
			// so visible pedestrians never stare into shroud/fog or track cloaked enemy units.
			bool const close_poi = ((a.Flags & (AFLAG_POI_DWELL | AFLAG_SHISA_KANKO)) != 0u)
				&& std::abs(gx - pos.X) <= 2 * LEPTONS_PER_CELL
				&& std::abs(gy - pos.Y) <= 2 * LEPTONS_PER_CELL;
			bool glance_ok = close_poi || Is_Locally_Visible(glance_coord);
			if (glance_ok && !close_poi) {
				Cell const gcell(a.GlanceCellX, a.GlanceCellY);
				if (Map.Is_Valid(gcell)) {
					ObjectClass const * occ = Map[gcell].Cell_Occupier();
					bool has_hidden_techno = false;
					bool has_visible_techno = false;
					while (occ != nullptr) {
						RTTIType const r = static_cast<RTTIType>(occ->What_Am_I());
						if (r == RTTI_UNIT || r == RTTI_INFANTRY || r == RTTI_BUILDING) {
							if (occ->Visual_Character() == VISUAL_HIDDEN) {
								has_hidden_techno = true;
							} else {
								has_visible_techno = true;
							}
						}
						occ = occ->Next;
					}
					if (has_hidden_techno && !has_visible_techno) {
						glance_ok = false;
					}
				}
			}
			if (glance_ok) {
				double const gdx = double(gx - pos.X);
				double const gdy = double(gy - pos.Y);
				if (gdx * gdx + gdy * gdy > 64.0) {
					double const body_yaw = std::atan2(-double(a.FacingY), double(a.FacingX));
					double const target_yaw = std::atan2(-gdy, gdx);
					double const rel = std::remainder(target_yaw - body_yaw, CrowdMath::TWO_PI);
					who.HasGlance = true;
					who.GlanceRad = std::clamp(static_cast<float>(rel), -0.65f, 0.65f);
				}
			}
		}
		if (a.State == SIM_STARTLED) {
			// 0.35 s startled upper-chest recoil (+10 deg) peaking cleanly and easing back.
			float const u = std::clamp((static_cast<float>(a.StateTicks) + alpha) / 5.25f, 0.0f, 1.0f);
			who.StartleRecoil = std::sin(u * 3.14159265f);
		}
		if (Infantry3D::Draw_Passerby(who)) {
			++_FrameSprites;
			++_FrameHdSprites;
			Queue_Sim_Accessory_From_Sprite(a, ground, pp, gp, alpha, fade, true);
			return;
		}

		int const wearer_id = static_cast<int>(a.SeedU & 0x7FFFFFFFu);
		Tc32WearerScope const wearer(wearer_id);
		InfantryFrames::Table const * in_betweens = nullptr;
		ShapeSet const * hd_sheet = Infantry_Visual_Sheet(*it, wearer_id, &in_betweens);
		ShapeSet const * shapefile = (hd_sheet != nullptr) ? hd_sheet : static_cast<ShapeSet const *>(it->Get_Image_Data());
		if (shapefile == nullptr || shapefile->Get_Count() < 2) {
			return;
		}
		int const shapenum = Select_Sprite_Frame(it, shapefile, in_betweens, a, alpha);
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
		bool const proj_shadow = (pos.Z - ground.Z <= 2);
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
		Queue_Sim_Accessory_From_Sprite(a, ground, pp, gp, alpha, fade, Tc32_Is_Shown() && hd_sheet != nullptr);
	}

	void Submit_Sim_Accessory(SimActor const & a, DaylightLookType const & look, float alpha, float now_s, float zoom)
	{
		bool const want_stain = (a.State == SIM_CORPSE) && (a.Death == SDEATH_SQUISH || a.Death == SDEATH_MELT);
		bool const want_burn = (a.State == SIM_BURNING) || (a.State == SIM_DYING && a.Death == SDEATH_BURN);
		bool const want_umbrella = ((a.Flags & AFLAG_UMBRELLA) != 0u)
			&& (a.State == SIM_CALM || a.State == SIM_CROSSWALK_WAIT);
		if (!want_stain && !want_burn && !want_umbrella) {
			return;
		}

		Coord const pos = Interpolated_Coord(a, alpha);
		Coord const ground(pos.X, pos.Y, Ground_Z_At(pos.X, pos.Y));
		if (!Is_Locally_Visible(ground)) {
			return;
		}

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
		float const seed_f = CrowdMath::Hash_Float(a.SeedU ^ 0x51A7u);

		if (want_stain) {
			float const age_norm = std::clamp((static_cast<float>(a.AgeTicks) + alpha) / std::max(static_cast<float>(a.LifeTicks), 1.0f), 0.0f, 1.0f);
			float const radius = (a.Death == SDEATH_SQUISH) ? 5.2f : 6.4f;
			float const fx = static_cast<float>(a.FacingX) / 256.0f;
			float const fy = static_cast<float>(a.FacingY) / 256.0f;
			float const len = std::max(std::hypot(fx, fy), 0.01f);
			float const ux = fx / len;
			float const uy = fy / len;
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
			cs.Seed = seed_f;
			cs.Age = age_norm;
			cs.Time = now_s;
			cs.R = 0.30f;
			cs.G = 0.25f;
			cs.B = 0.25f;
			cs.A = 0.90f;
			cs.P[0] = radius * 2.0f;
			cs.P[1] = 0.0f;
			cs.P[2] = 2.0f;
			cs.P[3] = (a.Death == SDEATH_SQUISH) ? 5.0f : 4.0f;
			cs.P[4] = 0.0f;
			GpuCfx_Quad(cs, qx, qy, LX, LY, qz);
			++_FrameAccessories;
			return;
		}

		bool use_hd_umbrella = false;
		if (want_umbrella && !want_burn && Tc32_Is_Shown() && !_CivTypes.empty()) {
			InfantryTypeClass const * it = _CivTypes[a.ArchetypeIdx % _CivTypes.size()];
			if (it != nullptr) {
				int const wearer_id = static_cast<int>(a.SeedU & 0x7FFFFFFFu);
				Tc32WearerScope const wearer(wearer_id);
				use_hd_umbrella = Infantry3D::Has_Model(*it) || Infantry_Visual_Sheet(*it, wearer_id, nullptr) != nullptr;
			}
		}

		float const fx = static_cast<float>(a.FacingX) / 256.0f;
		float const fy = static_cast<float>(a.FacingY) / 256.0f;
		float const screen_dx = fx - fy;
		float const screen_dy = fx + fy;
		float const screen_len = std::max(std::hypot(screen_dx, screen_dy), 1.0e-3f);
		float const tilt_x = std::clamp(screen_dx / screen_len, -1.0f, 1.0f);
		float const tilt_y = std::clamp(screen_dy / screen_len, -1.0f, 1.0f);
		float const phase_rad = ((static_cast<float>(a.StrideAccum) + Drawn_Stride_Step(a, true) * alpha) / 65536.0f) * CrowdMath::TWO_PI;
		bool const static_stance = (a.State == SIM_CROSSWALK_WAIT) || (a.State == SIM_CALM && a.StateTicks > 0u);
		float const stride_bob = static_stance ? 0.0f : (std::sin(phase_rad * 2.0f) * 0.45f);
		float const height_px = 15.2f + 1.8f * CrowdMath::Hash_Float(a.SeedU ^ 0x33u);
		float const night_dim = 1.0f - 0.28f * look.Moon;
		float const h = want_burn ? (height_px * 1.25f) : (height_px * 1.50f);
		float const half_w = want_burn ? (h * 0.48f) : (h * 0.45f);
		bool const classic_8bit = !want_burn && !use_hd_umbrella;
		float const draw_x = classic_8bit ? std::floor(sx + 0.5f) : sx;
		float const base_y = want_burn ? (sy + 2.0f)
			: (classic_8bit ? std::floor(sy - 1.0f + stride_bob + 0.5f) : (sy - 1.0f + stride_bob));
		float const depth_bias = want_burn ? 13.0f : 15.0f;

		GpuCfxShape ov;
		ov.List = GPU_CFX_WORLD;
		ov.Blend = GPU_CFX_ALPHA;
		ov.Kind = GPU_CFX_CROWD;
		ov.Seed = seed_f;
		ov.Age = 0.0f;
		ov.Time = now_s;
		ov.R = night_dim;
		ov.G = night_dim;
		ov.B = night_dim;
		ov.A = CrowdMath::Crowd_Alpha(CrowdMath::Smoothstep(0.0f, 5.0f, static_cast<float>(a.AgeTicks) + alpha), 1.0f, zoom);
		ov.P[0] = h;
		ov.P[1] = want_burn ? 0.0f : tilt_y;
		ov.P[2] = 3.0f;
		ov.P[3] = CrowdMath::Accessory_Style_Param(want_burn, use_hd_umbrella);
		ov.P[4] = tilt_x;
		GpuCfx_Upright(ov, draw_x, base_y, half_w, h, ground_z - depth_bias);
		++_FrameAccessories;
	}

} // namespace


void SimCrowd::Reset(void)
{
	_State = DirectorState();
	_Grid = StaticGrid();
	_Crossings = {};
	_ChimeHistory = {};
	_ChimeCursor = 0u;
	_ShelterGrid.Clear();
	_ShelterByIDCount = 0u;
	_ShelterIndexBuilt = false;
	_TickShelterInbound.fill(0u);
	_TickShelterInboundTick = ~0u;
	_VisualTransitQueue = {};
	_VisualTransitHead = 0u;
	_VisualTransitTail = 0u;
	_PendingAccessoryCount = 0;
	_PendingAccessoryPicture = ~0u;
	_TickAmbientCarCount = 0;
	_TickWarnedCrossingsFallback.clear();
	_ReplansThisTick = 0;
	_CivTypes.clear();
	_HasTokyoPersonas = false;
	_MedicType = nullptr;
	_PoliceType = nullptr;
	_FireType = nullptr;
	_MaintType = nullptr;
	_UniformType = nullptr;
	_CivTypesCountSnap = -1;
	_CivTypesTheaterSnap = -2;
	_LastDeathSfxFrame = -100;
	_LastSquishSfxFrame = -100;
	_LastInViewCount = 0;
	_FrameSprites = 0;
	_FrameHdSprites = 0;
	_FrameAccessories = 0;
	_DiagFrame = -1000;
}


void SimCrowd::Init(void)
{
	Reset();
	CrowdMath::ModeOverride const mode = Effective_Crowd_Mode(
		static_cast<CrowdMath::ModeOverride>(std::clamp(IonStormClass::Sim_Crowds_Mode(), 0, 3)));
	if (!Is_Eligible_Match(mode)) {
		return;
	}

	Rebuild_Static_Map();
	if (!_Grid.Built) {
		return;
	}

	Populate_Initial_Shelters();
	if (_State.ShelterCount == 0u) {
		return;
	}

	uint32_t name_h = 2166136261u;
	if (Scen != nullptr) {
		for (char const * p = Scen->ScenarioName; *p != '\0'; ++p) {
			name_h ^= static_cast<uint32_t>(std::toupper(static_cast<unsigned char>(*p)));
			name_h *= 16777619u;
		}
	}
	_State.RngState = (static_cast<uint32_t>(Seed) ^ name_h ^ RNG_SALT);
	if (_State.RngState == 0u) {
		_State.RngState = RNG_SALT;
	}
	_State.Active = true;
	_State.Mode = static_cast<uint8_t>(mode);
	_State.IsUrbanTheater = (IonStormClass::Sim_Env() == Atmosphere::ENV_TOKYO);
	_State.TickCount = 0u;
	_State.SpawnCooldown = 0u;
	_State.VisceroidCooldown = 0u;

	bool const ion_danger = IonStormClass::Sim_Ion_Approaching();
	int const rain = IonStormClass::Sim_Rain_Level();
	int const snow = IonStormClass::Sim_Blizzard_Level();
	int const dust = IonStormClass::Sim_Dust_Level();
	int const dark = IonStormClass::Sim_Darkness();
	int const hour_min = IonStormClass::Sim_Hour_Minutes();
	int const dens_ovr = UrbanDirector::Scenario_Overrides().DensityPercent;
	int const target = Compute_Sim_Target_Cap_Urban(
		static_cast<int>(_State.ShelterCount), _State.IsUrbanTheater, hour_min, dark, rain, dust, ion_danger, mode, dens_ovr);

	int const initial_fill = std::min(target * 3 / 4, static_cast<int>(_State.ShelterCount));
	for (int i = 0; i < initial_fill; ++i) {
		if (!Spawn_From_Door(rain, snow)) {
			break;
		}
	}

	DebugString("[SIMCROWD] initialized: shelters=%d pois=%d initial_fill=%d initial_target=%d ion_danger=%d\n",
		static_cast<int>(_State.ShelterCount), static_cast<int>(_Grid.PoiCount), initial_fill, target, ion_danger ? 1 : 0);
}


void SimCrowd::Tick(void)
{
	if (!_State.Active || Scen == nullptr) {
		return;
	}
	if (!Is_Eligible_Match(static_cast<CrowdMath::ModeOverride>(_State.Mode))) {
		Reset();	// A save brings its crowd along, also one from before the crowds were kept to Tokyo.
		return;
	}
	if (!_Grid.Built) {
		Rebuild_Static_Map();
	}

	++_State.TickCount;
	_ReplansThisTick = 0;
	if (_State.VisceroidCooldown > 0u) {
		--_State.VisceroidCooldown;
	}

	if (!UrbanDirector::Is_Active()) {
		_TickWarnedCrossingsFallback.clear();
		RailTraffic::Collect_Warning_Crossings(_TickWarnedCrossingsFallback);
	}

	bool const ion_danger = IonStormClass::Sim_Ion_Approaching();
	// Pure lockstep ion-storm check (never reads mutable presentation Weather_Ion_Level()!).
	bool const full_storm = IonStormClass::Is_Ion_Storm_Active()
		|| (ion_danger && IonStormClass::Sim_Weather_System_Type() == UrbanDirectorMath::WSYS_ION);
	int const rain = IonStormClass::Sim_Rain_Level();
	int const snow = IonStormClass::Sim_Blizzard_Level();
	int const dust = IonStormClass::Sim_Dust_Level();
	int const dark = IonStormClass::Sim_Darkness();
	int const hour_min = IonStormClass::Sim_Hour_Minutes();
	int const dens_ovr = UrbanDirector::Scenario_Overrides().DensityPercent;

	if ((_State.TickCount % 15u) == 0u) {
		Refresh_Shelters_Sim(rain, snow, ion_danger);
	}
	if ((_State.TickCount % 45u) == 0u) {
		Evacuate_Tiberium_Spread_Sim();
	}

	if (ion_danger) {
		Enforce_Ion_Evacuation_Sim(full_storm);
	}

	Process_Crushers_Sim();

	// Rebuild 1-cell spatial hash once per tick for O(1) ORCA-lite TTC neighbor lookup (zero heap alloc).
	_ActorHash.Clear();
	for (int i = 0; i < MAX_SIM_ACTORS; ++i) {
		if (Is_Actor_Grounded_Live(_State.Actors[i])) {
			_ActorHash.Insert(i, _State.Actors[i].X / LEPTONS_PER_CELL, _State.Actors[i].Y / LEPTONS_PER_CELL);
		}
	}

	int live = 0;
	for (int i = 0; i < MAX_SIM_ACTORS; ++i) {
		SimActor & a = _State.Actors[i];
		if (a.State == SIM_INACTIVE) {
			continue;
		}
		Step_Actor_Sim(i, a, rain, snow, ion_danger, full_storm);
		if (a.State != SIM_INACTIVE && a.State != SIM_CORPSE) {
			++live;
		}
	}
	Resolve_Actor_Overlaps_Sim();

	int valid_shelters = 0;
	for (uint16_t i = 0u; i < _State.ShelterCount; ++i) {
		if ((_State.Shelters[i].Flags & SFLAG_VALID) != 0u) {
			++valid_shelters;
		}
	}
	int const target = Compute_Sim_Target_Cap_Urban(
		valid_shelters, _State.IsUrbanTheater, hour_min, dark, rain, dust, ion_danger,
		Effective_Crowd_Mode(static_cast<CrowdMath::ModeOverride>(_State.Mode)), dens_ovr);

	// Synchronized transit arrival waves: consume UrbanDirector arrivals deterministically in lockstep,
	// emerge 2..4 synced commuters strictly inside target cap (<= MAX_SIM_ACTORS = 96), trigger nearby
	// TKCIV7 shisa kanko (EI1), and hand off read-only visual arrival to GpuCrowds without mutating CRC!
	if (!ion_danger && UrbanDirector::Is_Active()) {
		UrbanDirectorMath::TransitArrivalEvent ev{};
		for (int ev_i = 0; ev_i < 2 && UrbanDirector::Consume_Transit_Arrival(UrbanDirectorMath::ARRIVAL_CONSUMER_SIMCROWD, ev); ++ev_i) {
			bool const is_road_transit = (ev.Kind == 2u);
			int sim_wave = 0;
			int gpu_wave = 0;
			if (is_road_transit) {
				// RoadTraffic already spawned 1..2 synced commuters via Spawn_Commuters_At; avoid double-spawning
				// and scale visual taxi/shuttle wave modestly to 1..2 instead of a full train wave.
				gpu_wave = std::clamp<int>(static_cast<int>(ev.PassengerCount), 1, 2);
			} else {
				CrowdSchedule::Compute_Transit_Wave_Counts(ev.PassengerCount, sim_wave, gpu_wave);

				int32_t const ev_lx = static_cast<int32_t>(ev.CellX) * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);
				int32_t const ev_ly = static_cast<int32_t>(ev.CellY) * LEPTONS_PER_CELL + (LEPTONS_PER_CELL / 2);

				// Find nearest valid station/hub doorway for facing-aware commuter emergence.
				SimShelter const * station_door = nullptr;
				int32_t best_d = 8 * LEPTONS_PER_CELL;
				for (uint16_t si = 0u; si < _State.ShelterCount; ++si) {
					SimShelter const & s = _State.Shelters[si];
					if ((s.Flags & SFLAG_VALID) == 0u) continue;
					int32_t const d = Dist2D_Leptons(s.DoorX - ev_lx, s.DoorY - ev_ly);
					if (d < best_d) {
						best_d = d;
						station_door = &s;
					}
				}

				int const room = std::max(0, std::min(target, MAX_SIM_ACTORS) - live);
				int const to_spawn = std::min(sim_wave, room);
				for (int k = 0; k < to_spawn; ++k) {
					int32_t sx = ev_lx;
					int32_t sy = ev_ly;
					int32_t cx = -1;
					int32_t cy = -1;
					if (station_door != nullptr) {
						sx = (station_door->DoorOutX > 0) ? station_door->DoorOutX : station_door->DoorX;
						sy = (station_door->DoorOutY > 0) ? station_door->DoorOutY : station_door->DoorY;
						cx = station_door->DoorX;
						cy = station_door->DoorY;
					} else {
						Find_Passable_Near_Sim(ev_lx + Lcg_Range(_State.RngState, -128, 128),
							ev_ly + Lcg_Range(_State.RngState, -128, 128), 2, sx, sy);
					}
					if (Spawn_Actor_At(sx, sy, false, 0, 0, rain, snow, false, -1, CrowdMath::UZONE_TRANSIT, true, cx, cy)) {
						++live;
					}
				}

				// Trigger nearby TKCIV7 station attendant shisa kanko pointing-and-calling (EI1 / DO_IDLE1).
				for (SimActor & staff : _State.Actors) {
					if (!_State.IsUrbanTheater || staff.State != SIM_CALM) continue;
					if (staff.ArchetypeIdx != static_cast<uint8_t>(CrowdMath::TPERS_STATION_STAFF)) continue;
					if (Dist2D_Leptons(staff.X - ev_lx, staff.Y - ev_ly) <= 6 * LEPTONS_PER_CELL) {
						staff.Flags |= (AFLAG_SHISA_KANKO | AFLAG_POI_DWELL);
						staff.PoiKind = CrowdSchedule::POI_PLATFORM_BOARD;
						staff.StateTicks = 45u;
						staff.StateDuration = 45u;
						staff.GlanceCellX = ev.CellX;
						staff.GlanceCellY = ev.CellY;
						Normalize_Dir256(ev_lx - staff.X, ev_ly - staff.Y, staff.FacingX, staff.FacingY);
					}
				}
			}

			// Enqueue read-only visual handoff for GpuCrowds (already sized as gpu_wave; presentation-only ring, never hashed in CRC).
			VisualTransitItem & vq = _VisualTransitQueue[_VisualTransitTail & 7u];
			vq.CellX = ev.CellX;
			vq.CellY = ev.CellY;
			vq.Passengers = gpu_wave;
			vq.Frame = static_cast<uint32_t>(std::max<long>(Frame, 0L));
			vq.Kind = ev.Kind;
			vq.Active = true;
			_VisualTransitTail = static_cast<uint8_t>((_VisualTransitTail + 1u) & 7u);
			if (_VisualTransitTail == _VisualTransitHead) {
				_VisualTransitHead = static_cast<uint8_t>((_VisualTransitHead + 1u) & 7u);
			}
		}
	}

	// Replenish calm urban streets deterministically when clear of ion danger (district-local Rule S3).
	if (!ion_danger && _State.ShelterCount > 0u) {
		if (live < std::min(target, valid_shelters * 4)) {
			if (_State.SpawnCooldown > 0u) {
				--_State.SpawnCooldown;
			} else {
				_State.SpawnCooldown = 15u;
				Spawn_From_Door(rain, snow);
			}
		}
	}

	if (Spawner_Background() && static_cast<int>(Frame) - _DiagFrame >= 60) {
		_DiagFrame = static_cast<int>(Frame);
		int total_killed = 0;
		for (int h = 0; h < MAX_HOUSES; ++h) {
			total_killed += _State.Collateral[h].Killed;
		}
		DebugString("[SIMCROWD] frame=%d live=%d crew=%d in_view=%d sprites=%d hd=%d fx=%d killed=%d incidents=%d ion=%d\n",
			static_cast<int>(Frame), live, Active_Crew_Count(), _LastInViewCount, _FrameSprites, _FrameHdSprites, _FrameAccessories,
			total_killed, static_cast<int>(_State.IncidentCount), ion_danger ? 1 : 0);
	}
}


void SimCrowd::On_Explosion(Coord const & coord, int strength, TechnoClass * source, WarheadTypeClass const * warhead)
{
	if (!_State.Active || strength <= 0 || warhead == nullptr) {
		return;
	}
	int const armor_pct = static_cast<int>(std::lround(warhead->Armor_Modifier(ARMOR_NONE) * 100.0));
	int const cell_spread_lep = static_cast<int>(std::lround(warhead->CellSpread * static_cast<double>(LEPTONS_PER_CELL)));
	int32_t const blast_r = Blast_Radius_Leptons(strength, warhead->SpreadFactor, cell_spread_lep, armor_pct);
	int32_t const panic_r = std::max<int32_t>(blast_r + 5 * LEPTONS_PER_CELL, 7 * LEPTONS_PER_CELL);
	int const killer_house = House_Index_Of(source);
	bool const combat_attacker = (source != nullptr && Is_Combat_House(source->House));
	bool const has_lof = (source != nullptr && !Is_Stealthed_Sim(source));
	Coord const lof_src = has_lof ? source->Center_Coord() : coord;

	int panicked_count = 0;
	int witnessed_count = 0;
	for (SimActor & a : _State.Actors) {
		if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE || a.State == SIM_SHELTERING) {
			continue;
		}
		if (std::abs(a.X - coord.X) > panic_r || std::abs(a.Y - coord.Y) > panic_r) {
			continue;
		}
		int32_t const dist = Dist2D_Leptons(a.X - coord.X, a.Y - coord.Y);
		if (dist <= blast_r) {
			int const dmg = Compute_Blast_Damage(dist, blast_r, strength, armor_pct);
			if (dmg > 0) {
				Apply_Damage_To_Actor(a, dmg, coord.X, coord.Y, killer_house, warhead, strength, source);
				continue;
			}
		}
		if (dist <= panic_r) {
			if (a.Role == SROLE_POLICE) {
				if (a.State == SIM_CALM || a.State == SIM_CROSSWALK_WAIT) {
					Dispatch_Beat_Cop_To_Scene(a, coord.X, coord.Y);
				}
				continue;
			}
			if (a.Role == SROLE_CIVILIAN) {
				++witnessed_count;
			}
			if (a.State == SIM_CALM || a.State == SIM_CROSSWALK_WAIT) {
				// Immediate sprint if close (< 5 cells), brief startled recoil if outer panic ring.
				Send_Actor_To_Flee(a, coord.X, coord.Y, false, has_lof, lof_src.X, lof_src.Y, dist <= 5 * LEPTONS_PER_CELL);
				++panicked_count;
			}
		}
	}
	if (combat_attacker && witnessed_count > 0) {
		Alert_Beat_Cops_At(coord.X, coord.Y, source);
	}
	if (panicked_count > 0 || (combat_attacker && witnessed_count > 0)) {
		Record_Incident(INC_COMBAT_PANIC, coord.X, coord.Y, killer_house, combat_attacker ? 4u : 2u, source);
		if (combat_attacker && killer_house >= 0) {
			TechnoClass * const safe_src = (source != nullptr && !Is_Stealthed_Sim(source)) ? source : nullptr;
			RoadTraffic::Report_Incident(INC_COMBAT_PANIC, coord, killer_house, safe_src);
		}
		if (panicked_count >= 3) {
			Emit_Event(SimCrowd::EventKind::CrowdPanic, coord);
		}
	}
}


void SimCrowd::On_Beam_Damage(Coord const & start, Coord const & end, int strength, TechnoClass * source, WarheadTypeClass const * warhead, int radius_leptons)
{
	if (!_State.Active || strength <= 0 || warhead == nullptr) {
		return;
	}
	int const armor_pct = static_cast<int>(std::lround(warhead->Armor_Modifier(ARMOR_NONE) * 100.0));
	int const eff_dmg = static_cast<int>((static_cast<int64_t>(strength) * std::max(0, armor_pct)) / 100ll);
	if (eff_dmg <= 0) {
		return;
	}
	int32_t const hit_r = std::max(radius_leptons, 128);
	uint64_t const hit_r2 = static_cast<uint64_t>(hit_r) * static_cast<uint64_t>(hit_r);
	int32_t const panic_r = 5 * LEPTONS_PER_CELL;
	uint64_t const panic_r2 = static_cast<uint64_t>(panic_r) * static_cast<uint64_t>(panic_r);
	int const killer_house = House_Index_Of(source);
	// Rule S1: never leak a cloaked/stealthed beam shooter's firing origin via LOF or knockback vector.
	bool const has_lof = (source != nullptr && !Is_Stealthed_Sim(source));
	int32_t const src_x = has_lof ? start.X : end.X;
	int32_t const src_y = has_lof ? start.Y : end.Y;

	for (SimActor & a : _State.Actors) {
		if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE || a.State == SIM_SHELTERING) {
			continue;
		}
		uint64_t const d2 = Dist_Point_To_Segment_Sq(a.X, a.Y, start.X, start.Y, end.X, end.Y);
		if (d2 <= hit_r2) {
			Apply_Damage_To_Actor(a, eff_dmg, src_x, src_y, killer_house, warhead, strength, source);
		} else if (d2 <= panic_r2 && a.State != SIM_BURNING && !Is_Crew_State(a.State)) {
			if (a.Role == SROLE_POLICE) {
				Dispatch_Beat_Cop_To_Scene(a, end.X, end.Y);
			} else {
				Send_Actor_To_Flee(a, end.X, end.Y, false, has_lof, src_x, src_y, true);
			}
		}
	}
}


void SimCrowd::On_Sonic_Cell(Coord const & coord, int strength, TechnoClass * source, WarheadTypeClass const * warhead)
{
	if (!_State.Active || strength <= 0 || warhead == nullptr) {
		return;
	}
	int const armor_pct = static_cast<int>(std::lround(warhead->Armor_Modifier(ARMOR_NONE) * 100.0));
	int const eff_dmg = static_cast<int>((static_cast<int64_t>(strength) * std::max(0, armor_pct)) / 100ll);
	if (eff_dmg <= 0) {
		return;
	}
	int const killer_house = House_Index_Of(source);
	for (SimActor & a : _State.Actors) {
		if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE || a.State == SIM_SHELTERING) {
			continue;
		}
		if (std::abs(a.X - coord.X) <= 220 && std::abs(a.Y - coord.Y) <= 220) {
			Apply_Damage_To_Actor(a, eff_dmg, coord.X, coord.Y, killer_house, warhead, strength, source);
		}
	}
}


void SimCrowd::On_Building_Destroyed(BuildingClass const * building, TechnoClass * source)
{
	if (!_State.Active || building == nullptr) {
		return;
	}
	int32_t const bid = building->Fetch_ID();
	int const killer_house = House_Index_Of(source);
	Coord const bc = building->Center_Coord();

	for (uint16_t i = 0u; i < _State.ShelterCount; ++i) {
		SimShelter & s = _State.Shelters[i];
		if (s.BuildingID != bid) {
			continue;
		}
		s.Flags &= static_cast<uint8_t>(~SFLAG_VALID);
		int const trapped = static_cast<int>(s.Sheltered);
		s.Sheltered = 0u;
		if (trapped > 0) {
			// Half perish in the collapse; up to 5 survivors burst out of the rubble in panic.
			int const casualties = (trapped + 1) / 2;
			if (killer_house >= 0 && killer_house < MAX_HOUSES) {
				_State.Collateral[killer_house].Killed = static_cast<uint16_t>(_State.Collateral[killer_house].Killed + casualties);
				_State.Collateral[killer_house].CollapseCasualties = static_cast<uint16_t>(_State.Collateral[killer_house].CollapseCasualties + casualties);
			}
			Record_Incident(INC_COLLAPSE, bc.X, bc.Y, killer_house, 10u, source);
			if (killer_house >= 0 && killer_house < MAX_HOUSES) {
				TechnoClass * const safe_src = (source != nullptr && !Is_Stealthed_Sim(source)) ? source : nullptr;
				RoadTraffic::Report_Incident(INC_COLLAPSE, bc, killer_house, safe_src);
			}
			Play_Local_Sfx(bc, false, static_cast<uint32_t>(bid));
			int const survivors = std::min(trapped - casualties, 5);
			int const rain = IonStormClass::Sim_Rain_Level();
			int const snow = IonStormClass::Sim_Blizzard_Level();
			int const dcx = s.DoorX / LEPTONS_PER_CELL;
			int const dcy = s.DoorY / LEPTONS_PER_CELL;
			if (Is_Unsealed_Eviction_Cell_Sim(dcx, dcy)) {
				for (int k = 0; k < survivors; ++k) {
					int32_t ox = s.DoorX + Lcg_Range(_State.RngState, -64, 64);
					int32_t oy = s.DoorY + Lcg_Range(_State.RngState, -64, 64);
					if (!Is_Unsealed_Eviction_Cell_Sim(ox / LEPTONS_PER_CELL, oy / LEPTONS_PER_CELL)) {
						ox = s.DoorX;
						oy = s.DoorY;
					}
					Spawn_Actor_At(ox, oy, true, bc.X, bc.Y, rain, snow, false, -1, static_cast<CrowdMath::UrbanZone>(s.Zone), true);
				}
			}
		}
		break;
	}
}


void SimCrowd::On_Building_Garrisoned(BuildingClass const * building, TechnoClass * occupier)
{
	if (!_State.Active || building == nullptr) {
		return;
	}
	// Rule S1: never leak cloaked buildings or stealthed occupiers via sudden crowd eviction/scatter.
	if (Is_Stealthed_Sim(building) || (occupier != nullptr && Is_Stealthed_Sim(occupier))) {
		return;
	}
	int32_t const bid = building->Fetch_ID();
	Coord const bc = building->Center_Coord();
	int const house_idx = House_Index_Of(occupier);
	bool const ion_danger = IonStormClass::Sim_Ion_Approaching();
	int const rain = IonStormClass::Sim_Rain_Level();
	int const snow = IonStormClass::Sim_Blizzard_Level();
	int flushed = 0;

	for (uint16_t i = 0u; i < _State.ShelterCount; ++i) {
		SimShelter & s = _State.Shelters[i];
		if (s.BuildingID != bid) {
			continue;
		}
		s.Flags &= static_cast<uint8_t>(~SFLAG_VALID);
		int const evict = std::min<int>(static_cast<int>(s.Sheltered), 6);
		s.Sheltered = 0u;
		if (evict > 0 && !ion_danger && Is_Unsealed_Eviction_Cell_Sim(s.DoorX / LEPTONS_PER_CELL, s.DoorY / LEPTONS_PER_CELL)) {
			for (int k = 0; k < evict; ++k) {
				int32_t ox = s.DoorX + Lcg_Range(_State.RngState, -64, 64);
				int32_t oy = s.DoorY + Lcg_Range(_State.RngState, -64, 64);
				if (!Is_Unsealed_Eviction_Cell_Sim(ox / LEPTONS_PER_CELL, oy / LEPTONS_PER_CELL)) {
					ox = s.DoorX;
					oy = s.DoorY;
				}
				if (Spawn_Actor_At(ox, oy, true, bc.X, bc.Y, rain, snow, false, -1, static_cast<CrowdMath::UrbanZone>(s.Zone), true)) {
					++flushed;
				}
			}
		}
		break;
	}

	// Also scatter nearby calm civilians right outside the freshly militarized doorway.
	int32_t const door_r = 3 * LEPTONS_PER_CELL;
	for (SimActor & a : _State.Actors) {
		if (a.Role != SROLE_CIVILIAN || (a.State != SIM_CALM && a.State != SIM_CROSSWALK_WAIT)) {
			continue;
		}
		if (std::abs(a.X - bc.X) <= door_r && std::abs(a.Y - bc.Y) <= door_r
			&& Dist2D_Leptons(a.X - bc.X, a.Y - bc.Y) <= door_r) {
			Send_Actor_To_Flee(a, bc.X, bc.Y, false);
			++flushed;
		}
	}
	if (flushed >= 2) {
		Record_Incident(INC_COMBAT_PANIC, bc.X, bc.Y, house_idx, 2u);
		Emit_Event(SimCrowd::EventKind::CrowdPanic, bc);
	}
}


void SimCrowd::On_Civilian_Attacked(Coord const & where, TechnoClass * attacker, bool fatal)
{
	if (attacker == nullptr || !Is_Combat_House(attacker->House)) {
		return;
	}
	int const killer_house = House_Index_Of(attacker);
	if (killer_house < 0 || killer_house >= MAX_HOUSES) {
		return;
	}
	IncidentKind const kind = fatal ? INC_FATALITY : INC_INJURY;
	if (_State.Active) {
		if (fatal) {
			++_State.Collateral[killer_house].Killed;
		} else {
			++_State.Collateral[killer_house].Injured;
		}
		Record_Incident(kind, where.X, where.Y, killer_house, fatal ? 7u : 5u, attacker);
		Alert_Beat_Cops_At(where.X, where.Y, attacker);
		int32_t const panic_r = 7 * LEPTONS_PER_CELL;
		for (SimActor & a : _State.Actors) {
			if (a.Role != SROLE_CIVILIAN || (a.State != SIM_CALM && a.State != SIM_CROSSWALK_WAIT)) {
				continue;
			}
			if (std::abs(a.X - where.X) <= panic_r && std::abs(a.Y - where.Y) <= panic_r
				&& Dist2D_Leptons(a.X - where.X, a.Y - where.Y) <= panic_r) {
				Send_Actor_To_Flee(a, where.X, where.Y, false);
			}
		}
	}
	TechnoClass * const safe_att = !Is_Stealthed_Sim(attacker) ? attacker : nullptr;
	RoadTraffic::Report_Incident(kind, where, killer_house, safe_att);
}


int SimCrowd::Gather_Live_Ground_Coords(int32_t * out_xy_leptons, int max_count)
{
	if (!_State.Active || out_xy_leptons == nullptr || max_count <= 0) {
		return 0;
	}
	int count = 0;
	for (SimActor const & a : _State.Actors) {
		if (count >= max_count) {
			break;
		}
		if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE || a.State == SIM_SHELTERING) {
			continue;
		}
		out_xy_leptons[count * 2] = a.X;
		out_xy_leptons[count * 2 + 1] = a.Y;
		++count;
	}
	return count;
}


bool SimCrowd::Is_Anybody_In_Cell(Cell const & cell)
{
	if (!_State.Active) {
		return false;
	}
	for (SimActor const & a : _State.Actors) {
		if (a.State != SIM_INACTIVE && a.State != SIM_DYING && a.State != SIM_CORPSE && a.State != SIM_SHELTERING
			&& a.X / LEPTONS_PER_CELL == cell.X && a.Y / LEPTONS_PER_CELL == cell.Y) {
			return true;
		}
	}
	return false;
}


void SimCrowd::Set_Event_Sink(void (*sink)(EventKind, Coord const &))
{
	_EventSink = sink;
}


void SimCrowd::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SaveStamps::Sim_Crowds) {
		if (stream.Is_Loading()) {
			Reset();
		}
		return;
	}
	bool const has_wave_c = (stream.Version() >= SaveStamps::Urban_Civilians_WaveC);
	bool const has_urban_dir = (stream.Version() >= SaveStamps::Urban_Director);
	stream.Serialize(_State.Active);
	stream.Serialize(_State.Mode);
	stream.Serialize(_State.IsUrbanTheater);
	stream.Serialize(_State.RngState);
	stream.Serialize(_State.TickCount);
	stream.Serialize(_State.SpawnCooldown);
	stream.Serialize(_State.VisceroidCooldown);
	stream.Serialize(_State.ShelterCount);
	stream.Serialize(_State.IncidentHead);
	stream.Serialize(_State.IncidentCount);
	if (_State.Active) {
		for (SimActor & a : _State.Actors) {
			stream.Serialize(a.State);
			stream.Serialize(a.Death);
			if (has_wave_c) {
				stream.Serialize(a.Role);
			} else if (stream.Is_Loading()) {
				a.Role = SROLE_CIVILIAN;
			}
			stream.Serialize(a.ArchetypeIdx);
			stream.Serialize(a.ColorSlot);
			stream.Serialize(a.Flags);
			stream.Serialize(a.HP);
			stream.Serialize(a.MaxHP);
			stream.Serialize(a.X);
			stream.Serialize(a.Y);
			stream.Serialize(a.Z);
			stream.Serialize(a.Vx);
			stream.Serialize(a.Vy);
			stream.Serialize(a.Vz);
			stream.Serialize(a.GoalX);
			stream.Serialize(a.GoalY);
			stream.Serialize(a.ThreatX);
			stream.Serialize(a.ThreatY);
			stream.Serialize(a.FacingX);
			stream.Serialize(a.FacingY);
			stream.Serialize(a.StateTicks);
			stream.Serialize(a.StateDuration);
			stream.Serialize(a.AgeTicks);
			stream.Serialize(a.LifeTicks);
			stream.Serialize(a.StrideAccum);
			stream.Serialize(a.KillerHouse);
			stream.Serialize(a.ShelterBuildingID);
			if (has_wave_c) {
				stream.Serialize(a.OwnerVehicleID);
			} else if (stream.Is_Loading()) {
				a.OwnerVehicleID = -1;
			}
			stream.Serialize(a.SeedU);
			if (has_urban_dir) {
				for (int w = 0; w < CrowdSteer::MAX_WAYPOINTS_RING; ++w) {
					stream.Serialize(a.Waypoints.Coords.X[w]);
					stream.Serialize(a.Waypoints.Coords.Y[w]);
				}
				stream.Serialize(a.Waypoints.Head);
				stream.Serialize(a.Waypoints.Count);
				stream.Serialize(a.PoiKind);
				stream.Serialize(a.BoxedTicks);
				stream.Serialize(a.CrewEmphasis);
				stream.Serialize(a.GlanceCellX);
				stream.Serialize(a.GlanceCellY);
				if (stream.Is_Loading()) {
					a.Waypoints.Head = static_cast<uint8_t>(a.Waypoints.Head % CrowdSteer::MAX_WAYPOINTS_RING);
					a.Waypoints.Count = std::min<uint8_t>(a.Waypoints.Count, static_cast<uint8_t>(CrowdSteer::MAX_WAYPOINTS_RING));
				}
			} else if (stream.Is_Loading()) {
				a.Waypoints.Clear();
				a.PoiKind = CrowdSchedule::POI_NONE;
				a.BoxedTicks = 0u;
				a.CrewEmphasis = 0u;
				a.GlanceCellX = -1;
				a.GlanceCellY = -1;
			}
			if (stream.Is_Loading()) {
				a.PrevX = a.X;
				a.PrevY = a.Y;
				a.PrevZ = a.Z;
			}
		}
		uint16_t const cap_shelters = static_cast<uint16_t>(has_urban_dir ? MAX_SIM_SHELTERS : LEGACY_MAX_SIM_SHELTERS);
		uint16_t const sc = std::min<uint16_t>(_State.ShelterCount, cap_shelters);
		_State.ShelterCount = sc;
		for (uint16_t i = 0u; i < sc; ++i) {
			SimShelter & s = _State.Shelters[i];
			stream.Serialize(s.BuildingID);
			stream.Serialize(s.DoorX);
			stream.Serialize(s.DoorY);
			if (has_urban_dir) {
				stream.Serialize(s.DoorOutX);
				stream.Serialize(s.DoorOutY);
			} else if (stream.Is_Loading()) {
				s.DoorOutX = s.DoorX;
				s.DoorOutY = s.DoorY;
			}
			stream.Serialize(s.HubWeight);
			stream.Serialize(s.Sheltered);
			stream.Serialize(s.Flags);
		}
		for (SimIncident & inc : _State.Incidents) {
			stream.Serialize(inc.Kind);
			stream.Serialize(inc.Severity);
			if (has_urban_dir) {
				stream.Serialize(inc.Flags);
				stream.Serialize(inc.AttackerRTTI);
				stream.Serialize(inc.AttackerID);
			} else if (stream.Is_Loading()) {
				inc.Flags = 0u;
				inc.AttackerRTTI = 0;
				inc.AttackerID = -1;
			}
			stream.Serialize(inc.InstigatorHouse);
			stream.Serialize(inc.X);
			stream.Serialize(inc.Y);
			stream.Serialize(inc.Frame);
		}
		for (HouseCollateral & hc : _State.Collateral) {
			stream.Serialize(hc.Killed);
			stream.Serialize(hc.Injured);
			stream.Serialize(hc.Squished);
			stream.Serialize(hc.Visceroids);
			stream.Serialize(hc.CollapseCasualties);
		}
	}
	if (stream.Is_Loading()) {
		_Grid = StaticGrid();
		_Crossings = {};
		_ChimeHistory = {};
		_ChimeCursor = 0u;
		_ShelterIndexBuilt = false;
		_TickShelterInboundTick = ~0u;
		_VisualTransitQueue = {};
		_VisualTransitHead = 0u;
		_VisualTransitTail = 0u;
		_PendingAccessoryCount = 0;
		_PendingAccessoryPicture = ~0u;
	}
}


// These values are read before the buildings and the overlay types, so what goes by them has to wait until the load is through.
void SimCrowd::Post_Load(void)
{
	if (!_State.Active) {
		return;
	}
	Rebuild_Static_Map();
	for (uint16_t i = 0u; i < _State.ShelterCount; ++i) {
		SimShelter & s = _State.Shelters[i];
		BuildingClass const * b = Find_Building_By_ID(s.BuildingID);
		s.Zone = (b != nullptr && b->Class != nullptr)
			? static_cast<uint8_t>(CrowdMath::Classify_Building_Zone(b->Class->IniName, b->Class->IsHospital))
			: static_cast<uint8_t>(CrowdMath::UZONE_GENERAL);
		if (s.DoorOutX == 0 && s.DoorOutY == 0) {
			s.DoorOutX = s.DoorX;
			s.DoorOutY = s.DoorY;
		}
		s.WardID = UrbanDirector::Is_Active()
			? UrbanDirector::Query_Geofence(Cell(s.DoorX / LEPTONS_PER_CELL, s.DoorY / LEPTONS_PER_CELL)).WardID
			: 0u;
	}
	for (SimActor & a : _State.Actors) {
		if (a.State == SIM_CALM && a.StateTicks > 0u && a.StateDuration < a.StateTicks) {
			a.StateDuration = a.StateTicks;
		}
	}
	Rebuild_Shelter_Spatial_Index();
}


std::function<void()> SimCrowd::Keep(void)
{
	auto restore = Keep_State(_State, _Grid);
	return [restore = std::move(restore)]() {
		restore();
		_Crossings = {};
		_ChimeHistory = {};
		_ChimeCursor = 0u;
		_VisualTransitQueue = {};
		_VisualTransitHead = 0u;
		_VisualTransitTail = 0u;
		_PendingAccessoryCount = 0;
		_PendingAccessoryPicture = ~0u;
		_ShelterIndexBuilt = false;
		_TickShelterInboundTick = ~0u;
	};
}


unsigned SimCrowd::CRC(void)
{
	if (!_State.Active) {
		return 0u;
	}
	uint32_t h = 2166136261u;
	h = Mix_CRC(h, static_cast<uint32_t>(_State.Mode) | (_State.IsUrbanTheater ? 0x100u : 0u));
	h = Mix_CRC(h, _State.RngState);
	h = Mix_CRC(h, _State.TickCount);
	h = Mix_CRC(h, static_cast<uint32_t>(_State.SpawnCooldown) | (static_cast<uint32_t>(_State.VisceroidCooldown) << 16));
	h = Mix_CRC(h, static_cast<uint32_t>(_State.ShelterCount)
		| (static_cast<uint32_t>(_State.IncidentHead) << 16));
	h = Mix_CRC(h, static_cast<uint32_t>(_State.IncidentCount));
	for (int idx = 0; idx < MAX_SIM_ACTORS; ++idx) {
		SimActor const & a = _State.Actors[static_cast<size_t>(idx)];
		if (a.State == SIM_INACTIVE) {
			continue;
		}
		h = Mix_CRC(h, static_cast<uint32_t>(idx)
			| (static_cast<uint32_t>(a.State) << 8)
			| (static_cast<uint32_t>(a.Death) << 16)
			| (static_cast<uint32_t>(a.Role) << 24));
		h = Mix_CRC(h, static_cast<uint32_t>(a.ArchetypeIdx)
			| (static_cast<uint32_t>(a.ColorSlot) << 8)
			| (static_cast<uint32_t>(a.Flags) << 16)
			| (static_cast<uint32_t>(a.PoiKind) << 24));
		h = Mix_CRC(h, (static_cast<uint32_t>(static_cast<uint16_t>(a.HP)))
			| (static_cast<uint32_t>(static_cast<uint16_t>(a.MaxHP)) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(a.X));
		h = Mix_CRC(h, static_cast<uint32_t>(a.Y));
		h = Mix_CRC(h, static_cast<uint32_t>(a.Z));
		h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint16_t>(a.Vx))
			| (static_cast<uint32_t>(static_cast<uint16_t>(a.Vy)) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint16_t>(a.Vz))
			| (static_cast<uint32_t>(static_cast<uint16_t>(a.FacingX)) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint16_t>(a.FacingY))
			| (static_cast<uint32_t>(a.StrideAccum) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(a.GoalX));
		h = Mix_CRC(h, static_cast<uint32_t>(a.GoalY));
		h = Mix_CRC(h, static_cast<uint32_t>(a.ThreatX));
		h = Mix_CRC(h, static_cast<uint32_t>(a.ThreatY));
		h = Mix_CRC(h, static_cast<uint32_t>(a.StateTicks)
			| (static_cast<uint32_t>(a.StateDuration) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(a.AgeTicks)
			| (static_cast<uint32_t>(a.LifeTicks) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint16_t>(a.KillerHouse))
			| (static_cast<uint32_t>(a.BoxedTicks) << 16)
			| (static_cast<uint32_t>(a.CrewEmphasis) << 24));
		h = Mix_CRC(h, static_cast<uint32_t>(a.ShelterBuildingID));
		h = Mix_CRC(h, static_cast<uint32_t>(a.OwnerVehicleID));
		h = Mix_CRC(h, a.SeedU);
		h = Mix_CRC(h, static_cast<uint32_t>(a.Waypoints.Head)
			| (static_cast<uint32_t>(a.Waypoints.Count) << 8)
			| (static_cast<uint32_t>(static_cast<uint16_t>(a.GlanceCellX)) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint16_t>(a.GlanceCellY)));
		for (int w = 0; w < static_cast<int>(a.Waypoints.Count) && w < CrowdSteer::MAX_WAYPOINTS_RING; ++w) {
			int16_t wx = 0, wy = 0;
			if (a.Waypoints.Peek(w, wx, wy)) {
				h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint16_t>(wx))
					| (static_cast<uint32_t>(static_cast<uint16_t>(wy)) << 16));
			}
		}
	}
	for (uint16_t i = 0u; i < _State.ShelterCount; ++i) {
		SimShelter const & s = _State.Shelters[i];
		h = Mix_CRC(h, static_cast<uint32_t>(s.BuildingID));
		h = Mix_CRC(h, static_cast<uint32_t>(s.DoorX));
		h = Mix_CRC(h, static_cast<uint32_t>(s.DoorY));
		h = Mix_CRC(h, static_cast<uint32_t>(s.DoorOutX));
		h = Mix_CRC(h, static_cast<uint32_t>(s.DoorOutY));
		h = Mix_CRC(h, static_cast<uint32_t>(s.Sheltered)
			| (static_cast<uint32_t>(s.HubWeight) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(s.Flags));
	}
	for (int i = 0; i < MAX_INCIDENTS; ++i) {
		SimIncident const & inc = _State.Incidents[static_cast<size_t>(i)];
		if (inc.Kind == INC_NONE) {
			continue;
		}
		h = Mix_CRC(h, static_cast<uint32_t>(i)
			| (static_cast<uint32_t>(inc.Kind) << 8)
			| (static_cast<uint32_t>(inc.Severity) << 16)
			| (static_cast<uint32_t>(inc.Flags) << 24));
		h = Mix_CRC(h, static_cast<uint32_t>(static_cast<uint16_t>(inc.InstigatorHouse))
			| (static_cast<uint32_t>(static_cast<uint16_t>(inc.AttackerRTTI)) << 16));
		h = Mix_CRC(h, static_cast<uint32_t>(inc.AttackerID));
		h = Mix_CRC(h, static_cast<uint32_t>(inc.X));
		h = Mix_CRC(h, static_cast<uint32_t>(inc.Y));
		h = Mix_CRC(h, inc.Frame);
	}
	for (int hi = 0; hi < MAX_HOUSES; ++hi) {
		HouseCollateral const & hc = _State.Collateral[static_cast<size_t>(hi)];
		if (hc.Killed != 0u || hc.Injured != 0u || hc.Squished != 0u || hc.Visceroids != 0u || hc.CollapseCasualties != 0u) {
			h = Mix_CRC(h, static_cast<uint32_t>(hi) | (static_cast<uint32_t>(hc.CollapseCasualties) << 16));
			h = Mix_CRC(h, static_cast<uint32_t>(hc.Killed) | (static_cast<uint32_t>(hc.Squished) << 16));
			h = Mix_CRC(h, static_cast<uint32_t>(hc.Injured) | (static_cast<uint32_t>(hc.Visceroids) << 16));
		}
	}
	return (h == 0u) ? 1u : h;
}


bool SimCrowd::Is_Active(void)
{
	return _State.Active;
}


int SimCrowd::Live_Count(void)
{
	if (!_State.Active) {
		return 0;
	}
	int count = 0;
	for (SimActor const & a : _State.Actors) {
		if (a.State != SIM_INACTIVE && a.State != SIM_CORPSE) {
			++count;
		}
	}
	return count;
}


int SimCrowd::Active_Crew_Count(void)
{
	if (!_State.Active) {
		return 0;
	}
	int count = 0;
	for (SimActor const & a : _State.Actors) {
		if (a.Role != SROLE_CIVILIAN && Is_Crew_State(a.State)) {
			++count;
		}
	}
	return count;
}


int SimCrowd::Live_Count_In_View(void)
{
	return _State.Active ? _LastInViewCount : 0;
}


int SimCrowd::Total_Casualties(void)
{
	if (!_State.Active) {
		return 0;
	}
	int total = 0;
	for (HouseCollateral const & hc : _State.Collateral) {
		total += static_cast<int>(hc.Killed);
	}
	return total;
}


int SimCrowd::Recent_Incidents_Within(uint32_t window_frames)
{
	if (!_State.Active || _State.IncidentCount == 0u) {
		return 0;
	}
	uint32_t const cur = static_cast<uint32_t>(std::max<long>(Frame, 0L));
	int count = 0;
	for (int i = 0; i < static_cast<int>(_State.IncidentCount); ++i) {
		SimIncident const * inc = Recent_Incident(i);
		if (inc != nullptr && cur >= inc->Frame && (cur - inc->Frame) <= window_frames) {
			++count;
		}
	}
	return count;
}


HouseCollateral SimCrowd::House_Stats(int house_index)
{
	if (house_index < 0 || house_index >= MAX_HOUSES) {
		return HouseCollateral();
	}
	return _State.Collateral[house_index];
}


int SimCrowd::Recent_Incident_Count(void)
{
	return static_cast<int>(_State.IncidentCount);
}


SimIncident const * SimCrowd::Recent_Incident(int index)
{
	if (index < 0 || index >= static_cast<int>(_State.IncidentCount)) {
		return nullptr;
	}
	int const start = (static_cast<int>(_State.IncidentHead) + MAX_INCIDENTS - static_cast<int>(_State.IncidentCount)) % MAX_INCIDENTS;
	return &_State.Incidents[(start + index) % MAX_INCIDENTS];
}


bool SimCrowd::Recent_Incident_Attacker(int index, int & out_rtti, int32_t & out_id)
{
	out_rtti = static_cast<int>(RTTI_NONE);
	out_id = -1;
	SimIncident const * inc = Recent_Incident(index);
	if (inc == nullptr || inc->AttackerID < 0 || inc->AttackerRTTI == static_cast<int16_t>(RTTI_NONE)) {
		return false;
	}
	out_rtti = static_cast<int>(inc->AttackerRTTI);
	out_id = inc->AttackerID;
	return true;
}


bool SimCrowd::Is_Incident_Escalation_Consumed(int index)
{
	if (index < 0 || index >= static_cast<int>(_State.IncidentCount)) {
		return true;
	}
	int const start = (static_cast<int>(_State.IncidentHead) + MAX_INCIDENTS - static_cast<int>(_State.IncidentCount)) % MAX_INCIDENTS;
	return (_State.Incidents[(start + index) % MAX_INCIDENTS].Severity & INCIDENT_ESCALATION_CONSUMED_BIT) != 0u;
}


void SimCrowd::Consume_Incident_Escalation(int index)
{
	if (index < 0 || index >= static_cast<int>(_State.IncidentCount)) {
		return;
	}
	int const start = (static_cast<int>(_State.IncidentHead) + MAX_INCIDENTS - static_cast<int>(_State.IncidentCount)) % MAX_INCIDENTS;
	_State.Incidents[(start + index) % MAX_INCIDENTS].Severity |= INCIDENT_ESCALATION_CONSUMED_BIT;
}


void SimCrowd::Consume_Latest_Incident_Escalation(int house_idx)
{
	int const count = static_cast<int>(_State.IncidentCount);
	int const start = (static_cast<int>(_State.IncidentHead) + MAX_INCIDENTS - count) % MAX_INCIDENTS;
	for (int i = count - 1; i >= 0; --i) {
		size_t const slot = static_cast<size_t>((start + i) % MAX_INCIDENTS);
		if (_State.Incidents[slot].InstigatorHouse == house_idx) {
			_State.Incidents[slot].Severity |= INCIDENT_ESCALATION_CONSUMED_BIT;
			return;
		}
	}
}


void SimCrowd::Answer_Deaths_Near(Coord const & scene, int radius_leptons)
{
	for (SimIncident & inc : _State.Incidents) {
		if (inc.Kind != INC_NONE && Dist2D_Leptons(inc.X - scene.X, inc.Y - scene.Y) <= radius_leptons) {
			inc.Severity |= INCIDENT_ANSWERED_BIT;
		}
	}
}


int SimCrowd::Extinguish_Near(Coord const & where, int radius_leptons)
{
	if (!_State.Active || radius_leptons <= 0) {
		return 0;
	}
	int saved = 0;
	for (SimActor & a : _State.Actors) {
		if (a.State != SIM_BURNING) {
			continue;
		}
		if (std::abs(a.X - where.X) > radius_leptons || std::abs(a.Y - where.Y) > radius_leptons) {
			continue;
		}
		if (Dist2D_Leptons(a.X - where.X, a.Y - where.Y) <= radius_leptons) {
			a.HP = static_cast<int16_t>(std::max<int>(static_cast<int>(a.HP), BASE_HP / 2));
			a.Flags &= static_cast<uint8_t>(~AFLAG_ASSAULT_COUNTED);
			a.State = SIM_CALM;
			Send_Actor_To_Flee(a, where.X, where.Y, false);
			++saved;
		}
	}
	return saved;
}


int SimCrowd::Stabilize_Near(Coord const & where, int radius_leptons, int heal_hp)
{
	return Stabilize_Near_Impl(where, radius_leptons, heal_hp, 0);
}


int SimCrowd::Evacuate_Wounded_Near(Coord const & where, int radius_leptons, int max_patients)
{
	if (!_State.Active || radius_leptons <= 0 || max_patients <= 0) {
		return 0;
	}
	int boarded = 0;
	for (SimActor & a : _State.Actors) {
		if (boarded >= max_patients) {
			break;
		}
		if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE || a.State == SIM_SHELTERING || Is_Crew_State(a.State)) {
			continue;
		}
		if (a.HP >= a.MaxHP) {
			continue;
		}
		if (std::abs(a.X - where.X) > radius_leptons || std::abs(a.Y - where.Y) > radius_leptons) {
			continue;
		}
		if (Dist2D_Leptons(a.X - where.X, a.Y - where.Y) <= radius_leptons) {
			a.State = SIM_INACTIVE;
			++boarded;
		}
	}
	return boarded;
}


int SimCrowd::Herd_Away_From(Coord const & danger, Coord const & cordon, int radius_leptons)
{
	if (!_State.Active || radius_leptons <= 0) {
		return 0;
	}
	int herded = 0;
	for (SimActor & a : _State.Actors) {
		if (a.Role != SROLE_CIVILIAN || (a.State != SIM_CALM && a.State != SIM_CROSSWALK_WAIT && a.State != SIM_FLEE)) {
			continue;
		}
		if (std::abs(a.X - cordon.X) > radius_leptons || std::abs(a.Y - cordon.Y) > radius_leptons) {
			continue;
		}
		if (Dist2D_Leptons(a.X - cordon.X, a.Y - cordon.Y) <= radius_leptons) {
			if (a.State == SIM_FLEE) {
				int const away = Dist2D_Leptons(a.X - danger.X, a.Y - danger.Y);
				if (Dist2D_Leptons(a.GoalX - danger.X, a.GoalY - danger.Y) > away) {
					continue;
				}
				a.State = SIM_CALM;
			}
			Send_Actor_To_Flee(a, danger.X, danger.Y, false);
			if (Dist2D_Leptons(a.GoalX - danger.X, a.GoalY - danger.Y) <= Dist2D_Leptons(a.X - danger.X, a.Y - danger.Y)) {
				int16_t fx = 256, fy = 0;
				Normalize_Dir256(a.X - danger.X, a.Y - danger.Y, fx, fy);
				if (Find_Passable_Near_Sim(a.X + fx * 4, a.Y + fy * 4, 2, a.GoalX, a.GoalY)) {
					a.ShelterBuildingID = -1;
				}
			}
			++herded;
		}
	}
	return herded;
}


int SimCrowd::Deploy_Responder_Crew(int32_t vehicle_id, SimRole role, Coord const & vehicle_pos, Coord const & scene_pos, int count)
{
	if (!_State.Active || vehicle_id < 0 || role == SROLE_CIVILIAN || count <= 0) {
		return 0;
	}
	int const capped = std::min(count, 3);
	int deployed = 0;
	uint8_t const uniform_color = (role == SROLE_POLICE) ? 6u
		: ((role == SROLE_FIREFIGHTER) ? 0u
		: ((role == SROLE_MAINTENANCE) ? 2u : 1u));

	for (int i = 0; i < capped; ++i) {
		int const slot = Allocate_Actor_Slot(true, true);
		if (slot < 0) {
			break;
		}
		int32_t post_x = vehicle_pos.X;
		int32_t post_y = vehicle_pos.Y;
		Compute_Crew_Post_Leptons(vehicle_pos.X, vehicle_pos.Y, scene_pos.X, scene_pos.Y, i, post_x, post_y);
		Find_Passable_Near_Sim(post_x, post_y, 2, post_x, post_y);

		int32_t spawn_x = vehicle_pos.X + ((i == 0) ? -72 : 72);
		int32_t spawn_y = vehicle_pos.Y + ((i == 0) ? 48 : -48);
		Find_Passable_Near_Sim(spawn_x, spawn_y, 2, spawn_x, spawn_y);

		SimActor & a = _State.Actors[slot];
		a = SimActor();
		a.Role = static_cast<uint8_t>(role);
		a.OwnerVehicleID = vehicle_id;
		a.State = SIM_CREW_DEPLOY;
		a.SeedU = Lcg_Next(_State.RngState);
		if (a.SeedU == 0u) {
			a.SeedU = 1u;
		}
		a.ArchetypeIdx = static_cast<uint8_t>(i);
		a.ColorSlot = uniform_color;
		a.HP = Role_Max_HP(role);
		a.MaxHP = a.HP;
		a.X = spawn_x;
		a.Y = spawn_y;
		a.Z = Ground_Z_At(spawn_x, spawn_y);
		a.PrevX = a.X;
		a.PrevY = a.Y;
		a.PrevZ = a.Z;
		a.GoalX = post_x;
		a.GoalY = post_y;
		a.ThreatX = scene_pos.X;
		a.ThreatY = scene_pos.Y;
		Normalize_Dir256(post_x - spawn_x, post_y - spawn_y, a.FacingX, a.FacingY);
		a.LifeTicks = 900u;
		a.StrideAccum = static_cast<uint16_t>(a.SeedU & 0xFFFFu);
		++deployed;
	}
	return deployed;
}


void SimCrowd::Recall_Responder_Crew(int32_t vehicle_id, Coord const & vehicle_pos, bool vehicle_destroyed)
{
	if (!_State.Active || vehicle_id < 0) {
		return;
	}
	for (SimActor & a : _State.Actors) {
		if (a.OwnerVehicleID != vehicle_id) {
			continue;
		}
		if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE) {
			a.OwnerVehicleID = -1;
			continue;
		}
		if (vehicle_destroyed) {
			a.OwnerVehicleID = -1;
			Send_Actor_To_Flee(a, vehicle_pos.X, vehicle_pos.Y, false);
		} else {
			a.GoalX = vehicle_pos.X;
			a.GoalY = vehicle_pos.Y;
			a.State = SIM_CREW_REBOARD;
			a.StateTicks = 0u;
			// Half as long again as the straight way takes.
			a.StateDuration = static_cast<uint16_t>(std::min(Dist2D_Leptons(a.GoalX - a.X, a.GoalY - a.Y) * 3 / (2 * FLEE_LEPTONS_PER_TICK), 300));
			a.OwnerVehicleID = -1;
		}
	}
}


int SimCrowd::Spawn_Commuters_At(Coord const & curb, int count)
{
	if (!_State.Active || count <= 0 || IonStormClass::Sim_Ion_Approaching()) {
		return 0;
	}
	int const rain = IonStormClass::Sim_Rain_Level();
	int const snow = IonStormClass::Sim_Blizzard_Level();
	int const capped = std::min(count, 2);
	int spawned = 0;
	for (int i = 0; i < capped; ++i) {
		int32_t sx = curb.X + Lcg_Range(_State.RngState, -160, 160);
		int32_t sy = curb.Y + Lcg_Range(_State.RngState, -160, 160);
		if (!Find_Passable_Near_Sim(sx, sy, 2, sx, sy)) {
			continue;
		}
		if (Spawn_Actor_At(sx, sy, false, 0, 0, rain, snow, false, -1, CrowdMath::UZONE_TRANSIT, true)) {
			++spawned;
		}
	}
	return spawned;
}


bool SimCrowd::Spawn_Fleeing_Driver(Coord const & car_pos, Coord const & threat_pos, char const * vehicle_ini_name)
{
	if (!_State.Active) {
		return false;
	}
	int32_t sx = car_pos.X + Lcg_Range(_State.RngState, -120, 120);
	int32_t sy = car_pos.Y + Lcg_Range(_State.RngState, -120, 120);
	if (!Find_Passable_Near_Sim(sx, sy, 2, sx, sy)) {
		sx = car_pos.X;
		sy = car_pos.Y;
	}
	int const rain = IonStormClass::Sim_Rain_Level();
	int const snow = IonStormClass::Sim_Blizzard_Level();
	int explicit_persona = -1;
	if (_State.IsUrbanTheater) {
		uint32_t const coord_h = (static_cast<uint32_t>(sx) * 73856093u)
			^ (static_cast<uint32_t>(sy) * 19349663u);
		uint32_t const driver_seed = CrowdMath::Hash_U32(_State.RngState ^ coord_h);
		explicit_persona = static_cast<int>(CrowdMath::Driver_Persona_For_Vehicle(vehicle_ini_name, driver_seed));
	}
	return Spawn_Actor_At(sx, sy, true, threat_pos.X, threat_pos.Y, rain, snow, false, explicit_persona);
}


void SimCrowd::Preload_Models(void)
{
	if (!_State.Active) {
		return;
	}
	Resolve_Civilian_Types(_State.IsUrbanTheater);
	for (InfantryTypeClass const * type : _CivTypes) {
		Infantry3D::Has_Model(*type);
	}
	for (InfantryTypeClass const * type : { _MedicType, _PoliceType, _FireType, _MaintType }) {
		if (type != nullptr) {
			Infantry3D::Has_Model(*type);
		}
	}
}


bool SimCrowd::Pop_Visual_Transit_Arrival(int & out_cell_x, int & out_cell_y, int & out_passengers, uint8_t & out_kind)
{
	uint32_t const cur_frame = static_cast<uint32_t>(std::max<long>(Frame, 0L));
	while (_VisualTransitHead != _VisualTransitTail) {
		VisualTransitItem & item = _VisualTransitQueue[_VisualTransitHead & 7u];
		_VisualTransitHead = static_cast<uint8_t>((_VisualTransitHead + 1u) & 7u);
		if (!item.Active) {
			continue;
		}
		item.Active = false;
		// Drop stale handoffs older than 60 ticks (4 s) so off-screen pans or ion-storm holds never dump stale waves.
		if (cur_frame >= item.Frame && (cur_frame - item.Frame) > 60u) {
			continue;
		}
		out_cell_x = item.CellX;
		out_cell_y = item.CellY;
		out_passengers = item.Passengers;
		out_kind = item.Kind;
		return true;
	}
	return false;
}


void SimCrowd::Draw_Sprites(Rect const & cliprect)
{
	if (!_State.Active || TacticalMap == nullptr || Scen == nullptr) {
		_LastInViewCount = 0;
		_PendingAccessoryCount = 0;
		return;
	}
	Infantry3D::Begin_Frame();
	Resolve_Civilian_Types(_State.IsUrbanTheater);
	Resolve_Color_Schemes();

	float const alpha = RenderInterp::Alpha();
	_LastInViewCount = 0;
	_FrameSprites = 0;
	_FrameHdSprites = 0;
	_PendingAccessoryCount = 0;
	_PendingAccessoryPicture = GpuMesh_Picture();
	for (int i = 0; i < MAX_SIM_ACTORS; ++i) {
		if (_State.Actors[i].State != SIM_INACTIVE) {
			Submit_Sim_Sprite(i, Drawn_Actor(i, alpha), cliprect, alpha);
		}
	}
}


void SimCrowd::Render_Accessories(void)
{
	if (!_State.Active || !GpuCfx_Recording() || TacticalMap == nullptr || Scen == nullptr) {
		return;
	}
	float const alpha = RenderInterp::Alpha();
	float const now_s = static_cast<float>(std::fmod(std::max(0.0, RenderInterp::Game_Seconds()), 10000.0));
	float const zoom = Camera_Zoom();
	DaylightLookType look;
	IonStormClass::Render_Daylight_Look(look);
	_FrameAccessories = 0;
	// Single-pass accessory emission using quads pre-culled during Draw_Sprites (-Main CPU!).
	if (_PendingAccessoryPicture == GpuMesh_Picture()) {
		for (int i = 0; i < _PendingAccessoryCount; ++i) {
			Emit_Pending_Sim_Accessory(_PendingAccessories[i], look, now_s, zoom);
		}
		return;
	}
	for (int i = 0; i < MAX_SIM_ACTORS; ++i) {
		if (_State.Actors[i].State != SIM_INACTIVE) {
			Submit_Sim_Accessory(Drawn_Actor(i, alpha), look, alpha, now_s, zoom);
		}
	}
}


void SimCrowd::Draw_Hover_Hint(Surface & composite)
{
	(void)composite;
	if (!_State.Active || TacticalMap == nullptr || Scen == nullptr || MouseCursor == nullptr || MovePreview::Showing()) {
		return;
	}
	// Draw wounded health bars for any locally visible damaged synced civilian, plus hover tag under cursor.
	float const alpha = RenderInterp::Alpha();
	bool const ind_ok = UnitInd_Active();

	Point2D const screen_mouse = Get_Mouse_Point();
	Point2D const view_mouse = Observer_Zoom_Screen_To_View(screen_mouse);
	Point2D const tac_mouse(view_mouse.X - TacticalRect.X, view_mouse.Y - TacticalRect.Y);
	bool mouse_in_view = (Map.PendingObject == nullptr && !Map.IsRepairMode && !Map.IsSellMode && !Map.IsPowerMode)
		&& (tac_mouse.X >= 0 && tac_mouse.Y >= 0 && tac_mouse.X < TacticalRect.Width && tac_mouse.Y < TacticalRect.Height);
	if (mouse_in_view) {
		Cell hover_cell;
		Coord hover_coord;
		ObjectClass * hover_obj = nullptr;
		bool hover_fog = false;
		bool hover_shadow = false;
		Map.Resolve_Point(tac_mouse, hover_cell, hover_coord, hover_obj, hover_fog, hover_shadow);
		if (hover_obj != nullptr || hover_shadow || hover_fog) {
			mouse_in_view = false;
		}
	}

	int hovered_idx = -1;
	int best_d2 = 18 * 18;
	Point2D hovered_pp(0, 0);

	for (int i = 0; i < MAX_SIM_ACTORS; ++i) {
		SimActor const & a = _State.Actors[i];
		if (a.State == SIM_INACTIVE || a.State == SIM_DYING || a.State == SIM_CORPSE || a.State == SIM_SHELTERING) {
			continue;
		}
		Coord const pos = Interpolated_Coord(Drawn_Actor(i, alpha), alpha);
		if (!Is_Locally_Visible(pos)) {
			continue;
		}
		Point2D pp(0, 0);
		if (!TacticalMap->Coord_To_Pixel(pos, pp)) {
			continue;
		}
		if (ind_ok && a.HP < a.MaxHP && a.HP > 0) {
			float const ratio = static_cast<float>(a.HP) / static_cast<float>(std::max<int16_t>(a.MaxHP, 1));
			float const yellow = (Rule != nullptr) ? static_cast<float>(Rule->ConditionYellow) : 0.5f;
			float const red = (Rule != nullptr) ? static_cast<float>(Rule->ConditionRed) : 0.25f;
			UnitInd_Begin_Object(&a, false, false);
			UnitInd_Health_Bar(&a, Point2D(pp.X, pp.Y - 4), true, ratio, yellow, red, 2.0f);
			UnitInd_End_Object();
		}
		if (mouse_in_view) {
			int const dx = pp.X - tac_mouse.X;
			int const dy = (pp.Y - 6) - tac_mouse.Y;
			int const d2 = dx * dx + dy * dy;
			if (d2 < best_d2) {
				best_d2 = d2;
				hovered_idx = i;
				hovered_pp = pp;
			}
		}
	}

	if (hovered_idx >= 0 && ind_ok) {
		SimActor const & a = _State.Actors[hovered_idx];
		float const ratio = static_cast<float>(a.HP) / static_cast<float>(std::max<int16_t>(a.MaxHP, 1));
		float const yellow = (Rule != nullptr) ? static_cast<float>(Rule->ConditionYellow) : 0.5f;
		float const red = (Rule != nullptr) ? static_cast<float>(Rule->ConditionRed) : 0.25f;
		UnitInd_Begin_Object(&a, false, true);
		UnitInd_Health_Bar(&a, Point2D(hovered_pp.X, hovered_pp.Y - 4), true, ratio, yellow, red, 2.0f);
		UnitInd_End_Object();

		char const * base_label = "Civilian";
		unsigned rgb = 0xE6ECEFu;
		if (a.Role == SROLE_POLICE) {
			base_label = "Police Officer";
			rgb = 0x70B8FFu;
		} else if (a.Role == SROLE_FIREFIGHTER) {
			base_label = "Firefighter";
			rgb = 0xFF7A4Au;
		} else if (a.Role == SROLE_PARAMEDIC) {
			base_label = "Paramedic";
			rgb = 0x6EF2A4u;
		} else if (a.Role == SROLE_MAINTENANCE) {
			base_label = "Maintenance Crew";
			rgb = 0xFFE066u;
		} else if (_State.IsUrbanTheater && _HasTokyoPersonas) {
			CrowdMath::TokyoPersona const persona = static_cast<CrowdMath::TokyoPersona>(a.ArchetypeIdx % CrowdMath::TPERS_COUNT);
			base_label = CrowdMath::Tokyo_Persona_Label(persona);
			switch (persona) {
				case CrowdMath::TPERS_POLICE: rgb = 0x70B8FFu; break;
				case CrowdMath::TPERS_FIREFIGHTER: rgb = 0xFF7A4Au; break;
				case CrowdMath::TPERS_PARAMEDIC: rgb = 0x6EF2A4u; break;
				case CrowdMath::TPERS_POSTAL: rgb = 0xFF8E7Au; break;
				case CrowdMath::TPERS_CONSTRUCTION:
				case CrowdMath::TPERS_MAINTENANCE: rgb = 0xFFE066u; break;
				case CrowdMath::TPERS_STATION_STAFF: rgb = 0x9CD4FFu; break;
				default: rgb = 0xE6ECEFu; break;
			}
		}

		char label_buf[64];
		char const * suffix = "";
		if (a.State == SIM_BURNING) {
			suffix = " (Burning)";
			if (a.Role == SROLE_CIVILIAN) {
				rgb = 0xFF7A3Cu;
			}
		} else if (a.HP < a.MaxHP) {
			suffix = " (Wounded)";
			if (a.Role == SROLE_CIVILIAN) {
				rgb = 0xFFD25Cu;
			}
		} else if (a.State == SIM_FLEE) {
			// Rule S5: suppress " (Fleeing)" hover hint unless threat origin is locally visible to PlayerPtr!
			bool const threat_vis = (a.ThreatX > 0 || a.ThreatY > 0)
				&& Is_Locally_Visible(Coord(a.ThreatX, a.ThreatY, Ground_Z_At(a.ThreatX, a.ThreatY)));
			if (threat_vis) {
				suffix = " (Fleeing)";
				if (a.Role == SROLE_CIVILIAN) {
					rgb = 0xF5E39Au;
				}
			}
		}
		std::snprintf(label_buf, sizeof(label_buf), "%s%s", base_label, suffix);
		int tx = tac_mouse.X + 18;
		int ty = tac_mouse.Y + 18;
		if (tx + 148 > TacticalRect.Width) {
			tx = std::max(8, tac_mouse.X - 156);
		}
		if (ty + 18 > TacticalRect.Height) {
			ty = std::max(8, tac_mouse.Y - 22);
		}
		UnitInd_Text(Point2D(tx, ty), label_buf, rgb, 11.0f, 0);
	}
}
