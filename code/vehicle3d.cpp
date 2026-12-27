/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "vehicle3d.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "aircraft.h"
#include "airclear.h"
#include "airctype.h"
#include "anim.h"
#include "bgfxbackend.h"
#include "building.h"
#include "foundryart.h"
#include "builtype.h"
#include "bullet.h"
#include "cell.h"
#include "cloak.h"
#include "droppod.h"
#include "globals.h"
#include "goptions.h"
#include "gpulight.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "horde.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "ion.h"
#include "lightcon.h"
#include "map.h"
#include "meshdeploy.h"
#include "options.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "shapeset.h"
#include "spawner.h"
#include "spritefx.h"
#include "tactical.h"
#include "tc_engine_glue.h"
#include "tunnel.h"
#include "unit.h"
#include "unittype.h"
#include "voxel.h"
#include "voxelalt.h"
#include "wave.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

double const LEPTON_TO_MESH = 33.9411255 / 256.0;	// A cell's side is 48 / sqrt(2) mesh units.
double const PAUSE_MS = 250.0;			// No tick for this long: the game is paused, and the picture holds.
double const SLOPE_EASE_MS = 160.0;		// A body on legs follows a change of slope over about this long,
double const AIM_EASE_MS = 150.0;		// and the Reaper's launchers their target.
double const AIM_LOW = -15.0 * M_PI / 180.0;	// They clear the body between these.
double const AIM_HIGH = 30.0 * M_PI / 180.0;
double const SETTLE_MS = 200.0;			// The last of its step and turn leaves a machine that deploys in this time.
double const GROUND_REACH = 9.0;		// Mesh units: ground farther below or above the machine than this is a cliff's, not a foot's.
double const FAN_CRASH = 6.0;			// A fan of an aircraft that falls out of the sky, radians a second.
float const HOVER_LIFT = 40.0f;			// Pixels a hovering machine's bob and its water place move it at the most,
float const AIR_LIFT = HOVER_LIFT + AirClear::LIFT_MAX_PX;		// and an aircraft that is drawn clear of a tall building.
int const SHOWN_LATELY = 8;				// Ticks: seen as a model within these, a machine fires from its muzzles and breaks in the pose it had.
int const SHOT_MEMORY = 10 * TICKS_PER_SECOND;	// Longer than any beam's particles or shot's flight.
double const SHOT_SETTLE = 3.0 * CELL_LEPTON;	// A bullet has joined its true path this far from the muzzle, or before,
double const SHOT_SETTLE_SHARE = 0.8;	// with this much of the way to its target behind it.
double const BEAM_NEAR = 1.0 * CELL_LEPTON;		// A rail particle is a beam's this close to it.

// What a deployed machine has besides.
struct DeployedState
{
	GpuMeshPose::DeployStep Before;	// How the game had it at the last two ticks a picture was drawn of,
	GpuMeshPose::DeployStep Now;
	int Between = 1;				// and the ticks from the one to the other.
	double SinceShot[GpuMeshPose::DEPLOY_BARRELS] = { 1.0e6, 1.0e6, 1.0e6 };	// Milliseconds, each barrel's (Muzzle).
	double Stood = 1.0e6;			// Milliseconds since it took over from the machine that drove here,
	float Turned = 0.0f;			// how that stood turned against the heading it deploys with,
	float TurnedPitch = 0.0f;		// initial barrel pitch offset (TTNK deploys from 11.25 deg),
	float DishTurn = 0.0f;			// Sensor Array dish heading while deployed,
	float GlowTime = 0.0f;			// Seconds paused with the game (Limpet lens, StealthGen pulse),
	float StartHeight = 0.0f;		// Mesh units above ground when a hovering machine begins deploying,
	GpuMeshPose::TitanPoseInput Walk;	// and how it was posed; a walker's own state keeps that here too (Note_Walker).
};

struct MachineState
{
	TechnoClass const * Owner = nullptr;
	Coord Last;						// Where it was drawn.
	float LastYaw = 0.0f;
	float LastPitch = 0.0f;
	unsigned Clock = 0;
	int LastFrame = 0;
	int LastRearm = 0;
	double SinceTick = 0.0;			// Milliseconds since the simulation last advanced,
	double SinceShot = 1.0e6;		// since a gun fired,
	double SinceRail[2] = { 1.0e6, 1.0e6 };		// and since the left and the right railgun did (Note_Railgun), or the Reaper's launchers (Muzzle).
	bool WasRecoiling = false;
	bool WasIdleWalk = false;
	float IdlePhase = 0.0f;
	GpuMeshPose::DriveMotion Drive;
	GpuMeshPose::MammothWalk Walk;
	GpuMeshPose::ReaperWalk Prowl;
	double Ground[3] = { 0.0, 0.0, 1.0 };	// The ground's upward normal as a body on legs has taken it.
	double Aim = 0.0;				// How far the Reaper's launchers are raised, radians.
	float FootGround[4] = {};		// The ground under its feet when they last stood on it, against the machine's height then.
	int StoodZ = 0;

	// Special articulated states (render-only).
	GpuMeshPose::HarvestMotion Harvest;
	float SpecialTime = 0.0f;
	float DropLand = 1.0f;
	float DropDoor = 0.0f;
	float MntkMouth = 1.0f;
	float MntkRamp = 0.0f;
	float DefPhase = 0.0f;
	float DefMoving = 0.0f;
	float DefFireTick = -10.0f;
	GpuMeshPose::RepairArm::State Repair;
	Coord RepairTip;
	float RepairBurn = 0.0f;
	GpuMeshPose::HunterSeeker::Sway HsSway;
	float HsYaw = 0.0f;
	float HsTime = 0.0f;
	float HsSeed = 0.0f;
	bool HsInit = false;
	float EasedPitch = 0.0f;
	bool PitchInit = false;

	// The model as it was last drawn: its muzzles and, should it die, its wreck.
	char Model[16] = {};
	int ShownFrame = 0;
	GpuMeshShown Shown;
	GpuMeshPose::Mat34 Hull = GpuMeshPose::Mat34::Identity();
	Point2D DrawPoint = Point2D(0, 0);
	int ZAdjust = 0;
	GpuMeshPose::Stacked Stack;
	float Lift = 0.0f;				// Pixels it was drawn above its place in the world, a hovering machine's bob.
	unsigned Shots[2] = {};			// Fired from its launchers and from its railguns: which tube is next.
	DeployedState Deployed;
};

std::unordered_map<int, MachineState> _Machines;

// Shots under way that are drawn from a model's muzzle. Render-only as the machines.
struct BeamShift
{
	int Fired = 0;
	Coord Start, End, Shift;
};

struct ShotShift
{
	void const * Owner = nullptr;	// Only compared: the number may have gone to another object.
	int Fired = 0;
	Coord Start, Shift;
	double End = 0.0;				// Leptons from the start at which nothing of the shift is left.
	double Left = 1.0;
};

std::vector<BeamShift> _BeamShifts;
std::unordered_map<int, ShotShift> _ShotShifts;
std::unordered_map<int, ShotShift> _FlashShifts;
std::unordered_map<int, ShotShift> _WaveShifts;

// Where models are drawn in this picture and in the last one, and how much nearer than their place their near side is.
struct CoverPlace
{
	Coord At;
	char Name[16] = {};
	GpuMeshShown Shown;
	unsigned Which = 0;
	int Front = -1;					// Not measured yet: most pictures have no explosion near a model.
};

struct CoverList
{
	unsigned Picture = 0;
	std::vector<CoverPlace> Places;
};

CoverList _Covers[2];

void Note_Cover(Coord const & at, char const * name, GpuMeshPose::Mat34 const * nodes, int count, unsigned which)
{
	unsigned const picture = GpuMesh_Picture();
	if (_Covers[0].Picture != picture) {
		std::swap(_Covers[0], _Covers[1]);
		_Covers[0].Picture = picture;
		_Covers[0].Places.clear();
	}
	_Covers[0].Places.emplace_back();
	CoverPlace & place = _Covers[0].Places.back();
	place.At = at;
	std::strncpy(place.Name, name, sizeof(place.Name) - 1);
	place.Name[sizeof(place.Name) - 1] = '\0';
	place.Shown.NodeCount = count;
	std::copy(nodes, nodes + count, place.Shown.Nodes);
	place.Which = which;
}

bool Is_Past(int fired)
{
	return(Frame < fired || Frame - fired > SHOT_MEMORY);
}

ShotShift & Remember(std::unordered_map<int, ShotShift> & shifts, int id, void const * owner)
{
	for (auto it = shifts.begin(); it != shifts.end(); ) {
		it = Is_Past(it->second.Fired) ? shifts.erase(it) : std::next(it);
	}
	ShotShift & shift = shifts[id];
	shift = ShotShift();
	shift.Owner = owner;
	shift.Fired = Frame;
	return(shift);
}

ShotShift * Recall(std::unordered_map<int, ShotShift> & shifts, int id, void const * owner)
{
	auto const found = shifts.empty() ? shifts.end() : shifts.find(id);
	return((found != shifts.end() && found->second.Owner == owner && !Is_Past(found->second.Fired)) ? &found->second : nullptr);
}

Coord Share(Coord const & shift, double share)
{
	return(Coord(int(std::lround(shift.X * share)), int(std::lround(shift.Y * share)), int(std::lround(shift.Z * share))));
}

double Length(Coord const & way)
{
	return(std::sqrt(double(way.X) * way.X + double(way.Y) * way.Y + double(way.Z) * way.Z));
}

GpuMeshPose::Mat34 To_Mat34(Matrix3D const & m)
{
	GpuMeshPose::Mat34 out;
	for (int r = 0; r < 3; ++r) {
		out.M[r * 4 + 0] = m[r].X;
		out.M[r * 4 + 1] = m[r].Y;
		out.M[r * 4 + 2] = m[r].Z;
		out.M[r * 4 + 3] = m[r].W;
	}
	return(out);
}

bool Enabled(void)
{
	return(GpuSprite_Skip_Cpu && Options.HdArtwork && Options.Vehicle3D && Backend_Get_Visual_Mode() == VISUAL_MODE_MODERN_HD);
}

// The name of the second model a type may have.
char const * Second_Name(char const * model)
{
	static std::unordered_map<std::string, std::string> names;		// Its strings stay where they are.
	std::string & second = names[model];
	if (second.empty()) {
		second = std::string(model) + GpuMeshPose::LOOK_SECOND;
	}
	return(second.c_str());
}

// The turn the fans are to have: as fast as they go in flight, slowly on the ground, where a rotor stands, and not at all without power.
double Fan_Speed(FootClass const & object, GpuMeshPose::VehicleParts const * parts)
{
	if (object.StunDuration > 0) {
		return(0.0);
	}
	if (object.RTTI == RTTI_AIRCRAFT && object.Strength == 0) {
		return(FAN_CRASH);
	}
	bool const flies = object.RTTI == RTTI_AIRCRAFT && object.Locomotion != NULL && object.Locomotion->Is_Moving() != 0;
	if (object.HeightAGL > 0 || flies) {
		return(double(GpuMeshPose::Fan_Flight((parts != nullptr) ? parts->Blades : GpuMeshPose::FAN_BLADES)));
	}
	return((parts != nullptr && parts->HasRotor) ? 0.0 : double(GpuMeshPose::FAN_IDLE));
}

// How far this Carryall is the one that comes down on this machine or has just let go of it, and how many pixels it is over it.
float Carrier_Weight(AircraftClass const & carrier, FootClass const & machine, float & over)
{
	over = float(Tactical::Z_Lepton_To_Pixel(carrier.PositionCoord.Z - machine.PositionCoord.Z));
	return(GpuMeshPose::Stack_Weight(std::hypot(double(carrier.PositionCoord.X - machine.PositionCoord.X), double(carrier.PositionCoord.Y - machine.PositionCoord.Y)), over));
}

// What the object was drawn as within these ticks; NULL for one that was not drawn as a model.
MachineState * Shown_Lately(TechnoClass const & object, int ticks)
{
	auto const found = _Machines.find(object.ID);
	if (found == _Machines.end() || found->second.Owner != &object || found->second.Shown.NodeCount == 0) {
		return(NULL);
	}
	int const since = Frame - found->second.ShownFrame;
	return((since >= 0 && since <= ticks) ? &found->second : NULL);
}

// Same as Shown_Lately, including walkers recorded by Note_Walker (whose Shown.NodeCount stays 0).
MachineState const * Model_Lately(TechnoClass const & object, int ticks)
{
	auto const found = _Machines.find(object.ID);
	if (found == _Machines.end() || found->second.Owner != &object || found->second.Model[0] == '\0') {
		return(NULL);
	}
	int const since = Frame - found->second.ShownFrame;
	return((since >= 0 && since <= ticks) ? &found->second : NULL);
}

// How far the Reaper raises its launchers at what it is to shoot at.
double Launcher_Rise(FootClass const & object)
{
	if (object.TarCom == NULL || object.StunDuration > 0) {
		return(0.0);
	}
	Coord const way = object.TarCom->Center_Coord() - object.Center_Coord();
	double const flat = std::max(std::hypot(double(way.X), double(way.Y)), double(CELL_LEPTON_W));
	return(std::clamp(std::atan2(double(way.Z), flat), AIM_LOW, AIM_HIGH));
}

// This place of the mesh, in the world when the machine stands there.
Coord World_Place(Coord const & at, float x, float y, float z)
{
	return(Coord(at.X + int(std::lround(x / LEPTON_TO_MESH)), at.Y - int(std::lround(y / LEPTON_TO_MESH)), at.Z + int(std::lround(z / LEPTON_TO_MESH))));
}

// A tube's mouth on the machine as it was last drawn, in the world when it stands at this place.
bool Muzzle_At(MachineState const & state, bool railgun, int side, unsigned shot, Coord const & at, Coord & muzzle, int slot = 0)
{
	GpuMeshPose::MuzzlePlace const * const place = GpuMeshPose::Find_Muzzle(state.Model, railgun, slot);
	int const node = (place != nullptr) ? GpuMesh_Node(state.Model, place->Node[side & 1]) : -1;
	if (node < 0 || node >= state.Shown.NodeCount) {
		return(false);
	}
	float local[3];
	GpuMeshPose::Muzzle_Point(*place, side, shot, local);
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	state.Shown.Nodes[node].Transform_Point(local[0], local[1], local[2], x, y, z);
	z += state.Lift / GpuMeshPose::SIN_60;
	muzzle = World_Place(at, x, y, z);
	return(true);
}

