/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "carrierwalk.h"

#include "_map.h"
#include "_rect.h"
#include "carrierwalkmath.h"
#include "cell.h"
#include "globals.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "infantry.h"
#include "infantry3d.h"
#include "infatype.h"
#include "renderinterp.h"
#include "tactical.h"
#include "unit.h"
#include "unittype.h"
#include "vehicle3d.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace {

using CarrierWalkMath::Leg;
using CarrierWalkMath::Place;

struct Walker
{
	int Soldier = -1;
	int Carrier = -1;
	Vehicle3D::RampPlace Ramp;			// As it was last seen.
	CarrierWalkMath::Man Man;
	double Seen = 0.0;
	unsigned Picture = 0;
	float Fades = 1.0f;					// The carrier drives off with him still beside it.
	CarrierWalk::Step Step;
};

constexpr float MESH_PER_LEPTON = 33.9411255f / float(CELL_LEPTON_W);
constexpr float LAST_STEP = 62.0f;		// A cell and a bit slantwise, mesh units.
constexpr float SOLDIER_PX = 28.0f;		// How tall he is drawn, with room to spare.
constexpr double FORGOTTEN = 1.0;		// Seconds out of view.
constexpr float DOOR_SECONDS = 0.14f;	// GpuMeshPose::TRANSPORT_DOOR_OPEN_S.
static_assert(DOOR_SECONDS == GpuMeshPose::TRANSPORT_DOOR_OPEN_S);

std::vector<Walker> _Walkers;


Walker * Find(int soldier)
{
	auto const it = std::find_if(_Walkers.begin(), _Walkers.end(), [soldier](Walker const & walker) { return walker.Soldier == soldier; });
	return it != _Walkers.end() ? &*it : nullptr;
}


Coord Drawn_Place(InfantryClass const & soldier)
{
	Coord at = soldier.Center_Coord();
	RenderInterp::Lerp(&soldier, at);
	return at;
}


Place In_Hull(Vehicle3D::RampPlace const & ramp, Coord const & at)
{
	float const x = float(at.X - ramp.World.X) * MESH_PER_LEPTON;
	float const y = float(ramp.World.Y - at.Y) * MESH_PER_LEPTON;
	float const z = float(at.Z - ramp.World.Z) * MESH_PER_LEPTON - ramp.Lift;
	Place place;
	GpuMeshPose::Rotation_Inverse(ramp.Hull).Rotate_Vec(x, y, z, place.X, place.Y, place.Z);
	return place;
}


void Shift_By(float x, float y, float z, HandStairs::Shift & shift)
{
	shift.X = GpuMeshPose::INV_SQRT2 * (x + y);
	shift.Y = 0.5f * GpuMeshPose::INV_SQRT2 * (x - y) - GpuMeshPose::SIN_60 * z;
	shift.ZAdjust = -int(std::lround(z / GpuMeshPose::SIN_60));
}


bool Can_Walk(InfantryClass const & soldier)
{
	return soldier.Class != nullptr && !soldier.Class->IsDoggie && soldier.HeightAGL <= 0 && soldier.CurrentTube == -1 && Infantry3D::Has_Resident_Model(soldier);
}


// Whether there is clear ground at the foot of the ramp that a soldier could walk over.
bool Ground_At_Foot(Vehicle3D::RampPlace const & ramp)
{
	float x, y, z;
	ramp.Hull.Rotate_Vec(ramp.Carrier.Foot, 0.0f, 0.0f, x, y, z);
	Coord const at(ramp.World.X + int(std::lround(x / MESH_PER_LEPTON)), ramp.World.Y - int(std::lround(y / MESH_PER_LEPTON)),
		ramp.World.Z + int(std::lround(z / MESH_PER_LEPTON)));
	Cell const cell = at.As_Cell();
	if (!Map.Is_Valid(cell)) return false;
	CellClass const & ground = Map[cell];
	LandType const land = ground.Land_Type();
	return land != LAND_WATER && land != LAND_WALL && land != LAND_ROCK
		&& ground.Cell_Building() == NULL && std::abs(Map.Get_Height_GL(at) - at.Z) <= LEVEL_LEPTON_H / 2;
}


