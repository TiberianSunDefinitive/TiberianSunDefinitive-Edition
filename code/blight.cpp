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

#include "blight.h"

#include "_logic.h"
#include "announcewatch.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "building.h"
#include "cell.h"
#include "gamemode.h"
#include "globals.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "bgfxbackend.h"
#include "house.h"
#include "ion.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "light.h"
#include "logic.h"
#include "maprules.h"
#include "mouse.h"
#include "ovrlight.h"
#include "railtraffic.h"
#include "roadtraffic.h"
#include "rules.h"
#include "dbgprint.h"
#include "event.h"
#include "spotlight.h"
#include "savestream.h"
#include "sun.h"
#include "tactical.h"
#include "techno.h"
#include "wave.h"
#include "xsurface.h"

#include <algorithm>
#include <cstdio>
#include <cmath>

// The pool of a tower in the GPU light pass is 40 px of glow half width (tactical.cpp); the beam spans 80% of it.
static constexpr float POOL_BEAM_HALF_WIDTH = 0.8f * 40.0f * 256.0f / 33.94f;
static constexpr float BEAM_PEAK = 0.26f;
// A beam toward the viewer is drawn over its tower: its lamp end's depth stands the lamp's height in rows (the body's depth nears by a row for
// each row of height) and this many cell half widths more in front of the tower's foot, reached once the pool lies BEAM_FRONT_BLEND of them
// below the foot on the screen.
static constexpr float BEAM_BODY_FRONT = 1.5f;
static constexpr float BEAM_FRONT_BLEND = 0.5f;

// Under the Definitive rules a light tower circles, hunts the nearest enemy and follows it; the original sweeps its arc.
static inline bool Spotlights_Hunt(void) { return(Rulesets::Is_Definitive()); }


const char * LightBehaviorNames[LIGHT_BEHAVIOR_COUNT] =
{
	"None (Invisible)",
	"Sweep",
	"Circle",
	"Follow",
	"Hold",
	"Sweep North",
	"Sweep East",
	"Sweep South",
	"Sweep West"
};


/// <summary>
/// Creates a spotlight for the specified object.
/// The light joins the global light list and, when it has an owner, is given a sweep arc
/// in front of that owner and set moving. Alternate lights start out sweeping the other
/// way, so that a row of them does not swing in unison.
/// </summary>
/// <param name="owner">The object that this light is mounted upon. May be NULL.</param>
BuildingLightClass::BuildingLightClass(TechnoClass * owner) :
	BASECLASS(),
	Speed(0),
	RotationPivot(COORD_NONE),
	RotationTarget(COORD_NONE),
	Acceleration(0),
	IsOppositeDirection(false),
	Behavior(0),
	Target(NULL),
	Owner(owner),
	IdleBehavior(LIGHT_BEHAVIOR_CIRCLE)
{
	BuildingLights.Add(this);
	if (owner != NULL) {
		Init_Rotation_Arc(owner);

		Unlimbo(PositionCoord);
		Set_Behavior_Type(Spotlights_Hunt() ? LIGHT_BEHAVIOR_CIRCLE : LIGHT_BEHAVIOR_SWEEP);
		IsOppositeDirection = BuildingLights.ID(this) % 2 != 0;
	}
}


/// <summary>
/// Destroys the spotlight.
/// The light is taken back out of the world and dropped from the global light list.
/// </summary>
BuildingLightClass::~BuildingLightClass(void)
{
	Limbo();
	BuildingLights.Delete(this);
}


