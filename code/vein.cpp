/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#define INCLUDE_COM
#include "always.h"

#include "vein.h"
#include "veins3d.h"

#include "_map.h"
#include "_mixfile.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_theater.h"
#include "achievements.h"
#include "astar.h"
#include "ccrand.h"
#include "cell.h"
#include "cliffcollapse.h"
#include "draw.h"
#include "globals.h"
#include "house.h"
#include "incdec.h"
#include "inline.h"
#include "isotype.h"
#include "lightcon.h"
#include "mixfile.h"
#include "mouse.h"
#include "overtype.h"
#include "particle.h"
#include "partsys.h"
#include "ptype.h"
#include "rulegate.h"
#include "rules.h"
#include "savestream.h"
#include "scenario.h"
#include "scheme.h"
#include "spatialaudio.h"
#include "spritefx.h"
#include "stimer.h"
#include "sun.h"
#include "swizzle.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "terrtype.h"
#include "tiberium.h"
#include "tracker.h"
#include "vector.h"
#include "veinslope.h"

#include "ramp.hh"

#include <cstdio>
#include <cstring>
#include <vector>
#include <algorithm>

DynamicVectorClass<VeinholeMonsterClass *> VeinholeMonsterClass::VeinholeMonsters;

void const * VeinholeMonsterClass::MonsterShape = NULL;
static bool * GlobalGrowthState = NULL;


static int Pit_Rim_Height(Cell const & center)
{
	int const base_height = Map[center].Height;
	for (int dir = 0; dir < 4; ++dir) {
		Cell const adj(center.X + VeinSlope::CARDINAL_DX[dir], center.Y + VeinSlope::CARDINAL_DY[dir]);
		if (Map.Is_Valid(adj) && Map[adj].Ramp != RAMP_NONE) {
			return base_height + 1;
		}
	}
	return base_height;
}


static void Compute_Monster_Slope_Depths(VeinholeMonsterClass const & monster, int rim_height, int max_reach, std::vector<int> & depths)
{
	int const cell_count = Map_Cell_Count();
	auto in_patch = [&](int x, int y) {
		Cell const c(x, y);
		if (!Map.Is_Valid(c)) {
			return false;
		}
		int const idx = Map_Cell_Index(c);
		return idx >= 0 && idx < cell_count && monster.GrowthState != NULL && monster.GrowthState[idx] && Map[c].Overlay == OVERLAY_VEINS;
	};
	auto index_of = [](int x, int y) { return Map_Cell_Index(Cell(x, y)); };
	auto ramp_at = [](int x, int y) { return int(Map[Cell(x, y)].Ramp); };
	auto height_at = [](int x, int y) { return int(Map[Cell(x, y)].Height); };
	VeinSlope::Compute_Slope_Depths(monster.CellID.X, monster.CellID.Y, rim_height, max_reach, cell_count, in_patch, index_of, ramp_at, height_at, depths);
}


static int Resolve_Monster_Cell_Depth(VeinholeMonsterClass const & monster, Cell const & cell, int rim_height, std::vector<int> const & depths)
{
	int const cell_count = Map_Cell_Count();
	auto is_valid = [](int x, int y) { return Map.Is_Valid(Cell(x, y)); };
	auto index_of = [](int x, int y) { return Map_Cell_Index(Cell(x, y)); };
	auto ramp_at = [](int x, int y) { return int(Map[Cell(x, y)].Ramp); };
	auto height_at = [](int x, int y) { return int(Map[Cell(x, y)].Height); };
	return VeinSlope::Resolve_Cell_Slope_Depth(cell.X, cell.Y, monster.CellID.X, monster.CellID.Y, rim_height, cell_count, depths, is_valid, index_of, ramp_at, height_at);
}


static bool Has_Unclaimed_Growable_Neighbor(Cell const & cell, int cell_depth, int max_reach)
{
	int const cell_count = Map_Cell_Count();
	CellClass & src = Map[cell];
	for (FacingType facing = FACING_FIRST; facing < FACING_COUNT; facing = (FacingType)(facing + FACING_90)) {
		Cell const adjacent = src.Adjacent_Cell(facing).CellID;
		if (!Map.In_Local_Radar(adjacent)) {
			continue;
		}
		CellClass & adj_cell = Map[adjacent];
		if (abs(adj_cell.Height - src.Height) >= 2) {
			continue;
		}
		int const cindex = Map_Cell_Index(adjacent);
		if (cindex < 0 || cindex >= cell_count) {
			continue;
		}
		if (adj_cell.Can_Place_Veins() && !GlobalGrowthState[cindex] && VeinSlope::Can_Spread_To(cell_depth, src.Height, adj_cell.Ramp, adj_cell.Height, max_reach)) {
			return true;
		}
	}
	return false;
}


static void Propagate_Monster_Slope_Depth(VeinholeMonsterClass & monster, Cell const & start, int start_depth, int max_reach, std::vector<int> & depths)
{
	int const cell_count = Map_Cell_Count();
	auto in_patch = [&](int x, int y) {
		Cell const c(x, y);
		if (!Map.Is_Valid(c)) {
			return false;
		}
		int const idx = Map_Cell_Index(c);
		return idx >= 0 && idx < cell_count && monster.GrowthState != NULL && monster.GrowthState[idx] && Map[c].Overlay == OVERLAY_VEINS;
	};
	auto index_of = [](int x, int y) { return Map_Cell_Index(Cell(x, y)); };
	auto ramp_at = [](int x, int y) { return int(Map[Cell(x, y)].Ramp); };
	auto height_at = [](int x, int y) { return int(Map[Cell(x, y)].Height); };
	auto on_improved = [&](int nx, int ny, int nd) {
		Cell c(nx, ny);
		CellClass const & cc = Map[c];
		if (cc.Overlay == OVERLAY_VEINS && cc.OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN && monster.GrowthCount < Rule->MaxVeinholeGrowth) {
			if (Has_Unclaimed_Growable_Neighbor(c, nd, max_reach) && !monster.GrowthQueue->Contains(CellNode(c))) {
				monster.GrowthNodes[monster.GrowthCount].Element = c;
				monster.GrowthNodes[monster.GrowthCount].Score = float(Frame / 50 + abs(Scen->RandomNumber() % 50) + 1);
				monster.GrowthQueue->Insert(monster.GrowthNodes[monster.GrowthCount++]);
			}
		}
	};
	VeinSlope::Propagate_Improved_Depths(start.X, start.Y, start_depth, max_reach, cell_count, depths, in_patch, index_of, ramp_at, height_at, on_improved);
}


/// <summary>
/// Creates a veinhole monster in preparation for loading a saved game.
/// The monster's own state arrives from the save game stream, but the growth records
/// are allocated fresh here since the pointers that were saved are meaningless now.
/// </summary>
VeinholeMonsterClass::VeinholeMonsterClass(void) :
	BASECLASS(),
	GrowthCount(0),
	GrowthQueue(NULL),
	GrowthNodes(NULL),
	GrowthTimer(0),
	GrowthState(NULL),
	CurrentState(IDLE),
	DesiredState(IDLE),
	Control(),
	LogicTimer(0),
	CellID(0, 0),
	ShapeFrame(0),
	IsDead(false),
	IsToPuffGas(false),
	VeinCount(0)
{
	VeinholeMonsters.Add(this);
	GrowthNodes = new CellNode[Rule->MaxVeinholeGrowth];
	GrowthQueue = new PriorityQueueClass<CellNode>(Rule->MaxVeinholeGrowth);
	GrowthQueue->Clear();
	if (GlobalGrowthState == NULL) {
		GlobalGrowthState = new bool [Map_Cell_Count()];
	}
	GrowthState = new bool [Map_Cell_Count()];
}