// The machine that was drawn here as this model until now, if this object has just been made of it; NULL without one.
MachineState const * Stood_Here(TechnoClass const & object, char const * model)
{
	for (auto const & entry : _Machines) {
		MachineState const & other = entry.second;
		int const since = Frame - other.ShownFrame;
		if (other.Owner == nullptr || other.Owner == &object || since < 0 || since > SHOWN_LATELY || std::strcmp(other.Model, model) != 0) {
			continue;
		}
		Coord const off = other.Last - object.PositionCoord;
		if (std::max(std::abs(off.X), std::abs(off.Y)) <= CELL_LEPTON_W / 4 && std::abs(off.Z) <= CELL_LEPTON_W) {
			return(&other);
		}
	}
	return(NULL);
}

// One picture on for this machine. Asked again in the same picture it answers the same.
MachineState & Advance(FootClass const & object, Vehicle3D::Placement const & at, GpuMeshPose::VehicleParts const * parts, float const (*pivots)[3])
{
	if (_Machines.size() > 4096) {
		_Machines.clear();
	}
	MachineState & state = _Machines[object.ID];
	unsigned const clock = Spawner_Render_Clock_Ms();
	if (state.Owner == &object && clock == state.Clock) {
		return(state);
	}

	Coord drawn = object.Center_Coord();
	RenderInterp::Lerp(&object, drawn);
	float yaw = std::atan2(at.Hull[1].X, at.Hull[0].X);
	int const rearm = object.Arm;
	double const dt = double(clock - state.Clock);		// Unsigned: right across the clock's wrap.
	if (state.Owner != &object || Frame < state.LastFrame || Frame - state.LastFrame > 2 * TICKS_PER_SECOND) {
		MachineState const * const before = (GpuMesh_Deploys(at.Model) != nullptr) ? Stood_Here(object, at.Model) : NULL;
		GpuMeshPose::DriveMotion const drive = (before != NULL) ? before->Drive : GpuMeshPose::DriveMotion();
		state = MachineState();
		state.Drive = drive;		// It has packed up: its belts lie as they lay.
		state.Owner = &object;
		state.Last = drawn;
		state.LastYaw = yaw;
		state.LastFrame = Frame;
		state.LastRearm = rearm;
		state.WasRecoiling = object.IsInRecoilState;
		state.Drive.FanSpeed = Fan_Speed(object, parts);
	}
	state.Clock = clock;
	state.SinceTick = (Frame != state.LastFrame) ? 0.0 : state.SinceTick + dt;
	state.LastFrame = Frame;
	double const ms = (state.SinceTick > PAUSE_MS) ? 0.0 : std::min(dt, 200.0);
	if (Vehicle3D::Is_Reaper(at.Model)) {
		yaw = float(GpuMeshPose::Reaper_Turn(double(state.LastYaw), double(yaw), ms));
	}

	/*
	 * The way since the last picture, in the mesh's axes (x east, y north). Set down elsewhere it was not driven, nor is it while
	 * it hangs under a carrier.
	 */
	double const dx = double(drawn.X - state.Last.X) * LEPTON_TO_MESH;
	double const dy = -double(drawn.Y - state.Last.Y) * LEPTON_TO_MESH;
	double const dz = double(drawn.Z - state.Last.Z) * LEPTON_TO_MESH;
	double const turned = std::remainder(double(yaw - state.LastYaw), 2.0 * M_PI);
	state.Last = drawn;
	state.LastYaw = yaw;
	state.LastPitch = at.BarrelPitch;
	state.SpecialTime += float(ms / 1000.0);
	if (at.Harvesting || state.Harvest.Reach > 0.0f) {
		state.Harvest.Advance(ms, at.Harvesting && !at.Carried, at.BlueTiberium);
	}
	if (std::strncmp(at.Model, "TDMLRS", 6) == 0) {
		if (!state.PitchInit) {
			state.EasedPitch = at.BarrelPitch;
			state.PitchInit = true;
		} else {
			float const max_step = 45.0f * float(M_PI / 180.0) * float(ms / 1000.0);
			state.EasedPitch += std::clamp(at.BarrelPitch - state.EasedPitch, -max_step, max_step);
		}
	}

	// Dropship engine tilt and pod doors.
	if (_stricmp(at.Model, "DSHP") == 0) {
		float const target_land = (object.HeightAGL <= 600 || object.CurrentMission == MISSION_UNLOAD || object.CurrentMission == MISSION_STOP) ? 1.0f : 0.0f;
		float const land_step = float(ms / 1000.0);
		state.DropLand += std::clamp(target_land - state.DropLand, -land_step, land_step);
		bool const door_open = object.HeightAGL < 120 && (object.CurrentMission == MISSION_UNLOAD || object.Door.Is_Door_Open() || object.Door.Is_Door_Opening());
		float const door_step = float(ms / 600.0);
		state.DropDoor += std::clamp((door_open ? 1.0f : 0.0f) - state.DropDoor, -door_step, door_step);
	}
	// Montauk mouth hood and rear ramp.
	if (_stricmp(at.Model, "MNTK") == 0) {
		TunnelLocomotionClass const * const tunnel = dynamic_cast<TunnelLocomotionClass const *>(object.Locomotion.GetInterfacePtr());
		float const target_mouth = (tunnel != NULL && tunnel->Is_Burrowing()) ? 0.0f : 1.0f;
		float const mouth_step = float(ms / 900.0);
		state.MntkMouth += std::clamp(target_mouth - state.MntkMouth, -mouth_step, mouth_step);
		float const target_ramp = (object.CurrentMission == MISSION_UNLOAD) ? 1.0f : 0.0f;
		float const ramp_step = float(ms / 1000.0);
		state.MntkRamp += std::clamp(target_ramp - state.MntkRamp, -ramp_step, ramp_step);
	}
	// Repair Vehicle articulated crane arm.
	if (parts != nullptr && GpuMesh_Node(at.Model, "boom") >= 0 && GpuMesh_Node(at.Model, "lamp") >= 0) {
		GpuMeshPose::RepairArm::State & rs = state.Repair;
		float const dt_s = float(ms / 1000.0);
		TechnoClass const * const patient = dynamic_cast<TechnoClass const *>(object.TarCom);
		bool const has_patient = patient != NULL && (patient->RTTI == RTTI_UNIT || patient->RTTI == RTTI_INFANTRY)
			&& (object.Locomotion == NULL || !object.Locomotion->Is_Moving())
			&& (state.SinceShot < 4000.0 || object.In_Range(object.TarCom, 0));
		if (has_patient) {
			Coord const pat = patient->Center_Coord();
			double const px = double(pat.X - drawn.X) * LEPTON_TO_MESH;
			double const py = -double(pat.Y - drawn.Y) * LEPTON_TO_MESH;
			double const dist = std::hypot(px, py);
			double const ang = std::atan2(py, px) - double(yaw);
			rs.Bearing = float(std::remainder(ang, 2.0 * M_PI) * (180.0 / M_PI));
			rs.Reach = std::max(float(dist) - 8.0f + 3.0f, GpuMeshPose::RepairArm::NEAR_REACH);
			double const dz_ground = double(Map.Get_Height_GL(pat) - Map.Get_Height_GL(drawn)) * LEPTON_TO_MESH;
			rs.Height = ((patient->RTTI == RTTI_INFANTRY) ? 5.0f : 10.0f) + float(dz_ground);
			if (rs.PatientId != patient->ID) {
				rs.PatientId = patient->ID;
				rs.Time = 0.0f;
			}
			rs.Active = true;
		} else {
			rs.Active = false;
			if (rs.Work <= 0.0f) {
				rs.PatientId = -1;
			}
		}
		float const rate = GpuMeshPose::RepairArm::Cycle_Seconds(rs.Bearing);
		rs.Work = std::clamp(rs.Work + (has_patient ? dt_s : -dt_s) / std::max(rate, 0.5f), 0.0f, 1.0f);
		float goal[GpuMeshPose::RepairArm::J_COUNT];
		GpuMeshPose::RepairArm::Compute_Joints(rs.Work, rs.Bearing, rs.Reach, rs.Height, rs.Time, goal);
		GpuMeshPose::RepairArm::Follow(rs.Joints, rs.Speed, goal, dt_s);
		if (has_patient && rs.Work >= 1.0f && (rs.Time > 0.0f || GpuMeshPose::RepairArm::Arrived(rs.Joints, goal))) {
			rs.Time += dt_s;
		}
	}

	/*
	 * A turret steps back for the one tick after a shot. Where several ticks pass between two pictures the flag can be missed: the
	 * rearm timer starting over tells.
	 */
	bool const fired = (object.IsInRecoilState && !state.WasRecoiling) || (!object.IsInRecoilState && !state.WasRecoiling && rearm > state.LastRearm);
	state.SinceShot = fired ? 0.0 : state.SinceShot + ms;
	state.SinceRail[0] += ms;
	state.SinceRail[1] += ms;
	state.WasRecoiling = object.IsInRecoilState;
	state.LastRearm = rearm;

	if (parts != nullptr) {
		double const flat = std::hypot(dx, dy);
		double forward = 0.0;
		if (!at.Carried && flat <= double(CELL_LEPTON_W) * LEPTON_TO_MESH) {
			double const heading = double(yaw) - 0.5 * turned;
			forward = dx * std::cos(heading) + dy * std::sin(heading);
			if (std::fabs(dz) < flat) {
				forward *= std::sqrt(1.0 + (dz * dz) / (flat * flat));		// Up or down a ramp the way is longer.
			}
		}
		state.Drive.Advance(forward, at.Carried ? 0.0 : turned, ms, parts->Wheelbase, Fan_Speed(object, parts), parts->Blades);
	} else if (pivots != nullptr) {
		double on_spot = 0.0;
		if (at.IdleWalk) {
			if (state.WasIdleWalk) {
				on_spot = std::fabs(std::remainder(double(at.IdlePhase - state.IdlePhase), 1.0));
			}
			state.IdlePhase = at.IdlePhase;
		}
		state.WasIdleWalk = at.IdleWalk;
		double const x = double(drawn.X) * LEPTON_TO_MESH;
		double const y = -double(drawn.Y) * LEPTON_TO_MESH;
		if (Vehicle3D::Is_Reaper(at.Model)) {
			GpuMeshPose::ReaperHold hold = (object.StunDuration > 0) ? GpuMeshPose::REAPER_LIMP : GpuMeshPose::REAPER_STANDS;
			if (at.Carried || (at.Leaps && at.Air < 1.0f)) {
				hold = GpuMeshPose::REAPER_HANGS;
			} else if (at.Air > 0.5f) {
				hold = GpuMeshPose::REAPER_LEAPS;		// A moment longer than it flies: it comes to rest on its feet.
			}
			state.Prowl.Advance(pivots, x, y, double(yaw), ms, on_spot, hold, state.Ground[2]);
			state.Aim += (Launcher_Rise(object) - state.Aim) * (1.0 - std::exp(-ms / AIM_EASE_MS));
		} else if (Vehicle3D::Is_Defender(at.Model)) {
			double const flat = std::hypot(dx, dy);
			if (!at.Carried && flat <= double(CELL_LEPTON_W) * LEPTON_TO_MESH) {
				state.DefPhase += float(flat / GpuMeshPose::CoreDefender::STRIDE);
				state.DefPhase -= std::floor(state.DefPhase);
			}
			bool const moving = !at.Carried && object.Locomotion != NULL && object.Locomotion->Is_Moving() != 0;
			float const ramp = float(ms / 225.0);
			state.DefMoving = std::clamp(state.DefMoving + (moving ? ramp : -ramp), 0.0f, 1.0f);
			UnitClass const * const unit = (object.RTTI == RTTI_UNIT) ? static_cast<UnitClass const *>(&object) : NULL;
			if (unit != NULL && unit->FiringSyncDelay >= 0) {
				state.DefFireTick = float(unit->FiringSyncDelay) - float(RenderInterp::Behind());
			} else if (state.DefFireTick > -9.5f) {
				state.DefFireTick = std::max(-9.5f, state.DefFireTick - float(ms * TICKS_PER_SECOND / 1000.0));
			}
		} else {
			state.Walk.Advance(pivots, x, y, double(yaw), ms, on_spot, at.Carried);
		}
		double const share = 1.0 - std::exp(-ms / SLOPE_EASE_MS);
		double const up[3] = { at.Shadow[0].Z, at.Shadow[1].Z, at.Shadow[2].Z };
		bool const aloft = at.Carried || at.Leaps;
		for (int k = 0; k < 3; ++k) {
			state.Ground[k] += ((aloft ? ((k == 2) ? 1.0 : 0.0) : up[k]) - state.Ground[k]) * share;
		}
	}
	return(state);
}

// A static plain anti-vehicle mine with its own model name (after YRPARITY.INI switches Image=LANDMINE).
bool Is_Landmine(BuildingClass const & building)
{
	return(building.Class != NULL && building.Class->IsLandmine && _stricmp(building.Class->Graphic_Name(), "LANDMINE") == 0);
}

// The type of the machine this building is, when that is one of those that can deploy as a model; NULL for any other building.
UnitTypeClass const * Machine_Type(BuildingClass const & building)
{
	UnitTypeClass const * const type = (building.Class != NULL) ? building.Class->UndeploysInto : NULL;
	return((type != NULL && GpuMeshPose::Find_Deploy(type->Graphic_Name()) != nullptr) ? type : NULL);
}

// The heading a machine takes before it deploys, and has when it packs up.
float Deployed_Heading(BuildingClass const & building)
{
	return(float(VoxelFacing::Exact_Radian(DirType(building.Class->Deploy_Facing()))));
}

// The depth the machine itself has here (FootClass::Get_Z_Adjust). The building's own changes as its gun turns.
int Deployed_Z_Adjust(BuildingClass const & building, UnitTypeClass const & type)
{
	int const column = type.ZFudgeColumn * building.Get_Z_Fudge_Column();
	int const tunnel = type.ZFudgeTunnel * building.Get_Z_Fudge_Tunnel();
	int const cliff = type.ZFudgeCliff * building.Get_Z_Fudge_Cliff();
	int const bridge = building.Is_Z_Fudge_Bridge() ? type.ZFudgeBridge : 0;
	return(building.TechnoClass::Get_Z_Adjust() + std::max(std::max(column, tunnel), std::max(cliff, bridge)));
}

