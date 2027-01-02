/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "airjet.h"
#include "carrierwalkmath.h"
#include "coord.h"
#include "matrix3d.h"
#include "meshpose.h"
#include "point.h"
#include "rect.h"

class AbstractClass;
class AnimClass;
class BuildingClass;
class BulletClass;
class FootClass;
class InfantryClass;
class ShapeSet;
class TechnoClass;
class TechnoTypeClass;
class UnitClass;
class VoxelAnimClass;
class VoxelAnimTypeClass;
class WaveClass;
struct GpuMeshInstance;
struct GpuMeshShown;

namespace HullGround
{
	struct Stand;
}

/*
 * Vehicles and aircraft whose 1999 voxel is replaced by a real-time 3D model (gpumesh.h, HD\Vehicles\<voxel>.TSM): the hull stands
 * where the voxel would, and what the game does not tell a voxel is worked out here from picture to picture: how far the
 * wheels and belts have rolled, how fast the fans turn, where the Mammoth's feet stand. The Cyborg Reaper's sprite is replaced
 * the same way, for its feet stand as the Mammoth's do. Render-only memory by object number, never saved, checksummed or read
 * by the simulation. HD artwork in the Modern HD GPU world view.
 */
namespace Vehicle3D
{
	// Where and how the voxel would be drawn in this picture. The matrices are the voxel drawer's own, without the view's.
	struct Placement
	{
		char const * Model = nullptr;		// The file's name, which is the voxel's.
		Point2D DrawPoint = Point2D(0, 0);
		Rect Clip = Rect(0, 0, 0, 0);
		int Brightness = 0;					// Before TechnoClass::Apparent_Brightness, as Draw_Voxel takes it.
		Matrix3D Hull;
		bool HasTurret = false;
		Matrix3D Turret;					// Without the step back at a shot, which the model does by itself.
		float TurretX = 0.0f;
		float BarrelPitch = 0.0f;			// Radians, upward.
		float DrumTurn = 0.0f;				// Of a crusher's drums (RollerFX::Drum_Angle), radians.
		bool Harvesting = false;
		float FlightPose = -1.0f;			// Of an aerial harvester: AirHarv::Flight_Pose_Frame.
		bool BlueTiberium = false;
		bool Digging = false;				// On its way into or out of the ground, which cuts it: Stand says where the ground is.
		float Tilt = 0.0f;					// Then: quarter turns nose down (DigPose::Pose). Hull has it already.
		int SunkRows = 0;					// Depth keys by which Get_Z_Adjust has it lower than it is drawn, which are not to sink the model.
		int PictureBottom = 0;				// The last row of the voxel's picture under DrawPoint, for a cloaked machine that does not dig.

		bool Carried = false;				// Hung under a carrier or in the air: what stands on the ground otherwise hangs still.
		bool CastShadow = false;
		bool OverDeck = false;				// That ground is a bridge's deck, though the object is not on the bridge.
		Point2D ShadowPoint = Point2D(0, 0);	// The point on the ground below it, where the voxel's shadow would be laid.
		bool ShadowLaid = false;			// That is a place of its own (RenderInterp::Pixel_Under) and leaves out this part of a pixel, not DrawPoint's.
		float ShadowRestX = 0.0f;
		float ShadowRestY = 0.0f;
		int ShadowZAdjust = 0;
		Matrix3D Shadow;					// The locomotor's Shadow_Matrix, whose upward axis is the ground's.
		HullGround::Stand const * Stand = nullptr;	// On uneven ground: how it stands there. Hull and Shadow have it already.

		// What an idle animation does to a machine on legs (IdleAnim::DrawPose); the feet stay where they stand.
		bool IdleWalk = false;
		float IdlePhase = 0.0f;
		float Pitch = 0.0f;					// Nose up, and leaning to the left, radians: not in Hull.
		float Roll = 0.0f;
		Point2D Slide = Point2D(0, 0);		// Part of DrawPoint.

		// The Reaper in a cliff leap (LeapFXMath::Legs).
		float Crouch = 0.0f;
		float Air = 0.0f;
		float Leap = 0.5f;
		bool Leaps = false;					// It is off the ground.
		float Dying = -1.0f;				// Seconds of the game since it was destroyed, while its count runs down; below 0 it lives.
	};

