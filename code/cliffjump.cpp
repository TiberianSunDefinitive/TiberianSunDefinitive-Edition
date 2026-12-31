/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "cliffjump.h"

#include "_map.h"
#include "cell.h"
#include "cliffleap.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "event.h"
#include "globals.h"
#include "house.h"
#include "infatype.h"
#include "infantry.h"
#include "inline.h"
#include "rulegate.h"
#include "target.h"

#include <cstdlib>
#include <vector>


namespace {

// One soldier the local player is clicking. Never saved and never read by the simulation.
struct Jumper
{
	int Who = 0;				// The soldier's object ID.
	CliffJump::Tally Tally;
	int Height = 0;			// The ground height he stood on at the first click.
	bool IsWalking = false;	// On his way to the edge.
	Cell Edge;
	Cell Landing;
	int Deadline = 0;
};

int const WALK_TIME = 600;

std::vector<Jumper> _Jumpers;
bool _Sending = false;
int _LastFrame = -1;

void Check_Frame(void)
{
	int const now = (int)Frame;
	if (_LastFrame >= 0 && now < _LastFrame) {
		CliffJump::Clear();
	}
	_LastFrame = now;
}


bool Can_Jump(InfantryClass const * infantry)
{
	return(RuleGate::Cliff_Leap_Rules() && infantry->IsActive && !infantry->IsInLimbo && infantry->IsDown && infantry->Strength > 0
		&& !infantry->Class->IsJumpJet && !infantry->IsOnBridge && !infantry->IsTethered && infantry->StunDuration == 0);
}


// The falling edge within reach that suits best: near the soldier, a short way out, and landing near the clicked cell.
bool Find_Edge(InfantryClass const * infantry, Cell const & clicked, int reach, int height, Cell & edge, Cell & landing)
{
	Cell const here = infantry->PositionCoord.As_Cell();
	int best = -1;
	for (int y = -reach; y <= reach; y++) {
		for (int x = -reach; x <= reach; x++) {
			Cell const cell = here + Cell(x, y);
			if (!Map.In_Radar(cell) || Map[cell].Height != height) {
				continue;
			}
			int count = 0;
			CliffLeap::OutEdge const * edges = Map.Cliff_Leap_Edges_At(cell, count);
			if (edges == NULL) {
				continue;
			}
			if (cell != here && (!Map.Is_Same_Cell_Zone(here, cell, infantry->Class->MZone, false, false, false) || infantry->Can_Enter_Cell(&Map[cell]) != MOVE_OK)) {
				continue;
			}
			for (int index = 0; index < count; index++) {
				if (edges[index].Rising) {
					continue;
				}
				int const dx = edges[index].ToX - clicked.X;
				int const dy = edges[index].ToY - clicked.Y;
				int const score = dx * dx + dy * dy + 3 * (x * x + y * y) + 4 * edges[index].Span * edges[index].Span;
				if (best < 0 || score < best) {
					best = score;
					edge = cell;
					landing = Cell(edges[index].ToX, edges[index].ToY);
				}
			}
		}
	}
	return(best >= 0);
}


InfantryClass * Soldier(Jumper const & jumper)
{
	for (int index = 0; index < Infantry.Count(); index++) {
		if (Infantry[index]->Fetch_ID() == jumper.Who) {
			return(Infantry[index]);
		}
	}
	return(NULL);
}

}


void CliffJump::Clear(void)
{
	_Jumpers.clear();
	_Sending = false;
	_LastFrame = -1;
}


std::function<void()> CliffJump::Keep(void)
{
	return(Keep_State(_Jumpers));
}


