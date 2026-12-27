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

#include "tube.h"

#include "_map.h"
#include "ccini.h"
#include "cell.h"
#include "coord.h"
#include "crc.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "infantry.h"
#include "inline.h"
#include "isotype.h"
#include "maprules.h"
#include "savestream.h"
#include "tracker.h"
#include "tunnelset.h"
#include "tunneltraffic.h"
#include "unit.h"
#include "unittype.h"

#include <algorithm>
#include <cstdio>


char const * TubeClass::INI_NAME = "Tubes";


/// <summary>
/// Creates a tunnel and adds it to the tunnel list.
/// The tunnel starts out with no length at all -- it enters and leaves at the same cell
/// until directions are added to it. The cell it is entered from is stamped with this
/// tunnel's index so that anything standing there can find its way underground.
/// </summary>
/// <param name="cell">The cell that the tunnel is entered from.</param>
/// <param name="dir">The facing that the tunnel is entered by.</param>
TubeClass::TubeClass(Cell const &cell, FacingType dir) :
	Enter(cell),
	Exit(cell),
	EnterDir(dir),
	Count(0)
{
	Create_ID();

	for (int i = 0; i < 100; i++) {
		Dirs[i] = FACING_NONE;
	}

	Tubes.Add(this);

	if (cell != Cell(0, 0)) {
		CellClass *cptr = &Map[cell];
		cptr->Tube = Tubes.ID(this);
	}
}


/// <summary>
/// Removes this tunnel from the game.
/// Everything that was holding on to this tunnel is told to let go of it, and the cell
/// the tunnel was entered from forgets about it as well.
/// </summary>
TubeClass::~TubeClass(void)
{
	Detach_This_From_All(this, true);

	CellClass *cptr = &Map[Enter];
	if (cptr) {
		if (cptr->Tube == Tubes.ID(this)) {
			cptr->Tube = -1;
		}
	}

	Tubes.Delete(this);
}


/// <summary>
/// Lists the members this tunnel carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void TubeClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Enter);
	stream.Serialize(Exit);
	stream.Serialize(EnterDir);
	stream.Serialize(Dirs);
	stream.Serialize(Count);
	if (stream.Is_Loading()) {
		for (FacingType & dir : Dirs) {
			if (dir < FACING_FIRST || dir >= FACING_COUNT) {
				dir = FACING_NONE;
			}
		}
		Count = MapRules::End_Path(Dirs, FACING_NONE);

		// A tunnel that does not fit the map leads nowhere.
		if (!Fits_Map()) {
			Enter = Exit = CELL_NONE;
		}
	}
	// INI_NAME -- a map file section name shared by every tunnel.
}


/// <summary>
/// Tidies up the tunnel list and renumbers it.
/// A tunnel whose entrance cell no longer holds a tunnel is discarded outright, and the
/// survivors are numbered in order so that every entrance cell points at the right one.
/// This routine is used before the tunnels are written out to a map file.
/// </summary>
void TubeClass::Assign_Tubes(void)
{
	int tube_count = Tubes.Count();
	int current_tube = -1;
	for (int index = 0; index < tube_count; index++) {
		TubeClass * tube = Tubes[index];
		CellClass * cptr = &Map[tube->Enter];

		if (!cptr->Has_Tunnel()) {
			delete tube;
			tube_count--;
			cptr->Tube = -1;
			index--;
		} else {
			cptr->Tube = ++current_tube;
		}
	}
}


/// <summary>
/// Writes all of the tunnels out to the map file.
/// Each tunnel becomes a single entry holding the cell it is entered from, the facing it
/// is entered by, the cell it comes out of, and the chain of directions that traces its
/// path underground. The tunnel list is tidied up first so that the indices written here
/// agree with the ones stamped into the cells.
/// </summary>
void TubeClass::Write_INI(CCINIClass & ini)
{
	char key[12];
	char buffer[550];

	ini.Clear(INI_NAME);
	Assign_Tubes();

	for (int index = 0; index < Tubes.Count(); index++) {

		TubeClass * tube = Tubes[index];
		if (tube != NULL) {

			sprintf(key, "%d", index);
			sprintf(buffer, "%d,%d,%d,%d,%d", tube->Enter.X, tube->Enter.Y, tube->EnterDir, tube->Exit.X, tube->Exit.Y);
			for (int dir = 0; dir < 100; dir++) {
				sprintf(buffer + strlen(buffer), ",%d", tube->Dirs[dir]);
			}
			ini.Put_String(INI_NAME, key, buffer);
		}
	}
}