Walker * Begin(UnitClass const & carrier, InfantryClass const & soldier)
{
	Walker walker;
	if (!Can_Walk(soldier) || !Vehicle3D::Ramp(carrier, walker.Ramp) || !Ground_At_Foot(walker.Ramp)) return nullptr;
	walker.Soldier = soldier.Fetch_ID();
	walker.Carrier = carrier.Fetch_ID();
	walker.Seen = RenderInterp::Seen_Seconds();
	walker.Picture = GpuMesh_Picture();
	walker.Man.Beside = (float(unsigned(walker.Soldier) * 5u % 7u) / 6.0f - 0.5f) * 0.4f * walker.Ramp.Carrier.Door;
	walker.Man.At = In_Hull(walker.Ramp, Drawn_Place(soldier));
	std::erase_if(_Walkers, [&walker](Walker const & old) { return old.Soldier == walker.Soldier || walker.Seen - old.Seen > FORGOTTEN || walker.Seen < old.Seen; });
	_Walkers.push_back(walker);
	return &_Walkers.back();
}


UnitClass const * Boards(InfantryClass const & soldier)
{
	if (soldier.NavCom == NULL || soldier.Mission != MISSION_ENTER || soldier.NavCom->Fetch_RTTI() != RTTI_UNIT || soldier.Locomotion == NULL) return nullptr;
	UnitClass const * const carrier = static_cast<UnitClass const *>(soldier.NavCom);
	if (carrier->Class == NULL || carrier->Class->Max_Passengers() <= 0) return nullptr;
	return Coord(soldier.Locomotion->Head_To_Coord()).As_Cell() == carrier->PositionCell ? carrier : nullptr;
}


// Once in every picture.
void Go_On(Walker & walker, UnitClass const * carrier, Place const & own)
{
	unsigned const picture = GpuMesh_Picture();
	if (picture == walker.Picture) return;
	walker.Picture = picture;
	double const now = RenderInterp::Seen_Seconds();
	float const dt = float(std::clamp(now - walker.Seen, 0.0, 0.25));
	walker.Seen = now;
	CarrierWalkMath::Advance(walker.Man, walker.Ramp.Carrier, own, dt);
	if (carrier != nullptr && CarrierWalkMath::Needs_Door(walker.Man, walker.Ramp.Carrier)) Vehicle3D::Open_Ramp(*carrier);
}


void Take_Step(Walker & walker, Place const & from)
{
	CarrierWalkMath::Man const & man = walker.Man;
	GpuMeshPose::Mat34 const & hull = walker.Ramp.Hull;
	float x, y, z;
	hull.Rotate_Vec(man.At.X - from.X, man.At.Y - from.Y, man.At.Z - from.Z, x, y, z);
	Shift_By(x, y, z, walker.Step.Shift);
	hull.Rotate_Vec(std::cos(man.Heads), std::sin(man.Heads), 0.0f, x, y, z);
	walker.Step.Shift.Turn = std::atan2(y, x);
	CarrierWalkMath::Carrier const & carrier = walker.Ramp.Carrier;
	float const out = CarrierWalkMath::Shows(man, carrier);
	walker.Step.Shows = out * walker.Fades;
	walker.Step.Over = 0.0f;
	HandStairs::Shift edge;
	hull.Rotate_Vec(carrier.Dir(), 0.0f, 0.0f, x, y, z);
	Shift_By(x, y, z, edge);
	if (out > 0.0f && out < 1.0f && edge.Y > 0.2f) {
		// The door is turned to the viewer. He is taller than the opening, so what is above its edge comes last, as he steps away from it.
		hull.Rotate_Vec(carrier.TopX - man.At.X, 0.0f, carrier.Top - man.At.Z, x, y, z);
		Shift_By(x, y, z, edge);
		float const lean = carrier.Dir() * (carrier.TopX - carrier.SillX);
		float const clear = (lean > 0.1f)
			? std::clamp((carrier.Dir() * (man.At.X - carrier.TopX) + 1.0f) / 2.2f, 0.0f, 1.0f)
			: out;
		walker.Step.Over = std::max(-edge.Y, 1.0f) + clear * SOLDIER_PX;
		walker.Step.Shows = std::min(6.0f * out, 1.0f) * walker.Fades;
	}
	walker.Step.Moves = man.Moves;
	walker.Step.Clip = man.Walked / CarrierWalkMath::STRIDE;
}

}	// namespace


bool CarrierWalk::Board(UnitClass const & carrier, InfantryClass const & soldier)
{
	Walker * walker = Find(soldier.Fetch_ID());
	if (walker == nullptr || walker->Carrier != carrier.Fetch_ID() || walker->Man.Way > Leg::ABOARD) {
		walker = Begin(carrier, soldier);
	}
	if (walker == nullptr) return false;
	walker->Man.Aboard = true;
	walker->Step.Aboard = true;
	return true;
}