/// <summary>
/// Creates a veinhole monster at the cell specified.
/// The ground around the monster is sunk into a pit and ramped down to meet the terrain
/// beyond, and the records it needs to tend its own veins are allocated. A monster that
/// cannot be accommodated at the location is left in limbo and never joins the game.
/// </summary>
/// <param name="cell">The cell to place the center of the monster at.</param>
VeinholeMonsterClass::VeinholeMonsterClass(Cell const & cell) :
	BASECLASS(),
	GrowthCount(0),
	GrowthQueue(NULL),
	GrowthNodes(NULL),
	GrowthTimer(Rule->VeinholeGrowthRate),
	GrowthState(NULL),
	CurrentState(IDLE),
	DesiredState(IDLE),
	Control(),
	LogicTimer(0),
	CellID(cell),
	ShapeFrame(0),
	IsDead(NULL),
	IsToPuffGas(NULL),
	VeinCount(0)
{
	Create_ID();

	if (Can_Monster_Go_Here(cell)) {
		VeinholeMonsters.Add(this);

		if (!ScenarioInit) {
			static char _ramps[3][3] = {
				/// X - 1          X          X + 1
				{ RAMP_MID_SE, RAMP_SOUTH, RAMP_MID_SW }, /// Y - 1
				{ RAMP_EAST,   RAMP_NONE,  RAMP_WEST   }, // Y
				{ RAMP_MID_NE, RAMP_NORTH, RAMP_MID_NW }, /// Y + 1
			};
			CliffFX::SoilCause const cause(SoilMath::CAUSE_VEINHOLE);	// Render only.
			for (int y = -1; y <= 1; y++) {
				for (int x = -1; x <= 1; x++) {
					CellClass * cellptr = &Map[cell + Cell(x, y)];
					CliffFX::Soil_Begin(*cellptr);	// Render only: the pit sinks with the soil collapse effect.
					cellptr->Ramp = _ramps[y + 1][x + 1];
					if (cellptr->Ramp > RAMP_NONE) {
						cellptr->ITType = IsometricTileType(cellptr->Ramp + IsometricTileTypeClass::RampStart - 1);
					} else {
						cellptr->ITType = ISOTILE_CLEAR;
					}
					cellptr->SubTile = 0;
					cellptr->Height--;
					CliffFX::Soil_End(*cellptr);
				}
			}
			Map.Cliff_Leap_Reset();
		}

		Control.Set_Rate(4);
		Control.Set_Step(0);
		Control.Set_Stage(-1);

		GrowthNodes = new CellNode[Rule->MaxVeinholeGrowth];
		GrowthQueue = new PriorityQueueClass<CellNode>(Rule->MaxVeinholeGrowth);
		GrowthQueue->Clear();

		if (GlobalGrowthState == NULL) {
			GlobalGrowthState = new bool[Map_Cell_Count()];
		}
		GrowthState = new bool[Map_Cell_Count()];

		Coord coord = cell.As_Coord();
		coord.Z = Map.Get_Height_GL(coord);
		Unlimbo(coord);

		Strength = Rule->VeinholeTypeClass->MaxStrength;

		TargetTracker.Add_Index(Fetch_ID(), this);
	}
}


/// <summary>
/// Destroys this veinhole monster and scrubs its veins off the map.
/// The cells around the veinhole are stripped of their vein overlay and flagged for
/// redraw, and the monster is detached from everything that was tracking it.
/// </summary>
VeinholeMonsterClass::~VeinholeMonsterClass(void)
{
	int const reach = RuleGate::Veinhole_Death_Withers_All() ? 3 : 2;
	for (int x = -reach; x <= reach; x++) {
		for (int y = -reach; y <= reach; y++) {
			if (std::abs(x) == 3 && std::abs(y) == 3) {
				continue;
			}
			Cell const cell(CellID + Cell(x, y));
			if (!Map.Is_Valid(cell)) {
				continue;
			}

			int const cellid = Map_Cell_Index(cell);
			bool const in_inner = (std::abs(x) <= 2 && std::abs(y) <= 2);
			bool const owned_here = (GrowthState != NULL && cellid >= 0 && cellid < Map_Cell_Count() && GrowthState[cellid]);
			if (!in_inner && !owned_here) {
				continue;
			}

			bool owned_by_other_live = false;
			if (!in_inner && cellid >= 0 && cellid < Map_Cell_Count()) {
				for (int i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
					VeinholeMonsterClass const * other = VeinholeMonsters[i];
					if (other != NULL && other != this && !other->IsDead && other->GrowthState != NULL && other->GrowthState[cellid]) {
						owned_by_other_live = true;
						break;
					}
				}
			}

			if (cellid >= 0 && cellid < Map_Cell_Count()) {
				if (GrowthState != NULL) {
					GrowthState[cellid] = false;
				}
				if (GlobalGrowthState != NULL && !owned_by_other_live) {
					GlobalGrowthState[cellid] = false;
				}
			}

			if (!owned_by_other_live) {
				CellClass * cellptr = &Map[cell];
				if (cellptr->Overlay == OVERLAY_VEINS || (cellptr->Overlay != OVERLAY_NONE && OverlayTypes[cellptr->Overlay]->IsVeins)) {
					Map.Radar_Background(cellptr->CellID);
					Point2D point(TacticalRect.Top_Left());
					TacticalMap->Register_Dirty_Area(Union(cellptr->Overlay_Render_Rect(), cellptr->Overlay_Shadow_Render_Rect()) - point);
					cellptr->Overlay = OVERLAY_NONE;
					cellptr->OverlayData = 0;
				}
			}
		}
	}

	IsInLimbo = true;
	IsDown = false;

	Detach_This_From_All(this);

	Clear_Growth();

	VeinholeMonsters.Delete(this);
	TargetTracker.Remove_Index(Fetch_ID());
}


/// <summary>
/// Finds the veinhole monster that sits at the cell specified.
/// </summary>
/// <returns>Returns with a pointer to the monster found, or NULL if there is none there.</returns>
VeinholeMonsterClass * VeinholeMonsterClass::Get_Monster_At(Cell const & cell)
{
	for (int i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
		if (VeinholeMonsters[i]->CellID == cell) {
			return(VeinholeMonsters[i]);
		}
	}
	return(NULL);
}


/// <summary>
/// Finds the veinhole monster that owns the veins at the cell specified.
/// </summary>
/// <returns>Returns with a pointer to the monster that grew the veins there, or NULL if
/// no monster lays claim to that cell.</returns>
VeinholeMonsterClass * VeinholeMonsterClass::Get_Vein_Owner_At(Cell const & cell)
{
	for (int i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
		if (VeinholeMonsters[i]->GrowthState[Map_Cell_Index(cell)]) {
			return(VeinholeMonsters[i]);
		}
	}
	return(NULL);
}


/// <summary>
/// Handles the per frame logic for every veinhole monster.
/// This routine is called by the main game logic loop. Monsters that have finished
/// dying are disposed of afterward.
/// </summary>
void VeinholeMonsterClass::Update_All(void)
{
	for (int i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
		VeinholeMonsters[i]->AI();
	}
	Remove_Dead();
}