// How the game has a deployed machine at this tick: the build-up unfolds it, packing up runs the same pictures the other way.
GpuMeshPose::DeployStep Deployed_Step(BuildingClass const & building, GpuMeshPose::DeployRow const & row)
{
	GpuMeshPose::DeployStep step;
	bool const begins = building.CurrentMission == MISSION_CONSTRUCTION || building.MissionQueue == MISSION_CONSTRUCTION;
	bool const packs = building.CurrentMission == MISSION_DECONSTRUCTION;
	if (building.BState == BSTATE_CONSTRUCTION && (begins || packs)) {
		// The pictures begin again when the last one is over and the mission is not, as while an Artillery's gun turns home.
		BuildingTypeClass::AnimControlType const & pictures = building.Class->Anims[BSTATE_CONSTRUCTION];
		// Until the mission has begun the flag only says that it may: a machine that deploys as the last object of a tick leaves its
		// building without a turn of its own until the next one.
		float const done = (building.MissionQueue == MISSION_CONSTRUCTION) ? 0.0f : building.IsReadyToCommence ? 1.0f
			: GpuMeshPose::Build_Up_Share(building.Fetch_Stage(), building.Fetch_Timer(), building.Fetch_Rate(), pictures.Start, pictures.Count);
		step.Share = packs ? 1.0f - done : done;
	} else if (building.BState == BSTATE_NONE && begins) {
		step.Share = 0.0f;
	}
	float const aim = GpuMeshPose::Aim_Share(row, step.Share);
	if (!begins) {
		step.Yaw = aim * float(std::remainder(VoxelFacing::Exact_Radian(building.PrimaryFacing.Current()) - double(Deployed_Heading(building)), 2.0 * M_PI));
	}
	step.Pitch = aim * float(std::remainder(VoxelFacing::Exact_Radian(building.BarrelPitch.Current()), 2.0 * M_PI));
	return(step);
}

// One picture on for a deployed machine. Asked again in the same picture it answers the same.
MachineState & Advance(BuildingClass const & building, UnitTypeClass const & type, char const * model, GpuMeshPose::DeployRow const & row)
{
	if (_Machines.size() > 4096) {
		_Machines.clear();
	}
	MachineState & state = _Machines[building.ID];
	DeployedState & deployed = state.Deployed;
	unsigned const clock = Spawner_Render_Clock_Ms();
	if (state.Owner == &building && clock == state.Clock) {
		return(state);
	}

	double dt = double(clock - state.Clock);		// Unsigned: right across the clock's wrap.
	if (state.Owner != &building || Frame < state.LastFrame || Frame - state.LastFrame > 2 * TICKS_PER_SECOND) {
		MachineState fresh;
		MachineState const * const before = Stood_Here(building, model);
		if (before != NULL) {
			fresh.Drive = before->Drive;
			fresh.ZAdjust = before->ZAdjust;
			fresh.Deployed.Walk = before->Deployed.Walk;
			fresh.Deployed.Turned = float(std::remainder(double(before->LastYaw - Deployed_Heading(building)), 2.0 * M_PI));
			fresh.Deployed.TurnedPitch = before->LastPitch;
			fresh.Deployed.StartHeight = (std::strcmp(row.Model, "LIMPED") == 0) ? std::clamp((before->Lift > 1.0f) ? (before->Lift / GpuMeshPose::SIN_60) : 16.0f, 0.0f, 24.0f) : 0.0f;
			fresh.Deployed.Stood = 0.0;
		} else {
			fresh.ZAdjust = Deployed_Z_Adjust(building, type);
		}
		state = fresh;
		state.Owner = &building;
		state.Last = building.PositionCoord;
		state.LastFrame = Frame;
		deployed.Now = Deployed_Step(building, row);
		deployed.Before = deployed.Now;
		dt = 0.0;
	}
	state.Clock = clock;
	state.SinceTick = (Frame != state.LastFrame) ? 0.0 : state.SinceTick + dt;
	if (Frame != state.LastFrame) {
		deployed.Between = Frame - state.LastFrame;
		deployed.Before = deployed.Now;
		deployed.Now = Deployed_Step(building, row);
		state.LastFrame = Frame;
	}
	double const ms = (state.SinceTick > PAUSE_MS) ? 0.0 : std::min(dt, 200.0);
	deployed.Stood += ms;
	deployed.GlowTime += float(ms / 1000.0);
	if (std::strcmp(row.Model, "LPST") == 0 || std::strcmp(row.Model, "NLPST") == 0) {
		if (deployed.Now.Share >= 1.0f) {
			deployed.DishTurn = float(std::remainder(double(deployed.DishTurn) + 2.0 * M_PI * ms / 1000.0 / double(GpuMeshPose::SA_TURN_SECONDS), 2.0 * M_PI));
		}
	}
	for (double & since : deployed.SinceShot) {
		since += ms;
	}
	return(state);
}

// The mouth of the barrel a deployed machine fires this shot of a burst from, in the world. That barrel runs back from now on.
bool Deployed_Muzzle(MachineState & state, GpuMeshPose::DeployRow const & row, int burst, Coord & muzzle)
{
	int const barrel = row.Burst[unsigned(burst) % unsigned(GpuMeshPose::DEPLOY_BARRELS)];
	int const node = (row.Barrels[barrel] != nullptr) ? GpuMesh_Node(state.Model, row.Barrels[barrel]) : -1;
	if (node < 0 || node >= state.Shown.NodeCount) {
		return(false);
	}
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	state.Shown.Nodes[node].Transform_Point(row.Muzzle[0], row.Muzzle[1], row.Muzzle[2], x, y, z);
	muzzle = World_Place(state.Last, x, y, z);
	state.Deployed.SinceShot[barrel] = 0.0;
	return(true);
}

// The hour's painted shadow, once a tick.
float Shadow_Dark(void)
{
	static int look_frame = -1;
	static float shadow_dark = 0.5f;
	if (look_frame != Frame) {
		look_frame = Frame;
		DaylightLookType look;
		IonStormClass::Render_Daylight_Look(look);
		shadow_dark = std::clamp(look.ShadowDark, 0.05f, 0.8f);
	}
	return(shadow_dark);
}

// The ground a wreck lies on: its height below this place, and its upward normal in the mesh's axes.
struct WreckGround
{
	int Z = 0;
	float Up[3] = { 0.0f, 0.0f, 1.0f };
};

WreckGround Ground_Under(Coord const & at, bool bridge, bool floats)
{
	int const PROBE = 40;			// Leptons to either side.
	int const STEP_MOST = 50;		// A greater difference between the two sides is a cliff's edge, not a slope.
	WreckGround ground;
	ground.Z = Map.Get_Height_GL(at);
	if (bridge && at.Z > ground.Z + BRIDGE_LEPTON_HEIGHT / 2) {
		ground.Z += BRIDGE_LEPTON_HEIGHT;
		return(ground);
	}
	if (floats) {
		return(ground);
	}
	int const east = Map.Get_Height_GL(at + Coord(PROBE, 0, 0)) - Map.Get_Height_GL(at - Coord(PROBE, 0, 0));
	int const south = Map.Get_Height_GL(at + Coord(0, PROBE, 0)) - Map.Get_Height_GL(at - Coord(0, PROBE, 0));
	if (std::abs(east) <= STEP_MOST && std::abs(south) <= STEP_MOST) {
		float const x = -float(east) / float(2 * PROBE);
		float const y = float(south) / float(2 * PROBE);
		float const length = std::sqrt(x * x + y * y + 1.0f);
		ground.Up[0] = x / length;
		ground.Up[1] = y / length;
		ground.Up[2] = 1.0f / length;
	}
	return(ground);
}

// How the machine was last drawn, its nodes against its hull's voxel.
GpuMeshShown Shown_On_Hull(MachineState const & state)
{
	GpuMeshShown shown = state.Shown;
	GpuMeshPose::Mat34 const back = GpuMeshPose::Rigid_Inverse(state.Hull);
	for (int n = 0; n < shown.NodeCount; ++n) {
		shown.Nodes[n] = GpuMeshPose::Multiply(back, shown.Nodes[n]);
	}
	return(shown);
}

/*
 * A loose part that its motion takes into the ground is set down on it. The voxels were painted over the ground wherever they went;
 * a model has a true height, and the ground hides what is under it.
 */
void Set_Down(char const * name, GpuMeshPose::Mat34 * nodes, unsigned which, WreckGround const & ground, float over_ground, float below)
{
	float low = 0.0f;
	float high = 0.0f;
	GpuMesh_Extent(name, nodes, which, ground.Up, low, high);
	float const raise = GpuMeshPose::Set_Down_Lift(-(over_ground + low + below), high - low);
	for (int n = 0; n < GpuMeshPose::RIG_NODES_MAX; ++n) {
		if ((which >> n) & 1u) {
			nodes[n].M[11] += raise;
		}
	}
}

// Adds the nodes of a wreck about this place. Parts are the groups that lie on the ground each by itself, ending with an empty one.
bool Add_Wreck(Vehicle3D::WreckModel const & wreck, GpuMeshPose::Mat34 * nodes, unsigned const * parts, unsigned left_out, Coord const & at, Vehicle3D::WreckLook const & look)
{
	WreckGround const ground = Ground_Under(at, wreck.OnBridge, look.Floats);
	float const over_ground = float(double(at.Z - ground.Z) * LEPTON_TO_MESH);
	for (int k = 0; !look.Floats && parts[k] != 0u; ++k) {
		Set_Down(wreck.Name, nodes, parts[k], ground, over_ground + float(look.Sunk * LEPTON_TO_MESH), wreck.Below);
	}

	GpuMeshInstance inst;
	std::memcpy(inst.Name, wreck.Name, std::min(sizeof(inst.Name) - 1, sizeof(wreck.Name)));
	inst.Parts = nodes;
	inst.PartsLeftOut = left_out;
	std::copy(wreck.Belts, wreck.Belts + 2, inst.PartBelts);
	float const dissolve = std::clamp(look.Dissolve, 0.0f, 1.0f);
	inst.Burnt = look.Burnt;
	inst.BurntSeed = look.Seed;
	inst.Gone = (dissolve < 0.14f) ? 0.0f : 1.0f - (1.0f - dissolve) / 0.86f;		// As the voxel's (collapsefx.cpp, Dissolve_Fade_Flags).

	// Nothing shows under the ground: the plane in pixels from the draw point and mesh height (gpumesh.h, Floor).
	float const * const up = ground.Up;
	GpuMeshPose::Floor_Plane(up, over_ground, 1.0f + wreck.Below, inst.Floor);

	Point2D place;
	TacticalMap->Coord_To_Pixel(at, place);
	inst.DrawX = float(place.X);
	inst.DrawY = float(place.Y);
	inst.ClipX0 = TacticalRect.X;
	inst.ClipY0 = TacticalRect.Y;
	inst.ClipX1 = TacticalRect.X + TacticalRect.Width;
	inst.ClipY1 = TacticalRect.Y + TacticalRect.Height;
	inst.ZAdjust = -Tactical::Z_Lepton_To_Pixel(at.Z) - 2;
	inst.SteppedDepthKey = float(0x8000 - place.Y + inst.ZAdjust);

	inst.CastShadow = !look.Floats;
	inst.GroundShadow = true;
	Coord under = at;
	under.Z = ground.Z;
	TacticalMap->Coord_To_Pixel(under, place);
	inst.ShadowX = float(place.X);
	inst.ShadowY = float(place.Y);
	inst.ShadowZAdjust = -Tactical::Z_Lepton_To_Pixel(under.Z);
	inst.ShadowLift = over_ground;
	inst.ShadowDark = Shadow_Dark() * (1.0f - inst.Gone);
	std::copy(up, up + 3, inst.Ground);

	float const level = std::clamp(float(look.Brightness) / 1000.0f, 0.0f, 2.0f);
	for (int c = 0; c < 3; ++c) {
		inst.Light[c] = level * wreck.Tint[c];
	}
	std::memcpy(inst.HouseRamp, wreck.HouseRamp, sizeof(inst.HouseRamp));
	if (!GpuMesh_Add_Instance(inst)) {
		return(false);
	}
	Note_Cover(at, wreck.Name, nodes, wreck.NodeCount, ((1u << wreck.NodeCount) - 1u) & ~left_out);
	return(true);
}

// Its model is still there, and the options still ask for it.
bool Breaks(Vehicle3D::WreckModel const & wreck)
{
	return(wreck.Name[0] != '\0' && Enabled() && GpuMesh_Has_Model(wreck.Name));
}

// A way in the mesh's world axes as the machine sees it.
void To_Hull(MachineState const & state, double x, double y, float & out_x, float & out_y)
{
	double const c = std::cos(state.LastYaw);
	double const s = std::sin(state.LastYaw);
	out_x = float(c * x + s * y);
	out_y = float(-s * x + c * y);
}

// The rest of what a wreck keeps: its model in this pose against the hull, its colours, and how deep it stood in the ground.
void Fill_Wreck(TechnoClass const & object, char const * name, GpuMeshShown const & shown, Matrix3D const & hull, Coord const & at, bool water, Vehicle3D::WreckModel & out)
{
	std::strncpy(out.Name, name, sizeof(out.Name) - 1);
	out.NodeCount = shown.NodeCount;
	std::copy(shown.Nodes, shown.Nodes + shown.NodeCount, out.Nodes);
	std::copy(shown.Belts, shown.Belts + 2, out.Belts);
	out.Turret = (GpuMesh_Rig(name) == GpuMeshPose::RIG_VEHICLE) ? GpuMesh_Nodes_Under(name, GpuMesh_Node(name, "turret")) : 0u;
	out.OnBridge = object.IsOnBridge;

	GpuMeshInstance lit;
	Vehicle3D::Set_Light(object, 1000, lit);
	std::copy(lit.Light, lit.Light + 3, out.Tint);
	std::memcpy(out.HouseRamp, lit.HouseRamp, sizeof(out.HouseRamp));

	GpuMeshPose::Mat34 stands[GpuMeshPose::RIG_NODES_MAX];
	for (int n = 0; n < out.NodeCount; ++n) {
		stands[n] = GpuMeshPose::Multiply(To_Mat34(hull), out.Nodes[n]);
	}
	WreckGround const ground = Ground_Under(at, out.OnBridge, water);
	float low = 0.0f;
	float high = 0.0f;
	GpuMesh_Extent(out.Name, stands, (1u << out.NodeCount) - 1u, ground.Up, low, high);
	out.Below = std::max(-float(double(at.Z - ground.Z) * LEPTON_TO_MESH) - low, 0.0f);
}

/*
 * The four feet of a machine on legs, in its hull's frame: the ground's height under each, and the feet on their places of the
 * map, to the fraction of a pixel, while the machine is drawn at whole pixels as every other is; an idle animation's slide and
 * lift move the body over them.
 */