bool CarrierWalk::Leave(UnitClass const & carrier, InfantryClass const & soldier)
{
	Walker * const walker = Begin(carrier, soldier);
	if (walker == nullptr) return false;
	CarrierWalkMath::Carrier const & hull = walker->Ramp.Carrier;
	walker->Man.At = Place{ hull.SillX - hull.Dir() * CarrierWalkMath::WITHIN, walker->Man.Beside, hull.Sill };
	walker->Man.Way = Leg::OUTSIDE;
	walker->Man.Heads = hull.Front ? 0.0f : GpuMeshPose::PI_F;
	walker->Man.Waits = DOOR_SECONDS * (1.0f - Vehicle3D::Transport_Door_Amount(carrier));
	return true;
}


bool CarrierWalk::Walks(InfantryClass const & soldier, Step & step)
{
	step = Step{};
	Walker * walker = Find(soldier.Fetch_ID());
	if (walker != nullptr && walker->Man.Aboard) {
		step = walker->Step;
		return soldier.IsInLimbo;
	}
	if (soldier.IsInLimbo || soldier.Strength <= 0) return false;
	UnitClass const * carrier = Boards(soldier);
	if (walker == nullptr) {
		if (carrier == nullptr) return false;
		Coord const at = soldier.Center_Coord();
		Coord const to = carrier->Center_Coord();
		if (std::hypot(float(at.X - to.X), float(at.Y - to.Y)) * MESH_PER_LEPTON > LAST_STEP) return false;
		walker = Begin(*carrier, soldier);
		if (walker == nullptr) return false;
	} else {
		if (walker->Man.Way == Leg::TO_RAMP && (carrier == nullptr || carrier->Fetch_ID() != walker->Carrier)) {
			walker->Man.Way = Leg::HOME;	// He has been told otherwise.
			walker->Man.Age = 0.0f;
		}
		carrier = Vehicle3D::Find_Carrier(walker->Carrier);
		if (carrier != nullptr) Vehicle3D::Ramp(*carrier, walker->Ramp);
	}
	Place const own = In_Hull(walker->Ramp, Drawn_Place(soldier));
	bool const gone = !Can_Walk(soldier) || RenderInterp::Seen_Seconds() - walker->Seen > FORGOTTEN || std::hypot(own.X, own.Y) > 4.0f * LAST_STEP;
	if (!gone) Go_On(*walker, carrier, own);
	if (gone || walker->Man.Way == Leg::THERE) {
		_Walkers.erase(_Walkers.begin() + (walker - _Walkers.data()));
		return false;
	}
	Take_Step(*walker, own);
	step = walker->Step;
	return true;
}


void CarrierWalk::Draw_Aboard(UnitClass const & carrier, Point2D const & point, Rect const & clip, int brightness)
{
	if (_Walkers.empty() || GpuSprite_Ghost_Open() || GpuSprite_Hidden_Outline_Open()) return;
	int const id = carrier.Fetch_ID();
	bool done = false;
	for (Walker & walker : _Walkers) {
		if (!walker.Man.Aboard || walker.Carrier != id) continue;
		FootClass const * man = carrier.Cargo.Attached_Object();
		while (man != nullptr && man->Fetch_ID() != walker.Soldier) man = static_cast<FootClass const *>(man->Next);
		bool const seen = man != nullptr && man->RTTI == RTTI_INFANTRY && RenderInterp::Seen_Seconds() - walker.Seen <= FORGOTTEN
			&& Vehicle3D::Ramp(carrier, walker.Ramp);
		if (seen) {
			double const before = walker.Seen;
			Go_On(walker, &carrier, walker.Man.At);
			if (walker.Man.Way == Leg::TO_RAMP && Vehicle3D::Drives(carrier)) walker.Fades -= 6.0f * float(walker.Seen - before);
		}
		if (!seen || walker.Man.Way == Leg::ABOARD || walker.Fades <= 0.0f) {
			walker.Carrier = -1;
			done = true;
			continue;
		}
		Take_Step(walker, Place{});
		walker.Step.ZAdjust = carrier.Get_Z_Adjust();
		Point2D const at = point + Point2D(int(std::lround(walker.Step.Shift.X)), int(std::lround(walker.Step.Shift.Y)));
		Infantry3D::Draw(*static_cast<InfantryClass const *>(man), at, clip, brightness, 0, 0);
	}
	if (done) std::erase_if(_Walkers, [](Walker const & walker) { return walker.Carrier < 0; });
}


void CarrierWalk::Clear(void)
{
	_Walkers.clear();
}