	/*
	 * The model this object is drawn as, of the type's one or two (<model>_2, GpuMeshPose::Second_Look): the name to give a Placement,
	 * Stands_In and Takes_Over. A machine of the second look waits for its file with the voxel, so that no machine ever changes
	 * its look; where that file is missing or is no model of the same kind, all have the first.
	 */
	char const * Look(TechnoClass const & object, char const * model);

	bool Enabled(void);
	bool Has_Candidate(TechnoTypeClass const & type);
	// The object is seen as the 3D models are drawn, and the model of that name is loaded and none of the walkers' (Unit_Draw_Shape draws those).
	bool Stands_In(FootClass const & object, char const * model);
	// And this draw of it is to be the model (including move-preview ghosts while GpuSprite_Ghost_Open()). Asked before anything of the voxel is left out.
	bool Takes_Over(FootClass const & object, char const * model);
	bool Is_Mammoth(char const * model);
	bool Is_Reaper(char const * model);
	bool Is_Defender(char const * model);
	bool Is_Walker(char const * model);
	bool Has_Cradle(char const * model);
	bool Has_Turret(char const * model);
	bool Has_Barrel(char const * model);
	bool Has_Fans(char const * model);
	bool Has_Drums(char const * model);
	// The curve this vehicle rolls round in where the game turns it on the spot (driveturn.h), leptons.
	void Turning_Circle(UnitClass const & unit, double & radius, double & axle);

	// Adds it to the frame; false when it could not be and the voxel has to be drawn.
	bool Draw(FootClass const & object, Placement const & at);
	/*
	 * How far the loader of a refinery that is drawn as a model has taken this harvester's tank in, 0 to 1. Draw shows the tank on its
	 * way beside the emptied truck. Below 0 for any other harvester, and where the tank has no model.
	 */
	float Tank_In(UnitClass const & truck);
	// Hovering Limpet Drone, Hunter-Seeker droid, and Drop Pod (falling and opened).
	bool Draw_Limpet(UnitClass const & unit, Point2D const & xy, Rect const & clip, int brightness);
	bool Draw_Hunter_Seeker(UnitClass const & unit, Point2D const & xy, Rect const & clip, int brightness);
	bool Draw_Drop_Pod_Fall(InfantryClass const & pod, Point2D const & xy, Rect const & clip, int direction);
	bool Draw_Drop_Pod_Open(AnimClass const & anim, Point2D const & xy, Rect const & clip);
	bool Draw_Voxel_Anim(VoxelAnimClass const & anim, Point2D const & xy, Rect const & clip);
	// Pins DamageFX welding glow/sparks to the Repair Vehicle's articulated lamp tip when it is welding patient_id.
	bool Repair_Weld(unsigned patient_id, Coord & at, float & burn);
	// Places or suppresses WeldingSys spark particles for a 3D Repair Vehicle (-1 = not one, 0 = suppress, 1 = shifted).
	int Repair_Spark(AbstractClass const * source, Coord const & raw_pos, Coord const & system_pos, Coord & out_place);

	/*
	 * A machine that deploys is a building to the game from then on, with pictures of its own. A model that can deploy (meshdeploy.h)
	 * goes on as itself: it stands where the machine stood, unfolds with the building's build-up and folds up when that packs.
	 */

