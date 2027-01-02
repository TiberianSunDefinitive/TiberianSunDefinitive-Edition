/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "always.h"

#include "gpubirds.h"

#include "_map.h"
#include "_rect.h"
#include "_tactica.h"
#include "_theater.h"
#include "_voxel.h"
#include "accessoptions.h"
#include "airclear.h"
#include "ambience.h"
#include "birdmath.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "envsound.h"
#include "fog.h"
#include "globals.h"
#include "gpucfx.h"
#include "gputerrain.h"
#include "hdpictures.h"
#include "ion.h"
#include "isotype.h"
#include "observerzoom.h"
#include "overlay.h"
#include "overlay.hh"
#include "renderinterp.h"
#include "scenario.h"
#include "shapeset.h"
#include "shpmeta.h"
#include "suspension.h"
#include "tactical.h"
#include "terrain.h"
#include "terrtype.h"
#include "tiberium.h"
#include "treelift.h"
#include "isoviewup.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace {

	using BirdMath::EcologyBlock;
	using BirdMath::EnvironmentState;
	using BirdMath::Species;

	constexpr int BLOCK_CELLS = 8;
	constexpr int MAX_BIRDS = 36;
	constexpr int REFRESH_BLOCKS_PER_FRAME = 20;
	constexpr int WATER_CHANNEL_CELLS = 6;
	constexpr float TWO_PI = 6.283185307179586f;

	constexpr uint8_t STATIC_VOID = 0x80u;
	constexpr uint8_t STATIC_POISONED = 0x20u;
	constexpr uint8_t STATIC_SWAMP = 0x40u;
	constexpr uint8_t STATIC_WATER_MASK = 0x1Fu;

	struct Bird {
		bool Active = false;
		bool Flushing = false;
		bool Exodus = false;
		Species Kind = BirdMath::SPECIES_RAVEN;
		float X = 0.0f;				// World cell coordinates (float).
		float Y = 0.0f;
		float Vx = 0.0f;			// Cells per second.
		float Vy = 0.0f;
		float Heading = 0.0f;		// Radians in cell space.
		float Bank = 0.0f;			// -1..1 from angular turn rate.
		float Alt = 720.0f;
		float FlightZ = -1.0f;
		float TargetAlt = 720.0f;
		float AnchorX = 0.0f;
		float AnchorY = 0.0f;
		float GoalX = 0.0f;
		float GoalY = 0.0f;
		float Speed = 1.3f;
		float SpanPx = 4.5f;		// Half wingspan in view pixels.
		float Age = 0.0f;
		float Life = 4.0f;
		float Seed = 0.0f;
		float OrbitPhase = 0.0f;
		float OrbitRadius = 3.5f;
		float OrbitDir = 1.0f;
		float ShroudFade = 1.0f;
	};

	struct EcologyMap {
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
		uint32_t Stamp = 0;
		std::vector<uint8_t> Static;
		std::vector<EcologyBlock> Blocks;
	};

	std::array<Bird, MAX_BIRDS> _Birds{};
	EcologyMap _Eco;
	uint32_t _RngCounter = 1u;
	double _LastClockS = -1.0;
	bool _PrevIonWarning = false;
	float _AmbientTimer = 0.0f;
	float _GooseTimer = 95.0f;
	double _LastCrowCallS = -100.0;
	double _LastHawkCallS = -100.0;
	double _LastGullCallS = -100.0;

	float Next_Rand(void)
	{
		return BirdMath::Hash_Float(++_RngCounter * 747796405u + 2891336453u);
	}

	float Rand_Range(float lo, float hi)
	{
		return lo + (hi - lo) * Next_Rand();
	}

	bool In_Tile_Set(IsometricTileType type, IsometricTileType first, int count)
	{
		return first != ISOTILE_INVALID && type >= first && type < first + count;
	}

	uint8_t Classify_Ground(CellClass const & cell)
	{
		IsometricTileType const t = cell.ITType;
		if (In_Tile_Set(t, IsometricTileTypeClass::WaterfallEast, WATERFALL_EAST_COUNT)
			|| In_Tile_Set(t, IsometricTileTypeClass::WaterfallWest, WATERFALL_WEST_COUNT)
			|| In_Tile_Set(t, IsometricTileTypeClass::WaterfallNorth, WATERFALL_NORTH_COUNT)
			|| In_Tile_Set(t, IsometricTileTypeClass::WaterfallSouth, WATERFALL_SOUTH_COUNT)) {
			return EnvSound::GROUND_FALL;
		}
		if (cell.Land_Type() == LAND_ICE || (LastTheater == THEATER_SNOW && cell.Is_Tile_Ice())) {
			return EnvSound::GROUND_ICE;
		}
		if (cell.Land_Type() == LAND_WATER || cell.Is_Tile_Water()) {
			return EnvSound::GROUND_WATER;
		}
		return EnvSound::GROUND_LAND;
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

	bool Is_Bird_Visible(Coord const & c)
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

	void Build_Ecology_Map(void)
	{
		_Eco = EcologyMap();
		_Eco.Built = true;
		_Eco.Name = (Scen != nullptr) ? Scen->ScenarioName : "";
		_Eco.Area = Map.MapRect;
		_Eco.Theater = static_cast<int>(LastTheater);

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

		_Eco.X0 = x0;
		_Eco.Y0 = y0;
		_Eco.W = x1 - x0 + 1;
		_Eco.H = y1 - y0 + 1;
		size_t const total = static_cast<size_t>(_Eco.W) * static_cast<size_t>(_Eco.H);

		std::vector<uint8_t> ground(total, EnvSound::GROUND_VOID);
		std::vector<uint8_t> water_kinds;
		_Eco.Static.assign(total, STATIC_VOID);
		for (int y = 0; y < _Eco.H; ++y) {
			for (int x = 0; x < _Eco.W; ++x) {
				Cell const where(_Eco.X0 + x, _Eco.Y0 + y);
				if (!Map.Is_Valid(where)) {
					continue;
				}
				CellClass const & cell = Map[where];
				size_t const idx = static_cast<size_t>(y) * static_cast<size_t>(_Eco.W) + static_cast<size_t>(x);
				ground[idx] = Classify_Ground(cell);
				uint8_t flags = 0u;
				if (Is_Poisoned_Tile(cell)) {
					flags |= STATIC_POISONED;
				}
				if (cell.Is_Tile_Swamp()) {
					flags |= STATIC_SWAMP;
				}
				_Eco.Static[idx] = flags;
			}
		}
		EnvSound::Classify_Water(ground, _Eco.W, _Eco.H, WATER_CHANNEL_CELLS, water_kinds);
		for (size_t i = 0; i < total; ++i) {
			if (_Eco.Static[i] != STATIC_VOID) {
				_Eco.Static[i] |= static_cast<uint8_t>(water_kinds[i] & STATIC_WATER_MASK);
			}
		}

		_Eco.BW = (_Eco.W + BLOCK_CELLS - 1) / BLOCK_CELLS;
		_Eco.BH = (_Eco.H + BLOCK_CELLS - 1) / BLOCK_CELLS;
		_Eco.Blocks.assign(static_cast<size_t>(_Eco.BW) * static_cast<size_t>(_Eco.BH), EcologyBlock());
	}

	void Count_Block(int index)
	{
		if (index < 0 || index >= static_cast<int>(_Eco.Blocks.size())) {
			return;
		}
		EcologyBlock & blk = _Eco.Blocks[index];
		// Preserve transient combat heat and cooled-ruin memory across ecological rescans.
		float const saved_heat = blk.Heat;
		float const saved_ruin = blk.CooledRuinTimer;
		blk = EcologyBlock();
		blk.Heat = saved_heat;
		blk.CooledRuinTimer = saved_ruin;
		blk.Stamp = _Eco.Stamp;

		int const bx = (index % _Eco.BW) * BLOCK_CELLS;
		int const by = (index / _Eco.BW) * BLOCK_CELLS;
		int const x_end = std::min(bx + BLOCK_CELLS, _Eco.W);
		int const y_end = std::min(by + BLOCK_CELLS, _Eco.H);
		uint32_t tree_seen = 0u;
		uint32_t water_seen = 0u;

		for (int y = by; y < y_end; ++y) {
			for (int x = bx; x < x_end; ++x) {
				uint8_t const code = _Eco.Static[static_cast<size_t>(y) * static_cast<size_t>(_Eco.W) + static_cast<size_t>(x)];
				if (code == STATIC_VOID) {
					continue;
				}
				int const cx = _Eco.X0 + x;
				int const cy = _Eco.Y0 + y;
				CellClass const & cell = Map[Cell(cx, cy)];
				if (Map.Is_Shrouded_Apparent(cell.Cell_Coord())) {
					continue;
				}

				uint8_t const wk = code & STATIC_WATER_MASK;
				if (wk == EnvSound::KIND_SHORE) {
					++blk.Shore;
				} else if (wk == EnvSound::KIND_RIVER) {
					++blk.River;
				} else if (wk == EnvSound::KIND_FALL) {
					++blk.Fall;
				}
				if (wk == EnvSound::KIND_SHORE || wk == EnvSound::KIND_RIVER || wk == EnvSound::KIND_FALL) {
					++water_seen;
					if (water_seen == 1u || (BirdMath::Hash_U32(static_cast<uint32_t>(cx * 73856093 ^ cy * 19349663)) % water_seen) == 0u) {
						blk.SampleWaterX = static_cast<float>(cx) + 0.5f;
						blk.SampleWaterY = static_cast<float>(cy) + 0.5f;
					}
				}

				if ((code & (STATIC_POISONED | STATIC_SWAMP)) != 0u) {
					++blk.Contamination;
				}
				if (cell.Overlay == OVERLAY_VEINHOLE || cell.Overlay == OVERLAY_VEINHOLE_DUMMY || cell.Overlay == OVERLAY_VEINS) {
					++blk.Contamination;
				} else if (cell.Overlay != OVERLAY_NONE && Which_Tiberium_Type(cell.Overlay) != TIBERIUM_NONE) {
					++blk.Tiberium;
				}

				TerrainClass const * terrain = cell.Cell_Terrain();
				if (terrain != nullptr && terrain->Class != nullptr) {
					if (terrain->Class->IsVeinhole || terrain->Class->IsTiberiumSpawn) {
						++blk.Contamination;
					} else if (terrain->Class->IsFlammable && !terrain->Class->IsWaterBased) {
						++blk.Trees;
						++tree_seen;
						if (tree_seen == 1u || (BirdMath::Hash_U32(static_cast<uint32_t>(cx * 19349663 ^ cy * 83492791)) % tree_seen) == 0u) {
							blk.SampleTreeX = static_cast<float>(cx) + 0.5f;
							blk.SampleTreeY = static_cast<float>(cy) + 0.5f;
						}
					}
				}
			}
		}
	}

	void Ensure_Map_And_Refresh(std::vector<int> & visible_blocks)
	{
		visible_blocks.clear();
		if (TacticalMap == nullptr || Scen == nullptr) {
			return;
		}
		Rect const & area = Map.MapRect;
		if (!_Eco.Built || _Eco.Theater != static_cast<int>(LastTheater)
			|| _Eco.Area.X != area.X || _Eco.Area.Y != area.Y
			|| _Eco.Area.Width != area.Width || _Eco.Area.Height != area.Height
			|| _Eco.Name != Scen->ScenarioName) {
			Build_Ecology_Map();
		}
		if (_Eco.Blocks.empty()) {
			return;
		}
		++_Eco.Stamp;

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
		int cx0 = MAP_CELL_W;
		int cy0 = MAP_CELL_H;
		int cx1 = 0;
		int cy1 = 0;
		bool any_valid = false;
		for (Point2D const & pt : samples) {
			Coord const wc = TacticalMap->Pixel_To_Coord(pt);
			if (wc == COORD_NONE || (wc.X == 0 && wc.Y == 0)) {
				continue;
			}
			Cell const c = wc.As_Cell();
			if (!Map.In_Radar(c)) {
				continue;
			}
			any_valid = true;
			cx0 = std::min(cx0, static_cast<int>(c.X));
			cy0 = std::min(cy0, static_cast<int>(c.Y));
			cx1 = std::max(cx1, static_cast<int>(c.X));
			cy1 = std::max(cy1, static_cast<int>(c.Y));
		}
		if (!any_valid) {
			return;
		}

		int const bx0 = std::max(0, (cx0 - _Eco.X0) / BLOCK_CELLS - 1);
		int const by0 = std::max(0, (cy0 - _Eco.Y0) / BLOCK_CELLS - 1);
		int const bx1 = std::min(_Eco.BW - 1, (cx1 - _Eco.X0) / BLOCK_CELLS + 1);
		int const by1 = std::min(_Eco.BH - 1, (cy1 - _Eco.Y0) / BLOCK_CELLS + 1);

		for (int by = by0; by <= by1; ++by) {
			for (int bx = bx0; bx <= bx1; ++bx) {
				float const bcx = static_cast<float>(_Eco.X0 + bx * BLOCK_CELLS) + static_cast<float>(BLOCK_CELLS) * 0.5f;
				float const bcy = static_cast<float>(_Eco.Y0 + by * BLOCK_CELLS) + static_cast<float>(BLOCK_CELLS) * 0.5f;
				Coord const center_coord = Cell_Float_To_Coord(bcx, bcy, 0.0f);
				Point2D p(0, 0);
				TacticalMap->Coord_To_Pixel(center_coord, p);
				if (p.X < vx0 - 120 || p.X > vx1 + 120 || p.Y < vy0 - 120 || p.Y > vy1 + 120) {
					continue;
				}
				visible_blocks.push_back(by * _Eco.BW + bx);
			}
		}

		size_t const refresh_n = std::min(visible_blocks.size(), static_cast<size_t>(REFRESH_BLOCKS_PER_FRAME));
		std::partial_sort(visible_blocks.begin(), visible_blocks.begin() + static_cast<std::ptrdiff_t>(refresh_n), visible_blocks.end(),
			[](int a, int b) {
				uint32_t const sa = _Eco.Blocks[a].Stamp;
				uint32_t const sb = _Eco.Blocks[b].Stamp;
				return sa != sb ? sa < sb : a < b;
			});
		for (size_t i = 0; i < refresh_n; ++i) {
			Count_Block(visible_blocks[i]);
		}
	}

	EnvironmentState Sample_Environment(void)
	{
		EnvironmentState env;
		DaylightLookType look;
		IonStormClass::Render_Daylight_Look(look);
		float atmo_rain = 0.0f;
		float atmo_snow = 0.0f;
		float atmo_dust = 0.0f;
		float atmo_wind = 0.0f;
		bool atmo_bliz = false;
		IonStormClass::Render_Atmo_Weather(atmo_rain, atmo_snow, atmo_dust, atmo_wind, atmo_bliz);

		env.Env = IonStormClass::Render_Env();
		env.IsMutated = IonStormClass::Render_Is_Mutated();
		env.Hour = look.Hour;
		env.Moon = look.Moon;
		env.Rain = std::max(IonStormClass::Render_Is_Blizzard() ? 0.0f : (static_cast<float>(IonStormClass::Weather_Precip_Level()) / 1024.0f), atmo_rain);
		env.Snow = std::max(IonStormClass::Render_Is_Blizzard() ? std::max(IonStormClass::Render_Blizzard_Level(), static_cast<float>(IonStormClass::Weather_Precip_Level()) / 1024.0f) : 0.0f, atmo_snow);
		env.Dust = std::max(IonStormClass::Render_Dust_Level(), atmo_dust);
		env.WindStorm = std::max(IonStormClass::Render_Wind_Storm(), atmo_wind);
		env.IonLevel = static_cast<float>(IonStormClass::Weather_Ion_Level()) / 1024.0f;
		env.IonActive = IonStormClass::Is_Ion_Storm_Active();
		env.IonWarning = IonStormClass::Sim_Ion_Warning_Frames() > 0;
		IonStormClass::Render_Wind(env.WindEast, env.WindNorth);
		env.Zoom = Camera_Zoom();
		env.ReduceFlashes = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED);
		env.ModeOverride = static_cast<BirdMath::Mode>(std::clamp(IonStormClass::Render_Birds_Mode(), 0, 3));
		return env;
	}

	int Count_Active(Species sp, bool only_ambient)
	{
		int n = 0;
		for (Bird const & b : _Birds) {
			if (b.Active && b.Kind == sp && (!only_ambient || (!b.Flushing && !b.Exodus))) {
				++n;
			}
		}
		return n;
	}

	Bird * Alloc_Bird(bool allow_steal_ambient)
	{
		for (Bird & b : _Birds) {
			if (!b.Active) {
				return &b;
			}
		}
		if (allow_steal_ambient) {
			for (Bird & b : _Birds) {
				if (b.Active && !b.Flushing && !b.Exodus && b.Kind != BirdMath::SPECIES_EAGLE) {
					return &b;
				}
			}
		}
		return nullptr;
	}

	void Try_Call(Species sp, float cx, float cy, double now_s)
	{
		if (sp == BirdMath::SPECIES_RAVEN) {
			if (now_s - _LastCrowCallS < 6.0) {
				return;
			}
			_LastCrowCallS = now_s;
		} else if (sp == BirdMath::SPECIES_EAGLE) {
			if (now_s - _LastHawkCallS < 25.0) {
				return;
			}
			_LastHawkCallS = now_s;
		} else if (sp == BirdMath::SPECIES_GULL) {
			if (now_s - _LastGullCallS < 10.0) {
				return;
			}
			_LastGullCallS = now_s;
		} else {
			return;
		}
		Coord const at = Cell_Float_To_Coord(cx, cy, 240.0f);
		if (Is_Bird_Visible(at)) {
			Ambience::Bird_Call(static_cast<int>(sp), at);
		}
	}

	void Spawn_Flush_Raven(float x, float y, float dir_x, float dir_y, bool exodus)
	{
		Bird * b = Alloc_Bird(true);
		if (b == nullptr) {
			return;
		}
		float const angle = std::atan2(dir_y, dir_x) + Rand_Range(-0.55f, 0.55f);
		*b = Bird();
		b->Active = true;
		b->Flushing = true;
		b->Exodus = exodus;
		b->Kind = BirdMath::SPECIES_RAVEN;
		b->X = x + Rand_Range(-0.9f, 0.9f);
		b->Y = y + Rand_Range(-0.9f, 0.9f);
		b->AnchorX = b->X;
		b->AnchorY = b->Y;
		b->Heading = angle;
		b->Speed = Rand_Range(exodus ? 1.75f : 1.55f, 1.90f);
		b->Vx = std::cos(angle) * b->Speed;
		b->Vy = std::sin(angle) * b->Speed;
		b->Alt = Rand_Range(700.0f, 820.0f);
		b->TargetAlt = Rand_Range(780.0f, 1080.0f);
		b->SpanPx = Rand_Range(6.5f, 8.0f);
		b->Life = exodus ? Rand_Range(4.5f, 6.0f) : Rand_Range(3.6f, 5.0f);
		b->Seed = Next_Rand();
	}

	void Spawn_Flush_Jay(float x, float y, float dir_x, float dir_y, float goal_x, float goal_y)
	{
		Bird * b = Alloc_Bird(true);
		if (b == nullptr) {
			return;
		}
		float const angle = std::atan2(dir_y, dir_x) + Rand_Range(-0.35f, 0.35f);
		*b = Bird();
		b->Active = true;
		b->Flushing = true;
		b->Kind = BirdMath::SPECIES_JAY;
		b->X = x + Rand_Range(-0.5f, 0.5f);
		b->Y = y + Rand_Range(-0.5f, 0.5f);
		b->AnchorX = b->X;
		b->AnchorY = b->Y;
		b->GoalX = goal_x;
		b->GoalY = goal_y;
		b->Heading = angle;
		b->Speed = Rand_Range(1.55f, 1.90f);
		b->Vx = std::cos(angle) * b->Speed;
		b->Vy = std::sin(angle) * b->Speed;
		b->Alt = Rand_Range(650.0f, 750.0f);
		b->TargetAlt = Rand_Range(760.0f, 900.0f);
		b->SpanPx = Rand_Range(5.2f, 6.2f);
		b->Life = Rand_Range(2.4f, 3.6f);
		b->Seed = Next_Rand();
	}

	void Spawn_Ambient_Bird(Species sp, EcologyBlock const & blk, std::vector<int> const & visible_blocks)
	{
		Bird * b = Alloc_Bird(false);
		if (b == nullptr) {
			return;
		}
		*b = Bird();
		b->Active = true;
		b->Kind = sp;
		b->Seed = Next_Rand();
		b->OrbitDir = (Next_Rand() < 0.5f) ? -1.0f : 1.0f;
		b->OrbitPhase = Rand_Range(0.0f, TWO_PI);

		if (sp == BirdMath::SPECIES_JAY) {
			b->X = blk.SampleTreeX;
			b->Y = blk.SampleTreeY;
			b->AnchorX = blk.SampleTreeX;
			b->AnchorY = blk.SampleTreeY;
			b->GoalX = blk.SampleTreeX + Rand_Range(-3.0f, 3.0f);
			b->GoalY = blk.SampleTreeY + Rand_Range(-3.0f, 3.0f);
			for (int candidate_idx : visible_blocks) {
				EcologyBlock const & cand = _Eco.Blocks[candidate_idx];
				if (&cand == &blk || !BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_JAY, cand)) {
					continue;
				}
				float const d = std::hypot(cand.SampleTreeX - b->X, cand.SampleTreeY - b->Y);
				if (d >= 2.0f && d <= 9.0f) {
					b->GoalX = cand.SampleTreeX;
					b->GoalY = cand.SampleTreeY;
					break;
				}
			}
			b->Heading = std::atan2(b->GoalY - b->Y, b->GoalX - b->X);
			b->Speed = BirdMath::Cruise_Speed(sp, Next_Rand());
			b->Alt = Rand_Range(640.0f, 740.0f);
			b->TargetAlt = Rand_Range(700.0f, 820.0f);
			b->SpanPx = Rand_Range(5.2f, 6.2f);
			b->Life = Rand_Range(3.2f, 5.5f);
		} else if (sp == BirdMath::SPECIES_GULL) {
			b->AnchorX = blk.SampleWaterX;
			b->AnchorY = blk.SampleWaterY;
			b->OrbitRadius = Rand_Range(3.2f, 5.6f);
			b->X = b->AnchorX + std::cos(b->OrbitPhase) * b->OrbitRadius;
			b->Y = b->AnchorY + std::sin(b->OrbitPhase) * b->OrbitRadius * 0.6f;
			b->Heading = b->OrbitPhase + b->OrbitDir * 1.57f;
			b->Speed = BirdMath::Cruise_Speed(sp, Next_Rand());
			b->Alt = Rand_Range(720.0f, 940.0f);
			b->TargetAlt = b->Alt;
			b->SpanPx = Rand_Range(6.5f, 8.0f);
			b->Life = Rand_Range(18.0f, 30.0f);
		} else if (sp == BirdMath::SPECIES_EAGLE) {
			bool const use_tree = (blk.Trees >= 2 && blk.SampleTreeX > 0.0f);
			b->AnchorX = use_tree ? blk.SampleTreeX : blk.SampleWaterX;
			b->AnchorY = use_tree ? blk.SampleTreeY : blk.SampleWaterY;
			b->OrbitRadius = Rand_Range(6.5f, 10.5f);
			b->X = b->AnchorX + std::cos(b->OrbitPhase) * b->OrbitRadius;
			b->Y = b->AnchorY + std::sin(b->OrbitPhase) * b->OrbitRadius;
			b->Heading = b->OrbitPhase + b->OrbitDir * 1.57f;
			b->Speed = BirdMath::Cruise_Speed(sp, Next_Rand());
			b->Alt = Rand_Range(920.0f, 1320.0f);
			b->TargetAlt = b->Alt;
			b->SpanPx = Rand_Range(9.5f, 11.5f);
			b->Life = Rand_Range(28.0f, 44.0f);
			Try_Call(BirdMath::SPECIES_EAGLE, b->X, b->Y, RenderInterp::Game_Seconds());
		} else {
			// Ambient or cooled-ruin raven.
			b->AnchorX = (blk.SampleTreeX > 0.0f) ? blk.SampleTreeX : (blk.SampleWaterX > 0.0f ? blk.SampleWaterX : 0.0f);
			b->AnchorY = (blk.SampleTreeY > 0.0f) ? blk.SampleTreeY : (blk.SampleWaterY > 0.0f ? blk.SampleWaterY : 0.0f);
			b->OrbitRadius = Rand_Range(4.0f, 7.0f);
			b->X = b->AnchorX + std::cos(b->OrbitPhase) * b->OrbitRadius;
			b->Y = b->AnchorY + std::sin(b->OrbitPhase) * b->OrbitRadius;
			b->Heading = b->OrbitPhase + b->OrbitDir * 1.57f;
			b->Speed = BirdMath::Cruise_Speed(sp, Next_Rand());
			b->Alt = Rand_Range(800.0f, 1040.0f);
			b->TargetAlt = b->Alt;
			b->SpanPx = Rand_Range(6.5f, 8.0f);
			b->Life = Rand_Range(16.0f, 26.0f);
		}
		b->Vx = std::cos(b->Heading) * b->Speed;
		b->Vy = std::sin(b->Heading) * b->Speed;

		if (!Is_Bird_Visible(Cell_Float_To_Coord(b->X, b->Y, 0.0f))) {
			b->Active = false;
		}
	}

	void Spawn_Goose_Skein(EnvironmentState const & env, std::vector<int> const & visible_blocks)
	{
		if (visible_blocks.empty()) {
			return;
		}
		int const anchor_idx = visible_blocks[static_cast<size_t>(Next_Rand() * static_cast<float>(visible_blocks.size())) % visible_blocks.size()];
		EcologyBlock const & anchor_blk = _Eco.Blocks[anchor_idx];
		if (!BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_GOOSE, anchor_blk)) {
			return;
		}
		int const bx = anchor_idx % _Eco.BW;
		int const by = anchor_idx / _Eco.BW;
		float const acx = static_cast<float>(_Eco.X0 + bx * BLOCK_CELLS) + static_cast<float>(BLOCK_CELLS) * 0.5f;
		float const acy = static_cast<float>(_Eco.Y0 + by * BLOCK_CELLS) + static_cast<float>(BLOCK_CELLS) * 0.5f;
		if (!Is_Bird_Visible(Cell_Float_To_Coord(acx, acy, 0.0f))) {
			return;
		}

		float const heading = std::atan2(env.WindNorth * -0.35f + Rand_Range(-0.5f, 0.5f), env.WindEast * 0.35f + Rand_Range(-0.5f, 0.5f));
		float const fx = std::cos(heading);
		float const fy = std::sin(heading);
		float const rx = -fy;
		float const ry = fx;
		float const speed = BirdMath::Cruise_Speed(BirdMath::SPECIES_GOOSE, Next_Rand());
		float const alt = Rand_Range(1150.0f, 1420.0f);
		int const count = 5 + static_cast<int>(Next_Rand() * 3.0f);

		for (int i = 0; i < count; ++i) {
			Bird * b = Alloc_Bird(false);
			if (b == nullptr) {
				break;
			}
			int const rank = (i + 1) / 2;
			float const side = (i == 0) ? 0.0f : ((i % 2 == 1) ? 1.0f : -1.0f);
			*b = Bird();
			b->Active = true;
			b->Kind = BirdMath::SPECIES_GOOSE;
			b->X = acx - fx * static_cast<float>(rank) * 1.15f + rx * side * static_cast<float>(rank) * 1.05f;
			b->Y = acy - fy * static_cast<float>(rank) * 1.15f + ry * side * static_cast<float>(rank) * 1.05f;
			b->Heading = heading;
			b->Speed = speed;
			b->Vx = fx * speed;
			b->Vy = fy * speed;
			b->Alt = alt + Rand_Range(-30.0f, 30.0f);
			b->TargetAlt = b->Alt;
			b->SpanPx = Rand_Range(4.2f, 5.0f);
			b->Life = Rand_Range(15.0f, 22.0f);
			b->Seed = Next_Rand();
		}
	}

	void Trigger_Ion_Exodus(std::vector<int> const & visible_blocks)
	{
		float const mid_x = static_cast<float>(_Eco.X0) + static_cast<float>(_Eco.W) * 0.5f;
		float const mid_y = static_cast<float>(_Eco.Y0) + static_cast<float>(_Eco.H) * 0.5f;

		for (Bird & b : _Birds) {
			if (!b.Active || b.Exodus) {
				continue;
			}
			float dx = b.X - mid_x;
			float dy = b.Y - mid_y;
			if (std::hypot(dx, dy) < 0.1f) {
				dx = 1.0f;
				dy = 0.0f;
			}
			b.Flushing = true;
			b.Exodus = true;
			b.Heading = std::atan2(dy, dx);
			b.Speed = 1.90f;
			b.TargetAlt = std::max(b.TargetAlt, 820.0f);
			b.Age = std::min(b.Age, b.Life * 0.25f);
			b.Life = std::max(b.Life, b.Age + 4.5f);
		}

		int flushed_blocks = 0;
		for (int idx : visible_blocks) {
			if (flushed_blocks >= 4) {
				break;
			}
			EcologyBlock const & blk = _Eco.Blocks[idx];
			if (blk.Trees < 2 || blk.Tiberium > 0 || blk.Contamination > 0 || blk.Heat >= 0.25f) {
				continue;
			}
			if (!Is_Bird_Visible(Cell_Float_To_Coord(blk.SampleTreeX, blk.SampleTreeY, 0.0f))) {
				continue;
			}
			float const dx = blk.SampleTreeX - mid_x;
			float const dy = blk.SampleTreeY - mid_y;
			int const n = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 2 : 3;
			for (int k = 0; k < n; ++k) {
				Spawn_Flush_Raven(blk.SampleTreeX, blk.SampleTreeY, dx, dy, true);
			}
			++flushed_blocks;
		}
		if (flushed_blocks > 0) {
			int const first = visible_blocks.front();
			EcologyBlock const & blk = _Eco.Blocks[first];
			if (blk.SampleTreeX > 0.0f) {
				Try_Call(BirdMath::SPECIES_RAVEN, blk.SampleTreeX, blk.SampleTreeY, RenderInterp::Game_Seconds());
			}
		}
	}

	float Wrap_Angle(float a)
	{
		while (a > 3.14159265359f) {
			a -= TWO_PI;
		}
		while (a < -3.14159265359f) {
			a += TWO_PI;
		}
		return a;
	}

	/// How high the trees whose crowns reach over this place rise above the ground, in pixels.
	int Tree_Rise(Coord const & at)
	{
		int rise = 0;
		Cell const middle = at.As_Cell();
		for (int y = -1; y <= 1; ++y) {
			for (int x = -1; x <= 1; ++x) {
				Cell const cell(middle.X + x, middle.Y + y);
				if (!Map.Is_Valid(cell)) {
					continue;
				}
				TerrainClass const * const tree = Map[cell].Cell_Terrain();
				if (tree == nullptr) {
					continue;
				}
				ShapeSet const * const picture = static_cast<ShapeSet const *>(tree->Class->Get_Image_Data());
				int art_w = 0;
				int art_y = 0;
				int pic_h = 0;
				if (picture != nullptr) {
					Rect const art = picture->Get_Rect(0);
					art_w = art.Width;
					art_y = art.Y;
					pic_h = picture->Get_Height();
				} else if (Scen != nullptr) {
					char meta_name[MAX_PATH] = {};
					char meta_fb[MAX_PATH] = {};
					if (tree->Class->IsTheater) {
						_makepath(meta_name, NULL, NULL, tree->Class->Graphic_Name(), Theater_Art_Suffix(tree->Class->Graphic_Name(), Scen->Theater));
						_makepath(meta_fb, NULL, NULL, tree->Class->Graphic_Name(), Theater_Art_Suffix(tree->Class->Graphic_Name(), THEATER_TEMPERATE));
					} else {
						_makepath(meta_name, NULL, NULL, tree->Class->Graphic_Name(), ".SHP");
					}
					ShpMeta::Entry const * const meta = ShpMeta::Find_Loaded(meta_name, meta_fb);
					if (meta == nullptr) {
						continue;
					}
					art_w = meta->Rect0.Width;
					art_y = meta->Rect0.Y;
					pic_h = meta->H;
				} else {
					continue;
				}
				Coord const trunk = tree->Render_Coord();
				if ((x == 0 && y == 0) || BirdMath::Is_Under_Crown(at.X - trunk.X, at.Y - trunk.Y, art_w)) {
					int const step = Tactical::Z_Lepton_To_Pixel(trunk.Z - at.Z) + TreeLift_Pixels(Map[cell]);
					rise = std::max(rise, step + BirdMath::Plant_Rise(pic_h, art_y, tree->Class->Draw_Fudge()));
				}
			}
		}
		return rise;
	}

	void Update_Bird(Bird & b, EnvironmentState const & env, float dt_s)
	{
		b.Age += dt_s;
		if (b.Age >= b.Life) {
			b.Active = false;
			return;
		}

		float desired_x = std::cos(b.Heading);
		float desired_y = std::sin(b.Heading);
		float max_turn = 1.6f;

		if (!b.Flushing && !b.Exodus) {
			if (b.Kind == BirdMath::SPECIES_JAY) {
				float const gx = b.GoalX - b.X;
				float const gy = b.GoalY - b.Y;
				float const dist = std::hypot(gx, gy);
				if (dist > 0.25f) {
					desired_x = gx / dist;
					desired_y = gy / dist;
				}
				max_turn = 2.6f;
			} else if (b.Kind == BirdMath::SPECIES_GULL) {
				b.OrbitPhase += b.OrbitDir * (b.Speed / std::max(b.OrbitRadius, 1.5f)) * dt_s;
				float const tx = b.AnchorX + std::cos(b.OrbitPhase) * b.OrbitRadius;
				float const ty = b.AnchorY + std::sin(b.OrbitPhase * 2.0f) * b.OrbitRadius * 0.48f;
				float const dx = tx - b.X;
				float const dy = ty - b.Y;
				float const dist = std::hypot(dx, dy);
				if (dist > 0.1f) {
					desired_x = dx / dist;
					desired_y = dy / dist;
				}
				max_turn = 1.45f;
			} else if (b.Kind == BirdMath::SPECIES_EAGLE || b.Kind == BirdMath::SPECIES_RAVEN) {
				b.OrbitPhase += b.OrbitDir * (b.Speed / std::max(b.OrbitRadius, 2.0f)) * dt_s;
				float const tx = b.AnchorX + std::cos(b.OrbitPhase) * b.OrbitRadius;
				float const ty = b.AnchorY + std::sin(b.OrbitPhase) * b.OrbitRadius;
				float const dx = tx - b.X;
				float const dy = ty - b.Y;
				float const dist = std::hypot(dx, dy);
				if (dist > 0.1f) {
					desired_x = dx / dist;
					desired_y = dy / dist;
				}
				max_turn = (b.Kind == BirdMath::SPECIES_EAGLE) ? 0.65f : 1.15f;
			} else {
				max_turn = 0.25f;
			}

			// Curve softly away from Tiberium, contamination, and combat heat.
			float avoid_x = 0.0f;
			float avoid_y = 0.0f;
			BirdMath::Compute_Avoidance(b.X, b.Y, _Eco.Blocks.data(), _Eco.BW, _Eco.BH, _Eco.X0, _Eco.Y0, BLOCK_CELLS, avoid_x, avoid_y);
			desired_x += avoid_x * 1.35f;
			desired_y += avoid_y * 1.35f;
		} else if (b.Kind == BirdMath::SPECIES_JAY && !b.Exodus) {
			float const gx = b.GoalX - b.X;
			float const gy = b.GoalY - b.Y;
			float const dist = std::hypot(gx, gy);
			if (dist > 0.3f) {
				desired_x = gx / dist;
				desired_y = gy / dist;
			}
			max_turn = 2.8f;
		} else {
			max_turn = 0.9f;
		}

		float const desired_angle = std::atan2(desired_y, desired_x);
		float const delta = Wrap_Angle(desired_angle - b.Heading);
		float const step = std::clamp(delta, -max_turn * dt_s, max_turn * dt_s);
		b.Heading = Wrap_Angle(b.Heading + step);

		float const turn_rate = (dt_s > 0.0001f) ? (step / dt_s) : 0.0f;
		float const target_bank = std::clamp(turn_rate / 1.4f, -1.0f, 1.0f);
		b.Bank += (target_bank - b.Bank) * std::min(1.0f, dt_s * 5.0f);

		float const wind_scale = (b.Kind == BirdMath::SPECIES_JAY) ? 0.08f : 0.22f;
		b.Vx = std::cos(b.Heading) * b.Speed + env.WindEast * wind_scale;
		b.Vy = std::sin(b.Heading) * b.Speed - env.WindNorth * wind_scale;
		float const speed = std::hypot(b.Vx, b.Vy);
		if (speed > 1.90f) {
			b.Vx *= 1.90f / speed;
			b.Vy *= 1.90f / speed;
		}
		b.X += b.Vx * dt_s;
		b.Y += b.Vy * dt_s;

		float const alt_rate = b.Flushing ? 1.8f : 0.8f;
		b.Alt += (b.TargetAlt - b.Alt) * std::min(1.0f, dt_s * alt_rate);

		Coord const ground = Cell_Float_To_Coord(b.X, b.Y, 0.0f);
		// Smooth absolute altitude so a change in the ground cell cannot move the bird by a whole cliff.
		float target_z = static_cast<float>(ground.Z) + b.Alt;
		float floor_z = static_cast<float>(ground.Z) + 240.0f;
		for (int i = 0; i <= 8; ++i) {
			float const t = static_cast<float>(i) * 0.30f;
			Coord const sample = Cell_Float_To_Coord(b.X + b.Vx * t, b.Y + b.Vy * t);
			Cell const cell = sample.As_Cell();
			if (!Map.Is_Valid(cell) || !Is_Bird_Visible(sample)) {
				continue;
			}
			int clearance = Tactical::Pixel_To_Z_Lepton(Tree_Rise(sample)) + 240;
			BuildingClass const * building = Map[cell].Cell_Building();
			if (building != nullptr && building->Class != nullptr && !building->Class->IsInvisibleInGame
				&& building->Visual_Character() != VISUAL_HIDDEN) {
				Rect const art = building->Class->Get_Draw_Rect();
				int const roof = art.Is_Valid() ? Tactical::Pixel_To_Z_Lepton(std::max(0, -art.Y)) : 0;
				clearance = std::max(clearance, std::max(roof, static_cast<int>(building->Class->Lepton_Dimensions().Z)) + 240);
			}
			// Over the towers and cables of a suspension bridge, as aircraft go (Air_Clear_Pass in aircraft.cpp). A bird is always at its full height.
			int lift = 0;
			Suspension::Query_Air_Lift(sample, Tactical::Z_Lepton_To_Pixel(sample.Z + clearance), 1, 1, lift);
			clearance += Tactical::Pixel_To_Z_Lepton(lift);
			float const required = static_cast<float>(sample.Z + clearance);
			target_z = std::max(target_z, required + 100.0f);
			if (i == 0) {
				floor_z = std::max(floor_z, required);
			}
		}
		float const rate = target_z > b.FlightZ ? 3.5f : 0.85f;
		b.FlightZ = b.FlightZ < 0.0f ? target_z : std::max(floor_z,
			b.FlightZ + (target_z - b.FlightZ) * std::min(1.0f, rate * dt_s));
		bool const vis_now = Is_Bird_Visible(ground);
		Coord const ahead = Cell_Float_To_Coord(b.X + std::cos(b.Heading) * 2.0f, b.Y + std::sin(b.Heading) * 2.0f, 0.0f);
		bool const vis_ahead = Is_Bird_Visible(ahead);
		float const target_clear = vis_now ? (vis_ahead ? 1.0f : 0.45f) : 0.0f;
		b.ShroudFade += (target_clear - b.ShroudFade) * std::min(1.0f, dt_s * (vis_now ? 4.5f : 12.0f));
		if (!vis_now && b.ShroudFade <= 0.02f) {
			b.Active = false;
		}
	}

	float Ground_Shadow_Depth(Coord const & ground, float gx, float gy)
	{
		Cell cell = ground.As_Cell();
		if (TacticalMap != nullptr && TacticalRect.Width > 0 && TacticalRect.Height > 0) {
			int const px = std::clamp(static_cast<int>(gx), 0, TacticalRect.Width - 1);
			int const py = std::clamp(static_cast<int>(gy), 0, TacticalRect.Height - 1);
			Coord const wc = TacticalMap->Pixel_To_Coord(Point2D(px, py));
			if (wc != COORD_NONE && (wc.X != 0 || wc.Y != 0)) {
				Cell const projected = wc.As_Cell();
				if (Map.In_Radar(projected)) {
					cell = projected;
				}
			}
		}
		int stored = 0;
		if (GpuTerrain_Ground_Depth(cell.X, cell.Y, static_cast<int>(gx), static_cast<int>(gy), &stored)) {
			return static_cast<float>(stored) - (32768.0f - std::floor(gy)) - 1.0f;
		}
		return -static_cast<float>(Tactical::Z_Lepton_To_Pixel(ground.Z)) - 1.0f;
	}

	void Sun_Shadow_Vector(float & sh_x, float & sh_y)
	{
		Vector3 const l = VoxelLightSource;
		float const ll = std::sqrt(l.X * l.X + l.Y * l.Y + l.Z * l.Z);
		float sx = -0.45f;
		float sy = -0.35f;
		float sz = 0.82f;
		if (ll >= 1.0e-4f) {
			float up_y = 0.866f;
			float up_z = 0.5f;
			IsoView::View_Up(up_y, up_z);
			float const vx = static_cast<float>(l.X) / ll;
			float const vy = static_cast<float>(l.Y) / ll;
			float const vz = static_cast<float>(l.Z) / ll;
			sx = vx;
			sy = -vy * up_z + vz * up_y;
			sz = std::max(vy * up_y + vz * up_z, 0.28f);
		}
		sh_x = -sx / sz;
		sh_y = -sy / sz;
	}

	bool Building_Shown_To_Player(BuildingClass const & b)
	{
		bool const full_map = !MainWindow || Debug_Map;
		bool const shrouded = !full_map && Map.Is_Shrouded_Apparent(b.Center_Coord());
		bool const fogged = !full_map && Scen != nullptr && Scen->Special.IsFogOfWar && b.IsFogged;
		bool fog_snapshot_drawn = false;
		if (fogged && !shrouded && Map.Is_Valid(b.PositionCell)) {
			FOGGED_OBJECT_LIST const * list = Map[b.PositionCell].FoggedObjects;
			if (list != nullptr) {
				for (int i = 0; i < list->Count(); ++i) {
					FoggedObjectClass const * rec = (*list)[i];
					if (rec != nullptr && rec->RTTI == RTTI_BUILDING && rec->CanDraw && rec->Position.As_Cell() == b.PositionCell) {
						fog_snapshot_drawn = true;
						break;
					}
				}
			}
		}
		bool const cloak_hidden = !full_map && !fogged && b.Visual_Character() == VISUAL_HIDDEN;
		return AirClear::Structure_Visible(full_map, shrouded, fogged, fog_snapshot_drawn, cloak_hidden);
	}

	float Flight_Depth(Coord const & air, float radius)
	{
		Point2D const ref = TacticalMap->Coord_To_Pixel_Absolute(air);
		int const span = static_cast<int>(std::ceil(radius * 1.5f));
		int const air_px = Tactical::Z_Lepton_To_Pixel(air.Z);
		// The canopy stands on an upright plane. BUILDNGZ can also extend forward to the footprint corner.
		int adjust = -air_px - air_px / 3 - span - 12;
		int guard = INT_MIN;
		for (int i = 0; i < Buildings.Count(); ++i) {
			BuildingClass * b = Buildings[i];
			if (b == nullptr || b->IsInLimbo || !b->IsDown || b->Class == nullptr || b->Class->IsInvisibleInGame) {
				continue;
			}
			Coord const corner = b->Render_Coord();
			if (std::abs(corner.X - air.X) > 20 * CELL_LEPTON_W || std::abs(corner.Y - air.Y) > 20 * CELL_LEPTON_H
				|| !Building_Shown_To_Player(*b)) {
				continue;
			}
			Rect const art = b->Class->Get_Draw_Rect();
			Point2D const at = TacticalMap->Coord_To_Pixel_Absolute(corner);
			int const left = at.X + art.X;
			int const top = at.Y + art.Y;
			int const bottom = top + art.Height;
			if (!art.Is_Valid() || !AirClear::Boxes_Overlap(ref.X - span, ref.Y - span, ref.X + span, ref.Y + span,
				left, top, left + art.Width, bottom)) {
				continue;
			}
			Coord const front(corner.X + b->Class->Width() * CELL_LEPTON_W, corner.Y + b->Class->Height() * CELL_LEPTON_H, corner.Z);
			int const bias = HdPictures::Body_ZAdjust(*b->Class, static_cast<ShapeSet const *>(b->Get_Image_Data()))
				- Tactical::Z_Lepton_To_Pixel(b->Height);
			if (AirClear::Must_Win(air_px, Tactical::Z_Lepton_To_Pixel(corner.Z) - art.Y, air.X + air.Y, front.X + front.Y)) {
				int const near_key = AirClear::Structure_Nearness(bottom, TacticalMap->Coord_To_Pixel_Absolute(front).Y, bias, std::max(top, ref.Y - span));
				adjust = std::min(adjust, AirClear::Clamp_For(ref.Y - span, near_key));
			} else if (air.X + air.Y < corner.X + corner.Y) {
				guard = std::max(guard, AirClear::Guard_For(ref.Y + span, bottom, bias));
			}
		}
		// The bridge asks for one row of the bird: its top to stand in front, its bottom to stay behind.
		int unused_clamp = INT_MAX;
		int unused_guard = INT_MIN;
		Suspension::Query_Air_Clamp(air, air_px, 0, adjust, unused_guard, ref - Point2D(0, span),
			ref.X - span, ref.Y - span, ref.X + span, ref.Y + span);
		Suspension::Query_Air_Clamp(air, air_px, 0, unused_clamp, guard, ref + Point2D(0, span),
			ref.X - span, ref.Y - span, ref.X + span, ref.Y + span);
		return static_cast<float>(std::max(adjust, guard));
	}


	void Submit_Bird(Bird const & b, DaylightLookType const & look, EnvironmentState const & env, float now_s)
	{
		if (b.ShroudFade <= 0.01f) {
			return;
		}
		Coord const ground = Cell_Float_To_Coord(b.X, b.Y, 0.0f);
		// Do not hard-return on !Is_Bird_Visible(ground): Update_Bird smoothly ramps b.ShroudFade to 0
		// and deactivates the bird once <= 0.02 so birds entering fog/shroud fade out instead of popping off.
		if (b.FlightZ < 0.0f) {
			return;
		}
		Coord const air(ground.X, ground.Y, static_cast<int>(std::lround(b.FlightZ)));
		float const agl = b.FlightZ - static_cast<float>(ground.Z);
		Coord const ahead(
			std::clamp(ground.X + static_cast<int>(std::lround(b.Vx * 64.0f)), 0, MAP_CELL_W * CELL_LEPTON_W - 1),
			std::clamp(ground.Y + static_cast<int>(std::lround(b.Vy * 64.0f)), 0, MAP_CELL_H * CELL_LEPTON_H - 1),
			air.Z);

		Point2D gp(0, 0);
		Point2D ap(0, 0);
		Point2D fp(0, 0);
		TacticalMap->Coord_To_Pixel(ground, gp);
		TacticalMap->Coord_To_Pixel(air, ap);
		TacticalMap->Coord_To_Pixel(ahead, fp);

		Rect const shown = Camera_Zoom_Shown_Rect();
		int const vx0 = shown.X - TacticalRect.X;
		int const vy0 = shown.Y - TacticalRect.Y;
		int const vx1 = vx0 + shown.Width;
		int const vy1 = vy0 + shown.Height;
		if (ap.X < vx0 - 64 || ap.X > vx1 + 64 || ap.Y < vy0 - 64 || ap.Y > vy1 + 64) {
			return;
		}

		float ux = static_cast<float>(fp.X - ap.X);
		float uy = static_cast<float>(fp.Y - ap.Y);
		float const ulen = std::hypot(ux, uy);
		if (ulen < 1.0e-3f) {
			ux = 1.0f;
			uy = 0.0f;
		} else {
			ux /= ulen;
			uy /= ulen;
		}

		float const age_frac = std::clamp(b.Age / std::max(b.Life, 0.1f), 0.0f, 1.0f);
		float const alpha = BirdMath::Altitude_Alpha(b.Kind, age_frac, agl, b.ShroudFade, env.Zoom);
		if (alpha <= 0.01f) {
			return;
		}

		float const flap = BirdMath::Flap_Value(b.Kind, now_s, b.Seed, b.Flushing, env.ReduceFlashes);
		float const box_r = b.SpanPx * 1.35f;

		// Soft ground shadow projected along the sun vector with smooth cloud/moon/darkness fade ramps (no threshold snap).
		float const dark_fade = BirdMath::Smoothstep(0.02f, 0.12f, look.ShadowDark);
		float const cover_fade = 1.0f - BirdMath::Smoothstep(0.65f, 0.90f, look.Cover);
		float const moon_fade = 1.0f - BirdMath::Smoothstep(0.45f, 0.75f, look.Moon);
		float const sh_vis = dark_fade * cover_fade * moon_fade;
		if (sh_vis > 0.005f) {
			float sh_x = 0.0f;
			float sh_y = 0.0f;
			Sun_Shadow_Vector(sh_x, sh_y);
			float const alt_px = static_cast<float>(Tactical::Z_Lepton_To_Pixel(static_cast<int>(std::lround(agl))));
			float const sx = static_cast<float>(gp.X) + sh_x * alt_px * 0.65f * look.ShadowStretch;
			float const sy = static_cast<float>(gp.Y) + sh_y * alt_px * 0.35f * look.ShadowStretch;
			float const alt_fade = 1.0f - 0.62f * BirdMath::Smoothstep(350.0f, 1500.0f, agl);
			float const sh_alpha = alpha * look.ShadowDark * sh_vis * 0.52f * alt_fade;
			if (sh_alpha > 0.004f) {
				GpuCfxShape sh;
				sh.List = GPU_CFX_GROUND;
				sh.Blend = GPU_CFX_ALPHA;
				sh.Kind = GPU_CFX_BIRD;
				sh.Seed = b.Seed;
				sh.Age = age_frac;
				sh.Time = now_s;
				sh.R = 0.04f;
				sh.G = 0.05f;
				sh.B = 0.08f;
				sh.A = sh_alpha;
				sh.P[0] = b.SpanPx * 1.08f;
				sh.P[1] = -100.0f;
				sh.P[2] = static_cast<float>(b.Kind);
				sh.P[3] = b.Bank;
				sh.P[4] = flap;
				float const sh_z = Ground_Shadow_Depth(ground, sx, sy);
				GpuCfx_Oriented(sh, sx, sy, ux, uy, -box_r * 1.08f, box_r * 1.08f, box_r * 1.08f, sh_z, sh_z);
			}
		}

		// Desaturated species palette softly faded toward atmospheric fog with altitude.
		float r = 0.12f;
		float g = 0.13f;
		float bl = 0.15f;
		float accent = 0.0f;
		switch (b.Kind) {
			case BirdMath::SPECIES_JAY:
				r = 0.13f; g = 0.15f; bl = 0.19f; accent = 0.65f;
				break;
			case BirdMath::SPECIES_RAVEN:
				r = 0.11f; g = 0.12f; bl = 0.14f; accent = 0.0f;
				break;
			case BirdMath::SPECIES_GULL:
				r = 0.72f; g = 0.74f; bl = 0.76f; accent = 0.88f;
				break;
			case BirdMath::SPECIES_EAGLE:
				r = 0.20f; g = 0.18f; bl = 0.16f; accent = 0.70f;
				break;
			case BirdMath::SPECIES_GOOSE:
				r = 0.26f; g = 0.25f; bl = 0.24f; accent = 0.0f;
				break;
			default:
				break;
		}
		float const haze = 0.36f * BirdMath::Smoothstep(420.0f, 1600.0f, agl);
		r = r + (look.FogRgb[0] - r) * haze;
		g = g + (look.FogRgb[1] - g) * haze;
		bl = bl + (look.FogRgb[2] - bl) * haze;

		GpuCfxShape s;
		s.List = GPU_CFX_WORLD;
		s.Blend = GPU_CFX_ALPHA;
		s.Kind = GPU_CFX_BIRD;
		s.Seed = b.Seed;
		s.Age = age_frac;
		s.Time = now_s;
		s.R = r;
		s.G = g;
		s.B = bl;
		s.A = alpha;
		s.P[0] = b.SpanPx;
		s.P[1] = flap;
		s.P[2] = static_cast<float>(b.Kind);
		s.P[3] = b.Bank;
		s.P[4] = accent;
		float const z = Flight_Depth(air, box_r);
		GpuCfx_Oriented(s, static_cast<float>(ap.X), static_cast<float>(ap.Y), ux, uy, -box_r, box_r, box_r, z, z);
	}

	void Spawn_Ambient_Tick(EnvironmentState const & env, float eco_mult, std::vector<int> const & visible_blocks, float dt_s)
	{
		if (eco_mult <= 0.02f || env.IonWarning || env.IonActive || visible_blocks.empty()) {
			return;
		}
		_AmbientTimer -= dt_s;
		_GooseTimer -= dt_s;

		if (_GooseTimer <= 0.0f) {
			_GooseTimer = Rand_Range(100.0f, 180.0f);
			if (!env.IsMutated && eco_mult > 0.35f && Count_Active(BirdMath::SPECIES_GOOSE, false) == 0) {
				Spawn_Goose_Skein(env, visible_blocks);
			}
		}

		if (_AmbientTimer > 0.0f) {
			return;
		}
		int total_ambient = 0;
		for (Bird const & b : _Birds) {
			if (b.Active && !b.Flushing && !b.Exodus) {
				++total_ambient;
			}
		}
		float const interval = (total_ambient < 4) ? Rand_Range(0.35f, 0.75f) : Rand_Range(1.2f, 2.4f);
		_AmbientTimer = interval / std::max(eco_mult, 0.35f);

		bool const allow_full_fauna = !env.IsMutated;
		int const cap_jay = allow_full_fauna ? static_cast<int>(std::lround(5.0f * eco_mult)) : 0;
		int const cap_gull = allow_full_fauna ? static_cast<int>(std::lround(6.0f * eco_mult)) : 0;
		int const cap_eagle = allow_full_fauna ? std::clamp(static_cast<int>(std::lround(2.0f * eco_mult)), 0, 2) : 0;
		int const cap_raven = std::max(env.ModeOverride == BirdMath::MODE_NONE ? 0 : 1, static_cast<int>(std::lround(2.0f * eco_mult)));

		// Sample a random visible block and populate matching species under cap.
		int const start = static_cast<int>(Next_Rand() * static_cast<float>(visible_blocks.size())) % static_cast<int>(visible_blocks.size());
		for (int attempt = 0; attempt < std::min(6, static_cast<int>(visible_blocks.size())); ++attempt) {
			int const idx = visible_blocks[(start + attempt) % visible_blocks.size()];
			EcologyBlock const & blk = _Eco.Blocks[idx];
			if (Count_Active(BirdMath::SPECIES_JAY, true) < cap_jay && BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_JAY, blk)) {
				Spawn_Ambient_Bird(BirdMath::SPECIES_JAY, blk, visible_blocks);
				return;
			}
			if (Count_Active(BirdMath::SPECIES_GULL, true) < cap_gull && BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_GULL, blk)) {
				Spawn_Ambient_Bird(BirdMath::SPECIES_GULL, blk, visible_blocks);
				if (Next_Rand() < 0.25f) {
					Try_Call(BirdMath::SPECIES_GULL, blk.SampleWaterX, blk.SampleWaterY, RenderInterp::Game_Seconds());
				}
				return;
			}
			if (Count_Active(BirdMath::SPECIES_EAGLE, true) < cap_eagle && BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_EAGLE, blk)) {
				Spawn_Ambient_Bird(BirdMath::SPECIES_EAGLE, blk, visible_blocks);
				return;
			}
			if (Count_Active(BirdMath::SPECIES_RAVEN, true) < cap_raven && blk.CooledRuinTimer >= 90.0f
				&& BirdMath::Block_Clean_For_Species(BirdMath::SPECIES_RAVEN, blk)) {
				Spawn_Ambient_Bird(BirdMath::SPECIES_RAVEN, blk, visible_blocks);
				return;
			}
		}
	}

} // namespace