/// <summary>
/// Draws the spotlight and the beam that casts it.
/// This routine renders the pool of light on the ground and the two glowing edges that
/// run back up to the caster. Nothing is drawn when the owning building is destroyed,
/// unpowered, or hidden away under the fog of war.
/// </summary>
void BuildingLightClass::Draw_It(Point2D const & point, Rect const & cliprect) const
{
	if (!Behavior || Owner == NULL || Owner->RTTI != RTTI_BUILDING) return;

	BuildingClass * building = (BuildingClass *)Owner;
	if (building == NULL || !building->IsActive || !building->Is_Powered_On() || building->Lights_Dark() || building->IsFogged) return;
	// A tower the player is not shown (cloaked enemy) throws no pool and no beam (2026-11-15, both paths).
	if (MainWindow && !Debug_Map && building->Visual_Character() == VISUAL_HIDDEN) return;

	if (Scen->Special.IsFogOfWar && Map.Is_Fogged_Apparent(Get_Coord())) return;

	SpotLightClass * spotlight = new SpotLightClass(Get_Coord(), 16);

	int planar_dist = Distance(Owner->Center_Coord());
	int stage = Sweep_Stage();

	if (planar_dist > Rule->SpotlightLocationRadius && Behavior == LIGHT_BEHAVIOR_FOLLOW) {
		int radius = stage + 80;
		radius &= (radius <= 0) - 1;
		if (radius >= 89) {
			radius = 89;
		}
		spotlight->Set_Radius(radius);
	} else {
		spotlight->Set_Radius(80);
	}

	/*
	 * The pool is a soft glow drawn with the other ground lights (tactical.cpp); the box ring
	 * is drawn in the GPU world view only while its light pass is off: with it on, the pass's
	 * disc is the one pool (a ring as well drew a second, offset pool on raised ground).
	 */
	bool const light_pass = GpuSprite_Skip_Cpu && GpuSprite_Light_Frame();
	if (GpuSprite_Skip_Cpu && !light_pass) {
		spotlight->Draw_It();
	}
	delete spotlight;

	Coord here = PositionCoord;
	Coord there = Owner->Center_Coord();
	if (light_pass) {
		here = Pool_Coord();
	}

	int distance = Distance(there);
	int detection = Detection_Radius();

	bool const cone_view = light_pass && GpuPost_Fx_Recording() && LogicalSurface == CompositeSurface;
	if (distance >= detection || cone_view) {
		double angle = (distance >= detection) ? std::asin((double)detection / (double)distance) : 0.0;

		Matrix3D mat;
		mat.Make_Identity();
		mat.Rotate_Z(angle);
		Vector3 v(here.X - there.X, here.Y - there.Y, here.Z - there.Z);
		Vector3 vec = mat * v;
		Coord arc1 = Coord(there.X + vec.X, there.Y + vec.Y, there.Z + vec.Z);

		mat.Make_Identity();
		mat.Rotate_Z(-angle);
		vec = mat * v;
		Coord arc2 = Coord(there.X + vec.X, there.Y + vec.Y, there.Z + vec.Z);

		Point2D arc1_px;
		Point2D arc2_px;
		Point2D caster_px;
		TacticalMap->Coord_To_Pixel(arc1, arc1_px);
		TacticalMap->Coord_To_Pixel(arc2, arc2_px);
		TacticalMap->Coord_To_Pixel(Coord(there.X, there.Y, there.Z + 430), caster_px);

		arc1_px += TacticalRect.TopLeft;
		arc2_px += TacticalRect.TopLeft;
		caster_px += TacticalRect.TopLeft;
		Point2D caster_px2 = caster_px;

		int zstart = -Tactical::Z_Lepton_To_Pixel(there.Z + 400);
		int zend = -Tactical::Z_Lepton_To_Pixel(here.Z + 250);

		/*
		 * GPU world view: the beam is a shader cone from the lamp to the pool (fs_worldfx.sc kind 6),
		 * on the light list so it is ungraded, and depth tested against the world target as the
		 * lines were (the depth is zstart..zend plus the row term, GpuPost_Fx_Depth_From_Cpu's form).
		 * Its base is the pool's width, so beam and lit ground agree. Faint by day, full at night and
		 * in storms.
		 */
		if (GpuPost_Fx_Recording() && LogicalSurface == CompositeSurface) {
			Point2D lamp_px = caster_px;
			Point2D left_px = arc1_px;
			Point2D right_px = arc2_px;
			if (light_pass) {
				// The pool is a disc of POOL_RADIUS; the cone's base chord is its width across the beam.
				float const dx = static_cast<float>(here.X - there.X);
				float const dy = static_cast<float>(here.Y - there.Y);
				float const run = std::sqrt(dx * dx + dy * dy);
				float const ux = (run > 1.0f) ? dx / run : 1.0f;
				float const uy = (run > 1.0f) ? dy / run : 0.0f;
				float const half = POOL_BEAM_HALF_WIDTH;
				Coord const c1 = Coord(here.X - static_cast<int>(uy * half), here.Y + static_cast<int>(ux * half), here.Z);
				Coord const c2 = Coord(here.X + static_cast<int>(uy * half), here.Y - static_cast<int>(ux * half), here.Z);
				TacticalMap->Coord_To_Pixel(c1, left_px);
				TacticalMap->Coord_To_Pixel(c2, right_px);
				left_px += TacticalRect.TopLeft;
				right_px += TacticalRect.TopLeft;
			}
			int const tx = TacticalRect.X;
			int const ty = TacticalRect.Y;
			auto const depth = [&](int base, Point2D const & at) {
				return static_cast<float>(base) + 32768.0f - static_cast<float>(at.Y - ty);
			};
			/*
			 * The lamp sits on the front of the tower's head, so a beam whose pool lies nearer the viewer than the
			 * tower's foot passes in front of the body: its lamp end takes a depth before the body's front edge and
			 * the whole beam shows over the tower. A beam that points away keeps the lamp's own depth.
			 */
			float lamp_depth = depth(zstart, lamp_px);
			{
				Coord foot = there;
				foot.Z = Map.Get_Height_GL(there);
				Point2D foot_px;
				Point2D step_px;
				TacticalMap->Coord_To_Pixel(foot, foot_px);
				TacticalMap->Coord_To_Pixel(Coord(foot.X + CELL_LEPTON, foot.Y, foot.Z), step_px);
				foot_px += TacticalRect.TopLeft;
				step_px += TacticalRect.TopLeft;
				float const cell_half = std::max(static_cast<float>(std::abs(step_px.X - foot_px.X)), 1.0f);
				float const mid_y = 0.5f * static_cast<float>(left_px.Y + right_px.Y);
				float const front = std::clamp((mid_y - static_cast<float>(foot_px.Y)) / (BEAM_FRONT_BLEND * cell_half), 0.0f, 1.0f);
				float const lamp_rows = std::max(static_cast<float>(foot_px.Y - lamp_px.Y), 0.0f);
				float const body_front = depth(-Tactical::Z_Lepton_To_Pixel(foot.Z), foot_px) - (lamp_rows + BEAM_BODY_FRONT * cell_half);
				lamp_depth = std::min(lamp_depth, lamp_depth + front * (body_front - lamp_depth));
			}
			float const dark = std::max(std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f), IonStormClass::Render_Storm_Darkness() * 0.9f);
			float const level = 0.08f + 0.92f * std::clamp((dark - 0.05f) / 0.5f, 0.0f, 1.0f);
			// A negative clock selects the full-precision render time in Fx_Cone.
			GpuPost_Fx_Cone(GPU_FX_LIGHT, GPU_FX_ADD,
				static_cast<float>(lamp_px.X - tx) + 0.5f, static_cast<float>(lamp_px.Y - ty) + 0.5f,
				static_cast<float>(left_px.X - tx) + 0.5f, static_cast<float>(left_px.Y - ty) + 0.5f,
				static_cast<float>(right_px.X - tx) + 0.5f, static_cast<float>(right_px.Y - ty) + 0.5f,
				1.0f, 0.97f, 0.88f, BEAM_PEAK * level, -1.0f,
				lamp_depth, depth(zend, left_px), depth(zend, right_px));
			return;
		}

		if (Clip_Line_To_Rect(caster_px, arc1_px, TacticalRect)) {
			LogicalSurface->Draw_Depth_Glow_Line(LogicalSurface->Get_Rect(), caster_px, arc1_px, 75 - 6 * stage, zstart, zend);
		}
		if (Clip_Line_To_Rect(caster_px2, arc2_px, TacticalRect)) {
			LogicalSurface->Draw_Depth_Glow_Line(LogicalSurface->Get_Rect(), caster_px2, arc2_px, 75 - 6 * stage, zstart, zend);
		}
	}
}