void Set_Feet(FootClass const & object, Vehicle3D::Placement const & at, MachineState const & state,
	float const (&slope)[3], float (&foot_x)[4], float (&foot_y)[4], float (&foot_ground)[4])
{
	double const c = std::cos(state.LastYaw);
	double const s = std::sin(state.LastYaw);
	Coord const & drawn = state.Last;
	Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(drawn);
	double const right = 0.70710678 * double(drawn.X - drawn.Y) * LEPTON_TO_MESH - double(pixel.X) - 0.5 - double(at.Slide.X);
	double const down = 0.35355339 * double(drawn.X + drawn.Y) * LEPTON_TO_MESH - 0.8660254 * double(drawn.Z) * LEPTON_TO_MESH - double(pixel.Y) - 0.5 - double(at.Slide.Y);
	float shift_x = 0.0f;
	float shift_y = 0.0f;
	if (std::fabs(right) < 16.0 && std::fabs(down) < 16.0) {
		To_Hull(state, 0.70710678 * right + 1.41421356 * down, 0.70710678 * right - 1.41421356 * down, shift_x, shift_y);
	}
	for (int leg = 0; leg < 4; ++leg) {
		// The ground under this foot: right on a ramp's edge too, where the slope alone would let it float or sink.
		double const x = c * foot_x[leg] - s * foot_y[leg];
		double const y = s * foot_x[leg] + c * foot_y[leg];
		Coord const foot(drawn.X + int(std::lround(x / LEPTON_TO_MESH)), drawn.Y - int(std::lround(y / LEPTON_TO_MESH)), drawn.Z);
		foot_ground[leg] = -(slope[0] * foot_x[leg] + slope[1] * foot_y[leg]) / std::max(slope[2], 0.2f);
		if (!object.IsOnBridge && Map.Is_Valid(foot.As_Cell())) {
			double const over = double(Map.Get_Height_GL(foot) - drawn.Z) * LEPTON_TO_MESH;
			if (std::fabs(over) < GROUND_REACH) {
				foot_ground[leg] = float(over);
			}
		}
		foot_x[leg] += shift_x;
		foot_y[leg] += shift_y;
	}
}

/*
 * The Mammoth's pose. Its hull's matrix is the plain heading: the locomotor keeps the machine level on a slope, and the legs make
 * up for the ground.
 */
void Pose_Mammoth(FootClass const & object, Vehicle3D::Placement const & at, MachineState const & state, GpuMeshPose::MammothPoseInput & in)
{
	in.Hull = To_Mat34(at.Hull);
	state.Walk.Pose(in);
	in.Recoil[0] = GpuMeshPose::Recoil_Curve(state.SinceRail[0]);
	in.Recoil[1] = GpuMeshPose::Recoil_Curve(state.SinceRail[1]);
	in.Kick = GpuMeshPose::Kick_Curve(std::min(state.SinceRail[0], state.SinceRail[1]));
	in.Pitch = at.Pitch;
	in.Roll = at.Roll;
	To_Hull(state, state.Ground[0], state.Ground[1], in.Slope[0], in.Slope[1]);
	in.Slope[2] = float(state.Ground[2]);
	if (at.Carried) {
		return;
	}
	Set_Feet(object, at, state, in.Slope, in.FootX, in.FootY, in.FootGround);
	in.HasFootGround = true;
}

/*
 * The Reaper's pose, upright as its sprite is on every slope, at the heading it has turned to by now. As it leaves the ground
 * for a leap, the feet that still push are held where they stood while the machine rises over them.
 */
void Pose_Reaper(FootClass const & object, Vehicle3D::Placement const & at, MachineState & state, GpuMeshPose::ReaperPoseInput & in)
{
	in.Hull = GpuMeshPose::Mat34::RotZ(state.LastYaw);
	state.Prowl.Pose(in);
	in.Aim = float(state.Aim);
	in.Recoil[0] = GpuMeshPose::Recoil_Curve(state.SinceRail[0]);
	in.Recoil[1] = GpuMeshPose::Recoil_Curve(state.SinceRail[1]);
	in.Crouch = at.Crouch;
	in.Air = at.Air;
	in.Leap = at.Leap;
	To_Hull(state, state.Ground[0], state.Ground[1], in.Slope[0], in.Slope[1]);
	in.Slope[2] = float(state.Ground[2]);
	if (at.Carried) {
		return;
	}
	in.Floor = 0.0f;
	if (at.Leaps) {
		in.Floor = float(std::min(double(Map.Get_Height_GL(state.Last) - state.Last.Z) * LEPTON_TO_MESH, 0.0));
		float const risen = float(std::clamp(double(state.Last.Z - state.StoodZ) * LEPTON_TO_MESH, -GROUND_REACH, GROUND_REACH));
		for (int leg = 0; leg < 4; ++leg) {
			in.FootGround[leg] = state.FootGround[leg] - risen;
		}
		return;
	}
	Set_Feet(object, at, state, in.Slope, in.FootX, in.FootY, in.FootGround);
	std::copy(in.FootGround, in.FootGround + 4, state.FootGround);
	state.StoodZ = state.Last.Z;
}

}	// namespace


char const * Vehicle3D::Look(TechnoClass const & object, char const * model)
{
	if (!Enabled()) {
		return(model);
	}
	if (model[0] == 'H') {
		bool const nod = object.House != NULL && object.House->Class != NULL
			&& (object.House->Class->House == HOUSE_BAD || object.House->Class->Side == SIDE_NOD || object.House->ActLike == HOUSE_BAD);
		char const * const harvester = GpuMeshPose::Harvester_Look(model, nod);
		if (harvester != nullptr) {
			if (nod && (GpuMesh_Rig(harvester) == GpuMeshPose::RIG_VEHICLE || !GpuMesh_Settled(harvester))) {
				return(harvester);
			}
			return(model);
		}
	}
	if (!GpuMeshPose::Second_Look(model, object.ID)) {
		return(model);
	}
	char const * const second = Second_Name(model);
	GpuMeshPose::RigKind const first_rig = GpuMesh_Rig(model);
	GpuMeshPose::RigKind const second_rig = GpuMesh_Rig(second);
	if (first_rig == GpuMeshPose::RIG_NONE) {
		return(model);
	}
	return((second_rig == first_rig || !GpuMesh_Settled(second)) ? second : model);
}


bool Vehicle3D::Stands_In(FootClass const & object, char const * model)
{
	if (!Enabled() || object.Visual_Character() == VISUAL_HIDDEN || object.IsSinking || object.CurrentTube >= 0) {
		return(false);
	}
	GpuMeshPose::RigKind const rig = GpuMesh_Rig(model);
	return(rig == GpuMeshPose::RIG_VEHICLE || rig == GpuMeshPose::RIG_MAMMOTH || rig == GpuMeshPose::RIG_REAPER || rig == GpuMeshPose::RIG_CORE_DEFENDER);
}


bool Vehicle3D::Takes_Over(FootClass const & object, char const * model)
{
	return(!GpuSprite_Ghost_Open() && GpuMesh_Has_Room() && Stands_In(object, model));
}


bool Vehicle3D::Stands_In(BuildingClass const & building)
{
	if (!Enabled() || building.Visual_Character() == VISUAL_HIDDEN) {
		return(false);
	}
	if (Is_Landmine(building)) {
		return(GpuMesh_Has_Model("LANDMINE"));
	}
	UnitTypeClass const * const type = Machine_Type(building);
	return(type != NULL && GpuMesh_Deploys(Look(building, type->Graphic_Name())) != nullptr);
}


bool Vehicle3D::Hides_Building_Anim(AnimClass const & anim, BuildingClass const & owner)
{
	if (!Stands_In(owner)) {
		return(false);
	}
	static int const ACTIVE_SLOTS[] = { BANIM_ACTIVE_ONE, BANIM_ACTIVE_TWO, BANIM_ACTIVE_THREE, BANIM_ACTIVE_FOUR };
	for (int const slot : ACTIVE_SLOTS) {
		if (owner.Anims[slot] == &anim) {
			return(true);
		}
	}
	return(false);
}


void Vehicle3D::Add_Deployed_Light(BuildingClass const & building)
{
	if (!Enabled() || !building.IsDown || building.Visual_Character() == VISUAL_HIDDEN || !building.Is_Powered_On()) {
		return;
	}
	MachineState const * const state = Shown_Lately(building, SHOWN_LATELY);
	if (state == NULL || std::strncmp(state->Model, "SGEN", 4) != 0) {
		return;
	}
	float const share = state->Deployed.Now.Share;
	if (share < 0.70f) {
		return;
	}
	float k = GpuMeshPose::StealthGen_Glow(share, state->Deployed.GlowTime);
	if (building.Cloak == CLOAKED) {
		k *= 0.5f;
	}
	float const c = std::cos(state->LastYaw), s = std::sin(state->LastYaw);
	float const gx = c * GpuMeshPose::SGEN_GLOW_AT[0] - s * GpuMeshPose::SGEN_GLOW_AT[1];
	float const gy = s * GpuMeshPose::SGEN_GLOW_AT[0] + c * GpuMeshPose::SGEN_GLOW_AT[1];
	Coord const at = World_Place(building.PositionCoord, gx, gy, GpuMeshPose::SGEN_GLOW_AT[2]);
	Point2D px;
	TacticalMap->Coord_To_Pixel(at, px);
	GpuWorldLight w;
	w.Kind = GPU_LIGHT_POINT;
	w.X = float(at.X);
	w.Y = float(at.Y);
	w.Z = float(at.Z);
	w.Reach = 240.0f;
	w.R = 0.65f * k;
	w.G = 0.10f * k;
	w.B = 0.04f * k;
	w.KZ = 1.0f;
	w.ScreenX = float(px.X);
	w.ScreenY = float(px.Y);
	w.ScreenR = w.Reach * float(LEPTON_TO_MESH);
	GpuLight_Add(GPU_LIGHT_WORLD, w);
}


ShapeSet const * Vehicle3D::Buildup_Shape(BuildingClass const & building, ShapeSet const * buildup)
{
	if (!Enabled() || buildup == nullptr || building.Class == nullptr
		|| buildup != static_cast<ShapeSet const *>(building.Class->Get_Buildup_Data())) {
		return(buildup);
	}
	char const * alt_name = nullptr;
	char const * filename = nullptr;
	std::string const raw_buildup = building.Class->BuildupFilename.c_str();
	if (building.Class->IsConstructionYard) {
		bool const nod = building.House != NULL && building.House->Class != NULL
			&& (building.House->Class->House == HOUSE_BAD || building.House->Class->Side == SIDE_NOD || building.House->ActLike == HOUSE_BAD);
		if (!GpuMesh_Has_Model(nod ? "NMCV" : "MCV")) {
			return(buildup);
		}
		bool const snow = Scen != NULL && Scen->Theater == THEATER_SNOW;
		alt_name = nod ? (snow ? "NACNSTMK3D" : "NTCNSTMK3D") : (snow ? "GACNSTMK3D" : "GTCNSTMK3D");
		filename = snow ? "GACNSTMK.SHP" : "GTCNSTMK.SHP";
	} else if (_stricmp(raw_buildup.c_str(), "MWARMK") == 0) {
		if (!GpuMesh_Has_Model("MWAR_NOD")) {
			return(buildup);
		}
		alt_name = "MWARMK3D";
		filename = "MWARMK.SHP";
	} else {
		return(buildup);
	}
	void const * const alt = Tc32_Own_Copy(alt_name, filename, buildup);
	return((alt != buildup && Tc32_Has_Twin(alt)) ? static_cast<ShapeSet const *>(alt) : buildup);
}


bool Vehicle3D::Takes_Over(BuildingClass const & building)
{
	// Not whether the picture has room for another one: that may change between the building's body and its extras.
	return(!GpuSprite_Ghost_Open() && GpuTerrain_True_Colour_Frame() && Stands_In(building));
}


void Vehicle3D::Clear(void)
{
	_Machines.clear();
	_BeamShifts.clear();
	_ShotShifts.clear();
	_FlashShifts.clear();
	_WaveShifts.clear();
	for (CoverList & list : _Covers) {
		list = CoverList();
	}
}


bool Vehicle3D::Is_Mammoth(char const * model)
{
	return(GpuMesh_Rig(model) == GpuMeshPose::RIG_MAMMOTH);
}


bool Vehicle3D::Is_Reaper(char const * model)
{
	return(GpuMesh_Rig(model) == GpuMeshPose::RIG_REAPER);
}


bool Vehicle3D::Is_Defender(char const * model)
{
	return(GpuMesh_Rig(model) == GpuMeshPose::RIG_CORE_DEFENDER);
}


bool Vehicle3D::Has_Cradle(char const * model)
{
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(model);
	return(parts != nullptr && parts->HasCradle);
}


bool Vehicle3D::Has_Barrel(char const * model)
{
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(model);
	return(parts != nullptr && parts->HasBarrel);
}


bool Vehicle3D::Has_Fans(char const * model)
{
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(model);
	return(parts != nullptr && parts->HasFans);
}


bool Vehicle3D::Has_Drums(char const * model)
{
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(model);
	return(parts != nullptr && parts->HasDrums);
}