/// <summary>
/// Reads the tunnels in from the map file.
/// A tunnel is created for every entry that is complete and fits the map, and the cell each
/// one is entered from is stamped with the index of the tunnel that leads out of it.
/// </summary>
void TubeClass::Read_INI(CCINIClass const & ini)
{
	// A field missing from a tunnel line reads as the fallback instead of being handed to atoi.
	auto field = [](char const * token, int fallback) {return(token != NULL ? atoi(token) : fallback);};

	int count = ini.Entry_Count(INI_NAME);

	for (int index = 0; index < count; index++) {

		char const * entry = ini.Get_Entry(INI_NAME, index);
		std::string line = ini.Get_String(INI_NAME, entry);
		if (MapRules::Field_Count(line) < MapRules::TUBE_FIELDS) {
			DebugString("[%s] entry %s is incomplete and is skipped\n", INI_NAME, entry);
			continue;
		}

		TubeClass * tube = new TubeClass(Cell(0,0));

		tube->Enter.X = field(strtok(line.data(), ","), 0);
		tube->Enter.Y = field(strtok(NULL, ","), 0);
		tube->EnterDir = (FacingType)field(strtok(NULL, ","), 0);
		tube->Exit.X = field(strtok(NULL, ","), 0);
		tube->Exit.Y = field(strtok(NULL, ","), 0);

		for (int dir = 0; dir < ARRAY_SIZE(tube->Dirs); dir++) {
			tube->Dirs[dir] = (FacingType)field(strtok(NULL, ","), (int)FACING_NONE);
			if (tube->Dirs[dir] == FACING_NONE) break;
		}
		tube->Count = MapRules::End_Path(tube->Dirs, FACING_NONE);
		if (!tube->Fits_Map()) {
			DebugString("[%s] entry %s does not fit the map and is skipped\n", INI_NAME, entry);
			delete tube;
			continue;
		}

		Map[tube->Enter].Tube = Tubes.ID(tube);
	}
}


/// <summary>
/// Does this tunnel fit the map?
/// Both ends and every step between them have to lie on the map. A tunnel without a step has
/// to be its own exit, which is how a mouth that leads nowhere is written.
/// </summary>
/// <returns>bool; Can the tunnel be used on this map?</returns>
bool TubeClass::Fits_Map(void) const
{
	if (!MapRules::Path_Usable(Dirs, Count, Exit == Enter) || !Map.Is_Valid(Enter) || !Map.Is_Valid(Exit)) {
		return(false);
	}

	Cell cell = Enter;
	for (int step = 0; step < Count; step++) {
		cell = Adjacent_Cell(cell, Dirs[step]);
		if (!Map.Is_Valid(cell)) {
			return(false);
		}
	}
	return(true);
}


/// <summary>
/// Is the specified cell clear of this tunnel?
/// The tunnel's path is traced from its entrance and the cell is checked against every
/// step along the way. The entrance cell itself does not count as being inside the
/// tunnel -- an object standing there is still above ground.
/// </summary>
/// <returns>bool; Is the cell outside of this tunnel?</returns>
bool TubeClass::Not_In_Tube(Cell const & cell) const
{
	Cell tubecell = Enter;

	if (tubecell == cell) {
		return(true);
	}

	int dir = 0;
	while (Dirs[dir] != FACING_NONE) {
		tubecell = Adjacent_Cell(tubecell, Dirs[dir++]);
		if (tubecell == cell) {
			return(false);
		}
	}

	return(true);
}