/// <summary>
/// Tells where the middle of the pool lies on the ground, or on the bridge deck above it, for drawing only.
/// Bilinear sampling at cell centres spreads a cliff transition over one cell, so that the pool and the end of the beam pass a cliff
/// together and without a jump.
/// </summary>
/// <returns>The light's position at the height its pool is drawn at.</returns>
Coord BuildingLightClass::Pool_Coord(void) const
{
	Coord here = PositionCoord;
	if (here.X < 0 || here.Y < 0 || !Map.In_Radar(here.As_Cell())) {
		return(here);
	}
	auto const height = [&](int x, int y) {
		Coord p(x, y, here.Z);
		if (!(x >= 0 && y >= 0 && Map.In_Radar(p.As_Cell()))) p = here;
		return(Map.Get_Height_GL(p) + ((Map[p].IsUnderBridge && !Map[p].IsBridgeDamaged) ? Map[p].Bridge_Height_Leptons(p) : 0));
	};
	int const x = static_cast<int>(std::floor(double(here.X - CELL_LEPTON / 2) / CELL_LEPTON)) * CELL_LEPTON + CELL_LEPTON / 2;
	int const y = static_cast<int>(std::floor(double(here.Y - CELL_LEPTON / 2) / CELL_LEPTON)) * CELL_LEPTON + CELL_LEPTON / 2;
	double const u = std::clamp(double(here.X - x) / CELL_LEPTON, 0.0, 1.0);
	double const v = std::clamp(double(here.Y - y) / CELL_LEPTON, 0.0, 1.0);
	auto const row = [&](int py) { return((1.0 - u) * height(x, py) + u * height(x + CELL_LEPTON, py)); };
	here.Z = int(std::lround((1.0 - v) * row(y) + v * row(y + CELL_LEPTON)));
	return(here);
}