/// <summary>
/// Handles the per frame logic for this veinhole monster.
/// The monster dozes until something wanders close by, then rouses itself and starts
/// belching gas clouds at the intruder until it is left alone again. This routine also
/// drives the growth and the withering of the monster's patch of veins.
/// </summary>
/// <remarks>Only call this routine once per veinhole monster per game logic loop.</remarks>
void VeinholeMonsterClass::AI(void)
{
	/// Frames are stored biased by one so that a zero entry means no frame.
	static int _state_to_mouth_frame[STATE_COUNT][FRAME_COUNT + 1] = {{1, 7, 6, 5, 4, 3, 2, 1, 0, 0, 0, 0, 0}, {4, 3, 2, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0}, {1, 8, 9, 10, 11, 11, 11, 11, 11, 10, 9, 8, 1}, {12, 11, 10, 9, 8, 1, 0, 0, 0, 0, 0, 0, 0}};
	static int _state_transition_stage[STATE_COUNT] = {-1, 4, -1, -1};                                                          /// Check if we should transition to a different state as this stage
	static int _state_loop_stage[STATE_COUNT] = {8, 4, 13, 6};                                                                  /// Loop around at this stage
	static int _state_entry_step[STATE_COUNT] = {0, -1, -1, -1};                                                                /// Start the state at this stage
	static int _state_entry_stage[STATE_COUNT] = {-1, 3, 12, 5};                                                                /// Start the state with this step
	static bool _unused_bools[FRAME_COUNT] = {true, true, false, false, false, false, false, true, false, false, false, true};  /// "Mouth is closed" perhaps

	Control.Graphic_Logic();

	switch (CurrentState) {
	case IDLE:
		if (LogicTimer != 0) {
			if (DesiredState != DYING) {
				DesiredState = ATTACKING;
			}
		} else {
			if (DesiredState != DYING) {
				if (Map.Is_Something_Nearby(CellID, 2)) {
					DesiredState = ALERT;
				} else if (Control.Fetch_Stage() == _state_transition_stage[CurrentState]) {
					if (Probability_Of(0.004)) {
						Control.Set_Stage(_state_loop_stage[CurrentState] - 1);
						Control.Set_Step(-1);
					}
				}
			}
		}
		break;

	case ALERT:
		if (LogicTimer == 0 && DesiredState != DYING) {
			if (!Map.Is_Something_Nearby(CellID, 2) && DesiredState == ALERT) {
				DesiredState = IDLE;
				Control.Set_Step(1);
				if (Control.Fetch_Stage() < 0) {
					Control.Set_Stage(0);
				}
			}
		} else if (DesiredState != DYING) {
			DesiredState = ATTACKING;
			Control.Set_Step(1);
			if (Control.Fetch_Stage() < 0) {
				Control.Set_Stage(0);
			}
		} else {
			Control.Set_Step(1);
			if (Control.Fetch_Stage() < 0) {
				Control.Set_Stage(0);
			}
		}
		break;

	case ATTACKING:
		if (Control.Fetch_Stage() >= 0 && _state_to_mouth_frame[CurrentState][Control.Fetch_Stage()] == 11) {
			if (!IsToPuffGas) {
				if (GasSystem != NULL) {
					Coord coord = Coord(CellID, Map.Get_Height_GL(CellID) + 400);
					ParticleClass * particle = GasSystem->Spawn_Particle(ParticleTypes[ParticleTypeClass::From_Name("GasCloudM1")], coord);
					particle->GasDrift.Z = 12;
					double angle = Random_Double(0.0, 1.0) * DEG_TO_RAD(360);
					particle->GasDrift.X = std::cos(angle) * 8;
					particle->GasDrift.Y = std::sin(angle) * 8;
				}
				IsToPuffGas = true;
			}
		} else {
			IsToPuffGas = false;
		}
		if (LogicTimer != 0 || IsToPuffGas) {
			if (Control.Fetch_Stage() == _state_transition_stage[CurrentState]) {
				if (Random_Double(0.0, 1.0) < 0.1) {
					Control.Set_Stage(_state_loop_stage[CurrentState] - 1);
					Control.Set_Step(-1);
				}
			}
		} else {
			if (DesiredState != DYING) {
				DesiredState = IDLE;
			}
			Control.Set_Step(-1);
		}
		break;

	case DYING:
		if (Control.Fetch_Stage() == _state_transition_stage[CurrentState] && !IsDead) {
			Destroy_Monster();
		}
		break;
	}

	if (GrowthTimer == 0) {
		if (!IsDead) {
			Grow();
			// Stock timing regardless of organic Tiberium growth.
			GrowthTimer = Random_Pick(0, Rule->VeinholeGrowthRate / 2) + Rule->VeinholeGrowthRate;
		} else {
			Shrink();
			GrowthTimer = Random_Pick(0, Rule->VeinholeShrinkRate / 2) + Rule->VeinholeShrinkRate;
		}
	}

	if (!IsDead) {
		if (Control.Fetch_Stage() == _state_transition_stage[CurrentState]) {
			if (DesiredState != CurrentState) {
				CurrentState = DesiredState;
				Control.Set_Step(_state_entry_step[CurrentState]);
				Control.Set_Stage(_state_entry_stage[CurrentState]);
			} else {
				Control.Set_Step(0);
			}
		} else if (Control.Fetch_Stage() != -1) {
			ShapeFrame = _state_to_mouth_frame[CurrentState][Control.Fetch_Stage()] - 1;
		} else {
			Control.Set_Step(0);
		}
	}
}


/// <summary>
/// Draws every veinhole monster on the map.
/// </summary>
void VeinholeMonsterClass::Draw_All(void)
{
	for (int i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
		VeinholeMonsters[i]->Draw_It();
	}

	/*
	**	GPU world view: vein cells the simulation has just removed are drawn once more, shrivelling and
	**	fading out over a moment (spritefx.cpp). A ghost is a copy of the last picture, never a game object.
	*/
	static SpriteFxVeinGhost ghosts[SPRITEFX_VEIN_GHOSTS_MAX];
	int const ghost_count = SpriteFx_Vein_Ghosts(ghosts, SPRITEFX_VEIN_GHOSTS_MAX);
	if (ghost_count > 0) {
		ShapeSet const * shape = (ShapeSet const *)OverlayTypes[OVERLAY_VEINS]->Get_Image_Data();
		for (int i = 0; i < ghost_count && shape != NULL; i++) {
			SpriteFxVeinGhost const & g = ghosts[i];
			Cell const gcell(g.CellX, g.CellY);
			if (!Map.Is_Valid(gcell)) continue;
			CellClass const & gc = Map[gcell];
			if (gc.IsFogged || Veins3D::Draw_Ghost(gc, g)) continue;
			int r_tint, g_tint, b_tint;
			gc.Display_Tint(r_tint, g_tint, b_tint);
			ColorScheme * scheme = ColorSchemes[PlayerPtr->Scheme];
			ConvertClass * drawer = (scheme != NULL) ? scheme->Converter_For_Tint(r_tint, g_tint, b_tint) : NULL;
			if (drawer == NULL && scheme != NULL) drawer = scheme->Converter;
			if (drawer == NULL) continue;
			Point2D point(g.PointX, g.PointY);
			if (!SpriteFx_Tag_Vein_Ghost(g)) continue;
			if (g.Ramp >= RAMP_WEST && g.Ramp <= RAMP_SOUTH) {
				Draw_Shape(*LogicalSurface, *drawer, shape, g.Data, point, TacticalRect, (ShapeFlags_Type)(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA), 0, g.ZAdjust, ZGRAD_GROUND, g.Brightness, SlopeZShapes[g.Ramp - 1]);
			} else {
				Draw_Shape(*LogicalSurface, *drawer, shape, g.Data, point, TacticalRect, (ShapeFlags_Type)(SHAPE_CENTER | SHAPE_WIN_REL | SHAPE_ALPHA), 0, g.ZAdjust, ZGRAD_GROUND, g.Brightness);
			}
			SpriteFx_Clear(true);
		}
	}
}