bool Vehicle3D::Draw(FootClass const & object, Placement const & at)
{
	bool const mammoth = Is_Mammoth(at.Model);
	bool const reaper = Is_Reaper(at.Model);
	bool const defender = Is_Defender(at.Model);
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(at.Model);
	if (!mammoth && !reaper && !defender && parts == nullptr) {
		return(false);
	}

	MachineState & state = Advance(object, at, parts, (mammoth || reaper || defender) ? GpuMesh_Pivots(at.Model) : nullptr);
	GpuMeshPose::Mat34 hull = To_Mat34(at.Hull);
	if (object.RTTI == RTTI_AIRCRAFT && parts != nullptr) {
		hull.M[11] += GpuMeshPose::Stand_Lift(parts->Low, float(double(object.HeightAGL) * LEPTON_TO_MESH));		// The Banshee's belly hangs under its draw point.
	}
	GpuMeshInstance inst;
	std::strncpy(inst.Name, at.Model, sizeof(inst.Name) - 1);
	if (mammoth) {
		Pose_Mammoth(object, at, state, inst.Mammoth);
	} else if (reaper) {
		Pose_Reaper(object, at, state, inst.Reaper);
	} else if (defender) {
		inst.Defender.Hull = GpuMeshPose::Mat34::RotZ(state.LastYaw);
		inst.Defender.Phase = state.DefPhase;
		inst.Defender.Moving = state.DefMoving;
		inst.Defender.Firing = state.DefFireTick > -9.0f && state.DefMoving <= 0.0f;
		inst.Defender.FireTick = state.DefFireTick;
		inst.PartsLeftOut = (1u << GpuMeshPose::CDN_GUN) | (1u << GpuMeshPose::CDN_SHELL_L) | (1u << GpuMeshPose::CDN_SHELL_R);
	} else {
		GpuMeshPose::VehiclePoseInput & in = inst.Vehicle;
		in.Hull = hull;
		float const recoil = parts->HasCradle ? GpuMeshPose::Artillery_Run_Back(state.SinceShot) : GpuMeshPose::Recoil_Curve(state.SinceShot);
		in.HasTurret = at.HasTurret;
		if (at.HasTurret) {
			// The voxel turret steps two pixels back for a tick; this one, or its barrel, runs back and home.
			Matrix3D turret = at.Turret;
			if (!parts->HasBarrel) {
				turret.Translate_X(-2.0f * recoil);
			}
			in.Turret = To_Mat34(turret);
			in.TurretX = at.TurretX;
			in.BarrelPitchRad = (std::strncmp(at.Model, "TDMLRS", 6) == 0) ? state.EasedPitch : at.BarrelPitch;
			in.BarrelBack = GpuMeshPose::Barrel_Recoil_Scale(at.Model) * recoil;
		}
		in.Ground = state.Drive.Ground;
		in.SteerRad = state.Drive.Steer;
		in.FanRad = float(state.Drive.FanRad);
		in.DrumRad = at.DrumTurn;
		in.Harvest = state.Harvest;
		if (std::strncmp(at.Model, "TTNK", 4) == 0) {
			int const earth = GpuMesh_Node(at.Model, "earth");
			if (earth >= 0) {
				inst.PartsLeftOut |= (1u << earth);
			}
		}
	}

	// Articulated vehicle overrides (keep wheel roll and belts from GpuMesh_Pose).
	GpuMeshShown special_shown;
	bool const is_repair = parts != nullptr && GpuMesh_Node(at.Model, "boom") >= 0 && GpuMesh_Node(at.Model, "lamp") >= 0;
	bool const is_dshp = _stricmp(at.Model, "DSHP") == 0;
	bool const is_mntk = _stricmp(at.Model, "MNTK") == 0;
	if ((is_repair || is_dshp || is_mntk) && GpuMesh_Pose(inst, special_shown)) {
		if (is_repair) {
			GpuMeshPose::Mat34 arm_mats[GpuMeshPose::RepairArm::N_COUNT];
			GpuMeshPose::RepairArm::Matrices(state.Repair.Joints, arm_mats);
			for (int k = 1; k < GpuMeshPose::RepairArm::N_COUNT; ++k) {
				int const n = GpuMesh_Node(at.Model, GpuMeshPose::RepairArm::NODE_NAMES[k]);
				if (n >= 0 && n < special_shown.NodeCount) {
					special_shown.Nodes[n] = GpuMeshPose::Multiply(hull, arm_mats[k]);
				}
			}
			float local_tip[3], wx = 0.0f, wy = 0.0f, wz = 0.0f;
			GpuMeshPose::RepairArm::Tip_Point(arm_mats, local_tip);
			hull.Transform_Point(local_tip[0], local_tip[1], local_tip[2], wx, wy, wz);
			state.RepairTip = World_Place(state.Last, wx, wy, wz);
			state.RepairBurn = GpuMeshPose::RepairArm::Burns(state.Repair.Work, state.Repair.Time);
		} else if (is_dshp) {
			float const ep = GpuMeshPose::Dropship_Engine_Pitch(state.DropLand);
			float const dl = GpuMeshPose::Dropship_Door_Lift(state.DropDoor);
			for (char const * en : { "eng_fl", "eng_fr", "eng_rl", "eng_rr" }) {
				int const n = GpuMesh_Node(at.Model, en);
				if (n >= 0 && n < special_shown.NodeCount) {
					special_shown.Nodes[n] = GpuMeshPose::Multiply(special_shown.Nodes[n], GpuMeshPose::Mat34::RotY(ep));
				}
			}
			for (char const * dn : { "door_l", "door_r" }) {
				int const n = GpuMesh_Node(at.Model, dn);
				if (n >= 0 && n < special_shown.NodeCount) {
					special_shown.Nodes[n] = GpuMeshPose::Multiply(special_shown.Nodes[n], GpuMeshPose::Mat34::Translation(0.0f, 0.0f, dl));
				}
			}
		} else if (is_mntk) {
			int const n_hood = GpuMesh_Node(at.Model, "hood");
			if (n_hood >= 0 && n_hood < special_shown.NodeCount) {
				special_shown.Nodes[n_hood] = GpuMeshPose::Multiply(special_shown.Nodes[n_hood], GpuMeshPose::Mat34::RotY(GpuMeshPose::Montauk_Mouth_Rad(state.MntkMouth)));
			}
			int const n_ramp = GpuMesh_Node(at.Model, "ramp");
			if (n_ramp >= 0 && n_ramp < special_shown.NodeCount) {
				special_shown.Nodes[n_ramp] = GpuMeshPose::Multiply(special_shown.Nodes[n_ramp], GpuMeshPose::Mat34::RotY(GpuMeshPose::Montauk_Ramp_Rad(state.MntkRamp)));
			}
		}
		inst.Parts = special_shown.Nodes;
		std::copy(special_shown.Belts, special_shown.Belts + 2, inst.PartBelts);
	}

	inst.DrawX = float(at.DrawPoint.X);
	inst.DrawY = float(at.DrawPoint.Y);
	inst.ClipX0 = at.Clip.X;
	inst.ClipY0 = at.Clip.Y;
	inst.ClipX1 = at.Clip.X + at.Clip.Width;
	inst.ClipY1 = at.Clip.Y + at.Clip.Height;
	inst.ZAdjust = object.Get_Z_Adjust();
	// Place the hull between the back wall and the separately drawn portal.
	if (object.RTTI == RTTI_UNIT && FoundryArt::At_Bay(static_cast<UnitClass const &>(object))) {
		inst.ZAdjust -= 44;
	}
	Stack(object, inst);
	inst.SteppedDepthKey = float(0x8000 - at.DrawPoint.Y + inst.ZAdjust);
	inst.Flies = object.RTTI == RTTI_AIRCRAFT || (object.IsInTransport && object.IsInLimbo);
	inst.CastShadow = at.CastShadow;
	inst.GroundShadow = true;
	inst.ShadowX = float(at.ShadowPoint.X);
	inst.ShadowY = float(at.ShadowPoint.Y);
	inst.ShadowZAdjust = at.ShadowZAdjust;
	for (int k = 0; k < 3; ++k) {
		inst.Ground[k] = at.Shadow[k].Z;
	}
	if (object.RTTI == RTTI_AIRCRAFT && object.HeightAGL > 0) {
		// The slope under a flier is one cell of ground, and its shadow is longer: laid on that cell's plane it runs into the hill. It is level from a level's height on.
		float const slope = std::max(1.0f - float(object.HeightAGL) / float(LEVEL_LEPTON_H), 0.0f);
		inst.Ground[0] *= slope;
		inst.Ground[1] *= slope;
		inst.Ground[2] = std::sqrt(1.0f - inst.Ground[0] * inst.Ground[0] - inst.Ground[1] * inst.Ground[1]);
	}
	Set_Light(object, object.Apparent_Brightness(at.Brightness), inst);
	StealthEngineClass::Model_Look(object, inst);
	if (reaper && inst.Share <= 0.7f) {
		inst.CastShadow = false;		// The sprite's shadow goes with the second step of the fade (Draw_Object).
	}
	inst.Card = inst.Card || at.Digging;
	inst.CardDug = at.Digging;
	inst.CardBottom = at.PictureBottom;
	if (!GpuMesh_Add_Instance(inst, &state.Shown)) {
		return(false);
	}

	std::memcpy(state.Model, inst.Name, sizeof(state.Model) - 1);
	state.ShownFrame = Frame;
	state.Hull = reaper ? inst.Reaper.Hull : (defender ? inst.Defender.Hull : hull);
	state.DrawPoint = at.DrawPoint;
	state.ZAdjust = inst.ZAdjust;
	state.Stack = inst.Stack;
	Point2D stands;
	TacticalMap->Coord_To_Pixel(object.Render_Coord(), stands);
	state.Lift = std::clamp(float(stands.Y - at.DrawPoint.Y + at.Slide.Y), -HOVER_LIFT, object.RTTI == RTTI_AIRCRAFT ? AIR_LIFT : HOVER_LIFT);
	Note_Cover(state.Last, state.Model, state.Shown.Nodes, state.Shown.NodeCount, ~0u);
	return(true);
}


bool Vehicle3D::Repair_Weld(unsigned patient_id, Coord & at, float & burn)
{
	if (!Enabled()) {
		return(false);
	}
	for (auto const & kv : _Machines) {
		MachineState const & st = kv.second;
		if (st.Owner == nullptr || Frame - st.ShownFrame > SHOWN_LATELY || Frame < st.ShownFrame) {
			continue;
		}
		if (st.Repair.PatientId == int(patient_id) && st.Repair.Work >= 0.99f) {
			at = st.RepairTip;
			burn = st.RepairBurn;
			return(true);
		}
	}
	return(false);
}


bool Vehicle3D::Draw_Limpet(UnitClass const & unit, Point2D const & xy, Rect const & clip, int brightness)
{
	if (!Enabled() || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room() || unit.Visual_Character() == VISUAL_HIDDEN || !GpuMesh_Has_Model("LIMPED")) {
		return(false);
	}
	if (_Machines.size() > 4096) {
		_Machines.clear();
	}
	MachineState & state = _Machines[unit.ID];
	unsigned const clock = Spawner_Render_Clock_Ms();
	double const dt = (state.Owner == &unit) ? double(clock - state.Clock) : 0.0;
	if (state.Owner != &unit || Frame < state.LastFrame || Frame - state.LastFrame > 2 * TICKS_PER_SECOND) {
		state = MachineState();
		state.Owner = &unit;
		state.Last = unit.Center_Coord();
		state.LastFrame = Frame;
	}
	state.Clock = clock;
	state.SinceTick = (Frame != state.LastFrame) ? 0.0 : state.SinceTick + dt;
	state.LastFrame = Frame;
	double const ms = (state.SinceTick > PAUSE_MS) ? 0.0 : std::min(dt, 200.0);
	state.SpecialTime += float(ms / 1000.0);
	float const yaw = float(unit.PrimaryFacing.Current().As_Radian32());
	state.Last = unit.PositionCoord;
	state.LastYaw = yaw;

	GpuMeshInstance inst;
	std::strncpy(inst.Name, "LIMPED", sizeof(inst.Name) - 1);
	inst.Vehicle.Hull = GpuMeshPose::Mat34::RotZ(yaw);
	inst.Deployed = true;
	inst.Deploy.Share = 0.0f;
	inst.Deploy.TimeSec = state.SpecialTime;
	inst.Deploy.StartHeight = 0.0f;
	inst.DrawX = float(xy.X);
	inst.DrawY = float(xy.Y);
	inst.ClipX0 = clip.X;
	inst.ClipY0 = clip.Y;
	inst.ClipX1 = clip.X + clip.Width;
	inst.ClipY1 = clip.Y + clip.Height;
	inst.ZAdjust = unit.Get_Z_Adjust();
	inst.SteppedDepthKey = float(0x8000 - xy.Y + inst.ZAdjust);
	inst.CastShadow = true;
	inst.GroundShadow = false;
	inst.ShadowDrop = float(Tactical::Z_Lepton_To_Pixel(unit.HeightAGL));
	Set_Light(unit, unit.Apparent_Brightness(brightness), inst);
	StealthEngineClass::Model_Look(unit, inst);
	if (!GpuMesh_Add_Instance(inst, &state.Shown)) {
		return(false);
	}
	std::strncpy(state.Model, "LIMPED", sizeof(state.Model) - 1);
	state.ShownFrame = Frame;
	state.Hull = inst.Vehicle.Hull;
	state.DrawPoint = xy;
	state.ZAdjust = inst.ZAdjust;
	state.Lift = float(Tactical::Z_Lepton_To_Pixel(unit.HeightAGL));
	Note_Cover(state.Last, state.Model, state.Shown.Nodes, state.Shown.NodeCount, ~0u);
	return(true);
}