/// <summary>
/// Handles the per frame logic for the spotlight.
/// This routine walks the beam along according to the behavior it was given -- sweeping
/// back and forth across its arc, circling its owner, or chasing a target -- and springs
/// the owner's spotlight triggers whenever an enemy is caught in the light. A light
/// whose owner has left the game deletes itself here.
/// </summary>
void BuildingLightClass::AI(void)
{
	if (Owner == NULL || !Owner->IsActive) {
		Delete_Me();
		return;
	}

	BuildingClass * owner_building = (Owner->RTTI == RTTI_BUILDING) ? (BuildingClass *)Owner : NULL;
	bool const operational = owner_building == NULL || (owner_building->IsActive && owner_building->Is_Powered_On() && !owner_building->Lights_Dark());

	/*
	**	Target selection. This is simulation state (Target is saved and CRC'd), so it only
	**	reads simulation data and scans in a fixed order: the owner's own TarCom first (a
	**	light tower has no weapon, but a scripted owner may have one), then -- for a light
	**	idling in a circle -- the nearest enemy ground unit within the spotlight movement
	**	radius, re-scanned every 8 frames with a per-light phase so towers do not all scan
	**	on the same frame.
	*/
	if (Spotlights_Hunt() && Owner->TarCom != NULL && Owner->TarCom->Is_Techno()) {
		TechnoClass * tarcom_techno = Owner->TarCom->As_TechnoClass();
		if (Is_Valid_Target(tarcom_techno)) {
			Target = tarcom_techno;
		}
	}

	if (Spotlights_Hunt()) {
		if (Target != NULL && (!operational || !Is_Valid_Target(Target))) {
			Target = NULL;
		}

		if (Target == NULL && operational && IdleBehavior == LIGHT_BEHAVIOR_CIRCLE && ((Frame + Owner->Fetch_ID()) & 7) == 0) {
			Target = Find_Nearest_Enemy();
		}

		if (Target != NULL) {
			if (Behavior != LIGHT_BEHAVIOR_FOLLOW) {
				Set_Behavior_Type(LIGHT_BEHAVIOR_FOLLOW);
				AnnounceWatch::Light_Caught(Owner, Target);
			}
		} else {
			if (Behavior == LIGHT_BEHAVIOR_FOLLOW) {
				Return_To_Idle();
			}
		}
	}

	Coord coord = PositionCoord;
	if (operational) {
	switch (Behavior) {
		default:
			coord = PositionCoord;
			break;

		case LIGHT_BEHAVIOR_FOLLOW:
			if (!Spotlights_Hunt()) {
				if (Target != NULL && Target->IsActive && Target->Distance_To(Owner) < Rule->SpotlightMovementRadius) {
					coord = Lerp(PositionCoord, Target->PositionCoord, 0.25f);
				} else {
					Set_Behavior_Type(LIGHT_BEHAVIOR_SWEEP);
				}
			} else if (Target != NULL) {
				/*
				**	Ease towards the target so the beam glides onto it and trails it smoothly.
				*/
				coord = Lerp(PositionCoord, Target->PositionCoord, 0.2f);
			} else {
				Return_To_Idle();
			}
			break;

		case LIGHT_BEHAVIOR_CIRCLE: {
			/*
			**	Slow continuous rotation about the tower (SpotlightSpeed*2 radians a frame:
			**	about 14 seconds a turn with the stock .015). The beam eases onto the circle,
			**	so it glides back after tracking instead of snapping.
			*/
			Coord owner_coord = Owner->PositionCoord;
			Speed += Rule->SpotlightSpeed * (Spotlights_Hunt() ? 2 : 4);

			if (Speed > DEG_TO_RAD(360)) {
				Speed -= DEG_TO_RAD(360);
			}

			Matrix3D mtx;
			mtx.Make_Identity();
			mtx.Rotate_Z(Speed);

			Vector3 v(RotationTarget.X - owner_coord.X, RotationTarget.Y - owner_coord.Y, RotationTarget.Z - owner_coord.Z);
			Vector3 vec = mtx * v;
			Coord desired = Coord(owner_coord.X + vec.X, owner_coord.Y + vec.Y, owner_coord.Z + vec.Z);
			coord = Spotlights_Hunt() ? Lerp(PositionCoord, desired, 0.2f) : desired;
		}
		break;

		case LIGHT_BEHAVIOR_SWEEP:
		case LIGHT_BEHAVIOR_SWEEP_NORTH:
		case LIGHT_BEHAVIOR_SWEEP_EAST:
		case LIGHT_BEHAVIOR_SWEEP_SOUTH:
		case LIGHT_BEHAVIOR_SWEEP_WEST: {
			Speed += Acceleration;
			if (IsOppositeDirection) {
				if (Speed > Rule->SpotlightAngle / 2) {
					Acceleration -= Rule->SpotlightAcceleration;
					if (Acceleration < 0) {
						Acceleration = 0;
						IsOppositeDirection = false;
					}
				} else if (Acceleration < Rule->SpotlightSpeed) {
					Acceleration += Rule->SpotlightAcceleration;
				}
			} else {
				if (Speed < Rule->SpotlightAngle / -2) {
					Acceleration += Rule->SpotlightAcceleration;
					if (Acceleration > 0.0) {
						Acceleration = 0.0;
						IsOppositeDirection = true;
					}
				} else if (-Rule->SpotlightSpeed < Acceleration) {
					Acceleration -= Rule->SpotlightAcceleration;
				}
			}

			Matrix3D mtx;
			mtx.Make_Identity();
			mtx.Rotate_Z(Speed);

			Vector3 v(RotationTarget.X - RotationPivot.X, RotationTarget.Y - RotationPivot.Y, RotationTarget.Z - RotationPivot.Z);
			Vector3 vec = mtx * v;
			Coord desired = Coord(RotationPivot.X + vec.X, RotationPivot.Y + vec.Y, RotationPivot.Z + vec.Z);
			coord = Spotlights_Hunt() ? Lerp(PositionCoord, desired, 0.2f) : desired;
		}
		break;
	}
	}

	PositionCoord = coord;

	/*
	**	Let the beam light up the ground and units around its pool. This goes through the
	**	render-only transient light list (drawn as a clustered GPU point light by the tactical
	**	glow pass): it never touches cell lighting and never flags a tactical redraw. Each
	**	entry lives three frames and is renewed every frame, so the overlap keeps the light
	**	steady; the screen glow radius is kept at 1 px because the beam draws its own pool.
	*/
	if (Behavior != LIGHT_BEHAVIOR_NONE && operational && owner_building != NULL && !owner_building->IsFogged) {
		LightSourceClass::Register_Dynamic_Light(Get_Coord(), CELL_LEPTON * 2, 900, 1000, 1000, 880, 3, FALLOFF_INVERSE_SQUARE, 1, DLIGHT_GENERIC);
	}


	if (Spotlight::Is_Sweep(Behavior) || (Spotlights_Hunt() && (Behavior == LIGHT_BEHAVIOR_CIRCLE || Behavior == LIGHT_BEHAVIOR_HOLD))) {
		if (operational && owner_building != NULL && owner_building->Tag != NULL) {
			bool found = false;
			Cell cell = PositionCell;
			int detection = Detection_Radius() + 30;
			HouseClass * house = Owner->House;

			for (int x = -1; x < 2; x++) {
				for (int y = -1; y < 2; y++) {
					ObjectClass * occupier = Map[cell + Cell(x, y)].Cell_Occupier();
					while (occupier != NULL) {
						bool const is_ambient = (occupier->RTTI == RTTI_UNIT
								&& (RoadTraffic::Is_Managed_Unit(occupier->Fetch_ID()) || RailTraffic::Is_Managed_Unit(occupier->Fetch_ID())))
							|| (occupier->RTTI == RTTI_INFANTRY && RoadTraffic::Is_Managed_Infantry(occupier->Fetch_ID()));
						if ((occupier->RTTI == RTTI_INFANTRY || occupier->RTTI == RTTI_UNIT) && !house->Is_Ally(occupier) && !is_ambient) {
							int dist = occupier->Center_Coord().Distance_To(Get_Coord());
							if (dist < detection) {
								found = true;
							}
						}
						occupier = occupier->Next;
					}

				}
			}

			if (found) {
				owner_building->Tag->Spring(TEVENT_ENEMY_IN_SPOTLIGHT, owner_building);
				// The first event may have used the tag up.
				if (owner_building->Tag != NULL) {
					owner_building->Tag->Spring(TEVENT_ENEMY_IN_SPOTLIGHT_REPEATING, owner_building);
				}
			}
		}
	}
}