/// <summary>
/// Fetches the veinhole monster artwork for the theater specified.
/// This routine is called whenever the theater changes so that the monster is drawn
/// with artwork that suits the terrain around it.
/// </summary>
/// <param name="theater">The theater to load the monster shape for.</param>
void VeinholeMonsterClass::Init(TheaterType theater)
{
	char buffer[32];
	sprintf(buffer, "VEINHOLE.%s", Theater_Art_Suffix("VEINHOLE", theater));
	MonsterShape = (ShapeSet *)MixFileClass::Retrieve(buffer);
}


/// <summary>
/// Draws this veinhole monster onto the tactical map.
/// The monster is drawn with whichever mouth frame its logic has settled on, and it
/// registers itself as a selectable object so that the player can click on it. A
/// monster hidden under fog keeps its mouth shut.
/// </summary>
void VeinholeMonsterClass::Draw_It(void)
{
	if (!IsDead) {
		ShapeSet const * shape = (ShapeSet const *)MonsterShape;
		int frame = ShapeFrame;

		Coord coord = CellID.As_Coord();
		if (Map[coord].IsFogged) {
			frame = 0;
		}

		Point2D drawpoint;
		TacticalMap->Coord_To_Pixel(coord, drawpoint);
		int height = LEVEL_PIXEL_H_1 * Map[CellID].Height;
		drawpoint.Y += -49 - height;
		TacticalMap->Add_To_Selectables(this, Point2D(drawpoint.X, TacticalRect.Y + drawpoint.Y + 49));
		CellClass const & cell = Map[CellID];
		if (Veins3D::Draw_Hole(*this, drawpoint, height)) {
			return;
		}
		int r_tint, g_tint, b_tint;
		cell.Display_Tint(r_tint, g_tint, b_tint);
		ColorScheme * scheme = ColorSchemes[PlayerPtr->Scheme];
		ConvertClass * drawer = scheme->Converter_For_Tint(r_tint, g_tint, b_tint);
		if (drawer == NULL) {
			drawer = scheme->Converter;
		}
		// GPU world view: slow breathing, quicker when hit or puffing (spritefx.cpp). Not under fog.
		bool const fx = SpriteFx_Tag_Veinhole(*this);
		// A theatre's own true-colour picture spreads its arms over the veins in the pit, which are drawn 12 rows nearer than the ground (CellClass::Draw_Overlay).
		tc32::TcSprite const * const picture = Tc32_Draw_Sprite(shape, frame);
		int const over_veins = (picture != NULL && Tc32_Is_Theater_Art(*picture)) ? 14 : 0;
		Draw_Shape(*LogicalSurface, *drawer, shape, frame, drawpoint, TacticalRect, ShapeFlags_Type(SHAPE_CENTER|SHAPE_WIN_REL|SHAPE_ALPHA|SHAPE_ZGRAD), 0, -2 - over_veins - LEVEL_PIXEL_H_1 - height, ZGRAD_GROUND, Map[coord].Display_Tile_Brightness());
		SpriteFx_Clear(fx);
	}
}


/// <summary>
/// Applies damage to this veinhole monster.
/// A monster that survives being hurt rouses itself and starts belching gas at whatever
/// disturbed it. One that does not begins its death throes and is detached from
/// everything that was tracking it.
/// </summary>
/// <param name="damage">The damage to inflict; adjusted to the amount actually taken.</param>
/// <param name="forced">Should the damage be applied regardless of the usual immunities?</param>
/// <returns>Returns with the result of the damage, such as RESULT_DESTROYED.</returns>
ResultType VeinholeMonsterClass::Take_Damage(int & damage, int distance, WarheadTypeClass const * warhead, TechnoClass * source, bool forced, bool no_crew)
{
	ResultType result = BASECLASS::Take_Damage(damage, distance, warhead, source, forced, no_crew);

	switch (result) {
		case RESULT_NONE:
			break;

		case RESULT_DESTROYED:
			Achievements_Note_Veinhole(source);
			DesiredState = DYING;
			Detach_This_From_All(this, false);
			Play_Monster_Sound("Veinhole_Die");
			Play_Monster_Sound("Veinhole_Cry");
			break;

		case RESULT_ALREADY_DESTROYED:
			return(RESULT_ALREADY_DESTROYED);

		default:
			DesiredState = ATTACKING;
			LogicTimer = 8 * TICKS_PER_SECOND;
			Play_Monster_Sound("Veinhole_Hurt");
			break;
	}
	return(result);
}


/// <summary>
/// Plays one of the monster's SPATIAL.INI sounds at it, unless the player cannot see its cell.
/// Hurt sounds are spaced by the wall clock; nothing here is read by the simulation.
/// </summary>
void VeinholeMonsterClass::Play_Monster_Sound(char const * profile) const
{
	if (!Spatial.Available() || Map.Is_Shrouded_Apparent(CellID.As_Coord())) return;
	static unsigned long _last_hurt = 0;
	unsigned long const now = GetTickCount();
	if (strcmp(profile, "Veinhole_Hurt") == 0) {
		if (now - _last_hurt < 900) return;
		_last_hurt = now;
	}
	Spatial.Play_Once(profile, CellID.As_Coord());
}


/// <summary>
/// Can a veinhole monster be placed at the cell specified?
/// A monster demands a flat patch of clear ground to itself and must keep its distance
/// from any other veinhole. The check is waived while the scenario is still being set
/// up, since the map author is trusted to have placed them sensibly.
/// </summary>
/// <param name="cell">The cell to consider as the center of the monster.</param>
/// <returns>bool; Can the monster go here?</returns>
bool VeinholeMonsterClass::Can_Monster_Go_Here(Cell const & cell)
{
	// A monster takes its strength and armor from this type.
	if (Rule->VeinholeTypeClass == NULL) {
		return(false);
	}

	if (ScenarioInit > 0) {
		return(true);
	}

	for (int i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
		VeinholeMonsterClass * monster = VeinholeMonsters[i];
		if (abs(cell.X - monster->CellID.X) < 3 && abs(cell.Y - monster->CellID.Y) < 3) {
			return(false);
		}
	}

	int cell_height = Map[cell].Height;
	if (cell_height < 1) {
		return(false);
	}

	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			CellClass & cptr = Map[cell + Cell(x, y)];
			if (cptr.Ramp != RAMP_NONE || cptr.Land_Type() != LAND_CLEAR || cptr.Height != cell_height) {
				return(false);
			}
		}
	}

	return(true);
}