void GpuBirds::Clear(void)
{
	for (Bird & b : _Birds) {
		b = Bird();
	}
	_Eco = EcologyMap();
	_LastClockS = -1.0;
	_PrevIonWarning = false;
	_AmbientTimer = 0.8f;
	_GooseTimer = 95.0f;
	_LastCrowCallS = -100.0;
	_LastHawkCallS = -100.0;
	_LastGullCallS = -100.0;
}


void GpuBirds::Disturb(Coord const & at, float strength, float radius_cells)
{
	if (Scen == nullptr || Scen->Theater != THEATER_PACIFICNW || !_Eco.Built || _Eco.Blocks.empty() || TacticalMap == nullptr || !Is_Bird_Visible(at)) {
		return;
	}
	EnvironmentState const env = Sample_Environment();
	if (env.Env != Atmosphere::ENV_PACIFICNW || env.ModeOverride == BirdMath::MODE_NONE) {
		return;
	}

	float const cx = static_cast<float>(at.X) / static_cast<float>(CELL_LEPTON_W);
	float const cy = static_cast<float>(at.Y) / static_cast<float>(CELL_LEPTON_H);

	// Snapshot pre-disturbance heat so only quiet groves flush on first contact.
	int const min_bx = std::max(0, static_cast<int>(std::floor((cx - radius_cells - static_cast<float>(_Eco.X0)) / static_cast<float>(BLOCK_CELLS))));
	int const max_bx = std::min(_Eco.BW - 1, static_cast<int>(std::floor((cx + radius_cells - static_cast<float>(_Eco.X0)) / static_cast<float>(BLOCK_CELLS))));
	int const min_by = std::max(0, static_cast<int>(std::floor((cy - radius_cells - static_cast<float>(_Eco.Y0)) / static_cast<float>(BLOCK_CELLS))));
	int const max_by = std::min(_Eco.BH - 1, static_cast<int>(std::floor((cy + radius_cells - static_cast<float>(_Eco.Y0)) / static_cast<float>(BLOCK_CELLS))));

	bool const quiet_enough = (env.Rain <= 0.65f && env.Snow <= 0.55f && env.Dust <= 0.45f && env.Moon <= 0.85f && !env.IonActive);
	bool crow_called = false;
	double const now_s = RenderInterp::Game_Seconds();

	if (quiet_enough) {
		for (int by = min_by; by <= max_by; ++by) {
			for (int bx = min_bx; bx <= max_bx; ++bx) {
				EcologyBlock const & blk = _Eco.Blocks[by * _Eco.BW + bx];
				if (blk.Heat >= 0.25f) {
					continue;
				}
				if (blk.Trees >= 2 && blk.Tiberium <= 1 && blk.Contamination == 0 && blk.SampleTreeX > 0.0f) {
					Coord const tree_coord = Cell_Float_To_Coord(blk.SampleTreeX, blk.SampleTreeY, 0.0f);
					if (!Is_Bird_Visible(tree_coord)) {
						continue;
					}
					float dx = blk.SampleTreeX - cx;
					float dy = blk.SampleTreeY - cy;
					if (std::hypot(dx, dy) < 0.2f) {
						dx = 1.0f;
						dy = 0.0f;
					}
					int const ravens = env.ReduceFlashes ? 2 : (3 + static_cast<int>(Next_Rand() * 3.0f));
					for (int i = 0; i < ravens; ++i) {
						Spawn_Flush_Raven(blk.SampleTreeX, blk.SampleTreeY, dx, dy, false);
					}
					if (!crow_called) {
						Try_Call(BirdMath::SPECIES_RAVEN, blk.SampleTreeX, blk.SampleTreeY, now_s);
						crow_called = true;
					}
					if (!env.IsMutated && blk.Tiberium == 0 && Next_Rand() < 0.70f) {
						int const jays = env.ReduceFlashes ? 1 : (1 + (Next_Rand() < 0.55f ? 1 : 0));
						float const dlen = std::max(std::hypot(dx, dy), 0.1f);
						float const gx = blk.SampleTreeX + (dx / dlen) * 5.0f;
						float const gy = blk.SampleTreeY + (dy / dlen) * 5.0f;
						for (int i = 0; i < jays; ++i) {
							Spawn_Flush_Jay(blk.SampleTreeX, blk.SampleTreeY, dx, dy, gx, gy);
						}
					}
				}
			}
		}

		// Scatter nearby active gulls outward from coastal disturbances.
		for (Bird & b : _Birds) {
			if (!b.Active || b.Kind != BirdMath::SPECIES_GULL || b.Flushing) {
				continue;
			}
			float const dx = b.X - cx;
			float const dy = b.Y - cy;
			if (std::hypot(dx, dy) <= radius_cells + 3.0f) {
				b.Flushing = true;
				b.Heading = std::atan2(dy, dx);
				b.Speed = 1.85f;
				b.TargetAlt = std::max(b.TargetAlt, 620.0f);
				b.Life = std::min(b.Life, b.Age + 4.0f);
			}
		}
	}

	BirdMath::Apply_Disturbance(_Eco.Blocks.data(), _Eco.BW, _Eco.BH, _Eco.X0, _Eco.Y0, BLOCK_CELLS, cx, cy, radius_cells, strength);
}


