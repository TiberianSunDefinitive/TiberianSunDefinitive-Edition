/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "handstairs.h"

#include "building.h"
#include "building3d.h"
#include "builtype.h"
#include "globals.h"
#include "infantry.h"
#include "meshrigs.h"
#include "renderinterp.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

struct Climber
{
	int Soldier;
	int Hand;
	double Since;		// Game seconds.
};

constexpr float MESH_PER_LEPTON = 33.9411255f / float(CELL_LEPTON_W);
constexpr float MIDDLE = 2.83f;				// The model's origin lies so far west and north of the middle of the foundation, mesh units.
constexpr double WALKS_SECONDS = 3.2;		// The slowest soldier has left the stairs by then,
constexpr double LATE_SECONDS = 0.6;		// and one who has been stopped is brought back in this time.

std::vector<Climber> _Climbers;

void Expire_Climbers()
{
	static double last = -1.0;
	double const now = RenderInterp::Game_Seconds();
	if (now == last) return;
	last = now;
	std::erase_if(_Climbers, [now](Climber const & c) { return now < c.Since || now - c.Since >= WALKS_SECONDS + LATE_SECONDS; });
}


BuildingClass const * Find_Hand(int id)
{
	for (int i = 0; i < Buildings.Count(); ++i) {
		BuildingClass const * const building = Buildings[i];
		if (building != nullptr && building->Fetch_ID() == id) {
			return building->IsActive && !building->IsInLimbo && building->Class != nullptr ? building : nullptr;
		}
	}
	return nullptr;
}


// A place of the map in the space of the building's model.
void In_Model(BuildingClass const & hand, Coord const & at, float & x, float & y)
{
	Cell const corner = hand.PositionCell;
	float const middle_x = (float(corner.X) + 0.5f * float(hand.Class->Width())) * float(CELL_LEPTON_W);
	float const middle_y = (float(corner.Y) + 0.5f * float(hand.Class->Height())) * float(CELL_LEPTON_W);
	x = (float(at.X) - middle_x) * MESH_PER_LEPTON + MIDDLE;
	y = (middle_y - float(at.Y)) * MESH_PER_LEPTON - MIDDLE;
}

}	// namespace


void HandStairs::Note(BuildingClass const & hand, TechnoClass const & soldier)
{
	if (soldier.RTTI != RTTI_INFANTRY || hand.Class == nullptr || !hand.Class->IsNODBarracks || !Building3D::Has_Stairs(hand)) return;
	float x, y;
	In_Model(hand, soldier.Center_Coord(), x, y);
	if (std::fabs(x - GpuMeshRigs::Stairs::DOOR_X) > 4.0f || std::fabs(y - GpuMeshRigs::Stairs::DOOR_Y) > 4.0f) return;
	Expire_Climbers();
	std::erase_if(_Climbers, [&soldier](Climber const & climber) { return climber.Soldier == soldier.Fetch_ID(); });
	_Climbers.push_back({ soldier.Fetch_ID(), hand.Fetch_ID(), RenderInterp::Game_Seconds() });
}


bool HandStairs::Climbs(InfantryClass const & soldier, Shift & shift)
{
	shift = Shift{};
	Expire_Climbers();
	auto const it = std::find_if(_Climbers.begin(), _Climbers.end(), [&soldier](Climber const & climber) { return climber.Soldier == soldier.Fetch_ID(); });
	if (it == _Climbers.end()) return false;

	double const past = RenderInterp::Game_Seconds() - it->Since;
	BuildingClass const * const hand = Find_Hand(it->Hand);
	if (hand == nullptr || past < 0.0 || past >= WALKS_SECONDS + LATE_SECONDS || soldier.IsInLimbo || soldier.Strength <= 0 || soldier.HeightAGL > 0) {
		_Climbers.erase(it);
		return false;
	}
	if (!Building3D::Has_Stairs(*hand)) return false;

	Coord at = soldier.Center_Coord();
	RenderInterp::Lerp(&soldier, at);
	float x, y;
	In_Model(*hand, at, x, y);
	auto const step = GpuMeshRigs::Stairs::Climb(x, y, float((past - WALKS_SECONDS) / LATE_SECONDS));
	shift.X = 0.70710678f * (step.X + step.Y);
	shift.Y = 0.35355339f * (step.X - step.Y) + GpuMeshRigs::UPRIGHT * step.Down;
	shift.ZAdjust = int(std::lround(step.Down / GpuMeshRigs::UPRIGHT));
	shift.Turn = step.Turn;
	return true;
}


void HandStairs::Clear(void)
{
	_Climbers.clear();
}