bool Vehicle3D::Draw_Hunter_Seeker(UnitClass const & unit, Point2D const & xy, Rect const & clip, int brightness)
{
	if (!Enabled() || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room() || unit.Visual_Character() == VISUAL_HIDDEN || !GpuMesh_Has_Model("GGHUNT")) {
		return(false);
	}
	if (_Machines.size() > 4096) {
		_Machines.clear();
	}
	MachineState & state = _Machines[unit.ID];
	unsigned const clock = Spawner_Render_Clock_Ms();
	Coord drawn = unit.Center_Coord();
	RenderInterp::Lerp(&unit, drawn);
	float const target_yaw = float(unit.PrimaryFacing.Current().As_Radian32());
	double const dt = (state.Owner == &unit) ? double(clock - state.Clock) : 0.0;
	if (state.Owner != &unit || !state.HsInit || Frame < state.LastFrame || Frame - state.LastFrame > 2 * TICKS_PER_SECOND) {
		state = MachineState();
		state.Owner = &unit;
		state.Last = drawn;
		state.LastFrame = Frame;
		state.HsYaw = target_yaw;
		state.HsSeed = float((unsigned(unit.ID) * 2654435761u) >> 16) / 65536.0f;
		state.HsInit = true;
	}
	state.Clock = clock;
	state.SinceTick = (Frame != state.LastFrame) ? 0.0 : state.SinceTick + dt;
	state.LastFrame = Frame;
	double const ms = (state.SinceTick > PAUSE_MS) ? 0.0 : std::min(dt, 200.0);
	float const dt_s = float(ms / 1000.0);
	state.HsTime += dt_s;
	float const diff = float(std::remainder(double(target_yaw - state.HsYaw), 2.0 * M_PI));
	float const max_turn = float(M_PI) * dt_s;		// 180 deg/s smoothing.
	float const turned = std::clamp(diff, -max_turn, max_turn);
	state.HsYaw += turned;
	float const turn_deg_s = (dt_s > 1.0e-4f) ? float((turned * 180.0 / M_PI) / dt_s) : 0.0f;
	double const flat = std::hypot(double(drawn.X - state.Last.X), double(drawn.Y - state.Last.Y)) * LEPTON_TO_MESH;
	double const max_speed_px_s = std::max(double(int(unit.Class->MaxSpeed)) * LEPTON_TO_MESH * double(TICKS_PER_SECOND), 20.0);
	float const speed = (dt_s > 1.0e-4f && unit.HeightAGL > 40) ? std::clamp(float((flat / dt_s) / max_speed_px_s), 0.0f, 1.0f) : 0.0f;
	state.Last = drawn;
	state.LastYaw = state.HsYaw;
	state.HsSway.Step(dt_s, speed, turn_deg_s);

	GpuMeshPose::Mat34 mats[GpuMeshPose::HunterSeeker::N_COUNT];
	GpuMeshPose::HunterSeeker::Pose(state.HsTime, speed, state.HsSway, state.HsSeed, false, mats);
	GpuMeshPose::Mat34 const yaw_m = GpuMeshPose::Mat34::RotZ(state.HsYaw);
	for (int n = 0; n < GpuMeshPose::HunterSeeker::N_COUNT; ++n) {
		mats[n] = GpuMeshPose::Multiply(yaw_m, mats[n]);
	}

	GpuMeshInstance inst;
	std::strncpy(inst.Name, "GGHUNT", sizeof(inst.Name) - 1);
	inst.Parts = mats;
	inst.DrawX = float(xy.X);
	inst.DrawY = float(xy.Y);
	inst.ClipX0 = clip.X;
	inst.ClipY0 = clip.Y;
	inst.ClipX1 = clip.X + clip.Width;
	inst.ClipY1 = clip.Y + clip.Height;
	inst.ZAdjust = unit.Get_Z_Adjust();
	inst.SteppedDepthKey = float(0x8000 - xy.Y + inst.ZAdjust);
	inst.Flies = true;
	inst.CastShadow = true;
	inst.GroundShadow = true;
	Coord g = unit.PositionCoord;
	g.Z = Map.Get_Height_GL(g);
	Point2D sp;
	TacticalMap->Coord_To_Pixel(g, sp);
	if (unit.Locomotion != NULL) {
		sp += unit.Locomotion->Shadow_Point();
	}
	inst.ShadowX = float(sp.X);
	inst.ShadowY = float(sp.Y);
	inst.ShadowZAdjust = -Tactical::Z_Lepton_To_Pixel(g.Z);
	Set_Light(unit, unit.Apparent_Brightness(brightness), inst);
	StealthEngineClass::Model_Look(unit, inst);
	if (!GpuMesh_Add_Instance(inst, &state.Shown)) {
		return(false);
	}
	std::strncpy(state.Model, "GGHUNT", sizeof(state.Model) - 1);
	state.ShownFrame = Frame;
	state.Hull = yaw_m;
	state.DrawPoint = xy;
	state.ZAdjust = inst.ZAdjust;
	Note_Cover(state.Last, state.Model, state.Shown.Nodes, state.Shown.NodeCount, ~0u);
	return(true);
}


bool Vehicle3D::Draw_Drop_Pod_Fall(InfantryClass const & pod, Point2D const & xy, Rect const & clip, int direction)
{
	if (!Enabled() || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room() || pod.Visual_Character() == VISUAL_HIDDEN || !GpuMesh_Has_Model("DPOD")) {
		return(false);
	}
	GpuMeshPose::Mat34 mats[GpuMeshPose::DropPod::N_COUNT];
	GpuMeshPose::DropPod::Fall(direction, float(pod.HeightAGL), mats);

	GpuMeshInstance inst;
	std::strncpy(inst.Name, "DPOD", sizeof(inst.Name) - 1);
	inst.Parts = mats;
	inst.DrawX = float(xy.X);
	inst.DrawY = float(xy.Y);
	inst.ClipX0 = clip.X;
	inst.ClipY0 = clip.Y;
	inst.ClipX1 = clip.X + clip.Width;
	inst.ClipY1 = clip.Y + clip.Height;
	inst.ZAdjust = pod.Get_Z_Adjust();
	inst.SteppedDepthKey = float(0x8000 - xy.Y + inst.ZAdjust);
	inst.Flies = true;
	inst.CastShadow = true;
	inst.GroundShadow = false;
	inst.ShadowDrop = float(Tactical::Z_Lepton_To_Pixel(pod.HeightAGL));
	Set_Light(pod, 1000, inst);
	if (!GpuMesh_Add_Instance(inst)) {
		return(false);
	}
	Note_Cover(pod.Center_Coord(), inst.Name, mats, GpuMeshPose::DropPod::N_COUNT, ~0u);
	return(true);
}


bool Vehicle3D::Draw_Drop_Pod_Open(AnimClass const & anim, Point2D const & xy, Rect const & clip)
{
	if (!Enabled() || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room() || !GpuMesh_Has_Model("DPOD")) {
		return(false);
	}
	float const age_sec = float(anim.Fetch_Stage() * std::max(anim.Fetch_Rate(), 1)) / float(TICKS_PER_SECOND);
	float const share = std::clamp(age_sec / GpuMeshPose::DropPod::OPEN_TIME, 0.0f, 1.0f);
	int const dir = int(unsigned(anim.ID) & 3u);
	GpuMeshPose::Mat34 mats[GpuMeshPose::DropPod::N_COUNT];
	GpuMeshPose::DropPod::Open(share, dir, mats);

	GpuMeshInstance inst;
	std::strncpy(inst.Name, "DPOD", sizeof(inst.Name) - 1);
	inst.Parts = mats;
	inst.DrawX = float(xy.X);
	inst.DrawY = float(xy.Y);
	inst.ClipX0 = clip.X;
	inst.ClipY0 = clip.Y;
	inst.ClipX1 = clip.X + clip.Width;
	inst.ClipY1 = clip.Y + clip.Height;
	inst.ZAdjust = anim.ZAdjust;
	inst.SteppedDepthKey = float(0x8000 - xy.Y + inst.ZAdjust);
	inst.Burnt = 0.25f;
	inst.Gone = std::clamp((age_sec - 2.6f) / 1.4f, 0.0f, 1.0f);
	inst.CastShadow = inst.Gone < 0.7f;
	inst.GroundShadow = true;
	inst.ShadowX = inst.DrawX;
	inst.ShadowY = inst.DrawY;
	inst.ShadowZAdjust = inst.ZAdjust;
	Coord const at = anim.Center_Coord();
	Cell const cell = at.As_Cell();
	int const brightness = Map.Is_Valid(cell) ? Map[cell].Display_Object_Brightness() : 1000;
	float const level = std::clamp(float(brightness) / 1000.0f, 0.0f, 2.0f);
	for (float & ch : inst.Light) {
		ch = level;
	}
	for (int i = 0; i < 16; ++i) {
		float const r = float(i) / 15.0f;
		inst.HouseRamp[i][0] = r;
		inst.HouseRamp[i][1] = r;
		inst.HouseRamp[i][2] = r;
	}
	inst.ShadowDark = Shadow_Dark() * (1.0f - inst.Gone);
	if (!GpuMesh_Add_Instance(inst)) {
		return(false);
	}
	Note_Cover(at, inst.Name, mats, GpuMeshPose::DropPod::N_COUNT, ~0u);
	return(true);
}


bool Vehicle3D::Draw(BuildingClass const & building, Point2D const & xy, Rect const & clip)
{
	if (Is_Landmine(building)) {
		if (!GpuMesh_Has_Model("LANDMINE")) {
			return(false);
		}
		float const yaw = float((uint32_t(building.PositionCell.X) * 73856093u ^ uint32_t(building.PositionCell.Y) * 19349663u) & 255u) * (2.0f * GpuMeshPose::PI_F / 256.0f);
		Point2D const at = xy + (TacticalMap->Coord_To_Pixel_Absolute(building.PositionCoord) - TacticalMap->Coord_To_Pixel_Absolute(building.Render_Coord()));
		GpuMeshInstance inst;
		std::strncpy(inst.Name, "LANDMINE", sizeof(inst.Name) - 1);
		inst.Vehicle.Hull = GpuMeshPose::Mat34::RotZ(yaw);
		inst.DrawX = float(at.X);
		inst.DrawY = float(at.Y);
		inst.ClipX0 = clip.X;
		inst.ClipY0 = clip.Y;
		inst.ClipX1 = clip.X + clip.Width;
		inst.ClipY1 = clip.Y + clip.Height;
		inst.ZAdjust = building.TechnoClass::Get_Z_Adjust();
		inst.SteppedDepthKey = float(0x8000 - at.Y + inst.ZAdjust);
		Cell const cell = building.PositionCell;
		int const brightness = Map[cell].Display_Object_Brightness() + (Map[cell].IsOvershadowed ? -500 : 0) + Rule->ExtraUnitLight;
		Set_Light(building, building.TechnoClass::Apparent_Brightness(brightness), inst);
		inst.GroundShadow = true;
		inst.CastShadow = true;
		inst.ShadowX = inst.DrawX;
		inst.ShadowY = inst.DrawY;
		inst.ShadowZAdjust = inst.ZAdjust;
		return(GpuMesh_Add_Instance(inst));
	}
	UnitTypeClass const * const type = Machine_Type(building);
	if (type == NULL) {
		return(false);
	}
	char const * const model = Look(building, type->Graphic_Name());
	GpuMeshPose::DeployRow const * const row = GpuMesh_Deploys(model);
	if (row == nullptr) {
		return(false);
	}

	MachineState & state = Advance(building, *type, model, *row);
	DeployedState const & deployed = state.Deployed;
	double const behind = RenderInterp::Behind() / double(std::max(deployed.Between, 1));
	GpuMeshPose::DeployStep const step = GpuMeshPose::Step_Between(deployed.Before, deployed.Now, float(std::clamp(1.0 - behind, 0.0, 1.0)));
	float const left = 1.0f - GpuMeshPose::Smooth_Step(float(deployed.Stood / SETTLE_MS));		// Of how the machine stood that drove here.
	float const yaw = Deployed_Heading(building) + left * deployed.Turned;

	GpuMeshInstance inst;
	std::strncpy(inst.Name, model, sizeof(inst.Name) - 1);
	inst.Vehicle.Hull = GpuMeshPose::Mat34::RotZ(yaw);
	inst.Vehicle.Ground = state.Drive.Ground;
	inst.Pose = deployed.Walk;
	inst.Pose.BodyYawRad = yaw;
	inst.Pose.TurretRelRad = left * std::remainder(deployed.Walk.TurretRelRad, 2.0f * GpuMeshPose::PI_F);
	inst.Pose.BarrelPitchRad *= left;
	inst.Pose.WalkWeight *= left;
	inst.Pose.BodyPitchRad *= left;
	inst.Pose.BodyRollRad *= left;
	inst.Pose.IdleLiftPx *= left;
	inst.Pose.Crouch *= left;
	inst.Pose.GaitStyle = GpuMeshPose::Rig_Gait(row->Rig, Options.Vehicle3DGait);
	inst.Deployed = true;
	inst.Deploy.Share = step.Share;
	inst.Deploy.YawRad = (std::strcmp(row->Model, "LPST") == 0 || std::strcmp(row->Model, "NLPST") == 0) ? deployed.DishTurn : step.Yaw;
	inst.Deploy.PitchRad = (std::strcmp(row->Model, "TTNK") == 0) ? (step.Pitch + left * (deployed.TurnedPitch - step.Pitch)) : step.Pitch;
	inst.Deploy.TimeSec = deployed.GlowTime;
	inst.Deploy.StartHeight = deployed.StartHeight;
	GpuMeshPose::Deploy_Recoil(*row, deployed.SinceShot, inst.Deploy);
	if (row->CutGround && step.Share > 0.0f) {
		static float const UP[3] = { 0.0f, 0.0f, 1.0f };
		GpuMeshPose::Floor_Plane(UP, 0.0f, 0.0f, inst.Floor);
	}

	// A building is drawn from its cell's corner, a machine from its middle.
	Point2D const at = xy + (TacticalMap->Coord_To_Pixel_Absolute(building.PositionCoord) - TacticalMap->Coord_To_Pixel_Absolute(building.Render_Coord()));
	inst.DrawX = float(at.X);
	inst.DrawY = float(at.Y);
	inst.ClipX0 = clip.X;
	inst.ClipY0 = clip.Y;
	inst.ClipX1 = clip.X + clip.Width;
	inst.ClipY1 = clip.Y + clip.Height;
	inst.ZAdjust = state.ZAdjust;
	inst.SteppedDepthKey = float(0x8000 - at.Y + inst.ZAdjust);

	// Light, cloak and shadow are the machine's as well (UnitClass::Draw_It): one on a hull lays its shadow on the ground, a walker's is shaped as its sprite's.
	Cell const cell = building.PositionCell;
	int const brightness = Map[cell].Display_Object_Brightness() + (Map[cell].IsOvershadowed ? -500 : 0) + Rule->ExtraUnitLight;
	Set_Light(building, building.TechnoClass::Apparent_Brightness(brightness), inst);
	StealthEngineClass::Model_Look(building, inst);
	inst.GroundShadow = !GpuMeshPose::Is_Walker(row->Rig);
	inst.CastShadow = inst.GroundShadow ? building.Cloak == UNCLOAKED : (type->IsTurretEquipped || inst.Share > 0.7f);
	inst.ShadowX = inst.DrawX;
	inst.ShadowY = inst.DrawY;
	inst.ShadowZAdjust = inst.ZAdjust;

	bool const horde = Horde::Is_Horde(building.House) && SpriteFx_Tag_Horde(building);
	bool const drawn = GpuMesh_Add_Instance(inst, &state.Shown);
	SpriteFx_Clear(horde);
	if (!drawn) {
		return(false);
	}

	std::memcpy(state.Model, inst.Name, sizeof(state.Model) - 1);
	state.ShownFrame = Frame;
	state.LastYaw = yaw;
	state.Hull = inst.Vehicle.Hull;
	state.DrawPoint = at;
	Note_Cover(state.Last, state.Model, state.Shown.Nodes, state.Shown.NodeCount, ~0u);
	return(true);
}


void Vehicle3D::Note_Walker(UnitClass const & unit, GpuMeshInstance const & inst)
{
	if (_Machines.size() > 4096) {
		_Machines.clear();
	}
	// Without nodes: nothing asks this state for a muzzle or a wreck, while Lamps and Walker_Foot read Model.
	MachineState & state = _Machines[unit.ID];
	state.Owner = &unit;
	std::memcpy(state.Model, inst.Name, sizeof(state.Model) - 1);
	state.Model[sizeof(state.Model) - 1] = '\0';
	state.ShownFrame = Frame;
	state.Last = unit.PositionCoord;
	state.LastYaw = inst.Pose.BodyYawRad;
	state.ZAdjust = inst.ZAdjust;
	state.Deployed.Walk = inst.Pose;
}