/// <summary>
/// Destroys every veinhole monster in the game.
/// This routine is used when the scenario is being torn down, or when a saved game is
/// about to be loaded over the top of it.
/// </summary>
void VeinholeMonsterClass::Reset(void)
{
	for (int i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
		delete VeinholeMonsters[i];
	}
	VeinholeMonsters.Clear();
}


/// <summary>
/// Spreads this monster's vein patch by a few cells.
/// This routine is called by the monster's own logic whenever its growth timer expires.
/// Growth stops once the monster has reached the vein limit imposed by the rules, or if
/// vein growth has been switched off for the scenario.
/// </summary>
void VeinholeMonsterClass::Grow(void)
{
	static const int _mod = 5;

	if (GrowthQueue && GrowthCount <= Rule->MaxVeinholeGrowth - 40 && VeinCount <= Rule->MaxVeinholeGrowth - 100 && Scen->IsVeinGrowth) {

		// Veinhole growth is stock-rate; organic Tiberium growth no longer affects it.
		bool const organic = false;
		double amount = GrowthQueue->Count();

		int index = 0;
		int count = (abs(Scen->RandomNumber) % _mod) + 1;

		int const slope_limit = Rule->VeinholeSlopeReach;
		int rim_height = 0;
		std::vector<int> slope_depths;
		if (slope_limit >= 0) {
			rim_height = Pit_Rim_Height(CellID);
			Compute_Monster_Slope_Depths(*this, rim_height, slope_limit, slope_depths);
		}

		CellNode * node = GrowthQueue->Extract_Min();

		while (index < count && node != NULL) {
			Cell const cur_cell = node->Element;
			int const cur_index = Map_Cell_Index(cur_cell);
			CellClass & cell = Map[cur_cell];

			int cell_depth = VeinSlope::SLOPE_DEPTH_UNREACHABLE;
			bool allowed = true;
			if (slope_limit >= 0) {
				cell_depth = Resolve_Monster_Cell_Depth(*this, cur_cell, rim_height, slope_depths);
				allowed = VeinSlope::Within_Slope_Reach(cell_depth, slope_limit);
				if (!allowed && cell.Overlay != OVERLAY_VEINS && cur_index >= 0 && cur_index < Map_Cell_Count()) {
					GrowthState[cur_index] = false;
					GlobalGrowthState[cur_index] = false;
				}
			}

			if (allowed) {
				if (cell.OverlayData < OVERLAYDATA_FIRST_SOLID_VEIN) {
					cell.Place_Veins(NULL, cell_depth, slope_limit);
					if (cell.OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) {
						VeinCount++;
					}
				}

				if (cell.Overlay == OVERLAY_VEINS) {
					if (cur_index >= 0 && cur_index < Map_Cell_Count()) {
						GrowthState[cur_index] = true;
					}
					if (slope_limit >= 0) {
						Propagate_Monster_Slope_Depth(*this, cur_cell, cell_depth, slope_limit, slope_depths);
					}
				}

				if (cell.OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) {
					/// Not Facing_Add -- its mask would wrap the last facing and never end.
					for (FacingType facing = FACING_FIRST; facing < FACING_COUNT; facing = (FacingType)(facing + FACING_90)) {
						Cell adjacent = Map[cur_cell].Adjacent_Cell(facing).CellID;
						if (Map.In_Local_Radar(adjacent)) {
							CellClass & adj_cell = Map[adjacent];
							if (abs(adj_cell.Height - cell.Height) < 2) {
								int cindex = Map_Cell_Index(adjacent);
								if (cindex >= 0 && cindex < Map_Cell_Count()) {
									int next_depth = VeinSlope::SLOPE_DEPTH_UNREACHABLE;
									if (slope_limit >= 0) {
										next_depth = VeinSlope::Next_Slope_Depth(cell_depth, cell.Height, adj_cell.Ramp, adj_cell.Height);
										if (!VeinSlope::Within_Slope_Reach(next_depth, slope_limit)) {
											continue;
										}
									}
									if (adj_cell.Can_Place_Veins() && !GlobalGrowthState[cindex] && GrowthCount < Rule->MaxVeinholeGrowth) {
										float score;
										if (organic) {
											int dist = Point2D(adjacent.X, adjacent.Y).Distance_To(Point2D(CellID.X, CellID.Y));
											score = float(Frame + (dist * 2) + abs(Scen->RandomNumber() % 20) + 1);
										} else {
											score = float(Frame / 50 + abs(Scen->RandomNumber() % 50) + 1);
										}
										GrowthNodes[GrowthCount].Element = adjacent;
										GrowthNodes[GrowthCount].Score = score;
										GlobalGrowthState[cindex] = true;
										GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
									}
									GrowthState[cindex] = true;
									if (slope_limit >= 0 && adj_cell.Overlay == OVERLAY_VEINS) {
										Propagate_Monster_Slope_Depth(*this, adjacent, next_depth, slope_limit, slope_depths);
									}
								}
							}
						}
					}
				}
			}

			index++;
			if (index < count) {
				node = GrowthQueue->Extract_Min();
			}
		}
	}
}


/// <summary>
/// Withers a few cells of this dying monster's vein patch.
/// This routine is called by the monster's own logic whenever its shrink timer expires.
/// </summary>
void VeinholeMonsterClass::Shrink(void)
{
	static const int _mod = 4;

	if (GrowthQueue != NULL) {
		int index = 0;
		int count = abs(Scen->RandomNumber) % _mod + 1;
		CellNode * node = GrowthQueue->Extract_Min();

		while (index < count && node != NULL) {
			Reduce_Veins_At(&Map[Map[node->Element].CellID]);
			index++;
			if (index < count) {
				node = GrowthQueue->Extract_Min();
			}
		}
	}
}


/// <summary>
/// Prepares the vein growth system for play.
/// This routine is called once the map and its veinholes are in place. Every monster is
/// given the records it needs to tend its own patch, and any vein on the map that no
/// monster ends up claiming is quietly removed.
/// </summary>
/// <param name="clear">Should the existing growth records be thrown away and rebuilt?</param>
void VeinholeMonsterClass::Init_Vein_Growth_System(bool clear)
{
	int i;
	int cell_count = Map_Cell_Count();

	if (clear) {
		Deinit_Vein_Growth_System();

		for (i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
			VeinholeMonsters[i]->GrowthNodes = new CellNode[Rule->MaxVeinholeGrowth];
			VeinholeMonsters[i]->GrowthQueue = new PriorityQueueClass<CellNode>(Rule->MaxVeinholeGrowth);
			VeinholeMonsters[i]->GrowthState = new bool[cell_count];
			memset(VeinholeMonsters[i]->GrowthState, 0, cell_count);
			VeinholeMonsters[i]->GrowthQueue->Clear();
		}
	}

	if (GlobalGrowthState == NULL) {
		GlobalGrowthState = new bool[cell_count];
	}

	Map.Reset_Iterator();
	CellClass * iter = Map.Iterate();
	while (iter != NULL) {
		iter->IsToGrowVeins = false;
		iter = Map.Iterate();
	}

	memset(GlobalGrowthState, 0, cell_count);

	for (i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
		if (VeinholeMonsters[i]->IsDead) {
			VeinholeMonsters[i]->Build_Shrinking_Queue();
		} else {
			VeinholeMonsters[i]->Build_Growth_Queue();
		}
	}

	Map.Reset_Iterator();
	iter = Map.Iterate();
	while (iter != NULL) {
		if (iter->Overlay == OVERLAY_VEINS && !GlobalGrowthState[Map_Cell_Index(iter->CellID)]) {
			iter->Overlay = OVERLAY_NONE;
		}
		iter->IsToGrowVeins = false;
		iter = Map.Iterate();
	}
}


