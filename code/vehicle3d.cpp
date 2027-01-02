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

#include "_convert.h"
#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "actionspot.h"
#include "aircraft.h"
#include "airclear.h"
#include "airctype.h"
#include "anim.h"
#include "bgfxbackend.h"
#include "bridge3d.h"
#include "building.h"
#include "building3d.h"
#include "foundryart.h"
#include "foundrylogic.h"
#include "builtype.h"
#include "bullet.h"
#include "carrierwalk.h"
#include "cell.h"
#include "cloak.h"
#include "droppod.h"
#include "edgescenery.h"
#include "airharv.h"
#include "airharvloco.h"
#include "globals.h"
#include "goptions.h"
#include "gpucfx.h"
#include "gpulight.h"
#include "gpumesh.h"
#include "mechprint.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "horde.h"
#include "house.h"
#include "houstype.h"
#include "hullground.h"
#include "index.h"
#include "infantry.h"
#include "infatype.h"
#include "ion.h"
#include "lightcon.h"
#include "lowbridge3d.h"
#include "map.h"
#include "meshclip.h"
#include "meshdeploy.h"
#include "missionpreload.h"
#include "options.h"
#include "renderinterp.h"
#include "rules.h"
#include "scenario.h"
#include "scheme.h"
#include "shaderfx.h"
#include "shapeset.h"
#include "softterrain.h"
#include "taction.h"
#include "taskforc.h"
#include "teamtype.h"
#include "spawner.h"
#include "spritefx.h"
#include "tactical.h"
#include "target.h"
#include "tc_engine_glue.h"
#include "tunnel.h"
#include "unit.h"
#include "unittype.h"
#include "vanim.h"
#include "vanimtype.h"
#include "voxel.h"
#include "voxelalt.h"
#include "walkerwreck.h"
#include "walkfeet.h"
#include "wave.h"
#include "wheel.h"
#include "wildlife.h"
#include "win.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <unordered_set>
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
int const UNEVEN_SHADOW_ROWS = 4;		// On uneven ground a shadow lies on one plane; tested so much nearer, the ground beside that plane does not hide it.
double const FAN_CRASH = 6.0;			// A fan of an aircraft that falls out of the sky, radians a second.
float const HOVER_LIFT = 40.0f;			// Pixels a hovering machine's bob and its water place move it at the most,
float const AIR_LIFT = HOVER_LIFT + AirClear::LIFT_MAX_PX;		// and an aircraft that is drawn clear of a tall building.
int const SHOWN_LATELY = 8;				// Ticks: seen as a model within these, a machine fires from its muzzles and breaks in the pose it had.
int const SHOT_MEMORY = 10 * TICKS_PER_SECOND;	// Longer than any beam's particles or shot's flight.
double const SHOT_SETTLE = 3.0 * CELL_LEPTON;	// A bullet has joined its true path this far from the muzzle, or before,
double const SHOT_SETTLE_SHARE = 0.8;	// with this much of the way to its target behind it.
double const ASIDE_FADES = 0.85;		// Once its target is gone, or back at its place, this much of the way it went over to it is left after each tick.
int const STRUCK_NEAR = (3 * CELL_LEPTON) / 2;	// A shot that ends this close to its target ends on it.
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
	Coord Drawn;					// The same of a walker, whose Last is its place in the game (Note_Walker).
	float RestX = 0.0f;				// Added to DrawPoint (RenderInterp::DrawRestX).
	float RestY = 0.0f;
	float LastYaw = 0.0f;
	float LastPitch = 0.0f;
	unsigned Clock = 0;
	int LastFrame = 0;
	int LastRearm = 0;
	double SinceTick = 0.0;			// Milliseconds since the simulation last advanced,
	double SinceShot = 1.0e6;		// since a gun fired,
	double SinceRail[2] = { 1.0e6, 1.0e6 };		// and since the left and the right railgun did (Note_Railgun), or the Reaper's launchers (Muzzle).
	double EmpFireTime = -10.0;
	bool WasRecoiling = false;
	bool WasIdleWalk = false;
	float IdlePhase = 0.0f;
	GpuMeshPose::DriveMotion Drive;
	GpuMeshPose::MammothWalk Walk;
	GpuMeshPose::ReaperWalk Prowl;
	double Ground[3] = { 0.0, 0.0, 1.0 };	// The ground's upward normal as a body on legs has taken it.
	double Aim = 0.0;				// How far the Reaper's launchers are raised, radians.
	bool Falls = false;				// The Reaper is dying: how it stood when it was hit, and which way it goes down.
	GpuMeshShown Stood;
	float FallHeading = 0.0f;
	float FallPhase = 0.0f;
	float FootGround[4] = {};		// The ground under its feet when they last stood on it, against the machine's height then.
	int StoodZ = 0;

	// Special articulated states (render-only).
	GpuMeshPose::HarvestMotion Harvest;
	float SpecialTime = 0.0f;
	float DropLand = 1.0f;
	float DropDoor = 0.0f;
	float MntkMouth = 1.0f;
	float MntkRamp = 0.0f;
	GpuMeshPose::WalkClock Legs;	// Of a machine on legs.
	GpuMeshPose::TwoFeet Stride;	// The Core Defender's feet,
	GpuMeshPose::CoreDefender::ArmClock Arms;	// and its arms.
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
	float FlightPose = -1.0f;

	// The model as it was last drawn: its muzzles and, should it die, its wreck.
	char Model[16] = {};
	int ShownFrame = 0;
	uint64_t LastMeshPic = ~uint64_t(0);
	GpuMeshShown Shown;
	GpuMeshPose::Mat34 Hull = GpuMeshPose::Mat34::Identity();
	bool Tipped = false;				// By uneven ground (HullGround::Stand).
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
	Coord Twin;						// The other rail of a pair, against Start.
	bool HasTwin = false;
};

struct ShotShift
{
	void const * Owner = nullptr;	// Only compared: the number may have gone to another object.
	int Fired = 0;
	Coord Start, Shift;
	double End = 0.0;				// Leptons from the start at which nothing of the shift is left.
	double Left = 1.0;

	// A target that is drawn beside its place (RenderInterp::Aside_Of): the shot goes over to it on its way.
	Coord Aside;
	double Far = 0.0;				// The way it had before it when that began, leptons,
	double Gone = 0.0;				// and the share of it that is behind it.

	int Tick = -1;					// The last one it was followed in.
	Coord Was, Is;					// How far from its true place it was drawn in the tick before, and is.
};

std::vector<BeamShift> _BeamShifts;
std::unordered_map<int, ShotShift> _ShotShifts;
std::unordered_map<int, ShotShift> _FlashShifts;
std::unordered_map<int, ShotShift> _WaveShifts;
std::unordered_map<int, ShotShift> _StruckShifts;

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

// Presentation-only per-transport rear door, boarding ghost, and exit step-out pools (fixed-size, integer-ID keyed).
constexpr float TRANSPORT_GHOST_DURATION_S = 0.28f;
constexpr float TRANSPORT_EXIT_DURATION_S = 0.20f;

struct TransportDoorEntry
{
	bool Used = false;
	int TransportId = -1;
	int UnitTypeId = -1;
	Coord LastCoord = Coord(0, 0, 0);
	double LastTriggerTimeS = -10.0;
	GpuMeshPose::TransportDoorMotion Motion;
};

struct TransportGhostEntry
{
	bool Used = false;
	int TransportId = -1;
	int UnitTypeId = -1;
	int PassengerId = -1;
	int TriggerFrame = -1;
	unsigned Seed = 0u;
	double StartTimeS = 0.0;
	Coord StartWorld = Coord(0, 0, 0);
	float LateralMeshY = 0.0f;
	float Color[3] = { 0.72f, 0.62f, 0.26f };
	float Accent[3] = { 0.90f, 0.80f, 0.42f };
	float HeightScale = 1.0f;
	float WidthScale = 1.0f;
	bool IsCyborg = false;
	bool IsQuadruped = false;
};

struct TransportExitEntry
{
	bool Used = false;
	int InfantryId = -1;
	int InfTypeId = -1;
	int TransportId = -1;
	int TransportTypeId = -1;
	int TriggerFrame = -1;
	double StartTimeS = 0.0;
	Coord DoorWorld = Coord(0, 0, 0);
};

TransportDoorEntry _TransportDoors[Vehicle3D::MAX_TRANSPORT_DOORS];
TransportGhostEntry _TransportGhosts[Vehicle3D::MAX_TRANSPORT_GHOSTS];
TransportExitEntry _TransportExits[Vehicle3D::MAX_TRANSPORT_EXITS];
int _TransportGhostHead = 0;
int _TransportExitHead = 0;
double _TransportLastTimeS = -1.0;
int _TransportLastFrame = -1;
unsigned _TransportSessionSerial = 0u;
uint64_t _TransportSyncPic = 0u;
bool _TransportSyncDirty = true;

void Clear_Transport_Pools(void)
{
	for (TransportDoorEntry & d : _TransportDoors) {
		d = TransportDoorEntry();
	}
	for (TransportGhostEntry & g : _TransportGhosts) {
		g = TransportGhostEntry();
	}
	for (TransportExitEntry & e : _TransportExits) {
		e = TransportExitEntry();
	}
	_TransportGhostHead = 0;
	_TransportExitHead = 0;
	_TransportLastTimeS = -1.0;
	_TransportLastFrame = -1;
	_TransportSyncPic = 0u;
	_TransportSyncDirty = true;
}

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

ObjectClass const * Target_Of(BulletClass const & bullet)
{
	return((bullet.TarCom != NULL) ? bullet.TarCom->As_ObjectClass() : NULL);
}

// A shot in this tick, with how far from its true path it is drawn; null for one that keeps to it.
ShotShift * Follow(BulletClass const & bullet)
{
	Coord const nothing(0, 0, 0);
	ShotShift * shot = Recall(_ShotShifts, bullet.ID, &bullet);
	if (shot != nullptr && shot->Tick == Frame) {
		return(shot);
	}
	Coord const at = bullet.PositionCoord;
	ObjectClass const * const target = Target_Of(bullet);
	Coord const aside = RenderInterp::Aside_Of(target);
	if (shot == nullptr) {
		if (aside == nothing) {
			return(nullptr);
		}
		shot = &Remember(_ShotShifts, bullet.ID, &bullet);
		shot->Start = at;
	}
	// A homing shot may come back past its start: what is gone of the shift stays gone.
	shot->Left = std::min(shot->Left, double(GpuMeshPose::Shift_Left(Length(at - shot->Start), shot->End)));
	if (aside != nothing) {
		double const far_off = Length(target->Target_Coord() - at);
		if (shot->Far <= 0.0) {
			shot->Far = std::max(far_off, 1.0);
		}
		shot->Gone = std::clamp(1.0 - far_off / shot->Far, shot->Gone, 1.0);
		shot->Aside = aside;
		shot->Fired = Frame;
	} else {
		shot->Aside = Share(shot->Aside, ASIDE_FADES);
	}
	Coord const is = Share(shot->Shift, shot->Left) + Share(shot->Aside, shot->Gone);
	shot->Was = (shot->Tick >= 0) ? shot->Is : is;
	shot->Is = is;
	shot->Tick = Frame;
	return(shot);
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
	return(Vehicle3D::Enabled());
}

struct VoxelAnimModelCache
{
	enum Status : uint8_t
	{
		PENDING = 0,
		RESOLVED_INI = 1,
		RESOLVED_STEM = 2,
		MISSING = 3
	};
	Status State = PENDING;
	char Ini[32] = {};
	char Stem[32] = {};
};

std::unordered_map<std::string, VoxelAnimModelCache> _VoxelAnimModels;

void Extract_Model_Stem(char const * raw, char (&out)[32])
{
	out[0] = '\0';
	if (raw == nullptr || raw[0] == '\0') {
		return;
	}
	char const * start = raw;
	for (char const * p = raw; *p != '\0'; ++p) {
		if (*p == '\\' || *p == '/') {
			start = p + 1;
		}
	}
	size_t n = 0;
	for (char const * p = start; *p != '\0' && *p != '.' && n + 1 < sizeof(out); ++p) {
		unsigned char const c = static_cast<unsigned char>(*p);
		if (std::isalnum(c) || c == '_') {
			out[n++] = static_cast<char>(std::toupper(c));
		} else {
			break;
		}
	}
	out[n] = '\0';
}

