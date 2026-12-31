/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "hullground.h"

#include "_map.h"
#include "_tactica.h"
#include "cell.h"
#include "digpose.h"
#include "drive.h"
#include "foot.h"
#include "globals.h"
#include "gpumesh.h"
#include "gputerrain.h"
#include "hullrest.h"
#include "leapfx.h"
#include "leapfxmath.h"
#include "lowbridge.h"
#include "lowbridge3d.h"
#include "meshvehicle.h"
#include "mouse.h"
#include "renderinterp.h"
#include "shadowground.h"
#include "tactical.h"
#include "techno.h"
#include "tunnel.h"
#include "unit.h"
#include "voxel.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>


namespace {

double const LEPTON_TO_MESH = 33.9411255 / 256.0;	// A cell's side is 48 / sqrt(2) mesh units.
double const LEGS_APART = 80.0;						// Leptons from the middle of a machine on legs to where its slope is taken.
float const WHEEL_UP = 0.4f;						// A wheel's springs give so much of its radius,
float const WHEEL_DOWN = 0.5f;						// and it hangs so much below its place.
double const GRIP_HEIGHT = 100.0;					// Leptons over the ground: from here a Carryall takes its load and sets it down (CarryallRules::Landing_Altitude).
double const RAIL_FOOT = 8.0;						// Leptons between the ground and the deck of an elevated rail where its ramp begins.


// Where a machine is drawn and the ground round it, in its own axes, for HullRest.
class Round
{
public:
	Round(FootClass const & object, double yaw, bool carried = false)
		: IsTrain(object.TClass != NULL && object.TClass->IsTrain), Cos(std::cos(yaw)), Sin(std::sin(yaw))
	{
		At = object.Center_Coord();
		RenderInterp::Lerp(&object, At);
		Base = carried ? HullGround::Height(At) : double(At.Z) + HullGround::Lift(object, At);
		IsOnRail = IsTrain && Map.In_Radar(At.As_Cell()) && Map[At].Is_Overlay_Elevated_Rail();
	}

	double operator()(double ahead, double left, double expected) const
	{
		Coord const place(At.X + int(std::lround(ahead * Cos - left * Sin)), At.Y - int(std::lround(ahead * Sin + left * Cos)), At.Z);
		Cell const cell = place.As_Cell();
		if (!Map.In_Radar(cell)) {
			return(expected);
		}
		CellClass const & there = Map[cell];
		double const ground = HullGround::Height(place) - Base;
		if (there.IsUnderBridge) {
			double const deck = double(Map.Get_Height_GL(place) + there.Bridge_Height_Leptons(place)) - Base;
			if ((IsTrain && there.Is_Overlay_Elevated_Rail()) || std::fabs(deck - expected) < std::fabs(ground - expected)) {
				return(deck);
			}
		}
		// The rail carries a train, not what is beside it; at its end it comes down to the ground.
		return((IsOnRail && std::fabs(ground - expected) > RAIL_FOOT) ? expected : ground);
	}