/// <summary>
/// Frees the vein growth records of every veinhole monster.
/// </summary>
void VeinholeMonsterClass::Deinit_Vein_Growth_System(void)
{
	for (int i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
		VeinholeMonsters[i]->Clear_Growth();
	}
	Clear_Global_Data();
}


/// <summary>
/// Builds the queue of cells this monster can grow its veins from.
/// This routine spreads outward from the veinhole across the connected patch of veins,
/// claiming those cells for this monster and queueing the ones that still have room to
/// thicken or push further out.
/// </summary>
void VeinholeMonsterClass::Build_Growth_Queue(void)
{
	DynamicVectorClass<Cell> cells;
	cells.Set_Growth_Step(5000);

	GrowthCount = 0;
	VeinCount = 0;
	GrowthQueue->Clear();

	for (int i = Map_Cell_Count() - 1; i >= 0; i--) {
		GrowthState[i] = false;
	}

	int const slope_limit = Rule->VeinholeSlopeReach;
	std::vector<Cell> candidates;

	for (int y = -2; y <= 2; y++) {
		for (int x = -2; x <= 2; x++) {
			CellClass * cellptr = &Map[CellID + Cell(x, y)];
			if (cellptr->Overlay == OVERLAY_VEINS) {
				int index = Map_Cell_Index(cellptr->CellID);
				cells.Add(CellID + Cell(x, y));
				if (index >= 0 && index < Map_Cell_Count()) {
					GlobalGrowthState[index] = true;
					GrowthState[index] = true;
					cellptr->IsToGrowVeins = true;
					if (cellptr->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) {
						VeinCount++;
					}
					if (cellptr->OverlayData < OVERLAYDATA_FIRST_SOLID_VEIN || cellptr->OverlayData > OVERLAYDATA_FIRST_SOLID_VEIN + 3) {
						if (slope_limit >= 0) {
							candidates.push_back(cellptr->CellID);
						} else if (GrowthCount < Rule->MaxVeinholeGrowth) {
							GrowthNodes[GrowthCount].Element = cellptr->CellID;
							GrowthNodes[GrowthCount].Score = 0;
							GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
						}
					}
				}
			}
		}
	}

	while (cells.Count() > 0) {
		int last = cells.Count() - 1;
		CellClass * cellptr = &Map[cells[last]];
		cells.Delete_Index(last);

		for (int facing = FACING_FIRST; facing < FACING_COUNT; facing++) {
			CellClass * adjacent = &cellptr->Adjacent_Cell((FacingType)facing);
			int index = Map_Cell_Index(adjacent->CellID);
			if (adjacent->Overlay == OVERLAY_VEINS && !adjacent->IsToGrowVeins) {
				if ((adjacent->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN && adjacent->OverlayData < (OVERLAYDATA_FIRST_SOLID_VEIN + 5)) || !adjacent->Can_Place_Veins()) {
					cells.Add(adjacent->CellID);
				} else {
					if (slope_limit >= 0) {
						candidates.push_back(adjacent->CellID);
						if (adjacent->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) {
							cells.Add(adjacent->CellID);
						}
					} else if (GrowthCount < Rule->MaxVeinholeGrowth) {
						GrowthNodes[GrowthCount].Element = adjacent->CellID;
						GrowthNodes[GrowthCount].Score = 0;
						GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
						if (adjacent->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) {
							cells.Add(adjacent->CellID);
						}
					}
				}
				adjacent->IsToGrowVeins = true;
				if (index >= 0 && index < Map_Cell_Count()) {
					GlobalGrowthState[index] = true;
					GrowthState[index] = true;
				}
				if (adjacent->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) {
					VeinCount++;
				}
			}
		}
	}

	if (slope_limit >= 0) {
		int const rim_height = Pit_Rim_Height(CellID);
		std::vector<int> slope_depths;
		Compute_Monster_Slope_Depths(*this, rim_height, slope_limit, slope_depths);
		for (Cell const & cand : candidates) {
			if (GrowthCount >= Rule->MaxVeinholeGrowth) {
				break;
			}
			int const depth = Resolve_Monster_Cell_Depth(*this, cand, rim_height, slope_depths);
			if (VeinSlope::Within_Slope_Reach(depth, slope_limit)) {
				GrowthNodes[GrowthCount].Element = cand;
				GrowthNodes[GrowthCount].Score = 0;
				GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
			}
		}
	}

}


/// <summary>
/// Builds the queue of vein cells for this dying monster to wither away.
/// This routine is used once a veinhole has been destroyed. Only the mature vein cells
/// this monster is recorded as owning are gathered, and the ones farthest from the
/// veinhole are the first to go.
/// </summary>
void VeinholeMonsterClass::Build_Shrinking_Queue(void)
{
	GrowthCount = 0;
	GrowthQueue->Clear();
	VeinCount = 0;

	Map.Reset_Iterator();
	CellClass * iter = Map.Iterate();
	while (iter != NULL) {
		if (iter->Overlay == OVERLAY_VEINS && iter->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) {
			int index = Map_Cell_Index(iter->CellID);
			if (index >= 0 && index < Map_Cell_Count() && GrowthState[index]) {
				if (GrowthCount < Rule->MaxVeinholeGrowth) {
					GrowthNodes[GrowthCount].Element = iter->CellID;
					GrowthNodes[GrowthCount].Score = 1000 - Point2D(iter->CellID.X, iter->CellID.Y).Distance_To(Point2D(CellID.X, CellID.Y));
					GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
					VeinCount++;
				}
			}
		}
		iter = Map.Iterate();
	}
}


/// <summary>
/// Frees the growth state that is shared between all the veinhole monsters.
/// </summary>
void VeinholeMonsterClass::Clear_Global_Data(void)
{
	if (GlobalGrowthState) {
		delete [] GlobalGrowthState;
		GlobalGrowthState = NULL;
	}
}


/// <summary>
/// Frees the vein growth records held by this monster.
/// </summary>
void VeinholeMonsterClass::Clear_Growth(void)
{
	if (GrowthQueue) {
		GrowthQueue->Clear();
		delete GrowthQueue;
		GrowthQueue = NULL;
	}

	if (GrowthNodes) {
		delete GrowthNodes;
		GrowthNodes = NULL;
	}

	if (GrowthState) {
		delete GrowthState;
		GrowthState = NULL;
	}

	GrowthCount = 0;
}