/// <summary>
/// Extends this tunnel by one step.
/// The direction is appended to the path that traces the tunnel underground, and the
/// exit cell moves along with it. The map editor builds a tunnel up one step at a time
/// this way.
/// </summary>
/// <param name="dir">The direction to extend the tunnel in.</param>
/// <remarks>A tunnel can hold no more than 99 steps. Beyond that the direction is
/// dropped, although the exit cell still moves.</remarks>
void TubeClass::Add_Direction(FacingType dir)
{
	if (Count < 99) {
		Dirs[Count] = dir;
		Dirs[++Count] = FACING_NONE;
	}

	Exit = Adjacent_Cell(Exit, dir);
}


/// <summary>
/// Folds this tunnel's state into a running CRC.
/// The multiplayer sync check uses this to prove that every machine still agrees on
/// where the tunnels run.
/// </summary>
/// <param name="crc">The running CRC to fold this tunnel's state into.</param>
void TubeClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);

	crc(Enter.X);
	crc(Enter.Y);
	crc(Exit.X);
	crc(Exit.Y);
	crc(EnterDir);
	for (int i = 0; i < 100; i++) {
		crc(Dirs[i]);
	}
	crc(Count);
}


/// <summary>
/// Fetches the RTTI type of this object.
/// </summary>
/// <returns>Returns with RTTI_TUBE.</returns>
RTTIType TubeClass::Fetch_RTTI(void) const
{
	return(RTTI_TUBE);
}


/// <summary>
/// Fetches the class identifier of this object.
/// This routine is used by the save game system so that it knows what kind of object to
/// construct when the stream is read back in.
/// </summary>
/// <param name="retval">Pointer to the place to store the class identifier.</param>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE TubeClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_TubeClass;
	return(S_OK);
}


namespace
{
	TunnelTraffic::TubeEndpoints Make_Endpoints(TubeClass const & tube)
	{
		return(TunnelTraffic::TubeEndpoints{
			static_cast<int>(tube.Enter.X),
			static_cast<int>(tube.Enter.Y),
			static_cast<int>(tube.Exit.X),
			static_cast<int>(tube.Exit.Y)
		});
	}


	int Remaining_Tube_Steps(FootClass const * foot, TubeClass const * tube)
	{
		if (foot == NULL || tube == NULL) {
			return(0);
		}
		int const step = std::clamp(static_cast<int>(foot->CurrentTubeDir), 0, 99);
		if (tube->Dirs[step] == FACING_NONE) {
			return(0);
		}
		return(std::max(0, tube->Count - step));
	}


	bool Is_Clear_Off_Tunnel_Cell(FootClass * foot, Cell const & checkcell, FacingType dir)
	{
		if (!Map.In_Local_Radar(checkcell)) {
			return(false);
		}
		CellClass const * cptr = &Map[checkcell];
		if (cptr->Land_Type() == LAND_TUNNEL || cptr->Has_Tunnel() || cptr->IsUnderBridge) {
			return(false);
		}
		if (foot->IsLocked && !foot->Is_In_Same_Zone(checkcell)) {
			return(false);
		}
		return(foot->Can_Enter_Cell(cptr, dir, foot->Get_Cell_Height()) == MOVE_OK);
	}


	bool Is_Harvester_Foot(FootClass const * foot)
	{
		if (foot == NULL || foot->RTTI != RTTI_UNIT) {
			return(false);
		}
		UnitTypeClass const * uc = static_cast<UnitClass const *>(foot)->Class;
		return(uc != NULL && (uc->IsToHarvest || uc->IsToVeinHarvest));
	}
}


bool TubeClass::Is_Sibling_Of(TubeClass const & other) const
{
	return(this != &other && TunnelTraffic::Are_Sibling_Tubes(Make_Endpoints(*this), Make_Endpoints(other)));
}


bool TubeClass::Is_Counterflow_Of(TubeClass const & other) const
{
	return(this != &other && TunnelTraffic::Are_Counterflow_Tubes(Make_Endpoints(*this), Make_Endpoints(other)));
}


