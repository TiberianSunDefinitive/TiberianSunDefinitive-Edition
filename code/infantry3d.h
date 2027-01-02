/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"
#include "do.hh"
#include "infantryanim3d.h"
#include "point.h"
#include "ragdoll.h"
#include "rect.h"

class AbstractClass;
class InfantryClass;
class InfantryTypeClass;
class LightConvertClass;
class WeaponTypeClass;

namespace Infantry3D {
	void Preload_Scenario(void);
	void Begin_Frame(void);
	void Forget(int id);
	void Clear(void);
	bool Has_Resident_Model(InfantryClass const & unit);
	// Its model is being read from the disk: until it is there nothing is drawn in its place.
	bool Is_Coming(InfantryClass const & unit);
	bool Draw(InfantryClass const & unit, Point2D point, Rect const & clip, int brightness, int height_agl, int glide_height);
	// He has just fired this weapon.
	void Note_Fire(InfantryClass const & unit, WeaponTypeClass const * weapon);
	// The end of the barrel his model has on the target with this shot. False when it has none there, or when he has not been drawn as a model lately.
	bool Muzzle(InfantryClass const & unit, AbstractClass const * target, Coord & muzzle);
	// Where the nozzle of his weapon is on the screen from Fire_Coord(0), as he was last drawn at a shot, tactical px. False when he was not drawn as a model then.
	bool Spray_Offset(InfantryClass const & unit, float (&px)[2]);
	// The one flame of a shot with this weapon is that of his model.
	bool Shows_Own_Flame(InfantryClass const & unit, WeaponTypeClass const & weapon);
	// The lamp on his head as drawn in the current or previous picture, and where he looked, radians from east to north.
	// When out_px/out_has_px are given, out_px receives exact flare pixels from the current picture's draw point.
	bool Head_Lamp(InfantryClass const & unit, Coord const & at, Coord & lamp, double & aim, float (*out_px)[2] = nullptr, bool * out_has_px = nullptr);

	// The pack of a jump jet soldier as his model stands in this picture: its nozzles, what carries them and his tactical draw point.
	struct PackShown
	{
		JumpjetPack::Nozzles Nozzles;
		GpuMeshPose::Mat34 Frame;
		float DrawX = 0.0f;
		float DrawY = 0.0f;
		float ZAdjust = 0.0f;
	};
	// False when he was not drawn as a model that has such a pack.
	bool Pack_Shown(InfantryClass const & unit, PackShown & pack);

	// Deterministic flat-slot capacity for Draw_Passerby Motion storage (96 SimCrowd + 288 GpuCrowds + 128 fallback).
	inline constexpr int PASSERBY_SLOTS = 512;

	// One of the crowd in the streets (gpucrowds.cpp, simcrowd.cpp), who is no InfantryClass.
	struct Passerby
	{
		InfantryTypeClass const * Type = nullptr;
		LightConvertClass const * Colours = nullptr;
		std::uint32_t ID = 0;		// His own among the crowd.
		double X = 0.0;				// Where he is drawn, cells,
		double Y = 0.0;
		double GoesX = 0.0;			// and how far he gets in a tick.
		double GoesY = 0.0;
		int Z = 0;					// Leptons.
		int GroundZ = 0;
		double FacingX = 1.0;
		double FacingY = 0.0;
		DoType Doing = DO_STAND_READY;
		double Cycles = 0.0;		// How often he has gone through the clip he walks by; its whole turns may be left out.
		bool UnwrappedCycles = false;	// True when Cycles is monotonically unwrapped (GpuCrowds) rather than [0, 1) wrapped.
		double Done = -1.0;			// How much is over of an action that ends, 0 .. 1.
		int Brightness = 1000;
		float Shown = 1.0f;			// The share of him that is there.
		bool HoldingUmbrella = false;	// Rotates right arm chain into umbrella-shaft grip via Turn_Chain.
		bool HasGlance = false;			// True when GlanceRad overrides random idle glance.
		float GlanceRad = 0.0f;			// Directional glance angle toward threat/train, clamped [-0.65, +0.65] rad.
		float StartleRecoil = 0.0f;		// 0..1 startled upper-chest recoil weight (0.35 s, +10 deg).
		int SlotIndex = -1;				// Deterministic flat-slot index (0..PASSERBY_SLOTS-1); <0 hashes ID into fallback bank.
	};

	// His model is there to draw him with; it is read when it is asked for the first time.
	bool Has_Model(InfantryTypeClass const & type);
	// False without a model or room for it: his picture is drawn then.
	bool Draw_Passerby(Passerby const & who);

	// What a soldier's model looked like when it was last drawn, for the body he leaves behind (infantryphysicsfx.cpp).
	struct BodyLook
	{
		char Name[32] = {};		// Empty without a model.
		int Scheme = 0;
		int ID = 0;
		bool Legless = false;
		bool Horde = false;
		bool HasRamp = false;
		float HouseRamp[16][3] = {};
		bool HasPose = false;	// Else he stood ready, or lay as his death ends.
		int Death = -1;			// The action he died in, once that is over.
		float Yaw = 0.0f;
		InfantryAnim3D::Pose Pose;
	};

	struct BodyPlace
	{
		Coord At;				// His hips, to the lepton,
		float DrawX = 0.0f;		// and in tactical pixels.
		float DrawY = 0.0f;
		float Over = 0.0f;		// How high they are over the ground, mesh units.
		int GroundZ = 0;		// Leptons.
		float Up[3] = { 0.0f, 0.0f, 1.0f };		// Upward normal of the ground, in the mesh's axes.
		bool InWater = false;	// Nothing of him shows under its surface,
		float OverWater = 0.0f;	// which is this far below his hips.
		int Brightness = 1000;
		float Gone = 0.0f;		// The share that has dissolved.
	};

	// Reads the soldier only; he may be dead already.
	BodyLook Look_Of(InfantryClass const & unit);
	// The model is there to draw him with.
	bool Has_Body(BodyLook const & look);
	// Lets go of him: he moves at this speed, turning like this, from where he was last seen. False without a model.
	bool Let_Go(BodyLook const & look, Ragdoll::Vec const & speed, Ragdoll::Vec const & spin, Ragdoll::Doll & doll);
	// The pose is that of a Doll, about his hips.
	bool Draw_Body(BodyLook const & look, BodyPlace const & place, InfantryAnim3D::Pose const & pose);
}