/// <summary>
/// Kills this veinhole monster and leaves a patch of veins behind.
/// The cells the monster occupied are turned over to plain vein overlay, the map zones
/// are brought up to date, and a shrinking queue is built so that the leftover patch
/// will wither away over time.
/// </summary>
void VeinholeMonsterClass::Destroy_Monster(void)
{
	if (!Map.Is_Valid(CellID)) {
		IsDead = true;
		return;
	}

	if (!RuleGate::Veinhole_Death_Withers_All()) {
		Destroy_Monster_Original();
		return;
	}

	CellClass & cptr = Map[CellID];
	cptr.Overlay = OVERLAY_VEINS;
	cptr.OverlayData = abs(Scen->RandomNumber()) % 3 + OVERLAYDATA_FIRST_SOLID_VEIN;
	cptr.Recalc_Attributes();
	Map.Radar_Background(cptr.CellID);

	// Convert all 8 pit ramp cells (cardinal straight ramps and diagonal corner ramps) to solid/ramp veins
	// so pit ramps stay covered on death and enter Build_Shrinking_Queue even if an outer neighbor blocks Place_Veins.
	for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
		Cell const adj_cell = Adjacent_Cell(CellID, dir);
		if (!Map.Is_Valid(adj_cell)) continue;
		CellClass & adj = Map[adj_cell];
		adj.Overlay = OVERLAY_VEINS;
		if (adj.Ramp > RAMP_NONE && adj.Ramp <= RAMP_SOUTH) {
			adj.OverlayData = 2 * adj.Ramp + (abs(Scen->RandomNumber()) & 1) + OVERLAYDATA_FIRST_RAMP_VEIN;
		} else {
			adj.OverlayData = abs(Scen->RandomNumber()) % 3 + OVERLAYDATA_FIRST_SOLID_VEIN;
		}
		adj.Recalc_Attributes();
		Map.Radar_Background(adj.CellID);
	}

	// Snapshot whether any outer +/-3 cardinal ring cell already carried a solid/ramp vein prior to
	// death-time Place_Veins(), which can spread onto adjacent ramps at +/-3.
	bool pre_outer_solid[7][7] = {};
	for (int y = -3; y <= 3; y++) {
		for (int x = -3; x <= 3; x++) {
			if ((std::abs(x) != 3 && std::abs(y) != 3) || (std::abs(x) == 3 && std::abs(y) == 3)) {
				continue;
			}
			Cell const c = Cell(x, y) + CellID;
			if (!Map.Is_Valid(c)) continue;
			CellClass const & cell = Map[c];
			pre_outer_solid[y + 3][x + 3] = (cell.Overlay == OVERLAY_VEINS && cell.OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN);
		}
	}

	for (int y = -2; y <= 2; y++) {
		for (int x = -2; x <= 2; x++) {
			Cell const c = Cell(x, y) + CellID;
			if (!Map.Is_Valid(c)) continue;
			CellClass & cptr2 = Map[c];
			cptr2.Place_Veins();
			cptr2.Recalc_Attributes();
		}
	}

	// Mark converted pit cells, unowned -2..2 vein cells, and any outer +/-3 solid/ramp vein newly
	// created by death-time Place_Veins() as owned before building the shrinking queue so no unowned
	// solid ramp veins stick forever at +/-3 without stealing a living neighbor's cells.
	for (int y = -3; y <= 3; y++) {
		for (int x = -3; x <= 3; x++) {
			if (std::abs(x) == 3 && std::abs(y) == 3) continue;
			Cell const c = Cell(x, y) + CellID;
			if (!Map.Is_Valid(c)) continue;
			int const index = Map_Cell_Index(c);
			if (index < 0 || index >= Map_Cell_Count()) continue;
			CellClass const & cell = Map[c];
			if (cell.Overlay != OVERLAY_VEINS) continue;
			bool const in_outer = (std::abs(x) == 3 || std::abs(y) == 3);
			if (in_outer) {
				if (pre_outer_solid[y + 3][x + 3] || cell.OverlayData < OVERLAYDATA_FIRST_SOLID_VEIN) {
					continue;
				}
			}
			bool const in_pit = (std::abs(x) <= 1 && std::abs(y) <= 1);
			bool owned_by_other = false;
			if (!in_pit) {
				for (int i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
					VeinholeMonsterClass const * other = VeinholeMonsters[i];
					if (other != NULL && other != this && other->GrowthState != NULL && other->GrowthState[index]
						&& (in_outer || !other->IsDead)) {
						owned_by_other = true;
						break;
					}
				}
			}
			if (!owned_by_other) {
				if (GrowthState != NULL) {
					GrowthState[index] = true;
				}
				if (GlobalGrowthState != NULL) {
					GlobalGrowthState[index] = true;
				}
			}
		}
	}

	Build_Shrinking_Queue();
	Map.Update_Cell_Zone(CellID);
	Map.Update_Cell_Subzones(CellID);
	IsDead = true;
}


/// <summary>
/// The death of a veinhole monster as the original has it: the corners of the pit are bared, its
/// sides and center turn to veins and only what the monster owned withers.
/// </summary>
void VeinholeMonsterClass::Destroy_Monster_Original(void)
{
	CellClass & cptr = Map[CellID];
	cptr.Overlay = OVERLAY_VEINS;
	cptr.OverlayData = 0;
	cptr.Recalc_Attributes();

	for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
		Cell const beside = Adjacent_Cell(CellID, dir);
		if (!Map.Is_Valid(beside)) {
			continue;
		}
		CellClass & adj = Map[beside];
		adj.Overlay = (dir % 2 != 0) ? OVERLAY_NONE : OVERLAY_VEINS;
		adj.OverlayData = 0;
	}

	for (int y = -2; y <= 2; y++) {
		for (int x = -2; x <= 2; x++) {
			Cell const around = Cell(x, y) + CellID;
			if (!Map.Is_Valid(around)) {
				continue;
			}
			CellClass & cell = Map[around];
			cell.Place_Veins();
			cell.Recalc_Attributes();
		}
	}

	Build_Shrinking_Queue();
	Map.Update_Cell_Zone(CellID);
	Map.Update_Cell_Subzones(CellID);
	IsDead = true;
}


/// <summary>
/// Disposes of any veinhole monster that has finished dying.
/// A destroyed monster lingers on so that its patch of veins can wither away, so this
/// routine only deletes one once it has no shrinking work left to do.
/// </summary>
void VeinholeMonsterClass::Remove_Dead(void)
{
	for (int i = VeinholeMonsters.Count() - 1; i >= 0; i--) {
		if (VeinholeMonsters[i]->IsDead && VeinholeMonsters[i]->GrowthQueue->Count() == 0) {
			delete VeinholeMonsters[i];
		}
	}
}


/// <summary>
/// Loads every veinhole monster from the save game stream.
/// This routine is called by the scenario load process. Any monsters presently in
/// existence are destroyed first, then each saved monster is recreated with its vein
/// growth records and handed to the swizzler and the target tracker.
/// </summary>
/// <returns>bool; Were all the monsters read successfully?</returns>
bool VeinholeMonsterClass::Load_All(IStream * stream)
{
	Reset();

	int cell_count = Map_Cell_Count();

	int monster_count;
	if (FAILED(stream->Read(&monster_count, sizeof(monster_count), NULL))) {
		return(false);
	}

	GlobalGrowthState = new bool[cell_count];
	if (FAILED(stream->Read(GlobalGrowthState, cell_count, NULL))) {
		return(false);
	}

	for (int i = 0; i < monster_count; i++) {

		/*
		 * The constructor allocates this monster's vein records and adds it to the list;
		 * the members that describe its state arrive from the stream afterwards.
		 */
		VeinholeMonsterClass * monster = new VeinholeMonsterClass();

		SaveStreamClass savestream(stream, SaveStreamClass::MODE_LOAD);

		uintptr_t id = 0;
		savestream.Serialize_Identity(id);
		if (savestream.Was_Error()) {
			return(false);
		}

		Swizzler.Here_I_Am(id, monster);

		savestream.Set_Context(typeid(*monster).name(), id);
		monster->Serialize(savestream);
		if (FAILED(savestream.Result())) {
			return(false);
		}

		if (FAILED(stream->Read(monster->GrowthState, cell_count, NULL))) {
			return(false);
		}

		if (FAILED(stream->Read(monster->GrowthNodes, sizeof(CellNode) * Rule->MaxVeinholeGrowth, NULL))) {
			return(false);
		}

		monster->GrowthQueue->Serialize(savestream, monster->GrowthNodes);
		if (FAILED(savestream.Result())) {
			return(false);
		}

		TargetTracker.Add_Index(monster->Fetch_ID(), monster);
	}

	return(true);
}