int TubeClass::Count_Tube_Occupants(int tube_index, bool * out_has_stalled_exit)
{
	if (out_has_stalled_exit != NULL) {
		*out_has_stalled_exit = false;
	}
	if (tube_index < TUBE_FIRST || tube_index >= Tubes.Count() || Tubes[tube_index] == NULL) {
		return(0);
	}

	TubeClass const * tube = Tubes[tube_index];
	int count = 0;

	auto inspect = [&](FootClass const * foot) {
		if (foot != NULL && foot->IsActive && !foot->IsInLimbo && foot->CurrentTube == tube_index) {
			count++;
			if (out_has_stalled_exit != NULL && Remaining_Tube_Steps(foot, tube) == 0) {
				*out_has_stalled_exit = true;
			}
		}
	};

	for (int i = 0; i < Units.Count(); i++) {
		inspect(Units[i]);
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		inspect(Infantry[i]);
	}

	return(count);
}


int TubeClass::Count_Counterflow_Traffic(int tube_index, bool * out_approaching_exit)
{
	if (out_approaching_exit != NULL) {
		*out_approaching_exit = false;
	}
	if (tube_index < TUBE_FIRST || tube_index >= Tubes.Count() || Tubes[tube_index] == NULL) {
		return(0);
	}

	TubeClass const * self = Tubes[tube_index];
	int count = 0;

	auto inspect = [&](FootClass const * foot) {
		if (foot == NULL || !foot->IsActive || foot->IsInLimbo) {
			return;
		}
		if (foot->CurrentTube < TUBE_FIRST || foot->CurrentTube >= Tubes.Count() || foot->CurrentTube == tube_index) {
			return;
		}
		TubeClass const * other = Tubes[foot->CurrentTube];
		if (other != NULL && self->Is_Counterflow_Of(*other)) {
			count++;
			if (out_approaching_exit != NULL && Remaining_Tube_Steps(foot, other) <= TunnelTraffic::EXIT_APPROACH_STEPS) {
				*out_approaching_exit = true;
			}
		}
	};

	for (int i = 0; i < Units.Count(); i++) {
		inspect(Units[i]);
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		inspect(Infantry[i]);
	}

	return(count);
}