/// <summary>
/// Fetches the class identifier of this object.
/// This routine is used by the save game code so that an object of the right kind can
/// be created when the game is loaded back in.
/// </summary>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE BuildingLightClass::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_BuildingLightClass;
	return(S_OK);
}


/// <summary>
/// Lists the members this spotlight carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void BuildingLightClass::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(Speed);
	stream.Serialize(RotationPivot);
	stream.Serialize(RotationTarget);
	stream.Serialize(Acceleration);
	stream.Serialize(IsOppositeDirection);
	stream.Serialize(Behavior);
	stream.Serialize(Target);
	stream.Serialize(Owner);
	stream.Serialize(IdleBehavior);
}


/// <summary>
/// Fetches the object type that this light was created from.
/// A spotlight is conjured up by the building that owns it rather than built from any
/// object type, so there is nothing to hand back.
/// </summary>
/// <returns>Returns with a pointer to the object type, which is always NULL.</returns>
ObjectTypeClass const * BuildingLightClass::Class_Of(void) const
{
	return(NULL);
}


/// <summary>
/// Fetches the display layer that this light belongs to.
/// </summary>
/// <returns>Returns with the layer that the light should be rendered in.</returns>
LayerType BuildingLightClass::In_Which_Layer(void) const
{
	return(LAYER_AIR);
}


/// <summary>
/// Removes any reference this light holds to the specified object.
/// This routine is called when an object is about to leave the game, so that the light
/// does not go on tracking, or claiming to be owned by, something that no longer exists.
/// </summary>
void BuildingLightClass::Detach(AbstractClass const * target, bool all)
{
	BASECLASS::Detach(target, all);
	if (Target == target) {
		Target = NULL;
	}
	// A cloaking owner detaches with all false and stays in the game: the light stays with it.
	if (Owner == target && all) {
		Owner = NULL;
	}
}