	// The building is seen as the 3D models are drawn, and the machine it was has a model that can deploy (or is a static LANDMINE).
	bool Stands_In(BuildingClass const & building);
	// And in this picture it is to be that model. The same for the building's body and for its extras, whose draw adds the model.
	bool Takes_Over(BuildingClass const & building);
	// Suppresses active building overlay animations (BANIM_ACTIVE_ONE..FOUR) when the deployed 3D model draws its own.
	bool Hides_Building_Anim(AnimClass const & anim, BuildingClass const & owner);
	// Subtle red ground light emitted by a powered deployed Stealth Generator (MSTL).
	void Add_Deployed_Light(BuildingClass const & building);
	// Swaps MWARMK / GACNSTMK / GTCNSTMK to the 3D-vehicle build-up TC32 twin when present.
	ShapeSet const * Buildup_Shape(BuildingClass const & building, ShapeSet const * buildup);
	// Adds it to the frame, from the draw point and clipping rectangle of the building's pictures; false when they have to be drawn after all.
	bool Draw(BuildingClass const & building, Point2D const & xy, Rect const & clip);
	// A walker was added to the frame like this (UnitClass::Unit_Draw_Shape). Should it deploy, its building goes on from there.
	void Note_Emp_Fire(UnitClass const & unit);
	void Note_Walker(UnitClass const & unit, GpuMeshInstance const & inst, GpuMeshShown const & shown);

	/*
	 * For the feet of a machine that stand on the map (walkfeet.h). The height of the ground, in mesh units, at a place in the mesh's axes
	 * under a machine that is drawn z leptons high; a cliff's foot or top is not the ground it stands on. And how much farther the feet
	 * lie from the draw point, in the hull's frame, than the machine is drawn from its place: at 1x it is drawn at whole pixels, and an
	 * idle animation slides the body over its feet.
	 */
	double Foot_Height(bool on_bridge, double x, double y, double z);
	void Foot_Shift(Coord const & drawn, float yaw, Point2D const & slide, float rest_x, float rest_y, float & x, float & y);

	// This unit has just been made of a deployed machine that was drawn as this model here: it has not walked yet.
	bool Packed_Up(UnitClass const & unit, char const * model);
	// Its model tips by itself when it fires, so its springs are not pushed as well (VehicleAttitude::Note_Fire).
	bool Kicks_Itself(UnitClass const & unit);

	// How the model of this object was drawn last and where its lift ducts were then, for the jets that come out of them (airjet.h): how many, each
	// with the node its mouth is fixed to. Only after a Draw that took it. frames and mouths hold VehicleParts::DUCTS_MAX.
	int Shown_Ducts(FootClass const & object, AirJet::Body & body, GpuMeshPose::Mat34 * frames, AirJet::Mouth * mouths);

	// Another game begins or is loaded: nothing of what was seen and fired before belongs to it.
	void Forget(int id);
	void Clear(void);
	inline void Reset(void) { Clear(); }

	// Presentation-only APC / ground-transport rear door, boarding ghost, and soldier exit step-out state (zero gameplay effect).
	inline constexpr int MAX_TRANSPORT_DOORS = 32;
	inline constexpr int MAX_TRANSPORT_GHOSTS = 32;
	inline constexpr int MAX_TRANSPORT_EXITS = 32;

	struct TransportGhostFx
	{
		int TransportId = -1;
		unsigned Seed = 0u;
		Coord StartWorld = Coord(0, 0, 0);	// World position where soldier began step-in.
		float LateralMeshY = 0.0f;			// Lateral offset across the rear ramp in hull mesh units.
		float Progress = 0.0f;				// 0 (foot of ramp) .. 1 (inside recessed bay) over ~0.28s.
		float Color[3] = { 0.72f, 0.62f, 0.26f };
		float Accent[3] = { 0.90f, 0.80f, 0.42f };
		float HeightScale = 1.0f;
		float WidthScale = 1.0f;
		bool IsCyborg = false;
		bool IsQuadruped = false;
	};

	struct TransportDoorFx
	{
		int TransportId = -1;
		Coord WorldCoord = Coord(0, 0, 0);
		Point2D DrawPoint = Point2D(0, 0);
		int ZAdjust = 0;
		float LiftPx = 0.0f;
		GpuMeshPose::Mat34 Hull = GpuMeshPose::Mat34::Identity();
		float HingeX = -19.43f;
		float HalfWidth = 4.15f;
		float HingeZ = 4.30f;
		float TopZ = 14.20f;
		float GroundZ = 0.15f;
		float LeanX = 0.0f;
		bool Front = false;					// True = bow ramp (+X); false = stern ramp (-X).
		float Open = 0.0f;					// 0 (closed) .. 1 (fully lowered).
		float CabinGlow = 0.0f;				// 0 .. 1 warm interior spill intensity.
		float CellLight = 1.0f;				// Apparent local lighting scalar (0..2).
		float ArmorTint[3] = { 0.42f, 0.44f, 0.40f };
		bool HasRiggedRamp = false;			// True if .TSM already animates a rigged ramp/door node.
		bool Moving = false;
	};