void GpuBirds::Render(void)
{
	if (!GpuCfx_Recording() || TacticalMap == nullptr || Scen == nullptr) {
		return;
	}

	if (Scen->Theater != THEATER_PACIFICNW || IonStormClass::Render_Env() != Atmosphere::ENV_PACIFICNW) {
		if (_Eco.Built) {
			Clear();
		}
		return;
	}

	double const raw_now = RenderInterp::Game_Seconds();
	float dt_s = 0.0f;
	if (_LastClockS < 0.0) {
		_LastClockS = raw_now;
	} else {
		dt_s = static_cast<float>(std::clamp(raw_now - _LastClockS, 0.0, 0.10));
		_LastClockS = raw_now;
	}
	float const now_s = static_cast<float>(std::fmod(std::max(0.0, raw_now), 10000.0));

	static std::vector<int> visible_blocks;
	Ensure_Map_And_Refresh(visible_blocks);
	if (_Eco.Blocks.empty()) {
		return;
	}

	EnvironmentState const env = Sample_Environment();
	if (env.ModeOverride == BirdMath::MODE_NONE) {
		for (Bird & b : _Birds) {
			b.Active = false;
		}
		_PrevIonWarning = env.IonWarning;
		return;
	}

	if (dt_s > 0.0f) {
		BirdMath::Decay_Heat(_Eco.Blocks.data(), static_cast<int>(_Eco.Blocks.size()), dt_s);
	}

	if (env.IonWarning && !_PrevIonWarning) {
		Trigger_Ion_Exodus(visible_blocks);
	}
	_PrevIonWarning = env.IonWarning;

	float const eco_mult = BirdMath::Ecology_Multiplier(env);
	if (dt_s > 0.0f) {
		Spawn_Ambient_Tick(env, eco_mult, visible_blocks, dt_s);
	}

	DaylightLookType look;
	IonStormClass::Render_Daylight_Look(look);
	for (Bird & b : _Birds) {
		if (!b.Active) {
			continue;
		}
		if (dt_s > 0.0f) {
			Update_Bird(b, env, dt_s);
		}
		if (b.Active) {
			Submit_Bird(b, look, env, now_s);
		}
	}
}