/// <summary>
/// Aims the spotlight's sweep arc along the supplied facing without snapping the beam pool.
/// </summary>
/// <param name="owner">The object that this light is mounted upon.</param>
/// <param name="facing">The direction the center of the sweep arc points toward.</param>
void BuildingLightClass::Set_Rotation_Arc(TechnoClass * owner, DirType facing)
{
	if (owner == NULL) return;
	RotationTarget = Move_Coord(owner->PositionCoord, facing, Rule->SpotlightLocationRadius);
	RotationPivot = Move_Coord(owner->PositionCoord, facing, -Rule->SpotlightMovementRadius);
}


/// <summary>
/// Sets up the arc that the spotlight will sweep through.
/// The pivot and target points are taken from the owner's facing, so the beam swings
/// out in front of whatever building the light is mounted on.
/// </summary>
/// <param name="owner">The object that this light is mounted upon.</param>
void BuildingLightClass::Init_Rotation_Arc(TechnoClass * owner)
{
	Set_Rotation_Arc(owner, owner->PrimaryFacing.Current());
	PositionCoord = RotationTarget;
}


/// <summary>
/// Sets the manner in which the spotlight moves.
/// This routine restarts the beam's travel and, when the light is told to follow, picks
/// out the nearest enemy in the neighborhood for it to track.
/// </summary>
void BuildingLightClass::Set_Behavior_Type(LightBehaviorType type)
{
	Behavior = type;
	Speed = 0;

	/*
	**	Remember what to fall back to once a chase is over. A scenario or trigger that sets a
	**	light to sweep (or switches it off) therefore also stops it hunting on its own.
	*/
	if (type != LIGHT_BEHAVIOR_FOLLOW) {
		IdleBehavior = type;
	}

	/*
	**	A cardinal sweep aims the arc in that compass direction without snapping the beam.
	*/
	if (int dir = Spotlight::Sweep_Dir256(type); dir >= 0 && Owner != NULL) {
		Set_Rotation_Arc(Owner, DirType((Dir256)dir));
	}

	/*
	**	A circling light keeps the owner's full radius and resumes its turn from wherever the beam
	**	is now pointing, so coming back from a cardinal sweep or a chase does not jump.
	*/
	if (Behavior == LIGHT_BEHAVIOR_CIRCLE && Owner != NULL) {
		RotationTarget = Move_Coord(Owner->PositionCoord, Owner->PrimaryFacing.Current(), Rule->SpotlightLocationRadius);
		if (Spotlights_Hunt()) {
			Coord const o = Owner->PositionCoord;
			double const here = std::atan2((double)PositionCoord.Y - (double)o.Y, (double)PositionCoord.X - (double)o.X);
			double const rest = std::atan2((double)RotationTarget.Y - (double)o.Y, (double)RotationTarget.X - (double)o.X);
			double angle = here - rest;
			while (angle < 0.0) angle += DEG_TO_RAD(360);
			while (angle > DEG_TO_RAD(360)) angle -= DEG_TO_RAD(360);
			Speed = angle;
		}
	}

	/*
	**	A sweep taken up from elsewhere (a player's mode change, a trigger) also starts where the
	**	beam points now, held to its arc, so the beam does not jump to the middle of the arc.
	*/
	if (Spotlights_Hunt() && Spotlight::Is_Sweep(Behavior) && RotationPivot != COORD_NONE && RotationTarget != COORD_NONE) {
		double const here = std::atan2((double)PositionCoord.Y - (double)RotationPivot.Y, (double)PositionCoord.X - (double)RotationPivot.X);
		double const rest = std::atan2((double)RotationTarget.Y - (double)RotationPivot.Y, (double)RotationTarget.X - (double)RotationPivot.X);
		double angle = here - rest;
		while (angle < -DEG_TO_RAD(180)) angle += DEG_TO_RAD(360);
		while (angle > DEG_TO_RAD(180)) angle -= DEG_TO_RAD(360);
		Speed = std::clamp(angle, Rule->SpotlightAngle / -2, Rule->SpotlightAngle / 2);
		Acceleration = 0;
	}

	if (Behavior == LIGHT_BEHAVIOR_FOLLOW) {
		if (!Spotlights_Hunt() || (Target == NULL && Owner != NULL)) {
			Cell cell = PositionCell;

			int mindist = 9999999;
			ObjectClass * closest = NULL;

			HouseClass * house = Owner->House;

			for (int x = -1; x < 2; x++) {
				for (int y = -1; y < 2; y++) {
					ObjectClass * occupier = Map[cell + Cell(x, y)].Cell_Occupier();
					while (occupier != NULL) {
						bool const is_ambient = (occupier->RTTI == RTTI_UNIT
								&& (RoadTraffic::Is_Managed_Unit(occupier->Fetch_ID()) || RailTraffic::Is_Managed_Unit(occupier->Fetch_ID())))
							|| (occupier->RTTI == RTTI_INFANTRY && RoadTraffic::Is_Managed_Infantry(occupier->Fetch_ID()));
						if ((occupier->RTTI == RTTI_INFANTRY || occupier->RTTI == RTTI_UNIT) && !house->Is_Ally(occupier) && !is_ambient) {
							int dist = occupier->Center_Coord().Distance_To(Get_Coord());
							if (dist < mindist) {
								closest = occupier;
								mindist = dist;
							}
						}
						occupier = occupier->Next;
					}

				}
			}

			if (closest != NULL) {
				Target = (TechnoClass *)closest;
			}
		}
	}
}