	void Note_Transport_Board(UnitClass const & transport, InfantryClass const & passenger);
	void Note_Transport_Exit(UnitClass const & transport, InfantryClass const & passenger);
	bool Transport_Exit_Visual_Offset(InfantryClass const & inf, float & out_dx_px, float & out_dy_px);
	float Transport_Door_Amount(UnitClass const & transport);

	// The rear ramp of a carrier, as its model was drawn last (carrierwalk.h).
	struct RampPlace
	{
		Coord World = Coord(0, 0, 0);
		GpuMeshPose::Mat34 Hull = GpuMeshPose::Mat34::Identity();
		float Lift = 0.0f;					// Mesh units over World.
		CarrierWalkMath::Carrier Carrier;
	};
	// False, and ramp as it was, for one that has none, is not seen whole or stands in the water or on a bridge.
	bool Ramp(UnitClass const & transport, RampPlace & ramp);
	void Open_Ramp(UnitClass const & transport);
	bool Drives(UnitClass const & transport);
	UnitClass const * Find_Carrier(int id);

	int Transport_Doors_For_Fx(
		TransportDoorFx * out_doors,
		int max_doors,
		TransportGhostFx * out_ghosts = nullptr,
		int max_ghosts = 0,
		int * out_ghost_count = nullptr);

	// The house colours and the light the object's 1999 art would be drawn with (LightConvertClass::Apply_Tint, TcLight).
	void Set_Light(TechnoClass const & object, int brightness, GpuMeshInstance & inst);

	// True geometric upward ground normal in mesh world axes (including SoftTerrain residual tilt when active).
	void Ground_Normal(Coord const & at, bool on_bridge, bool floats, float out[3]);

	// The ground or the road below this place, for an instance that casts a shadow on it (gpumesh.h, GroundLevel and OnModel).
	void Stand_On(Coord const & at, bool on_bridge, GpuMeshInstance & inst);

	// A Carryall lies over its load in every pixel, and over the machine it comes down on or rises from (GpuMeshPose::Stacked).
	void Stack(FootClass const & object, GpuMeshInstance & inst);

	// Presentation only: a railgun of this machine has fired this shot of its burst. Its missiles share the rearm timer and kick nothing.
	void Note_Railgun(TechnoClass const & object, int burst);

	/*
	 * Shots, for the eye only. The game fires from fixed points of the 1999 art, and what it reads, saves and sends stays there. A
	 * shot of a machine that is drawn as a model is drawn from the model's own muzzle, and runs into the true line on its way.
	 */

	// The place in the world this shot of a burst leaves the model at, slot being its weapon's. False when the machine has not been drawn as one lately.
	bool Muzzle(TechnoClass const & object, bool railgun, int slot, int burst, Coord & muzzle);

	// Where the lamps are on the model it is drawn as, when they are not where the voxel has them; null when they are, or when it is drawn as none.
	GpuMeshPose::LampPlace const * Lamps(TechnoClass const & object);

	// The lamps of a spot on the part of the model that carries them: a pair, or twice the one there is.
	struct LampStand
	{
		Coord Left = Coord(0, 0, 0);
		Coord Right = Coord(0, 0, 0);
		float LeftPx[2] = {};
		float RightPx[2] = {};
		bool HasPx = false;					// True when LeftPx/RightPx come from the current picture's draw point.
		double Aim = 0.0;					// Where that part points, radians from east to north.
		Coord Middle(void) const { return(Coord((Left.X + Right.X) / 2, (Left.Y + Right.Y) / 2, (Left.Z + Right.Z) / 2)); }
		void Middle_Px(float (&out)[2]) const { out[0] = 0.5f * (LeftPx[0] + RightPx[0]); out[1] = 0.5f * (LeftPx[1] + RightPx[1]); }
	};
	// As that part was drawn in the current or previous picture, for a machine standing at this place. False when not drawn as a model.
	bool Lamp_Stand(TechnoClass const & object, GpuMeshPose::LampSpot const & spot, Coord const & at, LampStand & stand);