	Coord At;

private:
	bool IsTrain;
	bool IsOnRail = false;
	double Base = 0.0;
	double Cos;
	double Sin;
};


bool Is_Flat_Round(Coord const & at, int reach)
{
	CellClass const & here = Map[at];
	for (int y = (at.Y - reach) >> 8; y <= (at.Y + reach) >> 8; ++y) {
		for (int x = (at.X - reach) >> 8; x <= (at.X + reach) >> 8; ++x) {
			if (!Map.In_Radar(Cell(x, y))) {
				continue;
			}
			CellClass const & cell = Map[Cell(x, y)];
			if (cell.Ramp != 0 || cell.Height != here.Height || cell.IsUnderBridge || GpuTerrain_Soft_Cell_Meshed(x, y)
				|| Overlay_Is_Any_Low_Bridge(cell.Overlay) || Low_Bridge_End_Index(cell.Overlay) > 0) {
				return(false);
			}
		}
	}
	return(true);
}


Matrix3D Tipped(HullRest::Rest const & rest, double yaw)
{
	Matrix3D tip(true);
	tip.Rotate_Z(float(yaw));
	tip.Rotate_Y(float(-rest.Nose()));
	tip.Rotate_X(float(rest.Lean()));
	tip.Rotate_Z(float(-yaw));
	return(tip);
}


HullRest::Contacts Contacts_Of(GpuMeshPose::VehicleParts const & parts, char const * model)
{
	// Where its wheels are not to be told from its hull, at one end or at all, the hull says where they are.
	float low[3] = {};
	float high[3] = {};
	GpuMesh_Bounds(model, low, high);
	HullRest::Contacts at;
	at.Front = 0.75 * high[0];
	at.Rear = 0.75 * low[0];
	at.Left = 0.8 * high[1];
	at.Right = 0.8 * low[1];
	float clear = 1.0f;
	if (parts.HasContact) {
		if (parts.ContactFrontX > 0.2f * high[0]) {
			at.Front = parts.ContactFrontX;
		}
		if (parts.ContactRearX < 0.2f * low[0]) {
			at.Rear = parts.ContactRearX;
		}
		at.Left = std::max(parts.ContactLeftY, parts.ContactRightY);
		at.Right = std::min(parts.ContactLeftY, parts.ContactRightY);
		if (parts.BeltPitch > 0.0f && !parts.HasConveyor) {
			clear = 0.0f;
		} else {
			float smallest = 6.0f;
			for (int n = 0; n < GpuMeshPose::RIG_NODES_MAX; ++n) {
				if (parts.Role[n] == GpuMeshPose::ROLE_WHEEL && parts.Radius[n] > 0.0f) {
					smallest = std::min(smallest, parts.Radius[n]);
				}
			}
			clear = 0.7f * smallest;
		}
	}
	at.Front = std::max(at.Front, 5.0) / LEPTON_TO_MESH;
	at.Rear = std::min(at.Rear, -5.0) / LEPTON_TO_MESH;
	at.Left /= LEPTON_TO_MESH;
	at.Right /= LEPTON_TO_MESH;
	at.Clear = clear / LEPTON_TO_MESH;
	return(at);
}


// Sets each wheel on the ground, share of the way from its place on the hull.
void Place_Wheels(GpuMeshPose::VehicleParts const & parts, HullRest::Contacts const & at, HullRest::Rest const & rest, Round const & ground, double share, HullGround::Stand & stand)
{
	for (int n = 0; n < GpuMeshPose::RIG_NODES_MAX; ++n) {
		if (parts.Role[n] != GpuMeshPose::ROLE_WHEEL) {
			continue;
		}
		double const x = double(parts.Ahead[n]) / LEPTON_TO_MESH;
		double const y = double(parts.Side[n]) / LEPTON_TO_MESH;
		double const rise = parts.Whole[n]
			? 0.5 * (HullRest::Wheel_Rise(rest, x, at.Left, ground) + HullRest::Wheel_Rise(rest, x, at.Right, ground))
			: HullRest::Wheel_Rise(rest, x, y, ground);
		stand.WheelRise[n] = std::clamp(float(rise * LEPTON_TO_MESH), -WHEEL_DOWN * parts.Radius[n], WHEEL_UP * parts.Radius[n]) * float(share);
	}
}

}


double HullGround::Height(Coord const & at)
{
	if (GpuTerrain_Soft_Cell_Meshed(at.X >> 8, at.Y >> 8)) {
		return(double(GpuTerrain_Soft_Levels(at.X, at.Y)) * LEVEL_LEPTON_H);
	}
	double height = Map.Get_Height_GL(at);
	if (Map.In_Radar(at.As_Cell())) {
		height += LowBridge3D::Lift_Leptons(Map[at], at.X & 0xFF, at.Y & 0xFF);
	}
	return(height);
}


double HullGround::Lift(TechnoClass const & object, Coord const & at)
{
	if (object.IsOnBridge || object.Get_Height_AGL() != 0 || !Map.In_Radar(at.As_Cell())) {
		return(0.0);
	}
	double lift = double(Tactical::Z_Lepton_To_Pixel(LowBridge3D::Lift_Leptons(Map[at], at.X & 0xFF, at.Y & 0xFF)))
		* LEVEL_LEPTON_H / LEVEL_PIXEL_H_1;
	if (object.In_Which_Layer() == LAYER_GROUND) {
		lift += double(GpuTerrain_Soft_Delta_Levels(at.X, at.Y)) * LEVEL_LEPTON_H;
	}
	return(lift);
}


bool HullGround::Is_Level(Coord const & at, int reach)
{
	return(Is_Flat_Round(at, reach));
}


