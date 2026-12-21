#include "always.h"

#include "rocketloco.h"

#include "_map.h"
#include "_rules.h"
#include "aircraft.h"
#include "anim.h"
#include "animtype.h"
#include "cell.h"
#include "combat.h"
#include "crc.h"
#include "facing.h"
#include "foot.h"
#include "ilocos.h"
#include "inline.h"
#include "kamikazetracker.h"
#include "map.h"
#include "matrix3d.h"
#include "rules.h"
#include "savestream.h"
#include "techtype.h"
#include "warhead.h"

#include "layer.hh"

#include <algorithm>
#include <cmath>

RocketLocomotionClass::RocketLocomotionClass(void) :
	BASECLASS(),
	DestinationCoord(COORD_NONE),
	IsMoving(false),
	IsEliteLauncher(false),
	State()
{
}

RocketLocomotionClass::~RocketLocomotionClass(void)
{
}

HRESULT STDMETHODCALLTYPE RocketLocomotionClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) {
		return(E_POINTER);
	}
	*retval = CLSID_RocketLocomotion;
	return(S_OK);
}

void RocketLocomotionClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(DestinationCoord);
	stream.Serialize(IsMoving);
	stream.Serialize(IsEliteLauncher);

	uint8_t phase = static_cast<uint8_t>(State.Phase);
	stream.Serialize(phase);
	if (stream.Is_Loading()) {
		State.Phase = static_cast<RocketLogic::FlightPhase>(phase);
	}
	stream.Serialize(State.PhaseTimer);
	stream.Serialize(State.TrailTimer);
	stream.Serialize(State.Pitch);
	stream.Serialize(State.Speed);
	stream.Serialize(State.PosX);
	stream.Serialize(State.PosY);
	stream.Serialize(State.PosZ);
	stream.Serialize(State.TargetX);
	stream.Serialize(State.TargetY);
	stream.Serialize(State.TargetZ);
	stream.Serialize(State.SpawnedTakeoffAnim);
	stream.Serialize(State.HasExploded);
}

boolean STDMETHODCALLTYPE RocketLocomotionClass::Is_Moving(void)
{
	return(IsMoving && !State.HasExploded);
}

Coord STDMETHODCALLTYPE RocketLocomotionClass::Destination(void)
{
	return(DestinationCoord);
}

Coord STDMETHODCALLTYPE RocketLocomotionClass::Head_To_Coord(void)
{
	return(DestinationCoord);
}

MoveType STDMETHODCALLTYPE RocketLocomotionClass::Can_Enter_Cell(Cell)
{
	return(MOVE_OK);
}

Matrix3D STDMETHODCALLTYPE RocketLocomotionClass::Draw_Matrix(int * key)
{
	Matrix3D mtx = BASECLASS::Draw_Matrix(key);
	mtx.Rotate_Y(RocketLogic::Compute_Pitch_Matrix_Radians(State.Pitch));
	if (key != NULL) {
		*key = -1;
	}
	return(mtx);
}

void RocketLocomotionClass::Detonate(RocketLogic::RocketTypeEntry const & cfg)
{
	State.HasExploded = true;
	State.Phase = RocketLogic::FlightPhase::Exploded;
	IsMoving = false;

	if (LinkedTo == NULL) {
		return;
	}

	WarheadTypeClass const * elite_wh = NULL;
	if (IsEliteLauncher && !cfg.EliteWarheadName.empty()) {
		elite_wh = WarheadTypeClass::From_Name(cfg.EliteWarheadName.c_str());
	}
	WarheadTypeClass const * base_wh = NULL;
	if (!cfg.WarheadName.empty()) {
		base_wh = WarheadTypeClass::From_Name(cfg.WarheadName.c_str());
	}
	RocketLogic::ResolvedPayload const payload = RocketLogic::Resolve_Payload(cfg, IsEliteLauncher, elite_wh != NULL);
	WarheadTypeClass const * wh = payload.UseEliteWarhead ? elite_wh : base_wh;
	if (wh == NULL && Rule != NULL) {
		wh = Rule->C4Warhead;
	}

	AircraftClass * air = LinkedTo->As_AircraftClass();
	TechnoClass * source = LinkedTo;
	if (air != NULL && air->SpawnOwner != NULL && air->SpawnOwner->IsActive) {
		source = air->SpawnOwner;
	}

	Coord const impact = LinkedTo->PositionCoord;
	if (air != NULL) {
		KamikazeTracker::Remove(air);
	}

	if (wh != NULL) {
		Explosion_Damage(impact, payload.Damage, source, wh, true);
		AnimTypeClass const * anim = Combat_Anim(payload.Damage, wh, Map[impact].Land_Type(), impact);
		if (anim != NULL) {
			new AnimClass(anim, impact);
		}
		Combat_Lighting(impact, payload.Damage, wh);
	}

	if (LinkedTo != NULL && LinkedTo->IsActive) {
		if (air != NULL) {
			air->SpawnOwner = NULL;
		}
		LinkedTo->Delete_Me();
	}
}

