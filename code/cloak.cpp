/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "cloak.h"

#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_surface.h"
#include "bgfxbackend.h"
#include "building.h"
#include "cell.h"
#include "compositedirty.h"
#include "dsurface.h"
#include "globals.h"
#include "gpumesh.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "house.h"
#include "renderinterp.h"
#include "map.h"
#include "rules.h"
#include "session.h"
#include "techno.h"
#include "techtype.h"

#include <algorithm>
#include <cmath>
#include <vector>

float StealthEngineClass::ShimmerPhase = 0.0f;
unsigned int StealthEngineClass::LastFrameTick = 0;

static inline void Unpack_565_Pixel(uint16_t pixel, uint8_t & r, uint8_t & g, uint8_t & b)
{
	r = static_cast<uint8_t>(((pixel >> 11) & 0x1F) * 255 / 31);
	g = static_cast<uint8_t>(((pixel >> 5) & 0x3F) * 255 / 63);
	b = static_cast<uint8_t>((pixel & 0x1F) * 255 / 31);
}

static inline uint16_t Pack_565_Pixel(uint8_t r, uint8_t g, uint8_t b)
{
	return static_cast<uint16_t>(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static float Building_Cloak_Fade(BuildingClass const & b, bool & out_fading)
{
	float const behind = 1.0f - RenderInterp::Alpha();
	float level = (b.Cloak == CLOAKED && b.TranslucencyLevel <= 0)
		? 15.0f
		: static_cast<float>(b.TranslucencyLevel);
	bool const cloaking = (b.Cloak == CLOAKING && b.TranslucencyLevel < 15);
	bool const uncloaking = (b.Cloak == UNCLOAKING && b.TranslucencyLevel > 0);
	out_fading = cloaking || uncloaking || (b.Cloak == UNCLOAKED && b.TranslucencyLevel > 0 && b.TranslucencyLevel < 15);
	if (cloaking) {
		level -= behind;
	} else if (uncloaking) {
		level += behind;
	}
	return std::clamp(level / 15.0f, 0.0f, 1.0f);
}

/// <summary>
/// Initializes the modern stealth cloaking engine and resets wave phase timers.
/// </summary>
void StealthEngineClass::Init(void)
{
	ShimmerPhase = 0.0f;
	LastFrameTick = 0;
}

/// <summary>
/// Queries whether Modern HD visual mode is currently enabled in the graphics backend.
/// </summary>
bool StealthEngineClass::Is_Modern_HD(void)
{
	return(true);
}

/// <summary>
/// Advances the continuous shimmer wave phase and animation timers once per logic frame.
/// </summary>
void StealthEngineClass::AI(void)
{
	if (Frame > 0 && LastFrameTick == static_cast<unsigned int>(Frame)) {
		return;
	}
	LastFrameTick = static_cast<unsigned int>(Frame);

	ShimmerPhase += 0.085f;
	if (ShimmerPhase > 62.831853f) {
		ShimmerPhase -= 62.831853f;
	}
}

/// <summary>
/// GPU world view: opens a cloaked or fading building's silhouette group, so every image it is
/// drawn with (body, bib, door, turret, overlays, its animations) refracts as one object
/// (docs/gpu_water_stealth.md section 2.1). The look follows the building's own fade,
/// TranslucencyLevel 0..15 (one step a game frame while cloaking or uncloaking, so about a
/// second each way, and on low power the field drops the same way), carried smoothly between
/// game frames by the render interpolation; a paused game holds still. Returns 0 when nothing
/// was opened. Render-only: reads the building, changes nothing.
/// </summary>
int StealthEngineClass::Gpu_Building_Group_Begin(TechnoClass const * techno)
{
	if (!GpuSprite_Skip_Cpu || techno == NULL || techno->RTTI != RTTI_BUILDING || !Is_Modern_HD() || !GpuPost_Fx_Scene_Recording()) {
		return 0;
	}
	BuildingClass const * building = static_cast<BuildingClass const *>(techno);
	if (building->Cloak == UNCLOAKED && building->TranslucencyLevel == 0) {
		return 0;
	}
	// Defensive: the draw has already left out a building the player is not shown.
	if (MainWindow && !Debug_Map && building->Visual_Character() == VISUAL_HIDDEN) {
		return 0;
	}
	float const behind = 1.0f - RenderInterp::Alpha();
	float level = static_cast<float>(building->TranslucencyLevel);
	bool const fading = (building->Cloak == CLOAKING && building->TranslucencyLevel < 15) || (building->Cloak == UNCLOAKING && building->TranslucencyLevel > 0);
	if (building->Cloak == CLOAKING && building->TranslucencyLevel < 15) {
		level -= behind;
	} else if (building->Cloak == UNCLOAKING && building->TranslucencyLevel > 0) {
		level += behind;
	}
	float const t = std::clamp(level / 15.0f, 0.0f, 1.0f);
	float const e = t * t * (3.0f - 2.0f * t);
	float const strength = GpuCloakLook::BUILDING_STRENGTH * e;
	if (strength <= 0.0005f) {
		return 0;
	}
	float const phase = ShimmerPhase - 0.085f * behind;
	float const sweep = fading ? t : 0.0f;
	int const previous = GpuSprite_Begin_Cloak_Group(building, phase, strength, GpuCloakLook::BUILDING_EDGE * e, sweep);
	return previous + 2;
}


/// <summary>
/// Closes what Gpu_Building_Group_Begin opened (token 0: nothing).
/// </summary>
void StealthEngineClass::Gpu_Building_Group_End(int token)
{
	if (token > 0) {
		GpuSprite_End_Cloak_Group(token - 2);
	}
}


/// <summary>
/// Returns the current shimmer phase used for refractive wave calculations.
/// </summary>
float StealthEngineClass::Get_Shimmer_Phase(void)
{
	return(ShimmerPhase);
}

/// <summary>
/// Determines if an enemy cloaked unit is detected/revealed to the viewing house: a sensor
/// covers the cell it stands on (Map[cell].Is_Sensed), exactly as the simulation decides.
/// </summary>
bool StealthEngineClass::Is_Unit_Revealed(TechnoClass const * techno, HouseClass const * viewer_house)
{
	if (techno == NULL) {
		return(false);
	}

	if (Debug_Map || Session.ObiWan) {
		return(true);
	}

	if (viewer_house == NULL) {
		return(techno->IsOwnedByPlayer);
	}

	// Friendly and allied units are always visible to their owner and allies
	if (techno->House != NULL &&
		(techno->House == viewer_house || viewer_house->Is_Ally(techno->House) || techno->House->Is_Player_Control())) {
		return(true);
	}

	/*
	 * 2026-11-15 (docs/gpu_water_stealth.md section 2.2): the game's own rule and nothing else.
	 * The simulation reveals a cloaked object to a house only through the sensed flag of the
	 * cell it stands on (CellClass::Is_Sensed, set by powered sensor arrays,
	 * BuildingClass::Enable_Sensor_Array; the same test as TechnoClass::Is_Stealth_Hidden_From
	 * and the raw Visual_Character). Scanners and SENSORS units next to a cloaked object do not
	 * reveal it here: they make it shimmer or uncloak in the simulation (FootClass AI,
	 * BuildingClass::Should_Uncloak), after which the draw shows it by its cloak stage. The old
	 * invented radii (3-cell detector, 1-cell bump) are gone. This only picks the look of an
	 * object the draw already shows; it never makes a hidden object drawn.
	 */
	return(techno->Is_Sensed_By_House(viewer_house));
}

/// <summary>
/// Computes optical camouflage parameters for a given techno object.
/// </summary>
OpticalCamouflageParams StealthEngineClass::Evaluate_Camouflage(TechnoClass const * techno, HouseClass const * viewer_house)
{
	OpticalCamouflageParams params{};
	params.IsModernHD = Is_Modern_HD();
	params.ShimmerWavePhase = Get_Shimmer_Phase();
	params.EnergySweepBandWidth = 14.0f;
	params.BoundingBoxMinZ = 0.0f;
	params.BoundingBoxMaxZ = 100.0f;

	if (techno == NULL) {
		params.Alpha = 1.0f;
		return(params);
	}

	params.IsFriendly = Debug_Map || Session.ObiWan || techno->IsOwnedByPlayer ||
		(techno->House != NULL && techno->House->Is_Player_Control()) ||
		(viewer_house != NULL && techno->House != NULL &&
		 (techno->House == viewer_house || viewer_house->Is_Ally(techno->House)));

	if (techno->RTTI == RTTI_BUILDING) {
		BuildingClass const & b = static_cast<BuildingClass const &>(*techno);
		if (b.Cloak == UNCLOAKED && b.TranslucencyLevel <= 0) {
			params.Alpha = 1.0f;
			params.DistortionStrength = 0.0f;
			params.ChromaticAberration = 0.0f;
			params.EnergySweepProgress = 0.0f;
			return(params);
		}
		bool fading = false;
		float const t = Building_Cloak_Fade(b, fading);
		float const e = t * t * (3.0f - 2.0f * t);
		float const wave = fading ? std::sin(t * 3.14159265f) : 0.0f;
		params.EnergySweepProgress = fading ? t : 0.0f;
		if (params.IsFriendly) {
			params.Alpha = 1.0f - 0.55f * t;
			params.DistortionStrength = (t > 0.001f) ? std::max(0.005f, GpuCloakLook::BUILDING_STRENGTH * e + 0.055f * wave) : 0.0f;
			params.ChromaticAberration = 0.060f * e + 0.095f * wave;
		} else {
			params.IsRevealed = Is_Unit_Revealed(techno, viewer_house);
			if (params.IsRevealed) {
				params.Alpha = 1.0f - 0.65f * t;
				params.DistortionStrength = (t > 0.001f) ? std::max(0.004f, 0.045f * e + 0.045f * wave) : 0.0f;
				params.ChromaticAberration = 0.075f * e + 0.080f * wave;
			} else {
				params.Alpha = 1.0f - t;
				params.DistortionStrength = 0.035f * (1.0f - t);
				params.ChromaticAberration = (0.055f + 0.095f * wave) * (1.0f - t);
			}
		}
		return(params);
	}

	if (techno->Cloak == UNCLOAKED) {
		params.Alpha = 1.0f;
		params.DistortionStrength = 0.0f;
		params.ChromaticAberration = 0.0f;
		params.EnergySweepProgress = 0.0f;
		return(params);
	}

	if (techno->Cloak == CLOAKING) {
		// Entering cloaked state (phase sweep ripples downward 0.0 -> 1.0)
		int stage = techno->CloakingDevice.Fetch_Stage();
		float max_stages = (Rule != NULL && Rule->CloakingStages > 0) ? static_cast<float>(Rule->CloakingStages) : 15.0f;
		float t = std::clamp(static_cast<float>(stage) / max_stages, 0.0f, 1.0f);

		params.EnergySweepProgress = t;
		params.ChromaticAberration = 0.055f + 0.095f * std::sin(t * 3.14159265f);

		if (params.IsFriendly) {
			params.DistortionStrength = 0.045f + 0.055f * std::sin(t * 3.14159265f);
			params.Alpha = 1.0f - (t * 0.55f); // Fade smoothly to 0.45f
		} else {
			params.IsRevealed = Is_Unit_Revealed(techno, viewer_house);
			if (params.IsRevealed) {
				params.DistortionStrength = 0.05f;
				params.Alpha = 1.0f - (t * 0.65f);
			} else {
				params.DistortionStrength = 0.035f * (1.0f - t);
				params.Alpha = 1.0f - t;
			}
		}
		return(params);
	}

	if (techno->Cloak == UNCLOAKING) {
		// Exiting cloaked state (phase sweep ripples upward 1.0 -> 0.0)
		int stage = techno->CloakingDevice.Fetch_Stage();
		float max_stages = (Rule != NULL && Rule->CloakingStages > 0) ? static_cast<float>(Rule->CloakingStages) : 15.0f;
		float stage_ratio = std::clamp(static_cast<float>(stage) / max_stages, 0.0f, 1.0f);
		float t = 1.0f - stage_ratio;

		params.EnergySweepProgress = stage_ratio;
		params.ChromaticAberration = 0.055f + 0.095f * std::sin(t * 3.14159265f);

		if (params.IsFriendly) {
			params.DistortionStrength = 0.045f + 0.055f * std::sin(t * 3.14159265f);
			params.Alpha = 0.45f + (t * 0.55f); // Fade smoothly to 1.0f
		} else {
			params.IsRevealed = Is_Unit_Revealed(techno, viewer_house);
			params.DistortionStrength = params.IsRevealed ? 0.05f : (0.035f * t);
			params.Alpha = params.IsRevealed ? (0.35f + (t * 0.65f)) : t;
		}
		return(params);
	}

	// Fully cloaked (CLOAKED)
	if (params.IsFriendly) {
		// Friendly units render subtle refractive shimmer so player can discern position without clutter
		params.DistortionStrength = 0.050f;
		params.ChromaticAberration = 0.060f;
		params.Alpha = 0.45f;
		params.EnergySweepProgress = 0.0f;
	} else {
		params.IsRevealed = Is_Unit_Revealed(techno, viewer_house);
		if (!params.IsRevealed) {
			// 100% invisible to enemy unless revealed
			params.Alpha = 0.0f;
			params.DistortionStrength = 0.0f;
			params.ChromaticAberration = 0.0f;
			params.EnergySweepProgress = 0.0f;
		} else {
			// Sensor-revealed faint ghostly optical outline
			params.Alpha = 0.35f;
			params.DistortionStrength = 0.045f;
			params.ChromaticAberration = 0.075f;
			params.EnergySweepProgress = 0.0f;
		}
	}

	return(params);
}

namespace {

// An enemy's cloaked machine that nothing gives away.
bool Is_Unseen(OpticalCamouflageParams const & params)
{
	return(!params.IsFriendly && !params.IsRevealed && params.Alpha <= 0.001f);
}

// The scene pass's four values (gpupost.h GpuPost_Fx_Scene_Cloak): phase, strength, edge, sweep.
void Scene_Values(OpticalCamouflageParams const & params, float (&out)[4])
{
	out[0] = params.ShimmerWavePhase - 0.085f * (1.0f - RenderInterp::Alpha());
	out[1] = params.DistortionStrength;
	out[2] = std::clamp(params.Alpha + params.ChromaticAberration * 2.0f, 0.0f, 1.0f);
	out[3] = params.EnergySweepProgress;
}

}	// namespace


void StealthEngineClass::Model_Look(TechnoClass const & object, GpuMeshInstance & inst)
{
	if (object.RTTI == RTTI_BUILDING) {
		BuildingClass const & b = static_cast<BuildingClass const &>(object);
		if (b.Cloak == UNCLOAKED && b.TranslucencyLevel <= 0) {
			return;
		}
		bool fading = false;
		float const t = Building_Cloak_Fade(b, fading);
		inst.Card = (t > 0.001f);
		if (!inst.Card) {
			return;
		}
		OpticalCamouflageParams const params = Evaluate_Camouflage(&object, PlayerPtr);
		inst.Share = params.Alpha;
		Coord const center = b.Center_Coord();
		if (!object.Is_Cloak_Visible_To_Local_Player() && (Map.Is_Shrouded_Apparent(center) || Map.Is_Fogged_Apparent(center))) {
			return;
		}
		if (params.IsModernHD && Is_Modern_HD() && !Is_Unseen(params)) {
			Scene_Values(params, inst.Shimmer);
		}
		return;
	}
	if (object.Cloak == UNCLOAKED) {
		return;
	}
	inst.Card = true;
	switch (object.Visual_Character()) {
		case VISUAL_NORMAL:
			inst.Share = 1.0f;
			break;

		case VISUAL_INDISTINCT:
			inst.Share = 0.75f;
			break;

		case VISUAL_RIPPLE:
			inst.Share = (object.CloakingDevice.Fetch_Stage() == 0) ? 0.75f : 0.5f;
			break;

		default:
			inst.Share = 0.5f;
			break;
	}
	if (!object.Is_Cloak_Visible_To_Local_Player() && (Map.Is_Shrouded_Apparent(object.PositionCoord) || Map.Is_Fogged_Apparent(object.PositionCoord))) {
		return;
	}
	OpticalCamouflageParams const params = Evaluate_Camouflage(&object, PlayerPtr);
	if (params.IsModernHD && Is_Modern_HD() && !Is_Unseen(params)) {
		Scene_Values(params, inst.Shimmer);
	}
}


/// <summary>
/// Renders optical camouflage distortion, chromatic aberration, and energy ripple sweep.
/// In Modern HD mode, samples the underlying buffer with refractive wave offsets and color
/// fringing. In Classic 1999 mode, lets the legacy dither-mesh blitter execute.
/// </summary>
void StealthEngineClass::Render_Optical_Camouflage(Surface & surface, Rect const & cliprect, Point2D const & screen_pos, Rect const & unit_bounds, OpticalCamouflageParams const & params)
{
	(void)screen_pos;

	// In Classic 1999 mode (F11), legacy dither-mesh and predator tables handle rendering cleanly
	if (!params.IsModernHD || !Is_Modern_HD()) {
		return;
	}

	// Enemy units not revealed are 100% invisible: skip drawing and leave underlying buffer clean
	if (Is_Unseen(params)) {
		return;
	}

	if (!unit_bounds.Is_Valid() || unit_bounds.Width <= 0 || unit_bounds.Height <= 0) {
		return;
	}

	Rect surface_rect = surface.Get_Rect();
	Rect clip_bounds = Intersect(cliprect, surface_rect);
	if (!clip_bounds.Is_Valid() || clip_bounds.Width <= 0 || clip_bounds.Height <= 0) {
		return;
	}

	// Blit destination bounds passed from Draw_Voxel / Techno_Blit_Voxel are relative to cliprect.Top_Left()
	Rect abs_unit_bounds(
		cliprect.X + unit_bounds.X,
		cliprect.Y + unit_bounds.Y,
		unit_bounds.Width,
		unit_bounds.Height
	);

	Rect render_rect = Intersect(abs_unit_bounds, clip_bounds);
	if (!render_rect.Is_Valid() || render_rect.Width <= 0 || render_rect.Height <= 0) {
		return;
	}

	/*
	 * GPU world view (dx12_gpu_plan.md section 12): the composite holds no world on these frames,
	 * so the same field is handed to the GPU scene list after every test above (Modern HD, an
	 * unrevealed enemy draws nothing, bounds), and the shader computes it per pixel from a copy
	 * of the world taken after the sprites. Drawing only; once per rect per rendered frame.
	 */
	if (GpuPost_Fx_Recording() && &surface == CompositeSurface) {
		if (GpuPost_Fx_Scene_Recording()) {
			/*
			 * Stealth shader (docs/gpu_water_stealth.md section 2): every test above has passed
			 * (an enemy the player may not see never gets here: it is not drawn at all), so the
			 * image just recorded for this object is tagged and its own silhouette refracts the
			 * world in the scene pass. The parameters are taken now, at record time. The phase
			 * runs on the game's frame (StealthEngineClass::AI), carried between ticks by the
			 * render interpolation, so a paused game holds still. Only if no image could be
			 * tagged does the old elliptical field below stand in.
			 */
			float values[4];
			Scene_Values(params, values);
			if (GpuSprite_Tag_Cloak(render_rect.X - TacticalRect.X, render_rect.Y - TacticalRect.Y,
				render_rect.X + render_rect.Width - TacticalRect.X, render_rect.Y + render_rect.Height - TacticalRect.Y,
				values[0], values[1], values[2], values[3])) {
				return;
			}
			static unsigned s_serial = 0;
			static std::vector<Rect> s_recorded;
			if (s_serial != GpuPost_Fx_Serial()) {
				s_serial = GpuPost_Fx_Serial();
				s_recorded.clear();
			}
			for (Rect const & r : s_recorded) {
				if (r.X == render_rect.X && r.Y == render_rect.Y && r.Width == render_rect.Width && r.Height == render_rect.Height) {
					return;
				}
			}
			s_recorded.push_back(render_rect);
			GpuPost_Fx_Scene_Camouflage(
				static_cast<float>(render_rect.X - TacticalRect.X), static_cast<float>(render_rect.Y - TacticalRect.Y),
				static_cast<float>(render_rect.Width), static_cast<float>(render_rect.Height),
				static_cast<float>(abs_unit_bounds.X), static_cast<float>(abs_unit_bounds.Y),
				static_cast<float>(abs_unit_bounds.Width), static_cast<float>(abs_unit_bounds.Height),
				params.ShimmerWavePhase, params.DistortionStrength, params.ChromaticAberration, params.EnergySweepProgress);
		}
		return;
	}

	void * buffer = NULL;
	{
		CompositeDirtyKnownLockScope known_lock;
		buffer = surface.Lock();
	}
	if (buffer == NULL) {
		return;
	}
	CompositeDirty_Mark_Surface(&surface, render_rect);

	int stride = surface.Stride();
	int bpp = surface.Bytes_Per_Pixel();

	if (bpp == 2 && stride > 0) { // 16-bit 565 HiColor surface
		int const max_disp = static_cast<int>(std::ceil(params.DistortionStrength * 14.0f)) +
			static_cast<int>(std::ceil(params.ChromaticAberration * 20.0f)) + 2;

		int const copy_x0 = std::max(clip_bounds.X, render_rect.X - max_disp);
		int const copy_y0 = std::max(clip_bounds.Y, render_rect.Y - max_disp);
		int const copy_x1 = std::min(clip_bounds.X + clip_bounds.Width, render_rect.X + render_rect.Width + max_disp);
		int const copy_y1 = std::min(clip_bounds.Y + clip_bounds.Height, render_rect.Y + render_rect.Height + max_disp);
		int const copy_w = copy_x1 - copy_x0;
		int const copy_h = copy_y1 - copy_y0;

		if (copy_w > 0 && copy_h > 0) {
			// Snapshot clean neighborhood so refractive sampling never reads in-place modified pixels
			static std::vector<uint16_t> s_source_patch;
			size_t const patch_pixels = static_cast<size_t>(copy_w) * static_cast<size_t>(copy_h);
			if (s_source_patch.size() < patch_pixels) {
				s_source_patch.resize(patch_pixels);
			}

			for (int sy = 0; sy < copy_h; ++sy) {
				uint16_t const * src_row = reinterpret_cast<uint16_t const *>(
					static_cast<char const *>(buffer) + static_cast<size_t>(copy_y0 + sy) * static_cast<size_t>(stride)
				) + copy_x0;
				std::copy(src_row, src_row + copy_w, s_source_patch.data() + static_cast<size_t>(sy) * static_cast<size_t>(copy_w));
			}

			float const phase = params.ShimmerWavePhase;
			float const sweep_y = static_cast<float>(abs_unit_bounds.Y) +
				params.EnergySweepProgress * static_cast<float>(abs_unit_bounds.Height);
			float const sweep_band = std::max(4.0f, params.EnergySweepBandWidth);
			bool const has_sweep = (params.EnergySweepProgress > 0.005f && params.EnergySweepProgress < 0.995f);

			float const half_w = std::max(1.0f, static_cast<float>(abs_unit_bounds.Width) * 0.5f);
			float const half_h = std::max(1.0f, static_cast<float>(abs_unit_bounds.Height) * 0.5f);
			float const center_x = static_cast<float>(abs_unit_bounds.X) + half_w;
			float const center_y = static_cast<float>(abs_unit_bounds.Y) + half_h;

			int const chroma = std::clamp(static_cast<int>(std::round(params.ChromaticAberration * 18.0f)), 0, 4);

			for (int y = render_rect.Y; y < render_rect.Y + render_rect.Height; y++) {
				uint16_t * dst_row = reinterpret_cast<uint16_t *>(
					static_cast<char *>(buffer) + static_cast<size_t>(y) * static_cast<size_t>(stride)
				);

				float const ny = (static_cast<float>(y) + 0.5f - center_y) / half_h;
				float const wave_x = std::sin((static_cast<float>(y) * 0.16f) + phase) *
					std::cos((static_cast<float>(y) * 0.06f) - phase * 0.5f);

				float const signed_sweep = has_sweep ? ((static_cast<float>(y) - sweep_y) / sweep_band) : 99.0f;
				float const abs_sweep = std::abs(signed_sweep);
				float sweep_energy = (abs_sweep < 1.0f) ? (1.0f - abs_sweep) : 0.0f;
				sweep_energy = sweep_energy * sweep_energy * (3.0f - 2.0f * sweep_energy);

				for (int x = render_rect.X; x < render_rect.X + render_rect.Width; x++) {
					// Smooth elliptical silhouette mask eliminates hard rectangular bounding-box edges
					float const nx = (static_cast<float>(x) + 0.5f - center_x) / half_w;
					float const rad_sq = nx * nx + ny * ny;
					if (rad_sq >= 1.0f) {
						continue;
					}
					float const edge_t = std::clamp((1.0f - std::sqrt(rad_sq)) / 0.35f, 0.0f, 1.0f);
					float const mask = edge_t * edge_t * (3.0f - 2.0f * edge_t);

					float const wave_y = std::cos((static_cast<float>(x) * 0.16f) + phase) *
						std::sin((static_cast<float>(x) * 0.06f) + phase * 0.5f);

					int const dx = static_cast<int>(std::round(wave_x * params.DistortionStrength * 12.0f * mask));
					int const dy = static_cast<int>(std::round(wave_y * params.DistortionStrength * 9.0f * mask));

					int const sample_x = std::clamp(x + dx, copy_x0, copy_x1 - 1) - copy_x0;
					int const sample_y = std::clamp(y + dy, copy_y0, copy_y1 - 1) - copy_y0;
					int const base_sx = x - copy_x0;
					int const base_sy = y - copy_y0;

					uint16_t const base_px = s_source_patch[static_cast<size_t>(base_sy) * static_cast<size_t>(copy_w) + static_cast<size_t>(base_sx)];
					uint16_t const center_px = s_source_patch[static_cast<size_t>(sample_y) * static_cast<size_t>(copy_w) + static_cast<size_t>(sample_x)];

					uint8_t cr, cg, cb;
					Unpack_565_Pixel(center_px, cr, cg, cb);

					// Subtle RGB chromatic dispersion across refractive wavefront
					if (chroma > 0) {
						int const eff_chroma = std::max(1, static_cast<int>(std::round(static_cast<float>(chroma) * mask)));
						int const red_sx = std::clamp(sample_x + eff_chroma, 0, copy_w - 1);
						int const blue_sx = std::clamp(sample_x - eff_chroma, 0, copy_w - 1);

						uint16_t const red_px = s_source_patch[static_cast<size_t>(sample_y) * static_cast<size_t>(copy_w) + static_cast<size_t>(red_sx)];
						uint16_t const blue_px = s_source_patch[static_cast<size_t>(sample_y) * static_cast<size_t>(copy_w) + static_cast<size_t>(blue_sx)];

						uint8_t rr, rg, rb;
						uint8_t br_ch, bg_ch, bb_ch;
						Unpack_565_Pixel(red_px, rr, rg, rb);
						Unpack_565_Pixel(blue_px, br_ch, bg_ch, bb_ch);

						cr = rr;
						cb = bb_ch;
					}

					// Cyan / violet phase-cloak energy sweep wavefront
					float const local_sweep = sweep_energy * mask;
					if (local_sweep > 0.001f) {
						// Core shifts smoothly between electric cyan and phase-violet across the wavefront band
						float const violet_mix = std::clamp(0.5f + signed_sweep * 0.5f, 0.0f, 1.0f);
						float const glow_r = (55.0f * (1.0f - violet_mix) + 155.0f * violet_mix) * local_sweep;
						float const glow_g = (225.0f * (1.0f - violet_mix) + 75.0f * violet_mix) * local_sweep;
						float const glow_b = (255.0f * (1.0f - violet_mix) + 245.0f * violet_mix) * local_sweep;

						cr = static_cast<uint8_t>(std::min(255.0f, static_cast<float>(cr) + glow_r));
						cg = static_cast<uint8_t>(std::min(255.0f, static_cast<float>(cg) + glow_g));
						cb = static_cast<uint8_t>(std::min(255.0f, static_cast<float>(cb) + glow_b));
					}

					// Subtle cool phase-shimmer rim tint on steady optical field
					float const shimmer_pulse = 0.5f + 0.5f * std::sin(phase * 1.5f + nx * 3.0f + ny * 3.0f);
					float const rim = std::clamp(rad_sq * 1.15f, 0.0f, 1.0f) * mask * shimmer_pulse * params.DistortionStrength * 3.0f;
					if (rim > 0.002f) {
						cr = static_cast<uint8_t>(std::min(255.0f, static_cast<float>(cr) + 45.0f * rim));
						cg = static_cast<uint8_t>(std::min(255.0f, static_cast<float>(cg) + 135.0f * rim));
						cb = static_cast<uint8_t>(std::min(255.0f, static_cast<float>(cb) + 190.0f * rim));
					}

					uint8_t br, bg, bb;
					Unpack_565_Pixel(base_px, br, bg, bb);

					float const blend = std::clamp((params.DistortionStrength * 9.5f + local_sweep * 0.75f) * mask, 0.0f, 0.88f);
					uint8_t const out_r = static_cast<uint8_t>(static_cast<float>(br) * (1.0f - blend) + static_cast<float>(cr) * blend + 0.5f);
					uint8_t const out_g = static_cast<uint8_t>(static_cast<float>(bg) * (1.0f - blend) + static_cast<float>(cg) * blend + 0.5f);
					uint8_t const out_b = static_cast<uint8_t>(static_cast<float>(bb) * (1.0f - blend) + static_cast<float>(cb) * blend + 0.5f);

					dst_row[x] = Pack_565_Pixel(out_r, out_g, out_b);
				}
			}
		}
	}

	surface.Unlock();
}