// Resolves HD\Vehicles\<Class->IniName>.TSM first, falling back to <VXL_STEM>.TSM once settled, and caches negative lookups.
char const * Resolve_Voxel_Anim_Model(VoxelAnimTypeClass const & type, bool & out_used_fallback)
{
	out_used_fallback = false;
	if (!GpuMesh_Available()) {
		return(nullptr);
	}
	char ini[32];
	char stem[32];
	Extract_Model_Stem(type.IniName, ini);
	Extract_Model_Stem((type.Voxel.VoxLib != NULL) ? type.Voxel.VoxLib->Get_Source_Name() : nullptr, stem);
	if (stem[0] == '\0' || std::strcmp(stem, ini) == 0) {
		char graphic[32];
		Extract_Model_Stem(type.Graphic_Name(), graphic);
		if (graphic[0] != '\0' && std::strcmp(graphic, ini) != 0) {
			std::strcpy(stem, graphic);
		} else if (std::strcmp(stem, ini) == 0) {
			stem[0] = '\0';
		}
	}
	if (ini[0] == '\0' && stem[0] == '\0') {
		return(nullptr);
	}

	if (_VoxelAnimModels.size() > 1024) {
		_VoxelAnimModels.clear();
	}
	std::string key(ini);
	if (stem[0] != '\0') {
		key.push_back('|');
		key.append(stem);
	}
	auto it = _VoxelAnimModels.find(key);
	if (it == _VoxelAnimModels.end()) {
		VoxelAnimModelCache fresh;
		std::strcpy(fresh.Ini, ini);
		std::strcpy(fresh.Stem, stem);
		it = _VoxelAnimModels.emplace(std::move(key), fresh).first;
	}
	VoxelAnimModelCache & entry = it->second;

	if (entry.State == VoxelAnimModelCache::MISSING) {
		return(nullptr);
	}
	if (entry.State == VoxelAnimModelCache::RESOLVED_INI) {
		return(GpuMesh_Has_Model(entry.Ini) ? entry.Ini : nullptr);
	}
	if (entry.State == VoxelAnimModelCache::RESOLVED_STEM) {
		out_used_fallback = true;
		return(GpuMesh_Has_Model(entry.Stem) ? entry.Stem : nullptr);
	}

	if (entry.Ini[0] != '\0') {
		if (GpuMesh_Has_Model(entry.Ini)) {
			if (GpuMesh_Rig(entry.Ini) == GpuMeshPose::RIG_VEHICLE) {
				entry.State = VoxelAnimModelCache::RESOLVED_INI;
				return(entry.Ini);
			}
		} else if (!GpuMesh_Settled(entry.Ini)) {
			return(nullptr);
		}
	}
	if (entry.Stem[0] != '\0') {
		if (GpuMesh_Has_Model(entry.Stem)) {
			if (GpuMesh_Rig(entry.Stem) == GpuMeshPose::RIG_VEHICLE) {
				entry.State = VoxelAnimModelCache::RESOLVED_STEM;
				out_used_fallback = true;
				return(entry.Stem);
			}
		} else if (!GpuMesh_Settled(entry.Stem)) {
			return(nullptr);
		}
	}

	entry.State = VoxelAnimModelCache::MISSING;
	return(nullptr);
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

// What the object was actually submitted as on the current GpuMesh_Picture(); NULL if culled, paused off-view, or not drawn this picture.
MachineState const * Shown_This_Picture(TechnoClass const & object)
{
	auto const found = _Machines.find(object.ID);
	if (found == _Machines.end() || found->second.Owner != &object || found->second.Shown.NodeCount == 0) {
		return(NULL);
	}
	return((found->second.LastMeshPic == uint64_t(GpuMesh_Picture())) ? &found->second : NULL);
}

// Same as Shown_Lately, for what asks no more than which model it was.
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

bool Is_Eligible_Ground_Transport(UnitClass const & transport)
{
	if (transport.Class == NULL || transport.Class->Max_Passengers() <= 0 || transport.Class->IsTrain) {
		return(false);
	}
	char const * const graphic = transport.Class->Graphic_Name();
	if (graphic == nullptr || graphic[0] == '\0') {
		return(false);
	}
	if (GpuMeshPose::Find_Transport_Door(graphic) != nullptr) {
		return(true);
	}
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(graphic);
	if (parts != nullptr && parts->HasTransportDoor) {
		return(true);
	}
	// Exclude civilian cars, buses, and RVs without a rigged rear door node so only military ground transports drop rear steel ramps.
	if (_stricmp(graphic, "CAR") == 0 || _stricmp(graphic, "PICK") == 0
		|| _stricmp(graphic, "BUS") == 0 || _stricmp(graphic, "WINI") == 0
		|| _stricmp(graphic, "TRUCKA") == 0 || _stricmp(graphic, "TRUCKB") == 0) {
		return(false);
	}
	return(true);
}

bool Is_Quadruped_Or_Animal_Infantry(InfantryClass const & inf)
{
	if (inf.Class == NULL) {
		return(false);
	}
	return(inf.Class->IsDoggie
		|| inf.Class->HabitatTerms.IsLocked
		|| inf.Class->WildTraits.Behavior != WildRules::BEHAVIOR_NONE);
}

// Matches shaderfx.cpp's Visible(Coord) predicate so transport rear-door offsets, ghosts, and lights never leak across shroud or fog.
bool Coord_Visible_To_Player(Coord const & c)
{
	if (TacticalMap == nullptr) {
		return(false);
	}
	Cell const cell = c.As_Cell();
	if (!Map.In_Radar(cell)) {
		return(false);
	}
	if (Debug_Map || Debug_Unshroud) {
		return(true);
	}
	if (MainWindow != NULL) {
		if ((!Map.In_Local_Radar(cell, true) && !EdgeScenery::Shows(cell)) || Map.Is_Shrouded_Apparent(c)) {
			return(false);
		}
	}
	if (Scen != NULL && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(c)) {
		return(false);
	}
	return(true);
}

bool Transport_Visible_To_Player(UnitClass const & unit)
{
	if (!unit.IsActive || unit.IsInLimbo || unit.Strength <= 0 || unit.IsSinking) {
		return(false);
	}
	if (unit.CurrentTube >= 0 || unit.HeightAGL < 0 || unit.In_Which_Layer() == LAYER_UNDERGROUND) {
		return(false);
	}
	TunnelLocomotionClass const * const tunnel = dynamic_cast<TunnelLocomotionClass const *>(unit.Locomotion.GetInterfacePtr());
	if (tunnel != nullptr && tunnel->Is_Burrowing()) {
		return(false);
	}
	if (unit.Visual_Character() == VISUAL_HIDDEN || Wildlife::Is_Hidden(&unit)) {
		return(false);
	}
	Coord const center = unit.Center_Coord();
	if (!Coord_Visible_To_Player(center)) {
		return(false);
	}
	Coord drawn = center;
	if (RenderInterp::Lerp(&unit, drawn) && !Coord_Visible_To_Player(drawn)) {
		return(false);
	}
	return(true);
}

UnitClass const * Find_Live_Transport_By_Id(int id, int expected_type_id)
{
	if (id < 0) {
		return(nullptr);
	}
	AbstractClass const * const raw = TargetTracker[id];
	if (raw == nullptr || raw->Fetch_RTTI() != RTTI_UNIT || raw->Fetch_ID() != id) {
		return(nullptr);
	}
	UnitClass const * const u = static_cast<UnitClass const *>(raw);
	if (!u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->Class == NULL) {
		return(nullptr);
	}
	if (expected_type_id >= 0 && u->Class->HeapID != expected_type_id) {
		return(nullptr);
	}
	return(u);
}

bool Is_Transport_Moving(UnitClass const & unit)
{
	if (unit.Locomotion != NULL && unit.Locomotion->Is_Moving() != 0) {
		return(true);
	}
	return(double(unit.Speed) > 0.02);
}

void Resolve_Transport_Model_Name(UnitClass const & unit, char (&out_name)[32])
{
	out_name[0] = '\0';
	if (unit.Class == NULL) {
		return;
	}
	MachineState const * const state = Shown_Lately(unit, SHOWN_LATELY);
	if (state != NULL && state->Model[0] != '\0') {
		std::strncpy(out_name, state->Model, sizeof(out_name) - 1);
		out_name[sizeof(out_name) - 1] = '\0';
		return;
	}
	char const * base = unit.Class->Graphic_Name();
	char water_name[32];
	bool const on_water = !unit.IsOnBridge && unit.HeightAGL == 0
		&& Map.Is_Valid(unit.Get_Coord().As_Cell()) && Map[unit.Get_Coord().As_Cell()].Land_Type() == LAND_WATER;
	if (on_water && unit.Class->IsWaterAlt
		&& VoxelAlt::Format_Part_Name(base, "W", water_name, sizeof(water_name))
		&& (unit.Class->WaterVoxel.VoxLib != NULL || GpuMesh_Has_Model(water_name))) {
		base = water_name;
	}
	char const * const looked = Vehicle3D::Look(unit, base);
	std::strncpy(out_name, (looked != nullptr) ? looked : base, sizeof(out_name) - 1);
	out_name[sizeof(out_name) - 1] = '\0';
}

GpuMeshPose::TransportDoorPlace Resolve_Transport_Door_Place(char const * model, GpuMeshPose::VehicleParts const * parts)
{
	if (GpuMeshPose::TransportDoorPlace const * const row = GpuMeshPose::Find_Transport_Door(model)) {
		return(*row);
	}
	GpuMeshPose::TransportDoorPlace fallback = { "", -18.0f, 4.0f, 3.6f, 12.6f, 0.0f, 0.0f, false };
	if (parts != nullptr && parts->HasContact) {
		fallback.HingeX = std::min(parts->ContactRearX - 3.5f, -12.0f);
		float const span = 0.5f * std::fabs(parts->ContactLeftY - parts->ContactRightY);
		if (span > 2.5f) {
			fallback.HalfWidth = std::clamp(span * 0.52f, 3.2f, 6.2f);
		}
		fallback.GroundZ = parts->Low;
		fallback.HingeZ = parts->Low + 3.4f;
		fallback.TopZ = parts->Low + 12.4f;
	}
	return(fallback);
}

void Resolve_Transport_Pose(UnitClass const & unit, Coord & out_world, GpuMeshPose::Mat34 & out_hull, float & out_lift_px, GpuMeshPose::TransportDoorPlace & out_place)
{
	char model[32];
	Resolve_Transport_Model_Name(unit, model);
	GpuMeshPose::VehicleParts const * const parts = (model[0] != '\0') ? GpuMesh_Vehicle_Parts(model) : nullptr;
	out_place = Resolve_Transport_Door_Place(model, parts);
	MachineState const * const state = Shown_Lately(unit, 2);
	if (state != NULL) {
		out_world = state->Last;
		out_hull = state->Hull;
		out_lift_px = state->Lift;
		return;
	}
	out_world = unit.Center_Coord();
	RenderInterp::Lerp(&unit, out_world);
	out_hull = GpuMeshPose::Mat34::RotZ(float(VoxelFacing::Exact_Radian(unit.PrimaryFacing.Current())));
	out_lift_px = 0.0f;
}

void Sync_And_Advance_Transport_Pools(double now_s)
{
	unsigned const serial = ShaderFX::Session_Serial();
	if (_TransportSessionSerial != serial
		|| (_TransportLastFrame >= 0 && Frame < _TransportLastFrame)
		|| (_TransportLastTimeS >= 0.0 && now_s < _TransportLastTimeS - 0.001)) {
		Clear_Transport_Pools();
		_TransportSessionSerial = serial;
	}
	uint64_t const pic = uint64_t(GpuMesh_Picture());
	if (!_TransportSyncDirty && pic == _TransportSyncPic && Frame == _TransportLastFrame) {
		return;
	}
	_TransportSyncPic = pic;
	_TransportSyncDirty = false;
	_TransportLastFrame = Frame;

	double const raw_dt_s = (_TransportLastTimeS >= 0.0) ? std::max(0.0, now_s - _TransportLastTimeS) : 0.0;
	_TransportLastTimeS = now_s;
	if (raw_dt_s > 5.0) {
		for (TransportDoorEntry & d : _TransportDoors) {
			d = TransportDoorEntry();
		}
		for (TransportGhostEntry & g : _TransportGhosts) {
			g = TransportGhostEntry();
		}
		for (TransportExitEntry & e : _TransportExits) {
			e = TransportExitEntry();
		}
		return;
	}
	float const dt_s = float(raw_dt_s);

	for (TransportDoorEntry & d : _TransportDoors) {
		if (!d.Used) {
			continue;
		}
		UnitClass const * const live = Find_Live_Transport_By_Id(d.TransportId, d.UnitTypeId);
		if (live == nullptr) {
			d.Used = false;
			continue;
		}
		Coord const cur = live->Center_Coord();
		if (std::max(std::abs(cur.X - d.LastCoord.X), std::abs(cur.Y - d.LastCoord.Y)) > 4 * CELL_LEPTON_W) {
			d.Used = false;
			continue;
		}
		d.LastCoord = cur;
		if (dt_s > 0.0f) {
			d.Motion.Advance(dt_s, Is_Transport_Moving(*live));
		}
		if (!d.Motion.Active()) {
			d.Used = false;
		}
	}

	for (TransportGhostEntry & g : _TransportGhosts) {
		if (!g.Used) {
			continue;
		}
		if (now_s - g.StartTimeS >= double(TRANSPORT_GHOST_DURATION_S) || now_s < g.StartTimeS - 0.001) {
			g.Used = false;
			continue;
		}
		if (Find_Live_Transport_By_Id(g.TransportId, g.UnitTypeId) == nullptr) {
			g.Used = false;
		}
	}

	for (TransportExitEntry & e : _TransportExits) {
		if (!e.Used) {
			continue;
		}
		if (now_s - e.StartTimeS >= double(TRANSPORT_EXIT_DURATION_S) || now_s < e.StartTimeS - 0.001) {
			e.Used = false;
			continue;
		}
		if (Find_Live_Transport_By_Id(e.TransportId, e.TransportTypeId) == nullptr) {
			e.Used = false;
		}
	}
}

TransportDoorEntry * Trigger_Transport_Door(UnitClass const & transport, double now_s)
{
	Sync_And_Advance_Transport_Pools(now_s);
	int const id = transport.ID;
	int const type_id = (transport.Class != NULL) ? transport.Class->HeapID : -1;
	int free_slot = -1;
	int oldest_slot = 0;
	double oldest_time = 1.0e30;
	for (int i = 0; i < Vehicle3D::MAX_TRANSPORT_DOORS; ++i) {
		TransportDoorEntry & d = _TransportDoors[i];
		if (d.Used && d.TransportId == id && d.UnitTypeId == type_id) {
			d.LastCoord = transport.Center_Coord();
			d.LastTriggerTimeS = now_s;
			d.Motion.Trigger();
			return(&d);
		}
		if (!d.Used && free_slot < 0) {
			free_slot = i;
		}
		if (d.Used && d.LastTriggerTimeS < oldest_time) {
			oldest_time = d.LastTriggerTimeS;
			oldest_slot = i;
		}
	}
	int const slot = (free_slot >= 0) ? free_slot : oldest_slot;
	TransportDoorEntry & d = _TransportDoors[slot];
	d = TransportDoorEntry();
	d.Used = true;
	d.TransportId = id;
	d.UnitTypeId = type_id;
	d.LastCoord = transport.Center_Coord();
	d.LastTriggerTimeS = now_s;
	d.Motion.Trigger();
	return(&d);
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

// Where a machine is drawn this tick: beside its place while it rolls round instead of turning on the spot (driveturn.h).
Coord Stands_At(TechnoClass const & object)
{
	Coord place = object.Render_Coord();
	unsigned short heading = 0;
	RenderInterp::Rolled_Aside(&object, place, heading);
	return(place);
}

// The same of a machine the view was not at, as it was modelled: what it fired may still hang in the air when the view gets there.
bool Muzzle_Out_Of_Sight(TechnoClass const & object, bool railgun, int slot, int burst, Coord & muzzle)
{
	if (object.RTTI == RTTI_BUILDING || object.RTTI == RTTI_INFANTRY || object.TClass == NULL) {
		return(false);
	}
	int count = 0;
	int parents[GpuMeshPose::RIG_NODES_MAX];
	float pivots[GpuMeshPose::RIG_NODES_MAX][3];
	char const * names[GpuMeshPose::RIG_NODES_MAX];
	char const * const first = object.TClass->Graphic_Name();
	if (first == nullptr || !GpuMesh_Node_List(first, count, parents, pivots, names)) {
		return(false);		// Not loaded, and this alone is no reason to.
	}
	char const * const model = Vehicle3D::Look(object, first);
	GpuMeshPose::MuzzlePlace const * const place = GpuMeshPose::Find_Muzzle(model, railgun, slot);
	if (place == nullptr || !GpuMesh_Node_List(model, count, parents, pivots, names)) {
		return(false);
	}
	auto const find = [&names, count](char const * name) {
		int node = 0;
		while (node < count && std::strcmp(names[node], name) != 0) {
			node++;
		}
		return((node < count) ? node : -1);
	};
	unsigned shot = 0;
	int const side = GpuMeshPose::Muzzle_Side(*place, burst, 0u, shot);
	int const node = find(place->Node[side & 1]);
	if (node < 0) {
		return(false);
	}
	float local[3];
	GpuMeshPose::Muzzle_Point(*place, side, shot, local);
	float const yaw = float(VoxelFacing::Exact_Radian(object.PrimaryFacing.Current()));
	float const turret = float(VoxelFacing::Exact_Radian(object.SecondaryFacing.Current())) - yaw;
	float at[3];
	GpuMeshPose::Standing_Point(node, find("turret"), parents, pivots, yaw, turret, local, at);
	muzzle = World_Place(Stands_At(object), at[0], at[1], at[2]);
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
	// On end its length does not say where it points.
	float yaw = at.Digging ? std::atan2(-at.Hull[0].Y, at.Hull[1].Y) : std::atan2(at.Hull[1].X, at.Hull[0].X);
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
	if (std::strncmp(at.Model, "TDMLRS", 6) == 0 || std::strncmp(at.Model, "HVR", 3) == 0) {
		if (!state.PitchInit) {
			state.EasedPitch = at.BarrelPitch;
			state.PitchInit = true;
		} else {
			float const max_step = 45.0f * float(M_PI / 180.0) * float(ms / 1000.0);
			state.EasedPitch += std::clamp(at.BarrelPitch - state.EasedPitch, -max_step, max_step);
		}
	}

	if (at.FlightPose >= 0.0f) {
		state.FlightPose = (state.FlightPose < 0.0f) ? at.FlightPose : AirHarv::Flight_Pose_Step(state.FlightPose, at.FlightPose, float(ms / 1000.0));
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
		state.MntkMouth = std::min(state.MntkMouth, 1.0f - std::fabs(at.Tilt));		// The earth shuts it.
		float const target_ramp = (object.CurrentMission == MISSION_UNLOAD) ? 1.0f : 0.0f;
		float const ramp_step = float(ms / 1000.0);
		state.MntkRamp += std::clamp(target_ramp - state.MntkRamp, -ramp_step, ramp_step);
	}
	// Repair Vehicle articulated crane arm.
	if (parts != nullptr && GpuMesh_Node(at.Model, "boom") >= 0 && GpuMesh_Node(at.Model, "lamp") >= 0) {
		GpuMeshPose::RepairArm::State & rs = state.Repair;
		float const dt_s = float(ms / 1000.0);
		TechnoClass const * const patient = dynamic_cast<TechnoClass const *>(object.TarCom);
		bool const valid_patient = patient != NULL && patient->IsActive && !patient->IsInLimbo && patient->Strength > 0
			&& (patient->RTTI == RTTI_UNIT || patient->RTTI == RTTI_INFANTRY || patient->RTTI == RTTI_AIRCRAFT)
			&& object.Can_Heal_Target(patient, 0)
			&& patient->HealthRatio < Rule->ConditionGreen;
		bool const moving = object.Locomotion != NULL && object.Locomotion->Is_Moving() != 0;
		bool const has_patient = valid_patient && !moving
			&& (state.SinceShot < 4000.0 || object.In_Range(object.TarCom, 0));
		bool const approaching = valid_patient && moving && object.Distance(patient) <= 3 * CELL_LEPTON;

		float pat_x = 25.0f;
		float pat_y = 0.0f;
		float pat_rel_yaw = 0.0f;
		float pat_dz = 0.0f;
		float fallback_radius = 12.0f;
		float fallback_height = 10.0f;
		GpuMeshPose::RepairArm::SurfaceGrid const * pat_surface = nullptr;

		if (has_patient || approaching) {
			Coord pat = patient->Center_Coord();
			RenderInterp::Lerp(patient, pat);
			double const wx = double(pat.X - drawn.X) * LEPTON_TO_MESH;
			double const wy = -double(pat.Y - drawn.Y) * LEPTON_TO_MESH;
			double const cy = std::cos(double(yaw));
			double const sy = std::sin(double(yaw));
			pat_x = float(cy * wx + sy * wy);
			pat_y = float(-sy * wx + cy * wy);
			rs.Bearing = float(std::atan2(pat_y, pat_x) * (180.0 / M_PI));

			MachineState const * const pat_st = Model_Lately(*patient, SHOWN_LATELY);
			float pat_yaw = float(VoxelFacing::Exact_Radian(patient->PrimaryFacing.Current()));
			float hover_dz = 0.0f;
			if (pat_st != nullptr && pat_st->Model[0] != '\0') {
				pat_surface = GpuMesh_Surface(pat_st->Model);
				pat_yaw = pat_st->LastYaw;
				hover_dz = (pat_st->Lift - state.Lift) / GpuMeshPose::SIN_60;
			} else if (patient->TClass != NULL) {
				char const * const raw = patient->TClass->Graphic_Name();
				if (raw != nullptr && raw[0] != '\0') {
					char const * const looked = Vehicle3D::Look(*patient, raw);
					pat_surface = GpuMesh_Surface((looked != nullptr) ? looked : raw);
				}
			}
			pat_rel_yaw = float(std::remainder(double(pat_yaw - yaw), 2.0 * M_PI));
			pat_dz = float(double(pat.Z - drawn.Z) * LEPTON_TO_MESH) + hover_dz;
			fallback_radius = (patient->RTTI == RTTI_INFANTRY) ? 4.0f : 12.0f;
			fallback_height = (patient->RTTI == RTTI_INFANTRY) ? 5.0f : 10.0f;
			if (rs.PatientId != patient->ID) {
				rs.PatientId = patient->ID;
				rs.Time = 0.0f;
			}
		}

		float goal[GpuMeshPose::RepairArm::J_COUNT] = {};
		if (has_patient) {
			GpuMeshPose::RepairArm::ContactTarget const contact = GpuMeshPose::RepairArm::Resolve_Surface_Contact(
				pat_x, pat_y, pat_rel_yaw, pat_dz, pat_surface, fallback_radius, fallback_height, rs.Time);
			rs.TargetX = contact.X;
			rs.TargetY = contact.Y;
			rs.TargetZ = contact.Z;
			rs.ShortGap = contact.ShortGap;
			rs.Touching = contact.Touching;
			rs.HasTargetPoint = true;
			rs.Active = true;
			rs.Approaching = false;

			float const aim_turn = float(std::atan2(contact.Y, contact.X - GpuMeshPose::RepairArm::FOOT[0]) * (180.0 / M_PI));
			if (rs.Joints[GpuMeshPose::RepairArm::J_LIFT] > 0.75f
				&& std::fabs(GpuMeshPose::Special_WrapD(aim_turn - rs.Joints[GpuMeshPose::RepairArm::J_TURN])) < 25.0f) {
				rs.Work = std::max(rs.Work, 0.42f);
			}
			float const rate = GpuMeshPose::RepairArm::Cycle_Seconds(rs.Bearing);
			rs.Work = std::clamp(rs.Work + dt_s / std::max(rate, 0.35f), 0.0f, 1.0f);
			GpuMeshPose::RepairArm::Compute_Contact_Joints(rs.Work, contact, rs.Time, goal, &rs.ShortGap);
			rs.Touching = rs.ShortGap < 2.0f;
			GpuMeshPose::RepairArm::Follow(rs.Joints, rs.Speed, goal, dt_s);
			if (rs.Work >= 1.0f && (rs.Time > 0.0f || GpuMeshPose::RepairArm::Arrived(rs.Joints, goal))) {
				rs.Time += dt_s;
			}
		} else if (approaching) {
			rs.Active = false;
			rs.Approaching = true;
			rs.Touching = false;
			rs.Work = std::max(0.0f, rs.Work - dt_s / 0.7f);
			rs.Time = 0.0f;
			GpuMeshPose::RepairArm::Compute_Ready_Joints(pat_x, pat_y, goal);
			GpuMeshPose::RepairArm::Follow(rs.Joints, rs.Speed, goal, dt_s);
		} else {
			rs.Active = false;
			rs.Approaching = false;
			rs.Touching = false;
			float const rate = GpuMeshPose::RepairArm::Cycle_Seconds(rs.Bearing);
			rs.Work = std::clamp(rs.Work - dt_s / std::max(rate, 0.4f), 0.0f, 1.0f);
			if (rs.Work < 0.85f) {
				rs.Time = 0.0f;
			}
			if (rs.Work <= 0.0f) {
				rs.PatientId = -1;
			}
			if (rs.HasTargetPoint) {
				GpuMeshPose::RepairArm::ContactTarget const last_target = { rs.TargetX, rs.TargetY, rs.TargetZ, rs.ShortGap, false };
				GpuMeshPose::RepairArm::Compute_Contact_Joints(rs.Work, last_target, rs.Time, goal);
			} else {
				GpuMeshPose::RepairArm::Compute_Joints(rs.Work, rs.Bearing, rs.Reach, rs.Height, rs.Time, goal);
			}
			GpuMeshPose::RepairArm::Follow(rs.Joints, rs.Speed, goal, dt_s);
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
			if (at.Digging) {
				forward += dz * double(at.Hull[2].X);		// Its tracks pull it down through the earth and push it up.
			}
		}
		state.Drive.Advance(forward, at.Carried ? 0.0 : turned, ms, parts->Wheelbase, Fan_Speed(object, parts), parts->Blades);
		state.Drive.Hold_Belts(*parts, forward, at.Carried ? 0.0 : turned);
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
		double const game = RenderInterp::Game_Seconds();
		double const ticks = state.Legs.Begun ? std::clamp((game - state.Legs.Game) * double(TICKS_PER_SECOND), 0.0, 30.0) : 0.0;
		double const legs_ms = state.Legs.Step(clock, game);
		GpuMeshPose::WalkMotion motion;
		RenderInterp::Stride_Motion(&object, motion);
		bool const in_tube = object.CurrentTube >= 0;
		if (in_tube && ((object.Locomotion != NULL && object.Locomotion->Is_Moving()) || motion.March > 0.01)) {
			motion.Under = true;
		}
		if (Vehicle3D::Is_Reaper(at.Model)) {
			GpuMeshPose::ReaperHold hold = (object.StunDuration > 0) ? GpuMeshPose::REAPER_LIMP : GpuMeshPose::REAPER_STANDS;
			if (at.Carried || (at.Leaps && at.Air < 1.0f)) {
				hold = GpuMeshPose::REAPER_HANGS;
			} else if (at.Air > 0.5f) {
				hold = GpuMeshPose::REAPER_LEAPS;		// A moment longer than it flies: it comes to rest on its feet.
			}
			state.Prowl.Advance(pivots, x, y, double(yaw), legs_ms, on_spot, hold, state.Ground[2], motion.Hold());
			state.Aim += (Launcher_Rise(object) - state.Aim) * (1.0 - std::exp(-ms / AIM_EASE_MS));
		} else if (Vehicle3D::Is_Defender(at.Model)) {
			motion.IdleWalk = at.IdleWalk;
			motion.IdlePhase = double(at.IdlePhase);
			if (!state.Stride.Started()) {
				state.Stride.Phase = double(unsigned(object.ID) * 2654435761u >> 8 & 0xFFFFu) / 65536.0;		// Where it is in its walk if it comes into view walking.
			}
			double const stands = in_tube ? double(drawn.Z) : (double(drawn.Z) + HullGround::Lift(object, drawn));
			state.Stride.Advance(GpuMeshPose::CoreDefender::Walk_Gear(), motion, x, y, stands * LEPTON_TO_MESH, double(yaw), legs_ms, at.Carried,
				[&object, stands, in_tube](double fx, double fy) { return(in_tube ? (stands * LEPTON_TO_MESH) : Vehicle3D::Foot_Height(object.IsOnBridge, fx, fy, stands)); });
			state.Arms.Advance((object.RTTI == RTTI_UNIT) ? static_cast<UnitClass const &>(object).FiringSyncDelay : -1, RenderInterp::Behind(), ticks);
		} else {
			state.Walk.Advance(pivots, x, y, double(yaw), legs_ms, on_spot, at.Carried, motion.Hold());
		}
		double const share = 1.0 - std::exp(-ms / SLOPE_EASE_MS);
		double const up[3] = { at.Shadow[0].Z, at.Shadow[1].Z, at.Shadow[2].Z };
		bool const aloft = at.Carried || at.Leaps || in_tube;
		for (int k = 0; k < 3; ++k) {
			state.Ground[k] += ((aloft ? ((k == 2) ? 1.0 : 0.0) : up[k]) - state.Ground[k]) * share;
		}
	}
	return(state);
}

bool Is_Landmine(BuildingClass const & building)
{
	return(building.Class != NULL && building.Class->IsLandmine
		&& (_stricmp(building.Class->Graphic_Name(), "LANDMINE") == 0 || _stricmp(building.Class->IniName, "LANDMINE") == 0));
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
	Set_Mesh_Clip(inst, TacticalRect);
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
	inst.OnModel = Map.In_Radar(at.As_Cell()) && Bridge3D::Road_Is_Model(Map[at.As_Cell()], ground.Z > Map.Get_Height_GL(at));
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

// A machine on legs as it lies this long after the hit; at is where the nodes' origin is, over this ground.
void Pose_Fallen(char const * name, GpuMeshPose::Mat34 const * stood, int count, float heading, float phase, float seconds, WreckGround const & ground, Coord const & at,
	GpuMeshPose::Mat34 * out)
{
	WalkerWreck::Fall fall;
	fall.Heading = heading;
	fall.Phase = phase;
	std::copy(ground.Up, ground.Up + 3, fall.Up);
	fall.Over = float(double(at.Z - ground.Z) * LEPTON_TO_MESH);
	WalkerWreck::Pose(WalkerWreck::Plan_Of(GpuMesh_Rig(name), count, GpuMesh_Pivots(name)), stood, count, fall, seconds,
		[name](GpuMeshPose::Mat34 const * nodes, unsigned which, float const * up, float & low, float & high) { GpuMesh_Extent(name, nodes, which, up, low, high); }, out);
}

/*
 * Which way a machine on legs goes down: to this side, or to the other one when a cliff, a bridge's edge or a building is there and
 * not on the other.
 */
float Fall_Heading(WalkerWreck::Plan const & plan, GpuMeshPose::Mat34 const * stood, Coord const & at, bool bridge, float side, float lean)
{
	int const STEP_MOST = 60;		// Leptons the ground may lie off the plane it stands on.
	WreckGround const ground = Ground_Under(at, bridge, false);
	auto const room = [&](float heading) {
		int const REACH = (3 * CELL_LEPTON_W) / 4;
		Coord const to(at.X + int(std::lround(std::cos(heading) * REACH)), at.Y - int(std::lround(std::sin(heading) * REACH)), at.Z);
		if (!Map.Is_Valid(to.As_Cell()) || Map[to.As_Cell()].Cell_Building() != NULL) {
			return(false);
		}
		int z = Map.Get_Height_GL(to);
		if (bridge) {
			if (!Map[to.As_Cell()].IsUnderBridge) {
				return(false);
			}
			z += BRIDGE_LEPTON_HEIGHT;
		}
		double const plane = double(ground.Z) - (double(ground.Up[0]) * double(to.X - at.X) - double(ground.Up[1]) * double(to.Y - at.Y)) / double(ground.Up[2]);
		return(std::fabs(double(z) - plane) <= STEP_MOST);
	};
	float const first = WalkerWreck::Heading_Of(plan, stood, side, lean);
	float const other = WalkerWreck::Heading_Of(plan, stood, -side, lean);
	return((room(first) || !room(other)) ? first : other);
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
 * map, to the fraction of a pixel, while the machine is drawn at whole pixels at 1x as every other is; an idle animation's slide and
 * lift move the body over them.
 */
void Set_Feet(FootClass const & object, Vehicle3D::Placement const & at, MachineState const & state,
	float const (&slope)[3], float (&foot_x)[4], float (&foot_y)[4], float (&foot_ground)[4])
{
	double const c = std::cos(state.LastYaw);
	double const s = std::sin(state.LastYaw);
	Coord const & drawn = state.Last;
	float shift_x = 0.0f;
	float shift_y = 0.0f;
	Vehicle3D::Foot_Shift(drawn, state.LastYaw, at.Slide, state.RestX, state.RestY, shift_x, shift_y);
	bool const in_tube = object.CurrentTube >= 0;
	double const stands = in_tube ? double(drawn.Z) : (double(drawn.Z) + HullGround::Lift(object, drawn));
	for (int leg = 0; leg < 4; ++leg) {
		// The ground under this foot: right on a ramp's edge too, where the slope alone would let it float or sink.
		double const x = c * foot_x[leg] - s * foot_y[leg];
		double const y = s * foot_x[leg] + c * foot_y[leg];
		Coord const foot(drawn.X + int(std::lround(x / LEPTON_TO_MESH)), drawn.Y - int(std::lround(y / LEPTON_TO_MESH)), drawn.Z);
		foot_ground[leg] = -(slope[0] * foot_x[leg] + slope[1] * foot_y[leg]) / std::max(slope[2], 0.2f);
		if (!in_tube && !object.IsOnBridge && Map.Is_Valid(foot.As_Cell())) {
			double const over = (HullGround::Height(foot) - stands) * LEPTON_TO_MESH;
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

char const * Resolve_Look(TechnoClass const & object, char const * model)
{
	bool const nod = ProductionFaction::Nod_Look(object.ActLike, object.House);
	if (nod && (model[0] == 'M' || model[0] == 'L')) {
		char const * alternate = nullptr;
		if (std::strcmp(model, "MCV") == 0) alternate = "NMCV";
		if (std::strcmp(model, "LPST") == 0) alternate = "NLPST";
		if (alternate && (GpuMesh_Rig(alternate) == GpuMeshPose::RIG_VEHICLE || !GpuMesh_Settled(alternate))) {
			return alternate;
		}
	}
	if (model[0] == 'H') {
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
	// Keep the base model visible until the alternate rig is ready.
	return((second_rig == first_rig) ? second : model);
}

}	// namespace


bool Vehicle3D::Enabled(void)
{
	return(GpuSprite_Skip_Cpu && GpuTerrain_True_Colour_Frame());
}


bool Vehicle3D::Has_Candidate(TechnoTypeClass const & type)
{
	if (!Enabled() || !type.IsVoxel || !GpuMesh_Available()) {
		return(false);
	}
	char const * const name = type.Graphic_Name();
	if (name == nullptr || name[0] == '\0') {
		return(false);
	}
	return(GpuMesh_Has_Model(name) || GpuMesh_Is_Coming(name));
}


char const * Vehicle3D::Look(TechnoClass const & object, char const * model)
{
	if (!Enabled()) {
		return(model);
	}
	return(Resolve_Look(object, model));
}


bool Vehicle3D::Stands_In(FootClass const & object, char const * model)
{
	if (!Enabled() || object.Visual_Character() == VISUAL_HIDDEN
		|| !HiddenOutlineLogic::Allows_Tunnel_3D(object.CurrentTube >= 0, GpuSprite_Hidden_Outline_Open())) {
		return(false);
	}
	GpuMeshPose::RigKind const rig = GpuMesh_Rig(model);
	return(rig == GpuMeshPose::RIG_VEHICLE || rig == GpuMeshPose::RIG_MAMMOTH || rig == GpuMeshPose::RIG_REAPER || rig == GpuMeshPose::RIG_CORE_DEFENDER);
}


bool Vehicle3D::Takes_Over(FootClass const & object, char const * model)
{
	return(GpuMesh_Has_Room() && Stands_In(object, model));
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
		bool const nod = ProductionFaction::Nod_Look(building.ActLike, building.House);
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
	if (alt == buildup) {
		return(buildup);
	}
	// Non-blocking check: stream the 3D buildup .TC32 in the background instead of stalling bg_buildings ~55 ms on MCV deploy.
	return(Tc32_Draw_Sprite(static_cast<ShapeSet const *>(alt), 0) != nullptr ? static_cast<ShapeSet const *>(alt) : buildup);
}


bool Vehicle3D::Takes_Over(BuildingClass const & building)
{
	// Not whether the picture has room for another one: that may change between the building's body and its extras.
	return(GpuTerrain_True_Colour_Frame() && Stands_In(building));
}


void Vehicle3D::Forget(int id)
{
	_Machines.erase(id);
}


void Vehicle3D::Clear(void)
{
	_Machines.clear();
	_VoxelAnimModels.clear();
	_BeamShifts.clear();
	_ShotShifts.clear();
	_FlashShifts.clear();
	_WaveShifts.clear();
	_StruckShifts.clear();
	for (CoverList & list : _Covers) {
		list = CoverList();
	}
	Clear_Transport_Pools();
	CarrierWalk::Clear();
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


bool Vehicle3D::Is_Walker(char const * model)
{
	return(GpuMeshPose::Is_Walker(GpuMesh_Rig(model)));
}


bool Vehicle3D::Has_Cradle(char const * model)
{
	GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(model);
	return(parts != nullptr && parts->HasCradle);
}


bool Vehicle3D::Has_Turret(char const * model)
{
	if (model == nullptr || model[0] == '\0') {
		return(false);
	}
	return(GpuMesh_Node(model, "turret") >= 0 || Has_Barrel(model));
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


float Vehicle3D::Tank_In(UnitClass const & truck)
{
	TechnoClass const * const contact = truck.IsDumping ? truck.Contact_With_Whom() : NULL;
	if (contact == NULL || contact->RTTI != RTTI_BUILDING || Rule->UnloadingHarvester == NULL || !Enabled()) {
		return(-1.0f);
	}
	auto const & refinery = *static_cast<BuildingClass const *>(contact);
	char const * const tank = GpuMeshPose::Harvester_Tank(Look(truck, Rule->UnloadingHarvester->Graphic_Name()));
	if (tank == nullptr || !GpuMesh_Has_Model(tank) || !refinery.Class->IsRefinery || !Building3D::Stands_In(refinery)) {
		return(-1.0f);
	}
	// The sprites of the loader are not drawn over the model, but their animations run on.
	AnimClass const * const back = refinery.Anims[BANIM_PRODUCTION];
	AnimClass const * const anim = (back != NULL) ? back : refinery.Anims[BANIM_PRE_PRODUCTION];
	if (anim == NULL) {
		return((truck.Status == 4) ? 0.0f : 1.0f);
	}
	return(FoundryLogic::Loader_Share(anim->Fetch_Stage(), anim->Fetch_Rate(), anim->Fetch_Timer(), float(RenderInterp::Behind()), back != NULL));
}


// The tank between the emptied harvester, which was drawn like this, and the refinery.
static void Draw_Tank(UnitClass const & truck, GpuMeshInstance const & body, GpuMeshPose::Mat34 const & hull)
{
	static float const WAY = 22.63f;		// Two thirds of a cell, mesh units: then all of it is under the roof.
	static float const BEHIND = 14.0f;		// So much farther back in depth by half the way, or the ribs of Nod's tank would stand out of that roof.
	char const * const model = GpuMeshPose::Harvester_Tank(body.Name);
	float const in = (model != nullptr) ? Vehicle3D::Tank_In(truck) : -1.0f;
	if (in <= 0.0f || in >= 1.0f) {
		return;
	}
	GpuMeshPose::Mat34 const at = GpuMeshPose::Multiply(hull, GpuMeshPose::Mat34::Translation(-WAY * in, 0.0f, 0.0f));
	GpuMeshInstance tank = body;
	std::strncpy(tank.Name, model, sizeof(tank.Name) - 1);
	tank.Parts = &at;
	tank.PartCount = 1;
	tank.ZAdjust += int(std::lround(BEHIND * std::min(2.0f * in, 1.0f)));
	tank.SteppedDepthKey += float(tank.ZAdjust - body.ZAdjust);
	tank.CastShadow = false;		// It would lie on the truck's own and darken the ground twice.
	GpuMesh_Add_Instance(tank);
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

	bool const ghost = GpuSprite_Ghost_Open();
	MachineState ghost_copy;
	if (ghost) {
		if (MachineState const * const prev = Shown_Lately(object, 2)) {
			ghost_copy = *prev;
		} else {
			ghost_copy.Owner = &object;
			ghost_copy.Last = object.Center_Coord();
			ghost_copy.LastYaw = float(VoxelFacing::Exact_Radian(object.PrimaryFacing.Current()));
			ghost_copy.FlightPose = at.FlightPose;
		}
	}
	MachineState & state = ghost ? ghost_copy : Advance(object, at, parts, (mammoth || reaper || defender) ? GpuMesh_Pivots(at.Model) : nullptr);
	state.RestX = RenderInterp::DrawRestX;
	state.RestY = RenderInterp::DrawRestY;
	GpuMeshPose::Mat34 hull = To_Mat34(at.Hull);
	float elevator_drop = 0.0f;
	float deck = 0.0f;			// The height of the helipad's deck it is drawn on.
	if (object.RTTI == RTTI_AIRCRAFT && parts != nullptr) {
		hull.M[11] += GpuMeshPose::Stand_Lift(parts->Low, float(double(object.HeightAGL) * LEPTON_TO_MESH));		// The Banshee's belly hangs under its draw point.
		if (object.HeightAGL == 0 && Building3D::Aircraft_Elevator_Drop(static_cast<AircraftClass const &>(object), elevator_drop)) {
			hull.M[11] -= elevator_drop;
		}
		// On the model of a helipad it stands in the middle of the pad and on its deck, whichever point its own model is built round.
		float pad_x = 0.0f, pad_y = 0.0f, share = 0.0f;
		if (Building3D::Pad_Under(static_cast<AircraftClass const &>(object), state.Last, pad_x, pad_y, deck, share)) {
			hull.M[3] += share * (pad_x - hull.M[0] * parts->MidX - hull.M[1] * parts->MidY);
			hull.M[7] += share * (pad_y - hull.M[4] * parts->MidX - hull.M[5] * parts->MidY);
			deck *= share;
			hull.M[11] += deck;
		}
	}
	GpuMeshInstance inst;
	std::strncpy(inst.Name, at.Model, sizeof(inst.Name) - 1);
	if (mammoth) {
		Pose_Mammoth(object, at, state, inst.Mammoth);
	} else if (reaper) {
		Pose_Reaper(object, at, state, inst.Reaper);
	} else if (defender) {
		inst.Defender.Hull = GpuMeshPose::Mat34::RotZ(state.LastYaw);
		GpuMeshPose::CoreDefender::Pose_Walk(state.Stride, inst.Defender);
		inst.Defender.Firing = state.Arms.Fires();
		inst.Defender.FireTick = state.Arms.Tick;
		if (!at.Carried) {
			float shift_x, shift_y;
			Foot_Shift(state.Last, state.LastYaw, at.Slide, state.RestX, state.RestY, shift_x, shift_y);
			for (GpuMeshPose::HeldFoot & foot : inst.Defender.Feet) {
				foot.X += shift_x;
				foot.Y += shift_y;
			}
		}
		inst.PartsLeftOut = (1u << GpuMeshPose::CDN_GUN) | (1u << GpuMeshPose::CDN_SHELL_L) | (1u << GpuMeshPose::CDN_SHELL_R);
	} else {
		GpuMeshPose::VehiclePoseInput & in = inst.Vehicle;
		if (stricmp(at.Model, "M_EMP") == 0 && object.Fetch_RTTI() == RTTI_UNIT) {
			auto const & unit = static_cast<UnitClass const &>(object);
			if (unit.Class->MaxCharge > 0) in.EmpCharge = std::clamp(float(unit.Charge) / float(unit.Class->MaxCharge), 0.0f, 1.0f);
			float const age = float(RenderInterp::Game_Seconds() - state.EmpFireTime);
			if (age >= 0 && age < 0.65f) in.EmpKick = std::sin(age * 15.0f) * std::exp(-age * 6.0f);
			if (age >= 0 && age < GpuMeshPose::EMP_COIL_FALL) in.EmpCharge = std::max(in.EmpCharge, 1.0f - age / GpuMeshPose::EMP_COIL_FALL);
		}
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
			in.BarrelPitchRad = (std::strncmp(at.Model, "TDMLRS", 6) == 0 || std::strncmp(at.Model, "HVR", 3) == 0) ? state.EasedPitch : at.BarrelPitch;
			in.BarrelBack = GpuMeshPose::Barrel_Recoil_Scale(at.Model) * recoil;
		}
		in.Ground = state.Drive.Ground;
		in.SteerRad = state.Drive.Steer;
		in.Bend = state.Drive.Bend;
		in.BothEnds = object.RTTI != RTTI_UNIT || !Is_Wheeled_Locomotion(static_cast<UnitClass const &>(object).Class->Locomotor) || !WheeledLocomotionClass::Car_Mode_Allowed();
		in.FanRad = float(state.Drive.FanRad);
		in.DrumRad = at.DrumTurn;
		in.Harvest = state.Harvest;
		if (state.FlightPose >= 0.0f) {
			AirHarv::FlightParts const flight = AirHarv::Flight_Parts(state.FlightPose);
			in.PickupRad = flight.PickupRad;
			in.VaneRad = flight.VaneRad;
			in.WheelLift = flight.WheelLift;
		}
		if (at.Stand != nullptr) {
			std::copy(at.Stand->WheelRise, at.Stand->WheelRise + GpuMeshPose::RIG_NODES_MAX, in.WheelRise);
		}
		float const door_amt = (object.RTTI == RTTI_UNIT) ? Transport_Door_Amount(static_cast<UnitClass const &>(object)) : 0.0f;
		in.TransportDoor = (_stricmp(at.Model, "MNTK") == 0) ? 0.0f : door_amt;
		if (in.TransportDoor > 0.0f) {
			GpuMeshPose::TransportDoorPlace const door_place = Resolve_Transport_Door_Place(at.Model, parts);
			in.TransportDoorOpenRad = GpuMeshPose::Transport_Door_Full_Open_Rad(door_place);
		}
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
	int const firehawk_gear = (object.RTTI == RTTI_AIRCRAFT && object.HeightAGL > 0 && _stricmp(at.Model, "FHAWK") == 0) ? GpuMesh_Node(at.Model, "gear") : -1;
	if ((is_repair || is_dshp || is_mntk || firehawk_gear >= 0) && GpuMesh_Pose(inst, special_shown)) {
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
			state.RepairBurn = (state.Repair.Active && state.Repair.Work >= 0.99f && state.Repair.Time > 0.0f)
				? GpuMeshPose::RepairArm::Burns(state.Repair.Work, state.Repair.Time)
				: 0.0f;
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
			float const mntk_ramp = (object.RTTI == RTTI_UNIT)
				? std::max(state.MntkRamp, Transport_Door_Amount(static_cast<UnitClass const &>(object)))
				: state.MntkRamp;
			int const n_ramp = GpuMesh_Node(at.Model, "ramp");
			if (n_ramp >= 0 && n_ramp < special_shown.NodeCount) {
				special_shown.Nodes[n_ramp] = GpuMeshPose::Multiply(special_shown.Nodes[n_ramp], GpuMeshPose::Mat34::RotY(GpuMeshPose::Montauk_Ramp_Rad(mntk_ramp)));
			}
		} else if (firehawk_gear < special_shown.NodeCount) {
			if (!GpuMeshPose::Pose_Firehawk_Gear(object.HeightAGL, special_shown.Nodes[firehawk_gear])) {
				inst.PartsLeftOut |= 1u << firehawk_gear;
			}
		}
		inst.Parts = special_shown.Nodes;
		std::copy(special_shown.Belts, special_shown.Belts + 2, inst.PartBelts);
	}
	bool const dying = !ghost && reaper && at.Dying >= 0.0f;
	if (dying) {
		// Its legs fold under it and it lies there until its count is over, from the pose it was hit in (walkerwreck.h).
		if (!state.Falls) {
			state.Stood = state.Shown;
			if (state.Stood.NodeCount > 0 || GpuMesh_Pose(inst, state.Stood)) {
				unsigned const mix = unsigned(object.ID) * 2654435761u;
				WalkerWreck::Plan const plan = WalkerWreck::Plan_Of(GpuMeshPose::RIG_REAPER, state.Stood.NodeCount, GpuMesh_Pivots(at.Model));
				state.FallHeading = Fall_Heading(plan, state.Stood.Nodes, state.Last, object.IsOnBridge, ((mix >> 30) & 1u) ? 1.0f : -1.0f, float((mix >> 12) & 0xFFu) / 255.0f);
				state.FallPhase = float((mix >> 20) & 0xFFu) / 255.0f;
				state.Falls = true;
			}
		}
		if (state.Falls) {
			Pose_Fallen(at.Model, state.Stood.Nodes, state.Stood.NodeCount, state.FallHeading, state.FallPhase, at.Dying,
				Ground_Under(state.Last, object.IsOnBridge, false), state.Last, special_shown.Nodes);
			inst.Parts = special_shown.Nodes;
		}
	} else {
		state.Falls = false;
	}

	inst.DrawX = float(at.DrawPoint.X) + state.RestX;
	inst.DrawY = float(at.DrawPoint.Y) + state.RestY;
	Set_Mesh_Clip(inst, at.Clip);
	bool const in_tube = object.CurrentTube >= 0;
	int const rail_bias = (!in_tube && object.TClass != NULL && object.TClass->IsTrain && object.IsOnBridge && Map[object.Get_Cell()].Is_Overlay_Elevated_Rail()) ? -6 : 0;
	inst.ZAdjust = object.Get_Z_Adjust() - at.SunkRows + rail_bias + (in_tube ? GPU_OUTLINE_ONLY_TUNNEL : 0);
	if (!in_tube && at.Digging && at.Stand != nullptr) {
		int const hole_shift = int(std::lround(std::max(at.Stand->GroundRise, 0.0f) * GpuMeshPose::SIN_60));
		inst.ZAdjust -= hole_shift;		// It has the depth of the hole it stands in.
		inst.RevealZShift = float(hole_shift);
	} else if (!in_tube && object.IsSinking) {
		HullGround::Cut_At_Water(object, inst);
	}
	// Place the hull between the back wall and the separately drawn portal.
	if (object.RTTI == RTTI_UNIT && FoundryArt::At_Bay(static_cast<UnitClass const &>(object))) {
		TechnoClass const * const contact = object.Contact_With_Whom();
		BuildingClass const * const refinery = (contact != nullptr && contact->RTTI == RTTI_BUILDING)
			? static_cast<BuildingClass const *>(contact) : nullptr;
		if (refinery == nullptr || !Building3D::Stands_In(*refinery)) {
			inst.ZAdjust -= 44;
		}
	}
	if (!ghost && !in_tube) {
		Stack(object, inst);
	}
	inst.SteppedDepthKey = float(0x8000 - at.DrawPoint.Y + inst.ZAdjust);
	inst.Flies = object.RTTI == RTTI_AIRCRAFT || (object.IsInTransport && object.IsInLimbo);
	inst.Ghost = ghost;
	inst.CastShadow = !ghost && at.CastShadow && elevator_drop <= 0.5f;
	if (elevator_drop > 0.0f) {
		// What the lift has taken below the runway is out of sight.
		inst.Floor[0] = 0.0f;
		inst.Floor[1] = 0.0f;
		inst.Floor[2] = 1.0f;
		inst.Floor[3] = 0.02f;
	}
	inst.GroundShadow = !ghost;
	inst.ShadowX = float(at.ShadowPoint.X) + (at.ShadowLaid ? at.ShadowRestX : state.RestX);
	inst.ShadowY = float(at.ShadowPoint.Y) + (at.ShadowLaid ? at.ShadowRestY : state.RestY);
	inst.ShadowZAdjust = at.ShadowZAdjust;
	bool const on_water = object.RTTI == RTTI_UNIT && Map.In_Radar(state.Last.As_Cell()) && Map[state.Last.As_Cell()].Land_Type() == LAND_WATER;
	bool const over_deck = object.IsOnBridge || at.OverDeck;
	if (!ghost && inst.CastShadow) {
		Stand_On(state.Last, over_deck, inst);
		if (!over_deck && object.RTTI == RTTI_UNIT) {
			UnitClass const & unit = static_cast<UnitClass const &>(object);
			if (unit.Is_Aerial_Harvester() && unit.Locomotion != NULL) {
				if (AirHarvLocomotionClass const * const air = dynamic_cast<AirHarvLocomotionClass const *>(unit.Locomotion.GetInterfacePtr())) {
					int const surface_z = air->Surface_Z_Below(state.Last);
					int const ground_z = Map.Get_Height_GL(state.Last);
					if (surface_z > ground_z) {
						// Perched on or flying over an elevated offshore helipad deck: match
						// the 3D deck height in the shadow map and suppress the water-level card.
						inst.GroundLevel = (float(surface_z) / float(LEVEL_LEPTON_H)) * float(LEVEL_PIXEL_H_1);
						inst.OnModel = true;
					}
				}
			}
		}
	}
	if (at.Stand != nullptr) {
		for (int k = 0; k < 3; ++k) {
			inst.Ground[k] = at.Shadow[k].Z;
		}
		inst.ShadowLift = -at.Stand->GroundRise;
		inst.ShadowY -= at.Stand->GroundRise * GpuMeshPose::SIN_60;
		inst.ShadowZAdjust -= int(std::lround(std::max(at.Stand->GroundRise, 0.0f) * GpuMeshPose::SIN_60));
		if (!at.Digging && inst.GroundLevel > GpuMeshInstance::BY_DEPTH) {
			inst.GroundLevel += at.Stand->GroundRise * GpuMeshPose::SIN_60;		// The plane it stands on; one that digs has the level of the surface already.
		}
	} else {
		Ground_Normal(state.Last, over_deck, on_water, inst.Ground);
		if (deck > 0.0f) {
			inst.ShadowLift = -deck;
			inst.ShadowY -= deck * GpuMeshPose::SIN_60;
			inst.ShadowZAdjust -= int(std::lround(deck * GpuMeshPose::SIN_60));
			if (inst.GroundLevel > GpuMeshInstance::BY_DEPTH) {
				inst.GroundLevel += deck * GpuMeshPose::SIN_60;
			}
		}
	}
	if (!inst.Flies && ((at.Stand != nullptr && !at.Digging) || inst.Ground[2] < 0.9999f)) {
		inst.ShadowZAdjust -= UNEVEN_SHADOW_ROWS;
	}
	if (object.RTTI == RTTI_AIRCRAFT && object.HeightAGL > 0) {
		// The slope under a flier is one cell of ground, and its shadow is longer: laid on that cell's plane it runs into the hill. It is level from a level's height on.
		float const slope = std::max(1.0f - float(object.HeightAGL) / float(LEVEL_LEPTON_H), 0.0f);
		inst.Ground[0] *= slope;
		inst.Ground[1] *= slope;
		inst.Ground[2] = std::sqrt(std::max(1.0f - inst.Ground[0] * inst.Ground[0] - inst.Ground[1] * inst.Ground[1], 0.0f));
	}
	Set_Light(object, object.Apparent_Brightness(at.Brightness), inst);
	if (!ghost) {
		StealthEngineClass::Model_Look(object, inst);
	}
	if (reaper && inst.Share <= 0.7f) {
		inst.CastShadow = false;		// The sprite's shadow goes with the second step of the fade (Draw_Object).
	}
	inst.Card = !ghost && !in_tube && (inst.Card || at.Digging);
	inst.CardDug = !ghost && !in_tube && at.Digging;
	inst.CardBottom = at.PictureBottom;
	if (!ghost && !in_tube && at.Digging && at.Stand != nullptr) {
		GpuMeshPose::Floor_Plane(inst.Ground, -at.Stand->GroundRise, 0.5f, inst.Floor);
	}
	if (in_tube) {
		inst.RevealOnly = true;
		inst.RevealAlways = true;
		inst.CastShadow = false;
	}
	if (!ghost && !in_tube && (mammoth || reaper || defender) && !at.Leaps) {
		HullGround::Lay_Shadow(object, inst);
	}
	if (!GpuMesh_Add_Instance(inst, ghost ? nullptr : &state.Shown)) {
		return(false);
	}
	if (ghost || in_tube) {
		return(true);
	}
	Action_Spot_Note(object, inst);
	if (object.RTTI == RTTI_UNIT) {
		Draw_Tank(static_cast<UnitClass const &>(object), inst, hull);
	}

	std::memcpy(state.Model, inst.Name, sizeof(state.Model) - 1);
	state.ShownFrame = Frame;
	state.LastMeshPic = uint64_t(GpuMesh_Picture());
	state.Hull = reaper ? inst.Reaper.Hull : (defender ? inst.Defender.Hull : hull);
	state.Tipped = at.Stand != nullptr;
	if (object.RTTI == RTTI_UNIT && !at.Carried && !at.Leaps && !dying && (mammoth || reaper || defender)) {
		auto const & unit = static_cast<UnitClass const &>(object);
		for (int leg = 0; leg < (defender ? 2 : 4); ++leg) {
			if (defender) {
				int const n = leg ? GpuMeshPose::CDN_FOOT_R : GpuMeshPose::CDN_FOOT_L;
				if (n >= state.Shown.NodeCount) continue;
				auto const & foot = state.Shown.Nodes[n];
				MechPrint::Observe(unit, leg, !state.Stride.Feet[leg].Down, foot.M[3], foot.M[7]);
			} else {
				float const fx = mammoth ? inst.Mammoth.FootX[leg] : inst.Reaper.FootX[leg];
				float const fy = mammoth ? inst.Mammoth.FootY[leg] : inst.Reaper.FootY[leg];
				float const lift = mammoth ? inst.Mammoth.FootLift[leg] : inst.Reaper.FootLift[leg];
				float x, y, z;
				state.Hull.Rotate_Vec(fx, fy, 0.0f, x, y, z);
				MechPrint::Observe(unit, leg, lift > 0.01f, x, y);
			}
		}
	}
	state.DrawPoint = at.DrawPoint;
	state.ZAdjust = inst.ZAdjust;
	state.Stack = inst.Stack;
	Point2D stands;
	TacticalMap->Coord_To_Pixel(object.Render_Coord(), stands);
	state.Lift = std::clamp(float(stands.Y - at.DrawPoint.Y + at.Slide.Y), -HOVER_LIFT, object.RTTI == RTTI_AIRCRAFT ? AIR_LIFT : HOVER_LIFT);
	Note_Cover(state.Last, state.Model, state.Shown.Nodes, state.Shown.NodeCount, ~0u);
	if (object.RTTI == RTTI_UNIT) {
		CarrierWalk::Draw_Aboard(static_cast<UnitClass const &>(object), at.DrawPoint, at.Clip, at.Brightness);
	}
	return(true);
}


bool Vehicle3D::Repair_Weld(unsigned patient_id, Coord & at, float & burn)
{
	if (!Enabled()) {
		return(false);
	}
	bool found = false;
	float best_burn = -1.0f;
	Coord best_tip;
	for (auto const & kv : _Machines) {
		MachineState const & st = kv.second;
		if (st.Owner == nullptr || Frame - st.ShownFrame > SHOWN_LATELY || Frame < st.ShownFrame) {
			continue;
		}
		if (st.Repair.PatientId == int(patient_id) && st.Repair.Active && st.Repair.Touching) {
			if (!found || st.RepairBurn > best_burn) {
				found = true;
				best_burn = st.RepairBurn;
				best_tip = st.RepairTip;
			}
		}
	}
	if (!found) {
		return(false);
	}
	at = best_tip;
	burn = best_burn;
	return(true);
}


int Vehicle3D::Repair_Spark(AbstractClass const * source, Coord const & raw_pos, Coord const & system_pos, Coord & out_place)
{
	if (!Enabled() || source == nullptr) {
		return(-1);
	}
	auto const found = _Machines.find(source->Fetch_ID());
	if (found == _Machines.end()) {
		return(-1);
	}
	MachineState const & st = found->second;
	if (st.Owner != source || Frame - st.ShownFrame > SHOWN_LATELY || Frame < st.ShownFrame) {
		return(-1);
	}
	if (st.Model[0] == '\0' || GpuMesh_Node(st.Model, "boom") < 0 || GpuMesh_Node(st.Model, "lamp") < 0) {
		return(-1);
	}
	if (st.Repair.Active && st.Repair.Touching) {
		if (st.RepairBurn <= 0.05f) {
			return(0);
		}
		out_place = st.RepairTip + (raw_pos - system_pos);
		return(1);
	}
	if (st.Repair.Active) {
		return((st.Repair.Work < 0.45f) ? 0 : -1);
	}
	return(0);
}


bool Vehicle3D::Draw_Limpet(UnitClass const & unit, Point2D const & xy, Rect const & clip, int brightness)
{
	bool const in_tube = unit.CurrentTube >= 0;
	bool const ghost = GpuSprite_Ghost_Open();
	if (!Enabled() || !GpuMesh_Has_Room() || unit.Visual_Character() == VISUAL_HIDDEN
		|| !HiddenOutlineLogic::Allows_Tunnel_3D(in_tube, GpuSprite_Hidden_Outline_Open()) || !GpuMesh_Has_Model("LIMPED")) {
		return(false);
	}
	MachineState ghost_copy;
	if (ghost) {
		if (MachineState const * const prev = Shown_Lately(unit, 2)) {
			ghost_copy = *prev;
		}
	} else if (_Machines.size() > 4096) {
		_Machines.clear();
	}
	MachineState & state = ghost ? ghost_copy : _Machines[unit.ID];
	unsigned const clock = Spawner_Render_Clock_Ms();
	if (!ghost) {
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
	}
	Coord drawn = unit.PositionCoord;
	unsigned short heading = static_cast<unsigned short>(unit.PrimaryFacing.Current().As_Int());
	RenderInterp::Lerp(&unit, drawn, &heading);
	float const yaw = float(VoxelFacing::Exact_Radian(DirType(int(heading))));
	if (!ghost) {
		state.Last = unit.PositionCoord;
		state.LastYaw = yaw;
	}

	GpuMeshInstance inst;
	std::strncpy(inst.Name, "LIMPED", sizeof(inst.Name) - 1);
	inst.Vehicle.Hull = GpuMeshPose::Mat34::RotZ(yaw);
	inst.Deployed = true;
	inst.Deploy.Share = 0.0f;
	inst.Deploy.TimeSec = state.SpecialTime;
	inst.Deploy.StartHeight = 0.0f;
	inst.DrawX = float(xy.X) + RenderInterp::DrawRestX;
	inst.DrawY = float(xy.Y) + RenderInterp::DrawRestY;
	Set_Mesh_Clip(inst, clip);
	inst.ZAdjust = unit.Get_Z_Adjust() + (in_tube ? GPU_OUTLINE_ONLY_TUNNEL : 0);
	inst.SteppedDepthKey = float(0x8000 - xy.Y + inst.ZAdjust);
	inst.Ghost = ghost;
	inst.CastShadow = !in_tube && !ghost;
	inst.GroundShadow = false;
	inst.ShadowDrop = float(Tactical::Z_Lepton_To_Pixel(unit.HeightAGL));
	if (!in_tube && !ghost) {
		Stand_On(drawn, unit.IsOnBridge, inst);
	}
	Set_Light(unit, unit.Apparent_Brightness(brightness), inst);
	if (!ghost) {
		StealthEngineClass::Model_Look(unit, inst);
	}
	if (in_tube) {
		inst.RevealOnly = true;
		inst.RevealAlways = true;
		inst.Card = false;
		inst.CardDug = false;
	}
	if (!GpuMesh_Add_Instance(inst, ghost ? nullptr : &state.Shown)) {
		return(false);
	}
	if (ghost || in_tube) {
		return(true);
	}
	Action_Spot_Note(unit, inst);
	std::strncpy(state.Model, "LIMPED", sizeof(state.Model) - 1);
	state.ShownFrame = Frame;
	state.LastMeshPic = uint64_t(GpuMesh_Picture());
	state.Hull = inst.Vehicle.Hull;
	state.DrawPoint = xy;
	state.ZAdjust = inst.ZAdjust;
	state.Lift = float(Tactical::Z_Lepton_To_Pixel(unit.HeightAGL));
	Note_Cover(state.Last, state.Model, state.Shown.Nodes, state.Shown.NodeCount, ~0u);
	return(true);
}


bool Vehicle3D::Draw_Hunter_Seeker(UnitClass const & unit, Point2D const & xy, Rect const & clip, int brightness)
{
	bool const in_tube = unit.CurrentTube >= 0;
	bool const ghost = GpuSprite_Ghost_Open();
	if (!Enabled() || !GpuMesh_Has_Room() || unit.Visual_Character() == VISUAL_HIDDEN
		|| !HiddenOutlineLogic::Allows_Tunnel_3D(in_tube, GpuSprite_Hidden_Outline_Open()) || !GpuMesh_Has_Model("GGHUNT")) {
		return(false);
	}
	MachineState ghost_copy;
	Coord drawn = unit.Center_Coord();
	RenderInterp::Lerp(&unit, drawn);
	float const target_yaw = float(VoxelFacing::Exact_Radian(unit.PrimaryFacing.Current()));
	float speed = 0.0f;
	if (ghost) {
		if (MachineState const * const prev = Shown_Lately(unit, 2)) {
			ghost_copy = *prev;
		} else {
			ghost_copy.HsYaw = target_yaw;
			ghost_copy.HsInit = true;
		}
	} else if (_Machines.size() > 4096) {
		_Machines.clear();
	}
	MachineState & state = ghost ? ghost_copy : _Machines[unit.ID];
	if (!ghost) {
		unsigned const clock = Spawner_Render_Clock_Ms();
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
		speed = (dt_s > 1.0e-4f && unit.HeightAGL > 40) ? std::clamp(float((flat / dt_s) / max_speed_px_s), 0.0f, 1.0f) : 0.0f;
		state.Last = drawn;
		state.LastYaw = state.HsYaw;
		state.HsSway.Step(dt_s, speed, turn_deg_s);
	}

	GpuMeshPose::Mat34 mats[GpuMeshPose::HunterSeeker::N_COUNT];
	GpuMeshPose::HunterSeeker::Pose(state.HsTime, speed, state.HsSway, state.HsSeed, false, mats);
	GpuMeshPose::Mat34 const yaw_m = GpuMeshPose::Mat34::RotZ(state.HsYaw);
	for (int n = 0; n < GpuMeshPose::HunterSeeker::N_COUNT; ++n) {
		mats[n] = GpuMeshPose::Multiply(yaw_m, mats[n]);
	}

	GpuMeshInstance inst;
	std::strncpy(inst.Name, "GGHUNT", sizeof(inst.Name) - 1);
	inst.Parts = mats;
	inst.DrawX = float(xy.X) + RenderInterp::DrawRestX;
	inst.DrawY = float(xy.Y) + RenderInterp::DrawRestY;
	Set_Mesh_Clip(inst, clip);
	inst.ZAdjust = unit.Get_Z_Adjust() + (in_tube ? GPU_OUTLINE_ONLY_TUNNEL : 0);
	inst.SteppedDepthKey = float(0x8000 - xy.Y + inst.ZAdjust);
	inst.Flies = !in_tube && !ghost;
	inst.Ghost = ghost;
	inst.CastShadow = !in_tube && !ghost;
	inst.GroundShadow = !in_tube && !ghost;
	if (!in_tube && !ghost) {
		Coord g = RenderInterp::Drawn_Place(unit);
		g.Z = Map.Get_Height_GL(g);
		Point2D const sp = RenderInterp::Pixel_Under(unit, g, inst.ShadowX, inst.ShadowY);
		inst.ShadowX += float(sp.X);
		inst.ShadowY += float(sp.Y);
		inst.ShadowZAdjust = -Tactical::Z_Lepton_To_Pixel(g.Z);
		Stand_On(drawn, false, inst);
	}
	Set_Light(unit, unit.Apparent_Brightness(brightness), inst);
	if (!ghost) {
		StealthEngineClass::Model_Look(unit, inst);
	}
	if (in_tube) {
		inst.RevealOnly = true;
		inst.RevealAlways = true;
		inst.Card = false;
		inst.CardDug = false;
	}
	if (!GpuMesh_Add_Instance(inst, ghost ? nullptr : &state.Shown)) {
		return(false);
	}
	if (ghost || in_tube) {
		return(true);
	}
	Action_Spot_Note(unit, inst);
	std::strncpy(state.Model, "GGHUNT", sizeof(state.Model) - 1);
	state.ShownFrame = Frame;
	state.LastMeshPic = uint64_t(GpuMesh_Picture());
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
	inst.DrawX = float(xy.X) + RenderInterp::DrawRestX;
	inst.DrawY = float(xy.Y) + RenderInterp::DrawRestY;
	Set_Mesh_Clip(inst, clip);
	inst.ZAdjust = pod.Get_Z_Adjust();
	inst.SteppedDepthKey = float(0x8000 - xy.Y + inst.ZAdjust);
	inst.Flies = true;
	inst.CastShadow = true;
	inst.GroundShadow = false;
	inst.ShadowDrop = float(Tactical::Z_Lepton_To_Pixel(pod.HeightAGL));
	Stand_On(pod.Center_Coord(), pod.IsOnBridge, inst);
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
	Set_Mesh_Clip(inst, clip);
	inst.ZAdjust = anim.ZAdjust - Tactical::Z_Lepton_To_Pixel(anim.Height) - 2;		// As its picture's (AnimClass::Draw_It).
	inst.SteppedDepthKey = float(0x8000 - xy.Y + inst.ZAdjust);
	inst.Burnt = 0.25f;
	inst.Gone = std::clamp((age_sec - 2.6f) / 1.4f, 0.0f, 1.0f);
	inst.CastShadow = inst.Gone < 0.7f;
	inst.GroundShadow = true;
	inst.ShadowX = inst.DrawX;
	inst.ShadowY = inst.DrawY;
	inst.ShadowZAdjust = inst.ZAdjust;
	Coord const at = anim.Center_Coord();
	Stand_On(at, false, inst);
	Cell const cell = at.As_Cell();
	int const brightness = Map.Is_Valid(cell) ? Map[cell].Display_Object_Brightness() : 1000;
	float const level = std::clamp(float(brightness) / 1000.0f, 0.0f, 2.0f);
	for (float & ch : inst.Light) {
		ch = level;
	}
	LightConvertClass const * tint_drawer = nullptr;
	if (Map.Is_Valid(cell) && ColorSchemes.Count() > 0 && ColorSchemes[0] != NULL) {
		int r = 1000, g = 1000, b = 1000;
		Map[cell].Display_Tint(r, g, b);
		tint_drawer = ColorSchemes[0]->Converter_For_Tint(r, g, b);
	}
	if (tint_drawer == nullptr) {
		tint_drawer = dynamic_cast<LightConvertClass const *>(NormalDrawer);
		if (tint_drawer == nullptr && ColorSchemes.Count() > 0 && ColorSchemes[0] != NULL) {
			tint_drawer = ColorSchemes[0]->Converter;
		}
	}
	if (tint_drawer != nullptr) {
		bool const ion = tint_drawer->UseIonLighting;
		inst.Light[0] *= float(ion ? tint_drawer->IonRedTint : tint_drawer->NormalRedTint) / 1000.0f;
		inst.Light[1] *= float(ion ? tint_drawer->IonGreenTint : tint_drawer->NormalGreenTint) / 1000.0f;
		inst.Light[2] *= float(ion ? tint_drawer->IonBlueTint : tint_drawer->NormalBlueTint) / 1000.0f;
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


bool Vehicle3D::Draw_Voxel_Anim(VoxelAnimClass const & anim, Point2D const & xy, Rect const & clip)
{
	if (!Enabled() || anim.Class == NULL || anim.IsInvisible || GpuSprite_Ghost_Open() || !GpuMesh_Has_Room()) {
		return(false);
	}
	if (Scen != NULL && Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(Coord(anim.Position))) {
		return(true);
	}
	bool used_fallback = false;
	char const * const model = Resolve_Voxel_Anim_Model(*anim.Class, used_fallback);
	if (model == nullptr) {
		return(false);
	}

	Coord pos = anim.Position;
	pos.Z = Map.Get_Height_GL(pos);
	bool const on_bridge = Map[pos].IsUnderBridge && anim.Position.Z >= pos.Z + BRIDGE_LEPTON_HEIGHT;
	int const ground_z = on_bridge ? (pos.Z + BRIDGE_LEPTON_HEIGHT) : pos.Z;
	Point2D shadow_px;
	if (on_bridge) {
		TacticalMap->Coord_To_Pixel(pos + Coord(0, 0, BRIDGE_LEPTON_HEIGHT + 1), shadow_px);
	} else {
		TacticalMap->Coord_To_Pixel(pos, shadow_px);
	}

	bool const is_water = !on_bridge && Map[pos].Land_Type() == LAND_WATER;
	WreckGround const ground = Ground_Under(pos, on_bridge, is_water);
	float const over_ground = std::max(0.0f, float(double(anim.Position.Z - ground_z) * LEPTON_TO_MESH));

	GpuMeshInstance inst;
	std::strncpy(inst.Name, model, sizeof(inst.Name) - 1);
	inst.Vehicle.Hull = To_Mat34(anim.Get_Matrix());
	inst.DrawX = float(xy.X);
	inst.DrawY = float(xy.Y);
	Set_Mesh_Clip(inst, clip);
	inst.ZAdjust = -4 - Tactical::Z_Lepton_To_Pixel(anim.Height);
	inst.SteppedDepthKey = float(0x8000 - xy.Y + inst.ZAdjust);
	inst.Flies = true;

	inst.CastShadow = true;
	inst.GroundShadow = true;
	inst.ShadowX = float(shadow_px.X);
	inst.ShadowY = float(shadow_px.Y);
	inst.ShadowZAdjust = -4 - Tactical::Z_Lepton_To_Pixel(ground_z);
	inst.ShadowLift = over_ground;
	std::copy(ground.Up, ground.Up + 3, inst.Ground);

	Cell const cell = anim.Position.As_Cell();
	int const brightness = Map.Is_Valid(cell) ? Map[cell].Display_Object_Brightness() : 1000;
	float const level = std::clamp(float(brightness) / 1000.0f, 0.0f, 2.0f);
	for (float & ch : inst.Light) {
		ch = level;
	}

	ColorScheme * house_scheme = nullptr;
	LightConvertClass const * house_drawer = nullptr;
	if (anim.House != NULL && anim.House->Scheme >= 0 && anim.House->Scheme < ColorSchemes.Count() && ColorSchemes[anim.House->Scheme] != NULL) {
		house_scheme = ColorSchemes[anim.House->Scheme];
		house_drawer = house_scheme->Converter;
	}
	LightConvertClass const * const tib_drawer = dynamic_cast<LightConvertClass const *>(TiberiumDrawer);
	LightConvertClass const * tint_drawer = nullptr;
	if (Map.Is_Valid(cell) && !anim.Class->IsTiberium) {
		ColorScheme * const tint_scheme = house_scheme != nullptr ? house_scheme : ((ColorSchemes.Count() > 0) ? ColorSchemes[0] : nullptr);
		if (tint_scheme != nullptr) {
			int r = 1000, g = 1000, b = 1000;
			Map[cell].Display_Tint(r, g, b);
			tint_drawer = tint_scheme->Converter_For_Tint(r, g, b);
		}
	}
	if (tint_drawer == nullptr) {
		tint_drawer = house_drawer;
	}
	if (tint_drawer == nullptr) {
		tint_drawer = anim.Class->IsTiberium ? tib_drawer : dynamic_cast<LightConvertClass const *>(NormalDrawer);
		if (tint_drawer == nullptr && ColorSchemes.Count() > 0 && ColorSchemes[0] != NULL) {
			tint_drawer = ColorSchemes[0]->Converter;
		}
	}
	if (tint_drawer != nullptr) {
		bool const ion = tint_drawer->UseIonLighting;
		inst.Light[0] *= float(ion ? tint_drawer->IonRedTint : tint_drawer->NormalRedTint) / 1000.0f;
		inst.Light[1] *= float(ion ? tint_drawer->IonGreenTint : tint_drawer->NormalGreenTint) / 1000.0f;
		inst.Light[2] *= float(ion ? tint_drawer->IonBlueTint : tint_drawer->NormalBlueTint) / 1000.0f;
	}

	if (house_drawer != nullptr) {
		for (int i = 0; i < 16; ++i) {
			for (int c = 0; c < 3; ++c) {
				inst.HouseRamp[i][c] = float(house_drawer->TcLighting.ramp[i][c]) / 255.0f;
			}
		}
	} else if (anim.Class->IsTiberium) {
		bool const has_tib_ramp = tib_drawer != nullptr
			&& (tib_drawer->TcLighting.ramp[15][0] | tib_drawer->TcLighting.ramp[15][1] | tib_drawer->TcLighting.ramp[15][2]) != 0;
		for (int i = 0; i < 16; ++i) {
			if (has_tib_ramp) {
				for (int c = 0; c < 3; ++c) {
					inst.HouseRamp[i][c] = float(tib_drawer->TcLighting.ramp[i][c]) / 255.0f;
				}
			} else {
				float const r = float(i) / 15.0f;
				inst.HouseRamp[i][0] = 0.16f * r;
				inst.HouseRamp[i][1] = 0.94f * r;
				inst.HouseRamp[i][2] = 0.36f * r;
			}
		}
		if (used_fallback && !anim.Class->IsMeteor) {
			inst.Light[0] *= 0.45f;
			inst.Light[1] *= 1.05f;
			inst.Light[2] *= 0.55f;
		}
	} else {
		for (int i = 0; i < 16; ++i) {
			float const r = float(i) / 15.0f;
			inst.HouseRamp[i][0] = r;
			inst.HouseRamp[i][1] = r;
			inst.HouseRamp[i][2] = r;
		}
	}

	inst.ShadowDark = Shadow_Dark();
	if (anim.Class->IsTranslucent) {
		inst.Card = true;
		inst.Share = 0.5f;
		inst.ShadowDark *= 0.5f;
	}

	GpuMeshShown shown;
	if (!GpuMesh_Add_Instance(inst, &shown)) {
		return(false);
	}
	Note_Cover(anim.Position, model, shown.Nodes, shown.NodeCount, ~0u);
	return(true);
}


bool Vehicle3D::Draw(BuildingClass const & building, Point2D const & xy, Rect const & clip)
{
	bool const ghost = GpuSprite_Ghost_Open();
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
		Set_Mesh_Clip(inst, clip);
		inst.ZAdjust = building.TechnoClass::Get_Z_Adjust();
		inst.SteppedDepthKey = float(0x8000 - at.Y + inst.ZAdjust);
		Cell const cell = building.PositionCell;
		int const brightness = Map[cell].Display_Object_Brightness() + (Map[cell].IsOvershadowed ? -500 : 0) + Rule->ExtraUnitLight;
		Set_Light(building, building.TechnoClass::Apparent_Brightness(brightness), inst);
		inst.Ghost = ghost;
		inst.GroundShadow = !ghost;
		inst.CastShadow = !ghost;
		inst.ShadowX = inst.DrawX;
		inst.ShadowY = inst.DrawY;
		inst.ShadowZAdjust = inst.ZAdjust;
		if (!ghost) {
			Stand_On(building.PositionCoord, false, inst);
		}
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

	MachineState ghost_copy;
	if (ghost) {
		if (MachineState const * const prev = Shown_Lately(building, 2)) {
			ghost_copy = *prev;
		} else {
			ghost_copy.Deployed.Now.Share = 1.0f;
			ghost_copy.Deployed.Before.Share = 1.0f;
		}
	}
	MachineState & state = ghost ? ghost_copy : Advance(building, *type, model, *row);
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
	if (inst.Pose.Held) {
		GpuMeshPose::Settle_Feet(inst.Pose, GpuMeshPose::Biped_Gear(GpuMesh_Pivots(model), GpuMeshPose::Gait_Style(inst.Pose.GaitStyle), double(inst.Pose.StridePx)), left);
	}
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
	Set_Mesh_Clip(inst, clip);
	inst.ZAdjust = state.ZAdjust;
	inst.SteppedDepthKey = float(0x8000 - at.Y + inst.ZAdjust);

	// Light, cloak and shadow are the machine's as well (UnitClass::Draw_It): one on a hull lays its shadow on the ground, a walker's is shaped as its sprite's.
	Cell const cell = building.PositionCell;
	int const brightness = Map[cell].Display_Object_Brightness() + (Map[cell].IsOvershadowed ? -500 : 0) + Rule->ExtraUnitLight;
	Set_Light(building, building.TechnoClass::Apparent_Brightness(brightness), inst);
	if (!ghost) {
		StealthEngineClass::Model_Look(building, inst);
	}
	inst.Ghost = ghost;
	inst.GroundShadow = !ghost && !GpuMeshPose::Is_Walker(row->Rig);
	inst.CastShadow = !ghost && (inst.GroundShadow ? building.Cloak == UNCLOAKED : (type->IsTurretEquipped || inst.Share > 0.7f));
	inst.ShadowX = inst.DrawX;
	inst.ShadowY = inst.DrawY;
	inst.ShadowZAdjust = inst.ZAdjust;
	if (!ghost) {
		Stand_On(building.PositionCoord, false, inst);
		if (!inst.GroundShadow) {
			HullGround::Lay_Shadow(building, inst);
		}
	}

	bool const horde = !ghost && Horde::Is_Horde(building.House) && SpriteFx_Tag_Horde(building);
	bool const drawn = GpuMesh_Add_Instance(inst, ghost ? nullptr : &state.Shown);
	SpriteFx_Clear(horde);
	if (!drawn) {
		return(false);
	}
	if (ghost) {
		return(true);
	}

	std::memcpy(state.Model, inst.Name, sizeof(state.Model) - 1);
	state.ShownFrame = Frame;
	state.LastMeshPic = uint64_t(GpuMesh_Picture());
	state.LastYaw = yaw;
	state.Hull = inst.Vehicle.Hull;
	state.DrawPoint = at;
	Note_Cover(state.Last, state.Model, state.Shown.Nodes, state.Shown.NodeCount, ~0u);
	return(true);
}


double Vehicle3D::Foot_Height(bool on_bridge, double x, double y, double z)
{
	if (!on_bridge) {
		Coord const foot(int(std::lround(x / LEPTON_TO_MESH)), -int(std::lround(y / LEPTON_TO_MESH)), 0);
		if (Map.Is_Valid(foot.As_Cell())) {
			double const ground = HullGround::Height(foot);
			if (std::fabs(ground - z) * LEPTON_TO_MESH < GROUND_REACH) {
				return(ground * LEPTON_TO_MESH);
			}
		}
	}
	return(z * LEPTON_TO_MESH);
}


bool Vehicle3D::Shown_Hull(UnitClass const & unit, Matrix3D & hull)
{
	MachineState const * const state = Shown_Lately(unit, 2);
	if (state == NULL || !state->Tipped) {
		return(false);
	}
	float const (&m)[12] = state->Hull.M;
	hull = Matrix3D(m[0], m[1], m[2], m[3], m[4], m[5], m[6], m[7], m[8], m[9], m[10], m[11]);
	return(true);
}


void Vehicle3D::Foot_Shift(Coord const & drawn, float yaw, Point2D const & slide, float rest_x, float rest_y, float & x, float & y)
{
	x = 0.0f;
	y = 0.0f;
	Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(drawn);
	double const across = 0.70710678 * double(drawn.X - drawn.Y) * LEPTON_TO_MESH;
	bool const exact = RenderInterp::Shows_Rest();		// Else the draw point has lost half a pixel, taken over all places.
	double const right = across - double(pixel.X) - (exact ? 0.0 : std::clamp(across, -0.5, 0.5)) - double(slide.X) - double(rest_x);
	double const down = 0.35355339 * double(drawn.X + drawn.Y) * LEPTON_TO_MESH - 0.8660254 * double(drawn.Z) * LEPTON_TO_MESH - double(pixel.Y) - (exact ? 0.0 : 0.5)
		- double(slide.Y) - double(rest_y);
	if (std::fabs(right) < 16.0 && std::fabs(down) < 16.0) {
		double const east = 0.70710678 * right + 1.41421356 * down;
		double const north = 0.70710678 * right - 1.41421356 * down;
		double const c = std::cos(double(yaw));
		double const s = std::sin(double(yaw));
		x = float(c * east + s * north);
		y = float(-s * east + c * north);
	}
}


bool Vehicle3D::Packed_Up(UnitClass const & unit, char const * model)
{
	return(GpuMesh_Deploys(model) != nullptr && Stood_Here(unit, model) != NULL);
}


bool Vehicle3D::Kicks_Itself(UnitClass const & unit)
{
	MachineState const * const state = Enabled() ? Model_Lately(unit, SHOWN_LATELY) : NULL;
	GpuMeshPose::RigKind const rig = state != NULL ? GpuMesh_Rig(state->Model) : GpuMeshPose::RIG_NONE;
	return(rig == GpuMeshPose::RIG_TITAN || rig == GpuMeshPose::RIG_WOLVERINE);
}


void Vehicle3D::Note_Emp_Fire(UnitClass const & unit)
{
	auto it = _Machines.find(unit.ID);
	if (it != _Machines.end() && it->second.Owner == &unit) {
		it->second.EmpFireTime = RenderInterp::Game_Seconds();
	}
}

void Vehicle3D::Note_Walker(UnitClass const & unit, GpuMeshInstance const & inst, GpuMeshShown const & shown)
{
	if (_Machines.size() > 4096) {
		_Machines.clear();
	}
	// Its muzzles, its lamps and, should it die, its wreck are found from this.
	MachineState & state = _Machines[unit.ID];
	if (state.Owner != &unit) {
		state = MachineState();		// The number belonged to another machine.
	}
	state.Owner = &unit;
	std::memcpy(state.Model, inst.Name, sizeof(state.Model) - 1);
	state.Model[sizeof(state.Model) - 1] = '\0';
	state.ShownFrame = Frame;
	state.Last = unit.PositionCoord;
	state.Drawn = unit.PositionCoord;
	RenderInterp::Lerp(&unit, state.Drawn);
	state.LastYaw = inst.Pose.BodyYawRad;
	state.DrawPoint = Point2D(int(std::lround(inst.DrawX)), int(std::lround(inst.DrawY)));
	state.Lift = 0.0f;
	state.Hull = GpuMeshPose::Mat34::RotZ(inst.Pose.BodyYawRad);
	state.ZAdjust = inst.ZAdjust;
	state.LastMeshPic = uint64_t(GpuMesh_Picture());
	state.Shown = shown;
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
	body.X = float(state.DrawPoint.X) + state.RestX;
	body.Y = float(state.DrawPoint.Y) + state.RestY;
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


void Vehicle3D::Stand_On(Coord const & at, bool on_bridge, GpuMeshInstance & inst)
{
	if (!Map.In_Radar(at.As_Cell())) {
		return;
	}
	CellClass const & cell = Map[at.As_Cell()];
	inst.OnModel = Bridge3D::Road_Is_Model(cell, on_bridge);
	if (on_bridge && !inst.OnModel) {
		return;		// The picture of a deck lies by its depth.
	}
	int z = Map.Get_Height_GL(at);
	float soft = 0.0f;
	if (on_bridge) {
		z += cell.Bridge_Height_Leptons(at);
	} else {
		z += LowBridge3D::Lift_Leptons(cell, at.X & 0xFF, at.Y & 0xFF);
		if (GpuTerrain_Soft_Mesh_Active()) {
			soft = GpuTerrain_Soft_Delta_Levels(at.X, at.Y);
		}
	}
	inst.GroundLevel = (float(z) / float(LEVEL_LEPTON_H) + soft) * float(LEVEL_PIXEL_H_1);
}


void Vehicle3D::Ground_Normal(Coord const & at, bool on_bridge, bool floats, float out[3])
{
	WreckGround const ground = Ground_Under(at, on_bridge, floats);
	float nx = ground.Up[0];
	float ny = ground.Up[1];
	float nz = ground.Up[2];
	if (!on_bridge && !floats && GpuTerrain_Soft_Mesh_Active() && nz > 0.1f) {
		float dhx = 0.0f;
		float dhy = 0.0f;
		if (GpuTerrain_Soft_Residual_Grad(at.X, at.Y, dhx, dhy)) {
			float const sx = -nx / nz + dhx * SoftTerrain::LEVEL_PER_CELL;
			float const sy =  ny / nz + dhy * SoftTerrain::LEVEL_PER_CELL;
			float const x = -sx;
			float const y =  sy;
			float const len = std::sqrt(x * x + y * y + 1.0f);
			nx = x / len;
			ny = y / len;
			nz = 1.0f / len;
		}
	}
	out[0] = nx;
	out[1] = ny;
	out[2] = nz;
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
		found->second.SinceRail[burst & 1] = 0.0;
		if (Is_Mammoth(found->second.Model)) found->second.SinceRail[(burst ^ 1) & 1] = 0.0;
	}
}


bool Vehicle3D::Muzzle(TechnoClass const & object, bool railgun, int slot, int burst, Coord & muzzle)
{
	if (!Enabled()) {
		return(false);
	}
	MachineState * const state = Shown_Lately(object, SHOWN_LATELY);
	if (state == NULL) {
		return(Muzzle_Out_Of_Sight(object, railgun, slot, burst, muzzle));
	}
	if (object.RTTI == RTTI_BUILDING) {
		GpuMeshPose::DeployRow const * const row = GpuMesh_Deploys(state->Model);
		return(row != nullptr && Deployed_Muzzle(*state, *row, burst, muzzle));
	}
	GpuMeshPose::MuzzlePlace const * const place = GpuMeshPose::Find_Muzzle(state->Model, railgun, slot);
	if (place == nullptr) {
		return(false);
	}
	unsigned shot = 0;
	int const side = GpuMeshPose::Muzzle_Side(*place, burst, state->Shots[railgun ? 1 : 0], shot);
	if (!Muzzle_At(*state, railgun, side, shot, Stands_At(object), muzzle, slot)) {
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


bool Vehicle3D::Lamp_Stand(TechnoClass const & object, GpuMeshPose::LampSpot const & spot, Coord const & at, LampStand & stand)
{
	stand = LampStand();
	MachineState const * const state = Enabled() ? Model_Lately(object, SHOWN_LATELY) : NULL;
	uint64_t const picture = uint64_t(GpuMesh_Picture());
	if (state == NULL || picture - state->LastMeshPic > 1u) {
		return(false);
	}
	int count = 0;
	int parents[GpuMeshPose::RIG_NODES_MAX];
	float pivots[GpuMeshPose::RIG_NODES_MAX][3];
	char const * names[GpuMeshPose::RIG_NODES_MAX];
	if (!GpuMesh_Node_List(state->Model, count, parents, pivots, names)) {
		return(false);
	}
	char const * const on = spot.OnTurret ? "turret" : spot.Node;
	int node = 0;
	while (on != nullptr && node < count && std::strcmp(names[node], on) != 0) {
		node++;
	}
	if (node >= count) {
		return(false);
	}
	float left[3];
	float right[3];
	float aim = 0.0f;
	GpuMeshPose::Lamp_Points(spot, node, parents, pivots, state->Shown.Nodes, left, right, aim);
	float const lift = state->Lift / GpuMeshPose::SIN_60;
	stand.Left = World_Place(at, left[0], left[1], left[2] + lift);
	stand.Right = World_Place(at, right[0], right[1], right[2] + lift);
	stand.Aim = aim;
	if (state->LastMeshPic == picture) {
		GpuMeshPose::Project_Lamp_Px(float(state->DrawPoint.X), float(state->DrawPoint.Y), left, stand.LeftPx);
		GpuMeshPose::Project_Lamp_Px(float(state->DrawPoint.X), float(state->DrawPoint.Y), right, stand.RightPx);
		stand.HasPx = true;
	}
	return(true);
}


bool Vehicle3D::Nozzles(UnitClass const & unit, Coord (&out)[2])
{
	MachineState const * const state = Enabled() ? Shown_Lately(unit, SHOWN_LATELY) : NULL;
	return(state != NULL && Muzzle_At(*state, false, 0, 0u, Stands_At(unit), out[0]) && Muzzle_At(*state, false, 1, 0u, Stands_At(unit), out[1]));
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


void Vehicle3D::Turning_Circle(UnitClass const & unit, double & radius, double & axle)
{
	MachineState const * const state = Enabled() ? Shown_Lately(unit, SHOWN_LATELY) : NULL;
	float r, a;
	GpuMeshPose::Turning_Circle((state != NULL) ? GpuMesh_Vehicle_Parts(state->Model) : nullptr, unit.Class->Speed != SPEED_TRACK, r, a);
	radius = double(r) / LEPTON_TO_MESH;
	axle = double(a) / LEPTON_TO_MESH;
}


bool Vehicle3D::Track_Gauge(TechnoClass const & object, int & left_lep, int & right_lep, int & contact_lep)
{
	if (!Enabled() || object.TClass == NULL) {
		return(false);
	}
	// Out of view as well: a track that begins there would change its width where the vehicle was first drawn.
	MachineState const * const state = Shown_Lately(object, SHOWN_LATELY);
	char const * const model = (state != NULL) ? state->Model : Look(object, object.TClass->Graphic_Name());
	GpuMeshPose::VehicleParts const * const parts = (model != nullptr) ? GpuMesh_Vehicle_Parts(model) : nullptr;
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


void Vehicle3D::Note_Twin_Beam(Coord const & muzzle)
{
	if (!_BeamShifts.empty()) {
		_BeamShifts.back().Twin = muzzle - _BeamShifts.back().Start;
		_BeamShifts.back().HasTwin = true;
	}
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
	flash.Shift = muzzle - (at + RenderInterp::Aside_Of(anim.xObject));		// It is drawn with its host as it is.
}


void Vehicle3D::Note_Struck(AnimClass const & anim, Coord const & shift)
{
	if (shift != Coord(0, 0, 0)) {
		Remember(_StruckShifts, anim.ID, &anim).Shift = shift;
	}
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


// The beam a particle here belongs to and how far along it this is, 1 at its end; NULL for one that belongs to none.
static BeamShift const * Beam_Near(Coord const & place, double & along_share)
{
	double nearest = BEAM_NEAR;
	BeamShift const * out = NULL;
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
			along_share = share;
			out = &beam;
		}
	}
	return(out);
}


Coord Vehicle3D::Beam_Place(Coord const & place)
{
	double share = 0.0;
	BeamShift const * const beam = Beam_Near(place, share);
	return((beam != NULL) ? place + Share(beam->Shift, 1.0 - share) : place);
}


bool Vehicle3D::Twin_Place(Coord const & place, Coord & twin)
{
	double share = 0.0;
	BeamShift const * const beam = Beam_Near(place, share);
	if (beam == NULL || !beam->HasTwin) {
		return(false);
	}
	twin = place + Share(beam->Twin, 1.0 - share);
	return(true);
}


Coord Vehicle3D::Shot_Place(BulletClass const & bullet)
{
	ShotShift const * const shot = Follow(bullet);
	return((shot != nullptr) ? bullet.PositionCoord + shot->Is : bullet.PositionCoord);
}


Coord Vehicle3D::Shot_Drift(BulletClass const & bullet)
{
	ShotShift const * const shot = Follow(bullet);
	return((shot != nullptr) ? shot->Is - shot->Was : Coord(0, 0, 0));
}


Coord Vehicle3D::Strike_Shift(BulletClass const & bullet, Coord const & at)
{
	ObjectClass const * const target = Target_Of(bullet);
	Coord const aside = RenderInterp::Aside_Of(target);
	if (aside != Coord(0, 0, 0) && Length(target->Target_Coord() - at) <= STRUCK_NEAR) {
		return(aside);
	}
	ShotShift const * const shot = Recall(_ShotShifts, bullet.ID, &bullet);
	return((shot != nullptr) ? Share(shot->Aside, shot->Gone) : Coord(0, 0, 0));
}


Coord Vehicle3D::Struck_Shift(AnimClass const & anim)
{
	ShotShift * const struck = Recall(_StruckShifts, anim.ID, &anim);
	if (struck == nullptr) {
		return(Coord(0, 0, 0));
	}
	struck->Fired = Frame;		// For as long as it plays.
	return(struck->Shift);
}


bool Vehicle3D::Anim_Shift(AnimClass const & anim, int & dx, int & dy, int & dz)
{
	if (RenderInterp::Host_Shift(anim.xObject, dx, dy, dz)) {
		return(true);
	}
	Coord const shift = Struck_Shift(anim);
	dx = shift.X;
	dy = shift.Y;
	dz = shift.Z;
	return(shift != Coord(0, 0, 0));
}


float Vehicle3D::Shot_Left(BulletClass const & bullet)
{
	ShotShift const * const shot = Follow(bullet);
	return((shot != nullptr) ? float(shot->Left) : 0.0f);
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
		return(false);		// The walkers fall in their own way (Take_Walker_Wreck).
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


bool Vehicle3D::Take_Walker_Wreck(UnitClass const & unit, Coord const & at, float side, float lean, float phase, WreckModel & out)
{
	out = WreckModel();
	if (!Enabled() || unit.Class == NULL) {
		return(false);
	}
	char name[sizeof(out.Name)] = {};
	GpuMeshShown shown;
	Coord drawn = at;
	MachineState const * const state = Shown_Lately(unit, SHOWN_LATELY);
	if (state != NULL) {
		std::memcpy(name, state->Model, sizeof(name) - 1);
		shown = state->Shown;
		drawn = GpuMeshPose::Is_Walker(GpuMesh_Rig(name)) ? state->Drawn : state->Last;
	} else {
		// It died out of sight and may come into view: the model as it stands still.
		std::string const look = Look(unit, unit.Class->Graphic_Name());
		std::strncpy(name, look.c_str(), sizeof(name) - 1);
	}
	GpuMeshPose::RigKind const rig = GpuMesh_Rig(name);
	bool const defender = rig == GpuMeshPose::RIG_CORE_DEFENDER;
	if (!GpuMesh_Has_Model(name) || (!GpuMeshPose::Is_Walker(rig) && !defender)) {
		return(false);
	}
	if (state == NULL) {
		float const yaw = float(VoxelFacing::Exact_Radian(unit.PrimaryFacing.Current()));
		GpuMeshInstance inst;
		std::strncpy(inst.Name, name, sizeof(inst.Name) - 1);
		inst.Pose.BodyYawRad = yaw;
		inst.Defender.Hull = GpuMeshPose::Mat34::RotZ(yaw);
		if (!GpuMesh_Pose(inst, shown)) {
			return(false);
		}
	}
	WalkerWreck::Plan const plan = WalkerWreck::Plan_Of(rig, shown.NodeCount, GpuMesh_Pivots(name));
	if (plan.Legs <= 0) {
		return(false);
	}
	// It goes on from the place it was last drawn at, which may be a tick or two behind the game's.
	Coord const off = drawn - at;
	if (std::abs(off.X) < CELL_LEPTON_W / 2 && std::abs(off.Y) < CELL_LEPTON_W / 2 && std::abs(off.Z) < CELL_LEPTON_W / 2) {
		for (int n = 0; n < shown.NodeCount; ++n) {
			shown.Nodes[n].M[3] += float(double(off.X) * LEPTON_TO_MESH);
			shown.Nodes[n].M[7] -= float(double(off.Y) * LEPTON_TO_MESH);
			shown.Nodes[n].M[11] += float(double(off.Z) * LEPTON_TO_MESH);
		}
	}
	Fill_Wreck(unit, name, shown, Matrix3D(true), at, false, out);
	out.Below = 0.0f;		// Its feet stand on the ground; the fall itself keeps the rest out of it.
	out.Walks = true;
	out.Heading = Fall_Heading(plan, shown.Nodes, at, out.OnBridge, side, lean);
	out.Phase = phase;
	if (defender) {
		out.LeftOut = (1u << GpuMeshPose::CDN_GUN) | (1u << GpuMeshPose::CDN_SHELL_L) | (1u << GpuMeshPose::CDN_SHELL_R);
	}
	return(true);
}


bool Vehicle3D::Draw_Walker_Wreck(WreckModel const & wreck, float seconds, Coord const & at, WreckLook const & look)
{
	if (!Breaks(wreck) || !wreck.Walks) {
		return(false);
	}
	Coord stood = at;
	stood.Z += look.Sunk;
	GpuMeshPose::Mat34 nodes[GpuMeshPose::RIG_NODES_MAX];
	Pose_Fallen(wreck.Name, wreck.Nodes, wreck.NodeCount, wreck.Heading, wreck.Phase, seconds, Ground_Under(stood, wreck.OnBridge, false), stood, nodes);
	unsigned const parts[1] = { 0u };		// It lies on the ground already.
	return(Add_Wreck(wreck, nodes, parts, wreck.LeftOut, at, look));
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
	unsigned const left_out = (with_turret ? 0u : wreck.Turret) | wreck.LeftOut;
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
	WreckModel loose = wreck;
	loose.Below = 0.0f;		// Only the hull was dug in.
	return(Add_Wreck(loose, nodes, parts, ((1u << wreck.NodeCount) - 1u) & ~wreck.Turret, at, look));
}


bool Vehicle3D::Draw_Wreck_Scrap(WreckModel const & wreck, VoxelAnimTypeClass const & type, Matrix3D const & turned, Coord const & at, WreckLook const & look)
{
	if (wreck.Name[0] == '\0' || !Enabled() || !GpuMesh_Has_Room()) {
		return(false);
	}
	bool used_fallback = false;
	char const * const model = Resolve_Voxel_Anim_Model(type, used_fallback);
	if (model == nullptr) {
		return(false);
	}
	GpuMeshInstance inst;
	std::strncpy(inst.Name, model, sizeof(inst.Name) - 1);
	GpuMeshShown shown;
	if (!GpuMesh_Pose(inst, shown) || shown.NodeCount <= 0) {
		return(false);
	}
	WreckModel piece;
	std::strncpy(piece.Name, model, sizeof(piece.Name) - 1);
	piece.NodeCount = shown.NodeCount;
	std::copy(shown.Nodes, shown.Nodes + shown.NodeCount, piece.Nodes);
	std::copy(wreck.Tint, wreck.Tint + 3, piece.Tint);
	std::memcpy(piece.HouseRamp, wreck.HouseRamp, sizeof(piece.HouseRamp));
	return(Draw_Wreck(piece, turned, true, at, look));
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


namespace {

void Preload_Vehicles(bool scenario)
{
	auto const ask = [scenario](TechnoClass const & object, char const * name) {
		GpuMesh_Has_Model(name);
		if (scenario) {
			// Resolve_Look also requests the alternate rig before checking compatibility.
			Resolve_Look(object, name);
		} else {
			GpuMesh_Has_Model(Second_Name(name));
		}
	};
	std::vector<bool> asked(size_t(std::max(UnitTypes.Count(), 0)), false);
	for (int i = 0; i < Units.Count(); ++i) {
		UnitClass const * unit = Units[i];
		if (!unit || !unit->Class || (scenario && !unit->IsActive)) continue;
		auto const & type = *unit->Class;
		size_t const id = size_t(type.HeapID);
		if (!scenario && !type.IsToHarvest && id < asked.size()) {
			if (asked[id]) continue;		// Another one of its kind has asked for the same files.
			asked[id] = true;
		}
		ask(*unit, type.Graphic_Name());
		char water[32];
		bool const water_hull = scenario && type.AuxVoxel.VoxLib && !std::strcmp(type.IniName, "APC");
		if ((type.IsWaterAlt || type.WaterVoxel.VoxLib || water_hull) && VoxelAlt::Format_Part_Name(type.Graphic_Name(), "W", water, sizeof(water))) {
			ask(*unit, water);
		}
		if (type.IsToHarvest && Rule && Rule->UnloadingHarvester) {
			ask(*unit, Rule->UnloadingHarvester->Graphic_Name());
			if (char const * const tank = GpuMeshPose::Harvester_Tank(Resolve_Look(*unit, Rule->UnloadingHarvester->Graphic_Name()))) {
				GpuMesh_Has_Model(tank);
			}
		}
	}
	for (int i = 0; i < Buildings.Count(); ++i) {
		BuildingClass const * building = Buildings[i];
		if (!building || (scenario && !building->IsActive)) continue;
		if (Is_Landmine(*building)) {
			GpuMesh_Has_Model("LANDMINE");
		} else if (auto const * type = Machine_Type(*building)) {
			ask(*building, type->Graphic_Name());
		}
	}
	for (int i = 0; i < Aircraft.Count(); ++i) {
		AircraftClass const * plane = Aircraft[i];
		if (!plane || !plane->Class || (scenario && !plane->IsActive)) continue;
		ask(*plane, plane->Class->Graphic_Name());
	}
}

void Preload_TaskForce_Vehicles(void)
{
	std::unordered_set<MissionPreload::TypeSideKey, MissionPreload::TypeSideHash> action_teams;
	for (int i = 0; i < Actions.Count(); ++i) {
		if (Actions[i] != nullptr && Actions[i]->Team != nullptr) {
			MissionPreload::Mark_Seen(action_teams, Actions[i]->Team);
		}
	}
	std::unordered_set<MissionPreload::TypeSideKey, MissionPreload::TypeSideHash> seen;
	for (int i = 0; i < TeamTypes.Count(); ++i) {
		TeamTypeClass const * const tt = TeamTypes[i];
		if (tt == nullptr || tt->TaskForce == nullptr) continue;
		if (!MissionPreload::Should_Preload_Team(tt->Scope == SCOPE_LOCAL, action_teams.count({ reinterpret_cast<std::uint64_t>(tt), false }) != 0)) continue;
		TaskForceClass const & tf = *tt->TaskForce;
		for (int m = 0; m < tf.ClassCount && m < MAX_TEAM_CLASSCOUNT; ++m) {
			TechnoTypeClass const * const tech = tf.Members[m].Class;
			if (tech == nullptr) continue;
			if (tech->RTTI != RTTI_UNITTYPE && tech->RTTI != RTTI_AIRCRAFTTYPE) continue;
			if (!MissionPreload::Mark_Seen(seen, tech)) continue;
			char const * const gname = tech->Graphic_Name();
			GpuMesh_Has_Model(gname);
			GpuMesh_Has_Model(Second_Name(gname));
			if (tech->RTTI == RTTI_UNITTYPE) {
				auto const * const utype = static_cast<UnitTypeClass const *>(tech);
				char water[32];
				bool const water_hull = utype->AuxVoxel.VoxLib && !std::strcmp(utype->IniName, "APC");
				if ((utype->IsWaterAlt || utype->WaterVoxel.VoxLib || water_hull) && VoxelAlt::Format_Part_Name(gname, "W", water, sizeof(water))) {
					GpuMesh_Has_Model(water);
					GpuMesh_Has_Model(Second_Name(water));
				}
				if (utype->IsToHarvest && Rule && Rule->UnloadingHarvester) {
					char const * const hg = Rule->UnloadingHarvester->Graphic_Name();
					GpuMesh_Has_Model(hg);
					GpuMesh_Has_Model(Second_Name(hg));
				}
			}
		}
	}
}

}	// namespace


void Vehicle3D::Preload_Scenario(void)
{
	if (!GpuMesh_Available()) return;
	Preload_Vehicles(true);
	Preload_TaskForce_Vehicles();
	for (char const * name : { "MCV", "NMCV", "NLPST", "HARV", "APC", "SAPC", "ORCA", "ORCABOMB", "CRATE3D", "CRATE3D_F", "DPOD" }) {
		GpuMesh_Has_Model(name);
	}
	for (int i = 0; i < VoxelAnimTypes.Count(); i++) {
		if (VoxelAnimTypes[i] != NULL) {
			bool unused_fallback = false;
			Resolve_Voxel_Anim_Model(*VoxelAnimTypes[i], unused_fallback);
		}
	}
}


void Vehicle3D::Preload(void)
{
	static unsigned last = 0;
	unsigned const clock = Spawner_Render_Clock_Ms();
	if (!Enabled() || clock - last < 1000u) {
		return;
	}
	last = clock;
	GpuMeshAsking const ahead(GpuMeshAsking::AHEAD);
	Preload_Vehicles(false);
	for (int i = 0; i < VoxelAnimTypes.Count(); i++) {
		if (VoxelAnimTypes[i] != NULL) {
			bool unused_fallback = false;
			Resolve_Voxel_Anim_Model(*VoxelAnimTypes[i], unused_fallback);
		}
	}
}


void Vehicle3D::Note_Transport_Board(UnitClass const & transport, InfantryClass const & passenger)
{
	if (ScenarioInit || !Is_Eligible_Ground_Transport(transport)) {
		return;
	}
	double const now_s = RenderInterp::Seen_Seconds();
	_TransportSyncDirty = true;
	Trigger_Transport_Door(transport, now_s);
	_TransportSyncDirty = true;
	if (CarrierWalk::Board(transport, passenger)) {
		return;
	}

	// Suppress human-silhouette boarding ghosts for quadrupeds and wildlife while keeping the rear door animation.
	if (Is_Quadruped_Or_Animal_Infantry(passenger)) {
		return;
	}

	int const t_id = transport.ID;
	int const p_id = passenger.ID;
	for (TransportGhostEntry const & existing : _TransportGhosts) {
		if (existing.Used && existing.TransportId == t_id && existing.PassengerId == p_id && existing.TriggerFrame == Frame) {
			return;
		}
	}

	Coord t_world;
	GpuMeshPose::Mat34 hull;
	float lift_px = 0.0f;
	GpuMeshPose::TransportDoorPlace place;
	Resolve_Transport_Pose(transport, t_world, hull, lift_px, place);

	Coord inf_pos = passenger.Center_Coord();
	RenderInterp::Lerp(&passenger, inf_pos);

	// Express soldier offset in the transport hull's local XY mesh frame so boarding always steps up the rear ramp.
	float const dx_mesh = float(double(inf_pos.X - t_world.X) * LEPTON_TO_MESH);
	float const dy_mesh = -float(double(inf_pos.Y - t_world.Y) * LEPTON_TO_MESH);
	GpuMeshPose::Mat34 const inv_rot = GpuMeshPose::Rotation_Inverse(hull);
	float rel_x = 0.0f, rel_y = 0.0f, rel_z = 0.0f;
	inv_rot.Rotate_Vec(dx_mesh, dy_mesh, 0.0f, rel_x, rel_y, rel_z);

	uint32_t h = uint32_t(p_id) * 2654435761u ^ uint32_t(t_id) * 2246822519u ^ uint32_t(Frame) * 3266489917u;
	h ^= h >> 16;
	h *= 0x85EBCA6Bu;
	h ^= h >> 13;
	float const jitter = float(h & 0xFFFFu) / 65535.0f;

	float const out_sign = place.Front ? 1.0f : -1.0f;
	float const ramp_len = std::max(std::hypot(place.LeanX, place.TopZ - place.HingeZ), 6.0f);
	float const ramp_foot_x = place.HingeX + out_sign * ramp_len * 0.96f;
	float const start_lx = place.Front
		? std::clamp(std::max(rel_x, ramp_foot_x + 1.2f * jitter), ramp_foot_x, ramp_foot_x + 9.0f)
		: std::clamp(std::min(rel_x, ramp_foot_x - 1.2f * jitter), ramp_foot_x - 9.0f, ramp_foot_x);
	float const lateral_y = std::clamp(rel_y * 0.55f + (jitter - 0.5f) * 1.8f, -place.HalfWidth * 0.72f, place.HalfWidth * 0.72f);

	float wx = 0.0f, wy = 0.0f, wz = 0.0f;
	hull.Transform_Point(start_lx, lateral_y, place.GroundZ, wx, wy, wz);
	Coord start_world = World_Place(t_world, wx, wy, wz + lift_px / GpuMeshPose::SIN_60);
	if (!transport.IsOnBridge && Map.Is_Valid(start_world.As_Cell())) {
		int const gz = Map.Get_Height_GL(start_world);
		if (std::abs(gz - start_world.Z) <= LEVEL_LEPTON_H) {
			start_world.Z = gz;
		}
	}

	TransportGhostEntry & ghost = _TransportGhosts[_TransportGhostHead];
	_TransportGhostHead = (_TransportGhostHead + 1) % MAX_TRANSPORT_GHOSTS;
	ghost = TransportGhostEntry();
	ghost.Used = true;
	ghost.TransportId = t_id;
	ghost.UnitTypeId = (transport.Class != NULL) ? transport.Class->HeapID : -1;
	ghost.PassengerId = p_id;
	ghost.TriggerFrame = Frame;
	ghost.Seed = h;
	ghost.StartTimeS = now_s;
	ghost.StartWorld = start_world;
	ghost.LateralMeshY = lateral_y;

	LightConvertClass const * drawer = dynamic_cast<LightConvertClass const *>(passenger.Object_Converter());
	if (drawer == nullptr && passenger.House != NULL && passenger.House->Scheme >= 0
		&& passenger.House->Scheme < ColorSchemes.Count() && ColorSchemes[passenger.House->Scheme] != NULL) {
		drawer = ColorSchemes[passenger.House->Scheme]->Converter;
	}
	if (drawer != nullptr && (drawer->TcLighting.ramp[11][0] | drawer->TcLighting.ramp[11][1] | drawer->TcLighting.ramp[11][2]) != 0) {
		for (int c = 0; c < 3; ++c) {
			ghost.Color[c] = std::clamp(float(drawer->TcLighting.ramp[11][c]) / 255.0f, 0.08f, 1.0f);
			ghost.Accent[c] = std::clamp(float(drawer->TcLighting.ramp[14][c]) / 255.0f, 0.12f, 1.0f);
		}
	}
	if (passenger.Class != NULL) {
		ghost.IsCyborg = passenger.Class->IsCyborg;
		ghost.IsQuadruped = false;
		bool const is_jj = passenger.Class->IsJumpJet;
		ghost.HeightScale = ghost.IsCyborg ? 1.16f : (is_jj ? 1.06f : 1.0f);
		ghost.WidthScale = ghost.IsCyborg ? 1.14f : (is_jj ? 1.08f : 1.0f);
		if (ghost.IsCyborg) {
			ghost.Accent[0] = 0.88f;
			ghost.Accent[1] = 0.28f;
			ghost.Accent[2] = 0.18f;
		}
	}
}


void Vehicle3D::Note_Transport_Exit(UnitClass const & transport, InfantryClass const & passenger)
{
	if (ScenarioInit || !Is_Eligible_Ground_Transport(transport)) {
		return;
	}
	double const now_s = RenderInterp::Seen_Seconds();
	_TransportSyncDirty = true;
	bool const walks = CarrierWalk::Leave(transport, passenger);
	Trigger_Transport_Door(transport, now_s);
	_TransportSyncDirty = true;
	if (walks) {
		return;
	}

	Coord t_world;
	GpuMeshPose::Mat34 hull;
	float lift_px = 0.0f;
	GpuMeshPose::TransportDoorPlace place;
	Resolve_Transport_Pose(transport, t_world, hull, lift_px, place);

	Coord inf_pos = passenger.Center_Coord();
	RenderInterp::Lerp(&passenger, inf_pos);
	float const dx_mesh = float(double(inf_pos.X - t_world.X) * LEPTON_TO_MESH);
	float const dy_mesh = -float(double(inf_pos.Y - t_world.Y) * LEPTON_TO_MESH);
	GpuMeshPose::Mat34 const inv_rot = GpuMeshPose::Rotation_Inverse(hull);
	float rel_x = 0.0f, rel_y = 0.0f, rel_z = 0.0f;
	inv_rot.Rotate_Vec(dx_mesh, dy_mesh, 0.0f, rel_x, rel_y, rel_z);
	if (!GpuMeshPose::Transport_Exit_Slide_Clear(place, rel_x, rel_y)) {
		return;
	}

	uint32_t const h = uint32_t(passenger.ID) * 2654435761u ^ uint32_t(Frame) * 40503u;
	float const lateral_y = (float(h & 0xFFu) / 255.0f - 0.5f) * (place.HalfWidth * 1.1f);
	float const out_sign = place.Front ? 1.0f : -1.0f;
	float const exit_lx = place.HingeX + out_sign * 2.6f;
	float const exit_lz = 0.45f * place.HingeZ + 0.55f * place.GroundZ;
	float wx = 0.0f, wy = 0.0f, wz = 0.0f;
	hull.Transform_Point(exit_lx, lateral_y, exit_lz, wx, wy, wz);
	Coord const door_world = World_Place(t_world, wx, wy, wz + lift_px / GpuMeshPose::SIN_60);

	int const inf_id = passenger.ID;
	int const inf_type_id = (passenger.Class != NULL) ? passenger.Class->HeapID : -1;
	int slot = -1;
	for (int i = 0; i < MAX_TRANSPORT_EXITS; ++i) {
		if (_TransportExits[i].Used && _TransportExits[i].InfantryId == inf_id) {
			slot = i;
			break;
		}
	}
	if (slot < 0) {
		slot = _TransportExitHead;
		_TransportExitHead = (_TransportExitHead + 1) % MAX_TRANSPORT_EXITS;
	}
	TransportExitEntry & ex = _TransportExits[slot];
	ex = TransportExitEntry();
	ex.Used = true;
	ex.InfantryId = inf_id;
	ex.InfTypeId = inf_type_id;
	ex.TransportId = transport.ID;
	ex.TransportTypeId = (transport.Class != NULL) ? transport.Class->HeapID : -1;
	ex.TriggerFrame = Frame;
	ex.StartTimeS = now_s;
	ex.DoorWorld = door_world;
	_TransportSyncDirty = true;
}


bool Vehicle3D::Transport_Exit_Visual_Offset(InfantryClass const & inf, float & out_dx_px, float & out_dy_px)
{
	out_dx_px = 0.0f;
	out_dy_px = 0.0f;
	if (!Enabled() || !GpuCfx_Recording() || GpuSprite_Ghost_Open() || GpuSprite_Hidden_Outline_Open()
		|| TacticalMap == nullptr || !inf.IsActive || inf.IsInLimbo || inf.Strength <= 0
		|| inf.CurrentTube >= 0 || inf.HeightAGL < 0 || inf.In_Which_Layer() == LAYER_UNDERGROUND
		|| inf.Visual_Character() == VISUAL_HIDDEN) {
		return(false);
	}
	double const now_s = RenderInterp::Seen_Seconds();
	Sync_And_Advance_Transport_Pools(now_s);

	int const inf_id = inf.ID;
	int const inf_type_id = (inf.Class != NULL) ? inf.Class->HeapID : -1;
	for (TransportExitEntry & ex : _TransportExits) {
		if (!ex.Used || ex.InfantryId != inf_id) {
			continue;
		}
		if (ex.InfTypeId >= 0 && inf_type_id >= 0 && ex.InfTypeId != inf_type_id) {
			ex.Used = false;
			return(false);
		}
		float const elapsed = float(now_s - ex.StartTimeS);
		if (elapsed < 0.0f || elapsed >= TRANSPORT_EXIT_DURATION_S) {
			ex.Used = false;
			return(false);
		}
		UnitClass const * const transport = Find_Live_Transport_By_Id(ex.TransportId, ex.TransportTypeId);
		if (transport == nullptr || !Transport_Visible_To_Player(*transport) || !Coord_Visible_To_Player(ex.DoorWorld)) {
			ex.Used = false;
			return(false);
		}
		float const u = std::clamp(elapsed / TRANSPORT_EXIT_DURATION_S, 0.0f, 1.0f);
		float const inv = 1.0f - u;
		float const weight = inv * inv;

		Coord inf_now = inf.Center_Coord();
		RenderInterp::Lerp(&inf, inf_now);
		if (!Coord_Visible_To_Player(inf_now)) {
			return(false);
		}
		if (std::max(std::abs(inf_now.X - ex.DoorWorld.X), std::abs(inf_now.Y - ex.DoorWorld.Y)) > 2 * CELL_LEPTON_W) {
			ex.Used = false;
			return(false);
		}
		Point2D const door_px = TacticalMap->Coord_To_Pixel_Absolute(ex.DoorWorld);
		Point2D const now_px = TacticalMap->Coord_To_Pixel_Absolute(inf_now);
		float const raw_dx = float(door_px.X - now_px.X);
		float const raw_dy = float(door_px.Y - now_px.Y);
		// Slight downward ramp-step arc as boots drop from the rear sill onto the ground.
		float const step_hop = -1.6f * (4.0f * u * (1.0f - u));
		out_dx_px = std::clamp(raw_dx * weight, -52.0f, 52.0f);
		out_dy_px = std::clamp(raw_dy * weight + step_hop, -40.0f, 40.0f);
		return(std::fabs(out_dx_px) >= 0.25f || std::fabs(out_dy_px) >= 0.25f);
	}
	return(false);
}


float Vehicle3D::Transport_Door_Amount(UnitClass const & transport)
{
	if (!Enabled()) {
		return(0.0f);
	}
	Sync_And_Advance_Transport_Pools(RenderInterp::Seen_Seconds());
	int const id = transport.ID;
	int const type_id = (transport.Class != NULL) ? transport.Class->HeapID : -1;
	for (TransportDoorEntry const & d : _TransportDoors) {
		if (d.Used && d.TransportId == id && (d.UnitTypeId < 0 || d.UnitTypeId == type_id)) {
			return(std::clamp(d.Motion.Open, 0.0f, 1.0f));
		}
	}
	return(0.0f);
}


bool Vehicle3D::Ramp(UnitClass const & transport, RampPlace & ramp)
{
	if (!Enabled() || transport.IsOnBridge || transport.Cloak != UNCLOAKED || transport.Visual_Character() != VISUAL_NORMAL
		|| !Is_Eligible_Ground_Transport(transport) || !Transport_Visible_To_Player(transport)) {
		return(false);
	}
	MachineState const * const state = Shown_Lately(transport, 2);
	CarrierWalkMath::Carrier carrier;
	if (state == NULL || !CarrierWalkMath::Find(state->Model, carrier) || GpuMesh_Node(state->Model, "ramp") < 0
		|| !Map.Is_Valid(transport.PositionCell) || Map[transport.PositionCell].Land_Type() == LAND_WATER) {
		return(false);
	}
	ramp.World = state->Last;
	ramp.Hull = state->Hull;
	ramp.Lift = state->Lift / GpuMeshPose::SIN_60;
	ramp.Carrier = carrier;
	return(true);
}


void Vehicle3D::Open_Ramp(UnitClass const & transport)
{
	Trigger_Transport_Door(transport, RenderInterp::Seen_Seconds());
}


bool Vehicle3D::Drives(UnitClass const & transport)
{
	return(Is_Transport_Moving(transport));
}


UnitClass const * Vehicle3D::Find_Carrier(int id)
{
	return(Find_Live_Transport_By_Id(id, -1));
}


int Vehicle3D::Transport_Doors_For_Fx(
	TransportDoorFx * out_doors,
	int max_doors,
	TransportGhostFx * out_ghosts,
	int max_ghosts,
	int * out_ghost_count)
{
	if (out_ghost_count != nullptr) {
		*out_ghost_count = 0;
	}
	if (out_doors == nullptr || max_doors <= 0 || !Enabled() || !GpuCfx_Recording() || GpuSprite_Ghost_Open() || TacticalMap == nullptr) {
		return(0);
	}
	double const now_s = RenderInterp::Seen_Seconds();
	Sync_And_Advance_Transport_Pools(now_s);

	int door_count = 0;
	int ghost_count = 0;

	for (TransportDoorEntry & d : _TransportDoors) {
		if (!d.Used || !d.Motion.Active() || door_count >= max_doors) {
			continue;
		}
		UnitClass const * const unit = Find_Live_Transport_By_Id(d.TransportId, d.UnitTypeId);
		if (unit == nullptr) {
			d.Used = false;
			continue;
		}
		if (!Transport_Visible_To_Player(*unit)) {
			continue;
		}
		if (unit->Cloak != UNCLOAKED || unit->Visual_Character() != VISUAL_NORMAL) {
			continue;
		}

		// Require a mesh submission on the current GpuMesh_Picture() so paused, culled, or fogged transports never reuse stale screen-space DrawPoint.
		MachineState const * const state = Shown_This_Picture(*unit);
		if (state == NULL || state->Model[0] == '\0' || !Stands_In(*unit, state->Model)) {
			continue;
		}

		GpuMeshPose::VehicleParts const * const parts = GpuMesh_Vehicle_Parts(state->Model);
		GpuMeshPose::TransportDoorPlace const place = Resolve_Transport_Door_Place(state->Model, parts);

		TransportDoorFx & fx = out_doors[door_count++];
		fx = TransportDoorFx();
		fx.TransportId = d.TransportId;
		fx.WorldCoord = state->Last;
		fx.DrawPoint = state->DrawPoint;
		fx.ZAdjust = state->ZAdjust;
		fx.LiftPx = state->Lift;
		fx.Hull = state->Hull;
		fx.HingeX = place.HingeX;
		fx.HalfWidth = place.HalfWidth;
		fx.HingeZ = place.HingeZ;
		fx.TopZ = place.TopZ;
		fx.GroundZ = place.GroundZ;
		fx.LeanX = place.LeanX;
		fx.Front = place.Front;
		fx.Open = std::clamp(d.Motion.Open, 0.0f, 1.0f);
		fx.CabinGlow = std::clamp(std::sin(fx.Open * 0.5f * GpuMeshPose::PI_F), 0.0f, 1.0f);
		fx.HasRiggedRamp = (parts != nullptr && parts->HasTransportDoor)
			|| (_stricmp(state->Model, "MNTK") == 0 && GpuMesh_Node(state->Model, "ramp") >= 0);
		fx.Moving = Is_Transport_Moving(*unit);

		Cell const cell = unit->Get_Cell();
		int const raw_br = Map.Is_Valid(cell)
			? (Map[cell].Display_Object_Brightness() + (Map[cell].IsOvershadowed ? -500 : 0) + Rule->ExtraUnitLight)
			: 1000;
		fx.CellLight = std::clamp(float(unit->Apparent_Brightness(raw_br)) / 1000.0f, 0.10f, 2.0f);

		// Derive subtle faction-matched steel ramp tint from the transport's own house palette ramp.
		fx.ArmorTint[0] = 0.40f;
		fx.ArmorTint[1] = 0.42f;
		fx.ArmorTint[2] = 0.40f;
		LightConvertClass const * const drawer = dynamic_cast<LightConvertClass const *>(unit->Object_Converter());
		if (drawer != nullptr && (drawer->TcLighting.ramp[9][0] | drawer->TcLighting.ramp[9][1] | drawer->TcLighting.ramp[9][2]) != 0) {
			for (int c = 0; c < 3; ++c) {
				float const hr = float(drawer->TcLighting.ramp[9][c]) / 255.0f;
				fx.ArmorTint[c] = std::clamp(0.76f * fx.ArmorTint[c] + 0.24f * hr, 0.18f, 0.78f);
			}
		}

		if (out_ghosts != nullptr && max_ghosts > 0) {
			for (TransportGhostEntry const & g : _TransportGhosts) {
				if (!g.Used || g.IsQuadruped || g.TransportId != d.TransportId || ghost_count >= max_ghosts) {
					continue;
				}
				float const elapsed = float(now_s - g.StartTimeS);
				if (elapsed < 0.0f || elapsed >= TRANSPORT_GHOST_DURATION_S || !Coord_Visible_To_Player(g.StartWorld)) {
					continue;
				}
				TransportGhostFx & gfx = out_ghosts[ghost_count++];
				gfx = TransportGhostFx();
				gfx.TransportId = g.TransportId;
				gfx.Seed = g.Seed;
				gfx.StartWorld = g.StartWorld;
				gfx.LateralMeshY = g.LateralMeshY;
				gfx.Progress = std::clamp(elapsed / TRANSPORT_GHOST_DURATION_S, 0.0f, 1.0f);
				std::copy(g.Color, g.Color + 3, gfx.Color);
				std::copy(g.Accent, g.Accent + 3, gfx.Accent);
				gfx.HeightScale = g.HeightScale;
				gfx.WidthScale = g.WidthScale;
				gfx.IsCyborg = g.IsCyborg;
				gfx.IsQuadruped = g.IsQuadruped;
			}
		}
	}

	if (out_ghost_count != nullptr) {
		*out_ghost_count = ghost_count;
	}
	return(door_count);
}