/// <summary>
/// Lists the members this veinhole monster carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void VeinholeMonsterClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(GrowthCount);
	if (stream.Is_Loading()) {
		GrowthCount = std::clamp(GrowthCount, 0, std::max(0, Rule->MaxVeinholeGrowth));
	}
	// GrowthQueue -- pools sized to the map and the growth limit in the rules. The monster
	// allocates them for itself, and Load_All and Save_All carry their contents alongside this
	// record.
	// GrowthNodes
	stream.Serialize(GrowthTimer);
	// GrowthState -- part of the same set of pools.
	stream.Serialize(CurrentState);
	stream.Serialize(DesiredState);
	stream.Serialize(Control);
	stream.Serialize(LogicTimer);
	stream.Serialize(CellID);
	stream.Serialize(ShapeFrame);
	stream.Serialize(IsDead);
	stream.Serialize(IsToPuffGas);
	stream.Serialize(VeinCount);
}


/// <summary>
/// Saves every veinhole monster to the save game stream.
/// This routine is called by the scenario save process. Each monster is written along
/// with its vein growth records so that growth can pick up where it left off.
/// </summary>
/// <returns>bool; Were all the monsters written successfully?</returns>
bool VeinholeMonsterClass::Save_All(IStream * stream)
{
	int monster_count = VeinholeMonsters.Count();
	if (FAILED(stream->Write(&monster_count, sizeof(monster_count), NULL))) {
		return(false);
	}

	int cell_count = Map_Cell_Count();
	if (FAILED(stream->Write(GlobalGrowthState, cell_count, NULL))) {
		return(false);
	}

	for (int i = 0; i < monster_count; i++) {
		SaveStreamClass savestream(stream, SaveStreamClass::MODE_SAVE);

		uintptr_t id = (uintptr_t)VeinholeMonsters[i];
		savestream.Serialize_Identity(id);
		if (savestream.Was_Error()) {
			return(false);
		}
		VeinholeMonsters[i]->Serialize(savestream);
		if (FAILED(savestream.Result())) {
			return(false);
		}

		if (FAILED(stream->Write(VeinholeMonsters[i]->GrowthState, cell_count, NULL))) {
			return(false);
		}

		if (FAILED(stream->Write(VeinholeMonsters[i]->GrowthNodes, sizeof(CellNode) * Rule->MaxVeinholeGrowth, NULL))) {
			return(false);
		}

		VeinholeMonsters[i]->GrowthQueue->Serialize(savestream, VeinholeMonsters[i]->GrowthNodes);
		if (FAILED(savestream.Result())) {
			return(false);
		}
	}

	return(true);
}


/// <summary>
/// Fetches the object type class for this veinhole monster.
/// </summary>
/// <returns>Returns with a pointer to the veinhole type as specified by the rules.</returns>
ObjectTypeClass const * VeinholeMonsterClass::Class_Of(void) const
{
	return(Rule->VeinholeTypeClass);
}


/// <summary>
/// Removes a stage of vein growth from the cell specified.
/// This routine is used by the shrinking logic of a dying veinhole. The neighboring
/// cells are re-examined afterward so that any cell left bare is dropped from the
/// growth records, while a cell that still carries veins is queued for further work.
/// </summary>
/// <param name="cellptr">Pointer to the cell to reduce the veins at.</param>
void VeinholeMonsterClass::Reduce_Veins_At(CellClass * cellptr)
{
	if (cellptr->Overlay == OVERLAY_VEINS && cellptr->OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN) {

		bool facingbools[4] = {};
		int facing;
		for (facing = FACING_FIRST; facing < FACING_COUNT; facing += FACING_90) {
			Cell const adj_cell = Adjacent_Cell(cellptr->CellID, (FacingType)facing);
			if (!Map.Is_Valid(adj_cell)) {
				continue;
			}
			CellClass * adjacent = &Map[adj_cell];
			facingbools[facing / 2] = (adjacent->Overlay == OVERLAY_VEINS && (adjacent->OverlayData < OVERLAYDATA_FIRST_SOLID_VEIN || adjacent->OverlayData > OVERLAYDATA_FIRST_SOLID_VEIN + 3));
		}

		cellptr->Redraw_Veins();
		VeinCount--;

		for (facing = FACING_FIRST; facing < FACING_COUNT; facing += FACING_90) {
			Cell const adj_cell = Adjacent_Cell(cellptr->CellID, (FacingType)facing);
			if (!Map.Is_Valid(adj_cell)) {
				continue;
			}
			CellClass * adjacent = &Map[adj_cell];
			if (adjacent->Overlay == OVERLAY_NONE) {
				int cindex = Map_Cell_Index(adjacent->CellID);
				if (cindex >= 0 && cindex < Map_Cell_Count()) {
					GrowthState[cindex] = false;
					GlobalGrowthState[cindex] = false;
				}

				if (facingbools[facing / 2] == true && !IsDead) {
					GrowthQueue->Remove_Matching(CellNode(adjacent->CellID));
				}
			}
		}

		OverlayType overlay = cellptr->Overlay;
		Cell & cell = cellptr->CellID;
		int cindex = Map_Cell_Index(cell);
		if (cindex >= 0 && cindex < Map_Cell_Count()) {
			if (overlay == OVERLAY_NONE) {
				GrowthState[cindex] = false;
				GlobalGrowthState[cindex] = false;
			} else if (!IsDead) {
				bool allow_requeue = true;
				int const slope_limit = Rule->VeinholeSlopeReach;
				if (slope_limit >= 0) {
					int const rim_height = Pit_Rim_Height(CellID);
					std::vector<int> slope_depths;
					Compute_Monster_Slope_Depths(*this, rim_height, slope_limit, slope_depths);
					int const depth = Resolve_Monster_Cell_Depth(*this, cell, rim_height, slope_depths);
					allow_requeue = VeinSlope::Within_Slope_Reach(depth, slope_limit);
				}
				if (allow_requeue && GrowthCount < Rule->MaxVeinholeGrowth) {
					GrowthNodes[GrowthCount].Element = cell;
					float score = float(Frame / 50 + abs(Scen->RandomNumber() % 50) + 1);
					GrowthNodes[GrowthCount].Score = score;
					GrowthQueue->Insert(GrowthNodes[GrowthCount++]);
					GrowthState[cindex] = true;
					GlobalGrowthState[cindex] = true;
				}
			}

		}
	}
}


/// <summary>
/// Fetches the class identifier used by the save game system.
/// This routine is called by the persistence layer so that it knows which class to
/// recreate when the saved game is read back in.
/// </summary>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE VeinholeMonsterClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_VeinholeMonsterClass;
	return(S_OK);
}