int Vehicle3D::Shown_Ducts(FootClass const & object, AirJet::Body & body, GpuMeshPose::Mat34 * frames, AirJet::Mouth * mouths)
{
	auto const found = _Machines.find(object.ID);
	if (found == _Machines.end() || found->second.Owner != &object) {
		return(0);
	}
	MachineState const & state = found->second;
	body.Hull = state.Hull;
	body.X = float(state.DrawPoint.X);
	body.Y = float(state.DrawPoint.Y);
	body.ZAdjust = float(state.ZAdjust);
	body.Stack = state.Stack;
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(state.Model);
	int count = 0;
	if (_stricmp(state.Model, "DSHP") == 0) {
		struct DshpNozzle { char const * Node; float X, Z, R; };
		static constexpr DshpNozzle NOZ[4] = {
			{ "eng_fl", 1.81f, -2.62f, 3.0f },
			{ "eng_fr", 1.81f, -2.62f, 3.0f },
			{ "eng_rl", 2.51f, -3.29f, 3.2f },
			{ "eng_rr", 2.51f, -3.29f, 3.2f },
		};
		// Rotate engine frame so AirJet::Find's -Z emission points along the engine's -X nozzle axis.
		GpuMeshPose::Mat34 const rot = GpuMeshPose::Mat34::RotY(0.5f * GpuMeshPose::PI_F);
		for (DshpNozzle const & dz : NOZ) {
			int const n = GpuMesh_Node(state.Model, dz.Node);
			if (n >= 0 && n < state.Shown.NodeCount) {
				frames[count] = GpuMeshPose::Multiply(state.Shown.Nodes[n], rot);
				mouths[count] = AirJet::Mouth{ dz.X, 0.0f, dz.Z, dz.R };
				count++;
			}
		}
		return(count);
	}
	for (int k = 0; parts != nullptr && k < parts->DuctCount; k++) {
		GpuMeshPose::Duct const & duct = parts->Ducts[k];
		if (duct.Node >= 0 && duct.Node < state.Shown.NodeCount) {
			frames[count] = state.Shown.Nodes[duct.Node];
			mouths[count] = AirJet::Mouth{ 0.0f, 0.0f, -duct.Down, duct.Radius };
			count++;
		}
	}
	return(count);
}


void Vehicle3D::Stack(FootClass const & object, GpuMeshInstance & inst)
{
	GpuMeshPose::Stacked & stack = inst.Stack;
	stack.Height = float(std::max(Tactical::Z_Lepton_To_Pixel(object.HeightAGL), 0));
	float over = 0.0f;
	if (object.RTTI != RTTI_AIRCRAFT) {
		stack.Step = GpuMeshPose::STACK_UNDER;
		bool const loaded = object.IsInTransport && object.IsInLimbo;
		if (loaded) {
			stack = GpuMeshPose::Stack_Load(stack.Height);
		}
		for (int i = 0; i < Aircraft.Count(); i++) {
			AircraftClass const * const carrier = Aircraft[i];
			if (carrier == NULL || !carrier->IsActive || carrier->IsInLimbo || !carrier->Class->IsCarryall) {
				continue;
			}
			if (!loaded) {
				stack.Weight = std::max(stack.Weight, Carrier_Weight(*carrier, object, over));
			} else if (carrier->Toted_Vehicle() == &object) {
				inst.ZAdjust = carrier->Get_Z_Adjust();		// Its own may have rows for the place under it: a harvester's at a refinery.
			}
		}
		return;
	}

	AircraftClass const & carrier = static_cast<AircraftClass const &>(object);
	if (!carrier.Class->IsCarryall) {
		return;
	}
	UnitClass const * const load = carrier.Toted_Vehicle();
	if (load != NULL) {
		stack.Weight = 1.0f;
		stack.Step = (GpuMesh_Rig(Look(*load, load->Class->Graphic_Name())) != GpuMeshPose::RIG_NONE) ? GpuMeshPose::STACK_OVER : GpuMeshPose::STACK_OVER_VOXEL;
	}
	Cell const below = carrier.PositionCoord.As_Cell();
	for (int k = 0; k < 50; k++) {
		Cell const cell(below.X + (k / 2) % 5 - 2, below.Y + k / 10 - 2);
		UnitClass const * const unit = Map.Is_Valid(cell) ? Map[cell].Cell_Unit((k & 1) != 0) : NULL;
		if (unit == NULL || GpuMesh_Rig(Look(*unit, unit->Class->Graphic_Name())) == GpuMeshPose::RIG_NONE) {
			continue;
		}
		float const weight = Carrier_Weight(carrier, *unit, over);
		if (load != NULL) {
			stack.Step = std::max(stack.Step, GpuMeshPose::STACK_OVER + weight * (GpuMeshPose::Stack_Over(over) - GpuMeshPose::STACK_OVER));
		} else if (weight > stack.Weight) {
			stack.Weight = weight;
			stack.Step = GpuMeshPose::Stack_Over(over);
		}
	}
}


void Vehicle3D::Set_Light(TechnoClass const & object, int brightness, GpuMeshInstance & inst)
{
	float const level = std::clamp(float(brightness) / 1000.0f, 0.0f, 2.0f);
	for (float & channel : inst.Light) {
		channel = level;
	}
	LightConvertClass const * const drawer = dynamic_cast<LightConvertClass const *>(object.Object_Converter());
	if (drawer != NULL) {
		bool const ion = drawer->UseIonLighting;
		inst.Light[0] *= float(ion ? drawer->IonRedTint : drawer->NormalRedTint) / 1000.0f;
		inst.Light[1] *= float(ion ? drawer->IonGreenTint : drawer->NormalGreenTint) / 1000.0f;
		inst.Light[2] *= float(ion ? drawer->IonBlueTint : drawer->NormalBlueTint) / 1000.0f;
		for (int i = 0; i < 16; i++) {
			for (int c = 0; c < 3; c++) {
				inst.HouseRamp[i][c] = float(drawer->TcLighting.ramp[i][c]) / 255.0f;
			}
		}
	}
	inst.ShadowDark = Shadow_Dark();
}


void Vehicle3D::Note_Railgun(TechnoClass const & object, int burst)
{
	auto const found = _Machines.find(object.ID);
	if (found != _Machines.end() && found->second.Owner == &object) {
		found->second.SinceRail[burst & 1] = 0.0;		// TechnoClass::Fire_Coord: an odd shot of a burst leaves on the other side.
	}
}


bool Vehicle3D::Muzzle(TechnoClass const & object, bool railgun, int slot, int burst, Coord & muzzle)
{
	MachineState * const state = Enabled() ? Shown_Lately(object, SHOWN_LATELY) : NULL;
	if (state != NULL && object.RTTI == RTTI_BUILDING) {
		GpuMeshPose::DeployRow const * const row = GpuMesh_Deploys(state->Model);
		return(row != nullptr && Deployed_Muzzle(*state, *row, burst, muzzle));
	}
	GpuMeshPose::MuzzlePlace const * const place = (state != NULL) ? GpuMeshPose::Find_Muzzle(state->Model, railgun, slot) : nullptr;
	if (place == nullptr) {
		return(false);
	}
	unsigned shot = 0;
	int const side = GpuMeshPose::Muzzle_Side(*place, burst, state->Shots[railgun ? 1 : 0], shot);
	if (!Muzzle_At(*state, railgun, side, shot, object.Render_Coord(), muzzle, slot)) {
		return(false);
	}
	state->Shots[railgun ? 1 : 0]++;		// Left and right take turns, so each side has every second shot.
	if (Is_Reaper(state->Model)) {
		state->SinceRail[side] = 0.0;		// The arm that fires is thrown up.
	}
	return(true);
}


GpuMeshPose::LampPlace const * Vehicle3D::Lamps(TechnoClass const & object)
{
	MachineState const * const state = Enabled() ? Model_Lately(object, SHOWN_LATELY) : NULL;
	return((state != NULL) ? GpuMeshPose::Find_Lamps(state->Model) : nullptr);
}


bool Vehicle3D::Nozzles(UnitClass const & unit, Coord (&out)[2])
{
	MachineState const * const state = Enabled() ? Shown_Lately(unit, SHOWN_LATELY) : NULL;
	return(state != NULL && Muzzle_At(*state, false, 0, 0u, unit.Render_Coord(), out[0]) && Muzzle_At(*state, false, 1, 0u, unit.Render_Coord(), out[1]));
}


int Vehicle3D::Exhausts(TechnoClass const & object, Coord (&pos)[2], float (&dir_x)[2], float (&dir_y)[2], GpuMeshPose::ExhaustStyle & style, float & scale)
{
	style = GpuMeshPose::EXHAUST_DEFAULT;
	scale = 1.0f;
	MachineState const * const state = Enabled() ? Shown_Lately(object, SHOWN_LATELY) : NULL;
	if (state == NULL) {
		return(-1);
	}
	GpuMeshPose::ExhaustPlace const * const ex = GpuMeshPose::Find_Exhaust(state->Model);
	if (ex == nullptr) {
		return(-1);
	}
	if (ex->Style == GpuMeshPose::EXHAUST_NONE) {
		style = GpuMeshPose::EXHAUST_NONE;
		return(0);
	}
	style = ex->Style;
	scale = ex->Scale;
	int const count = ex->Pair ? 2 : 1;
	for (int i = 0; i < count; ++i) {
		float const sy = (i == 0) ? ex->Y : -ex->Y;
		float wx = 0.0f, wy = 0.0f, wz = 0.0f;
		state->Hull.Transform_Point(ex->X, sy, ex->Z, wx, wy, wz);
		pos[i] = World_Place(state->Last, wx, wy, wz + state->Lift / GpuMeshPose::SIN_60);
		float lx = -1.0f, ly = 0.0f;
		if (ex->Style == GpuMeshPose::EXHAUST_SIDE) {
			lx = -0.35f;
			ly = (sy >= 0.0f) ? 0.94f : -0.94f;
		}
		float dx = 0.0f, dy = 0.0f, dz = 0.0f;
		state->Hull.Rotate_Vec(lx, ly, 0.0f, dx, dy, dz);
		float const len = std::max(std::hypot(dx, dy), 1.0e-4f);
		dir_x[i] = dx / len;
		dir_y[i] = -dy / len;
	}
	return(count);
}


bool Vehicle3D::Backblast(TechnoClass const & object, Coord & at, float & dir_x, float & dir_y)
{
	MachineState const * const state = Enabled() ? Shown_Lately(object, SHOWN_LATELY) : NULL;
	if (state == NULL) {
		return(false);
	}
	bool const is_mlrs = GpuMeshPose::Name_Starts(state->Model, "TDMLRS");
	bool const is_hvr = GpuMeshPose::Name_Starts(state->Model, "HVR");
	if (!is_mlrs && !is_hvr) {
		return(false);
	}
	int const node = GpuMesh_Node(state->Model, "barrel");
	if (node < 0 || node >= state->Shown.NodeCount) {
		return(false);
	}
	float const lx = is_mlrs ? -1.5f : -10.0f;
	float const lz = is_mlrs ? 3.5f : 6.4f;
	float wx = 0.0f, wy = 0.0f, wz = 0.0f;
	state->Shown.Nodes[node].Transform_Point(lx, 0.0f, lz, wx, wy, wz);
	at = World_Place(state->Last, wx, wy, wz + state->Lift / GpuMeshPose::SIN_60);
	float dx = 0.0f, dy = 0.0f, dz = 0.0f;
	state->Shown.Nodes[node].Rotate_Vec(-1.0f, 0.0f, 0.0f, dx, dy, dz);
	float const len = std::max(std::hypot(dx, dy), 1.0e-4f);
	dir_x = dx / len;
	dir_y = -dy / len;
	return(true);
}


bool Vehicle3D::Track_Gauge(TechnoClass const & object, int & left_lep, int & right_lep, int & contact_lep)
{
	MachineState const * const state = Enabled() ? Shown_Lately(object, SHOWN_LATELY) : NULL;
	GpuMeshPose::VehicleParts const * const parts = (state != NULL) ? GpuMesh_Vehicle_Parts(state->Model) : nullptr;
	if (parts == nullptr || !parts->HasContact) {
		return(false);
	}
	left_lep = std::clamp(int(std::lround(double(parts->ContactLeftY) / LEPTON_TO_MESH)), -256, 256);
	right_lep = std::clamp(int(std::lround(double(parts->ContactRightY) / LEPTON_TO_MESH)), -256, 256);
	contact_lep = std::clamp(int(std::lround(double(parts->ContactWidth) / LEPTON_TO_MESH)), 8, 96);
	return(true);
}


bool Vehicle3D::Dust_Contact(TechnoClass const & object, bool reverse, int & back_lep, int & side_lep, bool & single, float & width_scale)
{
	MachineState const * const state = Enabled() ? Shown_Lately(object, SHOWN_LATELY) : NULL;
	GpuMeshPose::VehicleParts const * const parts = (state != NULL) ? GpuMesh_Vehicle_Parts(state->Model) : nullptr;
	if (parts == nullptr || !parts->HasContact) {
		return(false);
	}
	double const x = reverse ? double(parts->ContactFrontX) : -double(parts->ContactRearX);
	back_lep = std::clamp(int(std::lround(x / LEPTON_TO_MESH)), 16, 360);
	side_lep = std::clamp(int(std::lround(0.5 * double(parts->ContactLeftY - parts->ContactRightY) / LEPTON_TO_MESH)), 0, 200);
	single = std::fabs(parts->ContactLeftY - parts->ContactRightY) < 1.0f;
	width_scale = std::clamp(parts->ContactWidth / 3.0f, 0.55f, 1.55f);
	return(true);
}


