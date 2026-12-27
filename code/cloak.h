/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "always.h"
#include "cloak.hh"
#include "coord.h"
#include "rect.h"
#include "visual.hh"

class TechnoClass;
class HouseClass;
class Surface;
struct GpuMeshInstance;

/*
 * Legacy cloaking visual state aliases matching Westwood specifications and
 * modernization engine hooks.
 */
#ifndef VISUAL_CLOAKED
#define VISUAL_CLOAKED     VISUAL_HIDDEN
#endif
#ifndef VISUAL_FADING_OUT
#define VISUAL_FADING_OUT  VISUAL_DARKEN
#endif
#ifndef VISUAL_FADING_IN
#define VISUAL_FADING_IN   VISUAL_INDISTINCT
#endif

/*
 * Modern semantic stealth visual transition states.
 */
enum StealthVisualStateType {
	STEALTH_STATE_UNCLOAKED = 0, // Fully visible (normal rendering)
	STEALTH_STATE_FADING_OUT,    // Entering cloak (energy sweep ripples down)
	STEALTH_STATE_CLOAKED,       // Fully cloaked (optical camouflage active)
	STEALTH_STATE_FADING_IN      // Exiting cloak (energy sweep ripples up)
};

/*
 * Optical camouflage shader & simulation parameters.
 * Transmitted to the Modern HD rendering pipeline or evaluated by the optical blitter.
 */
struct OpticalCamouflageParams {
	float DistortionStrength;    // Amplitude of refractive distortion wave
	float ChromaticAberration;   // Channel wavelength dispersion factor
	float EnergySweepProgress;   // [0.0..1.0] wavefront position across voxel bounds
	float EnergySweepBandWidth;  // Width in pixels of active energy sweep band
	float ShimmerWavePhase;      // Time-varying phase for subtle friendly shimmer
	float Alpha;                 // Overall translucency (0.0 = completely invisible)
	bool  IsFriendly;            // True if owned by player or allied house
	bool  IsRevealed;            // True if enemy unit is detected by sensor arrays / mobile detectors / proximity
	bool  IsModernHD;            // True if Modern HD shader pipeline is active
	float BoundingBoxMinZ;       // Voxel bounds minimum Z in leptons
	float BoundingBoxMaxZ;       // Voxel bounds maximum Z in leptons
	Rect  ScreenBounds;          // Unit 2D screen bounding rectangle
};

/*
 * StealthEngineClass: Modernized stealth cloaking engine and optical camouflage manager.
 * Replaces the legacy 1999 dither-mesh skipping with an optical camouflage / refractive
 * distortion effect in Modern HD mode, while preserving 100% authentic retro blitting in Classic mode.
 */
class StealthEngineClass {
public:
	static void Init(void);
	static bool Is_Modern_HD(void);

	/*
	 * Evaluates whether an enemy cloaked unit is revealed to the viewing house: the cell it
	 * stands on is sensed by that house (CellClass::Is_Sensed, sensor arrays), the simulation's
	 * own rule (docs/gpu_water_stealth.md section 2.2). Only picks the look of an object the
	 * draw already shows (Visual_Character decides whether it is drawn at all).
	 */
	static bool Is_Unit_Revealed(TechnoClass const * techno, HouseClass const * viewer_house);

	/*
	 * Computes optical camouflage parameters for the given techno object from the
	 * perspective of the viewing house.
	 */
	static OpticalCamouflageParams Evaluate_Camouflage(TechnoClass const * techno, HouseClass const * viewer_house);

	/*
	 * Renders optical camouflage onto the target surface:
	 * - Modern HD mode: Refractive distortion wave, chromatic aberration, and energy ripple sweep.
	 * - Classic 1999 mode: Authentic software blitter / dither mesh fallback.
	 */
	static void Render_Optical_Camouflage(Surface & surface, Rect const & cliprect, Point2D const & screen_pos, Rect const & unit_bounds, OpticalCamouflageParams const & params);

	/*
	 * What the voxel or the sprite of this object would look like at this moment of its cloak, for the 3D model drawn in its place
	 * (gpumesh.h): how much of it shows, as TechnoClass::Draw_Voxel picks its blitter, and the shimmer its picture would be tagged
	 * with. Leaves the instance as it is for an object that is not cloaked. Render-only.
	 */
	static void Model_Look(TechnoClass const & object, GpuMeshInstance & inst);

	/*
	 * Returns current continuous shimmer wave phase for refractive optical distortion.
	 */
	static float Get_Shimmer_Phase(void);

	/*
	 * Per-frame logic tick.
	 */
	static void AI(void);

	/*
	 * GPU world view, stealth on buildings (docs/gpu_water_stealth.md section 2.1). Opens the
	 * building's silhouette group (gpusprite.h GpuSprite_Begin_Cloak_Group) when the building is
	 * fading or cloaked and the GPU draws the world in Modern HD; returns the token for
	 * Gpu_Building_Group_End. Only call for a building the draw has already let through (never
	 * for one hidden from the player). Render-only; nothing at any other time.
	 */
	static int Gpu_Building_Group_Begin(TechnoClass const * building);
	static void Gpu_Building_Group_End(int token);

private:
	static float ShimmerPhase;
	static unsigned int LastFrameTick;
};