	// The two mouths its flame leaves (shaderfx.cpp), the left one first. False as above.
	bool Nozzles(UnitClass const & unit, Coord (&out)[2]);

	// Exhaust pipe mouths (returns -1 when no 3D exhaust entry exists, 0 to suppress, or 1..2 world mouths + outward XZ directions).
	int Exhausts(TechnoClass const & object, Coord (&pos)[2], float (&dir_x)[2], float (&dir_y)[2], GpuMeshPose::ExhaustStyle & style, float & scale);
	// Rocket pod stern backblast anchor and backward XZ direction (TDMLRS, HVR).
	bool Backblast(TechnoClass const & object, Coord & at, float & dir_x, float & dir_y);
	// Measured ground-contact track/wheel gauge (leptons) for 3D models.
	bool Track_Gauge(TechnoClass const & object, int & left_lep, int & right_lep, int & contact_lep);
	// Measured ground-contact dust anchor (leptons behind/ahead, lateral half-span, single-track flag, width scale).
	bool Dust_Contact(TechnoClass const & object, bool reverse, int & back_lep, int & side_lep, bool & single, float & width_scale);
	// Walker footfall spacing and dust scale for 3D walkers.
	bool Walker_Foot(UnitClass const & unit, float & side_lep, float & foot_scale, float & stride_lep);

	// What was fired there: a railgun's beam between these ends or the sparks of a welding lamp, a bullet that has just been made, a firing animation.
	void Note_Beam(Coord const & start, Coord const & end, Coord const & muzzle);
	void Note_Twin_Beam(Coord const & muzzle);		// The beam noted last is one of a pair: the other leaves here for the same end.
	void Note_Shot(BulletClass const & bullet, Coord const & muzzle, Coord const & target);
	void Note_Flash(AnimClass const & anim, Coord const & muzzle);
	// An animation that is drawn so far from its place because what it belongs to is (RenderInterp::Aside_Of).
	void Note_Struck(AnimClass const & anim, Coord const & shift);

	// And where to draw it. Each answers the game's own place for what no model fired.
	Coord Beam_Start(Coord const & start);
	Coord Beam_Place(Coord const & place);			// Of a particle round a beam, or of a spark.
	bool Twin_Place(Coord const & place, Coord & twin);	// Where the same particle goes round the other beam of a pair. False for a single one.
	Coord Shot_Place(BulletClass const & bullet);	// It also goes over to where its target is drawn on its way there.
	Coord Shot_Drift(BulletClass const & bullet);	// What that adds to its velocity.
	float Shot_Left(BulletClass const & bullet);	// How much of its way from the muzzle to its true path is left: 1 at the muzzle, 0 on the path.
	Coord Strike_Shift(BulletClass const & bullet, Coord const & at);	// How far from there the impact of a shot is drawn. Asked before it does its damage.
	Coord Struck_Shift(AnimClass const & anim);		// Note_Struck's.
	bool Anim_Shift(AnimClass const & anim, int & dx, int & dy, int & dz);	// That, or for one on a host RenderInterp::Host_Shift. False without either.
	Coord Wave_Start(WaveClass const & wave);
	Point2D Flash_Shift(AnimClass const & anim);	// Pixels.

	/*
	 * How much nearer, in depth keys, an upright picture at this place has to be drawn to lie over the model that stands or breaks
	 * there. Over a voxel an explosion lies by itself, for a voxel is as flat as the explosion; a model's near side is nearer.
	 */
	int Cover(Coord const & place);

