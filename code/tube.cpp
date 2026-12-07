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
#include "foot.h"
#include "globals.h"
#include "infantry.h"
#include "inline.h"
#include "savestream.h"
#include "tracker.h"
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
/// A tunnel is created for every entry found, and the cell each one is entered from is
/// stamped with the index of the tunnel that leads out of it.
/// </summary>
void TubeClass::Read_INI(CCINIClass const & ini)
{
	// A field missing from a tunnel line reads as the fallback instead of being handed to atoi.
	auto field = [](char const * token, int fallback) {return(token != NULL ? atoi(token) : fallback);};

	int count = ini.Entry_Count(INI_NAME);

	for (int index = 0; index < count; index++) {

		char const * entry = ini.Get_Entry(INI_NAME, index);
		std::string line = ini.Get_String(INI_NAME, entry);

		TubeClass * tube = new TubeClass(Cell(0,0));

		tube->Enter.X = field(strtok(line.data(), ","), 0);
		tube->Enter.Y = field(strtok(NULL, ","), 0);
		tube->EnterDir = (FacingType)field(strtok(NULL, ","), 0);
		tube->Exit.X = field(strtok(NULL, ","), 0);
		tube->Exit.Y = field(strtok(NULL, ","), 0);

		tube->Count = -1;
		for (int dir = 0; dir < 100; dir++) {
			tube->Dirs[dir] = (FacingType)field(strtok(NULL, ","), (int)FACING_NONE);
			tube->Count++;
			if (tube->Dirs[dir] == FACING_NONE) break;
		}

		Map[tube->Enter].Tube = index;
	}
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