bool CliffJump::Click(InfantryClass * infantry, Cell const & cell)
{
	Check_Frame();
	if (DevOptions.Enabled && !DevOptions.CliffJump) {
		_Jumpers.clear();
		return(false);
	}
	if (!Can_Jump(infantry) || !Map.In_Radar(cell)) {
		return(false);
	}

	int const who = infantry->Fetch_ID();
	Jumper * jumper = NULL;
	for (Jumper & entry : _Jumpers) {
		if (entry.Who == who) {
			jumper = &entry;
			break;
		}
	}

	int const here = Map[infantry->PositionCoord.As_Cell()].Height;
	Cell edge;
	Cell landing;
	Jumper const before = (jumper != NULL) ? *jumper : Jumper();
	Jumper next = before;
	next.Who = who;
	if (Note_Click(next.Tally, cell.X, cell.Y, (int)Frame) == 1) {
		next.Height = here;
		if (!Find_Edge(infantry, cell, EDGE_REACH, here, edge, landing)) {
			next.Tally.Count = 0;
		}
	}
	if (Map[cell].Height >= next.Height) {
		next.Tally.Count = 0;
	}
	if (jumper == NULL) {
		if (next.Tally.Count == 0) {
			return(false);
		}
		_Jumpers.push_back(next);
		jumper = &_Jumpers.back();
	} else {
		*jumper = next;
	}
	if (jumper->Tally.Count < ORDERS || here != jumper->Height || !Find_Edge(infantry, cell, WALK_REACH, here, edge, landing)) {
		return(false);
	}

	DebugString("[CLIFFJUMP] frame=%d %s #%d has had enough: edge %d,%d landing %d,%d\n", (int)Frame, infantry->Class->Name(),
		infantry->Fetch_ID(), (int)edge.X, (int)edge.Y, (int)landing.X, (int)landing.Y);
	jumper->Tally.Count = 0;
	jumper->IsWalking = true;
	jumper->Edge = edge;
	jumper->Landing = landing;
	jumper->Deadline = (int)Frame + WALK_TIME;
	_Sending = true;
	infantry->Player_Assign_Mission(MISSION_MOVE, NULL, &Map[edge]);
	_Sending = false;
	return(true);
}


void CliffJump::Other_Order(TechnoClass const * techno, bool is_move)
{
	if (_Sending || _Jumpers.empty()) {
		return;
	}
	int const who = techno->Fetch_ID();
	for (Jumper & jumper : _Jumpers) {
		if (jumper.Who == who) {
			jumper.IsWalking = false;
			if (!is_move) {
				jumper.Tally.Count = 0;
			}
		}
	}
}


void CliffJump::Update(void)
{
	Check_Frame();
	for (size_t index = 0; index < _Jumpers.size();) {
		Jumper & jumper = _Jumpers[index];
		InfantryClass * infantry = Soldier(jumper);
		int const now = (int)Frame;
		bool const counting = jumper.Tally.Count > 0 && now >= jumper.Tally.Frame && now - jumper.Tally.Frame <= CLICK_GAP;
		bool const walking = jumper.IsWalking && now <= jumper.Deadline && jumper.Deadline - now <= WALK_TIME;
		bool keep = infantry != NULL && PlayerPtr != NULL && infantry->House == PlayerPtr && infantry->Locomotion != NULL && Can_Jump(infantry) && (counting || walking);
		if (keep && walking && !infantry->Locomotion->Is_Moving() && infantry->PositionCoord.As_Cell() == jumper.Edge) {
			OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::CLIFF_JUMP, TargetClass(infantry), TargetClass(&Map[jumper.Landing])));
			keep = false;
		}
		if (keep) {
			index++;
		} else {
			_Jumpers.erase(_Jumpers.begin() + (std::ptrdiff_t)index);
		}
	}
}


bool CliffJump::Jump(InfantryClass * infantry, Cell const & landing)
{
	if (infantry == NULL || infantry->Locomotion == NULL || !Can_Jump(infantry) || infantry->Is_Cliff_Leaping() || infantry->Locomotion->Is_Moving()) {
		return(false);
	}
	int count = 0;
	CliffLeap::OutEdge const * edges = Map.Cliff_Leap_Edges_At(infantry->PositionCoord.As_Cell(), count);
	for (int index = 0; index < count; index++) {
		if (edges[index].Rising || edges[index].ToX != landing.X || edges[index].ToY != landing.Y) {
			continue;
		}
		infantry->Transmit_Message(RADIO_OVER_OUT);
		infantry->Assign_Target(NULL);
		infantry->Assign_Destination(NULL);
		infantry->Assign_Mission(MISSION_GUARD);
		infantry->Commence();
		infantry->Link_Cliff_Leap(Map[landing].Cell_Coord());
		return(true);
	}
	return(false);
}