	/*
	 * What a wreck keeps of the model its machine was drawn as (collapsefx.cpp): the pose of its last moment and its colours by
	 * value, the model by its name, so neither the dead object nor a mesh that may be unloaded is ever asked again.
	 */
	struct WreckModel
	{
		char Name[16] = {};					// Empty: the machine was no model, and its voxel breaks.
		int NodeCount = 0;
		GpuMeshPose::Mat34 Nodes[GpuMeshPose::RIG_NODES_MAX];	// Against the hull's voxel.
		unsigned Turret = 0;				// The nodes the turret carries, one bit each,
		GpuMeshPose::Mat34 TurretFrame;		// and the turret's voxel against the hull's.
		float Belts[2] = {};
		float HouseRamp[16][3] = {};
		float Tint[3] = { 1.0f, 1.0f, 1.0f };
		float Below = 0.0f;					// Mesh units it reached into the ground as it stood.
		bool OnBridge = false;

		// A machine on legs that falls as one piece (walkerwreck.h). Its nodes are about the place it stood at, in the world's axes.
		bool Walks = false;
		float Heading = 0.0f;				// Which way it topples, radians,
		float Phase = 0.0f;					// and of its shudder.
		unsigned LeftOut = 0;				// Nodes that do not show, one bit each.
	};

	struct WreckLook
	{
		int Brightness = 1000;
		float Burnt = 0.0f;					// The damage look's strength.
		float Seed = 0.0f;					// 0 .. 1
		float Dissolve = 0.0f;				// 0 .. 1
		int Sunk = 0;						// Leptons it has gone down into the ground, already taken off the place's height.
		bool Floats = false;				// The ground there is water, which carries nothing.
	};

	// One loose part of a machine on legs: turned about its own middle and moved, in the hull's frame, radians and leptons.
	struct WreckPart
	{
		float Yaw = 0.0f, Pitch = 0.0f, Roll = 0.0f;
		float X = 0.0f, Y = 0.0f, Z = 0.0f;
	};
	enum { WRECK_BODY, WRECK_LEG_FL, WRECK_LEG_FR, WRECK_LEG_RL, WRECK_LEG_RR, WRECK_PARTS };

	// The hull as it was just drawn, for a vehicle on uneven ground: its locomotor's matrix has another tilt. False, and hull as it was, for any other.
	bool Shown_Hull(UnitClass const & unit, Matrix3D & hull);
	// Hull is the matrix the hull's voxel would be drawn with; false when the machine has no model that breaks (the walkers: below).
	bool Take_Wreck(FootClass const & object, Matrix3D const & hull, Coord const & at, bool has_turret, float turret_x, float turret_yaw, bool water, WreckModel & out);
	// The same of a deployed machine, a walker too; false when it has not been drawn as its model lately.
	bool Take_Wreck(BuildingClass const & building, Matrix3D const & hull, WreckModel & out);
	// The same of the Titan, the Wolverine, the Juggernaut and the Core Defender. Side, -1 or 1, is the one it topples to if there is
	// room; lean and phase are 0 .. 1 and make no two alike.
	bool Take_Walker_Wreck(UnitClass const & unit, Coord const & at, float side, float lean, float phase, WreckModel & out);

	// Each draws what the voxel of the same matrix and place would show; false when it could not, and the voxel has to.
	bool Draw_Wreck(WreckModel const & wreck, Matrix3D const & hull, bool with_turret, Coord const & at, WreckLook const & look);
	bool Draw_Wreck_Turret(WreckModel const & wreck, Matrix3D const & turret, Coord const & at, WreckLook const & look);
	bool Draw_Wreck_Parts(WreckModel const & wreck, Matrix3D const & hull, WreckPart const (&parts)[WRECK_PARTS], Coord const & at, WreckLook const & look);
	// A piece of scrap of this wreck, turned like its voxel.
	bool Draw_Wreck_Scrap(WreckModel const & wreck, VoxelAnimTypeClass const & type, Matrix3D const & turned, Coord const & at, WreckLook const & look);
	// A walker this many seconds of the game after the hit.
	bool Draw_Walker_Wreck(WreckModel const & wreck, float seconds, Coord const & at, WreckLook const & look);

	void Preload_Scenario(void);
	// Once a frame: has the models of what is in the match loaded before it comes into view.
	void Preload(void);
}

inline bool Vehicle3D_Draw_Voxel_Anim(VoxelAnimClass const & anim, Point2D const & xy, Rect const & clip)
{
	return(Vehicle3D::Draw_Voxel_Anim(anim, xy, clip));
}