bool TubeClass::Has_Exiting_Yield_Conflict(int enter_tube_index, Cell const & enter_cell, FootClass const * entering_foot)
{
	if (enter_tube_index < TUBE_FIRST || enter_tube_index >= Tubes.Count()) {
		return(false);
	}
	bool const unit_on_enter = (entering_foot != NULL && entering_foot->Get_Cell() == enter_cell);

	auto conflicts = [&](FootClass const * foot) {
		if (foot == NULL || foot == entering_foot || !foot->IsActive || foot->IsInLimbo) {
			return(false);
		}
		if (foot->CurrentTube < TUBE_FIRST || foot->CurrentTube >= Tubes.Count()) {
			return(false);
		}
		TubeClass const * active_tube = Tubes[foot->CurrentTube];
		if (active_tube == NULL) {
			return(false);
		}
		int const rem = Remaining_Tube_Steps(foot, active_tube);
		return(TunnelTraffic::Should_Yield_Entrance(
			enter_cell.X,
			enter_cell.Y,
			unit_on_enter,
			active_tube->Exit.X,
			active_tube->Exit.Y,
			foot->CurrentTube == enter_tube_index,
			rem));
	};

	for (int i = 0; i < Units.Count(); i++) {
		if (conflicts(Units[i])) {
			return(true);
		}
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		if (conflicts(Infantry[i])) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Does somebody hold a tunnel of one lane for the other direction?
/// Only the narrow tunnels of the further sets are asked for: the stock ones have lanes to spare. An object that is in the
/// lane between the rocks already goes on, so that it never blocks the way out for those who come. A train never waits, its
/// cars would stand in the lane while the engine does.
/// </summary>
/// <param name="tube_index">The tube that the object wants to take.</param>
/// <param name="ahead">How many steps the object is from its way in. It can come into the lane from the side as well.</param>
/// <param name="foot">The object that wants to go in.</param>
/// <returns>bool; Is the lane taken?</returns>
bool TubeClass::Is_Lane_Taken(int tube_index, int ahead, FootClass const * foot)
{
	if (tube_index < TUBE_FIRST || tube_index >= Tubes.Count() || Tubes[tube_index] == NULL) {
		return(false);
	}
	struct Mouth
	{
		Cell In;
		int Floor;

		bool Has(Cell const & cell) const
		{
			Cell own = In;
			for (int i = 0; i < TunnelSet::Shape::Lane_Length(Floor); i++) {
				if (own == cell) {
					return(true);
				}
				own = ::Adjacent_Cell(own, (FacingType)((TunnelSet::Way_In(Floor) + 4) % FACING_COUNT));
			}
			return(false);
		}
	};
	auto mouth_at = [](Cell const & cell) { return(Mouth{cell, IsometricTileTypeClass::Tunnel_At(Map[cell].ITType).Piece}); };
	Mouth const near_mouth = mouth_at(Tubes[tube_index]->Enter);
	Mouth const far_mouth = mouth_at(Tubes[tube_index]->Exit);
	int const set = IsometricTileTypeClass::Further_Set(Map[near_mouth.In].ITType);
	if (set < 0 || TunnelSet::Shape_Of_Further(set).Lanes != 1 || TunnelSet::Way_In(near_mouth.Floor) < 0 || TunnelSet::Way_In(far_mouth.Floor) < 0
		|| foot == NULL || foot->TClass->IsTrain || ahead >= TunnelSet::Shape::Lane_Length(near_mouth.Floor) + TunnelSet::Shape::ROOM_TO_LEAVE || near_mouth.Has(foot->Get_Cell())) {
		return(false);
	}

	auto is_against = [&](FootClass const * other) {
		if (other == NULL || other == foot || !other->IsActive || other->IsInLimbo) {
			return(false);
		}
		if (other->CurrentTube >= TUBE_FIRST && other->CurrentTube < Tubes.Count()) {
			return(TunnelTraffic::Is_Against(Cell(Tubes[other->CurrentTube]->Enter) == far_mouth.In, false, false, false, false));
		}
		if (other->IsOnBridge || other->In_Air() || other->In_Which_Layer() == LAYER_UNDERGROUND) {
			return(false);
		}
		Cell const at = other->Get_Cell();
		bool is_near = near_mouth.Has(at);
		bool is_far = far_mouth.Has(at);
		if (other->Locomotion != NULL && TunnelTraffic::Chebyshev(at.X, at.Y, near_mouth.In.X, near_mouth.In.Y) <= TunnelSet::Shape::LANE_MOST + 1) {
			is_near = is_near || near_mouth.Has(other->Locomotion->Head_To_Coord().As_Cell());
		}
		if (other->Locomotion != NULL && TunnelTraffic::Chebyshev(at.X, at.Y, far_mouth.In.X, far_mouth.In.Y) <= TunnelSet::Shape::LANE_MOST + 1) {
			is_far = is_far || far_mouth.Has(other->Locomotion->Head_To_Coord().As_Cell());
		}
		if (!is_near && !is_far) {
			return(false);
		}
		bool is_going_in = false;
		for (int step = 0; step <= TunnelSet::Shape::LANE_MOST && other->Path[step] != FACING_NONE; step++) {
			is_going_in = is_going_in || other->Path[step] == FACING_COUNT;
		}
		return(TunnelTraffic::Is_Against(false, is_near, is_far, is_going_in, other->Path[0] == FACING_NONE && other->NavCom != NULL));
	};
	for (int i = 0; i < Units.Count(); i++) {
		if (is_against(Units[i])) {
			return(true);
		}
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		if (is_against(Infantry[i])) {
			return(true);
		}
	}
	return(false);
}


TubeType TubeClass::Find_Free_Sibling_Exit(int tube_index, FootClass const * foot)
{
	if (tube_index < TUBE_FIRST || tube_index >= Tubes.Count() || Tubes[tube_index] == NULL || foot == NULL) {
		return(TUBE_NONE);
	}

	TubeClass const * primary = Tubes[tube_index];
	TubeType best_tube = TUBE_NONE;
	int best_dist = 0x7FFFFFFF;

	for (int i = 0; i < Tubes.Count(); i++) {
		if (i == tube_index || Tubes[i] == NULL) {
			continue;
		}
		TubeClass const * cand = Tubes[i];
		if (!primary->Is_Sibling_Of(*cand)) {
			continue;
		}
		Cell const exit_cell = cand->Exit;
		if (!Map.In_Local_Radar(exit_cell)) {
			continue;
		}
		CellClass const * cptr = &Map[exit_cell];
		if (cptr->Cell_Building() != NULL || cptr->Flag.Occupy.Vehicle) {
			continue;
		}
		if (foot->RTTI == RTTI_UNIT) {
			bool occupied = false;
			for (ObjectClass const * obj = cptr->Cell_Occupier(false); obj != NULL; obj = obj->Next) {
				if (obj != foot && (obj->RTTI == RTTI_UNIT || obj->RTTI == RTTI_INFANTRY || obj->RTTI == RTTI_BUILDING)) {
					occupied = true;
					break;
				}
			}
			if (occupied) {
				continue;
			}
		}
		if (foot->Can_Enter_Cell(cptr, FACING_NONE, cptr->Height, NULL, true) != MOVE_OK) {
			continue;
		}
		int const dist = TunnelTraffic::Chebyshev(primary->Exit.X, primary->Exit.Y, exit_cell.X, exit_cell.Y);
		if (dist < best_dist) {
			best_dist = dist;
			best_tube = static_cast<TubeType>(i);
		}
	}

	return(best_tube);
}


float TubeClass::AStar_Tunnel_Penalty(int tube_index, FootClass const * foot, MoveType exit_move, CellClass const * from_cell, CellClass const * exit_cell, bool avoid_hard)
{
	(void)from_cell;

	if (tube_index < TUBE_FIRST || tube_index >= Tubes.Count() || Tubes[tube_index] == NULL) {
		return(0.0f);
	}

	TubeClass const * tube = Tubes[tube_index];

	bool has_stalled_exit = false;
	int const same_occ = Count_Tube_Occupants(tube_index, &has_stalled_exit);

	bool counter_approaching = false;
	int const counter_occ = Count_Counterflow_Traffic(tube_index, &counter_approaching);

	// Count queued or stalled surface movers near either tunnel mouth so jammed entrances divert traffic.
	int surface_queued = 0;
	auto inspect_surface = [&](FootClass const * other) {
		if (other == NULL || other == foot || !other->IsActive || other->IsInLimbo || other->CurrentTube >= TUBE_FIRST) {
			return;
		}
		if (other->Locomotion != NULL && other->Locomotion->Is_Really_Moving_Now()) {
			return;
		}
		Cell const ocell = other->Get_Cell();
		int const d_enter = TunnelTraffic::Chebyshev(ocell.X, ocell.Y, tube->Enter.X, tube->Enter.Y);
		int const d_exit = TunnelTraffic::Chebyshev(ocell.X, ocell.Y, tube->Exit.X, tube->Exit.Y);
		if (d_enter > TunnelTraffic::SIBLING_MOUTH_RADIUS && d_exit > TunnelTraffic::SIBLING_MOUTH_RADIUS) {
			return;
		}
		if (other->NavCom != NULL || other->PathDelay > 0 || d_enter == 0 || d_exit == 0) {
			surface_queued++;
		}
	};
	for (int i = 0; i < Units.Count(); i++) {
		inspect_surface(Units[i]);
	}
	for (int i = 0; i < Infantry.Count(); i++) {
		inspect_surface(Infantry[i]);
	}

	float penalty = TunnelTraffic::Edge_Traffic_Penalty(same_occ, has_stalled_exit, counter_occ, counter_approaching, surface_queued, Is_Harvester_Foot(foot));

	if (exit_move > MOVE_OK) {
		if (avoid_hard && (exit_move == MOVE_TEMP || exit_move == MOVE_MOVING_BLOCK)) {
			penalty += 24.0f;
		} else if (exit_move == MOVE_TEMP) {
			penalty += 8.0f;
		} else if (exit_move == MOVE_MOVING_BLOCK) {
			penalty += 4.0f;
		} else {
			penalty += 12.0f;
		}
	}
	if (exit_cell != NULL && exit_cell->IsPredictedPath) {
		penalty += 3.0f;
	}

	return(penalty);
}


bool TubeClass::Clear_Tunnel_Mouth(FootClass * foot, Cell const & mouth_cell, FacingType preferred_dir)
{
	if (foot == NULL || !foot->IsActive || foot->IsInLimbo || foot->CurrentTube >= TUBE_FIRST) {
		return(false);
	}
	if (foot->TClass->IsTrain || !foot->Can_Scatter() || foot->Current_Mission_Control().IsParalyzed) {
		return(false);
	}
	if (foot->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(foot)->IsDumping) {
		return(false);
	}
	if (foot->NavCom != NULL && foot->NavCom != &Map[mouth_cell] && foot->Locomotion != NULL && foot->Locomotion->Is_Really_Moving_Now()) {
		return(false);
	}

	if (foot->Yield_To_Priority_Mover(NULL, mouth_cell, preferred_dir)) {
		return(true);
	}

	int const pref = (preferred_dir >= FACING_FIRST && preferred_dir < FACING_COUNT)
		? static_cast<int>(preferred_dir)
		: static_cast<int>(foot->PrimaryFacing.Current().As_Dir8());

	Cell dest = CELL_NONE;
	for (int attempt = 0; attempt < FACING_COUNT; attempt++) {
		FacingType const dir = static_cast<FacingType>(TunnelTraffic::Next_Tunnel_Scatter_Dir(attempt, pref));
		Cell const checkcell = Adjacent_Cell(mouth_cell, dir);
		if (Is_Clear_Off_Tunnel_Cell(foot, checkcell, dir)) {
			dest = checkcell;
			break;
		}
	}

	if (dest == CELL_NONE) {
		for (int attempt = 0; attempt < FACING_COUNT && dest == CELL_NONE; attempt++) {
			FacingType const dir1 = static_cast<FacingType>(TunnelTraffic::Next_Tunnel_Scatter_Dir(attempt, pref));
			Cell const mid = Adjacent_Cell(mouth_cell, dir1);
			if (!Map.In_Local_Radar(mid) || Map[mid].IsUnderBridge) {
				continue;
			}
			for (int sub = 0; sub < FACING_COUNT; sub++) {
				FacingType const dir2 = static_cast<FacingType>(TunnelTraffic::Next_Tunnel_Scatter_Dir(sub, static_cast<int>(dir1)));
				Cell const far_cell = Adjacent_Cell(mid, dir2);
				if (Is_Clear_Off_Tunnel_Cell(foot, far_cell, dir2)) {
					dest = far_cell;
					break;
				}
			}
		}
	}

	if (dest == CELL_NONE) {
		int const zone = foot->IsLocked ? Map.Get_Cell_Zone(mouth_cell, foot->TClass->MZone, false) : -1;
		Cell const nearby = Map.Nearby_Location(mouth_cell, foot->TClass->Speed, zone, foot->TClass->MZone, false, Point2D(1, 1), false, true);
		if (nearby != CELL_NONE && nearby != mouth_cell && Map[nearby].Land_Type() != LAND_TUNNEL && !Map[nearby].Has_Tunnel()) {
			dest = nearby;
		}
	}

	if (dest != CELL_NONE) {
		if (foot->NavCom != NULL && foot->NavCom != &Map[mouth_cell]) {
			foot->RouteQueue.Add_Head(foot->NavCom);
			foot->Assign_Destination(&Map[dest], false);
		} else {
			if (foot->Mission != MISSION_HARVEST) {
				foot->Assign_Mission(MISSION_MOVE);
			}
			foot->Assign_Destination(&Map[dest], false);
		}
		return(true);
	}

	return(false);
}