void HullGround::Find(UnitClass const & unit, char const * model, Stand & stand)
{
	ILocomotion * const locomotor = unit.Locomotion.GetInterfacePtr();
	TunnelLocomotionClass const * const tunnel = dynamic_cast<TunnelLocomotionClass const *>(locomotor);
	if (dynamic_cast<DriveLocomotionClass const *>(locomotor) == NULL && tunnel == NULL) {
		return;
	}
	bool const carried = unit.IsInTransport && unit.IsInLimbo;
	int const height = unit.Get_Height_AGL();
	if (unit.IsFalling || unit.IsSinking || unit.CurrentTube >= 0 || (!carried && (unit.IsInLimbo || std::abs(height) > LEVEL_LEPTON_H / 4))) {
		return;
	}
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(model);
	if (parts == nullptr) {
		return;
	}
	stand.Applies = true;

	// Lifted off a slope by a Carryall it swings level bit by bit, within the height of a level.
	double const held = carried ? std::clamp(1.0 - (double(height) - GRIP_HEIGHT) / double(LEVEL_LEPTON_H), 0.0, 1.0) : 1.0;
	int landing = 0;
	if (held <= 0.0 || LeapFX::Falls_To(unit, landing)) {
		return;		// The rules can have it down from a leap while it is drawn on the last of its way.
	}
	int key = -1;
	double const yaw = VoxelFacing::Apply(&unit, false, unit.PrimaryFacing.Current(), &key);
	Round const ground(unit, yaw, carried);
	HullRest::Contacts const at = Contacts_Of(*parts, model);
	if (Is_Flat_Round(ground.At, int(std::hypot(std::max(at.Front, -at.Rear), std::max(at.Left, -at.Right))) + 1)) {
		return;
	}
	HullRest::Rest rest = HullRest::Of_Ground(at, ground);
	rest.Ease(held);
	if (rest.Is_Level()) {
		return;
	}
	stand.Level = false;
	stand.Ground = Tipped(rest, yaw);
	stand.Rise = float((rest.Ground.Middle + rest.Lift) * LEPTON_TO_MESH);
	stand.GroundRise = float(rest.Ground.Middle * LEPTON_TO_MESH);
	if (at.Clear > 0.0 && !carried) {
		Place_Wheels(*parts, at, rest, ground, 1.0, stand);
	}
}


void HullGround::Dig_In(UnitClass const & unit, char const * model, float tilt, Stand & stand)
{
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(model);
	float low[3] = {};
	float high[3] = {};
	if (parts == nullptr || !GpuMesh_Bounds(model, low, high)) {
		return;
	}
	stand.Applies = true;
	stand.Level = false;
	int key = -1;
	double const yaw = VoxelFacing::Apply(&unit, false, unit.PrimaryFacing.Current(), &key);
	Round const ground(unit, yaw, true);
	HullRest::Contacts const at = Contacts_Of(*parts, model);
	HullRest::Rest rest;
	if (!Is_Flat_Round(ground.At, int(std::hypot(std::max(at.Front, -at.Rear), std::max(at.Left, -at.Right))) + 1)) {
		// On end it stands plumb, whatever it stood on before.
		double const level = 1.0 - std::fabs(double(tilt));
		rest = HullRest::Of_Ground(at, ground);
		if (at.Clear > 0.0) {
			Place_Wheels(*parts, at, rest, ground, level, stand);
		}
		rest.Ease(level);
	}
	stand.Ground = Tipped(rest, yaw);

	// Its draw point sinks with the simulation's place, the surface it was on does not.
	double const deck = unit.IsOnBridge ? double(Map[ground.At].Bridge_Height_Leptons(ground.At)) : 0.0;
	double const surface = double(Map.Get_Height_GL(ground.At)) + deck;
	double const above = Height(ground.At) + deck - (double(ground.At.Z) + Lift(unit, ground.At)) + rest.Ground.Middle;
	double const reach = double((tilt < 0.0f) ? high[0] : -low[0]) / LEPTON_TO_MESH;
	double const depth = DigPose::Depth(std::max(surface - double(ground.At.Z), 0.0), surface + CELL_LEPTON, reach);
	stand.GroundRise = float(above * LEPTON_TO_MESH);
	stand.Rise = float((above + rest.Lift - depth) * LEPTON_TO_MESH);
}