bool Vehicle3D::Walker_Foot(UnitClass const & unit, float & side_lep, float & foot_scale, float & stride_lep)
{
	MachineState const * const state = Enabled() ? Model_Lately(unit, SHOWN_LATELY) : NULL;
	if (state == NULL) {
		return(false);
	}
	if (GpuMeshPose::Name_Starts(state->Model, "MMCH")) {
		side_lep = 68.0f; foot_scale = 1.15f; stride_lep = 215.0f; return(true);
	}
	if (GpuMeshPose::Name_Starts(state->Model, "SMECH")) {
		side_lep = 34.0f; foot_scale = 0.72f; stride_lep = 145.0f; return(true);
	}
	if (GpuMeshPose::Name_Starts(state->Model, "JUGGER")) {
		side_lep = 62.0f; foot_scale = 1.10f; stride_lep = 205.0f; return(true);
	}
	if (GpuMeshPose::Name_Starts(state->Model, "HMEC")) {
		side_lep = 112.0f; foot_scale = 1.55f; stride_lep = 240.0f; return(true);
	}
	if (GpuMeshPose::Name_Starts(state->Model, "REAPER")) {
		side_lep = 72.0f; foot_scale = 0.85f; stride_lep = 160.0f; return(true);
	}
	if (GpuMeshPose::Name_Starts(state->Model, "DEFENDER")) {
		side_lep = 118.0f; foot_scale = 1.85f; stride_lep = 310.0f; return(true);
	}
	return(false);
}


void Vehicle3D::Note_Beam(Coord const & start, Coord const & end, Coord const & muzzle)
{
	_BeamShifts.erase(std::remove_if(_BeamShifts.begin(), _BeamShifts.end(), [](BeamShift const & beam) { return(Is_Past(beam.Fired)); }), _BeamShifts.end());
	BeamShift beam;
	beam.Fired = Frame;
	beam.Start = start;
	beam.End = end;
	beam.Shift = muzzle - start;
	_BeamShifts.push_back(beam);
}


void Vehicle3D::Note_Shot(BulletClass const & bullet, Coord const & muzzle, Coord const & target)
{
	ShotShift & shot = Remember(_ShotShifts, bullet.ID, &bullet);
	shot.Start = bullet.PositionCoord;
	shot.Shift = muzzle - shot.Start;
	// One that bursts on its way (WeaponTypeClass::ProjectileRange) has joined it by then: its parts start from the true path.
	shot.End = std::min({ SHOT_SETTLE, SHOT_SETTLE_SHARE * Length(target - shot.Start), SHOT_SETTLE_SHARE * double(bullet.Range) });
}


void Vehicle3D::Note_Flash(AnimClass const & anim, Coord const & muzzle)
{
	ShotShift & flash = Remember(_FlashShifts, anim.ID, &anim);
	Coord const at = anim.Center_Coord();
	flash.Start = at;
	flash.Shift = muzzle - at;
}


Coord Vehicle3D::Beam_Start(Coord const & start)
{
	for (size_t i = _BeamShifts.size(); i-- > 0; ) {
		if (_BeamShifts[i].Start == start && !Is_Past(_BeamShifts[i].Fired)) {
			return(start + _BeamShifts[i].Shift);
		}
	}
	return(start);
}


Coord Vehicle3D::Beam_Place(Coord const & place)
{
	double nearest = BEAM_NEAR;
	Coord out = place;
	for (BeamShift const & beam : _BeamShifts) {
		if (Is_Past(beam.Fired)) {
			continue;
		}
		Coord const along = beam.End - beam.Start;
		Coord const from = place - beam.Start;
		double const length = std::max(Length(along), 1.0);
		double const share = std::clamp((double(along.X) * from.X + double(along.Y) * from.Y + double(along.Z) * from.Z) / (length * length), 0.0, 1.0);
		double const off = Length(from - Share(along, share));
		if (off < nearest) {
			nearest = off;
			out = place + Share(beam.Shift, 1.0 - share);
		}
	}
	return(out);
}


Coord Vehicle3D::Shot_Place(BulletClass const & bullet)
{
	Coord const at = bullet.PositionCoord;
	ShotShift * const shot = Recall(_ShotShifts, bullet.ID, &bullet);
	if (shot == nullptr) {
		return(at);
	}
	// A homing shot may come back past its start: what is gone of the shift stays gone.
	shot->Left = std::min(shot->Left, double(GpuMeshPose::Shift_Left(Length(at - shot->Start), shot->End)));
	return(at + Share(shot->Shift, shot->Left));
}


Coord Vehicle3D::Wave_Start(WaveClass const & wave)
{
	Coord const start = wave.Fetch_Start();
	if (!Enabled()) {
		return(start);
	}
	// The wave stays with the tank that sends it; once that is gone it runs out from where it was.
	TechnoClass const * const source = wave.Fetch_Source();
	MachineState const * const state = (source != NULL) ? Shown_Lately(*source, SHOWN_LATELY) : NULL;
	Coord muzzle;
	if (state != NULL && Muzzle_At(*state, false, 0, 0u, state->Last, muzzle)) {
		Remember(_WaveShifts, wave.ID, &wave).Shift = muzzle - start;
		return(muzzle);
	}
	ShotShift const * const last = Recall(_WaveShifts, wave.ID, &wave);
	return((last != nullptr) ? start + last->Shift : start);
}


Point2D Vehicle3D::Flash_Shift(AnimClass const & anim)
{
	ShotShift const * const flash = Recall(_FlashShifts, anim.ID, &anim);
	if (flash == nullptr) {
		return(Point2D(0, 0));
	}
	Coord const muzzle = flash->Start + flash->Shift;
	return(TacticalMap->Coord_To_Pixel_Absolute(muzzle) - TacticalMap->Coord_To_Pixel_Absolute(flash->Start));
}


int Vehicle3D::Cover(Coord const & place)
{
	int const REACH = (3 * CELL_LEPTON_W) / 4;
	int front = 0;
	for (CoverList & list : _Covers) {
		if (list.Places.empty() || GpuMesh_Picture() - list.Picture > 1u) {
			continue;		// Models are switched off, or none is in view.
		}
		for (CoverPlace & cover : list.Places) {
			Coord const off = place - cover.At;
			if (std::abs(off.Z) > REACH || std::abs(off.X) > REACH || std::abs(off.Y) > REACH || off.X * off.X + off.Y * off.Y > REACH * REACH) {
				continue;
			}
			if (cover.Front < 0) {
				cover.Front = int(std::ceil(GpuMesh_Front(cover.Name, cover.Shown.Nodes, cover.Which))) + 2;
			}
			front = std::max(front, cover.Front);
		}
	}
	return(front);
}


bool Vehicle3D::Take_Wreck(FootClass const & object, Matrix3D const & hull, Coord const & at, bool has_turret, float turret_x, float turret_yaw, bool water, WreckModel & out)
{
	out = WreckModel();
	if (!Enabled()) {
		return(false);
	}
	Matrix3D turret(true);
	turret.Translate_X(turret_x);
	turret.Rotate_Z(turret_yaw);
	out.TurretFrame = To_Mat34(turret);

	char name[sizeof(out.Name)] = {};
	GpuMeshShown shown;
	MachineState const * const state = Shown_Lately(object, SHOWN_LATELY);
	if (state != NULL) {
		std::memcpy(name, state->Model, sizeof(name) - 1);
		shown = Shown_On_Hull(*state);
	} else {
		// It died out of sight and may come into view: the model as it stands still.
		std::strncpy(name, object.TClass->Graphic_Name(), sizeof(name) - 1);
		char afloat[32];
		if (water && VoxelAlt::Format_Part_Name(name, "W", afloat, sizeof(afloat)) && GpuMesh_Has_Model(afloat)) {
			std::strncpy(name, afloat, sizeof(name) - 1);
		}
		std::string const look = Look(object, name);
		std::strncpy(name, look.c_str(), sizeof(name) - 1);
		GpuMeshInstance inst;
		std::strncpy(inst.Name, name, sizeof(inst.Name) - 1);
		inst.Vehicle.HasTurret = has_turret;
		inst.Vehicle.Turret = out.TurretFrame;
		inst.Vehicle.TurretX = turret_x;
		if (Is_Mammoth(name)) {
			GpuMeshPose::MammothWalk walk;
			walk.Reset(GpuMesh_Pivots(name), 0.0, 0.0, 0.0);
			walk.Pose(inst.Mammoth);
		}
		if (!GpuMesh_Pose(inst, shown)) {
			return(false);
		}
	}
	GpuMeshPose::RigKind const rig = GpuMesh_Rig(name);
	if ((rig != GpuMeshPose::RIG_VEHICLE && rig != GpuMeshPose::RIG_MAMMOTH) || shown.NodeCount <= 0) {
		return(false);		// The walkers fall by their own pictures.
	}
	Fill_Wreck(object, name, shown, hull, at, water, out);
	return(true);
}


bool Vehicle3D::Take_Wreck(BuildingClass const & building, Matrix3D const & hull, WreckModel & out)
{
	out = WreckModel();
	MachineState const * const state = Enabled() ? Shown_Lately(building, SHOWN_LATELY) : NULL;
	if (state == NULL || !GpuMesh_Has_Model(state->Model)) {
		return(false);
	}
	Fill_Wreck(building, state->Model, Shown_On_Hull(*state), hull, building.PositionCoord, false, out);
	return(true);
}


bool Vehicle3D::Draw_Wreck(WreckModel const & wreck, Matrix3D const & hull, bool with_turret, Coord const & at, WreckLook const & look)
{
	if (!Breaks(wreck)) {
		return(false);
	}
	GpuMeshPose::Mat34 nodes[GpuMeshPose::RIG_NODES_MAX];
	GpuMeshPose::Mat34 const frame = To_Mat34(hull);
	for (int n = 0; n < wreck.NodeCount; ++n) {
		nodes[n] = GpuMeshPose::Multiply(frame, wreck.Nodes[n]);
	}
	unsigned const left_out = with_turret ? 0u : wreck.Turret;
	unsigned const parts[2] = { ((1u << wreck.NodeCount) - 1u) & ~left_out, 0u };
	return(Add_Wreck(wreck, nodes, parts, left_out, at, look));
}


bool Vehicle3D::Draw_Wreck_Turret(WreckModel const & wreck, Matrix3D const & turret, Coord const & at, WreckLook const & look)
{
	if (!Breaks(wreck)) {
		return(false);
	}
	if (wreck.Turret == 0u) {
		return(true);		// The model has none that could come off.
	}
	GpuMeshPose::Mat34 nodes[GpuMeshPose::RIG_NODES_MAX];
	GpuMeshPose::Mat34 const frame = GpuMeshPose::Multiply(To_Mat34(turret), GpuMeshPose::Rigid_Inverse(wreck.TurretFrame));
	for (int n = 0; n < wreck.NodeCount; ++n) {
		nodes[n] = GpuMeshPose::Multiply(frame, wreck.Nodes[n]);
	}
	unsigned const parts[2] = { wreck.Turret, 0u };
	return(Add_Wreck(wreck, nodes, parts, ((1u << wreck.NodeCount) - 1u) & ~wreck.Turret, at, look));
}


bool Vehicle3D::Draw_Wreck_Parts(WreckModel const & wreck, Matrix3D const & hull, WreckPart const (&parts)[WRECK_PARTS], Coord const & at, WreckLook const & look)
{
	if (!Breaks(wreck) || !Is_Mammoth(wreck.Name) || wreck.NodeCount != GpuMeshPose::MN_COUNT) {
		return(false);
	}
	GpuMeshPose::Mat34 nodes[GpuMeshPose::RIG_NODES_MAX];
	GpuMeshPose::Mat34 const frame = To_Mat34(hull);
	unsigned const all = (1u << wreck.NodeCount) - 1u;
	unsigned groups[WRECK_PARTS + 1] = {};
	unsigned legs = 0u;
	for (int leg = 0; leg < 4; ++leg) {
		groups[WRECK_LEG_FL + leg] = 7u << (GpuMeshPose::MN_LEGS + 3 * leg);
		legs |= groups[WRECK_LEG_FL + leg];
	}
	groups[WRECK_BODY] = all & ~legs;
	for (int part = 0; part < WRECK_PARTS; ++part) {
		// Its middle: half the body's height over its joint, as the voxel's section turns, and for a leg the knee.
		int const middle = (part == WRECK_BODY) ? int(GpuMeshPose::MN_BODY) : GpuMeshPose::MN_LEGS + 3 * (part - WRECK_LEG_FL) + 1;
		GpuMeshPose::Mat34 joint = wreck.Nodes[middle];
		if (part == WRECK_BODY) {
			static float const UP[3] = { 0.0f, 0.0f, 1.0f };
			float low = 0.0f;
			float high = 0.0f;
			GpuMesh_Extent(wreck.Name, wreck.Nodes, groups[part], UP, low, high);
			joint.M[11] = 0.5f * (low + high);
		}
		WreckPart const & move = parts[part];
		GpuMeshPose::Mat34 const out = GpuMeshPose::Part_Frame(frame, joint, move.Yaw, move.Pitch, move.Roll,
			float(move.X * LEPTON_TO_MESH), float(move.Y * LEPTON_TO_MESH), float(move.Z * LEPTON_TO_MESH));
		for (int n = 0; n < wreck.NodeCount; ++n) {
			if ((groups[part] >> n) & 1u) {
				nodes[n] = GpuMeshPose::Multiply(out, wreck.Nodes[n]);
			}
		}
	}
	return(Add_Wreck(wreck, nodes, groups, 0u, at, look));
}


void Vehicle3D::Preload(void)
{
	static unsigned last = 0;
	unsigned const clock = Spawner_Render_Clock_Ms();
	if (!Enabled() || clock - last < 1000u) {
		return;
	}
	last = clock;
	// One right after the other: a machine of the second look waits for both.
	auto const ask = [](char const * model) {
		GpuMesh_Has_Model(model);
		GpuMesh_Has_Model(Second_Name(model));
	};
	char name[32];
	for (int i = 0; i < Units.Count(); i++) {
		UnitTypeClass const * const type = (Units[i] != NULL) ? Units[i]->Class : NULL;
		if (type == NULL) {
			continue;
		}
		ask(type->Graphic_Name());
		if (type->WaterVoxel.VoxLib != NULL && VoxelAlt::Format_Part_Name(type->Graphic_Name(), "W", name, sizeof(name))) {
			ask(name);
		}
		if (type->IsToHarvest && Rule->UnloadingHarvester != NULL) {
			ask(Rule->UnloadingHarvester->Graphic_Name());
		}
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		if (Buildings[i] != NULL && Is_Landmine(*Buildings[i])) {
			GpuMesh_Has_Model("LANDMINE");
			continue;
		}
		UnitTypeClass const * const type = (Buildings[i] != NULL) ? Machine_Type(*Buildings[i]) : NULL;
		if (type != NULL) {
			ask(type->Graphic_Name());
		}
	}
	for (int i = 0; i < Aircraft.Count(); i++) {
		if (Aircraft[i] != NULL && Aircraft[i]->Class != NULL) {
			ask(Aircraft[i]->Class->Graphic_Name());
		}
	}
}