boolean STDMETHODCALLTYPE RocketLocomotionClass::Process(void)
{
	if (!IsMoving || LinkedTo == NULL || !LinkedTo->IsActive || LinkedTo->IsInLimbo || State.HasExploded) {
		return(false);
	}

	RocketLogic::RocketTypeEntry fallback{};
	RocketLogic::RocketTypeEntry const * cfg_ptr =
		(Rule != NULL && LinkedTo->TClass != NULL)
			? Rule->RocketTypes.Find_For_Aircraft(LinkedTo->TClass->Name())
			: NULL;
	RocketLogic::RocketTypeEntry const & cfg = (cfg_ptr != NULL) ? *cfg_ptr : fallback;

	State.PosX = LinkedTo->PositionCoord.X;
	State.PosY = LinkedTo->PositionCoord.Y;
	State.PosZ = LinkedTo->PositionCoord.Z;

	int const ground_z = Map.Get_Height_GL(LinkedTo->PositionCoord);
	int const max_speed = (LinkedTo->TClass != NULL && LinkedTo->TClass->MaxSpeed > 0)
		? static_cast<int>(LinkedTo->TClass->MaxSpeed)
		: 32;

	RocketLogic::StepResult const step = RocketLogic::Step_Flight(State, cfg, max_speed, ground_z);

	if (State.PosX != State.TargetX || State.PosY != State.TargetY) {
		DirType const dir = Direction(Coord(State.PosX, State.PosY, 0), Coord(State.TargetX, State.TargetY, 0));
		LinkedTo->PrimaryFacing.Set(dir);
		LinkedTo->SecondaryFacing.Set(dir);
	}

	LinkedTo->Mark(MARK_UP);
	LinkedTo->Set_Coord(Coord(step.NewX, step.NewY, step.NewZ));
	LinkedTo->Set_Height_AGL(std::max(0, step.NewZ - ground_z));
	LinkedTo->Mark(MARK_DOWN);

	if (step.SpawnTakeoffAnim && !cfg.TakeoffAnimName.empty()) {
		AnimType const aid = AnimTypeClass::From_Name(cfg.TakeoffAnimName.c_str());
		if (aid != ANIM_NONE && AnimTypes[aid] != NULL) {
			new AnimClass(AnimTypes[aid], LinkedTo->PositionCoord);
		}
	}

	if (step.SpawnTrailAnim && !cfg.TrailAnimName.empty()) {
		AnimType const aid = AnimTypeClass::From_Name(cfg.TrailAnimName.c_str());
		if (aid != ANIM_NONE && AnimTypes[aid] != NULL) {
			RocketLogic::TrailCoord const tail = RocketLogic::Compute_Trail_Coord(
				step.NewX,
				step.NewY,
				step.NewZ,
				step.HeadingX,
				step.HeadingY,
				step.NewPitch,
				cfg.BodyLength);
			new AnimClass(AnimTypes[aid], Coord(tail.X, tail.Y, tail.Z), cfg.TrailAppearDelay);
		}
	}

	if (step.ShouldExplode) {
		IsMoving = false;
		Detonate(cfg);
		return(false);
	}

	return(true);
}

void STDMETHODCALLTYPE RocketLocomotionClass::Move_To(Coord to)
{
	DestinationCoord = to;
	IsMoving = true;

	RocketLogic::RocketTypeEntry fallback{};
	RocketLogic::RocketTypeEntry const * cfg_ptr =
		(Rule != NULL && LinkedTo != NULL && LinkedTo->TClass != NULL)
			? Rule->RocketTypes.Find_For_Aircraft(LinkedTo->TClass->Name())
			: NULL;
	RocketLogic::RocketTypeEntry const & cfg = (cfg_ptr != NULL) ? *cfg_ptr : fallback;

	Coord const start = (LinkedTo != NULL) ? LinkedTo->PositionCoord : COORD_NONE;
	RocketLogic::Init_Flight(State, cfg, start.X, start.Y, start.Z, to.X, to.Y, to.Z);
}

void STDMETHODCALLTYPE RocketLocomotionClass::Stop_Moving(void)
{
	IsMoving = false;
	DestinationCoord = COORD_NONE;
}

void STDMETHODCALLTYPE RocketLocomotionClass::Do_Turn(DirType dir)
{
	if (LinkedTo != NULL) {
		LinkedTo->PrimaryFacing.Set(dir);
		LinkedTo->SecondaryFacing.Set(dir);
	}
}

void STDMETHODCALLTYPE RocketLocomotionClass::Force_Immediate_Destination(Coord coord)
{
	Update_Target_Coord(coord);
}

LayerType STDMETHODCALLTYPE RocketLocomotionClass::In_Which_Layer(void)
{
	return((LinkedTo != NULL && LinkedTo->HeightAGL > 0) ? LAYER_AIR : LAYER_GROUND);
}

boolean STDMETHODCALLTYPE RocketLocomotionClass::Is_Moving_Now(void)
{
	return(Is_Moving() && State.Phase >= RocketLogic::FlightPhase::VerticalTakeOff);
}

int STDMETHODCALLTYPE RocketLocomotionClass::Apparent_Speed(void)
{
	return(Is_Moving_Now() ? static_cast<int>(std::lround(State.Speed)) : 0);
}

FireErrorType STDMETHODCALLTYPE RocketLocomotionClass::Can_Fire(void)
{
	return(FIRE_CANT);
}

boolean STDMETHODCALLTYPE RocketLocomotionClass::Is_Ion_Sensitive(void)
{
	return(false);
}

void RocketLocomotionClass::Update_Target_Coord(Coord const & coord)
{
	if (State.HasExploded) {
		return;
	}
	DestinationCoord = coord;
	State.TargetX = coord.X;
	State.TargetY = coord.Y;
	State.TargetZ = coord.Z;
}

void RocketLocomotionClass::Compute_CRC(CRCEngine & crc) const
{
	crc(DestinationCoord.X);
	crc(DestinationCoord.Y);
	crc(DestinationCoord.Z);
	crc(IsMoving);
	crc(IsEliteLauncher);
	crc(static_cast<int>(State.Phase));
	crc(State.PhaseTimer);
	crc(State.TrailTimer);
	crc(State.Pitch);
	crc(State.Speed);
	crc(State.PosX);
	crc(State.PosY);
	crc(State.PosZ);
	crc(State.TargetX);
	crc(State.TargetY);
	crc(State.TargetZ);
	crc(State.SpawnedTakeoffAnim);
	crc(State.HasExploded);
}
