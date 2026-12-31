/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "barracksdoor.h"

#include "barracksdoormath.h"
#include "building.h"
#include "building3d.h"
#include "builtype.h"
#include "globals.h"
#include "index.h"
#include "infantry.h"
#include "renderinterp.h"
#include "target.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

struct Leaver
{
	int Soldier;
	int Barracks;
	double Since;		// Game seconds.
};

constexpr float MESH_PER_LEPTON = 33.9411255f / float(CELL_LEPTON_W);
constexpr float MIDDLE = 8.485f;			// The model's origin lies so far west and north of the middle of the foundation, mesh units.
constexpr double WALKS_SECONDS = 3.2;		// The slowest soldier is on his own way by then,
constexpr double LATE_SECONDS = 0.6;		// and one who has been stopped is brought back in this time.
constexpr double APPEARS_SECONDS = 0.18;

std::vector<Leaver> _Leavers;


template<class T> T const * Find(DynamicVectorClass<T *> const & all, int id)
{
	for (int i = 0; i < all.Count(); ++i) {
		if (all[i] != nullptr && all[i]->Fetch_ID() == id) return all[i];
	}
	return nullptr;
}


// A place of the map in the space of the building's model.
void In_Model(BuildingClass const & barracks, Coord const & at, float & x, float & y)
{
	Cell const corner = barracks.PositionCell;
	float const middle_x = (float(corner.X) + 0.5f * float(barracks.Class->Width())) * float(CELL_LEPTON_W);
	float const middle_y = (float(corner.Y) + 0.5f * float(barracks.Class->Height())) * float(CELL_LEPTON_W);
	x = (float(at.X) - middle_x) * MESH_PER_LEPTON + MIDDLE;
	y = (middle_y - float(at.Y)) * MESH_PER_LEPTON - MIDDLE;
}


// False when he is no longer one who walks out.
bool Still_Leaves(Leaver const & leaver, InfantryClass const * soldier)
{
	double const past = RenderInterp::Game_Seconds() - leaver.Since;
	return soldier != nullptr && past >= 0.0 && past < WALKS_SECONDS + LATE_SECONDS && !soldier->IsInLimbo && soldier->Strength > 0
		&& soldier->HeightAGL <= 0;
}

}	// namespace


void BarracksDoor::Note(BuildingClass const & barracks, TechnoClass const & soldier)
{
	if (soldier.RTTI != RTTI_INFANTRY || barracks.Class == nullptr || !barracks.Class->IsGDIBarracks || !Building3D::Has_Part(barracks, "door_l")) return;
	float x, y;
	In_Model(barracks, soldier.Center_Coord(), x, y);
	if (std::fabs(x - BarracksDoorMath::APPEARS_X) > 4.0f || std::fabs(y - BarracksDoorMath::APPEARS_Y) > 4.0f) return;
	std::erase_if(_Leavers, [&soldier](Leaver const & leaver) { return leaver.Soldier == soldier.Fetch_ID(); });
	_Leavers.push_back({ soldier.Fetch_ID(), barracks.Fetch_ID(), RenderInterp::Game_Seconds() });
}


bool BarracksDoor::Passes(BuildingClass const & barracks)
{
	if (_Leavers.empty()) return false;
	double const now = RenderInterp::Game_Seconds();
	std::erase_if(_Leavers, [now](Leaver const & e) { return now < e.Since || now - e.Since >= WALKS_SECONDS + LATE_SECONDS; });
	for (Leaver const & leaver : _Leavers) {
		if (leaver.Barracks != barracks.Fetch_ID()) continue;
		AbstractClass const * const raw = TargetTracker[leaver.Soldier];
		if (raw == nullptr || raw->Fetch_RTTI() != RTTI_INFANTRY || raw->Fetch_ID() != leaver.Soldier) continue;
		auto const * const soldier = static_cast<InfantryClass const *>(raw);
		if (!Still_Leaves(leaver, soldier)) continue;
		Coord at = soldier->Center_Coord();
		RenderInterp::Lerp(soldier, at);
		float x, y;
		In_Model(barracks, at, x, y);
		if (BarracksDoorMath::Walked(y) < BarracksDoorMath::THROUGH && RenderInterp::Game_Seconds() - leaver.Since < WALKS_SECONDS) return true;
	}
	return false;
}


bool BarracksDoor::Leaves(InfantryClass const & soldier, HandStairs::Shift & shift, float & appears)
{
	shift = HandStairs::Shift{};
	appears = 0.0f;
	auto const it = std::find_if(_Leavers.begin(), _Leavers.end(), [&soldier](Leaver const & leaver) { return leaver.Soldier == soldier.Fetch_ID(); });
	if (it == _Leavers.end()) return false;

	BuildingClass const * const barracks = Find(Buildings, it->Barracks);
	if (!Still_Leaves(*it, &soldier) || barracks == nullptr || !barracks->IsActive || barracks->IsInLimbo || barracks->Class == nullptr) {
		_Leavers.erase(it);
		return false;
	}
	if (!Building3D::Has_Part(*barracks, "door_l")) return false;

	double const past = RenderInterp::Game_Seconds() - it->Since;
	Coord at = soldier.Center_Coord();
	RenderInterp::Lerp(&soldier, at);
	float x, y;
	In_Model(*barracks, at, x, y);
	auto const place = BarracksDoorMath::Comes_Out(x, y, float((past - WALKS_SECONDS) / LATE_SECONDS));
	shift.X = 0.70710678f * (place.X + place.Y);
	shift.Y = 0.35355339f * (place.X - place.Y) - GpuMeshRigs::UPRIGHT * place.Up;
	shift.ZAdjust = -int(std::lround(place.Up / GpuMeshRigs::UPRIGHT));
	shift.Turn = place.Turn;
	if (past < APPEARS_SECONDS) appears = std::max(float(past / APPEARS_SECONDS), 0.02f);
	return true;
}


void BarracksDoor::Clear(void)
{
	_Leavers.clear();
}