/// <summary>
/// Drops any target and puts the beam back to the behavior it idles in.
/// </summary>
void BuildingLightClass::Return_To_Idle(void)
{
	Target = NULL;
	LightBehaviorType idle = (LightBehaviorType)IdleBehavior;
	if (idle == LIGHT_BEHAVIOR_FOLLOW || idle < LIGHT_BEHAVIOR_FIRST || idle >= LIGHT_BEHAVIOR_COUNT) {
		idle = LIGHT_BEHAVIOR_CIRCLE;
	}
	Set_Behavior_Type(idle);
}


/// <summary>
/// Is the specified object something this light should keep its beam on? It must be a live,
/// uncloaked enemy ground unit or soldier (civilians are ignored) inside the spotlight
/// movement radius. Only simulation state is consulted, so every player agrees.
/// </summary>
bool BuildingLightClass::Is_Valid_Target(TechnoClass const * target) const
{
	if (target == NULL || Owner == NULL || Owner->House == NULL) return(false);
	if (target->RTTI != RTTI_INFANTRY && target->RTTI != RTTI_UNIT) return(false);
	if (!target->IsActive || target->IsInLimbo || target->Is_Inactive() || target->Strength <= 0) return(false);
	if (target->In_Air()) return(false);
	if (target->Cloak == CLOAKED) return(false);
	if (Owner->House->Is_Ally(target)) return(false);
	if (target->RTTI == RTTI_INFANTRY && ((InfantryClass const *)target)->Class->IsCivilian) return(false);
	return(target->Distance_To(Owner) < Rule->SpotlightMovementRadius);
}


/// <summary>
/// Finds the nearest enemy for an idle light to track. The cells around the owner are
/// walked in a fixed row-major order and ties keep the first found, so the choice is the
/// same on every machine (this feeds Target, which is part of the sync CRC).
/// </summary>
TechnoClass * BuildingLightClass::Find_Nearest_Enemy(void) const
{
	if (Owner == NULL) return(NULL);

	int const range = Rule->SpotlightMovementRadius;
	int const span = range / CELL_LEPTON + 1;
	Cell const center = Owner->PositionCell;
	Coord const origin = Owner->Center_Coord();

	TechnoClass * best = NULL;
	int bestdist = range;

	for (int y = -span; y <= span; y++) {
		for (int x = -span; x <= span; x++) {
			Cell const cell = center + Cell(x, y);
			if (!Map.In_Radar(cell)) continue;
			for (ObjectClass * occupier = Map[cell].Cell_Occupier(); occupier != NULL; occupier = occupier->Next) {
				if (occupier->RTTI != RTTI_INFANTRY && occupier->RTTI != RTTI_UNIT) continue;
				TechnoClass * techno = (TechnoClass *)occupier;
				if (!Is_Valid_Target(techno)) continue;
				int const dist = origin.Distance_To(techno->Center_Coord());
				if (dist < bestdist) {
					best = techno;
					bestdist = dist;
				}
			}
		}
	}
	return(best);
}


/// <summary>
/// Fetches the radius within which the spotlight notices an enemy.
/// The radius grows as the beam sweeps further out, so a light reaching for the far end
/// of its arc will catch an intruder that one pointing at its own feet would miss.
/// </summary>
/// <returns>Returns with the radius to scan when looking for enemies.</returns>
int BuildingLightClass::Detection_Radius(void) const
{
	/// Not 112.0 / 15.0 -- that quotient is one ULP higher, and the difference is
	/// visible here because the radius truncates: stages 15 and 30 would give 112
	/// and 224 where the game gives 111 and 223.
	static const double _scale = 7.466666666666666;
	int radius = Sweep_Stage() * _scale;
	radius += Rule->SpotlightRadius;
	return(radius);
}


/// <summary>
/// Fetches how far out from its owner the beam has swung.
/// The stage rises as the light travels away from the building it is mounted on, and
/// it is used to scale the beam's radius, its brightness, and how far it can see.
/// </summary>
/// <returns>Returns with the sweep stage, which is zero while the beam is still close
/// to home.</returns>
int BuildingLightClass::Sweep_Stage(void) const
{
	int dist = Center_Coord().Distance_To(Owner->Center_Coord());
	int radius = Rule->SpotlightLocationRadius;
	if (dist < radius) {
		return(0);
	}
	return((dist - radius) / MapRules::Divisor((Rule->SpotlightMovementRadius - radius) / 10));
}