float HullGround::Nose_Rise(UnitClass const & unit, char const * model, float pitch)
{
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(model);
	if (pitch >= 0.0f || parts == nullptr || !LeapFX::Tilts(unit)) {
		return(0.0f);
	}
	Coord drawn = unit.Center_Coord();
	RenderInterp::Lerp(&unit, drawn);
	int ground = Map.Get_Height_GL(drawn);
	LeapFX::Falls_To(unit, ground);
	double const front = Contacts_Of(*parts, model).Front;
	return(LeapFXMath::Nose_Rise(pitch, float(drawn.Z - ground), float(front)) * float(LEPTON_TO_MESH));
}


bool HullGround::Under_Legs(FootClass const & object, Matrix3D & slope)
{
	if (object.IsInLimbo || object.CurrentTube >= 0 || std::abs(object.Get_Height_AGL()) > LEVEL_LEPTON_H / 4) {
		return(false);
	}
	Round const ground(object, 0.0);
	HullRest::Contacts at;
	at.Front = LEGS_APART;
	at.Rear = -LEGS_APART;
	at.Left = LEGS_APART;
	at.Right = -LEGS_APART;
	slope = Is_Flat_Round(ground.At, int(LEGS_APART)) ? Matrix3D(true) : Tipped(HullRest::Of_Ground(at, ground), 0.0);
	return(true);
}


void HullGround::Lay_Shadow(TechnoClass const & object, GpuMeshInstance & inst)
{
	Coord at = object.Center_Coord();
	RenderInterp::Lerp(&object, at);
	if (!inst.CastShadow || object.IsInLimbo || object.IsOnBridge || !Map.In_Radar(at.As_Cell())) {
		return;
	}
	OverlayType const overlay = Map[at].Overlay;
	float low[3] = {};
	float high[3] = {};
	if (Overlay_Is_Any_Low_Bridge(overlay) || Low_Bridge_End_Index(overlay) > 0 || !GpuMesh_Bounds(inst.Name, low, high)) {
		return;
	}
	auto const look = [](int x, int y, ShadowGround::Cell & cell) {
		if (!Map.In_Radar(Cell(x, y))) {
			return(false);
		}
		CellClass const & there = Map[Cell(x, y)];
		cell.Level = there.Height;
		cell.Ramp = there.Ramp;
		cell.Smooth = GpuTerrain_Soft_Cell_Meshed(x, y);
		return(true);
	};

	// A gun or a leg that is raised reaches no higher than it is long.
	float const wide = std::hypot(std::max(high[0], -low[0]), std::max(high[1], -low[1]));
	// One that is still on its way down has its shadow under it, as if it stood there.
	float const level = float(Height(at) / LEVEL_LEPTON_H);
	ShadowGround::Light light;
	GpuMesh_Shadow_Fall(light.Right, light.Up);
	static std::vector<ShadowGround::Face> faces;
	faces.clear();
	ShadowGround::Collect(double(at.X) / CELL_LEPTON, double(at.Y) / CELL_LEPTON, level, wide, std::max(high[2], wide),
		TacticalMap->TacPixelX, TacticalMap->TacPixelY, look, GpuTerrain_Soft_Cell_Levels, faces, light);
	if (faces.empty()) {
		return;
	}
	inst.Faces = faces.data();
	inst.FaceCount = int(faces.size());
	if (inst.GroundShadow) {
		inst.GroundShadow = false;
		inst.ShadowDrop = inst.ShadowY - inst.DrawY;
	}
	inst.ShadowZAdjust = ShadowGround::Depth(level);
}


void HullGround::Cut_At_Water(TechnoClass const & object, GpuMeshInstance & inst)
{
	Coord drawn = object.Center_Coord();
	RenderInterp::Lerp(&object, drawn);
	float const level[3] = { 0.0f, 0.0f, 1.0f };
	float const under = std::max(float(double(Map.Get_Height_GL(drawn) - drawn.Z) * LEPTON_TO_MESH), 0.0f);
	GpuMeshPose::Floor_Plane(level, -under, 0.5f, inst.Floor);
	// The depth it has is that of its place in the last tick.
	inst.ZAdjust += Tactical::Z_Lepton_To_Pixel(object.Get_Height()) - Tactical::Z_Lepton_To_Pixel(drawn.Z);
	// A model is nearer than the ground it is seen against by a third of its height over the draw point (fs_gpumesh.sc), so also what is under water.
	inst.ZAdjust += int(std::lround(under * (1.0f / GpuMeshPose::SIN_60 - GpuMeshPose::SIN_60)));
}