/// <summary>
/// Adds the state of this spotlight to the running game checksum.
/// This routine is used by the multiplayer sync checking code to prove that every
/// machine agrees about where this light is pointing and who it is watching.
/// </summary>
void BuildingLightClass::Compute_CRC(CRCEngine & crc) const
{
	BASECLASS::Compute_CRC(crc);
	crc(Speed);
	crc(RotationPivot.X);
	crc(RotationPivot.Y);
	crc(RotationPivot.Z);
	crc(RotationTarget.X);
	crc(RotationTarget.Y);
	crc(RotationTarget.Z);
	crc(Acceleration);
	crc(IsOppositeDirection);
	crc(Behavior);
	crc(IdleBehavior);
	if (Target != NULL) {
		crc(Target->Fetch_ID());
	}
	if (Owner != NULL) {
		crc(Owner->Fetch_ID());
	}
}


/// <summary>
/// Removes the spotlight from the game world.
/// This routine will limbo the light and pull it back out of the logic list so that it
/// stops being processed.
/// </summary>
/// <returns>bool; Was the light removed from the world?</returns>
bool BuildingLightClass::Limbo(void)
{
	if (BASECLASS::Limbo()) {
		Logic.Remove(this);
		return(true);
	}
	return(false);
}


/// <summary>
/// Places the spotlight into the game world.
/// This routine will unlimbo the light and submit it to the logic list so that it
/// begins receiving its per frame processing.
/// </summary>
/// <returns>bool; Was the light placed into the world?</returns>
bool BuildingLightClass::Unlimbo(Coord const & coord, Dir256 dir)
{
	if (BASECLASS::Unlimbo(coord, dir)) {
		Logic.Submit(this);
		return(true);
	}
	return(false);
}


/// <summary>
/// The mode a click on this light's tower, or Deploy, sets next (spotlight.h), or -1 where the player may not change
/// it: outside the game's rules, or a light its scenario switched off.
/// </summary>
int BuildingLightClass::Player_Next_Mode(void) const
{
	if (!Spotlights_Hunt()) return(-1);
	return(Spotlight::Next_Mode(IdleBehavior));
}


/// <summary>
/// Sets the mode a player chose (EventClass::LIGHT_MODE, on every machine alike): the beam drops what it was chasing
/// and takes up the mode from where it points. A circling light finds its next target by itself.
/// </summary>
void BuildingLightClass::Player_Set_Mode(int mode)
{
	if (!Spotlights_Hunt() || !Spotlight::Is_Player_Mode(mode) || !Spotlight::Can_Step_From(IdleBehavior)) return;
	Target = NULL;
	Set_Behavior_Type((LightBehaviorType)mode);
	DebugString("[LIGHT_MODE] frame=%d tower=%d mode=%s\n", (int)Frame, Owner != NULL ? Owner->Fetch_ID() : -1, LightBehaviorNames[mode]);
}


/// <summary>
/// Sends the order that steps the player's own Light Tower mode or Light Post color, when the object is one.
/// Returns true when the order was sent (the click or key is used up).
/// </summary>
bool BuildingLight_Mode_Order(ObjectClass * object)
{
	if (object == NULL || object->RTTI != RTTI_BUILDING || PlayerPtr == NULL) return(false);
	BuildingClass * building = (BuildingClass *)object;
	if (building->House != PlayerPtr || !building->IsActive || building->Strength <= 0) return(false);
	if (building->Class != NULL && LampPost::Is_Colorable_Post(building->Class->IniName, building->Class->LightIntensity, building->Class->IsInvisibleInGame)) {
		EventClass event(PlayerPtr->HeapID, EventClass::LIGHT_MODE, TargetClass(building));
		event.Data.Stance.IsOn = (unsigned char)LampPost::Next_Color(building->LampColor);
		OutList.push_back(event);
		return(true);
	}
	if (building->BuildingLight == NULL) return(false);
	int const mode = building->BuildingLight->Player_Next_Mode();
	if (mode < 0) return(false);
	EventClass event(PlayerPtr->HeapID, EventClass::LIGHT_MODE, TargetClass(building));
	event.Data.Stance.IsOn = (unsigned char)mode;
	OutList.push_back(event);
	return(true);
}


/// <summary>
/// A Light Tower or Light Post's hover label: its name and the mode/color word when it is not the default, else NULL.
/// </summary>
char const * BuildingLight_Help_Text(BuildingClass const * building, char const * name)
{
	if (building == NULL || name == NULL) return(NULL);
	char const * word = nullptr;
	if (building->Class != NULL && LampPost::Is_Colorable_Post(building->Class->IniName, building->Class->LightIntensity, building->Class->IsInvisibleInGame)) {
		word = LampPost::State_Word(building->LampColor);
	} else if (building->BuildingLight != NULL && Spotlights_Hunt()) {
		word = Spotlight::State_Word(building->BuildingLight->IdleBehavior);
	}
	if (word == NULL) return(NULL);
	static char _text[96];
	std::snprintf(_text, sizeof(_text), "%s (%s)", name, word);
	return(_text);
}
