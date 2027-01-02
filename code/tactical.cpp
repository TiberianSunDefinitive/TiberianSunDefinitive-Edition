/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#define INCLUDE_COM
#include "always.h"

#include "frameprof.h"
#include "shroudsync.h"

#include "tactical.h"
#include "viewdiag.h"

#include "accessoptions.h"
#include "_alpha.h"
#include "_bench.h"
#include "_convert.h"
#include "_font.h"
#include "_map.h"
#include "_rect.h"
#include "_rtti.h"
#include "_rules.h"
#include "_surface.h"
#include "_tactica.h"
#include "_theater.h"
#include "_uicontrol.h"
#include "_zbuffer.h"
#include "alphashp.h"
#include "alphalight.h"
#include "anim.h"
#include "animstyle.h"
#include "animtype.h"
#include "sign3d.h"
#include "signinterference.h"
#include "signpicture.h"
#include "bandboxstyle.h"
#include "beacon.h"
#include "flare.h"
#include "uicontrol.h"
#include "bench.h"
#include "building.h"
#include "foundryart.h"
#include "foundrylogic.h"
#include "buildgrid.h"
#include "buildlevelplan.h"
#include "buildplan.h"
#include "paveplan.h"
#include "quarantine.h"
#include "rangering.h"
#include "rockrise.h"
#include "theatertraits.h"
#include "zonedraw.h"
#include "rulegate.h"
#include "gamemode.h"
#include "observerview.h"
#include "builtype.h"
#include "bsurface.h"
#include "shpmeta.h"
#include "cell.h"
#include "gpucrowds.h"
#include "suspension.h"
#include "lowbridge.h"
#include "combatfx.h"
#include "compositedirty.h"
#include "convert.h"
#include "coord.h"
#include "data.h"
#include "devoptions.h"
#include "dialog.h"
#include "display.h"
#include "draw.h"
#include "dsurface.h"
#include "edgescenery.h"
#include "fog.h"
#include "font.h"
#include "globals.h"
#include "_keyboar.h"
#include "keyboard.h"
#include "goptions.h"
#include "groupselect.h"
#include "house.h"
#include "houstype.h"
#include "incdec.h"
#include "inline.h"
#include "ion.h"
#include "ioncharge.h"
#include "fpscamera.h"
#include "gpufps.h"
#include "unit.h"
#include "unittype.h"
#include "unitactivity.h"
#include "unitind.h"
#include "unitlamps.h"
#include "aircraft.h"
#include "airctype.h"
#include "infantry.h"
#include "infantry3d.h"
#include "infantryphysicsfx.h"
#include "infatype.h"
#include "vehiclelights_data.h"
#include "vehiclelamps_data.h"
#include "hdpictures.h"
#include "headlightlook.h"
#include "tokyovehlight.h"
#include "side.h"
#include "voxlib.h"
#include "structlights.h"
#include "structlamps_data.h"
#include "blight.h"
#include "shapeset.h"
#include "shroudart.h"
#include "rules.h"
#include "gameclock.h"
#include <unordered_map>
#include <cstdio>
#include "ionblast.h"
#include "isotype.h"
#include "_keyboar.h"
#include "ebolt.h"
#include "keyboard.h"
#include "laser.h"
#include "layer.h"
#include "light.h"
#include "mixfile.h"
#include "mouse.h"
#include "mapbounds.h"
#include "observerzoom.h"
#include "overtype.h"
#include "ovrlight.h"
#include "particle.h"
#include "partsys.h"
#include "plantfall.h"
#include "psystype.h"
#include "rules.h"
#include "savestream.h"
#include "scheme.h"
#include "session.h"
#include "cliffcollapse.h"
#include "damagefx.h"
#include "icefx.h"
#include "railtraffic.h"
#include "roadtraffic.h"
#include "shaderfx.h"
#include "simcrowd.h"
#include "shapeset.h"
#include "spawner.h"
#include "spritefx.h"
#include "waypointline.h"
#include "stimer.h"
#include "stormlight.h"
#include "sun.h"
#include "target.h"
#include "tc_engine_glue.h"
#include "terrain.h"
#include "terrainlight.h"
#include "trafficsignal.h"
#include "theatertraits.h"
#include "threatsensor.h"
#include "plantglow.h"
#include "tibflora.h"
#include "tiberium.h"
#include "terrtype.h"
#include "vector.h"
#include "bridge3d.h"
#include "lowbridge3d.h"
#include "narrowbridge3d.h"
#include "suspension3d.h"
#include "building3d.h"
#include "vehicle3d.h"
#include "vehicleattitude.h"
#include "vein.h"
#include "warhead.h"
#include "wave.h"
#include "waypoint.h"
#include "zbuffer.h"

#include "ramp.hh"
#include "scrspeed.hh"
#include "bench.hh"

#include "opents/subsystems/clustered_lighting_bridge.hpp"
#include "bgfxbackend.h"
#include "gpucompare.h"
#include "gpucfx.h"
#include "gpulight.h"
#include "ownbodylight.h"
#include "gpumaterial.h"
#include "gpumesh.h"
#include "isoviewup.h"
#include "_voxel.h"
#include "voxel.h"
#include "gpupost.h"
#include "vfxdemo.h"
#include "tibglow.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "amphibfx.h"
#include "waterline.h"
#include "renderinterp.h"
#include "renderjobs.h"
#include "renderprep.h"
#include "shroudfx.h"
#include "skyclouds.h"
#include "stealthfx.h"
#include "video.h"
#include "wallrise.h"
#include "overlay.h"
#include "lightgrow.h"
#include "collapsefx.h"
#include "collapsesurf.h"
#include "moveprev.h"

#include "turretsink.h"
#include "drawcull.h"
#include "stance.h"
#include "streamsched.h"
#include "zonemode.h"
#include "treelift.h"
#include "tunnel.h"
#include "tunnel3d.h"
#include "cliff3d.h"
#include "tunnelroof.h"
#include "tunnelroofgpu.h"
#include "wildlife.h"

#include <cmath>
#include <algorithm>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>


// Benchmark-only: cleared by SPAWN.INI [Benchmark] Phase1Opt=no so the Phase 1 render
// optimisations can be checksummed against the original code paths. Never read from SUN.INI.
bool Phase1_Optimisations = true;

// Perf counters for the BENCH line (gscreen.cpp prints and clears them every 128 frames):
// background passes that rebuilt the whole tile cache, and ones that rebuilt only dirty areas.
int Tactical_Perf_FullRedraws = 0;
int Tactical_Perf_DirtyRebuilds = 0;

extern Point2D Lerp(Point2D const & a, Point2D const & b, float t);

static opents::subsystems::ClusteredLightingBridge _LightingBridge;

// Always null; RenderInterp::DrawOffset replaced it. Kept only until Draw_Shroud stops testing it.
static ObjectClass const * _ActiveRenderingObject = nullptr;

static int _LightingBridgeW = 0;
static int _LightingBridgeH = 0;

#if OPENTS_GPU_TERRAIN
extern void GpuTerrain_Note_Shroud(ShroudSync::Tracker const & tracker, Rect const & view_rect, bool legacy_walk);
static int _LastTerrainCompareFrame = -1;
static std::unique_ptr<BSurface> _CmpSurface;
static std::unique_ptr<ZBuffer> _CmpDepth;
#endif


/*
 * GPU world view (dx12_gpu_plan.md section 12, "closing the speed gap"): on the frames where the
 * GPU draws the world (GpuSprite_Skip_Cpu) every pass is a full redraw, and nothing but the
 * overlay writers touches the depth buffer and nothing but the alpha shapes the alpha buffer
 * (tile and sprite draws record and return; with ShroudFX replacing the edges no shroud or fog
 * shape is stamped). So after such a frame the depth buffer is 0xFFFF except under the
 * composite's dirty tiles, and the alpha buffer 127 except under that frame's alpha shapes, and
 * the next such frame resets only those pixels instead of filling 2 x 16 MB. The result is
 * the same buffer content, pan origin and scroll as the full fill. A buffer pointer here is
 * the buffer that holds that state; any other frame (view off, compare frame, a pan without a
 * full redraw, a first render) clears it, so the next frame fills in full again.
 */
static bool _CpuBuffersSkipped = false;
static ZBuffer * _SkipDepthClean = NULL;
static ABuffer * _SkipAlphaClean = NULL;
static std::vector<Rect> _SkipAlphaRects;		// Alpha buffer pixels the last skip frame's shapes may have changed.

// [Debug] ShroudWalkLegacy=yes keeps the full per-cell shroud walk on every frame, for comparison.
static bool Shroud_Walk_Legacy(void)
{
	static int setting = -1;
	if (setting < 0) {
		setting = ConfigINI.Get_Bool("Debug", "ShroudWalkLegacy", false) ? 1 : 0;
	}
	return(setting == 1);
}

static void Skip_Buffers_Forget(void)
{
	_SkipDepthClean = NULL;
	_SkipAlphaClean = NULL;
}

// Both buffers were just made or resized, and filled in full by that.
void Tactical_Buffers_Are_New(void)
{
	_SkipDepthClean = DepthBuffer;
	_SkipAlphaClean = AlphaBuffer;
	_SkipAlphaRects.clear();
}

/*
 * Resets what the previous skip frame left in the depth buffer. False: fill it in full.
 */
static bool Skip_Depth_Reset(void)
{
	if (DepthBuffer == NULL || _SkipDepthClean != DepthBuffer) {
		return(false);
	}
	Rect rects[CompositeDirtyGrid::MAX_OUT_RECTS];
	int const count = CompositeDirty_Pending_Restore_Rects(TacticalRect, rects, CompositeDirtyGrid::MAX_OUT_RECTS);
	if (count < 0) {
		return(false);
	}
	Rect const whole(0, 0, TacticalRect.Width, TacticalRect.Height);
	for (int i = 0; i < count; i++) {
		Rect const r = Intersect(Rect(rects[i].X - TacticalRect.X, rects[i].Y - TacticalRect.Y, rects[i].Width, rects[i].Height), whole);
		if (r.Is_Valid()) {
			DepthBuffer->Fill(0xFFFFu, r);
		}
	}
	return(true);
}

/*
 * Resets what the previous skip frame's alpha shapes left in the alpha buffer. False: fill it
 * in full.
 */
static bool Skip_Alpha_Reset(void)
{
	if (AlphaBuffer == NULL || _SkipAlphaClean != AlphaBuffer) {
		return(false);
	}
	for (int i = 0; i < (int)_SkipAlphaRects.size(); i++) {
		AlphaBuffer->Fill(127u, _SkipAlphaRects[i]);
	}
	return(true);
}

/*
 * After a skip frame's full shroud pass: where AlphaShapeClass::Draw_All (and the dirty-area
 * Draw_All calls after it) can have written, in buffer pixels. Draw_All writes inside the
 * shape's frame 0 rectangle at DrawRect, clipped to the view; the union with DrawRect is kept
 * as a margin. A shape it never reached still has no image and wrote nothing.
 */
static void Skip_Alpha_Note(int tacpixelx, int tacpixely)
{
	_SkipAlphaRects.clear();
	Rect const whole(0, 0, TacticalRect.Width, TacticalRect.Height);
	for (int i = 0; i < AlphaShapes.Count(); i++) {
		AlphaShapeClass const * ashp = AlphaShapes[i];
		if (ashp == NULL || ashp->IsToDelete || ashp->ImageData == NULL) {
			continue;
		}
		Rect r1 = ashp->DrawRect;
		r1 -= Point2D(tacpixelx, tacpixely);
		r1 += TacticalRect.Top_Left();
		Rect const sr = ashp->ImageData->Get_Rect(0);
		Rect const shape(r1.X + sr.X, r1.Y + sr.Y, sr.Width, sr.Height);
		Rect hit = Intersect(Union(r1, shape), TacticalRect);
		if (hit.Is_Valid()) {
			hit = Intersect(Rect(hit.X - TacticalRect.X, hit.Y - TacticalRect.Y, hit.Width, hit.Height), whole);
			if (hit.Is_Valid()) {
				_SkipAlphaRects.push_back(hit);
			}
		}
	}
}


/*
 * Soft light glows for the modern lighting pass, blended straight into the composite. The
 * surfaces are always 565 (DSurface::PrimaryColorMode never changes). Each glow is an
 * isometric ellipse half as tall as it is wide, weighted (1 - d^2)^2 and screen blended
 * (dst + src * (255 - dst) / 256), so channels saturate smoothly instead of clipping.
 */
struct TacticalGlow {
	int X;
	int Y;
	int Radius;
	int Red;
	int Green;
	int Blue;
};

// Every active Firestorm wall section and laser fence section takes one, before the weapon flashes. The list grows
// with what a frame holds; this only bounds a runaway frame.
static const int MAX_TRANSIENT_GLOWS = 65536;
static const int MAX_GLOW_RADIUS = 96;
static const int MAX_SPORE_SOURCES = 1024;

static std::vector<TacticalGlow> _Glows;
static int _GlowCount = 0;


// The frame's next free glow, _Glows[_GlowCount].
static TacticalGlow & Glow_Next(void)
{
	if (static_cast<size_t>(_GlowCount) >= _Glows.size()) {
		_Glows.resize(std::max<size_t>(256, _Glows.size() * 2));
	}
	return _Glows[static_cast<size_t>(_GlowCount)];
}

static Coord _SporeSources[MAX_SPORE_SOURCES];
static uint8_t _SporeSpecies[MAX_SPORE_SOURCES];


/// <summary>
/// Non-negative modulo, so patch anchors stay stable for cells left of or above the map origin.
/// </summary>
static inline int Cell_Mod(int value, int divisor)
{
	int const m = value % divisor;
	return(m < 0 ? m + divisor : m);
}

/// <summary>
/// Hash of absolute cell coordinates only, used to pick glows and spore emitters independently of the view.
/// </summary>
static inline unsigned int Cell_Hash(int x, int y)
{
	unsigned int h = static_cast<unsigned int>(x) * 73856093u ^ static_cast<unsigned int>(y) * 19349663u;
	h ^= h >> 13;
	h *= 0x85ebca6bu;
	h ^= h >> 16;
	h *= 0xc2b2ae35u;
	h ^= h >> 15;
	return(h);
}

/*
 * Falloff indexed by normalised squared distance (0..256), so one table serves every radius.
 * Precomputed ellipse spans remove per-scanline std::sqrt for smooth 60+ FPS rendering.
 */
static unsigned short _GlowFalloff[257];
static short _EllipseSpan[MAX_GLOW_RADIUS + 1][MAX_GLOW_RADIUS / 2 + 1];
static bool _GlowFalloffReady = false;


static void Glow_Build_Falloff(void)
{
	for (int i = 0; i <= 256; i++) {
		int const t = 256 - i;
		_GlowFalloff[i] = static_cast<unsigned short>((t * t) >> 8);
	}
	for (int rx = 0; rx <= MAX_GLOW_RADIUS; rx++) {
		int const ry = std::max(1, rx / 2);
		for (int dy = 0; dy <= ry; dy++) {
			float const row = static_cast<float>(dy * dy) / static_cast<float>(ry * ry);
			if (row >= 1.0f) {
				_EllipseSpan[rx][dy] = 0;
			} else {
				_EllipseSpan[rx][dy] = static_cast<short>(static_cast<float>(rx) * std::sqrt(1.0f - row));
			}
		}
	}
	_GlowFalloffReady = true;
}


/// <summary>
/// Builds a glow record from a composite pixel position, a radius and a colour. Returns false
/// if the glow would be too faint or lies entirely outside the clip rectangle.
/// </summary>
static bool Glow_Make(TacticalGlow & glow, Point2D const & center, int radius, float red, float green, float blue, float strength, Rect const & clip)
{
	radius = std::clamp(radius, 0, MAX_GLOW_RADIUS);
	if (radius < 3) {
		return(false);
	}

	int const half_h = radius / 2;
	if (center.X + radius < clip.X || center.X - radius >= clip.X + clip.Width ||
		center.Y + half_h < clip.Y || center.Y - half_h >= clip.Y + clip.Height) {
		return(false);
	}

	float const peak = std::clamp(strength, 0.0f, 1.0f) * 255.0f;
	glow.X = center.X;
	glow.Y = center.Y;
	glow.Radius = radius;
	glow.Red = static_cast<int>(std::clamp(red, 0.0f, 1.0f) * peak);
	glow.Green = static_cast<int>(std::clamp(green, 0.0f, 1.0f) * peak);
	glow.Blue = static_cast<int>(std::clamp(blue, 0.0f, 1.0f) * peak);
	return((glow.Red | glow.Green | glow.Blue) >= 4);
}


/// <summary>
/// Blends one glow into a locked 565 buffer, clipped to the rectangle given.
/// </summary>
static void Glow_Draw(unsigned short * buffer, int pitch, Rect const & clip, TacticalGlow const & glow)
{
	/*
	 * The glow is an ellipse rx by rx/2 and touches only pixels strictly inside it; rows and
	 * spans are clipped to the ellipse first and to 'clip' second, so no input can widen the
	 * write into a box. 64-bit intermediates keep the fixed point terms exact for any radius.
	 */
	int const rx = std::clamp(glow.Radius, 0, MAX_GLOW_RADIUS);
	if (rx < 2 || !clip.Is_Valid()) {
		return;
	}
	int const ry = std::max(1, rx / 2);
	int const top = std::max(glow.Y - ry, clip.Y);
	int const bottom = std::min(glow.Y + ry, clip.Y + clip.Height - 1);
	if (top > bottom) {
		return;
	}

	long long const one = 256LL << 16;
	long long const kx = one / (static_cast<long long>(rx) * rx);
	long long const ky = one / (static_cast<long long>(ry) * ry);

	for (int y = top; y <= bottom; y++) {
		int const abs_dy = std::abs(y - glow.Y);
		if (abs_dy > ry) {
			continue;
		}
		int const half = _EllipseSpan[rx][abs_dy];
		if (half <= 0) {
			continue;
		}

		long long const dy = abs_dy;
		long long const row = dy * dy * ky;
		int const left = std::max(glow.X - half, clip.X);
		int const right = std::min(glow.X + half, clip.X + clip.Width - 1);
		if (left > right) {
			continue;
		}

		unsigned short * line = reinterpret_cast<unsigned short *>(reinterpret_cast<char *>(buffer) + static_cast<ptrdiff_t>(y) * pitch);
		for (int x = left; x <= right; x++) {
			long long const dx = x - glow.X;
			long long const d2 = (row + dx * dx * kx) >> 16;
			if (d2 >= 256) {
				continue;
			}
			int const w = _GlowFalloff[d2];
			int const ar = (glow.Red * w) >> 8;
			int const ag = (glow.Green * w) >> 8;
			int const ab = (glow.Blue * w) >> 8;
			if ((ar | ag | ab) == 0) {
				continue;
			}

			unsigned int const p = line[x];
			int const r8 = (p >> 8) & 0xF8;
			int const g8 = (p >> 3) & 0xFC;
			int const b8 = (p << 3) & 0xF8;
			int const nr = r8 + ((ar * (255 - r8)) >> 8);
			int const ng = g8 + ((ag * (255 - g8)) >> 8);
			int const nb = b8 + ((ab * (255 - b8)) >> 8);
			line[x] = static_cast<unsigned short>(((nr & 0xF8) << 8) | ((ng & 0xFC) << 3) | (nb >> 3));
		}
	}
}



/*
 * Ground light occlusion (render only). Structures are part of the cached ground picture the
 * ground lights are blended into, so without this a light behind a building would shine through
 * it. Each frame a quarter resolution mask records, per 4x4 pixels, which structure's art covers
 * that spot (the frontmost one); a light whose ground point lies behind that structure (inside
 * the quarter-plane behind its foundation's front corner) leaves those pixels alone, while a light
 * in front of it falls on the structure's face, a little dimmer, as light bouncing off the wall.
 */
struct GroundOccluder { int X1; int Y1; int X0; int Y0; };		// Foundation front corner, and back (top left) corner, in leptons.

/// <summary>
/// How much of a light at (light_x, light_y) reaches a structure's face: 0..256.
/// In front of the structure: its face is lit (a little less than open ground unless full_on_face).
/// Over its footprint (a unit crossing it, a pool landing on it): lit in full.
/// Just behind it: only a faint bounce on the structure; further behind: hidden.
/// </summary>
static inline int Occluder_Weight(GroundOccluder const & o, int light_x, int light_y, bool full_on_face)
{
	if (light_x >= o.X1 || light_y >= o.Y1) return(full_on_face ? 256 : 230);
	if (light_x >= o.X0 && light_y >= o.Y0) return(256);
	int const margin = 384;
	if (light_x >= o.X0 - margin && light_y >= o.Y0 - margin) return(60);
	return(0);
}
static std::vector<unsigned short> _GroundOcc;
static std::vector<GroundOccluder> _GroundOccluders;
static Rect _GroundOccRect;
static int _GroundOccW = 0;
static int _GroundOccH = 0;


static void Glow_Draw_Occluded(unsigned short * buffer, int pitch, Rect const & clip, TacticalGlow const & glow, int light_x, int light_y)
{
	int const rx = std::clamp(glow.Radius, 0, MAX_GLOW_RADIUS);
	if (rx < 2 || !clip.Is_Valid()) {
		return;
	}
	int const ry = std::max(1, rx / 2);
	int const top = std::max(glow.Y - ry, clip.Y);
	int const bottom = std::min(glow.Y + ry, clip.Y + clip.Height - 1);
	if (top > bottom) {
		return;
	}
	bool const masked = !_GroundOcc.empty();

	long long const one = 256LL << 16;
	long long const kx = one / (static_cast<long long>(rx) * rx);
	long long const ky = one / (static_cast<long long>(ry) * ry);

	for (int y = top; y <= bottom; y++) {
		int const abs_dy = std::abs(y - glow.Y);
		if (abs_dy > ry) continue;
		int const half = _EllipseSpan[rx][abs_dy];
		if (half <= 0) continue;
		long long const row = static_cast<long long>(abs_dy) * abs_dy * ky;
		int const left = std::max(glow.X - half, clip.X);
		int const right = std::min(glow.X + half, clip.X + clip.Width - 1);
		if (left > right) continue;

		int const qy = (y - _GroundOccRect.Y) >> 2;
		unsigned short const * occ_row = (masked && qy >= 0 && qy < _GroundOccH) ? &_GroundOcc[size_t(qy) * size_t(_GroundOccW)] : NULL;

		unsigned short * line = reinterpret_cast<unsigned short *>(reinterpret_cast<char *>(buffer) + static_cast<ptrdiff_t>(y) * pitch);
		for (int x = left; x <= right; x++) {
			long long const dx = x - glow.X;
			long long const d2 = (row + dx * dx * kx) >> 16;
			if (d2 >= 256) continue;
			int w = _GlowFalloff[d2];

			if (occ_row != NULL) {
				int const qx = (x - _GroundOccRect.X) >> 2;
				if (qx >= 0 && qx < _GroundOccW && occ_row[qx] != 0) {
					GroundOccluder const & o = _GroundOccluders[occ_row[qx] - 1];
					w = (w * Occluder_Weight(o, light_x, light_y, false)) >> 8;
					if (w <= 0) continue;	// Behind this structure: hidden by it.
				}
			}

			int const ar = (glow.Red * w) >> 8;
			int const ag = (glow.Green * w) >> 8;
			int const ab = (glow.Blue * w) >> 8;
			if ((ar | ag | ab) == 0) continue;
			unsigned int const p = line[x];
			int const r8 = (p >> 8) & 0xF8;
			int const g8 = (p >> 3) & 0xFC;
			int const b8 = (p << 3) & 0xF8;
			int const nr = r8 + ((ar * (255 - r8)) >> 8);
			int const ng = g8 + ((ag * (255 - g8)) >> 8);
			int const nb = b8 + ((ab * (255 - b8)) >> 8);
			line[x] = static_cast<unsigned short>(((nr & 0xF8) << 8) | ((ng & 0xFC) << 3) | (nb >> 3));
		}
	}
}


/*
 * Shaped lights (render only), drawn after the ground glows through the same occlusion mask:
 *  - a flare: a small round light where a lamp physically is on a structure, a tight core and
 *    a faint halo (two records), optionally with a short horizontal lens streak. It is never
 *    hidden by its own structure (its light point sits on that structure's front corner) and
 *    keeps full strength on it; a structure standing in front of it does hide it.
 *  - a spot: an iso ellipse lit evenly to a short soft rim, for the light tower's pool.
 */
struct ShapedLight
{
	int X, Y, RX, RY;		// Composite pixels.
	int Red, Green, Blue;	// Peak 0..255.
	int LightX, LightY;		// World point the light stands for (occlusion).
	bool Flare;				// Flare falloff and full strength on its own structure; else spot.
	bool Streak;			// Add a horizontal lens streak (flares only).
};
static std::vector<ShapedLight> _ShapedLights;


static inline void Screen_Blend(unsigned short & pixel, int ar, int ag, int ab)
{
	unsigned int const p = pixel;
	int const r8 = (p >> 8) & 0xF8;
	int const g8 = (p >> 3) & 0xFC;
	int const b8 = (p << 3) & 0xF8;
	int const nr = r8 + ((ar * (255 - r8)) >> 8);
	int const ng = g8 + ((ag * (255 - g8)) >> 8);
	int const nb = b8 + ((ab * (255 - b8)) >> 8);
	pixel = static_cast<unsigned short>(((nr & 0xF8) << 8) | ((ng & 0xFC) << 3) | (nb >> 3));
}


/// <summary>
/// Is a light standing at (light_x, light_y) hidden at composite pixel (x, y) by a structure?
/// Returns 0 hidden, 256 open ground, or a lower weight on a structure's face it lights.
/// </summary>
static inline int Occlusion_Weight(int x, int y, int light_x, int light_y, bool full_on_face)
{
	if (_GroundOcc.empty()) return(256);
	int const qx = (x - _GroundOccRect.X) >> 2;
	int const qy = (y - _GroundOccRect.Y) >> 2;
	if (qx < 0 || qy < 0 || qx >= _GroundOccW || qy >= _GroundOccH) return(256);
	unsigned short const id = _GroundOcc[size_t(qy) * size_t(_GroundOccW) + size_t(qx)];
	if (id == 0) return(256);
	GroundOccluder const & o = _GroundOccluders[id - 1];
	return(Occluder_Weight(o, light_x, light_y, full_on_face));
}


static void Shaped_Draw(unsigned short * buffer, int pitch, Rect const & clip, ShapedLight const & s)
{
	int const rx = std::max(1, s.RX);
	int const ry = std::max(1, s.RY);
	int const top = std::max(s.Y - ry, clip.Y);
	int const bottom = std::min(s.Y + ry, clip.Y + clip.Height - 1);
	int const left = std::max(s.X - rx, clip.X);
	int const right = std::min(s.X + rx, clip.X + clip.Width - 1);
	float const irx2 = 1.0f / float(rx * rx);
	float const iry2 = 1.0f / float(ry * ry);

	for (int y = top; y <= bottom; y++) {
		unsigned short * line = reinterpret_cast<unsigned short *>(reinterpret_cast<char *>(buffer) + static_cast<ptrdiff_t>(y) * pitch);
		float const dy2 = float((y - s.Y) * (y - s.Y)) * iry2;
		for (int x = left; x <= right; x++) {
			float const d2 = float((x - s.X) * (x - s.X)) * irx2 + dy2;
			if (d2 >= 1.0f) continue;
			float w;
			if (s.Flare) {
				float const t = 1.0f - std::sqrt(d2);
				w = t * t * t;
			} else {
				float const d = std::sqrt(d2);
				w = d <= 0.82f ? 1.0f : 1.0f - (d - 0.82f) / 0.18f;
				w = w * w * (3.0f - 2.0f * w);
			}
			int wi = int(w * 256.0f);
			if (wi <= 0) continue;
			wi = (wi * Occlusion_Weight(x, y, s.LightX, s.LightY, s.Flare)) >> 8;
			if (wi <= 0) continue;
			Screen_Blend(line[x], (s.Red * wi) >> 8, (s.Green * wi) >> 8, (s.Blue * wi) >> 8);
		}
	}

	if (s.Flare && s.Streak && s.Y >= clip.Y && s.Y < clip.Y + clip.Height) {
		int const len = rx * 3;
		unsigned short * line = reinterpret_cast<unsigned short *>(reinterpret_cast<char *>(buffer) + static_cast<ptrdiff_t>(s.Y) * pitch);
		for (int x = std::max(s.X - len, clip.X); x <= std::min(s.X + len, clip.X + clip.Width - 1); x++) {
			float const t = 1.0f - float(std::abs(x - s.X)) / float(len);
			int wi = int(t * t * 110.0f);
			wi = (wi * Occlusion_Weight(x, s.Y, s.LightX, s.LightY, true)) >> 8;
			if (wi <= 0) continue;
			Screen_Blend(line[x], (s.Red * wi) >> 8, (s.Green * wi) >> 8, (s.Blue * wi) >> 8);
		}
	}
}

/*
 * GPU world view light pass (gpulight.h, modernization/docs/gpu_lighting.md). Render-only. On
 * frames the GPU draws the world (GpuSprite_Skip_Cpu) in Modern HD, the ground lights and the
 * transient glows gathered below go to the light pass as world lights instead of glows: the
 * same sources, positions, colours and strengths, now applied per pixel at each pixel's world
 * position. Units, infantry and aircraft are lit per object from the same lights (they write no
 * depth of their own). Off (view off, compare frames, Classic): nothing here runs.
 */
struct GpuGroundLightCtx {
	void const * Owner = NULL;		// The structure the light stands for (per-object occlusion), or NULL.
	bool OnGround = false;			// Put the light on the ground under its point.
	bool Pool = false;				// A headlight pool: the beam fields below apply.
	bool Wash = false;				// A soft headlight wash (HEADWASH_*): a smooth bell, never the spotlight disc.
	float LampX = 0.0f, LampY = 0.0f, LampZ = 0.0f, Cut = 1.0e9f, DirX = 0.0f, DirY = 0.0f, Slope = 0.0f, Start = 0.0f;
	float BeamW0 = 0.0f, BeamSpread = 0.0f;		// Unified projected tapered ground beam (GPU_LIGHT_POOL).
	float BeamHalf = 0.0f;						// Pair half-spacing between left and right headlamps (leptons).
	bool BeamTight = false;						// Tight armored/tactical core+spill profile (GPU_LIGHT_POOL_TIGHT).
	// Shadows (gpulight.h GPU_LIGHT_SHADOW): the source's height above the light's point and the
	// radius round it where occluders do not count. Owner structures set both; else unit lamps.
	float ShadowLift = GpuLightLook::SHADOW_UNIT_LIFT;
	float Clear = 0.0f;
	float OwnRadius = 0.0f;			// A structure's own light: its footprint radius (gpulight.h GpuWorldLight).
	float Lift = 0.0f;				// Height of the source above the ground at its point, leptons (OnGround only).
	float ShadowOff = 0.0f;			// Share of its traced shadows left out (gpulight.h GpuWorldLight).
};

static bool _LampsNew = false;							// The first picture of a match is still to come.


void Tactical_Match_Begins(void)
{
	_LampsNew = true;
}


static bool _GpuLights = false;							// This frame's lights go to the light pass.
static std::vector<GpuWorldLight> _GpuObjLights;		// The WORLD list without flares, for the per-object light.
static std::vector<void const *> _GpuObjOwners;
static std::vector<int> _GpuObjIndex;					// Each one's index in the WORLD list (-1: dropped), for unit shadows.
static std::vector<GpuWorldLight> _GpuTibLights;		// Tiberium lights (gathered after the objects: used one frame late).
static std::vector<GpuWorldLight> _GpuPrevUnitLights;	// Vehicle and infantry lights (gathered after Draw_Objects: used one frame late for 2D per-object light).
struct GpuDrawnInfantryCast {
	Coord Pos;
	int CastCount = 0;
};
static std::vector<GpuDrawnInfantryCast> _GpuDrawnInfantry;

/*
 * Fixed 32x32 flat CSR spatial grid over _GpuObjLights in world-lepton (X, Y) space.
 * Built once per frame before mobile objects query Gpu_Light_Object(), using reusable storage
 * with zero per-frame heap allocations. Light indices are scattered in ascending 0..N-1 order
 * into every bucket overlapped by [l.X - span, l.X + span] x [l.Y - span, l.Y + span], so a
 * single-bucket query at an object's (x, y) visits the exact same lights in the exact same order
 * as the linear scan (bit-for-bit identical accumulation and caster selection).
 */
struct GpuObjLightGrid
{
	static constexpr int DIM = 32;
	static constexpr int CELLS = DIM * DIM;
	float MinX = 0.0f, MinY = 0.0f;
	float MaxX = 0.0f, MaxY = 0.0f;
	float InvCellX = 0.0f, InvCellY = 0.0f;
	int Offsets[CELLS + 1];
	int Cursor[CELLS];
	std::vector<int> Indices;
	bool Built = false;
	size_t BuiltCount = 0;

	void Invalidate(void)
	{
		Built = false;
		BuiltCount = 0;
	}

	void Build(std::vector<GpuWorldLight> const & lights)
	{
		Built = true;
		BuiltCount = lights.size();
		if (lights.empty()) {
			return;
		}
		float min_x = 1.0e30f, min_y = 1.0e30f;
		float max_x = -1.0e30f, max_y = -1.0e30f;
		for (GpuWorldLight const & l : lights) {
			float const span = std::max(l.Reach, 1.0f) * ((l.Flags & GPU_LIGHT_DIFFUSE) != 0 ? 2.0f : 1.0f);
			min_x = std::min(min_x, l.X - span);
			min_y = std::min(min_y, l.Y - span);
			max_x = std::max(max_x, l.X + span);
			max_y = std::max(max_y, l.Y + span);
		}
		MinX = min_x;
		MinY = min_y;
		MaxX = max_x;
		MaxY = max_y;
		float const extent_x = std::max(max_x - min_x, 1.0f);
		float const extent_y = std::max(max_y - min_y, 1.0f);
		InvCellX = static_cast<float>(DIM) / extent_x;
		InvCellY = static_cast<float>(DIM) / extent_y;

		std::fill(Offsets, Offsets + CELLS + 1, 0);
		for (GpuWorldLight const & l : lights) {
			float const span = std::max(l.Reach, 1.0f) * ((l.Flags & GPU_LIGHT_DIFFUSE) != 0 ? 2.0f : 1.0f);
			int const x0 = std::clamp(static_cast<int>((l.X - span - MinX) * InvCellX), 0, DIM - 1);
			int const x1 = std::clamp(static_cast<int>((l.X + span - MinX) * InvCellX), 0, DIM - 1);
			int const y0 = std::clamp(static_cast<int>((l.Y - span - MinY) * InvCellY), 0, DIM - 1);
			int const y1 = std::clamp(static_cast<int>((l.Y + span - MinY) * InvCellY), 0, DIM - 1);
			for (int cy = y0; cy <= y1; cy++) {
				int const row = cy * DIM;
				for (int cx = x0; cx <= x1; cx++) {
					Offsets[row + cx + 1]++;
				}
			}
		}
		for (int c = 0; c < CELLS; c++) {
			Offsets[c + 1] += Offsets[c];
			Cursor[c] = Offsets[c];
		}
		int const total = Offsets[CELLS];
		if (static_cast<int>(Indices.size()) < total) {
			Indices.resize(static_cast<size_t>(total));
		}
		int const n = static_cast<int>(lights.size());
		for (int i = 0; i < n; i++) {
			GpuWorldLight const & l = lights[static_cast<size_t>(i)];
			float const span = std::max(l.Reach, 1.0f) * ((l.Flags & GPU_LIGHT_DIFFUSE) != 0 ? 2.0f : 1.0f);
			int const x0 = std::clamp(static_cast<int>((l.X - span - MinX) * InvCellX), 0, DIM - 1);
			int const x1 = std::clamp(static_cast<int>((l.X + span - MinX) * InvCellX), 0, DIM - 1);
			int const y0 = std::clamp(static_cast<int>((l.Y - span - MinY) * InvCellY), 0, DIM - 1);
			int const y1 = std::clamp(static_cast<int>((l.Y + span - MinY) * InvCellY), 0, DIM - 1);
			for (int cy = y0; cy <= y1; cy++) {
				int const row = cy * DIM;
				for (int cx = x0; cx <= x1; cx++) {
					Indices[static_cast<size_t>(Cursor[row + cx]++)] = i;
				}
			}
		}
	}
};
static GpuObjLightGrid _GpuObjLightGrid;
static const float GPU_LIGHT_OBJECT_GAIN = 2.0f;		// Object colour x (1 + gain x light), light combined as the screen blend.
static const float GPU_LIGHT_POINT_KZ = 2.0f;			// Height distance counts double for ground lights: pools stop at cliffs.
static const float GPU_LIGHT_LEPTONS_PER_PX = 256.0f / 33.94f;	// Ground radius per pixel of glow half width.


/// <summary>
/// The water treatment's clock (docs/gpu_water_stealth.md section 3): game frames, carried
/// between ticks by the render interpolation, so it runs with the game and holds still while the
/// game is paused. Render-only; read when the frame is recorded.
/// </summary>
static float Gpu_Water_Clock(void)
{
	return static_cast<float>(Frame % 1000000) - (1.0f - RenderInterp::Alpha());
}


/*
 * Weather on surfaces (docs/gpu_weather_surfaces.md): the consumer side of
 * IonStormClass::Render_Surface_State. Only on frames the GPU draws the world in Modern HD
 * (never a compare frame, never with the view off): then wet pavement goes to the terrain and
 * light passes and the temporary weathering to the sprite records of vehicles and structures.
 * Render-only: nothing here is saved or read by the simulation, and no random numbers are used.
 */
struct GpuSurfaceWeather
{
	bool On = false;			// Something is wet, snow-dusted or dust-filmed on a GPU-drawn Modern HD frame.
	float Wet = 0.0f;
	float Rain = 0.0f;
	float Snow = 0.0f;
	float Dust = 0.0f;
	float Ion = 0.0f;			// Ion storm radiance on metal 0 .. 2 (the storm times the Developer slider).
};


/// <summary>
/// This frame's surface state, read once per game frame (the state only moves with the frame
/// counter). Everything is zero and On is false on frames the GPU does not draw the world.
/// </summary>
static GpuSurfaceWeather Gpu_Surface_Weather(void)
{
	static int _frame = -1;
	static float _state[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	GpuSurfaceWeather s;
	if (!GpuSprite_Skip_Cpu) {
		return s;
	}
	if (_frame != static_cast<int>(Frame)) {
		IonStormClass::Render_Surface_State(_state[0], _state[1], _state[2], _state[3]);
		_frame = static_cast<int>(Frame);
	}
	s.Wet = _state[0];
	s.Rain = _state[1];
	s.Snow = _state[2];
	s.Dust = _state[3];
	s.Ion = IonStormClass::Render_Ion_Storm();
	s.On = s.Wet >= GpuSurfaceLook::MIN_STATE || s.Snow >= GpuSurfaceLook::MIN_STATE || s.Dust >= GpuSurfaceLook::MIN_STATE
		|| s.Ion >= GpuSurfaceLook::MIN_STATE;
	return s;
}


/// <summary>
/// Ion storm charge (render only): the crackle running on obj now as a sprite record tag (ioncharge.h Code),
/// 1 for none. From the object's own schedule on the render clock and from a bolt that landed near it,
/// keyed by the object's own number and kind, so nothing is stored. height is the object's height on
/// screen in pixels (0 if unknown); storm is the ion storm 0 .. 2.
/// </summary>
static float Gpu_Ion_Charge(ObjectClass const * obj, int height, float storm_level)
{
	if (storm_level < GpuSurfaceLook::MIN_STATE || IonStormClass::Render_Ion_Calm()) {
		return 1.0f;
	}
	uint32_t const key = IonCharge::Key(static_cast<uint32_t>(obj->ID), static_cast<uint32_t>(obj->RTTI));
	float const storm = std::min(storm_level, 1.0f);
	float const eager = (obj->RTTI == RTTI_BUILDING) ? IonCharge::Eagerness(static_cast<float>(height)) : IonCharge::VEHICLE_EAGER;
	unsigned int const charge_ms = static_cast<unsigned int>(std::max(0.0, RenderInterp::Game_Seconds() * 1000.0));
	IonCharge::Event event = IonCharge::Scheduled(key, charge_ms, eager, storm);
	unsigned strike = 0;
	unsigned since_ms = 0;
	float strike_x = 0.0f;
	float strike_y = 0.0f;
	Point2D at;
	if (IonStormClass::Render_Ion_Strike(strike, since_ms, strike_x, strike_y) && TacticalMap != NULL) {
		TacticalMap->Coord_To_Pixel(obj->Center_Coord(), at);
		float const nearness = IonCharge::Nearness(static_cast<float>(at.X) - strike_x, static_cast<float>(at.Y) - strike_y);
		event = IonCharge::Stronger(event, IonCharge::Struck(key, strike, since_ms, nearness * storm));
	}
	return IonCharge::Code(event);
}


/// <summary>
/// Render-only: pushes frame surface weather and ion radiance uniforms when weather films are active.
/// </summary>
static GpuSurfaceWeather Gpu_Weathering_Ensure_Surface(void)
{
	GpuSurfaceWeather const s = Gpu_Surface_Weather();
	if (!s.On) {
		return s;
	}
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	GpuSprite_Set_Surface_Weather(s.Wet, s.Rain, s.Snow, s.Dust, 1.0f - GpuSurfaceLook::NIGHT_DIM * night, Gpu_Water_Clock());
	float art_tint[3] = { 1.0f, 1.0f, 1.0f };
	if (Scen != NULL) {
		int tint[3] = { Scen->RedTint, Scen->GreenTint, Scen->BlueTint };
		if (IonStormClass::Is_Ion_Storm_Active() && Scen->IonRedTint > 0 && Scen->IonGreenTint > 0 && Scen->IonBlueTint > 0) {
			tint[0] = Scen->IonRedTint;
			tint[1] = Scen->IonGreenTint;
			tint[2] = Scen->IonBlueTint;
		}
		float const tluma = std::max(0.299f * float(std::max(tint[0], 1)) + 0.587f * float(std::max(tint[1], 1)) + 0.114f * float(std::max(tint[2], 1)), 1.0f);
		for (int c = 0; c < 3; ++c) {
			art_tint[c] = std::clamp(float(std::max(tint[c], 1)) / tluma, 0.5f, 1.5f);
		}
	}
	GpuSprite_Set_Surface_Tint(art_tint[0], art_tint[1], art_tint[2]);
	bool const no_crackle = IonStormClass::Render_Ion_Calm() || (Viewdiag_Effects_Off() & VIEWDIAG_OFF_CRACKLE) != 0;
	GpuSprite_Set_Ion_Radiance(s.Ion, no_crackle, Gpu_Water_Clock() / static_cast<float>(TICKS_PER_SECOND));
	return s;
}


/// <summary>
/// Render-only: deterministic surface heat 0..1 for a structure (burning fire/red health melts snow
/// and dries wetness; powered active power/refinery/factory/tech/radar structures emit gentle roof warmth).
/// Reads synced state without mutating simulation.
/// </summary>
static uint32_t _GpuHeatSerial = 1;
static uint32_t _GpuHeatBuiltSerial = 0;
static std::vector<std::pair<BuildingClass const *, int>> _GpuHeatFires;

static int Gpu_Building_Fire_Count(BuildingClass const * b)
{
	if (b == NULL) {
		return 0;
	}
	if (_GpuHeatBuiltSerial != _GpuHeatSerial) {
		_GpuHeatBuiltSerial = _GpuHeatSerial;
		_GpuHeatFires.clear();
		for (int i = 0; i < Anims.Count(); ++i) {
			AnimClass const * anim = Anims[i];
			if (anim == NULL || !anim->IsActive || anim->Is_Invisible() || anim->xObject == NULL || anim->Class == NULL) {
				continue;
			}
			if (anim->xObject->RTTI != RTTI_BUILDING) {
				continue;
			}
			AnimTypeClass const * atype = anim->Class;
			bool const is_fire = (Rule != NULL && (atype == Rule->OnFire.Pick(0) || atype == Rule->OnFire.Pick(1) || atype == Rule->OnFire.Pick(2)
				|| atype == Rule->SmallFire || atype == Rule->LargeFire))
				|| (atype->Damage > 0.0 && (atype->Warhead == NULL || atype->Warhead->IsFire));
			if (is_fire) {
				_GpuHeatFires.emplace_back(static_cast<BuildingClass const *>(anim->xObject), 1);
			}
		}
		std::sort(_GpuHeatFires.begin(), _GpuHeatFires.end(), [](auto const & a, auto const & b_) { return a.first < b_.first; });
		size_t out = 0;
		for (size_t i = 0; i < _GpuHeatFires.size(); ++i) {
			if (out > 0 && _GpuHeatFires[out - 1].first == _GpuHeatFires[i].first) {
				_GpuHeatFires[out - 1].second += _GpuHeatFires[i].second;
			} else {
				_GpuHeatFires[out++] = _GpuHeatFires[i];
			}
		}
		_GpuHeatFires.resize(out);
	}
	auto it = std::lower_bound(_GpuHeatFires.begin(), _GpuHeatFires.end(), b, [](auto const & entry, BuildingClass const * key) { return entry.first < key; });
	return (it != _GpuHeatFires.end() && it->first == b) ? it->second : 0;
}

float Gpu_Building_Heat(BuildingClass const * b)
{
	if (b == NULL || !b->IsActive || b->IsInLimbo || !b->IsDown || b->Class == NULL || b->Class->IsInvisibleInGame || b->Class->IsWall) {
		return 0.0f;
	}
	int const fire_count = Gpu_Building_Fire_Count(b);
	MissionType const mission = b->Get_Mission();
	WeatherMath::BuildingHeatInput in;
	in.active = b->Strength > 0;
	in.under_construction = (b->BState == BSTATE_CONSTRUCTION || mission == MISSION_CONSTRUCTION || mission == MISSION_DECONSTRUCTION);
	in.wall = b->Class->IsWall || b->Class->IsFirestormWall || b->Class->IsLaserFence || b->Class->IsLaserFencePost;
	in.burning_fire = fire_count > 0;
	in.fire_count = fire_count;
	in.health_ratio = b->Get_Health_Ratio();
	in.condition_red = (Rule != NULL) ? Rule->ConditionRed : 0.25;
	in.is_on = b->IsOn;
	in.stunned = (b->StunDuration > 0);
	in.power_plant = (b->Class->Power > 0);
	in.power_output = b->Class->Power;
	in.consumer_powered = b->Is_Powered_On();
	in.power_fraction = (b->House != NULL) ? b->House->Power_Fraction() : 1.0;
	in.is_refinery = b->Class->IsRefinery || b->Class->IsWeeder;
	// Open service/reload pads (e.g. GADEPT) are unheated unless burning; keep non-burning Flat=yes pads at heat 0.
	in.is_factory = b->Class->Is_Factory() || b->Class->IsWeaponsFactory || b->Class->IsConstructionYard;
	in.is_radar = b->Class->IsRadar || b->Class->IsSensorArray;
	in.is_tech = (stricmp(b->Class->IniName, "GATECH") == 0 || stricmp(b->Class->IniName, "NATECH") == 0
		|| b->Class->IsTemple || b->Class->IsNukeSilo || b->Class->IsCloakGenerator || b->Class->IsEMPulseCannon);
	in.high_drain = (b->Class->Drain >= 50);
	if (b->Class->IsFlat) {
		in.power_plant = false;
		in.is_refinery = false;
		in.is_factory = false;
		in.is_radar = false;
		in.is_tech = false;
		in.high_drain = false;
	}
	return WeatherMath::Compute_Building_Heat(in);
}


/// <summary>
/// Render-only: returns the weathering state for obj if visible and uncloaked, preparing surface
/// weather uniforms on demand. Returns inactive state for cloaked, non-normal, or non-weatherable objects.
/// </summary>
WeatheringState Gpu_Weathering_For(ObjectClass * obj)
{
	WeatheringState state;
	if (obj == NULL) {
		return state;
	}
	RTTIType const rtti = obj->RTTI;
	if (rtti != RTTI_UNIT && rtti != RTTI_AIRCRAFT && rtti != RTTI_BUILDING) {
		return state;
	}
	TechnoClass const * tech = static_cast<TechnoClass const *>(obj);
	if (tech->Cloak != UNCLOAKED || tech->Visual_Character() != VISUAL_NORMAL) {
		return state;
	}
	GpuSurfaceWeather const s = Gpu_Weathering_Ensure_Surface();
	if (!s.On) {
		return state;
	}
	int top = 0;
	int height = 0;
	float heat = 0.0f;
	bool flat_pad = false;
	if (rtti == RTTI_BUILDING) {
		BuildingClass const * b = static_cast<BuildingClass const *>(obj);
		Rect const rows = obj->Get_Render_Rect();
		if (rows.Is_Valid()) {
			top = rows.Y;
			height = rows.Height;
		}
		heat = Gpu_Building_Heat(b);
		flat_pad = (b->Class != NULL && b->Class->IsFlat);
	}
	state.active = true;
	state.top = top;
	state.height = height;
	state.charge = Gpu_Ion_Charge(obj, height, s.Ion);
	state.heat = heat;
	state.flat_pad = flat_pad;
	return state;
}


/// <summary>
/// Render-only: weathering state for static map overlays (walls, horizontal bridge decks) and
/// detached building animations; ensures surface weather uniforms are set for overlay passes.
/// </summary>
WeatheringState Gpu_Weathering_For_Overlay(bool flat_pad, int top, int height, bool no_snow)
{
	WeatheringState state;
	if (!GpuSprite_Skip_Cpu) {
		return state;
	}
	GpuSurfaceWeather const s = Gpu_Weathering_Ensure_Surface();
	if (!s.On) {
		return state;
	}
	state.active = true;
	state.top = top;
	state.height = height;
	state.charge = 1.0f;
	state.heat = 0.0f;
	state.flat_pad = flat_pad;
	state.no_snow = no_snow;
	return state;
}


/// <summary>
/// Temporary weathering (docs/gpu_weather_surfaces.md section 3): tags the sprite records made
/// for obj until Gpu_Weathering_End, if it is a vehicle, an aircraft or a structure the player
/// sees normally. Infantry, animations and anything cloaked, cloaking or seen as anything but
/// normal take nothing, so a hidden or stealthed object is never given away. A structure hands
/// its screen rows over for the "facing up" guess; vehicles use their voxel normals.
/// </summary>
/// <returns>bool; were records tagged (then Gpu_Weathering_End must follow)?</returns>
static bool Gpu_Weathering_Begin(ObjectClass * obj)
{
	WeatheringState const state = Gpu_Weathering_For(obj);
	if (!state.active) {
		return false;
	}
	GpuSprite_Set_Weathering_State(state);
	return true;
}


/// <summary>
/// Render only: a number that changes whenever the ion crackle drawn on a structure's body has to be drawn
/// again (it starts, ends or changes level by a quarter); 0 while it has none. The body lives in the cached
/// tile layer, so this is what gets it re-recorded.
/// </summary>
static unsigned int Gpu_Ion_Body_Step(BuildingClass * building)
{
	GpuSurfaceWeather const s = Gpu_Surface_Weather();
	if (!s.On || building->Cloak != UNCLOAKED || building->Visual_Character() != VISUAL_NORMAL) {
		return 0u;
	}
	Rect const rows = building->Get_Render_Rect();
	float const code = Gpu_Ion_Charge(building, rows.Is_Valid() ? rows.Height : 0, s.Ion);
	if (code <= 1.0f) {
		return 0u;
	}
	float strength = 0.0f;
	float seed = 0.0f;
	IonCharge::Decode(code, strength, seed);
	return 1u + static_cast<unsigned int>(strength * 3.999f) + 4u * static_cast<unsigned int>(seed * 255.0f + 0.5f);
}


static void Gpu_Weathering_End(bool begun)
{
	if (begun) {
		GpuSprite_Set_Weathering(false, 0, 0);
	}
}


/// <summary>
/// Waterline (waterline.h, docs/gpu_water_stealth.md section 3.19): tags the records made for a ground vehicle standing in
/// water (one that can be in water, not on a bridge, in the air, hovering or in limbo) with the line the fine water depth under where gives it, until
/// Gpu_Waterline_End. Render-only: reads the unit and the depth field.
/// </summary>
/// <returns>bool; were records tagged?</returns>
static bool Gpu_Waterline_Begin(ObjectClass * obj, Coord const & where)
{
	if (!GpuSprite_Active || obj == nullptr || obj->RTTI != RTTI_UNIT) {
		return false;
	}
	UnitClass const * unit = static_cast<UnitClass const *>(obj);
	if (unit->IsSinking || unit->Class == nullptr) {
		return false;
	}
	Waterline::Subject s;
	s.Swims = unit->Class->Speed == SPEED_AMPHIBIOUS || unit->Class->Speed == SPEED_FLOAT || unit->Class->Is_Naval_Water_Only();
	if (!s.Swims) {
		return false;
	}
	bool const is_amphib = AmphibFX::Is_Amphibious(*unit);
	if (!Options.WaterDepth && !is_amphib) {
		return false;
	}
	Cell const cell = unit->Get_Cell();
	s.OnBridge = unit->IsOnBridge || (Map.Is_Valid(cell) && Map[cell].Is_Overlay_Low_Bridge());
	s.InLimbo = unit->IsInLimbo;
	s.InAir = unit->HeightAGL >= LEVEL_LEPTON_H / 4;
	s.Hover = unit->Class->Speed == SPEED_HOVER || unit->Class->Locomotor == CLSID_HoverLocomotion;
	s.Depth = Options.WaterDepth ? GpuTerrain_Water_Depth_At(int(where.X), int(where.Y)) : 0.0f;

	float line_px = 0.0f;
	float clip_px = 0.0f;
	bool clip_on = false;
	float wet_sheen = 0.0f;
	AmphibFX::Waterline_Params(*unit, where, s.Depth, line_px, clip_px, clip_on, wet_sheen);

	bool const dry_ok = !s.OnBridge && !s.InAir && !s.Hover && !s.InLimbo && !s.Ice;
	bool const takes_line = Options.WaterDepth && Waterline::Takes_Line(s);
	bool const takes_amphib = is_amphib && dry_ok && (line_px > 0.0f || clip_on || wet_sheen > 0.01f);
	if (!takes_line && !takes_amphib) {
		return false;
	}
	float const eff_line = (takes_line || (is_amphib && dry_ok)) ? line_px : 0.0f;
	GpuSprite_Set_Waterline(eff_line, clip_px, dry_ok && clip_on, dry_ok ? wet_sheen : 0.0f);
	return true;
}


static void Gpu_Waterline_End(bool begun)
{
	if (begun) {
		GpuSprite_Set_Waterline(0.0f);
	}
}


/*
 * Glow of building windows, lamps and signs (docs/gpu_material_maps.md section 13). Render-only: reads the
 * structure's synced state and changes none. A structure's level is 0 while it is dark (Lights_Dark: off,
 * stunned, destroyed, power-short, eased over half a second with a flicker), under construction or being
 * sold, not shown (cloaked, shrouded or fogged) or not on the map, scaled down while it fades in or out of
 * cloak and flickering when damaged (hard at red health).
 */
struct GpuGlowFade { float Level; unsigned int Gen; };
static std::unordered_map<BuildingClass const *, GpuGlowFade> _GlowFade;
struct GpuQuarantineCache
{
	bool Dark = false;
	float Fallout = 0.0f;
	float BlueShare = 0.0f;
	unsigned int FrameChecked = 0;
	unsigned int Gen = 0;
};
static std::unordered_map<int, GpuQuarantineCache> _QuarantineCache;
static unsigned int _GlowGen = 0;
static float _GlowDt = 0.0f;
static bool _GlowOn = false;

/// <summary>
/// Once per light frame: whether the glow is on (the option and the light pass) and the scene darkness
/// 0 .. 1 that scales it, handed to the sprite pass.
/// </summary>
static float Gpu_Smooth_Flicker(int seed, double seconds, float hz)
{
	double const t = seconds * static_cast<double>(hz);
	double const i = std::floor(t);
	float const f = static_cast<float>(t - i);
	float const a = static_cast<float>(Cell_Hash(seed, static_cast<int>(i)) & 255u) / 255.0f;
	float const c = static_cast<float>(Cell_Hash(seed, static_cast<int>(i) + 1) & 255u) / 255.0f;
	return a + (c - a) * f * f * (3.0f - 2.0f * f);
}


static void Gpu_Glow_Begin_Frame(bool on, float darkness)
{
	static double _GlowLastSec = 0.0;
	static bool _GlowClockInit = false;
	_GlowDt = GameClock::Step_Dt(RenderInterp::Game_Seconds(), _GlowLastSec, _GlowClockInit, 0.1f);
	_GlowOn = on;
	++_GlowGen;
	if ((_GlowGen & 127u) == 0u) {
		for (auto it = _GlowFade.begin(); it != _GlowFade.end();) {
			if (it->second.Gen + 2u < _GlowGen) it = _GlowFade.erase(it);
			else ++it;
		}
		for (auto it = _QuarantineCache.begin(); it != _QuarantineCache.end();) {
			if (it->second.Gen + 16u < _GlowGen) it = _QuarantineCache.erase(it);
			else ++it;
		}
	}
	GpuSprite_Set_Emissive_Scene(on, darkness);
}


/*
 * Alpha images drawn as light (alphalight.h). An image's light, read once per image from frame 0 of its uncompressed
 * shape; a compressed or darkening image is not a light and stays an alpha image.
 */
static std::vector<std::pair<ShapeSet const *, AlphaLight::Profile>> _AlphaLightCache;	// A few images at most: searched in order.

/// <summary>
/// Render-only: forgets every alpha image's light (Clear_Scenario). A side's art mix is freed when the next scenario loads,
/// so an image's address can be reused by another image, which must not inherit the old image's light.
/// </summary>
void Gpu_Alpha_Light_Clear(void)
{
	_AlphaLightCache.clear();
	_QuarantineCache.clear();
}


static AlphaLight::Profile const & Alpha_Light_Profile(ShapeSet const * shape)
{
	auto & _cache = _AlphaLightCache;
	for (auto const & e : _cache) {
		if (e.first == shape) {
			return e.second;
		}
	}
	AlphaLight::Profile p;
	if (shape != NULL && shape->Get_Count() > 0 && !shape->Is_RLE_Compressed(0)) {
		Rect const r = shape->Get_Rect(0);
		unsigned char const * data = static_cast<unsigned char const *>(shape->Get_Data(0));
		if (data != NULL && r.Width > 0 && r.Height > 0) {
			float const cx = static_cast<float>(shape->Get_Width()) * 0.5f - static_cast<float>(r.X) - 0.5f;
			float const cy = static_cast<float>(shape->Get_Height()) * 0.5f - static_cast<float>(r.Y) - 0.5f;
			p = AlphaLight::Read_Profile(data, r.Width, r.Height, cx, cy);
			DebugString("[ALPHALIGHT] image %dx%d light=%d lift=%.3f rim=%.0f cone=%.3f\n",
				r.Width, r.Height, p.Valid ? 1 : 0, p.Lift, p.RimLeptons, p.Cone);
		}
	}
	_cache.reserve(64);
	if (_cache.size() >= 64) {
		static AlphaLight::Profile _none;
		return _none;		// More images than any rules set has: not lights (never reached with the stock rules).
	}
	_cache.emplace_back(shape, p);
	return _cache.back().second;
}


static ShapeSet const * Alpha_Image_Of(AlphaShapeClass const * ashp)
{
	ShapeSet const * shape = ashp->ImageData;
	if (shape == NULL && ashp->Owner != NULL && ashp->Owner->Class_Of() != NULL) {
		shape = static_cast<ShapeSet const *>(ashp->Owner->Class_Of()->AlphaImageData);
	}
	return shape;
}


/// <summary>
/// Render-only (gputerrain.cpp alpha shapes): a brightening alpha image (TSTLAMP's ALPHATST) is drawn by the GPU light
/// pass as light (GPU_LIGHT_DIFFUSE, made in Tactical::Render's light gather under the same test), so it is left out of
/// the alpha buffer in that view. The classic view keeps the image.
/// </summary>
bool Gpu_Alpha_Image_Is_Light(AlphaShapeClass const * ashp)
{
	if (ashp == NULL || ashp->Owner == NULL || !GpuSprite_Light_Frame()) {
		return(false);
	}
	return(Alpha_Light_Profile(Alpha_Image_Of(ashp)).Valid);
}


/// <summary>
/// Render-only Blue-Zone quarantine & Tiberium fallout state for a structure (cached 15 frames
/// by stable integer object ID). Zero simulation impact; returns defaults on non-Blue-Zone maps.
/// </summary>
static GpuQuarantineCache Gpu_Quarantine_State(BuildingClass const * b)
{
	GpuQuarantineCache none;
	if (b == NULL || !b->IsActive || b->IsInLimbo || !b->IsDown || b->Class == NULL
		|| Scen == NULL || !Theater_Traits(Scen->Theater).IsBlueZone) {
		return none;
	}
	unsigned int const now = static_cast<unsigned int>(Frame);
	int const id = static_cast<int>(b->Fetch_ID());
	auto it = _QuarantineCache.find(id);
	if (it != _QuarantineCache.end() && now >= it->second.FrameChecked && (now - it->second.FrameChecked) < 15u) {
		it->second.Gen = _GlowGen;
		return it->second;
	}
	bool is_neutral = (b->House == NULL || b->House->Class == NULL);
	if (!is_neutral) {
		HouseTypeClass const * hc = b->House->Class;
		is_neutral = (hc->House == HOUSE_NEUTRAL || hc->Side == SIDE_CIVILIAN
			|| (hc->IniName[0] != '\0' && (stricmp(hc->IniName, "Neutral") == 0 || stricmp(hc->IniName, "Special") == 0)));
	}
	bool const exempt = Quarantine::Is_Exempt_Structure(b->Class->IniName, b->Class->IsTechBuilding, is_neutral);
	bool const scrubbed = Quarantine::Is_Actively_Scrubbed(b->Class->IniName, b->Class->IsTechBuilding, is_neutral);

	Cell const anchor = b->Get_Cell();
	int const w = std::max(1, b->Class->Width());
	int const h = std::max(1, b->Class->Height());
	int const reach = std::max(Quarantine::BLACKOUT_REACH, Quarantine::FALLOUT_REACH);
	int min_dist = reach + 1;
	float green_w = 0.0f;
	float blue_w = 0.0f;
	for (int dy = -reach; dy <= h - 1 + reach; ++dy) {
		int const ry = (dy < 0) ? -dy : ((dy >= h) ? (dy - h + 1) : 0);
		for (int dx = -reach; dx <= w - 1 + reach; ++dx) {
			int const rx = (dx < 0) ? -dx : ((dx >= w) ? (dx - w + 1) : 0);
			int const dist = std::max(rx, ry);
			if (dist > reach) {
				continue;
			}
			Cell const c(anchor.X + dx, anchor.Y + dy);
			if (!Map.In_Radar(c)) {
				continue;
			}
			TiberiumType const tib = Map[c].Tiberium_Type_Here();
			if (tib == TIBERIUM_NONE) {
				continue;
			}
			if (dist < min_dist) {
				min_dist = dist;
			}
			float const wt = static_cast<float>(reach + 1 - dist);
			if (tib == TIBERIUM_VINIFERA || tib == TIBERIUM_CRUENTUS) {
				blue_w += wt;
			} else {
				green_w += wt;
			}
		}
	}
	GpuQuarantineCache st;
	st.Dark = (!exempt && min_dist <= Quarantine::BLACKOUT_REACH);
	st.Fallout = (min_dist <= Quarantine::FALLOUT_REACH) ? Quarantine::Fallout_Factor(min_dist, scrubbed) : 0.0f;
	float const tot_w = green_w + blue_w;
	st.BlueShare = (tot_w > 0.0f) ? (blue_w / tot_w) : 0.0f;
	st.FrameChecked = now;
	st.Gen = _GlowGen;
	_QuarantineCache[id] = st;
	return st;
}


bool Gpu_Building_Is_Quarantined(BuildingClass const * b)
{
	return Gpu_Quarantine_State(b).Dark;
}


static unsigned int Gpu_Fallout_Body_Step(BuildingClass const * b)
{
	if (!GpuSprite_Skip_Cpu || b == NULL) {
		return 0u;
	}
	GpuQuarantineCache const st = Gpu_Quarantine_State(b);
	if (st.Fallout <= 0.005f) {
		return 0u;
	}
	unsigned int const fq = static_cast<unsigned int>(std::clamp(static_cast<int>(st.Fallout * 7.0f + 0.5f), 1, 7));
	unsigned int const bq = (st.BlueShare >= 0.5f) ? 1u : 0u;
	return fq + 8u * bq;
}


static bool Gpu_Tiberium_Fallout_Begin(ObjectClass * obj)
{
	if (!GpuSprite_Skip_Cpu || obj == NULL || obj->RTTI != RTTI_BUILDING) {
		return false;
	}
	BuildingClass const * b = static_cast<BuildingClass const *>(obj);
	if (b->Cloak != UNCLOAKED || b->Visual_Character() != VISUAL_NORMAL || b->Class == NULL || b->Class->IsInvisibleInGame) {
		return false;
	}
	GpuQuarantineCache const st = Gpu_Quarantine_State(b);
	if (st.Fallout <= 0.005f) {
		return false;
	}
	Rect const rows = obj->Get_Render_Rect();
	int const top = rows.Is_Valid() ? rows.Y : 0;
	int const height = rows.Is_Valid() ? rows.Height : 0;
	GpuSprite_Set_Tiberium_Fallout(st.Fallout, st.BlueShare, top, height);
	return true;
}


static void Gpu_Tiberium_Fallout_End(bool begun)
{
	if (begun) {
		GpuSprite_Set_Tiberium_Fallout(0.0f);
	}
}


float Gpu_Building_Glow_Level(BuildingClass const * b)
{
	if (!_GlowOn || b == NULL || !b->IsActive || b->IsInLimbo || !b->IsDown || b->Class == NULL
		|| b->Class->IsInvisibleInGame || b->Class->IsWall || b->IsFogged || b->BState == BSTATE_CONSTRUCTION) {
		return 0.0f;
	}
	MissionType const mission = b->Get_Mission();
	if (mission == MISSION_CONSTRUCTION || mission == MISSION_DECONSTRUCTION) {
		return 0.0f;
	}
	if (MainWindow && !Debug_Map && b->Visual_Character() == VISUAL_HIDDEN) {
		return 0.0f;
	}
	Coord const center = b->Center_Coord();
	if (Map.Is_Shrouded_Apparent(center) || Map.Is_Fogged_Apparent(center)) {
		return 0.0f;
	}

	float const target = (b->Lights_Dark() || Gpu_Building_Is_Quarantined(b)) ? 0.0f : 1.0f;
	auto fade = _GlowFade.find(b);
	if (fade == _GlowFade.end()) {
		fade = _GlowFade.emplace(b, GpuGlowFade{ target, _GlowGen }).first;
	}
	GpuGlowFade & st = fade->second;
	if (st.Gen != _GlowGen) {
		st.Gen = _GlowGen;
		if (st.Level < target) st.Level = std::min(target, st.Level + _GlowDt * 2.0f);
		else if (st.Level > target) st.Level = std::max(target, st.Level - _GlowDt * 2.0f);
	}
	float level = st.Level;
	if (level <= 0.0f) {
		return 0.0f;
	}
	float const flick = Gpu_Smooth_Flicker(static_cast<int>(b->Fetch_ID()), RenderInterp::Game_Seconds(), GpuLightLook::LAMP_DAMAGE_HZ);
	// The Accessibility page's Reduce flashes holds the flicker at a steady middle level.
	float const noise = (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) ? 0.5f : flick;
	if (level < 1.0f) {
		level *= 0.65f + 0.35f * noise;
	}
	double const health = b->Get_Health_Ratio();
	if (health <= Rule->ConditionRed) {
		level *= (noise < 0.3f) ? 0.15f : 0.45f + 0.55f * noise;
	} else if (health <= Rule->ConditionYellow) {
		level *= 0.8f + 0.2f * noise;
	}
	if (b->TranslucencyLevel > 0) {
		level *= 1.0f - std::clamp(static_cast<float>(b->TranslucencyLevel) / 15.0f, 0.0f, 1.0f);
	}
	return level * TurretSink::Pose(b).LightScale;
}


static bool Gpu_Glow_Begin(ObjectClass * obj)
{
	if (!GpuSprite_Skip_Cpu || obj == NULL || obj->RTTI != RTTI_BUILDING) {
		return false;
	}
	BuildingClass const * b = static_cast<BuildingClass const *>(obj);
	bool dark_lamps = false;
	if (b->IsActive && !b->IsInLimbo && b->IsDown && b->Class != NULL
		&& !b->Class->IsInvisibleInGame && !b->Class->IsWall && (b->Lights_Dark() || Gpu_Building_Is_Quarantined(b))) {
		dark_lamps = true;
		GpuSprite_Set_Dark_Lamps(true);
	}
	if (!_GlowOn) {
		return dark_lamps;
	}
	float const level = Gpu_Building_Glow_Level(b);
	if (level <= 0.0f) {
		return dark_lamps;
	}
	GpuSprite_Set_Emissive(level);
	return true;
}


static void Gpu_Glow_End(bool begun)
{
	if (begun) {
		GpuSprite_Set_Emissive(0.0f);
		GpuSprite_Set_Dark_Lamps(false);
	}
}


static inline float Gpu_Light_Smooth(float e0, float e1, float x)
{
	float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


/// <summary>
/// Sun shading (docs/gpu_material_maps.md section 14): this frame's sun or moon from the map's lighting as it
/// stands now (ambient less Ground, red/green/blue tints, Level; the ion storm's set while one rages), the
/// night level, the storm darkness and the theatre. Its direction is the engine's voxel light, which the
/// painted art and shadows agree with. Render-only: reads the scenario and weather state, changes nothing.
/// </summary>
/// <returns>bool; is the sun shading on for this frame (GPU world view, Modern HD)?</returns>
static bool Gpu_Sun_State(GpuSunState & sun)
{
	using namespace GpuMaterialLook;
	sun = GpuSunState();
	float const strength = Dev_Look(DEVLOOK_SUN);
	if (strength <= 0.0f || Scen == NULL || !GpuSprite_Skip_Cpu) {
		return false;
	}
	Vector3 const l = VoxelLightSource;
	float const ll = std::sqrt(l.X * l.X + l.Y * l.Y + l.Z * l.Z);
	if (ll < 1.0e-4f) {
		return false;
	}
	float up_y = 0.866f;
	float up_z = 0.5f;
	IsoView::View_Up(up_y, up_z);
	sun.View[0] = l.X / ll;
	sun.View[1] = l.Y / ll;
	sun.View[2] = l.Z / ll;
	sun.Ground[0] = sun.View[0];
	sun.Ground[1] = -sun.View[1] * up_z + sun.View[2] * up_y;
	sun.Ground[2] = sun.View[1] * up_y + sun.View[2] * up_z;

	bool const ion = IonStormClass::Is_Ion_Storm_Active();
	// The ambient in force walks toward the ion storm's own (and back), so the sun does not step when a storm starts or ends.
	float const amb = static_cast<float>(Scen->CurrentAmbientLight) / 100.0f;
	float const ground = static_cast<float>(ion ? Scen->IonGroundLight : Scen->GroundLight) / static_cast<float>(NORMAL_LIGHT);
	float const level = static_cast<float>(ion ? Scen->IonLevelLight : Scen->LevelLight) / static_cast<float>(NORMAL_LIGHT);
	int tint[3] = { Scen->RedTint, Scen->GreenTint, Scen->BlueTint };
	if (ion && Scen->IonRedTint > 0 && Scen->IonGreenTint > 0 && Scen->IonBlueTint > 0) {
		tint[0] = Scen->IonRedTint;
		tint[1] = Scen->IonGreenTint;
		tint[2] = Scen->IonBlueTint;
	}
	float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
	float const storm = std::clamp(IonStormClass::Render_Storm_Darkness(), 0.0f, 1.0f);
	float const moon = std::max(night, 1.0f - Gpu_Light_Smooth(SUN_AMB_NIGHT, SUN_AMB_DAY, amb - ground));

	// The hour table gives the sun's colour and strength by the hour and weather (gpu_lighting.md section 20).
	DaylightLookType look;
	IonStormClass::Render_Daylight_Look(look);
	if (look.Hourly) {
		float const day_k = Dev_Look(DEVLOOK_DAYLIGHT);
		sun.Strength = strength * std::clamp(1.0f + (look.SunStrength - 1.0f) * day_k, 0.0f, 1.5f)
			* std::clamp(SUN_LEVEL_BASE + SUN_LEVEL_GAIN * level, SUN_LEVEL_MIN, SUN_LEVEL_MAX);
		float const snow_k = (Scen->Theater == THEATER_SNOW) ? 1.0f : 0.0f;
		float rgb[3];
		for (int c = 0; c < 3; ++c) {
			float v = 1.0f + (look.Sun[c] - 1.0f) * day_k;
			v += (SUN_STORM_RGB[c] - v) * storm;
			rgb[c] = v * (1.0f + (SUN_SNOW_RGB[c] - 1.0f) * snow_k);
		}
		float const luma = std::max(0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2], 0.01f);
		for (int c = 0; c < 3; ++c) {
			sun.Rgb[c] = std::clamp(rgb[c] / luma, 0.75f, 1.30f);
		}
		float const keep = (1.0f + (SUN_VOXEL_MOON - 1.0f) * look.Moon) * (1.0f - SUN_VOXEL_STORM * storm);
		sun.VoxelKeep = 1.0f + (keep - 1.0f) * std::min(strength, 1.0f);
		sun.Rim = SUN_NIGHT_RIM * std::max(look.Moon, night) * Dev_Look(DEVLOOK_BUILDING_LAMPS);
		return sun.Strength > 0.0f;
	}

	sun.Strength = strength * (1.0f + (SUN_MOON - 1.0f) * moon) * (1.0f - SUN_STORM * storm)
		* std::clamp(SUN_LEVEL_BASE + SUN_LEVEL_GAIN * level, SUN_LEVEL_MIN, SUN_LEVEL_MAX);
	float const snow = (Scen->Theater == THEATER_SNOW) ? 1.0f : 0.0f;
	float rgb[3];
	float tl[3];
	for (int c = 0; c < 3; ++c) {
		tl[c] = std::max(static_cast<float>(tint[c]), 1.0f) / 100.0f;
	}
	float const tluma = std::max(0.299f * tl[0] + 0.587f * tl[1] + 0.114f * tl[2], 0.01f);
	for (int c = 0; c < 3; ++c) {
		float v = SUN_DAY_RGB[c] + (SUN_MOON_RGB[c] - SUN_DAY_RGB[c]) * moon;
		v += (SUN_STORM_RGB[c] - v) * storm;
		v *= 1.0f + (SUN_SNOW_RGB[c] - 1.0f) * snow;
		v *= std::pow(tl[c] / tluma, SUN_TINT_SHARE);
		rgb[c] = v;
	}
	float const luma = std::max(0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2], 0.01f);
	for (int c = 0; c < 3; ++c) {
		sun.Rgb[c] = std::clamp(rgb[c] / luma, 0.75f, 1.30f);
	}
	float const keep = (1.0f + (SUN_VOXEL_MOON - 1.0f) * moon) * (1.0f - SUN_VOXEL_STORM * storm);
	sun.VoxelKeep = 1.0f + (keep - 1.0f) * std::min(strength, 1.0f);
	sun.Rim = SUN_NIGHT_RIM * moon * Dev_Look(DEVLOOK_BUILDING_LAMPS);
	return sun.Strength > 0.0f;
}


static float Gpu_Light_ZPix(void)
{
	static float zpx = 0.0f;
	if (zpx <= 0.0f) {
		int const ref = LEVEL_LEPTON_H * 10;
		zpx = static_cast<float>(Tactical::Z_Lepton_To_Pixel(ref)) / static_cast<float>(ref);
	}
	return zpx;
}


/// <summary>
/// How the world depth relates to the ground row (depth = 0x8000 - ground row + bias): bare
/// terrain sampled through GpuTerrain_Ground_Depth and the median taken, as the weather layer
/// calibrates its particle depths. Rerun when the view moves or every 250 ms. Read-only.
/// </summary>
static float Gpu_Light_Depth_Bias(int w, int h)
{
	static int _px = INT_MIN;
	static int _py = INT_MIN;
	static int _w = 0;
	static int _h = 0;
	static unsigned int _bucket = 0xFFFFFFFFu;
	static float _bias = 0.0f;
	if (TacticalMap == NULL || w <= 0 || h <= 0) {
		return _bias;
	}
	int const px = TacticalMap->TacPixelX;
	int const py = TacticalMap->TacPixelY;
	unsigned int const bucket = static_cast<unsigned int>(std::max(0.0, RenderInterp::Game_Seconds() * 4.0));
	if (px == _px && py == _py && w == _w && h == _h && bucket == _bucket) {
		return _bias;
	}
	_px = px;
	_py = py;
	_w = w;
	_h = h;
	_bucket = bucket;

	float const zpx = Gpu_Light_ZPix();
	int samples[48];
	int count = 0;
	for (int gy = 0; gy < 6; gy++) {
		for (int gx = 0; gx < 8; gx++) {
			float const vx = (static_cast<float>(gx) + 0.5f) * static_cast<float>(w) / 8.0f;
			float const vg = (static_cast<float>(gy) + 0.5f) * static_cast<float>(h) / 6.0f;
			float const a = (vg + static_cast<float>(py)) * static_cast<float>(CELL_LEPTON) / 12.0f;
			float const b = (vx + static_cast<float>(px)) * static_cast<float>(CELL_LEPTON) / 24.0f;
			float const wx = (a + b) * 0.5f;
			float const wy = (a - b) * 0.5f;
			if (wx < 0.0f || wy < 0.0f) continue;
			int const cx = static_cast<int>(wx) / CELL_LEPTON;
			int const cy = static_cast<int>(wy) / CELL_LEPTON;
			Cell const c(cx, cy);
			if (!Map.Is_Valid(c)) continue;
			CellClass & cell = Map[c];
			if (cell.Cell_Building() != NULL) continue;
			int const sy = static_cast<int>(vg - static_cast<float>(cell.Height * LEVEL_LEPTON_H) * zpx);
			int const sx = static_cast<int>(vx);
			if (sy < 0 || sy >= h) continue;
			int stored = 0;
			if (!GpuTerrain_Ground_Depth(cx, cy, sx, sy, &stored)) continue;
			samples[count++] = stored - (0x8000 - static_cast<int>(vg));
		}
	}
	if (count >= 5) {
		std::nth_element(samples, samples + count / 2, samples + count);
		if (std::abs(samples[count / 2]) < 4096) {
			_bias = static_cast<float>(samples[count / 2]);
		}
	}
	return _bias;
}


static void Gpu_Light_Add_World(GpuWorldLight const & l, void const * owner)
{
	int const index = GpuLight_Add(GPU_LIGHT_WORLD, l);
	if (l.Kind != GPU_LIGHT_FLARE) {
		if (VfxDemo::RainSim || VfxDemo::WaterSim) VfxDemo::Record_Rain_Light(l.X, l.Y, l.Z, l.Reach, l.R, l.G, l.B, false);
		_GpuObjLights.push_back(l);
		_GpuObjOwners.push_back(owner);
		_GpuObjIndex.push_back(index);
		_GpuObjLightGrid.Built = false;
	}
}


/// <summary>
/// One ground glow of the gather below as a world light: the same point, reach (capped where
/// the glow capped its radius), colour and strength, culled where the glow was culled (radius
/// under 3 pixels, peak under 4 / 255) and well outside the view.
/// </summary>
static void Gpu_Light_Ground(Coord const & at, float reach, float red, float green, float blue, float strength, GpuGroundLightCtx const & ctx)
{
	if (TacticalMap == NULL) return;
	float const capped = (ctx.Pool && ctx.BeamW0 > 0.0f)
		? std::min(reach, 1600.0f)
		: std::min(reach, static_cast<float>(MAX_GLOW_RADIUS) * GPU_LIGHT_LEPTONS_PER_PX);
	int const radius = static_cast<int>(capped * (33.94f / static_cast<float>(CELL_LEPTON)) + 0.5f);
	if (radius < 3) return;
	float const s = std::clamp(strength, 0.0f, 1.0f);
	float const r = std::clamp(red, 0.0f, 1.0f) * s;
	float const g = std::clamp(green, 0.0f, 1.0f) * s;
	float const b = std::clamp(blue, 0.0f, 1.0f) * s;
	if (std::max({ r, g, b }) * 255.0f < 4.0f) return;

	GpuWorldLight l;
	l.X = static_cast<float>(at.X);
	l.Y = static_cast<float>(at.Y);
	l.Z = static_cast<float>(ctx.OnGround ? Map.Get_Height_GL(at) : at.Z) + (ctx.OnGround ? ctx.Lift : 0.0f);
	float const sx = (l.X - l.Y) * (24.0f / 256.0f) - static_cast<float>(TacticalMap->TacPixelX);
	float const sy = (l.X + l.Y) * (12.0f / 256.0f) - static_cast<float>(TacticalMap->TacPixelY) - l.Z * Gpu_Light_ZPix();
	float const margin = static_cast<float>(radius) + 256.0f;
	if (sx < -margin || sy < -margin || sx > static_cast<float>(TacticalRect.Width) + margin || sy > static_cast<float>(TacticalRect.Height) + margin) return;
	l.Reach = capped;
	l.R = r;
	l.G = g;
	l.B = b;
	l.Flags = GPU_LIGHT_SHADOW;		// Structures and high ground block it per pixel.
	l.Clear = ctx.Clear;
	if (ctx.Pool) {
		l.Kind = GPU_LIGHT_POOL;
		l.LampX = ctx.LampX;
		l.LampY = ctx.LampY;
		l.LampZ = ctx.LampZ;
		l.Cut = ctx.Cut;
		l.DirX = ctx.DirX;
		l.DirY = ctx.DirY;
		l.Slope = ctx.Slope;
		l.Start = ctx.Start;
		l.BeamW0 = ctx.BeamW0;
		l.BeamSpread = ctx.BeamSpread;
		l.BeamHalf = ctx.BeamHalf;
		if (ctx.BeamTight) {
			l.Flags |= GPU_LIGHT_POOL_TIGHT;
		}
		if (ctx.Wash) {
			l.Flags |= GPU_LIGHT_SOFT;
		}
	} else {
		l.Kind = GPU_LIGHT_POINT;
		l.KZ = GPU_LIGHT_POINT_KZ;
		l.ShadowZ = l.Z + ctx.ShadowLift;
		l.OwnRadius = ctx.OwnRadius;
		l.ShadowOff = ctx.ShadowOff;
		if (ctx.Wash) {
			l.Flags |= GPU_LIGHT_SOFT;
		}
	}
	Gpu_Light_Add_World(l, ctx.Owner);
}


/*
 * Where a type's headlamp is in the GPU world view (docs/gpu_lighting.md section 22), leptons from
 * the object centre: forward along its facing (or its turret's), side to its right (a pair: half the
 * spacing), height above the ground, and the turret pivot ahead of the centre.
 */
struct HeadlampPlace {
	float Fwd = 0.0f;
	float Side = 0.0f;
	float CenterSide = 0.0f;
	float Height = 90.0f;
	float Pivot = 0.0f;
	bool Pair = false;
	bool Turret = false;
	bool HasArtOverride = false;
};

static constexpr float HEADLAMP_SCALE_MAX = 3.0f;			// Pool distances grow with lamp height up to this many times.
static constexpr float HEADLAMP_START_PER_HEIGHT = 1.0f;	// The beam's lower edge meets level ground this far ahead per lepton of height.
static constexpr float HEADLAMP_START_MIN = 48.0f;			// The start's soft edge is 48 leptons either way: no light behind the lamp.
static constexpr float HEADLAMP_OFFSET_MAX = 1024.0f;		// HeadlightOffset values are held to four cells.

// Headlight beams (Options.HeadlightBeams, prototype): the vehicles that show one, its strength, shape and depth lift.
// Not a spotlight: a soft glow on the ground from the lamps out to the near pool (fs_worldfx.sc kind 7), wide, with no
// edge, so the pool has an origin at the vehicle. A pair of lamps shares one glow.
static char const * const HEADBEAM_TYPES[] = {
	"APC", "HVR", "BGGY", "TTNK",
	"PICK", "CAR", "WINI", "BUS", "TRUCKA", "TRUCKB",
	"TDJEEP", "TDM113", "MCV", "NMCV", "REPAIR",
	// Tokyo Blue-Zone 17-vehicle street fleet (soft ground headlight wash)
	"TKKBOX", "TKKOBV", "TKKTR", "TKSHOB", "TKAMBU", "TKKEI", "TKTAXI", "TKDELV", "TKCLNR",
	"TKMAIV", "TKSHTL", "TKSEDN", "TKHATC", "TKMPV", "TKCPEX", "TKCVAN", "TKCROS"
};
// The same vehicles throw a soft wash instead of two round pools (the Hover MLRS's looked like a pair of spotlight discs ahead
// of it): the pools are drawn in nearer, wider and dimmer, as smooth bells that run together from the nose, and the lamps'
// own glows on the ground are one dim soft glow at the middle of the nose.
static constexpr float HEADWASH_NEAR_DIST = 0.6f;			// Of the near pool's distance ahead of the lamp.
static constexpr float HEADWASH_FAR_DIST = 0.8f;			// Of the far pool's.
static constexpr float HEADWASH_REACH = 1.45f;				// Times each pool's reach.
static constexpr float HEADWASH_NEAR_GAIN = 0.55f;			// Times each pool's strength.
static constexpr float HEADWASH_FAR_GAIN = 0.5f;
static constexpr float HEADWASH_LAMP_REACH = 2.2f;			// The nose glow: times a lamp glow's reach,
static constexpr float HEADWASH_LAMP_GAIN = 0.35f;			// ... and its strength.


/// <summary>
/// The headlamp of a type, cached per type: the art scan (vehiclelamps_data.h), else a height from
/// the voxel model's bounds, then the art keys HeadlightOffset=forward,side,height and
/// HeadlightOnTurret=yes/no under the type's image or its ID (the ID wins). Render-only.
/// </summary>
static HeadlampPlace Headlamp_Place(TechnoTypeClass const * type, VehicleLightDef const & def, bool infantry)
{
	// A type's address can be reused by another type after a scenario change: the name confirms a hit.
	struct Entry {
		HeadlampPlace Place;
		std::string Name;
	};
	static std::unordered_map<void const *, Entry> _places;
	auto cached = _places.find(type);
	if (cached != _places.end() && _stricmp(cached->second.Name.c_str(), type->Name()) == 0) {
		return cached->second.Place;
	}
	HeadlampPlace p;
	p.Fwd = static_cast<float>(def.HeadFwd);
	p.Side = static_cast<float>(def.HeadHalf);
	p.Pair = (def.Flags & VLF_ONE_HEAD) == 0;
	p.Height = infantry ? 136.0f : 90.0f;
	bool scanned = false;
	for (VehicleLampDef const & d : VehicleLampDefs) {
		if (_stricmp(d.Name, type->Name()) == 0) {
			p.Fwd = static_cast<float>(d.Fwd);
			p.Side = static_cast<float>(d.Side);
			p.Height = infantry ? static_cast<float>(d.Height) * 0.92f : static_cast<float>(d.Height);
			p.Pivot = static_cast<float>(d.Pivot);
			p.Pair = (d.Flags & VLAMP_PAIR) != 0;
			p.Turret = (d.Flags & VLAMP_TURRET) != 0;
			scanned = true;
			break;
		}
	}
	if (_stricmp(type->Name(), "MMCH") == 0) {
		p.CenterSide = -19.0f;
	}
	if (!scanned && type->IsVoxel && type->Voxel.VoxLib != NULL && !type->Voxel.VoxLib->Load_Failed()) {
		VoxelLibrary * lib = type->Voxel.VoxLib;
		float top = 0.0f;
		for (unsigned int li = 0; li < lib->Get_Layer_Count(); li++) {
			VoxelLibrary::LayerInfoStruct const & info = lib->Get_Layer_Info(li, 0);
			for (int c = 0; c < VOXEL_BOUNDS_COUNT; c++) {
				top = std::max(top, info.BoxCorner[c].Z);
			}
		}
		if (top > 0.0f) {
			p.Height = std::max(24.0f, 0.6f * top * GPU_LIGHT_LEPTONS_PER_PX);	// One model unit is one view pixel across.
		}
	}
	char const * const sections[2] = { type->Graphic_Name(), type->Name() };
	for (char const * section : sections) {
		if (section == NULL || section[0] == '\0') continue;
		char buffer[64];
		if (ArtINI.Get_String(section, "HeadlightOffset", "", buffer, sizeof(buffer)) > 0) {
			float f = 0.0f, s = 0.0f, h = 0.0f;
			if (std::sscanf(buffer, "%f,%f,%f", &f, &s, &h) == 3 && std::isfinite(f) && std::isfinite(s) && std::isfinite(h)) {
				p.Fwd = std::clamp(f, -HEADLAMP_OFFSET_MAX, HEADLAMP_OFFSET_MAX);
				p.Side = std::clamp(s, -HEADLAMP_OFFSET_MAX, HEADLAMP_OFFSET_MAX);
				p.Height = std::clamp(h, 0.0f, HEADLAMP_OFFSET_MAX);
				p.HasArtOverride = true;
			}
		}
		if (ArtINI.Is_Present(section, "HeadlightOnTurret")) {
			p.Turret = ArtINI.Get_Bool(section, "HeadlightOnTurret", p.Turret);
			if (p.Turret && type->IsVoxel) {
				p.Pivot = static_cast<float>(type->TurretOffset);
			}
		}
	}
	p.Turret = p.Turret && type->IsTurretEquipped;
	_places[type] = Entry{ p, type->Name() };
	return p;
}


// Moves the lamp of a machine that is drawn as a 3D model to where that model has it (meshvehicle.h, LAMP_PLACES).
static void Put_On_Model(HeadlampPlace & lamp, GpuMeshPose::LampSpot const & spot)
{
	lamp.Fwd = spot.X * GPU_LIGHT_LEPTONS_PER_PX;
	lamp.Side = (spot.One ? -spot.Y : spot.Y) * GPU_LIGHT_LEPTONS_PER_PX;		// To the right for one, half the spacing for two.
	lamp.CenterSide = 0.0f;
	lamp.Height = spot.Z * GPU_LIGHT_LEPTONS_PER_PX;
	lamp.Pair = !spot.One;
	lamp.Turret = spot.OnTurret;
}


// The spot of a lamp that the model has where the voxel has it.
static GpuMeshPose::LampSpot Spot_Of(HeadlampPlace const & lamp)
{
	GpuMeshPose::LampSpot spot;
	spot.X = (lamp.Fwd + (lamp.Turret ? lamp.Pivot : 0.0f)) / GPU_LIGHT_LEPTONS_PER_PX;
	spot.Y = (lamp.Pair ? lamp.Side : -lamp.Side) / GPU_LIGHT_LEPTONS_PER_PX;
	spot.Z = lamp.Height / GPU_LIGHT_LEPTONS_PER_PX;
	spot.One = !lamp.Pair;
	spot.OnTurret = lamp.Turret;
	return(spot);
}


/// <summary>
/// True where the soft shroud lets the world show (not shrouded, not fogged, by the apparent rule it
/// draws by), so a light or glow reveals at the same edge as the ground and objects under it.
/// </summary>
static bool Gpu_Light_Seen(Coord const & at)
{
	return !Map.Is_Shrouded_Apparent(at) && !Map.Is_Fogged_Apparent(at);
}


static void Gpu_Aircraft_Nav_Pulse(int id, double game_s, float & wing_pulse, float & tail_strobe)
{
	double const phase = static_cast<double>(Cell_Hash(id, 0) & 255u) / 256.0 * 1.4;
	wing_pulse = 0.78f + 0.22f * static_cast<float>(std::sin(game_s * 2.4 + phase * 3.14159));
	double const cycle = std::fmod(std::max(0.0, game_s) + phase, 1.4);
	tail_strobe = (cycle < 0.16) ? (1.0f - static_cast<float>(std::abs(cycle - 0.08) / 0.08)) : 0.0f;
}


/// <summary>
/// One transient glow (muzzle, explosion, laser end, sonic wave, firestorm, laser fence) as a
/// FLASH light at its world point, keeping the glow itself for the pixels of units.
/// </summary>
static void Gpu_Light_Flash(Coord const & at, TacticalGlow const & g, bool shadow = true)
{
	GpuWorldLight l;
	l.Kind = GPU_LIGHT_POINT;
	l.X = static_cast<float>(at.X);
	l.Y = static_cast<float>(at.Y);
	l.Z = static_cast<float>(at.Z);
	l.Reach = static_cast<float>(g.Radius) * GPU_LIGHT_LEPTONS_PER_PX;
	l.R = static_cast<float>(g.Red) / 255.0f;
	l.G = static_cast<float>(g.Green) / 255.0f;
	l.B = static_cast<float>(g.Blue) / 255.0f;
	l.KZ = 1.0f;
	l.ScreenX = static_cast<float>(g.X - TacticalRect.X);
	l.ScreenY = static_cast<float>(g.Y - TacticalRect.Y);
	l.ScreenR = static_cast<float>(g.Radius);
	l.Flags = shadow ? GPU_LIGHT_SHADOW : 0;
	l.ShadowZ = l.Z + GpuLightLook::SHADOW_FLASH_LIFT;
	l.Clear = GpuLightLook::SHADOW_FLASH_CLEAR;
	GpuLight_Add(GPU_LIGHT_FLASH, l);
	if (VfxDemo::RainSim || VfxDemo::WaterSim) VfxDemo::Record_Rain_Light(l.X, l.Y, l.Z, l.Reach, l.R, l.G, l.B, true);
}


/// Do the light pass's lights stand for the terrain's lamps this frame (terrainlight.h)?
static bool Gpu_Night_Lamps(void)
{
	return(_GpuLights && Scen != NULL && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_NIGHT_LAMPS) == 0);
}


/// <summary>
/// The lamps and glowing plants of the terrain as lights of the night: a pool on the ground for each, under its head for a street lamp, which
/// also gets a small bloom there.
/// </summary>
static void Gpu_Light_Terrain_Lamps(void)
{
	using L = TerrainLight::NightLampLook;
	float const zpx = Gpu_Light_ZPix();
	float const night = static_cast<float>(IonStormClass::Night_Lamp_Level()) / static_cast<float>(TerrainLight::FULL_NIGHT) * Dev_Look(DEVLOOK_LIGHTS);
	if (!Gpu_Night_Lamps() || TacticalMap == NULL || night <= 0.0f || zpx <= 0.0f) return;

	struct TerrainLampMeta {
		TerrainTypeClass const * Type = NULL;
		int Revision = -1;
		bool IsSignal = false;
		bool Indicator = false;
		bool Arm = false;
		bool Mast = false;
		signed char WayX = 0;
		signed char WayY = 0;
	};
	static std::vector<TerrainLampMeta> _TerrainLampMeta;
	int const meta_rev = (TiberiumFlora::Revision() << 12) ^ IsometricTileTypeClass::LoadCount;
	float const view_w = static_cast<float>(TacticalRect.Width);
	float const view_h = static_cast<float>(TacticalRect.Height);

	auto const view_x = [](float x, float y) { return((x - y) * (24.0f / 256.0f) - static_cast<float>(TacticalMap->TacPixelX)); };
	auto const view_row = [](float x, float y) { return((x + y) * (12.0f / 256.0f) - static_cast<float>(TacticalMap->TacPixelY)); };
	for (int index = 0; index < LightSourceClass::Night_Terrain().Count(); index++) {
		TerrainClass * terrain = LightSourceClass::Night_Terrain()[index];
		if (!terrain->IsActive || terrain->IsInLimbo || terrain->Light_Source() == NULL || terrain->Class == NULL) continue;
		LightSourceClass const & rule = *terrain->Light_Source();
		if (!rule.IsGpu3DLight || rule.Intensity <= 0) continue;

		// Coarse viewport reject before Night_Lamp, type classification, flicker share, and traffic signal lookup.
		Coord const at = terrain->Center_Coord();
		float const x = static_cast<float>(at.X);
		float const y = static_cast<float>(at.Y);
		float const base_reach = (L::REACH + L::REACH_SHARE * static_cast<float>(rule.Visibility) / 256.0f) * static_cast<float>(CELL_LEPTON);
		float const coarse_margin = std::max(base_reach, 960.0f) * (33.94f / static_cast<float>(CELL_LEPTON)) + 96.0f;
		float const sx = view_x(x, y);
		float const sy = view_row(x, y) - static_cast<float>(at.Z) * zpx;
		if (sx < -coarse_margin || sy < -coarse_margin || sx > view_w + coarse_margin || sy > view_h + coarse_margin) continue;

		TerrainTypeClass const * const tt = terrain->Class;
		bool const is_signal = tt->Has_Traffic_Signal();
		int way_x = 0;
		int way_y = 0;
		bool indicator = false;
		bool arm = false;
		bool mast = false;
		int const hid = static_cast<int>(tt->HeapID);
		if (hid >= 0) {
			if (static_cast<size_t>(hid) >= _TerrainLampMeta.size()) {
				_TerrainLampMeta.resize(static_cast<size_t>(hid) + 1);
			}
			TerrainLampMeta & meta = _TerrainLampMeta[static_cast<size_t>(hid)];
			if (meta.Type != tt || meta.Revision != meta_rev || meta.IsSignal != is_signal) {
				int wx = 0;
				int wy = 0;
				bool const ind = is_signal && TrafficSignal::Pedestrian_Indicator(tt->Name());
				bool const has_arm = !ind && (TerrainLight::Lamp_Arm(tt->Name(), wx, wy)
					|| (is_signal && TrafficSignal::Signal_Arm(tt->Name(), wx, wy)));
				bool const has_mast = !has_arm && TerrainLight::Is_High_Mast_Flood(tt->Name());
				meta.Type = tt;
				meta.Revision = meta_rev;
				meta.IsSignal = is_signal;
				meta.Indicator = ind;
				meta.Arm = has_arm;
				meta.Mast = has_mast;
				meta.WayX = static_cast<signed char>(wx);
				meta.WayY = static_cast<signed char>(wy);
			}
			indicator = meta.Indicator;
			arm = meta.Arm;
			mast = meta.Mast;
			way_x = meta.WayX;
			way_y = meta.WayY;
		} else {
			indicator = is_signal && TrafficSignal::Pedestrian_Indicator(tt->Name());
			arm = !indicator && (TerrainLight::Lamp_Arm(tt->Name(), way_x, way_y)
				|| (is_signal && TrafficSignal::Signal_Arm(tt->Name(), way_x, way_y)));
			mast = !arm && TerrainLight::Is_High_Mast_Flood(tt->Name());
		}

		TerrainLight::NightLamp lamp = TerrainLight::Night_Lamp(rule.Visibility, rule.Intensity, rule.RedTint, rule.GreenTint, rule.BlueTint);
		Cell const cell = terrain->Get_Cell();
		float level = night * SpriteFx_Lamp_Share(*tt, int(cell.X), int(cell.Y));
		if (is_signal) {
			ShapeSet const * const shape = (ShapeSet const *)tt->Get_Image_Data();
			int const body_frames = shape != nullptr ? std::max(1, shape->Get_Count() / 2) : 1;
			int const sig_frame = tt->Traffic_Signal_Frame(cell, body_frames);
			float sr = 0.0f, sg = 0.0f, sb = 0.0f, sshare = 0.0f;
			TrafficSignal::Light_Tint(tt->TrafficSignalMode, sig_frame, sr, sg, sb, sshare);
			if (sshare <= 0.01f) continue;
			lamp.Red = sr;
			lamp.Green = sg;
			lamp.Blue = sb;
			level *= indicator ? 0.14f * sshare : sshare;
			if (indicator) lamp.Reach = std::min(lamp.Reach, 0.55f);
		}
		float const light = lamp.Strength * level * (arm ? L::STREET : mast ? L::MAST_GAIN : 1.0f);
		if (light * 255.0f < 4.0f) continue;
		float const reach = lamp.Reach * static_cast<float>(CELL_LEPTON);
		float const margin = (arm ? GpuMaterialLook::Lamp_Side_Reach(reach) : mast ? std::clamp(reach * L::MAST_REACH_SCALE, 480.0f, 960.0f) : reach) * (33.94f / static_cast<float>(CELL_LEPTON)) + 96.0f;
		if (sx < -margin || sy < -margin || sx > view_w + margin || sy > view_h + margin) continue;
		if (Map.Is_Shrouded_Apparent(at)) continue;

		float const out_x = static_cast<float>(way_x * CELL_LEPTON);
		float const out_y = static_cast<float>(way_y * CELL_LEPTON);
		float const foot = static_cast<float>(Map.Get_Height_GL(at));
		if (mast) {
			// High-mast directional floodlight bank (TKPFLG01, TKAFLG01): aimed forward-south (+X,+Y)/sqrt(2)
			// matching the 3D tilted luminaire headframe so behind-mast stays in shadow and objects cast directional relief.
			float const dir_x = 0.70710678f;
			float const dir_y = 0.70710678f;
			float const mast_z = foot + L::MAST_ROWS / zpx;
			float const beam_len = std::clamp(reach * L::MAST_REACH_SCALE, 480.0f, 960.0f);
			GpuWorldLight pool;
			pool.Kind = GPU_LIGHT_POOL;
			pool.Flags = GPU_LIGHT_SHADOW;
			pool.X = x + dir_x * (beam_len * 0.45f);
			pool.Y = y + dir_y * (beam_len * 0.45f);
			pool.Z = foot;
			pool.LampX = x;
			pool.LampY = y;
			pool.LampZ = mast_z;
			pool.DirX = dir_x;
			pool.DirY = dir_y;
			pool.Start = L::MAST_START;
			pool.Cut = beam_len;
			pool.Reach = beam_len;
			pool.BeamW0 = L::MAST_BEAM_W0;
			pool.BeamHalf = 0.0f;
			pool.BeamSpread = L::MAST_BEAM_SPREAD;
			pool.Slope = (mast_z - foot) / std::max(beam_len * 1.05f, 1.0f);
			pool.R = lamp.Red * light;
			pool.G = lamp.Green * light;
			pool.B = lamp.Blue * light;
			Gpu_Light_Add_World(pool, terrain);
		} else {
			GpuWorldLight pool;
			pool.Kind = GPU_LIGHT_POINT;
			pool.Flags = GPU_LIGHT_PANEL | (arm ? GPU_LIGHT_SHADOW : 0);
			pool.X = x + out_x * L::POOL_OUT;
			pool.Y = y + out_y * L::POOL_OUT;
			pool.Z = foot + (arm ? L::HEAD_ROWS : L::PLANT_ROWS) / zpx;
			pool.Reach = reach;
			pool.KZ = L::VERTICAL;
			pool.R = lamp.Red * light;
			pool.G = lamp.Green * light;
			pool.B = lamp.Blue * light;
			pool.ShadowZ = pool.Z;
			pool.Clear = L::CLEAR;
			pool.DirX = static_cast<float>(way_x);
			pool.DirY = static_cast<float>(way_y);
			Gpu_Light_Add_World(pool, terrain);
		}

		if (arm || mast) {
			float const head_rows = mast ? L::MAST_ROWS : L::HEAD_ROWS;
			float const fx = mast ? x : (x + out_x * L::HEAD_OUT);
			float const fy = mast ? y : (y + out_y * L::HEAD_OUT);
			float const flare_scale = mast ? L::MAST_BLOOM_SCALE : 1.0f;
			GpuWorldLight flare;
			flare.Kind = GPU_LIGHT_FLARE;
			flare.X = view_x(fx, fy);
			flare.Y = view_row(fx, fy) - foot * zpx - head_rows;
			// The front corner of its cell. An upright picture lies a third of a row nearer with every row up, and the head is part of one.
			flare.Z = view_row(x, y) + 12.0f + head_rows / 3.0f;
			flare.Reach = mast ? L::MAST_BLOOM_HALO : L::BLOOM_HALO;
			flare.R = lamp.Red * L::BLOOM_HALO_LIGHT * level * flare_scale;
			flare.G = lamp.Green * L::BLOOM_HALO_LIGHT * level * flare_scale;
			flare.B = lamp.Blue * L::BLOOM_HALO_LIGHT * level * flare_scale;
			Gpu_Light_Add_World(flare, NULL);
			flare.Reach = mast ? L::MAST_BLOOM_CORE : L::BLOOM_CORE;
			flare.R = (0.5f + 0.5f * lamp.Red) * L::BLOOM_CORE_LIGHT * level * flare_scale;
			flare.G = (0.5f + 0.5f * lamp.Green) * L::BLOOM_CORE_LIGHT * level * flare_scale;
			flare.B = (0.5f + 0.5f * lamp.Blue) * L::BLOOM_CORE_LIGHT * level * flare_scale;
			Gpu_Light_Add_World(flare, NULL);
		}
	}
}


/// <summary>
/// The shader's falloff (fs_worldlight.sc) at a world point, for the per-object light.
/// </summary>
static float Gpu_Light_Weight(GpuWorldLight const & l, float x, float y, float z)
{
	float const reach = std::max(l.Reach, 1.0f);
	float const dx = x - l.X;
	float const dy = y - l.Y;
	if (l.Kind == GPU_LIGHT_POINT && (l.Flags & GPU_LIGHT_DIFFUSE)) {
		// An alpha image's light (fs_worldlight.sc): at the point of its plane under the object's screen pixel, as the image lit it.
		float const up = 0.5f * (z - l.Z) * Gpu_Light_ZPix() * (256.0f / 12.0f);
		float const px = dx - up;
		float const py = dy - up;
		float const r = std::sqrt(px * px + py * py) / reach;
		return (r < 1.0f) ? AlphaLight::Diffuse_Profile(r, l.DiffuseRim, l.DiffuseEdge, l.DiffuseCone) : 0.0f;
	}
	if (l.Kind == GPU_LIGHT_POINT) {
		float const dz = (z - l.Z) * l.KZ;
		float const q = (dx * dx + dy * dy + dz * dz) / (reach * reach);
		float w = (q < 1.0f) ? (1.0f - q) * (1.0f - q) : 0.0f;
		if (l.Flags & GPU_LIGHT_PANEL) {
			// Matches fs_worldlight.sc Panel_Weight: diffused Gaussian-cubic falloff with smooth forward hood bias.
			if (q >= 1.0f) return 0.0f;
			float const dist = std::sqrt(dx * dx + dy * dy + dz * dz);
			float const uz = (dist > 1.0f) ? (-dz / dist) : 1.0f;
			float const dir_len = std::hypot(l.DirX, l.DirY);
			float lobe = 1.0f;
			if (dir_len > 0.5f) {
				float const ux = l.DirX / dir_len;
				float const uy = l.DirY / dir_len;
				float const fwd = (dx * ux + dy * uy) / std::sqrt(dx * dx + dy * dy + 96.0f * 96.0f);
				lobe = GpuLightLook::PANEL_BACK + (1.0f - GpuLightLook::PANEL_BACK) * (0.5f + 0.5f * fwd);
			}
			float const r = std::sqrt(q);
			float const t = 1.0f - std::clamp((r - 0.16f) / 0.84f, 0.0f, 1.0f);
			float const fall = t * t * (3.0f - 2.0f * t);
			float const inc = 0.55f + 0.45f * std::clamp(uz, 0.0f, 1.0f);
			return fall * inc * lobe;
		}
		if (w > 0.0f && (l.Flags & GPU_LIGHT_SOFT)) {
			float const r = 1.0f - std::sqrt(q);		// As fs_worldlight.sc Soft_Profile.
			w = r * r * (3.0f - 2.0f * r);
		}
		return w;
	}
	if (l.Kind == GPU_LIGHT_DISC) {
		// The lamp's cone as fs_worldlight.sc DISC: the object's own point is projected from the lamp onto the pool's plane; the foot share stays.
		float gx = dx;
		float gy = dy;
		float foot = l.Z;
		if (l.LampZ > l.Z + 32.0f) {
			Coord const at(static_cast<int>(x), static_cast<int>(y), 0);
			foot = static_cast<float>(Map.Get_Height_GL(at));
			CellClass const & cell = Map[at];
			if (cell.IsUnderBridge && !cell.IsBridgeDamaged) {
				int const bh = cell.Bridge_Height_Leptons(at);
				if (bh > 0 && z - foot >= static_cast<float>(bh)) {
					foot += static_cast<float>(bh);	// On the deck.
				}
			}
			if (z > l.LampZ - 16.0f || z < l.Z - 2.0f * (l.LampZ - l.Z)) return 0.0f;
			float const apex = std::max(l.ConeZ, l.LampZ);
			float const k = (apex - l.Z) / (apex - z);
			gx = l.LampX + (x - l.LampX) * k - l.X;
			gy = l.LampY + (y - l.LampY) * k - l.Y;
		}
		float const dd = std::sqrt(gx * gx + gy * gy) / reach;
		if (dd >= 1.0f) return 0.0f;
		float const inner = std::clamp(l.KZ, 0.0f, 0.99f);
		float const r = (dd <= inner) ? 1.0f : 1.0f - (dd - inner) / (1.0f - inner);
		return r * r * (3.0f - 2.0f * r) * (1.0f - Gpu_Light_Smooth(16.0f, 56.0f, z - foot));
	}
	if (l.Kind == GPU_LIGHT_POOL) {
		float const rel_x = x - l.LampX;
		float const rel_y = y - l.LampY;
		float const along = rel_x * l.DirX + rel_y * l.DirY;
		if (l.BeamW0 > 0.0f) {
			float const perp_s = rel_x * l.DirY - rel_y * l.DirX;
			float const spread = std::max(l.BeamSpread, 0.05f);
			float const max_w = ((l.BeamHalf > 2.0f) ? (l.BeamHalf + std::max(l.BeamW0 * 0.62f, 16.0f)) : l.BeamW0) + spread * std::max(along, 0.0f);
			if (along <= l.Start - 48.0f || along >= reach || std::fabs(perp_s) >= max_w) return 0.0f;
			float const onset = Gpu_Light_Smooth(l.Start - 36.0f, l.Start + 56.0f, along);
			float const start0 = std::max(l.Start, 0.0f);
			float const u = std::clamp((along - start0) / std::max(reach - start0, 1.0f), 0.0f, 1.0f);
			float const len_fall = (1.0f - u) * (1.0f - u) * (1.0f + 0.45f * u);
			float const lat_w = HeadlightLook::Dual_Lobe_Weight(perp_s, std::max(l.BeamW0, 8.0f), l.BeamHalf, spread, along, (l.Flags & GPU_LIGHT_POOL_TIGHT) != 0);
			float w = onset * len_fall * lat_w;
			w *= 1.0f - Gpu_Light_Smooth(l.Cut, l.Cut + 64.0f, along);
			float const beam = l.LampZ - l.Slope * std::max(along, 0.0f);
			w *= 1.0f - std::clamp((z - beam - 90.0f) / 140.0f, 0.0f, 1.0f);
			return w;
		}
		float const q = (dx * dx + dy * dy) / (reach * reach);
		if (q >= 1.0f) return 0.0f;
		float w = (1.0f - q) * (1.0f - q);
		if (l.Flags & GPU_LIGHT_SOFT) {
			float const r = 1.0f - std::sqrt(q);		// As fs_worldlight.sc POOL with GPU_LIGHT_SOFT.
			w = r * r * (3.0f - 2.0f * r);
		}
		w *= Gpu_Light_Smooth(l.Start - 48.0f, l.Start + 48.0f, along);
		w *= 1.0f - Gpu_Light_Smooth(l.Cut, l.Cut + 64.0f, along);
		float const beam = l.LampZ - l.Slope * std::max(along, 0.0f);
		w *= 1.0f - std::clamp((z - beam - 100.0f) / 150.0f, 0.0f, 1.0f);
		return w;
	}
	return 0.0f;
}


/*
 * A structure type's body box for the tower beams (gpulight.h GpuLight_Add_Building, docs/gpu_lighting.md section
 * 26), from frame 0 of its art: the foundation cells whose centre shows the bib and not the body are flat pads; the
 * box is the other cells' bounding rectangle, as high as the least box whose outline holds every body pixel in its
 * columns. Its roof per screen column (Roof, GpuLightLook ROOF_*) puts each column's top pixel on the box's back edge.
 * Cached per type and art (a theatre change reloads the art).
 */
struct GpuLightBodyBox
{
	ShapeSet const * Body = NULL;
	ShapeSet const * Bib = NULL;
	int Width = 0;
	int Height = 0;
	int X0 = 0, Y0 = 0, X1 = 0, Y1 = 0;		// Body cells from the foundation's corner, x1 / y1 exclusive.
	int Tall = 0;							// Leptons; 0 when the art could not be read.
	std::vector<uint8_t> Pad;				// Width x Height, row-major: 1 on a flat pad cell.
	std::vector<float> CellOcc;				// Width x Height, row-major: [0, 1] silhouette coverage scale for s_wlOcc.
	std::vector<float> Roof;				// Leptons above the base, one per column of frame 0 from RoofX.
	std::vector<float> Steps;				// The same before the blur: narrow plateaus opened away, steps kept (collapsesurf.h).
	int RoofX = 0;							// Canvas pixels from the canvas centre to the first column's left edge.
};

static GpuLightBodyBox const & Gpu_Light_Body_Box(BuildingClass const & building)
{
	BuildingTypeClass const * type = building.Class;
	static std::unordered_map<BuildingTypeClass const *, GpuLightBodyBox> _boxes;
	static GpuLightBodyBox _foundry_box;
	auto const * foundry = FoundryArt::Select(building);
	ShapeSet const * body = foundry != nullptr ? foundry->Body : static_cast<ShapeSet const *>(type->Get_Image_Data());
	ShapeSet const * bib = foundry != nullptr ? foundry->Apron : type->BibShape;
	int const w = std::clamp(type->Width(), 1, 16);
	int const h = std::clamp(type->Height(), 1, 16);
	GpuLightBodyBox & box = foundry != nullptr ? _foundry_box : _boxes[type];
	if (box.Width == w && box.Height == h && box.Body == body && box.Bib == bib) {
		return box;
	}
	box = GpuLightBodyBox();
	box.Body = body;
	box.Bib = bib;
	box.Width = w;
	box.Height = h;
	box.X1 = w;
	box.Y1 = h;
	box.Pad.assign(size_t(w) * size_t(h), 0);
	box.CellOcc.assign(size_t(w) * size_t(h), type->IsFlat ? 0.0f : 1.0f);
	StructureMask const * mb = (body != NULL) ? Structure_Frame_Mask(body, 0) : NULL;
	if (mb == NULL) {
		return box;
	}
	// Canvas centre on the foundation's top corner (Render_Coord): a ground point (X, Y) leptons from it is drawn
	// (X - Y) x 24/256 right and (X + Y) x 12/256 down.
	auto opaque = [](StructureMask const * m, float px, float py) {
		int const x = static_cast<int>(std::floor(px - static_cast<float>(m->X)));
		int const y = static_cast<int>(std::floor(py - static_cast<float>(m->Y)));
		return x >= 0 && y >= 0 && x < m->Width && y < m->Height && m->Opaque[size_t(y) * size_t(m->Width) + size_t(x)] != 0;
	};
	StructureMask const * mp = (bib != NULL) ? Structure_Frame_Mask(bib, 0) : NULL;
	int pads = 0;
	if (mp != NULL) {
		for (int cy = 0; cy < h; cy++) {
			for (int cx = 0; cx < w; cx++) {
				float const gx = static_cast<float>(cx * CELL_LEPTON + CELL_LEPTON / 2);
				float const gy = static_cast<float>(cy * CELL_LEPTON + CELL_LEPTON / 2);
				float const sx = (gx - gy) * (24.0f / 256.0f);
				float const sy = (gx + gy) * (12.0f / 256.0f);
				if (opaque(mp, sx, sy) && !opaque(mb, sx, sy)) {
					box.Pad[size_t(cy) * size_t(w) + size_t(cx)] = 1;
					pads++;
				}
			}
		}
	}
	if (pads > 0 && pads < w * h) {
		box.X0 = w;
		box.Y0 = h;
		box.X1 = 0;
		box.Y1 = 0;
		for (int cy = 0; cy < h; cy++) {
			for (int cx = 0; cx < w; cx++) {
				if (box.Pad[size_t(cy) * size_t(w) + size_t(cx)] == 0) {
					box.X0 = std::min(box.X0, cx);
					box.Y0 = std::min(box.Y0, cy);
					box.X1 = std::max(box.X1, cx + 1);
					box.Y1 = std::max(box.Y1, cy + 1);
				}
			}
		}
	} else {
		std::fill(box.Pad.begin(), box.Pad.end(), uint8_t(0));
	}
	// Per-cell ground-diamond silhouette coverage for s_wlOcc so open flat pads (GADEPT, bib cells) and empty corners
	// outside circular/non-box structures (e.g. NASTLH) do not stamp solid 200-lepton walls.
	for (int cy = 0; cy < h; cy++) {
		for (int cx = 0; cx < w; cx++) {
			size_t const ci = size_t(cy) * size_t(w) + size_t(cx);
			if (type->IsFlat || box.Pad[ci] != 0) {
				box.CellOcc[ci] = 0.0f;
				continue;
			}
			int hits = 0;
			for (int sy_i = 0; sy_i < 5; sy_i++) {
				float const v = (static_cast<float>(sy_i) + 0.5f) / 5.0f;
				for (int sx_i = 0; sx_i < 5; sx_i++) {
					float const u = (static_cast<float>(sx_i) + 0.5f) / 5.0f;
					float const gx = (static_cast<float>(cx) + u) * static_cast<float>(CELL_LEPTON);
					float const gy = (static_cast<float>(cy) + v) * static_cast<float>(CELL_LEPTON);
					float const px = (gx - gy) * (24.0f / 256.0f);
					float const py = (gx + gy) * (12.0f / 256.0f);
					if (opaque(mb, px, py)) {
						hits++;
					}
				}
			}
			float const cover = static_cast<float>(hits) / 25.0f;
			box.CellOcc[ci] = std::clamp((cover - 0.25f) / 0.45f, 0.0f, 1.0f);
		}
	}
	// Along a pixel's view ray X - Y is fixed by its column and X + Y grows 256/12 per row of height.
	float const zpx = Gpu_Light_ZPix();
	float const ux0 = static_cast<float>(box.X0 * CELL_LEPTON);
	float const ux1 = static_cast<float>(box.X1 * CELL_LEPTON);
	float const vy0 = static_cast<float>(box.Y0 * CELL_LEPTON);
	float const vy1 = static_cast<float>(box.Y1 * CELL_LEPTON);
	float tall = 0.0f;
	for (int j = 0; j < mb->Height; j++) {
		for (int i = 0; i < mb->Width; i++) {
			if (mb->Opaque[size_t(j) * size_t(mb->Width) + size_t(i)] == 0) continue;
			float const dx = static_cast<float>(mb->X + i) + 0.5f;
			float const dy = static_cast<float>(mb->Y + j) + 0.5f;
			float const b = dx * (256.0f / 24.0f);
			float const lo = std::max(2.0f * ux0 - b, 2.0f * vy0 + b);
			float const hi = std::min(2.0f * ux1 - b, 2.0f * vy1 + b);
			if (lo > hi || dy * (256.0f / 12.0f) > hi) continue;		// Beside the box, or in front of its foot.
			tall = std::max(tall, (lo * (12.0f / 256.0f) - dy) / zpx);
		}
	}
	box.Tall = std::clamp(static_cast<int>(std::ceil(tall)), 50, 2000);

	// The same fit per column, then narrow plateaus opened away and the rest blurred, so the roof has no steps.
	int const n = mb->Width;
	std::vector<float> raw(size_t(n), 0.0f);
	for (int i = 0; i < n; i++) {
		float const b = (static_cast<float>(mb->X + i) + 0.5f) * (256.0f / 24.0f);
		float const lo = std::max(2.0f * ux0 - b, 2.0f * vy0 + b);
		float const hi = std::min(2.0f * ux1 - b, 2.0f * vy1 + b);
		if (lo > hi) continue;
		float t = 0.0f;
		for (int j = 0; j < mb->Height; j++) {
			if (mb->Opaque[size_t(j) * size_t(mb->Width) + size_t(i)] == 0) continue;
			float const dy = static_cast<float>(mb->Y + j) + 0.5f;
			if (dy * (256.0f / 12.0f) > hi) continue;
			t = std::max(t, (lo * (12.0f / 256.0f) - dy) / zpx);
		}
		raw[size_t(i)] = std::clamp(t, 0.0f, static_cast<float>(box.Tall));
	}
	auto window = [n](std::vector<float> const & v, int i, int k, bool most) {
		float r = v[size_t(i)];
		for (int d = std::max(i - k, 0); d <= std::min(i + k, n - 1); d++) {
			r = most ? std::max(r, v[size_t(d)]) : std::min(r, v[size_t(d)]);
		}
		return r;
	};
	int const ks = GpuLightLook::ROOF_SPIKE_COLS / 2;
	std::vector<float> low(static_cast<size_t>(n));
	for (int i = 0; i < n; i++) low[size_t(i)] = window(raw, i, ks, false);
	std::vector<float> opened(static_cast<size_t>(n));
	for (int i = 0; i < n; i++) opened[size_t(i)] = window(low, i, ks, true);
	int const kb = GpuLightLook::ROOF_BLUR_COLS / 2;
	box.Roof.assign(size_t(n), 0.0f);
	for (int i = 0; i < n; i++) {
		float acc = 0.0f;
		float sum = 0.0f;
		for (int d = -kb; d <= kb; d++) {
			float const wt = static_cast<float>(kb + 1 - std::abs(d));
			acc += wt * opened[size_t(std::clamp(i + d, 0, n - 1))];
			sum += wt;
		}
		box.Roof[size_t(i)] = std::max(acc / sum, GpuLightLook::ROOF_FLOOR);
	}
	box.Steps = opened;
	box.RoofX = mb->X;
	return box;
}


/// <summary>
/// The body box above for a destroyed structure breaking by its surfaces (collapsefx.cpp, collapsesurf.h): body cells
/// in leptons from the foundation's top corner, the pixels a lepton of height rises, and the blocks of like roof
/// height. Presentation only; game thread. False when the art could not be read.
/// </summary>
bool Collapse_Body_Box(BuildingClass const & building, CollapseSurf::Box & out)
{
	if (building.Class == NULL) {
		return false;
	}
	GpuLightBodyBox const & box = Gpu_Light_Body_Box(building);
	if (box.Tall <= 0 || box.X1 <= box.X0 || box.Y1 <= box.Y0) {
		return false;
	}
	out.X0 = static_cast<float>(box.X0 * CELL_LEPTON);
	out.Y0 = static_cast<float>(box.Y0 * CELL_LEPTON);
	out.X1 = static_cast<float>(box.X1 * CELL_LEPTON);
	out.Y1 = static_cast<float>(box.Y1 * CELL_LEPTON);
	out.Zpx = Gpu_Light_ZPix();
	CollapseSurf::Segment(box.Steps.empty() ? nullptr : box.Steps.data(), static_cast<int>(box.Steps.size()), box.RoofX, static_cast<float>(box.Tall), out);
	return true;
}


/// <summary>
/// Simple occlusion for the per-object light: a visible structure other than the light's own
/// standing on the line from the light to the object (sampled at a quarter, half and three
/// quarters of the way) keeps that light off it. Read-only map queries. With pads_open (tower
/// pools), a flat pad cell (Gpu_Light_Body_Box) blocks nothing.
/// </summary>
static bool Gpu_Light_Blocked(float lx, float ly, float x, float y, void const * owner, bool pads_open = false)
{
	for (int k = 1; k <= 3; k++) {
		float const f = static_cast<float>(k) * 0.25f;
		Coord const p(static_cast<int>(lx + (x - lx) * f), static_cast<int>(ly + (y - ly) * f), 0);
		if (p.X < 0 || p.Y < 0) continue;
		Cell const c = p.As_Cell();
		if (!Map.Is_Valid(c)) continue;
		BuildingClass const * b = Map[c].Cell_Building();
		if (b == NULL || static_cast<void const *>(b) == owner || b->IsInLimbo || b->Class == NULL || b->Class->IsInvisibleInGame) continue;
		if (Map.Is_Fogged_Apparent(p) || Map.Is_Shrouded_Apparent(p)) continue;
		if (pads_open && !b->Class->IsWall) {
			GpuLightBodyBox const & box = Gpu_Light_Body_Box(*b);
			Coord const corner = b->Render_Coord();
			int const px = c.X - corner.X / CELL_LEPTON;
			int const py = c.Y - corner.Y / CELL_LEPTON;
			if (px >= 0 && py >= 0 && px < box.Width && py < box.Height && box.Pad[size_t(py) * size_t(box.Width) + size_t(px)] != 0) continue;
		}
		return true;
	}
	return false;
}


/*
 * Shadows from lights (light pass only): the occluder height map (gpulight.h GPU_LIGHT_OCC_*),
 * one value per map cell, kept here from render-only reads of the map.
 *  - Ground: the cell's height (Height x LEVEL_LEPTON_H). The whole map is read on the first
 *    frame of a match or of a loaded game; after that GPU_LIGHT_OCC_ROWS rows
 *    a frame (the whole map in 64 frames) are refreshed, and a cell under shroud keeps the height
 *    it had, so a change out of sight does not show.
 *  - Mountains (rockrise.h): the rock of a block's cell raises it like a structure, in the first map and the towers'
 *    copy. The ground map keeps the cell's own height; the sun shadow has a map of its own that holds the rock too
 *    (GpuTerrain_Sun_Relief).
 *  - Structures: each one that is drawn and visible (not in limbo, not cloaked or cloaking, not
 *    under shroud or fog) raises its foundation cells to its top: ground + 200 x art Height=
 *    (the height BuildingTypeClass uses for its own 3D size), walls 120. Last frame's raised cells
 *    are put back first, so a sold, destroyed, cloaked or fogged structure stops casting.
 *  - The tower beams' copy (GpuLight_Tower_Occluders) raises only a structure's body cells, to the
 *    height of its art (Gpu_Light_Body_Box); its flat pad cells stay ground.
 *  - Low walls (GpuLight_Low_Occluders): the height of the wall overlay (sandbags, concrete, Nod wall) or wall-like
 *    structure (Firestorm plate, laser fence section) on the cell, from its art; refreshed with the ground rows and
 *    the structures. A tower beam places such a wall's pixels on its cell's box by it (fs_worldlight.sc u_wlLow).
 * Only the cells whose value changed are marked for upload (gpulight.cpp, one rectangle).
 */
static int const GPU_LIGHT_OCC_ROWS = 8;


/*
 * How high a wall section's art stands above its cell (leptons). Its frames are drawn with the cell's centre at
 * centre_row of the canvas; the tallest one reaches its top row over the cell's far edge, six rows above the centre.
 * Kept per slot (an overlay type's number, a structure type's from WALL_SLOT_STRUCTURES) and measured again when the
 * slot's art is another: types are made again for each scenario.
 */
static int const WALL_SLOT_STRUCTURES = 1024;

static int Gpu_Light_Wall_Art_Height(int slot, ShapeSet const * shape, int centre_row,
	char const * meta_name = nullptr, char const * meta_fallback = nullptr)
{
	struct Measured {
		ShapeSet const * Art = NULL;
		bool FromMeta = false;
		int Leptons = 0;
	};
	static std::vector<Measured> _measured;
	if (slot < 0 || slot >= 8192) return 96;
	if (static_cast<size_t>(slot) >= _measured.size()) _measured.resize(static_cast<size_t>(slot) + 1);
	Measured & kept = _measured[static_cast<size_t>(slot)];
	if (shape != NULL && kept.Art == shape) return kept.Leptons;
	if (shape == NULL && kept.FromMeta) return kept.Leptons;
	int top = -1;
	bool from_meta = false;
	if (shape != NULL) {
		int const count = std::max(shape->Get_Count() / 2, 1);		// The second half are the shadows.
		for (int i = 0; i < count; i++) {
			Rect const r = shape->Get_Rect(i);
			if (r.Width > 0 && r.Height > 0 && (top < 0 || r.Y < top)) top = r.Y;
		}
	} else if (ShpMeta::Entry const * const meta = ShpMeta::Find_Loaded(meta_name, meta_fallback)) {
		top = meta->HalfTopY;
		from_meta = true;
	} else {
		return 96;
	}
	int const rows = LightGrow::Wall_Rows(centre_row, top, ISO_TILE_PIXEL_H / 4, 3, 24, 11);
	int const leptons = std::min(static_cast<int>(static_cast<float>(rows) / Gpu_Light_ZPix() + 0.5f), static_cast<int>(GpuLightLook::LOW_WALL_MAX));
	kept.Art = shape;
	kept.FromMeta = from_meta;
	kept.Leptons = leptons;
	return leptons;
}

static unsigned _OccluderGeneration = 0;		// Bumped by each new Tactical (a new match or a load): the occluders are read whole again.

static void Gpu_Light_Update_Occluders(void)
{
	FrameProf::Scope prof_occ(FrameProf::S_Light_Occ);
	static std::vector<uint16_t> _ground;
	static std::vector<uint16_t> _rock;				// The ground with the mountains' rock on it, marked on their cells (RockRise::Marked).
	static std::vector<uint16_t> _want;
	static std::vector<uint16_t> _want_tower;		// The tower beams' copy (GpuLight_Tower_Occluders).
	static std::vector<uint16_t> _low;				// Wall overlays (GpuLight_Low_Occluders), kept with the ground rows.
	static std::vector<uint16_t> _want_low;			// ... and with this frame's wall-like structures.
	static std::vector<int> _stamped;
	static std::vector<int> _stamped_next;
	static std::vector<int> _bridge_cells;			// Cells an elevated span covers or covered (the sun shadow's decks), and the deck top last given for each.
	static std::vector<int> _bridge_top;
	static std::vector<uint8_t> _bridge_known;
	static int _row = 0;
	static long _last_frame = -1;
	static ScenarioClass const * _last_scen = NULL;
	static Rect _last_map_rect;
	static unsigned _last_generation = 0;
	GpuField_Follow_Map();
	int const W = GPU_LIGHT_OCC_W;
	int const H = GPU_LIGHT_OCC_H;
	bool const resized = _ground.size() != size_t(W) * size_t(H);		// The first frame, or a map that needs another side.
	uint16_t * occ = GpuLight_Occluders();
	uint16_t * occ_tower = GpuLight_Tower_Occluders();
	uint16_t * occ_ground = GpuLight_Ground_Occluders();
	uint16_t * occ_low = GpuLight_Low_Occluders();
	uint16_t * sun_relief = GpuTerrain_Sun_Relief();
	if (occ == NULL || occ_tower == NULL || occ_ground == NULL || occ_low == NULL || sun_relief == NULL) return;

	bool const bridge_edit = GpuTerrain_Pop_Bridge_Edit();
	bool const full = resized || static_cast<long>(Frame) < _last_frame || Scen != _last_scen || Map.MapRect != _last_map_rect
		|| _OccluderGeneration != _last_generation || bridge_edit;
	if (full && Viewdiag_Occluder_Log()) {
		DebugString("[OCCLUDER] frame=%d full scan: first=%d frame_back=%d scenario=%d map_rect=%d generation=%d\n", (int)Frame, resized ? 1 : 0,
			static_cast<long>(Frame) < _last_frame ? 1 : 0, Scen != _last_scen ? 1 : 0, Map.MapRect != _last_map_rect ? 1 : 0, _OccluderGeneration != _last_generation ? 1 : 0);
	}
	_last_generation = _OccluderGeneration;
	_last_frame = static_cast<long>(Frame);
	_last_scen = Scen;
	_last_map_rect = Map.MapRect;
	if (resized) {
		_row = 0;
		_ground.assign(size_t(W) * size_t(H), 0);
		_rock.assign(size_t(W) * size_t(H), 0);
		_want.assign(occ, occ + size_t(W) * size_t(H));
		_want_tower.assign(occ_tower, occ_tower + size_t(W) * size_t(H));
		_low.assign(size_t(W) * size_t(H), 0);
		_want_low.assign(size_t(W) * size_t(H), 0);
	}
	if (full) {
		_stamped.clear();
		_bridge_cells.clear();
		_bridge_top.clear();
		_bridge_known.assign(size_t(W) * size_t(H), 0);
		GpuTerrain_Sun_Decks_Reset();
	}

	int dx0 = W, dy0 = H, dx1 = 0, dy1 = 0;
	int gx0 = W, gy0 = H, gx1 = 0, gy1 = 0;		// Cells whose ground or rock height changed (the sun shadow's fine map follows them).
	auto sync = [&](int idx) {
		if (sun_relief[idx] != _rock[idx]) {
			sun_relief[idx] = _rock[idx];
			int const x = idx % W;
			int const y = idx / W;
			gx0 = std::min(gx0, x);
			gy0 = std::min(gy0, y);
			gx1 = std::max(gx1, x + 1);
			gy1 = std::max(gy1, y + 1);
		}
		if (occ[idx] != _want[idx] || occ_tower[idx] != _want_tower[idx] || occ_ground[idx] != _ground[idx] || occ_low[idx] != _want_low[idx]) {
			occ[idx] = _want[idx];
			occ_tower[idx] = _want_tower[idx];
			occ_ground[idx] = _ground[idx];
			occ_low[idx] = _want_low[idx];
			int const x = idx % W;
			int const y = idx / W;
			dx0 = std::min(dx0, x);
			dy0 = std::min(dy0, y);
			dx1 = std::max(dx1, x + 1);
			dy1 = std::max(dy1, y + 1);
		}
	};
	auto encode = [](int leptons) {
		return static_cast<uint16_t>(std::clamp(static_cast<int>(static_cast<float>(leptons) * GPU_LIGHT_OCC_SCALE), 0, 65535));
	};

	bool const rises = RockRise_Any() && (Viewdiag_Effects_Off() & VIEWDIAG_OFF_MOUNTAIN_RISE) == 0;

	// Ground rows. The map outside the playable area is drawn under the soft edge's shroud and keeps its height, so it is lit like the ground beside it.
	MapBounds::SoftEdge soft_edge;
	bool const soft = ShroudFX_Soft_Edge(soft_edge);
	auto scan_ground_row = [&](int y) {
		for (int x = 0; x < W; x++) {
			int const idx = y * W + x;
			uint16_t g = 0;
			uint16_t rock = 0;
			uint16_t low = 0;
			Cell const c(x, y);
			if (Map.Is_Valid(c)) {
				CellClass const & cell = Map[c];
				if ((cell.IsUnderBridge || cell.WasUnderBridge || Suspension::Is_Sun_Deck_Cell(c)) && _bridge_known[size_t(idx)] == 0) {
					_bridge_known[size_t(idx)] = 1;
					_bridge_cells.push_back(idx);
					_bridge_top.push_back(0);
				}
				bool const outside = soft && Map.In_Radar(c) && !Map.In_Local_Radar(c, false) && !Map.In_Local_Radar(c, true);
				if (Map.In_Radar(c)) {
					if (!full && !outside && Map.Is_Shrouded_Apparent(cell.Cell_Coord())) {
						g = _ground[size_t(idx)];
						rock = _rock[size_t(idx)];
					} else {
						g = encode(cell.Ramp > 0 ? cell.Get_Height() : static_cast<int>(cell.Height) * LEVEL_LEPTON_H);
						int const rise = rises ? RockRise_Level(cell) : RockRise::NONE;
						rock = (rise == RockRise::NONE) ? g : RockRise::Marked(encode(rise * LEVEL_LEPTON_H));
					}
					if (!full && g != _ground[size_t(idx)] && Viewdiag_Occluder_Log()) {
						DebugString("[OCCLUDER] frame=%d cell %d,%d level %d sent: outside=%d shrouded=%d\n", (int)Frame, x, y, (int)cell.Height, outside ? 1 : 0, Map.Is_Shrouded_Apparent(cell.Cell_Coord()) ? 1 : 0);
					}
				}
				if ((outside || !Map.Is_Shrouded_Apparent(cell.Cell_Coord()))
					&& cell.Overlay != OVERLAY_NONE && OverlayTypes[cell.Overlay]->IsWall) {
					OverlayTypeClass const * const wtype = OverlayTypes[cell.Overlay];
					ShapeSet const * const wall_art = static_cast<ShapeSet const *>(wtype->Get_Image_Data());
					char meta_name[MAX_PATH] = {};
					char meta_fb[MAX_PATH] = {};
					int half_h = 24;
					if (wall_art != NULL) {
						half_h = wall_art->Get_Height() / 2;
					} else if (Scen != NULL) {
						_makepath(meta_name, NULL, NULL, wtype->Graphic_Name(), ".SHP");
						if (ShpMeta::Entry const * const meta = ShpMeta::Find_Loaded(meta_name, meta_fb)) {
							half_h = meta->H / 2;
						}
					}
					int const centre_row = half_h - Overlay_Draw_Offset(cell.Overlay).Y;
					low = encode(Gpu_Light_Wall_Art_Height(static_cast<int>(cell.Overlay), wall_art, centre_row, meta_name, meta_fb));
				}
			}
			_ground[size_t(idx)] = g;
			_rock[size_t(idx)] = rock;
			_want[size_t(idx)] = RockRise::Unmarked(rock);
			_want_tower[size_t(idx)] = RockRise::Unmarked(rock);
			_low[size_t(idx)] = low;
			_want_low[size_t(idx)] = low;
		}
	};
	int const rows = full ? H : GPU_LIGHT_OCC_ROWS;
	for (int r = 0; r < rows; r++) {
		int const y = full ? r : (_row + r) % H;
		scan_ground_row(y);
	}
	int dirty_y0 = 0;
	int dirty_y1 = -1;
	bool const have_dirty_rows = GpuTerrain_Pop_Occ_Dirty_Rows(dirty_y0, dirty_y1);
	if (!full && have_dirty_rows) {
		dirty_y0 = std::clamp(dirty_y0, 0, H - 1);
		dirty_y1 = std::clamp(dirty_y1, 0, H - 1);
		for (int y = dirty_y0; y <= dirty_y1; ++y) {
			scan_ground_row(y);
		}
	}
	if (!full) {
		_row = (_row + GPU_LIGHT_OCC_ROWS) % H;
	}

	// Last frame's raised cells back to the ground, then this frame's structures.
	for (int idx : _stamped) {
		_want[size_t(idx)] = RockRise::Unmarked(_rock[size_t(idx)]);
		_want_tower[size_t(idx)] = RockRise::Unmarked(_rock[size_t(idx)]);
		_want_low[size_t(idx)] = _low[size_t(idx)];
	}
	_stamped_next.clear();
	for (int bi = 0; bi < Buildings.Count(); bi++) {
		BuildingClass * b = Buildings[bi];		// Read only.
		if (b == NULL || b->IsInLimbo || !b->IsActive || b->Class == NULL || b->Class->IsInvisibleInGame) continue;
		if (b->Cloak != UNCLOAKED) continue;
		if (Vehicle3D::Stands_In(*b) || Building3D::Stands_In(*b)) continue;		// A 3D model casts its own shadow.
		/*
		 * A structure the player is not shown (an enemy one inside a stealth field, an invisible
		 * type: VISUAL_HIDDEN, as the draw tests) casts nothing and darkens nothing (2026-11-15,
		 * docs/gpu_material_maps.md 5a: the ambient darkening reads this map; before, its light
		 * shadows could already outline such a structure).
		 */
		if (MainWindow && !Debug_Map && b->Visual_Character() == VISUAL_HIDDEN) continue;
		Coord const center = b->Center_Coord();
		if (Map.Is_Shrouded_Apparent(center) || Map.Is_Fogged_Apparent(center)) continue;
		Coord const corner = b->Render_Coord();
		if (corner.X < 0 || corner.Y < 0) continue;
		int const cx0 = corner.X / CELL_LEPTON;
		int const cy0 = corner.Y / CELL_LEPTON;
		int const cw = std::clamp(b->Class->Width(), 1, 16);
		int const ch = std::clamp(b->Class->Height(), 1, 16);
		Cell const cc = center.As_Cell();
		int const base = Map.Is_Valid(cc) ? static_cast<int>(Map[cc].Height) * LEVEL_LEPTON_H : 0;
		int const tall = b->Class->IsWall ? 120 : 200 * std::clamp(b->Class->ZHeight, 1, 8);
		// The tower beams' copy: the body cells only, as high as the art (pads are ground).
		GpuLightBodyBox const * body = b->Class->IsWall ? NULL : &Gpu_Light_Body_Box(*b);
		int const body_tall = (body != NULL && body->Tall > 0) ? body->Tall : tall;
		// A wall-like structure (a Firestorm plate, a laser fence section) is a low wall on its cell; its frames are drawn from the cell's top corner.
		ShapeSet const * const wall_art = b->Class->IsWall ? static_cast<ShapeSet const *>(b->Class->Get_Image_Data()) : NULL;
		uint16_t low_wall = 0;
		if (b->Class->IsWall) {
			char meta_name[MAX_PATH] = {};
			char meta_fb[MAX_PATH] = {};
			int half_h = 24;
			if (wall_art != NULL) {
				half_h = wall_art->Get_Height() / 2;
			} else if (Scen != NULL) {
				if (b->Class->IsTheater) {
					_makepath(meta_name, NULL, NULL, b->Class->Graphic_Name(), Theater_Art_Suffix(b->Class->Graphic_Name(), Scen->Theater));
					_makepath(meta_fb, NULL, NULL, b->Class->Graphic_Name(), Theater_Art_Suffix(b->Class->Graphic_Name(), THEATER_TEMPERATE));
				} else {
					_makepath(meta_name, NULL, NULL, b->Class->Graphic_Name(), ".SHP");
					b->Class->Theater_Naming_Convention(meta_name, Scen->Theater);
					_makepath(meta_fb, NULL, NULL, b->Class->Graphic_Name(), ".SHP");
					b->Class->Theater_Naming_Convention(meta_fb, THEATER_TEMPERATE);
				}
				if (ShpMeta::Entry const * const meta = ShpMeta::Find_Loaded(meta_name, meta_fb)) {
					half_h = meta->H / 2;
				}
			}
			low_wall = encode(Gpu_Light_Wall_Art_Height(WALL_SLOT_STRUCTURES + b->Class->HeapID, wall_art, half_h + ISO_TILE_PIXEL_H / 2, meta_name, meta_fb));
		}
		/*
		 * Side and height shading of the light pass (gpulight.h GpuLight_Add_Building): the same
		 * visible, uncloaked, unfogged structures, walls left out (each wall piece is its own
		 * building, so a run of them would change shading from piece to piece).
		 */
		if (body != NULL) {
			float const body_box[4] = {
				static_cast<float>(corner.X + body->X0 * CELL_LEPTON), static_cast<float>(corner.Y + body->Y0 * CELL_LEPTON),
				static_cast<float>(corner.X + body->X1 * CELL_LEPTON), static_cast<float>(corner.Y + body->Y1 * CELL_LEPTON)
			};
			// A light post is not identified by its key, so its own key and lamp light stay as d22 left them.
			bool const post = stricmp(b->Class->IniName, "GALITE") == 0;
			float const roof_b0 = static_cast<float>(corner.X - corner.Y) + (static_cast<float>(body->RoofX) + 0.5f) * (256.0f / 24.0f);
			float render_top = 1.0e9f;
			Rect const brect = b->Get_Render_Rect();
			if (brect.Is_Valid()) {
				render_top = std::min(render_top, static_cast<float>(brect.Y));
			}
			for (int ai = 0; ai < BANIM_COUNT; ai++) {
				AnimClass * anim = b->Anims[ai];
				if (anim != NULL && anim->IsActive && !anim->IsInLimbo) {
					Rect const arect = anim->Get_Render_Rect();
					if (arect.Is_Valid()) {
						render_top = std::min(render_top, static_cast<float>(arect.Y));
					}
				}
			}
			GpuLight_Add_Building(static_cast<float>(corner.X), static_cast<float>(corner.Y), cw, ch,
				static_cast<float>(base), static_cast<float>(tall), post ? NULL : b, body_box, static_cast<float>(body_tall),
				body->Roof.empty() ? NULL : body->Roof.data(), static_cast<int>(body->Roof.size()), roof_b0, render_top);
		}
		for (int y = cy0; y < cy0 + ch; y++) {
			if (y < 0 || y >= H) continue;
			for (int x = cx0; x < cx0 + cw; x++) {
				if (x < 0 || x >= W) continue;
				int const idx = y * W + x;
				size_t const ci = (body != NULL) ? (size_t(y - cy0) * size_t(body->Width) + size_t(x - cx0)) : 0;
				float const occ_scale = (body != NULL && ci < body->CellOcc.size())
					? body->CellOcc[ci]
					: (b->Class->IsFlat ? 0.0f : 1.0f);
				uint16_t const cell_top = (occ_scale > 0.0f)
					? encode(base + static_cast<int>(static_cast<float>(tall) * occ_scale + 0.5f))
					: encode(base);
				if (cell_top > _want[size_t(idx)]) {
					_want[size_t(idx)] = cell_top;
				}
				bool const pad = b->Class->IsFlat || (body != NULL && ci < body->Pad.size() && body->Pad[ci] != 0);
				if (!pad && occ_scale > 0.0f) {
					uint16_t const cell_tower = encode(base + static_cast<int>(static_cast<float>(body_tall) * occ_scale + 0.5f));
					if (cell_tower > _want_tower[size_t(idx)]) {
						_want_tower[size_t(idx)] = cell_tower;
					}
				}
				if (low_wall > _want_low[size_t(idx)]) {
					_want_low[size_t(idx)] = low_wall;
				}
				_stamped_next.push_back(idx);
			}
		}
	}

	// Upload only what changed: the refreshed rows, the old and the new raised cells.
	for (int r = 0; r < rows; r++) {
		int const y = full ? r : (_row - GPU_LIGHT_OCC_ROWS + r + H) % H;
		for (int x = 0; x < W; x++) {
			sync(y * W + x);
		}
	}
	if (!full && have_dirty_rows) {
		for (int y = dirty_y0; y <= dirty_y1; ++y) {
			for (int x = 0; x < W; x++) {
				sync(y * W + x);
			}
		}
	}
	for (int idx : _stamped) sync(idx);
	for (int idx : _stamped_next) sync(idx);
	_stamped.swap(_stamped_next);
	if (dx0 < dx1 && dy0 < dy1) {
		GpuLight_Occluders_Changed(dx0, dy0, dx1, dy1);
	}
	if (gx0 < gx1 && gy0 < gy1) {
		GpuTerrain_Sun_Ground_Changed(gx0, gy0, gx1, gy1);
		if (Viewdiag_Occluder_Log()) {
			DebugString("[OCCLUDER] frame=%d full=%d ground heights sent for cells %d,%d..%d,%d\n", (int)Frame, full ? 1 : 0, gx0, gy0, gx1 - 1, gy1 - 1);
		}
	}

	// Decks of elevated spans: map-start bridges are populated on full scan regardless of shroud (zero reveal pop-in),
	// while live destruction/repair updates stay shroud-gated so off-vision bridge state never leaks.
	for (size_t i = 0; i < _bridge_cells.size(); i++) {
		int const idx = _bridge_cells[i];
		Cell const c(idx % W, idx / W);
		CellClass const & cell = Map[c];
		bool const is_model = Bridge3D::Span_Is_Model(cell) || (Suspension3D::Ready() && Suspension::Is_Sun_Deck_Cell(c));
		if (!full && !is_model && Map.Is_Shrouded_Apparent(cell.Cell_Coord())) {
			continue;
		}
		int top = 0;
		bool thin = false;
		if (is_model) {
			top = 0;		// The models of a span throw its shadow themselves.
		} else if (Suspension::Sun_Deck_Top(c, top)) {
			thin = (top > 0);
		} else if (cell.IsUnderBridge) {
			top = static_cast<int>(cell.Height) * LEVEL_LEPTON_H + cell.Bridge_Height_Leptons();
		}
		int const key_top = thin ? (top | 1) : top;
		if (key_top != _bridge_top[i]) {
			_bridge_top[i] = key_top;
			GpuTerrain_Sun_Deck(c.X, c.Y, top, thin);
		}
	}
	GpuLight_Occluders_Set_Ready(true);
}


/*
 * Tiberium as light (light pass only). The field haze already lights the ground, so these light
 * only what stands above it (objects only): units in a field, structure walls beside one. The
 * visible Tiberium cells the haze scan visits are summed per 3 x 3 cell patch (anchored to the
 * map), weighted by their haze weight; each patch is one light at its weighted centre, two cells
 * of reach, the dominant species' colour, at the haze's own peak times how full the patch is.
 * Where the light reaches less far (atmosphere.h TiberiumLess) the patches are 2 x 2 cells, so that
 * neighbouring ones still blend into one pool.
 */
struct GpuTibPatch {
	float W = 0.0f, X = 0.0f, Y = 0.0f, Z = 0.0f;
	float S[3] = { 0.0f, 0.0f, 0.0f };
	bool Mixed = false;		// A plant lit by its picture is in it (plantglow.h): the light is the mixture, not the species there is most of.
};
static constexpr int GPU_TIB_PATCH_SIDE = 270;
static int _GpuTibPatchCells = 3;		// Cells along a patch's side this frame, and
static float _GpuTibReach = 1.0f;		// the share of its reach the light has.
static GpuTibPatch _GpuTibPatchGrid[GPU_TIB_PATCH_SIDE * GPU_TIB_PATCH_SIDE];
static uint32_t _GpuTibPatchGen[GPU_TIB_PATCH_SIDE * GPU_TIB_PATCH_SIDE] = {};
static uint32_t _GpuTibCurGen = 1;
static std::vector<int> _GpuTibUsed;
static std::unordered_map<int, GpuTibPatch> _GpuTibOverflow;
static int _GpuSpillCount = 0;		// Spill lights this frame (gpumaterial.h SPILL_MAX).
static int _GpuSpillPeak = 0;		// Most spill lights and transient glows a frame since the last [GPULIGHT_LOSS] line.
static int _GpuGlowPeak = 0;
// Tiberium patch lights: reach (cells) wide enough that neighbouring 3 x 3 patches overlap into one pool, and the gain that keeps a full field's summed light near the old flat-topped pools' peak.
static float const TIB_PATCH_REACH = 3.5f;
static float const TIB_PATCH_GAIN = 0.65f;
// The patch lights' peak by day and at full night (x the ion storm's Tiberium share): the field lights its surroundings mostly at night.
static float const TIB_LIGHT_DAY = 0.07f;
static float const TIB_LIGHT_NIGHT = 0.34f;
/*
 * A crystal cliff cell at full night. Its light: a patch's light is its summed weight over nine mature Tiberium cells
 * (9 x 256), and a cliff crosses its 3 x 3 patch as a line of about three cells, so each cell weighs 576 for the patch
 * to throw three quarters of a mature field patch's light. Its haze (the halo): a mature Tiberium cell's.
 */
static float const CRYSTAL_CLIFF_LIGHT_WEIGHT = 576.0f;
static float const CRYSTAL_CLIFF_HAZE_WEIGHT = 256.0f;
// A Tiberium plant stands alone in its patch: its light weight times this (its haze keeps its own weight).
static float const TIB_FLORA_LIGHT_GAIN = 3.0f;


static GpuTibPatch & Gpu_Tib_Slot(int px, int py)
{
	if (px >= 0 && px < GPU_TIB_PATCH_SIDE && py >= 0 && py < GPU_TIB_PATCH_SIDE) {
		int const slot = px * GPU_TIB_PATCH_SIDE + py;
		if (_GpuTibPatchGen[slot] != _GpuTibCurGen) {
			_GpuTibPatchGen[slot] = _GpuTibCurGen;
			_GpuTibPatchGrid[slot] = GpuTibPatch{};
			_GpuTibUsed.push_back(slot);
		}
		return _GpuTibPatchGrid[slot];
	}
	return _GpuTibOverflow[px * 4096 + py];
}

static void Gpu_Light_Tib_Begin(void)
{
	_GpuTibReach = IonStormClass::Render_Tiberium_Reach();
	_GpuTibPatchCells = (_GpuTibReach < 0.8f) ? 2 : 3;
}


static void Gpu_Light_Tib_Add(int cx, int cy, Coord const & at, int species, int weight, bool mixed = false)
{
	if (weight <= 0 || species < 0 || species > 2) return;
	int const side = _GpuTibPatchCells;
	GpuTibPatch & p = Gpu_Tib_Slot((cx + side) / side, (cy + side) / side);
	float const w = static_cast<float>(weight);
	p.W += w;
	p.X += static_cast<float>(at.X) * w;
	p.Y += static_cast<float>(at.Y) * w;
	p.Z += static_cast<float>(at.Z) * w;
	p.S[species] += w;
	p.Mixed = p.Mixed || mixed;
}


static void Gpu_Light_Tib_Finish(float peak, float const (*species_rgb)[3])
{
	_GpuTibLights.clear();
	float const full = static_cast<float>(_GpuTibPatchCells * _GpuTibPatchCells) * 256.0f;
	auto emit = [&](GpuTibPatch const & p) {
		if (p.W <= 0.0f) return;
		int sp = 0;
		if (p.S[1] > p.S[sp]) sp = 1;
		if (p.S[2] > p.S[sp]) sp = 2;
		float rgb[3] = { species_rgb[sp][0], species_rgb[sp][1], species_rgb[sp][2] };
		if (p.Mixed) {
			PlantGlow::Blend(p.S, rgb);
		}
		float const s = peak * TIB_PATCH_GAIN * std::min(1.0f, p.W / full) * Dev_Look(DEVLOOK_TIBERIUM);
		GpuWorldLight l;
		l.Kind = GPU_LIGHT_POINT;
		l.Flags = GPU_LIGHT_SOFT;	// The spotlight style lights the ground too (the haze is reduced to match).
		l.X = p.X / p.W;
		l.Y = p.Y / p.W;
		l.Z = p.Z / p.W;
		l.Reach = static_cast<float>(CELL_LEPTON) * TIB_PATCH_REACH * _GpuTibReach;
		l.KZ = 1.0f;
		l.R = rgb[0] * s;
		l.G = rgb[1] * s;
		l.B = rgb[2] * s;
		if (std::max({ l.R, l.G, l.B }) * 255.0f < 4.0f) return;
		_GpuTibLights.push_back(l);
		GpuLight_Add(GPU_LIGHT_WORLD, l);
		if (VfxDemo::RainSim || VfxDemo::WaterSim) VfxDemo::Record_Rain_Light(l.X, l.Y, l.Z, l.Reach, l.R, l.G, l.B, false);

		/*
		 * Coloured spill (docs/gpu_material_maps.md 5b): a fairly full patch also throws a wide,
		 * weak light of its colour onto the ground and structures around the field. Added here,
		 * after the objects were drawn, and not kept for them: units are not lit by it.
		 */
		namespace ML = GpuMaterialLook;
		if (_GpuSpillCount < ML::SPILL_MAX && p.W >= ML::SPILL_TIB_FILL * full) {
			GpuWorldLight sl = l;
			sl.Flags = GPU_LIGHT_NOT_UNITS | GPU_LIGHT_SOFT;
			sl.Reach = static_cast<float>(CELL_LEPTON) * ML::SPILL_TIB_REACH * _GpuTibReach;
			sl.KZ = 1.0f;
			sl.R = l.R * ML::SPILL_TIB_SHARE;
			sl.G = l.G * ML::SPILL_TIB_SHARE;
			sl.B = l.B * ML::SPILL_TIB_SHARE;
			if (std::max({ sl.R, sl.G, sl.B }) * 255.0f >= 3.0f) {
				GpuLight_Add(GPU_LIGHT_WORLD, sl);
				if (VfxDemo::RainSim || VfxDemo::WaterSim) VfxDemo::Record_Rain_Light(sl.X, sl.Y, sl.Z, sl.Reach, sl.R, sl.G, sl.B, false);
				_GpuSpillCount++;
			}
		}
	};
	for (int slot : _GpuTibUsed) {
		emit(_GpuTibPatchGrid[slot]);
	}
	for (auto const & kv : _GpuTibOverflow) {
		emit(kv.second);
	}
	_GpuTibUsed.clear();
	_GpuTibOverflow.clear();
	if (++_GpuTibCurGen == 0) {
		std::fill(std::begin(_GpuTibPatchGen), std::end(_GpuTibPatchGen), 0u);
		_GpuTibCurGen = 1;
	}
}


/*
 * Coloured spill from fires (docs/gpu_material_maps.md 5b): every vehicle or structure burning
 * (health at or below the red condition, as the combat effects layer's heat shimmer picks them)
 * every active Firestorm wall post and every powered laser fence post (blue, its orb) and every second
 * live or charging fence section (red, its beams) throws a wide, weak light on the ground and structures around it. Only what the player is shown: not cloaked, not hidden, not under shroud
 * or fog. Steady (no flicker, no random numbers). Added after the objects were drawn: units are
 * not lit by it. Light pass frames only.
 */
static void Gpu_Light_Spill(float night)
{
	namespace ML = GpuMaterialLook;
	if (Rule == NULL) return;
	float const red = static_cast<float>(Rule->ConditionRed);
	float const level = (0.35f + 0.65f * std::clamp(night, 0.0f, 1.0f)) * Dev_Look(DEVLOOK_FIRE);
	auto shown = [](TechnoClass * t) {
		if (t->Cloak != UNCLOAKED) return false;
		if (MainWindow && !Debug_Map && t->Visual_Character() == VISUAL_HIDDEN) return false;
		Coord const c = t->Center_Coord();
		return !Map.Is_Shrouded_Apparent(c) && !Map.Is_Fogged_Apparent(c);
	};
	for (int i = 0; i < Technos.Count() && _GpuSpillCount < ML::SPILL_MAX; i++) {
		TechnoClass * t = Technos[i];		// Read only.
		if (t == NULL || !t->IsActive || t->IsInLimbo || t->Strength <= 0 || t->RTTI == RTTI_INFANTRY || t->RTTI == RTTI_AIRCRAFT) continue;
		bool const building = (t->RTTI == RTTI_BUILDING);
		bool const wall = building && static_cast<BuildingClass *>(t)->Class->IsFirestormWall
			&& t->House != NULL && t->House->FirestormDefenseActivated;
		bool const burning = static_cast<float>(t->Get_Health_Ratio()) <= red;
		bool fence = false;
		bool beam = false;
		float beam_share = 1.0f;		// A rising section's beam glows up with its charge (laserfence.h Rise_Glow).
		if (building) {
			BuildingClass const * fb = static_cast<BuildingClass *>(t);
			if (fb->Class->IsLaserFencePost) {
				fence = fb->IsOn && fb->Is_Powered_On();
			} else if (fb->Class->IsLaserFence) {
				Cell const fc = fb->Center_Coord().As_Cell();
				if (((fc.X + fc.Y) & 1) == 0) {	// Every second section: neighbours' lights overlap, and the strength was set for half of them.
					if (fb->IsOn && fb->Is_Powered_On() && fb->LaserFenceFrame < 8) {
						beam = true;
					} else if (fb->LaserFenceRise > 0) {
						beam_share = fb->Laser_Fence_Rise_Glow(0.0f);
						beam = beam_share > 0.0f;
					}
				}
			}
		}
		if (!wall && !burning && !fence && !beam) continue;
		if (!shown(t)) continue;
		Coord const c = t->Center_Coord();
		GpuWorldLight l;
		l.Kind = GPU_LIGHT_POINT;
		l.Flags = GPU_LIGHT_NOT_UNITS | GPU_LIGHT_OWN_FALLOFF;
		l.X = static_cast<float>(c.X);
		l.Y = static_cast<float>(c.Y);
		l.Z = static_cast<float>(c.Z) + 48.0f;
		l.KZ = 1.0f;
		float s;
		float const * rgb;
		if (wall) {
			l.Reach = static_cast<float>(CELL_LEPTON) * ML::SPILL_FIRESTORM_REACH;
			s = ML::SPILL_FIRESTORM * level;
			rgb = ML::SPILL_FIRESTORM_RGB;
		} else if (fence && !burning) {
			l.Reach = static_cast<float>(CELL_LEPTON) * ML::SPILL_FENCE_REACH;
			s = ML::SPILL_FENCE * level;
			rgb = ML::SPILL_FENCE_RGB;
		} else if (beam && !burning) {
			l.Reach = static_cast<float>(CELL_LEPTON) * ML::SPILL_BEAM_REACH;
			s = ML::SPILL_BEAM * level * beam_share;
			rgb = ML::SPILL_BEAM_RGB;
		} else {
			l.Reach = static_cast<float>(CELL_LEPTON) * ML::SPILL_BURN_REACH * (building ? 1.4f : 1.0f);
			s = ML::SPILL_BURN * level;
			rgb = ML::SPILL_BURN_RGB;
		}
		l.R = rgb[0] * s;
		l.G = rgb[1] * s;
		l.B = rgb[2] * s;
		GpuLight_Add(GPU_LIGHT_WORLD, l);
		if (VfxDemo::RainSim || VfxDemo::WaterSim) VfxDemo::Record_Rain_Light(l.X, l.Y, l.Z, l.Reach, l.R, l.G, l.B, false);
		_GpuSpillCount++;
	}
}


/*
 * Tiberium glow of silos: each silo throws a point light on the ground and structures around it,
 * coloured by the stored Tiberium types and scaled by how full that silo is (its own Storage over
 * its Capacity, the same fill the dome animation shows). Shown like the fire spill. Light pass
 * frames only.
 */
static void Gpu_Light_Silos(float night, uint8_t const * tib_species, int species_count, float const (*species_rgb)[3])
{
	namespace ML = GpuMaterialLook;
	float const level = 0.35f + 0.65f * std::clamp(night, 0.0f, 1.0f);
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * b = Buildings[i];		// Read only.
		if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0) continue;
		if (!b->Class->IsSiloDamage || b->Class->Capacity <= 0) continue;
		int const total = b->Storage.Get_Total_Amount();
		float const fill = std::clamp(static_cast<float>(total) / static_cast<float>(b->Class->Capacity), 0.0f, 1.0f);
		if (fill <= ML::SPILL_SILO_MIN_FILL) continue;
		if (b->Cloak != UNCLOAKED) continue;
		if (MainWindow && !Debug_Map && b->Visual_Character() == VISUAL_HIDDEN) continue;
		Coord const c = b->Center_Coord();
		if (Map.Is_Shrouded_Apparent(c) || Map.Is_Fogged_Apparent(c)) continue;

		float mix[3] = { 0.0f, 0.0f, 0.0f };
		for (int t = 0; t < Tiberiums.Count(); t++) {
			int const amount = b->Storage.Get_Amount(t);
			if (amount <= 0) continue;
			int const sp = (t < species_count) ? tib_species[t] : 0;
			float const w = static_cast<float>(amount) / static_cast<float>(total);
			for (int k = 0; k < 3; k++) mix[k] += species_rgb[sp][k] * w;
		}

		float const body = 0.25f + 0.75f * fill;
		float const s = ML::SPILL_SILO * body * std::sqrt(body) * (0.5f + 0.5f * level) * Dev_Look(DEVLOOK_TIBERIUM);
		GpuWorldLight l;
		l.Kind = GPU_LIGHT_POINT;
		l.Flags = GPU_LIGHT_NOT_UNITS;
		l.X = static_cast<float>(c.X);
		l.Y = static_cast<float>(c.Y);
		l.Z = static_cast<float>(c.Z) + 160.0f;
		l.KZ = 1.0f;
		l.Reach = static_cast<float>(CELL_LEPTON) * (ML::SPILL_SILO_REACH + ML::SPILL_SILO_REACH_FILL * fill);
		l.R = mix[0] * s;
		l.G = mix[1] * s;
		l.B = mix[2] * s;
		GpuLight_Add(GPU_LIGHT_WORLD, l);
		if (VfxDemo::RainSim || VfxDemo::WaterSim) VfxDemo::Record_Rain_Light(l.X, l.Y, l.Z, l.Reach, l.R, l.G, l.B, false);
	}
}


/// <summary>
/// Unit shadows (gpulight.h GpuLightCaster): how far a shadow may reach from the unit before it
/// would fall on fogged or shrouded ground (or off the map), sampled every CAST_FOG_STEP leptons
/// along its middle and both edges (the edges widen away from the light as the shadow does).
/// Render-only map reads.
/// </summary>
static float Gpu_Cast_Clear_Length(float gx, float gy, float dx, float dy, float half_w, float src_dist, float max_len)
{
	float const step = GpuLightLook::CAST_FOG_STEP;
	for (float s = 0.0f; s <= max_len + 0.5f; s += step) {
		float const wide = half_w * std::min(1.0f + s / std::max(src_dist, 1.0f), 4.0f);
		for (int k = -1; k <= 1; k++) {
			float const px = gx + dx * s - dy * wide * static_cast<float>(k);
			float const py = gy + dy * s + dx * wide * static_cast<float>(k);
			bool hidden = px < 0.0f || py < 0.0f;
			if (!hidden) {
				Coord const p(static_cast<int>(px), static_cast<int>(py), 0);
				hidden = !Map.Is_Valid(p.As_Cell()) || Map.Is_Shrouded_Apparent(p) || Map.Is_Fogged_Apparent(p);
			}
			if (hidden) {
				return std::max(s - step * 0.5f, 0.0f);
			}
		}
	}
	return max_len;
}


static SunShadow::State _SunShadow;		// This frame's sun shadow (docs/gpu_lighting.md section 27), shared by terrain and objects.

/// <summary>
/// Whether world-locked volumetric god rays (occluder-anchored air-light) are enabled:
/// after rain and in misty twilight, in the Pacific Northwest and Tokyo. Render-only.
/// </summary>
static bool Gpu_GodRays_Enabled(void)
{
	int const env = IonStormClass::Render_Env();
	return((env == Atmosphere::ENV_PACIFICNW || env == Atmosphere::ENV_TOKYO) && IonStormClass::Render_Atmosphere_On());
}


/// <summary>
/// Look parameters (beam colour, visibility, atmospheric scatter density) for world-locked volumetric
/// god rays across all weather scenarios (clear, twilight, night/moonlight, overcast, rain,
/// snow/blizzard, dust/crystal dust, ion storm, lightning flashes). Render-only.
/// </summary>
static void Gpu_GodRays_Look(DaylightLookType const & look, float shadow_stretch, float beam_rgb[3], float & vis, float & dust_density, float & angle_k)
{
	float sea_wind = 0.0f, sea_rain = 0.0f, sea_dust = 0.0f;
	IonStormClass::Render_Atmosphere_Sea(sea_wind, sea_rain, sea_dust);
	float wet = 0.0f, surf_rain = 0.0f, surf_snow = 0.0f, surf_dust = 0.0f;
	IonStormClass::Render_Surface_State(wet, surf_rain, surf_snow, surf_dust);
	float const dust = std::clamp(std::max({ IonStormClass::Render_Dust_Level(), sea_dust, surf_dust }), 0.0f, 1.0f);
	float const rain = std::clamp(std::max(sea_rain, surf_rain), 0.0f, 1.0f);
	float const snow = std::clamp(std::max(surf_snow, IonStormClass::Render_Blizzard_Level() * 0.75f), 0.0f, 1.0f);
	float const cloud = std::clamp(IonStormClass::Render_Cloud_Shadow() / 0.22f, 0.0f, 1.0f);
	float const ion = std::clamp(IonStormClass::Render_Ion_Storm(), 0.0f, 1.0f);
	float const flash = std::clamp(IonStormClass::Render_Lightning_Flash(), 0.0f, 1.0f);
	float const particulates = std::clamp(std::max({ dust, rain * 0.85f, snow * 0.85f, cloud * 0.65f, ion * 0.90f }), 0.0f, 1.0f);

	dust_density = 0.62f + 0.58f * particulates;
	angle_k = 0.78f + 0.52f * std::clamp((shadow_stretch - 0.90f) / 0.40f, 0.0f, 1.0f);

	float const moon = std::clamp(look.Moon, 0.0f, 1.0f);
	// Dawn (06:00-07:30) and dusk (17:00-18:30) have moon ~0.35..0.55; keep warm sunbeams through twilight
	// and transition cleanly into cool moonbeams/storm shafts at night.
	float const t_night = std::clamp((moon - 0.65f) / 0.30f, 0.0f, 1.0f);
	float const night_k = t_night * t_night * (3.0f - 2.0f * t_night);
	float const day_sun = std::clamp(look.SunStrength * 1.25f + 0.30f * particulates, 0.42f, 1.0f);
	float const day_vis = (1.0f - night_k) * day_sun;
	float const night_vis = night_k * std::clamp(0.28f + 0.40f * std::clamp(look.MoonLight, 0.0f, 1.0f) + 0.35f * ion + 0.25f * snow, 0.28f, 0.78f);
	vis = std::clamp(std::max(day_vis, night_vis) + 0.30f * flash, 0.0f, 1.25f);

	// Base sun/moon colour, tinted naturally by active weather (rain, overcast, snow, dust, ion, lightning).
	float const day_c[3] = {
		std::clamp(look.SunRel[0] * 1.00f, 0.25f, 1.8f),
		std::clamp(look.SunRel[1] * 0.95f, 0.25f, 1.8f),
		std::clamp(look.SunRel[2] * 0.85f, 0.25f, 1.8f)
	};
	float const night_c[3] = { 0.66f, 0.80f, 1.02f };
	for (int i = 0; i < 3; ++i) {
		beam_rgb[i] = day_c[i] * (1.0f - night_k) + night_c[i] * night_k;
	}
	float const cool_wx = std::clamp(std::max(rain, cloud * 0.60f), 0.0f, 1.0f) * 0.45f;
	float const rain_c[3] = { 0.76f, 0.86f, 0.98f };
	for (int i = 0; i < 3; ++i) {
		beam_rgb[i] = beam_rgb[i] * (1.0f - cool_wx) + rain_c[i] * cool_wx;
	}
	float const snow_w = snow * 0.50f;
	float const snow_c[3] = { 0.80f, 0.92f, 1.06f };
	for (int i = 0; i < 3; ++i) {
		beam_rgb[i] = beam_rgb[i] * (1.0f - snow_w) + snow_c[i] * snow_w;
	}
	float const dust_w = dust * 0.35f;
	float const dust_c[3] = { 1.12f, 0.92f, 0.68f };
	for (int i = 0; i < 3; ++i) {
		beam_rgb[i] = beam_rgb[i] * (1.0f - dust_w) + dust_c[i] * dust_w;
	}
	if (ion > 0.01f) {
		float const tib_charge = std::clamp(IonStormClass::Render_Tiberium_Charge(), 0.0f, 1.0f);
		float const ion_c[3] = {
			0.78f * (1.0f - tib_charge) + 0.58f * tib_charge,
			0.66f * (1.0f - tib_charge) + 1.04f * tib_charge,
			1.12f * (1.0f - tib_charge) + 0.82f * tib_charge
		};
		float const ion_w = ion * 0.60f;
		for (int i = 0; i < 3; ++i) {
			beam_rgb[i] = beam_rgb[i] * (1.0f - ion_w) + ion_c[i] * ion_w;
		}
	}
	if (flash > 0.01f) {
		float const flash_c[3] = { 1.15f, 1.22f, 1.35f };
		float const flash_w = flash * 0.40f;
		for (int i = 0; i < 3; ++i) {
			beam_rgb[i] = beam_rgb[i] * (1.0f - flash_w) + flash_c[i] * flash_w;
		}
	}
}

/// <summary>
/// Shades the records made until GpuSprite_Set_Sun_Shade(0) by the cliff, ridge or bridge shadow at the object's ground
/// point (lift: leptons above its cell's ground it stands, a bridge deck's height on a deck); false when the sun shadows
/// are off or the object stands in the sun.
/// </summary>
bool Gpu_Sun_Shade_Begin(Coord const & at, float lift)
{
	if (!_SunShadow.On) {
		return false;
	}
	SunShadow::Fine fine;
	if (!GpuTerrain_Sun_Fine(fine)) {
		return false;
	}
	// Cache sun-shadow marches across frames for static objects per (sun state, fine height map) revision.
	static uint32_t _sun_shade_rev = 1u;
	static SunShadow::State _sun_shade_last_state;
	static uint16_t const * _sun_shade_last_texels = nullptr;
	static int _sun_shade_last_side = 0;
	static bool _sun_shade_last_marks = false;
	static uint32_t _sun_shade_last_height_rev = 0u;
	uint32_t const height_rev = GpuTerrain_Sun_Height_Revision();
	if (height_rev != _sun_shade_last_height_rev
		|| _sun_shade_last_side != fine.Side
		|| _sun_shade_last_texels != fine.Texels
		|| _sun_shade_last_marks != fine.Marks
		|| _sun_shade_last_state.SunX != _SunShadow.SunX
		|| _sun_shade_last_state.SunY != _SunShadow.SunY
		|| _sun_shade_last_state.Tan != _SunShadow.Tan
		|| _sun_shade_last_state.Shelter != _SunShadow.Shelter
		|| _sun_shade_last_state.Dark != _SunShadow.Dark) {
		_sun_shade_last_height_rev = height_rev;
		_sun_shade_last_side = fine.Side;
		_sun_shade_last_texels = fine.Texels;
		_sun_shade_last_marks = fine.Marks;
		_sun_shade_last_state = _SunShadow;
		if (++_sun_shade_rev == 0u) {
			_sun_shade_rev = 1u;
		}
	}
	struct Walked
	{
		int X = 0;
		int Y = 0;
		float Lift = 0.0f;
		float Deficit = 0.0f;
		uint32_t Rev = 0u;
	};
	static Walked _walked[4096];
	uint32_t lift_bits = 0u;
	std::memcpy(&lift_bits, &lift, sizeof(lift_bits));
	uint32_t const idx = (static_cast<uint32_t>(at.X) * 73856093u ^ static_cast<uint32_t>(at.Y) * 19349663u ^ lift_bits * 83492791u) >> 20;
	Walked & kept = _walked[idx];
	if (kept.Rev != _sun_shade_rev || kept.X != at.X || kept.Y != at.Y || kept.Lift != lift) {
		kept.X = at.X;
		kept.Y = at.Y;
		kept.Lift = lift;
		kept.Rev = _sun_shade_rev;
		kept.Deficit = SunShadow::Sprite_Deficit(_SunShadow, fine, static_cast<float>(at.X) / 256.0f, static_cast<float>(at.Y) / 256.0f, lift);
	}
	if (kept.Deficit <= 0.002f) {
		return false;
	}
	GpuSprite_Set_Sun_Shade(kept.Deficit);
	return true;
}

static bool Gpu_Sun_Shade_Begin_Level(Coord const & at, int height_levels)
{
	if (!_SunShadow.On) {
		return false;
	}
	SunShadow::Fine fine;
	if (!GpuTerrain_Sun_Fine(fine)) {
		return false;
	}
	float const cx = static_cast<float>(at.X) / 256.0f;
	float const cy = static_cast<float>(at.Y) / 256.0f;
	float const z = static_cast<float>(std::max(0, height_levels) * LEVEL_LEPTON_H);
	float const deficit = _SunShadow.Dark * SunShadow::SPRITE_SHARE * SunShadow::Face_Cover(fine, cx, cy, z, _SunShadow);
	if (deficit <= 0.002f) {
		return false;
	}
	GpuSprite_Set_Sun_Shade(deficit);
	return true;
}


/// The share of its colour the ground loses to the sun shadow at map point (cx, cy) in cells and height z in leptons, as the
/// terrain pass darkens it there; 0 while the sun shadows are off (tunnelroofgpu.cpp).
float Gpu_Sun_Ground_Deficit(float cx, float cy, float z_leptons)
{
	if (!_SunShadow.On) {
		return 0.0f;
	}
	SunShadow::Fine fine;
	if (!GpuTerrain_Sun_Fine(fine)) {
		return 0.0f;
	}
	return _SunShadow.Dark * SunShadow::Ground_Cover(fine, cx, cy, z_leptons, _SunShadow);
}


/// <summary>
/// Sets the sprite pass's per-object light for one unit, infantryman or aircraft: every WORLD
/// light (and last frame's Tiberium lights) at a point a little above its centre, combined as
/// the screen blend combines them, as a gain on its colour. Also picks the lights its shadow is
/// cast from (drawn: where the object is drawn this frame, render smoothing included).
/// </summary>
static void Gpu_Light_Object(ObjectClass * obj, Coord const & drawn)
{
	Coord const & c = drawn;
	float const x = static_cast<float>(c.X);
	float const y = static_cast<float>(c.Y);
	float const z = static_cast<float>(c.Z) + 40.0f;
	float keep[3] = { 1.0f, 1.0f, 1.0f };
	float keep_lamp[3] = { 1.0f, 1.0f, 1.0f };		// Lamp lights lift toward the daylight colour instead (GpuLightLook::LAMP_LIFT_MAX).

	/*
	 * Unit shadows from lights (2026-11-15): the strongest CAST_LIGHTS lights at the unit's
	 * drawn position (no cell snapping), from any light whose shadows are traced, that is not
	 * the unit's own lamp and not blocked by a structure on the way.
	 */
	struct CastPick { int Light; float Amount; GpuWorldLight const * L; };
	CastPick picks[GpuLightLook::CAST_LIGHTS];
	int pick_count = 0;
	float const dxw = static_cast<float>(drawn.X);
	float const dyw = static_cast<float>(drawn.Y);
	float const dzw = static_cast<float>(drawn.Z);
	TechnoClass const * techno = obj->Is_Techno() ? static_cast<TechnoClass const *>(obj) : NULL;
	bool const may_cast = techno != NULL && techno->Cloak == UNCLOAKED;
	float dir_sum[3] = { 0.0f, 0.0f, 0.0f };	// Direction-aware light: weighted directions to the lights.
	float dir_total = 0.0f;

	float diffuse_mul[3] = { 1.0f, 1.0f, 1.0f };		// Alpha images' light (GPU_LIGHT_DIFFUSE): a factor after the other lights.

	auto apply = [&](GpuWorldLight const & l, void const * owner, int index) {
		bool const diffuse = (l.Flags & GPU_LIGHT_DIFFUSE) != 0;
		float const span = std::max(l.Reach, 1.0f) * (diffuse ? 2.0f : 1.0f);	// A diffuse light is read on its plane, up to a reach away from the object's screen point.
		if (std::fabs(x - l.X) >= span || std::fabs(y - l.Y) >= span) return;
		float const w = Gpu_Light_Weight(l, x, y, z);
		bool tested = false;
		if (w > 0.0f && diffuse) {
			// As the alpha image did: a multiply of the light the object has, cast by nothing, blocked by nothing.
			diffuse_mul[0] *= 1.0f + GPU_LIGHT_OBJECT_GAIN * l.R * w;
			diffuse_mul[1] *= 1.0f + GPU_LIGHT_OBJECT_GAIN * l.G * w;
			diffuse_mul[2] *= 1.0f + GPU_LIGHT_OBJECT_GAIN * l.B * w;
		} else if (w > 0.0f) {
			float const bx = (l.Kind == GPU_LIGHT_POOL) ? l.LampX : l.X;
			float const by = (l.Kind == GPU_LIGHT_POOL) ? l.LampY : l.Y;
			if (Gpu_Light_Blocked(bx, by, x, y, owner, l.Kind == GPU_LIGHT_DISC || l.Kind == GPU_LIGHT_POOL)) return;
			tested = true;
			{
				float * const k = (l.Flags & GPU_LIGHT_LAMP) ? keep_lamp : keep;
				k[0] *= 1.0f - std::min(1.0f, l.R * w);
				k[1] *= 1.0f - std::min(1.0f, l.G * w);
				k[2] *= 1.0f - std::min(1.0f, l.B * w);
			}
			// Direction-aware light on vehicles: where this light comes from, weighted by its share.
			float sx = l.X, sy = l.Y, sz = (l.Flags & GPU_LIGHT_SHADOW) ? l.ShadowZ : l.Z;
			if (l.Kind == GPU_LIGHT_POOL || l.Kind == GPU_LIGHT_DISC) {
				sx = l.LampX;
				sy = l.LampY;
				sz = l.LampZ;
			}
			float const vx = sx - x;
			float const vy = sy - y;
			float const vz = sz - z;
			float const vl = std::sqrt(vx * vx + vy * vy + vz * vz);
			float const a = std::max({ l.R, l.G, l.B }) * w;
			if (vl > 1.0f && a > 0.0f) {
				dir_sum[0] += vx / vl * a;
				dir_sum[1] += vy / vl * a;
				dir_sum[2] += vz / vl * a;
				dir_total += a;
			}
		}
		if (!may_cast || index < 0 || (l.Flags & GPU_LIGHT_SHADOW) == 0 || (l.Flags & GPU_LIGHT_OBJECTS_ONLY) != 0) return;
		if (l.Kind != GPU_LIGHT_POINT && l.Kind != GPU_LIGHT_POOL && l.Kind != GPU_LIGHT_DISC) return;
		// The light on the ground the unit stands on (a tower pool lights only the ground).
		float const amount = std::max({ l.R, l.G, l.B }) * Gpu_Light_Weight(l, dxw, dyw, dzw + 8.0f);
		if (amount < GpuLightLook::CAST_MIN) return;
		if (!tested) {
			float const bx = (l.Kind == GPU_LIGHT_POOL) ? l.LampX : l.X;
			float const by = (l.Kind == GPU_LIGHT_POOL) ? l.LampY : l.Y;
			if (Gpu_Light_Blocked(bx, by, x, y, owner, l.Kind == GPU_LIGHT_DISC || l.Kind == GPU_LIGHT_POOL)) return;
		}
		int slot = pick_count;
		if (pick_count < GpuLightLook::CAST_LIGHTS) {
			pick_count++;
		} else {
			slot = 0;
			for (int k = 1; k < pick_count; k++) {
				if (picks[k].Amount < picks[slot].Amount) slot = k;
			}
			if (picks[slot].Amount >= amount) return;
		}
		picks[slot] = CastPick{ index, amount, &l };
	};
	if (!_GpuObjLights.empty()) {
		if (!_GpuObjLightGrid.Built || _GpuObjLightGrid.BuiltCount != _GpuObjLights.size()) {
			_GpuObjLightGrid.Build(_GpuObjLights);
		}
		if (x >= _GpuObjLightGrid.MinX && x <= _GpuObjLightGrid.MaxX
			&& y >= _GpuObjLightGrid.MinY && y <= _GpuObjLightGrid.MaxY) {
			int const gx = std::clamp(static_cast<int>((x - _GpuObjLightGrid.MinX) * _GpuObjLightGrid.InvCellX), 0, GpuObjLightGrid::DIM - 1);
			int const gy = std::clamp(static_cast<int>((y - _GpuObjLightGrid.MinY) * _GpuObjLightGrid.InvCellY), 0, GpuObjLightGrid::DIM - 1);
			int const cell = gy * GpuObjLightGrid::DIM + gx;
			int const begin = _GpuObjLightGrid.Offsets[cell];
			int const end = _GpuObjLightGrid.Offsets[cell + 1];
			for (int k = begin; k < end; k++) {
				size_t const i = static_cast<size_t>(_GpuObjLightGrid.Indices[static_cast<size_t>(k)]);
				apply(_GpuObjLights[i], _GpuObjOwners[i], (i < _GpuObjIndex.size()) ? _GpuObjIndex[i] : -1);
			}
		}
	}

	GpuLightCaster casters[GpuLightLook::CAST_LIGHTS];
	int cast_count = 0;
	int inf_cast_count = 0;
	bool const infantry = obj->What_Am_I() == RTTI_INFANTRY;
	for (int k = 0; k < pick_count; k++) {
		GpuWorldLight const & l = *picks[k].L;
		GpuLightCaster cc;
		cc.Light = picks[k].Light;
		cc.GX = dxw;
		cc.GY = dyw;
		cc.GZ = dzw;
		if (l.Kind == GPU_LIGHT_POINT) {
			cc.SX = l.X;
			cc.SY = l.Y;
			cc.SZ = l.ShadowZ;
		} else {
			cc.SX = l.LampX;
			cc.SY = l.LampY;
			cc.SZ = l.LampZ;
		}
		float ddx = cc.GX - cc.SX;
		float ddy = cc.GY - cc.SY;
		float const dist = std::sqrt(ddx * ddx + ddy * ddy);
		if (dist < GpuLightLook::CAST_OWN_RADIUS) continue;		// Its own lamp, or one right over it.
		ddx /= dist;
		ddy /= dist;
		cc.Strength = Gpu_Light_Smooth(GpuLightLook::CAST_MIN, GpuLightLook::CAST_FULL, picks[k].Amount);
		float const half_w = infantry ? GpuLightLook::CAST_INF_RADIUS * 1.5f : static_cast<float>(CELL_LEPTON) * 0.6f;
		cc.MaxLen = Gpu_Cast_Clear_Length(cc.GX, cc.GY, ddx, ddy, half_w, dist, GpuLightLook::CAST_MAX_LEN);
		if (cc.MaxLen < 32.0f || cc.Strength <= 0.0f) continue;
		if (infantry) {
			cc.Shape = GPU_CAST_ELLIPSE;
			cc.AX = GpuLightLook::CAST_INF_RADIUS;
			cc.AY = GpuLightLook::CAST_INF_HEIGHT;
			GpuLight_Add_Caster(cc);
			inf_cast_count++;
		} else {
			cc.Shape = GPU_CAST_OUTLINE;
			casters[cast_count++] = cc;
		}
	}
	if (infantry && may_cast) {
		_GpuDrawnInfantry.push_back(GpuDrawnInfantryCast{ drawn, inf_cast_count });
	}
	for (GpuWorldLight const & l : _GpuTibLights) {
		apply(l, NULL, -1);
	}
	for (GpuWorldLight const & l : _GpuPrevUnitLights) {
		apply(l, NULL, -1);
	}
	// Vehicles and aircraft: the records drawn next carry these; their outlines come at the bake.
	GpuSprite_Set_Light_Casters(cast_count, casters);
	float const lamp_room = IonStormClass::Render_Night_Headroom(true);
	float lamp_tint[3];
	IonStormClass::Render_Night_Tint(lamp_tint);
	auto lamp_gain = [&](int ch) { return std::max(lamp_room * lamp_tint[ch] - 1.0f, 0.0f) * std::min(1.0f - keep_lamp[ch], GpuLightLook::LAMP_LIFT_MAX); };
	auto object_gain = [&](int ch) {
		float const g = GPU_LIGHT_OBJECT_GAIN * (1.0f - keep[ch]) + lamp_gain(ch);
		return (1.0f + g) * diffuse_mul[ch] - 1.0f;		// The colour is multiplied by 1 + gain.
	};
	GpuSprite_Set_Object_Light(true, object_gain(0), object_gain(1), object_gain(2));

	/*
	 * Direction-aware light on vehicles (docs/gpu_lighting.md section 17): the lights' main
	 * direction, turned into the voxel view's screen frame (x right, y up, z toward the viewer;
	 * a lepton X step goes right and down the screen, Y left and down), and how much of the
	 * light comes from it (lights from opposite sides cancel to no direction).
	 */
	float const dl = std::sqrt(dir_sum[0] * dir_sum[0] + dir_sum[1] * dir_sum[1] + dir_sum[2] * dir_sum[2]);
	if (dir_total > 0.0f && dl > 1.0e-4f) {
		float const lx = dir_sum[0] / dl;
		float const ly = dir_sum[1] / dl;
		float const lz = dir_sum[2] / dl;
		float up_y = 0.866f, up_z = 0.5f;		// cos and sin of the view's elevation.
		IsoView::View_Up(up_y, up_z);
		float const right = (lx - ly) * 0.70710678f;
		float const away = -(lx + ly) * 0.70710678f;		// Along the ground, away from the viewer.
		float vx = right;
		float vy = away * up_z + lz * up_y;
		float vz = -away * up_y + lz * up_z;
		float const vl = std::sqrt(vx * vx + vy * vy + vz * vz);
		if (vl > 1.0e-4f) {
			GpuSprite_Set_Object_Light_Dir(vx / vl, vy / vl, vz / vl, dl / dir_total);
		}
	}
}


/// <summary>
/// Completes the post-Draw_Objects vehicle/infantry/aircraft light pass: saves the unit world
/// lights for next frame's 2D per-object lighting (matching _GpuTibLights) and emits infantry
/// ellipse shadows from shadow-casting unit headlights gathered after Draw_Objects.
/// </summary>
static void Gpu_Light_Finish_Unit_Pass(size_t unit_light_begin)
{
	if (unit_light_begin >= _GpuObjLights.size()) {
		_GpuPrevUnitLights.clear();
		_GpuDrawnInfantry.clear();
		return;
	}
	_GpuPrevUnitLights.assign(_GpuObjLights.begin() + static_cast<ptrdiff_t>(unit_light_begin), _GpuObjLights.end());
	if (_GpuDrawnInfantry.empty()) {
		return;
	}
	static std::vector<size_t> shadow_indices;
	shadow_indices.clear();
	for (size_t i = unit_light_begin; i < _GpuObjLights.size(); ++i) {
		int const world_idx = (i < _GpuObjIndex.size()) ? _GpuObjIndex[i] : -1;
		if (world_idx < 0) continue;
		GpuWorldLight const & l = _GpuObjLights[i];
		if ((l.Flags & GPU_LIGHT_SHADOW) == 0 || (l.Flags & GPU_LIGHT_OBJECTS_ONLY) != 0) continue;
		if (l.Kind != GPU_LIGHT_POINT && l.Kind != GPU_LIGHT_POOL && l.Kind != GPU_LIGHT_DISC) continue;
		shadow_indices.push_back(i);
	}
	if (!shadow_indices.empty()) {
		struct CastPick { int Light; float Amount; GpuWorldLight const * L; };
		for (GpuDrawnInfantryCast const & inf : _GpuDrawnInfantry) {
			int const room = GpuLightLook::CAST_LIGHTS - inf.CastCount;
			if (room <= 0) continue;
			float const dxw = static_cast<float>(inf.Pos.X);
			float const dyw = static_cast<float>(inf.Pos.Y);
			float const dzw = static_cast<float>(inf.Pos.Z);
			CastPick picks[GpuLightLook::CAST_LIGHTS];
			int pick_count = 0;
			for (size_t i : shadow_indices) {
				GpuWorldLight const & l = _GpuObjLights[i];
				float const span = std::max(l.Reach, 1.0f);
				if (std::fabs(dxw - l.X) >= span || std::fabs(dyw - l.Y) >= span) continue;
				float const amount = std::max({ l.R, l.G, l.B }) * Gpu_Light_Weight(l, dxw, dyw, dzw + 8.0f);
				if (amount < GpuLightLook::CAST_MIN) continue;
				float const bx = (l.Kind == GPU_LIGHT_POOL) ? l.LampX : l.X;
				float const by = (l.Kind == GPU_LIGHT_POOL) ? l.LampY : l.Y;
				if (Gpu_Light_Blocked(bx, by, dxw, dyw, _GpuObjOwners[i], l.Kind == GPU_LIGHT_DISC || l.Kind == GPU_LIGHT_POOL)) continue;
				int slot = pick_count;
				if (pick_count < room) {
					pick_count++;
				} else {
					slot = 0;
					for (int k = 1; k < pick_count; k++) {
						if (picks[k].Amount < picks[slot].Amount) slot = k;
					}
					if (picks[slot].Amount >= amount) continue;
				}
				picks[slot] = CastPick{ _GpuObjIndex[i], amount, &l };
			}
			for (int k = 0; k < pick_count; k++) {
				GpuWorldLight const & l = *picks[k].L;
				GpuLightCaster cc;
				cc.Light = picks[k].Light;
				cc.GX = dxw;
				cc.GY = dyw;
				cc.GZ = dzw;
				if (l.Kind == GPU_LIGHT_POINT) {
					cc.SX = l.X;
					cc.SY = l.Y;
					cc.SZ = l.ShadowZ;
				} else {
					cc.SX = l.LampX;
					cc.SY = l.LampY;
					cc.SZ = l.LampZ;
				}
				float ddx = cc.GX - cc.SX;
				float ddy = cc.GY - cc.SY;
				float const dist = std::sqrt(ddx * ddx + ddy * ddy);
				if (dist < GpuLightLook::CAST_OWN_RADIUS) continue;
				ddx /= dist;
				ddy /= dist;
				cc.Strength = Gpu_Light_Smooth(GpuLightLook::CAST_MIN, GpuLightLook::CAST_FULL, picks[k].Amount);
				float const half_w = GpuLightLook::CAST_INF_RADIUS * 1.5f;
				cc.MaxLen = Gpu_Cast_Clear_Length(cc.GX, cc.GY, ddx, ddy, half_w, dist, GpuLightLook::CAST_MAX_LEN);
				if (cc.MaxLen < 32.0f || cc.Strength <= 0.0f) continue;
				cc.Shape = GPU_CAST_ELLIPSE;
				cc.AX = GpuLightLook::CAST_INF_RADIUS;
				cc.AY = GpuLightLook::CAST_INF_HEIGHT;
				GpuLight_Add_Caster(cc);
			}
		}
	}
	_GpuDrawnInfantry.clear();
}


/*
 * Tiberium field haze (render only).
 *
 * One round glow per Tiberium cell read as a dot grid with hot spots where dots overlapped.
 * Instead every visible Tiberium cell is splatted, weighted by its growth stage, into a
 * quarter resolution accumulation grid (one sample per 4x4 pixels) whose samples sit on
 * world pixel multiples of 4, so the haze is fixed to the map and cannot shimmer while the
 * view scrolls. The splat (48x24 px half axes, (1-d^2)^2) is wide enough for neighbouring
 * cells to merge into an even sheet. The summed field goes through a saturating curve
 * (1 - e^-x) on its total, so a dense mature field reaches a flat plateau instead of
 * piling up where splats overlap, while a lone young crystal stays faint. Species are
 * accumulated apart and mixed by weight, so each field keeps its own colour. The grid is
 * upsampled bilinearly and screen blended into the composite only inside 64x64 px tiles a
 * splat touched, so the cost follows the Tiberium on screen, never the full view.
 */
static const int TIBHAZE_SCALE = 4;			// Composite pixels per haze sample, each axis.
static const int TIBHAZE_RX = 12;			// Splat half width in samples (48 px).
static const int TIBHAZE_RY = 6;			// Splat half height in samples (24 px).
static const int TIBHAZE_TILE = 16;			// Samples per tile side (64 px).
static const int TIBHAZE_LUT_SIZE = 2048;
static const float TIBHAZE_KNEE = 260.0f;	// Accumulated weight at which the haze reaches ~63% of its peak.

struct TibHazeState {
	int W = 0;
	int H = 0;
	int TW = 0;
	int TH = 0;
	int BaseX = 0;		// World sample index of sample column 0.
	int BaseY = 0;		// World sample index of sample row 0.
	std::vector<uint16_t> Acc[3];
	std::vector<uint32_t> Out;
	std::vector<uint8_t> TileMark;
	std::vector<int> Tiles;
	unsigned short Kernel[2 * TIBHAZE_RY + 1][2 * TIBHAZE_RX + 1];
	unsigned short Lut[TIBHAZE_LUT_SIZE];
	int LutPeak = -1;
	bool KernelReady = false;
};
static TibHazeState _TibHaze;

// Species colours, 0..255: Riparius green, blue (Vinifera / Cruentus), red.
static const int TibHaze_Color[3][3] = {
	{ 51, 217, 64 },
	{ 20, 166, 255 },
	{ 242, 51, 38 },
};


static inline int Haze_Floor_Div(int value, int divisor)
{
	return(value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor));
}


// Include the last bilinear neighbour even when the first pixel is at the end of a sample.
// Reserve the worst sub-sample phase so a pan never resizes the backing arrays.
static int Haze_Grid_Size(int pixels, int scale, int guard)
{
	return (std::max(pixels, 1) + scale - 2) / scale + 2 + 2 * guard;
}


/// <summary>
/// Prepares the haze grid for a frame. world_x0/world_y0 are the absolute (TacPixel space)
/// pixel coordinates of the clip rectangle's top left corner. The grid is always left clean
/// by TibHaze_Resolve, so only its size and anchor change here.
/// </summary>
static void TibHaze_Begin(Rect const & clip, int world_x0, int world_y0, int peak)
{
	TibHazeState & s = _TibHaze;
	if (!s.KernelReady) {
		for (int dy = -TIBHAZE_RY; dy <= TIBHAZE_RY; dy++) {
			for (int dx = -TIBHAZE_RX; dx <= TIBHAZE_RX; dx++) {
				float const nx = static_cast<float>(dx) / static_cast<float>(TIBHAZE_RX);
				float const ny = static_cast<float>(dy) / static_cast<float>(TIBHAZE_RY);
				float const d2 = nx * nx + ny * ny;
				float const t = d2 < 1.0f ? (1.0f - d2) : 0.0f;
				s.Kernel[dy + TIBHAZE_RY][dx + TIBHAZE_RX] = static_cast<unsigned short>(t * t * 256.0f + 0.5f);
			}
		}
		s.KernelReady = true;
	}

	int const w = Haze_Grid_Size(clip.Width, TIBHAZE_SCALE, 1);
	int const h = Haze_Grid_Size(clip.Height, TIBHAZE_SCALE, 1);
	if (w != s.W || h != s.H) {
		s.W = w;
		s.H = h;
		s.TW = (w + TIBHAZE_TILE - 1) / TIBHAZE_TILE;
		s.TH = (h + TIBHAZE_TILE - 1) / TIBHAZE_TILE;
		for (int sp = 0; sp < 3; sp++) {
			s.Acc[sp].assign(static_cast<size_t>(w) * h, 0);
		}
		s.Out.assign(static_cast<size_t>(w) * h, 0);
		s.TileMark.assign(static_cast<size_t>(s.TW) * s.TH, 0);
	}
	s.BaseX = Haze_Floor_Div(world_x0, TIBHAZE_SCALE) - 1;
	s.BaseY = Haze_Floor_Div(world_y0, TIBHAZE_SCALE) - 1;
	s.Tiles.clear();

	if (peak != s.LutPeak) {
		for (int t = 0; t < TIBHAZE_LUT_SIZE; t++) {
			float const v = static_cast<float>(peak) * (1.0f - std::exp(-static_cast<float>(t) / TIBHAZE_KNEE));
			s.Lut[t] = static_cast<unsigned short>(std::clamp(static_cast<int>(v + 0.5f), 0, 255));
		}
		s.LutPeak = peak;
	}
}


/// <summary>
/// Adds one Tiberium cell to the haze. abs_x/abs_y are its absolute (TacPixel space) pixel
/// position, height included; weight is 0..~300 (growth stage times species strength).
/// </summary>
static void TibHaze_Splat(int abs_x, int abs_y, int species, int weight)
{
	TibHazeState & s = _TibHaze;
	if (s.W <= 0 || weight <= 0 || species < 0 || species > 2) {
		return;
	}
	int const ci = Haze_Floor_Div(abs_x + TIBHAZE_SCALE / 2, TIBHAZE_SCALE) - s.BaseX;
	int const cj = Haze_Floor_Div(abs_y + TIBHAZE_SCALE / 2, TIBHAZE_SCALE) - s.BaseY;
	int const i0 = std::max(ci - TIBHAZE_RX, 0);
	int const i1 = std::min(ci + TIBHAZE_RX, s.W - 1);
	int const j0 = std::max(cj - TIBHAZE_RY, 0);
	int const j1 = std::min(cj + TIBHAZE_RY, s.H - 1);
	if (i0 > i1 || j0 > j1) {
		return;
	}

	for (int tj = std::max(j0 - 1, 0) / TIBHAZE_TILE; tj <= j1 / TIBHAZE_TILE; tj++) {
		for (int ti = std::max(i0 - 1, 0) / TIBHAZE_TILE; ti <= i1 / TIBHAZE_TILE; ti++) {
			int const t = tj * s.TW + ti;
			if (!s.TileMark[t]) {
				s.TileMark[t] = 1;
				s.Tiles.push_back(t);
			}
		}
	}

	uint16_t * acc = s.Acc[species].data();
	for (int j = j0; j <= j1; j++) {
		uint16_t * row = acc + static_cast<size_t>(j) * s.W;
		unsigned short const * krow = s.Kernel[j - cj + TIBHAZE_RY];
		for (int i = i0; i <= i1; i++) {
			int const v = row[i] + ((krow[i - ci + TIBHAZE_RX] * weight) >> 8);
			row[i] = static_cast<uint16_t>(std::min(v, 65535));
		}
	}
}


/// <summary>
/// Tone maps the accumulated haze, screen blends it into the locked 565 buffer within 'clip'
/// and leaves the grid clean for the next frame. origin_x/origin_y are the composite pixel
/// position of the world point that sample (0, 0) stands for.
/// </summary>
static void TibHaze_Resolve(unsigned short * buffer, int pitch, Rect const & clip, int origin_x, int origin_y)
{
	TibHazeState & s = _TibHaze;
	if (s.Tiles.empty()) {
		return;
	}

	uint16_t const * a0 = s.Acc[0].data();
	uint16_t const * a1 = s.Acc[1].data();
	uint16_t const * a2 = s.Acc[2].data();
	uint32_t * out = s.Out.data();

	/*
	 * Tone map: total weight -> level through the saturating curve; colour is the
	 * weight-mixed species colour, so a green/blue boundary blends instead of brightening.
	 */
	for (int t : s.Tiles) {
		int const ti = t % s.TW;
		int const tj = t / s.TW;
		int const ie = std::min((ti + 1) * TIBHAZE_TILE, s.W);
		int const je = std::min((tj + 1) * TIBHAZE_TILE, s.H);
		for (int j = tj * TIBHAZE_TILE; j < je; j++) {
			size_t const rowbase = static_cast<size_t>(j) * s.W;
			for (int i = ti * TIBHAZE_TILE; i < ie; i++) {
				size_t const k = rowbase + i;
				int const g0 = a0[k];
				int const g1 = a1[k];
				int const g2 = a2[k];
				int const tot = g0 + g1 + g2;
				if (tot == 0) {
					continue;
				}
				int const lvl = s.Lut[std::min(tot, TIBHAZE_LUT_SIZE - 1)];
				if (lvl == 0) {
					continue;
				}
				int const r = (g0 * TibHaze_Color[0][0] + g1 * TibHaze_Color[1][0] + g2 * TibHaze_Color[2][0]) / tot;
				int const g = (g0 * TibHaze_Color[0][1] + g1 * TibHaze_Color[1][1] + g2 * TibHaze_Color[2][1]) / tot;
				int const b = (g0 * TibHaze_Color[0][2] + g1 * TibHaze_Color[1][2] + g2 * TibHaze_Color[2][2]) / tot;
				out[k] = (static_cast<uint32_t>((r * lvl) >> 8) << 16) | (static_cast<uint32_t>((g * lvl) >> 8) << 8) | static_cast<uint32_t>((b * lvl) >> 8);
			}
		}
	}

	/*
	 * Bilinear upsample: quad (i, j) spans the 4x4 pixels between samples i..i+1, j..j+1.
	 */
	int const clip_r = clip.X + clip.Width - 1;
	int const clip_b = clip.Y + clip.Height - 1;
	for (int t : s.Tiles) {
		int const ti = t % s.TW;
		int const tj = t / s.TW;
		int const ie = std::min((ti + 1) * TIBHAZE_TILE, s.W - 1);
		int const je = std::min((tj + 1) * TIBHAZE_TILE, s.H - 1);
		for (int j = tj * TIBHAZE_TILE; j < je; j++) {
			int const py0 = origin_y + j * TIBHAZE_SCALE;
			if (py0 > clip_b || py0 + TIBHAZE_SCALE - 1 < clip.Y) {
				continue;
			}
			for (int i = ti * TIBHAZE_TILE; i < ie; i++) {
				size_t const k = static_cast<size_t>(j) * s.W + i;
				uint32_t const c00 = out[k];
				uint32_t const c10 = out[k + 1];
				uint32_t const c01 = out[k + s.W];
				uint32_t const c11 = out[k + s.W + 1];
				if ((c00 | c10 | c01 | c11) == 0) {
					continue;
				}
				int const px0 = origin_x + i * TIBHAZE_SCALE;
				if (px0 > clip_r || px0 + TIBHAZE_SCALE - 1 < clip.X) {
					continue;
				}
				int const r00 = (c00 >> 16) & 0xFF, g00 = (c00 >> 8) & 0xFF, b00 = c00 & 0xFF;
				int const r10 = (c10 >> 16) & 0xFF, g10 = (c10 >> 8) & 0xFF, b10 = c10 & 0xFF;
				int const r01 = (c01 >> 16) & 0xFF, g01 = (c01 >> 8) & 0xFF, b01 = c01 & 0xFF;
				int const r11 = (c11 >> 16) & 0xFF, g11 = (c11 >> 8) & 0xFF, b11 = c11 & 0xFF;
				int const xs = std::max(0, clip.X - px0);
				int const xe = std::min(TIBHAZE_SCALE - 1, clip_r - px0);
				int const ys = std::max(0, clip.Y - py0);
				int const ye = std::min(TIBHAZE_SCALE - 1, clip_b - py0);
				for (int fy = ys; fy <= ye; fy++) {
					// Left and right edge colours of this row, scaled by 4.
					int const lr = r00 * (TIBHAZE_SCALE - fy) + r01 * fy;
					int const lg = g00 * (TIBHAZE_SCALE - fy) + g01 * fy;
					int const lb = b00 * (TIBHAZE_SCALE - fy) + b01 * fy;
					int const rr = r10 * (TIBHAZE_SCALE - fy) + r11 * fy;
					int const rg = g10 * (TIBHAZE_SCALE - fy) + g11 * fy;
					int const rb = b10 * (TIBHAZE_SCALE - fy) + b11 * fy;
					unsigned short * line = reinterpret_cast<unsigned short *>(reinterpret_cast<char *>(buffer) + static_cast<ptrdiff_t>(py0 + fy) * pitch) + (px0 + xs);
					for (int fx = xs; fx <= xe; fx++) {
						int const ar = (lr * (TIBHAZE_SCALE - fx) + rr * fx) >> 4;
						int const ag = (lg * (TIBHAZE_SCALE - fx) + rg * fx) >> 4;
						int const ab = (lb * (TIBHAZE_SCALE - fx) + rb * fx) >> 4;
						if ((ar | ag | ab) == 0) {
							continue;
						}
						unsigned int const p = line[fx - xs];
						int const r8 = (p >> 8) & 0xF8;
						int const g8 = (p >> 3) & 0xFC;
						int const b8 = (p << 3) & 0xF8;
						int const nr = r8 + ((ar * (255 - r8)) >> 8);
						int const ng = g8 + ((ag * (255 - g8)) >> 8);
						int const nb = b8 + ((ab * (255 - b8)) >> 8);
						line[fx - xs] = static_cast<unsigned short>(((nr & 0xF8) << 8) | ((ng & 0xFC) << 3) | (nb >> 3));
					}
				}
			}
		}
	}

	// Leave the grid clean: only the touched tiles hold data.
	for (int t : s.Tiles) {
		int const ti = t % s.TW;
		int const tj = t / s.TW;
		int const i0 = ti * TIBHAZE_TILE;
		int const n = std::min((ti + 1) * TIBHAZE_TILE, s.W) - i0;
		int const je = std::min((tj + 1) * TIBHAZE_TILE, s.H);
		for (int j = tj * TIBHAZE_TILE; j < je; j++) {
			size_t const k = static_cast<size_t>(j) * s.W + i0;
			for (int sp = 0; sp < 3; sp++) {
				std::fill_n(s.Acc[sp].data() + k, n, static_cast<uint16_t>(0));
			}
			std::fill_n(out + k, n, 0u);
		}
		s.TileMark[t] = 0;
	}
	s.Tiles.clear();
}


/// <summary>
/// Drops any haze accumulated this frame without drawing it (composite not drawable).
/// </summary>
static void TibHaze_Discard(void)
{
	TibHazeState & s = _TibHaze;
	for (int t : s.Tiles) {
		int const ti = t % s.TW;
		int const tj = t / s.TW;
		int const i0 = ti * TIBHAZE_TILE;
		int const n = std::min((ti + 1) * TIBHAZE_TILE, s.W) - i0;
		int const je = std::min((tj + 1) * TIBHAZE_TILE, s.H);
		for (int j = tj * TIBHAZE_TILE; j < je; j++) {
			size_t const k = static_cast<size_t>(j) * s.W + i0;
			for (int sp = 0; sp < 3; sp++) {
				std::fill_n(s.Acc[sp].data() + k, n, static_cast<uint16_t>(0));
			}
		}
		s.TileMark[t] = 0;
	}
	s.Tiles.clear();
}


struct CompareCpuPostSnapshot {
	Rect Clip;
	std::vector<TacticalGlow> Glows;
	bool HasHaze = false;
	int HazePeak = 0;
	int HazeOriginX = 0;
	int HazeOriginY = 0;
	int WorldX0 = 0;
	int WorldY0 = 0;
	std::vector<GpuHazeSource> HazeSources;
};
static CompareCpuPostSnapshot _CompareSnapshot;
static std::vector<GpuHazeSource> _GpuHazeSources;
static std::vector<GpuGlow> _GpuGlows;

static void Tactical_Apply_Compare_Cpu_Post(unsigned short * buffer, int pitch, int /*clip_x*/, int /*clip_y*/, int /*clip_w*/, int /*clip_h*/)
{
	if (buffer == NULL || !_CompareSnapshot.Clip.Is_Valid()) {
		return;
	}
	if (!_GlowFalloffReady) {
		Glow_Build_Falloff();
	}
	if (_CompareSnapshot.HasHaze && !_CompareSnapshot.HazeSources.empty()) {
		TibHaze_Begin(_CompareSnapshot.Clip, _CompareSnapshot.WorldX0, _CompareSnapshot.WorldY0, _CompareSnapshot.HazePeak);
		for (GpuHazeSource const & s : _CompareSnapshot.HazeSources) {
			TibHaze_Splat(s.AbsX, s.AbsY, s.Species, s.Weight);
		}
		TibHaze_Resolve(buffer, pitch, _CompareSnapshot.Clip, _CompareSnapshot.HazeOriginX, _CompareSnapshot.HazeOriginY);
	}
	for (int gi = static_cast<int>(_CompareSnapshot.Glows.size()) - 1; gi >= 0; gi--) {
		Glow_Draw(buffer, pitch, _CompareSnapshot.Clip, _CompareSnapshot.Glows[gi]);
	}
}

#ifdef _DEBUG
bool DrawOccupierLinks = false;
bool OccupationBitPrint = false;
bool PassabilityPrint = false;
#endif


Rect TacticalDimensions(0,0,0,0);	/// the rectangle the tactical view occupies, set by Set_View_Dimensions
std::vector<Tactical::Selectable> Tactical::SelectableObjects;


DynamicVectorClass<DirtyAreaStruct> Tactical::DirtyAreas;

DynamicVectorClass<ShadowControlClass *> Tactical::ShadowControls;


/// <summary>
/// Constructs the tactical map and prepares its coordinate transforms.
/// This routine builds the forward and inverse isometric projections that the view uses to
/// move between world coordinates and screen pixels, and publishes the new object as the
/// global tactical map that the rest of the game talks to.
/// </summary>
Tactical::Tactical(void) :
	LastAIFrame(-1),
	field_58(0),
	field_59(0),
	TacPixelX(0),
	TacPixelY(0),
	LastTacPixelX(0),
	LastTacPixelY(0),
	ZoomFactor(1.0),
	MoveFrom(COORD_NONE),
	MoveTo(COORD_NONE),
	MoveSpeed(0),
	MoveFactor(0),
	TacticalCoord(0,0),
	LastTacticalCoord(0,0),
	DesiredTacticalCoord(0,0),
	IsFirstRender(true),
	IsToRedraw(false),
	IsSnapshotPlayAreaOnly(false),
	UnusedBool(false),
	VisibleCellRect(RECT_NONE),
	RubberBandStart(0,0),
	RubberBandEnd(0,0),
	WaypointAnimCounter(0),
	WaypointAnimTimer(),
	VisualModeBannerTimer(0)
{
	VisualModeBannerText[0] = '\0';
	ScreenText[0] = '\0';
	_OccluderGeneration++;

	CoordToPixelMatrix.Make_Identity();
	CoordToPixelMatrix.Rotate_X(RAD_60);
	CoordToPixelMatrix.Rotate_Z(RAD_45);
	CoordToPixelMatrix.Scale(ISO_TILE_PIXEL_W / CELL_LEPTON_DIAG);

	/*
	 * PixelToCoordMatrix is the inverse isometric projection: it maps a screen-pixel offset
	 * (relative to the tactical view origin) back to world-lepton XY. Pixel X is scaled by the
	 * cell-height ratio and pixel Y by the cell-width ratio; the first row sums the two terms
	 * (world X) and the second row takes their difference (world Y).
	 */
	float x_scale = (float)(CELL_LEPTON_W / CELL_PIXEL_W) + 0.6667f;
	float y_scale = (float)(CELL_LEPTON_H / CELL_PIXEL_H) + 0.3333302f;
	PixelToCoordMatrix.Set(
		 y_scale, x_scale, 0.0f, 0.0f,
		-y_scale, x_scale, 0.0f, 0.0f,
		 0.0f,    0.0f,    1.0f, 0.0f);

	TacticalMap = this;
}


/// <summary>
/// Destroys the tactical map and drops the global pointer to it.
/// </summary>
Tactical::~Tactical(void)
{
	TacticalMap = NULL;
}


/*
 * Coordinate conversion pipeline.
 * The tactical view maps between four spaces:
 * Cell             - integer map grid cell.
 * Coord            - world position in leptons (CELL_LEPTON per cell); Z is height.
 * Pixel            - screen pixel relative to the visible view (TacPixel subtracted).
 * Pixel (absolute) - pixel in the full virtual-map space (no TacPixel offset).
 * Forward (world -> screen):
 * Coord --Rectangular_To_Isometric--> iso-leptons --/CELL_LEPTON-->
 * absolute pixel --(Z lift)--> --(- TacPixel)--> screen pixel
 * Rectangular_To_Isometric  - pure 45-degree grid->diamond rotation (no scale/offset).
 * Coord_To_Pixel_Absolute   - Coord -> absolute pixel (rotation + lepton->pixel + Z lift).
 * Coord_To_Pixel            - Coord -> screen pixel (+ visibility test); subtracts TacPixel.
 * Z_Lepton_To_Pixel         - height lepton -> vertical pixel lift.
 * Inverse (screen -> world):
 * Pixel_To_Lepton           - absolute pixel -> world-lepton XY (applies PixelToCoordMatrix).
 * Pixel_To_Coord(_Absolute) - pixel -> Coord; the non-absolute form adds TacPixel first.
 * Pixel_To_Cell             - screen pixel -> Cell.
 * Pixel_To_Z_Lepton         - vertical pixel -> height lepton.
 * Coord_To_Cell - height-aware coord -> cell (picking).
 * Only the inverse uses a matrix (PixelToCoordMatrix); the forward path uses the integer
 * Rectangular_To_Isometric. CoordToPixelMatrix is the forward matrix but is currently unused.
 */


/// <summary>
/// Rotates a rectangular grid point onto the isometric axes.
/// This is the low level projection routine that the Coord to pixel conversions are built
/// from. The result keeps whatever scale went in, so leptons come back as leptons.
/// </summary>
/// <param name="point">The rectangular grid point, in lepton or cell units.</param>
/// <returns>Returns with the point rotated onto the isometric screen axes.</returns>
Point2D Tactical::Rectangular_To_Isometric(Point2D point)
{
	Point2D iso;
	iso.X = point.X * ISO_TILE_PIXEL_W / 2;
	iso.Y = point.X * ISO_TILE_PIXEL_H / 2;
	iso.X += point.Y * ISO_TILE_PIXEL_W / -2;
	iso.Y += point.Y * ISO_TILE_PIXEL_H / 2;
	return(iso);
}


/// <summary>
/// Projects a world Coord to an absolute (virtual-space) screen pixel: isometric rotation,
/// lepton-to-pixel divide, then a Z-height lift. Unlike Coord_To_Pixel it does not subtract the
/// tactical-view origin, so the result is in absolute pixel space.
/// </summary>
/// <param name="coord">World coordinate in leptons (X, Y, Z).</param>
/// <returns>Absolute screen-pixel position.</returns>
Point2D Tactical::Coord_To_Pixel_Absolute(Coord const & coord)
{
	Point2D pixel = Rectangular_To_Isometric(Point2D(coord.X, coord.Y));
	pixel.X /= CELL_LEPTON;
	pixel.Y /= CELL_LEPTON;
	pixel.Y -= Z_Lepton_To_Pixel(coord.Z);
	return(pixel);
}


/// <summary>
/// Projects a height-less world point to an absolute screen pixel.
/// This is the flat companion to the Coord form, for callers that have no height to lift by.
/// The tactical view origin is not subtracted, so the result is in absolute pixel space.
/// </summary>
/// <param name="point">The world point, in leptons.</param>
/// <returns>Returns with the absolute screen-pixel position.</returns>
Point2D Tactical::Coord_To_Pixel_Absolute(Point2D const & point)
{
	Point2D pixel = Rectangular_To_Isometric(point);
	pixel /= CELL_LEPTON;
	int lift = Z_Lepton_To_Pixel(0);
	return(pixel);
}


/// <summary>
/// Inverse projection primitive: maps an absolute screen pixel back to world-lepton XY by applying
/// PixelToCoordMatrix. Drops Z. Backs Pixel_To_Coord and Pixel_To_Coord_Absolute.
/// </summary>
/// <param name="pixel">Absolute screen-pixel position.</param>
/// <returns>World-lepton XY (no height).</returns>
Point2D Tactical::Pixel_To_Lepton(Point2D const & pixel)
{
	Vector3 vector(pixel.X, pixel.Y, 0.0);
	vector = PixelToCoordMatrix * vector;
	return(Point2D(vector.X, vector.Y));
}


/// <summary>
/// Converts a height in leptons into a vertical pixel lift.
/// This routine is used by the coordinate conversions to raise an object off the ground plane
/// of the isometric view by its height.
/// </summary>
/// <returns>Returns with the number of pixels the object should be lifted by.</returns>
int Tactical::Z_Lepton_To_Pixel(LEPTON lepton)
{
	int fudge = 0;

	static double pixels_per_lepton = ISO_TILE_PIXEL_W / CELL_LEPTON_DIAG;
	static double z_pixels_per_lepton = std::sin(RAD_60) * pixels_per_lepton;

	if (lepton >= (CELL_LEPTON * 3) + (CELL_LEPTON / 2) + 40) {
		fudge = 1;
	}

	return(int(lepton * z_pixels_per_lepton + fudge + 0.5));
}


/// <summary>
/// Converts a vertical pixel lift back into a height in leptons.
/// This is the reverse of Z_Lepton_To_Pixel.
/// </summary>
/// <returns>Returns with the height that the pixel lift stands for.</returns>
LEPTON Tactical::Pixel_To_Z_Lepton(int pixel)
{
	static double z_leptons_per_pixel = CELL_LEPTON_DIAG / (std::sin(RAD_60) * ISO_TILE_PIXEL_W);

	return(LEPTON(z_leptons_per_pixel * (pixel - 0.5)));
}


/***********************************************************************************************
 * DisplayClass::Coord_To_Pixel -- Determines X and Y pixel coordinates.                       *
 *                                                                                             *
 *    This is the routine that figures out the location on the screen for                      *
 *    a specified coordinate. It is one of the fundamental routines                            *
 *    necessary for rendering the game objects. It performs some quick                         *
 *    tests to see if the coordinate is in a visible region and returns                        *
 *    this check as a boolean value.                                                           *
 *                                                                                             *
 * INPUT:   coord -- The coordinate to check.                                                  *
 *                                                                                             *
 *          x,y   -- Reference to the pixel coordinates that this                              *
 *                   coordinate would be when rendered.                                        *
 *                                                                                             *
 * OUTPUT:  bool; Is this coordinate in a visible portion of the map?                          *
 *                                                                                             *
 * WARNINGS:   If the coordinate is not in a visible portion of the                            *
 *             map, then this X and Y parameters are not set.                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   05/14/1994 JLB : Created.                                                                 *
 *   12/15/1994 JLB : Converted to member function.                                            *
 *   01/07/1995 JLB : Uses inline functions to extract coord components.                       *
 *   08/09/1995 JLB : Uses new coordinate system.                                              *
 *=============================================================================================*/
static int _CoordExtraEdgeTop = 0;
static int _CoordExtraEdgeBottom = 0;

struct CoordEdgeZoneScope
{
	int PrevTop;
	int PrevBottom;
	CoordEdgeZoneScope(int extra_top, int extra_bottom)
		: PrevTop(_CoordExtraEdgeTop), PrevBottom(_CoordExtraEdgeBottom)
	{
		_CoordExtraEdgeTop = std::max(0, extra_top);
		_CoordExtraEdgeBottom = std::max(0, extra_bottom);
	}
	~CoordEdgeZoneScope(void)
	{
		_CoordExtraEdgeTop = PrevTop;
		_CoordExtraEdgeBottom = PrevBottom;
	}
};

static bool _FpsGatherActive = false;

void Tactical_Set_Fps_Gather(bool on)
{
	_FpsGatherActive = on;
}

bool Tactical_Is_Fps_Gather(void)
{
	return(_FpsGatherActive);
}
bool Tactical::Coord_To_Pixel(Coord const & coord, Point2D & pixel)
{
	pixel = Coord_To_Pixel_Absolute(coord);
	pixel -= Point2D(TacPixelX, TacPixelY);

	// Zero except while the tactical draw loop renders a smoothed mobile object.
	pixel += RenderInterp::DrawOffset;

	if (_FpsGatherActive) {
		return(true);
	}

	int const edge_w = ISO_TILE_PIXEL_W * 6;
	int const edge_h = ISO_TILE_PIXEL_H * 6;

	if (pixel.X < -edge_w) {
		return(false);
	}

	if (pixel.X > TacticalDimensions.Width + edge_w) {
		return(false);
	}

	if (pixel.Y < -(edge_h + _CoordExtraEdgeTop)) {
		return(false);
	}

	if (pixel.Y > TacticalDimensions.Height + edge_h + _CoordExtraEdgeBottom) {
		return(false);
	}

	return(true);
}


/***********************************************************************************************
 * DisplayClass::Pixel_To_Coord -- converts screen coord to COORDINATE                         *
 *                                                                                             *
 * INPUT:                                                                                      *
 *      x,y      pixel coordinates to convert                                                  *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *      COORDINATE of pixel                                                                    *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *      none.                                                                                  *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/09/1994 BR : Created.                                                                  *
 *   12/06/1994 JLB : Uses map dimension variables in display class.                           *
 *   12/10/1994 JLB : Uses union to speed building coordinate value.                           *
 *=============================================================================================*/
Coord Tactical::Pixel_To_Coord(Point2D const & pixel)
{
	/*
	**	If pixel coordinate is over the tactical map, then translate it into a coordinate
	**	value. If not, then just return with NULL.
	*/
	if (pixel.X < TacticalDimensions.Width && pixel.Y < TacticalDimensions.Height + TacticalDimensions.Y) {

		/*
		**	Normalize the pixel coordinates to be relative to the upper left corner
		**	of the tactical map. The coordinates are expressed in leptons.
		*/
		Point2D lepton = Pixel_To_Lepton(pixel + Point2D(TacPixelX, TacPixelY));
		return(Coord(lepton.X, lepton.Y, 0));
	}

	return(COORD_NONE);
}


/// <summary>
/// Converts an absolute screen pixel into a world coordinate.
/// Unlike Pixel_To_Coord, the pixel is taken to already be in absolute (virtual map) space,
/// so the tactical view origin is not added to it first. Structures place their animations
/// with this, so the size of the view has no part in the answer.
/// </summary>
/// <param name="pixel">The absolute pixel position to convert.</param>
/// <returns>Returns with the world coordinate.</returns>
Coord Tactical::Pixel_To_Coord_Absolute(Point2D const & pixel)
{
	Point2D lepton = Pixel_To_Lepton(pixel);
	return(Coord(lepton.X, lepton.Y, 0));
}


/// <summary>
/// Starts a smooth scroll of the tactical view toward a coordinate.
/// This routine is used by the trigger system to pan the view to a point of interest. Only
/// the destination and rate are recorded here; the AI routine walks the view there a step at
/// a time over the following frames.
/// </summary>
/// <param name="coord">The coordinate to scroll the view to.</param>
/// <param name="speed">The scroll speed setting to travel at.</param>
void Tactical::Setup_Trigger_Scroll(Coord const & coord, int speed)
{
	if (speed >= SCROLL_SPEED_COUNT) {
		return;
	}

	static float _speeds[SCROLL_SPEED_COUNT] = {
		0.0015f,
		0.0030f,
		0.0075f,
		0.0300f,
		0.0600f
	};

	Map.Break_Follow_Mode();

	Point2D to;
	Coord_To_Pixel(coord, to);
	to.X += TacPixelX;
	to.Y += TacPixelY;

	if (speed < 0) {
		MoveFactor = 0.0f;
		MoveSpeed = 0.0f;
		MoveTo = Point2D(0, 0);
		MoveFrom = Point2D(0, 0);
		Set_Tactical_Position(to);
		return;
	}

	MoveFactor = 0;
	MoveSpeed = _speeds[speed];
	MoveTo = to;
	MoveFrom = TacticalCoord;
}


/// <summary>
/// Handles the per-frame housekeeping of the tactical view.
/// This routine carries a trigger-driven scroll one step closer to its destination, ticks the
/// waypoint path animation along, and applies any view position that was asked for since the
/// last frame.
/// </summary>
/// <remarks>It is harmless to call this routine more than once in a game frame; only the
/// first call moves anything.</remarks>
void Tactical::AI(void)
{
	bool coordchanged = false;

	if (Session.Play) {
		return;
	}

	if (LastAIFrame != Frame) {

		if (VisualModeBannerTimer > 0) {
			VisualModeBannerTimer--;
			IsToRedraw = true;
		}

		if (ScenarioActive) {
			if (MoveTo != COORD_NONE && MoveSpeed != 0) {
				MoveFactor += MoveSpeed;
				if (MoveFactor > 1.0) {
					MoveFactor = 1.0;
				}

				Point2D move = Lerp(MoveFrom, MoveTo, MoveFactor);

				if (MoveFactor >= 1.0) {
					MoveTo = Point2D(0,0);
					MoveFrom = Point2D(0,0);
					MoveSpeed = 0;
					MoveFactor = 0;
				}

				Set_Tactical_Position(move);
				coordchanged = true;
			}
		}

		if (WaypointAnimTimer == 0) {
			WaypointAnimTimer = Rule->WaypointAnimationSpeed;
			WaypointAnimCounter++;
		}
	}

	LastAIFrame = Frame;

	if (DesiredTacticalCoord != TacticalCoord && !coordchanged) {
		Set_Tactical_Position(DesiredTacticalCoord);
	}
}


/// <summary>
/// Triggers a brief on-screen banner notifying the player of visual mode changes.
/// </summary>
/// <param name="message">The banner text to display.</param>
void Tactical::Flash_Visual_Mode_Banner(char const * message)
{
	if (message != NULL) {
		strncpy(VisualModeBannerText, message, sizeof(VisualModeBannerText) - 1);
		VisualModeBannerText[sizeof(VisualModeBannerText) - 1] = '\0';
		VisualModeBannerTimer = 15 * 3;
		IsToRedraw = true;
	}
}


/// <summary>
/// Registers a region of the tactical view as needing a redraw.
/// This routine is called by anything that changes the look of the map. Where an area already
/// on the list can absorb the new one more cheaply than tracking both, the two are merged, so
/// that the render passes have as few regions to walk over as possible.
/// </summary>
/// <param name="area">The region of the view that has to be redrawn.</param>
/// <param name="refresh_shroud">Does the shroud and alpha lighting over the area need refreshing too?</param>
void Tactical::Register_Dirty_Area(Rect area, bool refresh_shroud)
{
	int best_index = -1;
	int best = 0x7FFFFFFF;

	for (int i = 0; i < DirtyAreas.Count(); i++) {

		Rect rect = DirtyAreas[i].Area;
		Rect inter = Intersect(rect, area);
		Rect whole = Union(rect, area);

		if (inter.Is_Valid()) {
			if (inter == area) {
				if (!refresh_shroud || DirtyAreas[i].IsToRefreshShroud) {
					return;
				}
			} else if (inter == rect) {
				if (refresh_shroud || !DirtyAreas[i].IsToRefreshShroud) {
					DirtyAreas.Delete_Index(i);
					i--;
				}
			} else {
				int size = whole.Size();
				if (size < (rect.Size() + area.Size()) && size < best) {
					best = size;
					best_index = i;
				}
			}
		}

	}

	if (best_index == -1) {
		DirtyAreas.Add(DirtyAreaStruct(area, refresh_shroud));
	} else {
		DirtyAreas[best_index] = DirtyAreaStruct(Union(area, DirtyAreas[best_index].Area), refresh_shroud || DirtyAreas[best_index].IsToRefreshShroud);
	}
}


void Tactical_noop(int,int,int,int)
{

}


/// <summary>
/// Clears the depth buffer over the parts of the view that are about to be redrawn.
/// This routine is called by Render before the background pass. The registered dirty areas
/// are shifted by the scroll offset and brought back inside the view first, so this routine
/// also discards the areas that have scrolled away entirely.
/// </summary>
/// <param name="fullredraw">Is the whole view being redrawn anyway?</param>
/// <param name="xoff">Horizontal scroll offset to shift the dirty areas by.</param>
/// <param name="yoff">Vertical scroll offset to shift the dirty areas by.</param>
/// <param name="cliprect">The clipping rectangle for the per-cell depth wipes.</param>
void Tactical::Wipe_Depth(bool fullredraw, int xoff, int yoff, Rect const & cliprect)
{
	if (GpuSprite_Skip_Cpu) {
		_CpuBuffersSkipped = true;
		return;
	}
	if (!fullredraw && DirtyAreas.Count()) {
		for (int i = DirtyAreas.Count() - 1; i >= 0; i--) {
			Rect redraw = DirtyAreas[i].Area;
			redraw += Point2D(xoff, yoff);
			redraw = Intersect(TacticalRect - TacticalRect.TopLeft, redraw);
			DirtyAreas[i].Area = redraw;

			if (!redraw.Is_Valid()) {
				DirtyAreas.Delete_Index(i);
			} else {
				DepthBuffer->Update(redraw);
			}
		}
	}

	if (!CellRedraw.empty() && !fullredraw) {
		for (int i = 0; i < (int)CellRedraw.size(); i++) {
			Coord coord = CellRedraw[i]->Cell_Coord();
			coord.Z = 0;
			Point2D pixel;
			Coord_To_Pixel(coord, pixel);
			pixel += Point2D(ISO_TILE_PIXEL_W, ISO_TILE_PIXEL_H) / -2;
			pixel += TacticalRect.TopLeft;

			if (MainWindow) {
				CellRedraw[i]->Wipe_Depth(pixel, cliprect);
			}
		}
	}
}


/// <summary>
/// Fetches the region a cell flagged for redraw (CellRedraw) refreshes in the tile cache.
/// It covers the cell's ground diamond at level zero (the rectangle the stock per-cell passes
/// used) and the cell's tile as drawn at its own height, extra image included. Draw_Tiles(Cell)
/// clips the tiles it repaints to this region and Render_Overlays repaints the overlays over
/// the same region, so no tile can be laid over overlay artwork (a high bridge's railing, say)
/// that is not then drawn back on top.
/// </summary>
/// <param name="tactical">The tactical view the cell is drawn in.</param>
/// <param name="cell">The cell flagged for redraw.</param>
/// <returns>Returns with the region in tile-cache pixels, clipped to the tactical view.</returns>
/*
 * Worker threads find, the game thread acts. A walk of the cells in view that draws only a few of them hands
 * its rows to the workers (renderjobs.h), which list the cells that can have something to do; the game thread
 * then treats each listed cell exactly as the walk did, in the walk's order. What a worker runs may only read,
 * and never through Map[] for a cell off the cell array (that writes the map's scratch cell): it lists such a
 * cell and leaves the question to the game thread.
 */
struct alignas(64) FoundCells
{
	std::vector<Cell> Cells;
};


/// Lists what row(0 .. count - 1, list) appends, row after row, with the rows cut into parts for the workers.
template <class Row> static void Find_Row_Cells(int count, int parts, Row const & row, std::vector<Cell> & out)
{
	static std::vector<FoundCells> found;
	if (found.size() < static_cast<size_t>(parts)) {
		found.resize(static_cast<size_t>(parts));
	}
	{
		FrameProf::Scope prof_rj(FrameProf::S_Render_Jobs);
		RenderJobs::Run(parts, [&](int part) {
			std::vector<Cell> & list = found[static_cast<size_t>(part)].Cells;
			list.clear();
			int const end = RenderJobs::Band_Begin(count, parts, part + 1);
			for (int k = RenderJobs::Band_Begin(count, parts, part); k < end; k++) {
				row(k, list);
			}
		});
	}
	out.clear();
	for (int part = 0; part < parts; part++) {
		std::vector<Cell> const & list = found[static_cast<size_t>(part)].Cells;
		out.insert(out.end(), list.begin(), list.end());
	}
}


/// Lists the cells of the diagonal band walk from base (as Draw_Tiles walks it; last row first when reversed) that pass the test.
template <class Test> static void Find_Band_Cells(Cell const & base, int xcount, int ycount, bool reversed, int parts, Test const & test, std::vector<Cell> & out)
{
	Find_Row_Cells(ycount, parts, [&](int k, std::vector<Cell> & list) {
		int const iy = reversed ? ycount - 1 - k : k;
		Cell cell = base + Cell(iy / 2, (iy + 1) / 2);
		for (int ix = xcount; ix > 0; ix--) {
			if (test(cell)) {
				list.push_back(cell);
			}
			cell += Cell(1, -1);
		}
	}, out);
}


static Rect Cell_Redraw_Region(Tactical & tactical, CellClass const & cell)
{
	Coord coord = Coord_Whole(Coord(cell.CellID));
	Point2D pixel;
	tactical.Coord_To_Pixel(coord, pixel);

	Rect rect;
	rect.X = pixel.X - ISO_TILE_PIXEL_W / 2;
	rect.Y = pixel.Y + TacticalRect.Y;
	rect.Width = ISO_TILE_PIXEL_W;
	rect.Height = ISO_TILE_PIXEL_H;

	Rect tile = cell.Cell_Render_Rect();
	if (tile.Is_Valid()) {
		rect = Union(rect, tile);
	}
	return(Intersect(TacticalRect, rect));
}


/// <summary>
/// Renders the iso tiles that need refreshing this frame.
/// This routine is called by Render as part of the background pass. The cells flagged for
/// redraw and the registered dirty areas are refreshed, along with either the whole view or
/// only the strips that have just scrolled into it.
/// </summary>
/// <param name="xpanrect">The strip that scrolled in horizontally, if there is one.</param>
/// <param name="ypanrect">The strip that scrolled in vertically, if there is one.</param>
/// <param name="fullredraw">Redraw the whole view rather than just the scrolled strips?</param>
void Tactical::Render_Tiles(Rect const & xpanrect, Rect const & ypanrect, bool fullredraw)
{
	/*
	 * Either the whole view, or just the strips the pan exposed.
	 */
	if (fullredraw) {
		Draw_Tiles(TacticalRect, TacticalRect);
	} else {
		/*
		 * Clip to the strip itself, as upstream does. Everything outside the strip was blitted
		 * across from the cache and is still valid; the overlay, terrain, building and shadow
		 * passes only repaint the strip. Clipping the tiles to the whole view let tiles that
		 * merely touch the strip paint over cached artwork beyond it -- most visibly the far
		 * railing of high bridges, which is drawn well above its cells and came out cut into
		 * stepped blocks after scrolling.
		 */
		if (xpanrect.Is_Valid()) {
			if (!GpuSprite_Skip_Cpu) LogicalSurface->Fill_Rect(xpanrect, TBLACK);
			Draw_Tiles(xpanrect, xpanrect);
		}
		if (ypanrect.Is_Valid()) {
			if (!GpuSprite_Skip_Cpu) LogicalSurface->Fill_Rect(ypanrect, TBLACK);
			Draw_Tiles(ypanrect, ypanrect);
		}
	}

	/*
	 * The cells that were flagged for redraw.
	 */
	if (!CellRedraw.empty() && !fullredraw) {
		for (int i = 0; i < (int)CellRedraw.size(); i++) {
			Coord coord = Coord_Whole(Coord(CellRedraw[i]->Fetch_CellID()));
			Point2D pixel;
			Coord_To_Pixel(coord, pixel);

			Rect rect;
			rect.X = pixel.X - ISO_TILE_PIXEL_W / 2;
			rect.Y = pixel.Y;
			rect.Width = ISO_TILE_PIXEL_W;
			rect.Height = ISO_TILE_PIXEL_H;
			rect.Y += TacticalRect.Y;

			Rect inter = Intersect(TacticalRect, rect);

			if (inter.Is_Valid()) {
				Rect region = Cell_Redraw_Region(*this, *CellRedraw[i]);
				if (region.Is_Valid()) {
					Draw_Tiles(CellRedraw[i]->Fetch_CellID(), region);
				}
			}
		}
	}

	/*
	 * The areas that were registered as dirty.
	 */
	if (DirtyAreas.Count() && !fullredraw) {
		for (int j = DirtyAreas.Count() - 1; j >= 0; j--) {
			Rect redraw = DirtyAreas[j].Area;
			redraw.Y += TacticalRect.Y;
			redraw = Intersect(TacticalRect, redraw);

			if (redraw.Is_Valid()) {
				Draw_Tiles(redraw, redraw);
			}
		}
	}
}


/// <summary>
/// Renders the iso tile shadows that need refreshing this frame.
/// This routine is called by Render as part of the background pass. The cells flagged for
/// redraw and the registered dirty areas are refreshed, along with either the whole view or
/// only the strips that have just scrolled into it.
/// </summary>
/// <param name="xpanrect">The strip that scrolled in horizontally, if there is one.</param>
/// <param name="ypanrect">The strip that scrolled in vertically, if there is one.</param>
/// <param name="fullredraw">Redraw the whole view rather than just the scrolled strips?</param>
void Tactical::Render_Tile_Shadows(Rect const & xpanrect, Rect const & ypanrect, bool fullredraw)
{
	/*
	 * Either the whole view, or just the strips the pan exposed.
	 */
	if (fullredraw) {
		Draw_Tile_Shadows(TacticalRect, TacticalRect);
	} else {
		if (xpanrect.Is_Valid()) {
			Draw_Tile_Shadows(xpanrect, xpanrect);
		}
		if (ypanrect.Is_Valid()) {
			Draw_Tile_Shadows(ypanrect, ypanrect);
		}
	}

	/*
	 * The cells that were flagged for redraw.
	 */
	if (!CellRedraw.empty() && !fullredraw) {
		for (int i = 0; i < (int)CellRedraw.size(); i++) {
			Coord coord = Coord_Whole(Coord(CellRedraw[i]->Fetch_CellID()));
			Point2D pixel;
			Coord_To_Pixel(coord, pixel);

			Rect rect;
			rect.X = pixel.X - ISO_TILE_PIXEL_W / 2;
			rect.Y = pixel.Y;
			rect.Width = ISO_TILE_PIXEL_W;
			rect.Height = ISO_TILE_PIXEL_H;
			rect.Y += TacticalRect.Y;

			Rect inter = Intersect(TacticalRect, rect);

			if (inter.Is_Valid()) {
				Draw_Tile_Shadows(inter, inter);
			}
		}
	}

	/*
	 * The areas that were registered as dirty.
	 */
	if (DirtyAreas.Count()) {
		for (int j = DirtyAreas.Count() - 1; j >= 0; j--) {
			Rect redraw = DirtyAreas[j].Area;
			redraw.Y += TacticalRect.Y;
			redraw = Intersect(TacticalRect, redraw);

			if (redraw.Is_Valid()) {
				Draw_Tile_Shadows(redraw, redraw);
			}
		}
	}
}


/// <summary>
/// Renders the cell overlays that need refreshing this frame.
/// This routine is called by Render as part of the background pass. The cells flagged for
/// redraw and the registered dirty areas are refreshed, along with either the whole view or
/// only the strips that have just scrolled into it.
/// </summary>
/// <param name="xpanrect">The strip that scrolled in horizontally, if there is one.</param>
/// <param name="ypanrect">The strip that scrolled in vertically, if there is one.</param>
/// <param name="fullredraw">Redraw the whole view rather than just the scrolled strips?</param>
void Tactical::Render_Overlays(Rect const & xpanrect, Rect const & ypanrect, bool fullredraw)
{
	/*
	 * Either the whole view, or just the strips the pan exposed.
	 */
	if (fullredraw) {
		Draw_Overlays(TacticalRect);
	} else {
		if (xpanrect.Is_Valid()) {
			Draw_Overlays(xpanrect);
		}
		if (ypanrect.Is_Valid()) {
			Draw_Overlays(ypanrect);
		}
	}

	/*
	 * The cells that were flagged for redraw.
	 */
	if (!CellRedraw.empty() && !fullredraw) {
		for (int i = 0; i < (int)CellRedraw.size(); i++) {
			Coord coord = Coord_Whole(Coord(CellRedraw[i]->Fetch_CellID()));
			Point2D pixel;
			Coord_To_Pixel(coord, pixel);

			Rect rect;
			rect.X = pixel.X - ISO_TILE_PIXEL_W / 2;
			rect.Y = pixel.Y;
			rect.Width = ISO_TILE_PIXEL_W;
			rect.Height = ISO_TILE_PIXEL_H;
			rect.Y += TacticalRect.Y;

			/*
			 * Render_Tiles repainted the tiles over Cell_Redraw_Region, so the overlays are
			 * drawn back over that same region (a high bridge's railing hangs well above the
			 * cells it crosses). Fall back to the ground rectangle off the view.
			 */
			Rect region = Cell_Redraw_Region(*this, *CellRedraw[i]);
			Draw_Overlays(region.Is_Valid() ? region : rect);
		}
	}

	/*
	 * The areas that were registered as dirty.
	 */
	if (DirtyAreas.Count() && !fullredraw) {
		for (int i = DirtyAreas.Count() - 1; i >= 0; i--) {
			Rect redraw = DirtyAreas[i].Area;
			redraw.Y += TacticalRect.Y;
			redraw = Intersect(TacticalRect, redraw);

			if (redraw.Is_Valid()) {
				Draw_Overlays(redraw);
			}
		}
	}
}


void Tactical::Render_Tiberium_Radiance(Rect const & xpanrect, Rect const & ypanrect, bool fullredraw)
{
}

void Tactical::Draw_Tiberium_Radiance(Rect const & area)
{
}


/// <summary>
/// Renders the fogged object images that need refreshing this frame.
/// This routine is called by Render as part of the background pass. The cells flagged for
/// redraw and the registered dirty areas are refreshed, along with either the whole view or
/// only the strips that have just scrolled into it.
/// </summary>
/// <param name="xpanrect">The strip that scrolled in horizontally, if there is one.</param>
/// <param name="ypanrect">The strip that scrolled in vertically, if there is one.</param>
/// <param name="fullredraw">Redraw the whole view rather than just the scrolled strips?</param>
void Tactical::Render_Fogged_Objects(Rect const & xpanrect, Rect const & ypanrect, bool fullredraw)
{
	/*
	 * Either the whole view, or just the strips the pan exposed.
	 */
	if (fullredraw) {
		Draw_Fogged_Objects(TacticalRect);
	} else {
		if (xpanrect.Is_Valid()) {
			Draw_Fogged_Objects(xpanrect);
		}
		if (ypanrect.Is_Valid()) {
			Draw_Fogged_Objects(ypanrect);
		}
	}

	/*
	 * The cells that were flagged for redraw.
	 */
	if (!CellRedraw.empty() && !fullredraw) {
		for (int i = 0; i < (int)CellRedraw.size(); i++) {
			Coord coord = Coord_Whole(Coord(CellRedraw[i]->Fetch_CellID()));
			Point2D pixel;
			Coord_To_Pixel(coord, pixel);

			Rect rect;
			rect.X = pixel.X - ISO_TILE_PIXEL_W / 2;
			rect.Y = pixel.Y + TacticalRect.Y;
			rect.Width = ISO_TILE_PIXEL_W;
			rect.Height = ISO_TILE_PIXEL_H;

			Draw_Fogged_Objects(rect);
		}
	}

	/*
	 * The areas that were registered as dirty.
	 */
	if (DirtyAreas.Count()) {
		for (int i = DirtyAreas.Count() - 1; i >= 0; i--) {
			Rect redraw = DirtyAreas[i].Area;
			redraw.Y += TacticalRect.Y;
			redraw = Intersect(TacticalRect, redraw);

			if (redraw.Is_Valid()) {
				Draw_Fogged_Objects(redraw);
			}
		}
	}
}


/*
 * Phase 1 (S1) support: the set of alpha-buffer pixels, relative to a cell's draw point, that
 * one SHROUD.SHP/FOG.SHP frame touches through the cell.cpp alpha routines. Those routines
 * read the frame as raw Width x Height bytes at (Get_Rect().X, Get_Rect().Y) and write every
 * byte other than 0xFE (Draw_Fog_Shape writes a subset: bytes <= 0x7F).
 */
struct ShroudPixelMask {
	int X;
	int Y;
	int Width;
	int Height;
	std::vector<unsigned char> Bits;

	bool Contains(int x, int y) const
	{
		if (x < X || y < Y || x >= X + Width || y >= Y + Height) {
			return(false);
		}
		return(Bits[(y - Y) * Width + (x - X)] != 0);
	}
};


/// <summary>
/// Builds the pixel set one shroud or fog frame writes into the alpha buffer.
/// A frame with no data or an empty rectangle writes nothing and yields an empty set.
/// </summary>
/// <param name="shapes">The shape set (SHROUD.SHP or FOG.SHP).</param>
/// <param name="frame">The frame to examine.</param>
/// <param name="mask">Receives the pixel set.</param>
static void Shroud_Pixel_Set(ShapeSet const * shapes, int frame, ShroudPixelMask & mask)
{
	mask.X = 0;
	mask.Y = 0;
	mask.Width = 0;
	mask.Height = 0;
	mask.Bits.clear();

	if (shapes == NULL || frame < 0 || frame >= shapes->Get_Count()) {
		return;
	}

	Rect rect = shapes->Get_Rect(frame);
	unsigned char const * data = (unsigned char const *)shapes->Get_Data(frame);
	if (data == NULL || rect.Width <= 0 || rect.Height <= 0) {
		return;
	}

	mask.X = rect.X;
	mask.Y = rect.Y;
	mask.Width = rect.Width;
	mask.Height = rect.Height;
	mask.Bits.resize((size_t)rect.Width * rect.Height);
	for (size_t i = 0; i < mask.Bits.size(); ++i) {
		mask.Bits[i] = (data[i] != 0xFE) ? 1 : 0;
	}
}


/// <summary>
/// Proves, once per loaded SHROUD.SHP/FOG.SHP pair, that skipping Clear_Alpha_Tile on a full
/// redraw cannot change the alpha buffer. Two facts are checked: every pixel any shroud or fog
/// frame can write lies inside the clear footprint (SHROUD.SHP frame 0, non-0xFE bytes), and
/// the clear footprints of two different cells never overlap. Together they mean that no
/// cell's clear can touch a pixel written by another cell, so over a buffer already at 127
/// every clear writes 127 onto 127.
/// </summary>
/// <param name="tactical">The tactical map, for the cell-to-pixel projection.</param>
/// <returns>bool; Is it safe to skip the per-cell clear?</returns>
static bool Shroud_Tiles_Are_Disjoint(Tactical & tactical)
{
	static ShapeSet const * _checked_shroud = NULL;
	static ShapeSet const * _checked_fog = NULL;
	static unsigned int _checked_revision = 0u;
	static bool _checked = false;
	static bool _result = false;

	ShapeSet const * shroud = ShroudArt::Shroud();
	ShapeSet const * fog = ShroudArt::Fog();
	unsigned int const revision = ShroudArt::Revision();
	if (shroud == NULL) {
		return(false);
	}
	if (_checked && shroud == _checked_shroud && fog == _checked_fog && revision == _checked_revision) {
		return(_result);
	}
	_checked = true;
	_checked_shroud = shroud;
	_checked_fog = fog;
	_checked_revision = revision;
	_result = false;

	ShroudPixelMask clear;
	Shroud_Pixel_Set(shroud, 0, clear);
	if (clear.Bits.empty()) {
		DebugString("Phase1 S1: SHROUD.SHP frame 0 is empty, per-cell alpha clears kept.\n");
		return(false);
	}

	/*
	 * Containment: every frame of both sets, as either routine may draw it.
	 */
	ShapeSet const * sets[2] = {shroud, fog};
	ShroudPixelMask frame;
	for (int s = 0; s < 2; ++s) {
		if (sets[s] == NULL) {
			continue;
		}
		for (int f = 0; f < sets[s]->Get_Count(); ++f) {
			Shroud_Pixel_Set(sets[s], f, frame);
			for (int y = 0; y < frame.Height; ++y) {
				for (int x = 0; x < frame.Width; ++x) {
					if (frame.Bits[y * frame.Width + x] && !clear.Contains(frame.X + x, frame.Y + y)) {
						DebugString("Phase1 S1: %s frame %d leaves the clear footprint, per-cell alpha clears kept.\n", s == 0 ? "SHROUD.SHP" : "FOG.SHP", f);
						return(false);
					}
				}
			}
		}
	}

	/*
	 * The cell draw points form a lattice, projected exactly as Draw_Shroud does (the view
	 * origin and the half-tile shift are the same for every cell and cancel out).
	 */
	Point2D p00 = tactical.Coord_To_Pixel_Absolute(Coord_Whole(Coord(Cell(0, 0))));
	Point2D p10 = tactical.Coord_To_Pixel_Absolute(Coord_Whole(Coord(Cell(1, 0))));
	Point2D p01 = tactical.Coord_To_Pixel_Absolute(Coord_Whole(Coord(Cell(0, 1))));
	int ux = p10.X - p00.X;
	int uy = p10.Y - p00.Y;
	int vx = p01.X - p00.X;
	int vy = p01.Y - p00.Y;

	static int const _samples[][2] = {{1, 1}, {2, 3}, {7, 5}, {40, 13}, {13, 40}, {200, 150}, {511, 3}};
	for (int i = 0; i < (int)(sizeof(_samples) / sizeof(_samples[0])); ++i) {
		int a = _samples[i][0];
		int b = _samples[i][1];
		Point2D p = tactical.Coord_To_Pixel_Absolute(Coord_Whole(Coord(Cell(a, b))));
		if (p.X - p00.X != a * ux + b * vx || p.Y - p00.Y != a * uy + b * vy) {
			DebugString("Phase1 S1: cell projection is not a lattice, per-cell alpha clears kept.\n");
			return(false);
		}
	}

	long long det = (long long)ux * vy - (long long)uy * vx;
	if (det == 0) {
		return(false);
	}
	long long adet = (det < 0) ? -det : det;

	/*
	 * Two footprints can only meet when the shift between their cells is smaller than the
	 * footprint box on both axes; Cramer's rule bounds the cell offsets that can do that.
	 */
	long long range_a = ((long long)clear.Width * std::abs(vy) + (long long)clear.Height * std::abs(vx)) / adet + 1;
	long long range_b = ((long long)clear.Height * std::abs(ux) + (long long)clear.Width * std::abs(uy)) / adet + 1;

	for (long long a = -range_a; a <= range_a; ++a) {
		for (long long b = -range_b; b <= range_b; ++b) {
			if (a == 0 && b == 0) {
				continue;
			}
			long long dx = a * ux + b * vx;
			long long dy = a * uy + b * vy;
			if (dx <= -clear.Width || dx >= clear.Width || dy <= -clear.Height || dy >= clear.Height) {
				continue;
			}
			for (int y = 0; y < clear.Height; ++y) {
				for (int x = 0; x < clear.Width; ++x) {
					if (clear.Bits[y * clear.Width + x] && clear.Contains(clear.X + x + (int)dx, clear.Y + y + (int)dy)) {
						DebugString("Phase1 S1: neighbouring clear footprints overlap, per-cell alpha clears kept.\n");
						return(false);
					}
				}
			}
		}
	}

	DebugString("Phase1 S1: shroud art is disjoint, full-redraw alpha clears skipped.\n");
	_result = true;
	return(true);
}


/// <summary>
/// Renders the shroud and fog over the view.
/// This routine is called by Render alongside the other layer renderers. The cells flagged
/// for redraw and the registered dirty areas are covered again, along with either the whole
/// view or only the strips that have just scrolled into it.
/// </summary>
/// <param name="xpanrect">The strip that scrolled in horizontally, if there is one.</param>
/// <param name="ypanrect">The strip that scrolled in vertically, if there is one.</param>
/// <param name="cliprect">The clipping rectangle for the per-cell shroud and fog draws.</param>
/// <param name="fullredraw">Redraw the whole view rather than just the scrolled strips?</param>
void Tactical::Render_Shroud(Rect const & xpanrect, Rect const & ypanrect, Rect const & cliprect, bool fullredraw)
{
	BStart(BENCH_SHROUD);
	FrameProf::Scope prof_shroud(FrameProf::S_Shroud);
	EdgeScenery::Refresh();
	ShroudFX_Begin_Shroud_Pass(fullredraw);

	if (!CellRedraw.empty() && !fullredraw) {
		for (int i = 0; i < (int)CellRedraw.size(); i++) {
			Coord coord = CellRedraw[i]->Cell_Coord();
			coord.Z = 0;
			Point2D pixel;
			Coord_To_Pixel(coord, pixel);
			pixel.X += ISO_TILE_PIXEL_W / -2;
			pixel += TacticalRect.TopLeft;

			if (MainWindow) {
				CellRedraw[i]->Draw_Shroud_And_Fog(pixel, cliprect);
			}
			AlphaShapeClass::Draw_In_Area(pixel, cliprect);
		}
	} else if (fullredraw) {
		/*
		 * Phase 1 (S1): on a full redraw Render has just filled the whole alpha buffer with 127
		 * (and Wipe_Depth does nothing to it), so each cell's Clear_Alpha_Tile could only undo
		 * a write made by another cell earlier in this pass. Shroud_Tiles_Are_Disjoint proves
		 * from the loaded art that no such write can land in another cell's footprint, which
		 * makes every clear a no-op. The dirty-area redraws below still clear as before.
		 * GPU world view (skip frames): with ShroudFX replacing the edges no cell stamps a
		 * shroud or fog shape and the alpha shapes are drawn after all cells, so each clear
		 * writes 127 over 127 whatever the art; they are skipped there. ShadowFrame and
		 * FogFrame are still worked out for every cell, as before.
		 */
		bool alpha_is_neutral = GpuSprite_Skip_Cpu && ShroudFX_Replaces_Edges() && AlphaBuffer != NULL;
		if (alpha_is_neutral && !Shroud_Walk_Legacy()) {
#if OPENTS_GPU_TERRAIN
			GpuTerrain_Note_Shroud(ShroudSync::Get(), TacticalRect, false);		// Before the walk consumes the list of changed cells.
#endif
			Sync_Shroud_Frames(TacticalRect);
		} else {
#if OPENTS_GPU_TERRAIN
			if (GpuSprite_Skip_Cpu) {
				GpuTerrain_Note_Shroud(ShroudSync::Get(), TacticalRect, true);
			}
#endif
			ShroudSync::Get().Invalidate();
			Draw_Shroud(TacticalRect, alpha_is_neutral);
		}
	}

	if (xpanrect.Is_Valid() && !fullredraw) {
		Draw_Shroud(xpanrect);
	}
	if (ypanrect.Is_Valid() && !fullredraw) {
		Draw_Shroud(ypanrect);
	}

	for (int i = 0; i < DirtyAreas.Count(); i++) {
		Rect redraw = DirtyAreas[i].Area + TacticalRect.TopLeft;
		Rect inter = Intersect(redraw, cliprect);

		if (DirtyAreas[i].IsToRefreshShroud) {
			AlphaBuffer->Update(inter);
			Draw_Shroud(inter);
		}
	}

	ShroudFX_End_Shroud_Pass();
	BEnd(BENCH_SHROUD);
}


/// <summary>
/// Renders the buildings that need refreshing this frame.
/// This routine is called by Render as part of the background pass. The cells flagged for
/// redraw and the registered dirty areas are refreshed, along with either the whole view or
/// only the strips that have just scrolled into it.
/// </summary>
/// <param name="xpanrect">The strip that scrolled in horizontally, if there is one.</param>
/// <param name="ypanrect">The strip that scrolled in vertically, if there is one.</param>
/// <param name="fullredraw">Redraw the whole view rather than just the scrolled strips?</param>
void Tactical::Render_Buildings(Rect const & xpanrect, Rect const & ypanrect, bool fullredraw)
{
	int i;

	/*
	 * The cells that were flagged for redraw. Not when the whole view is drawn in the HD artwork: the camera zoom's full
	 * detail takes a structure drawn twice for two, and its animations lose theirs in that picture (zoomdetail.cpp Find_Under).
	 */
	bool const whole = fullredraw && Tc32_Is_Shown();
	if (!CellRedraw.empty() && !whole) {
		for (i = 0; i < (int)CellRedraw.size(); i++) {
			Coord coord = Coord_Whole(Coord(CellRedraw[i]->Fetch_CellID()));
			Point2D pixel;
			Coord_To_Pixel(coord, pixel);

			Rect rect;
			rect.X = pixel.X - ISO_TILE_PIXEL_W / 2;
			rect.Y = pixel.Y;
			rect.Width = ISO_TILE_PIXEL_W;
			rect.Height = ISO_TILE_PIXEL_H;

			Rect cliprect = rect;

			rect.Y += TacticalRect.Y;
			cliprect.Y += TacticalRect.Y;

			Draw_Buildings(true, rect, cliprect);
		}
	}

	/*
	 * The areas that were registered as dirty.
	 */
	if (DirtyAreas.Count() && !whole) {
		for (i = DirtyAreas.Count() - 1; i >= 0; i--) {
			Rect redraw = DirtyAreas[i].Area;
			redraw.Y += TacticalRect.Y;
			Rect inter = Intersect(TacticalRect, redraw);
			if (inter.Is_Valid()) {
				Rect cliprect = inter;
				Draw_Buildings(true, inter, cliprect);
			}
		}
	}

	/*
	 * Either the whole view, or just the strips the pan exposed.
	 */
	if (fullredraw) {
		Draw_Buildings(true, TacticalRect, TacticalRect);
	} else {
		if (xpanrect.Is_Valid()) {
			Draw_Buildings(true, xpanrect, xpanrect);
		}
		if (ypanrect.Is_Valid()) {
			Draw_Buildings(true, ypanrect, ypanrect);
		}
	}
}


/// <summary>
/// Renders the terrain objects that need refreshing this frame.
/// This routine is called by Render as part of the background pass. The cells flagged for
/// redraw and the registered dirty areas are refreshed, along with either the whole view or
/// only the strips that have just scrolled into it.
/// </summary>
/// <param name="xpanrect">The strip that scrolled in horizontally, if there is one.</param>
/// <param name="ypanrect">The strip that scrolled in vertically, if there is one.</param>
/// <param name="fullredraw">Redraw the whole view rather than just the scrolled strips?</param>
void Tactical::Render_Terrain(Rect const & xpanrect, Rect const & ypanrect, bool fullredraw)
{
	int i;

	/*
	 * The cells that were flagged for redraw.
	 */
	if (!CellRedraw.empty() && !fullredraw) {
		for (i = 0; i < (int)CellRedraw.size(); i++) {
			Coord coord = Coord_Whole(Coord(CellRedraw[i]->Fetch_CellID()));
			Point2D pixel;
			Coord_To_Pixel(coord, pixel);

			Rect rect;
			rect.X = pixel.X - ISO_TILE_PIXEL_W / 2;
			rect.Y = pixel.Y;
			rect.Width = ISO_TILE_PIXEL_W;
			rect.Height = ISO_TILE_PIXEL_H;

			Rect cliprect = rect;

			rect.Y += TacticalRect.Y;
			cliprect.Y += TacticalRect.Y;

			Draw_Terrain(true, rect, cliprect);
		}
	}

	/*
	 * The areas that were registered as dirty.
	 */
	if (DirtyAreas.Count() && !fullredraw) {
		for (i = DirtyAreas.Count() - 1; i >= 0; i--) {
			Rect redraw = DirtyAreas[i].Area;
			redraw.Y += TacticalRect.Y;
			Rect inter = Intersect(TacticalRect, redraw);

			if (inter.Is_Valid()) {
				Rect cliprect = inter;
				Draw_Terrain(true, inter, cliprect);
			}
		}
	}

	/*
	 * Either the whole view, or just the strips the pan exposed.
	 */
	if (fullredraw) {
		Draw_Terrain(true, TacticalRect, TacticalRect);
	} else {
		if (xpanrect.Is_Valid()) {
			Draw_Terrain(true, xpanrect, xpanrect);
		}
		if (ypanrect.Is_Valid()) {
			Draw_Terrain(true, ypanrect, ypanrect);
		}
	}
}


/// <summary>
/// Blacks out the parts of the tactical view that the map does not reach.
/// </summary>
/// <param name="surface">The composite surface to paint on. It must already be locked.</param>
void Tactical::Render_Outside_Map(Surface & surface)
{
	/*
	 * Do not AABB-fill the void here. A keep-box over LocalRect cuts through revealed
	 * terrain and leaves units drawn on the composite floating in black. Out-of-view
	 * stamps are stopped in the depth/alpha offset path instead.
	 */
	(void)surface;
}


/// <summary>
/// Draws the map as the classic view shows it, without shroud, units or interface, into a scratch surface.
/// `area` is in absolute world pixels and `surface` is a locked-free surface at least as large; the picture is
/// 1:1 with the top left of the surface at the top left of `area`. The live view is left as it was apart from a
/// full redraw being flagged. Render-side only: no simulation state is read for a decision or written.
/// </summary>
/// <returns>bool; Was the area drawn?</returns>
bool Tactical::Render_Snapshot(Rect const & area, Surface & surface, ZBuffer * scratch_depth, ABuffer * scratch_alpha)
{
	int const width = std::min(area.Width, surface.Get_Width());
	int const height = std::min(area.Height, surface.Get_Height());
	if (width <= 0 || height <= 0 || LogicalSurface == &surface) {
		return(false);
	}

	Rect const saved_rect = TacticalRect;
	Rect const saved_dimensions = TacticalDimensions;
	int const saved_x = TacPixelX;
	int const saved_y = TacPixelY;
	Surface * const saved_logical = LogicalSurface;
	ZBuffer * const saved_depth = DepthBuffer;
	ABuffer * const saved_alpha = AlphaBuffer;
	bool const saved_skip = GpuSprite_Skip_Cpu;
	bool const saved_play_only = IsSnapshotPlayAreaOnly;

	Rect const view(0, 0, width, height);
	TacticalRect = view;
	TacticalDimensions = view;
	TacPixelX = area.X;
	TacPixelY = area.Y;
	LogicalSurface = &surface;
	GpuSprite_Skip_Cpu = false;
	IsSnapshotPlayAreaOnly = true;
	bool const owns_depth = (scratch_depth == NULL || !scratch_depth->Resize(view));
	if (owns_depth) {
		DepthBuffer = new ZBuffer(view);
		DepthBuffer->Set_Scroll(ZBUFFER_MAX);
		DepthBuffer->Fill(0xFFFFu);
	} else {
		DepthBuffer = scratch_depth;
	}
	bool const owns_alpha = (scratch_alpha == NULL || !scratch_alpha->Resize(view));
	if (owns_alpha) {
		AlphaBuffer = new ABuffer(view);
		AlphaBuffer->Fill(127u);
	} else {
		AlphaBuffer = scratch_alpha;
	}

	surface.Fill_Rect(view, TBLACK);
	surface.Lock();

	Draw_Tiles(view, view);
	Draw_Overlays(view);
	Draw_Terrain(true, view, view);
	Draw_Tile_Shadows(view, view);

	for (int i = 0; i < DisplayClass::Layer[LAYER_GROUND].Count(); i++) {
		ObjectClass * obj = DisplayClass::Layer[LAYER_GROUND][i];
		bool want_obj = (obj->RTTI == RTTI_BUILDING && !obj->Is_Inactive());
		if (!want_obj && obj->RTTI == RTTI_ANIM && !obj->Is_Inactive()) {
			// Include tunnel-roof tile attachments so tunnel entrances are not black voids on map previews.
			AnimClass const * anim = static_cast<AnimClass const *>(obj);
			if (anim->Class != NULL && TunnelRoof::Is_Roof(anim->Class->Name())) {
				want_obj = true;
			}
		}
		if (want_obj) {
			if (IsSnapshotPlayAreaOnly && !Map.In_Local_Radar(obj->Get_Cell(), false)) {
				continue;
			}
			Rect const render = obj->Get_Render_Rect();
			if (render.Is_Overlapping(view)) {
				Rect clip = view;
				obj->Render(clip, true, false);
			}
		}
	}

	surface.Unlock();

	if (owns_alpha) {
		delete AlphaBuffer;
	}
	if (owns_depth) {
		delete DepthBuffer;
	}
	AlphaBuffer = saved_alpha;
	DepthBuffer = saved_depth;
	IsSnapshotPlayAreaOnly = saved_play_only;
	GpuSprite_Skip_Cpu = saved_skip;
	LogicalSurface = saved_logical;
	TacPixelX = saved_x;
	TacPixelY = saved_y;
	TacticalDimensions = saved_dimensions;
	TacticalRect = saved_rect;

	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	return(true);
}


/*
 * Building body appearance tracking (render side only).
 *
 * The stock redraw path lays building bodies into the cached tile surface and repaints one
 * only when it is flagged (IsToDisplay -> Register_Dirty_Buildings) or its area is dirtied.
 * Several state changes alter what BuildingClass::Draw_It paints without flagging anything:
 * a queued mission or BState taking effect (factory DeployingAnim/UnderDoorAnim art going
 * away after a unit has left, active/idle body frames), charge stages of turreted or
 * charge-animated buildings, damage frames, and lighting. While the view was rebuilt every
 * frame this went unnoticed; with the cache it leaves the body showing a stale frame.
 *
 * Each frame a cheap key of everything Draw_It depends on is compared with the key seen
 * last frame, and a building whose key changed has its body area dirtied. Nothing here is
 * simulation state, so it has no effect on sync.
 */
namespace
{
	struct BodyKeyEntry
	{
		int ID = 0;
		unsigned int Key = 0;
		unsigned int Sweep = 0;
	};

	std::unordered_map<BuildingClass const *, BodyKeyEntry> _BodyKeys;
	unsigned int _BodyKeySweep = 0;


	unsigned int Body_Key_Mix(unsigned int hash, unsigned int value)
	{
		hash ^= value + 0x9E3779B9u + (hash << 6) + (hash >> 2);
		return(hash);
	}


	unsigned int Building_Body_Key(BuildingClass const * building)
	{
		unsigned int key = 2166136261u;
		key = Body_Key_Mix(key, (unsigned int)(uintptr_t)building->Get_Image_Data());
		key = Body_Key_Mix(key, (unsigned int)building->Shape_Number());
		key = Body_Key_Mix(key, (unsigned int)building->Mission);
		key = Body_Key_Mix(key, (unsigned int)building->BState);
		key = Body_Key_Mix(key, building->HealthRatio <= Rule->ConditionYellow ? 1u : 0u);
		key = Body_Key_Mix(key, building->IsFogged ? 1u : 0u);
		key = Body_Key_Mix(key, Vehicle3D::Stands_In(*building) ? 1u : 0u);		// A deployed machine's 3D model leaves the body out.
		key = Body_Key_Mix(key, Building3D::Stands_In(*building) ? 1u : 0u);
		key = Body_Key_Mix(key, (unsigned int)building->TranslucencyLevel);
		key = Body_Key_Mix(key, (unsigned int)building->Height);
		key = Body_Key_Mix(key, (unsigned int)building->Cargo.How_Many());
		key = Body_Key_Mix(key, building->House != NULL ? (unsigned int)building->House->ID : 0xFFFFu);
		// A sinking laser turret (turretsink.h). While the GPU draws the world, every pass is a full redraw: a dirty area would only
		// draw the moving body a second time, and the full detail of the HD artwork takes two copies for two structures.
		if (!GpuSprite_Skip_Cpu || !Tc32_Is_Shown()) {
			key = Body_Key_Mix(key, (unsigned int)(TurretSink::Pose(building).BodyFrame + 1));
		}

		/*
		 * A gate in motion paints its door frame as part of the body.
		 */
		if (building->Mission == MISSION_OPEN && !building->Door.Is_Ready_To_Open() && building->Class->GateStages > 0) {
			int gate = int(building->Door.Percent_Complete() * building->Class->GateStages);
			key = Body_Key_Mix(key, (unsigned int)gate);
			key = Body_Key_Mix(key, (building->Door.Is_Door_Closing() ? 2u : 0u) | (building->Door.Is_Door_Open() ? 4u : 0u) | (building->Door.Is_Door_Closed() ? 8u : 0u));
		}

		Cell cell = building->Get_Cell();
		if (Map.In_Radar(cell)) {
			key = Body_Key_Mix(key, (unsigned int)Map[cell].TileBrightness);
		}
		return(key);
	}
}


/// <summary>
/// Dirties the cached body of every on-screen building whose appearance has changed since
/// the previous frame without the building flagging itself for redraw.
/// </summary>
/// <param name="area">The screen region (tactical window plus margin) to consider.</param>
static void Refresh_Changed_Building_Bodies(Tactical & tactical, Rect const & area, bool fullredraw)
{
	if (GpuSprite_Skip_Cpu && fullredraw) {
		// GPU full-redraw world view discards building dirty rects, so skip _BodyKeys hashing
		// while keeping TurretSink::Update active for every in-view sinking laser turret.
		if (!_BodyKeys.empty()) {
			_BodyKeys.clear();
		}
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * building = Buildings[i];
			if (building == NULL || building->IsInLimbo || !building->IsDown) {
				continue;
			}
			if (TurretSink::Applies(building) && area.Is_Overlapping(building->Get_Render_Rect() + Point2D(TacticalRect.X, TacticalRect.Y))) {
				TurretSink::Update(building);
			}
		}
		return;
	}

	_BodyKeySweep++;

	for (int i = 0; i < DisplayClass::Layer[LAYER_GROUND].Count(); i++) {
		ObjectClass * obj = DisplayClass::Layer[LAYER_GROUND][i];
		if (obj == NULL || obj->RTTI != RTTI_BUILDING || obj->IsInLimbo || !obj->IsDown) {
			continue;
		}

		BuildingClass * building = (BuildingClass *)obj;
		// A sinking laser turret in or near the view moves on before its body key is read (turretsink.h, render only).
		if (TurretSink::Applies(building) && area.Is_Overlapping(building->Get_Render_Rect() + Point2D(TacticalRect.X, TacticalRect.Y))) {
			TurretSink::Update(building);
		}
		unsigned int key = Body_Key_Mix(Body_Key_Mix(Building_Body_Key(building), Gpu_Ion_Body_Step(building)), Gpu_Fallout_Body_Step(building));

		auto found = _BodyKeys.find(building);
		bool fresh = (found == _BodyKeys.end() || found->second.ID != building->ID);
		BodyKeyEntry & entry = _BodyKeys[building];

		if (!fresh && entry.Key != key) {
			Rect render = building->Get_Render_Rect();
			if (area.Is_Overlapping(render + Point2D(TacticalRect.X, TacticalRect.Y))) {
				tactical.Register_Dirty_Area(render);
			}
		}

		entry.ID = building->ID;
		entry.Key = key;
		entry.Sweep = _BodyKeySweep;
	}

	for (auto it = _BodyKeys.begin(); it != _BodyKeys.end(); ) {
		if (it->second.Sweep != _BodyKeySweep) {
			it = _BodyKeys.erase(it);
		} else {
			++it;
		}
	}
}


/// <summary>
/// With Reduce flashes on, limits how fast the smoothed ambient brightness the lighting bridge is
/// given can change, so a lightning spike in it becomes a slow swell. Only the value handed to the
/// renderer is limited; the smoothed value itself is not touched.
/// </summary>
static float Soften_Smooth_Ambient(float ambient)
{
	static float _shown = -1.0f;
	static double _last_s = 0.0;
	static bool _init = false;
	double const now_s = RenderInterp::Game_Seconds();
	if (_shown < 0.0f || !_init || now_s < _last_s || (now_s - _last_s) > 0.5) {
		_last_s = now_s;
		_init = true;
		_shown = ambient;
		return(_shown);
	}
	float const step = 0.8f * static_cast<float>(now_s - _last_s);
	_last_s = now_s;
	_shown += std::clamp(ambient - _shown, -step, step);
	return(_shown);
}


/*
 * Sky clouds (skyclouds.h): the high see-through layer over the GPU world view, on the game clock and the weather
 * director's wind, with the hour and the weather setting its strength. Render-only.
 */
static void Render_Sky_Clouds(int tac_x, int tac_y, float wind_east, float wind_north, float weather_k)
{
	SkyClouds::Look look;
	float uv[6] = {};
	if (GpuTerrain_World_View_Active()) {
		DaylightLookType day;
		IonStormClass::Render_Daylight_Look(day);
		SkyClouds::Inputs in;
		in.Night = day.Moon;
		for (int c = 0; c < 3; c++) {
			in.Sun[c] = day.Sun[c];
		}
		in.SunStrength = day.SunStrength;
		in.Cover = IonStormClass::Render_Cloud_Cover();
		in.Precip = static_cast<float>(std::clamp(IonStormClass::Weather_Precip_Level(), 0, 1024)) / 1024.0f;
		in.Dust = IonStormClass::Render_Dust_Level();
		in.Ion = std::min(IonStormClass::Render_Ion_Storm(), 1.0f);
		in.Fog = day.Fog;
		in.Mutated = IonStormClass::Render_Is_Mutated();
		in.Coastal = (IonStormClass::Render_Env() == Atmosphere::ENV_PACIFICNW);
		in.Urban = (IonStormClass::Render_Env() == Atmosphere::ENV_TOKYO);
		in.Zoom = Camera_Zoom();
		in.Gain = weather_k;
		look = SkyClouds::Evaluate(in);
		if (Scen != NULL && Scen->Theater == THEATER_SNOW) {
			for (int c = 0; c < 3; c++) {
				look.Rgb[c] *= 0.84f;
			}
		}

		// The zoom growth is taken about the middle of the part shown, in view pixels from the view's top left.
		float sx = 0.0f, sy = 0.0f, sw = 0.0f, sh = 0.0f;
		Camera_Zoom_Shown(sx, sy, sw, sh);
		double const cx = (in.Zoom > 1.0f) ? static_cast<double>(sx - TacticalRect.X) + 0.5 * sw : 0.5 * TacticalRect.Width;
		double const cy = (in.Zoom > 1.0f) ? static_cast<double>(sy - TacticalRect.Y) + 0.5 * sh : 0.5 * TacticalRect.Height;
		static SkyClouds::DriftState sky_drift;
		double const game_s = RenderInterp::Game_Seconds();
		SkyClouds::Step_Drift(sky_drift, game_s, wind_east, wind_north, SkyClouds::WIND * SkyClouds::Wind_Scale(IonStormClass::Sim_Wind_Speed()));
		SkyClouds::Layer_Uv_Integrated(static_cast<double>(tac_x), static_cast<double>(tac_y), sky_drift,
			wind_east, wind_north, in.Zoom, cx, cy, uv, SkyClouds::PARALLAX,
			static_cast<double>(sx - TacticalRect.X), static_cast<double>(sy - TacticalRect.Y));
	}
	Video_Set_Sky_Clouds(TacticalRect.X, TacticalRect.Y, TacticalRect.Width, TacticalRect.Height,
		look.Alpha > 0.0f ? uv : nullptr, look.Alpha, look.Rgb);
}


/*
 * Vehicle, infantry and aircraft lights (vehiclelights_data.h). Headlights throw soft pools ahead,
 * taillights are a red pair; mechs carry one headlamp, light infantry a small helmet lamp.
 * Full beams while under way or held up, then a few seconds' grace after stopping before they
 * drop to dim parking lights, so a vehicle pausing between moves does not blink its lights.
 * Held-up vehicles show bright brake lights.
 *
 * When _GpuLights is active this runs right after Draw_Objects(true) so every 3D vehicle,
 * infantryman and aircraft has already posed its nodes on the current GpuMesh_Picture() and
 * lamps/flares sit directly on their parts with zero frame lag.
 */
template <typename AddGlowFn>
static void Gpu_Gather_Unit_Lights(Tactical & tac, Rect const & ground_clip, float night, int const & ground_count, int max_ground_glows, GpuGroundLightCtx & gl_ctx, AddGlowFn && add_glow)
{
	// A type's address can be reused by another type after a scenario change: the name confirms a hit.
	static std::unordered_map<void const *, std::pair<std::string, VehicleLightDef const *>> _VehicleLightCache;
	static VehicleLightDef const _DefaultVehicleLight = { "", 110, 55, 110, 55, 70, 300, 280, 560, 420, 1.0f, 0 };

	float const lamp_dark = std::max(night, IonStormClass::Render_Storm_Darkness() * 0.9f);
	float const head_level = std::clamp((lamp_dark - 0.20f) / 0.35f, 0.0f, 1.0f);
	float const tail_level = std::clamp((lamp_dark - 0.10f) / 0.35f, 0.0f, 1.0f);
	struct LightTrack {
		long Active = -1000000;
		long Seen = 0;
		bool PoolInit = false;
		bool EmpInit = false;
		float Str[2] = { 0, 0 };
		bool WasStunned = false;
		double EmpEventSec = -10.0;
	};
	static std::unordered_map<void const *, LightTrack> _LightTracks;
	static long _LightPruneFrame = 0;
	static const long LIGHT_GRACE = UnitActivity::GRACE;		// Full beams kept this long after stopping (shared with the ambient sound).
	static const long LIGHT_FADE = UnitActivity::FADE;			// ... then eased down to parking lights.
	static double _PoolEaseLastSec = 0.0;
	static bool _PoolEaseInit = false;
	double const light_game_sec = RenderInterp::Game_Seconds();
	float const pool_game_dt = GameClock::Step_Dt(light_game_sec, _PoolEaseLastSec, _PoolEaseInit, 0.1f);
	float const pool_ease = GameClock::Ease_Factor(11.0f, pool_game_dt);
	float const precip_01 = std::clamp(static_cast<float>(IonStormClass::Weather_Precip_Level()) / 700.0f, 0.0f, 1.0f);
	float const dust_01 = IonStormClass::Render_Dust_Level();
	float const blizz_01 = IonStormClass::Render_Is_Blizzard() ? precip_01 : 0.0f;
	float const ion_01 = IonStormClass::Render_Ion_Storm();
	bool const calm_ion = IonStormClass::Render_Ion_Calm();
	bool const fx_cones_ok = _GpuLights && GpuPost_Fx_Recording() && LogicalSurface == CompositeSurface;
	long const now = static_cast<long>(Frame);
	if (now - _LightPruneFrame > TICKS_PER_SECOND * 30 || now < _LightPruneFrame || _LightTracks.size() > 4096) {
		for (auto it = _LightTracks.begin(); it != _LightTracks.end(); ) {
			it = (now - it->second.Seen > TICKS_PER_SECOND * 10 || now < it->second.Seen) ? _LightTracks.erase(it) : std::next(it);
		}
		_LightPruneFrame = now;
	}

	auto find_def = [&](void const * type_key, char const * name) -> VehicleLightDef const * {
		auto cached = _VehicleLightCache.find(type_key);
		if (cached != _VehicleLightCache.end() && _stricmp(cached->second.first.c_str(), name) == 0) {
			return cached->second.second;
		}
		VehicleLightDef const * found = NULL;
		for (size_t di = 0; di < sizeof(VehicleLightDefs) / sizeof(VehicleLightDefs[0]); di++) {
			if (_stricmp(VehicleLightDefs[di].Name, name) == 0) {
				found = &VehicleLightDefs[di];
				break;
			}
		}
		_VehicleLightCache[type_key] = std::make_pair(std::string(name), found);
		return found;
	};

	/*
	 * Ground (or deck) height the light meets at a point. A unit on a bridge lights the deck, so
	 * cells under the deck read at deck height for it.
	 */
	auto light_ground_z = [&](Coord const & p, bool on_bridge) -> int {
		int z = Map.Get_Height_GL(p);
		if (on_bridge && Map[p].IsUnderBridge && !Map[p].IsBridgeDamaged) {
			z += Map[p].Bridge_Height_Leptons(p);
		} else if (Map.In_Radar(p.As_Cell())) {
			OverlayType const ov = Map[p].Overlay;
			if (Overlay_Is_Any_Low_Bridge(ov) || Low_Bridge_End_Index(ov) > 0) {
				z += LowBridge3D::Lift_Leptons(Map[p], p.X & 0xFF, p.Y & 0xFF);
			}
		}
		return z;
	};

	/*
	 * A structure the player can see stands in the way of a unit's light: a beam stops at it,
	 * and no unit light lands on its footprint (the building art would hide it anyway, and the
	 * glow would bleed out round its edges). Light never lands in fog or shroud, so it cannot
	 * outline anything hidden there.
	 */
	auto blocks_light = [&](Coord const & p) -> bool {
		BuildingClass const * occupier = Map[p].Cell_Building();
		return(occupier != NULL && !occupier->IsInLimbo && !occupier->Class->IsInvisibleInGame && !Map.Is_Fogged_Apparent(p) && !Map.Is_Shrouded_Apparent(p));
	};

	auto add_unit_glow = [&](Coord const & at, bool on_bridge, float reach, float red, float green, float blue, float strength) {
		if (!on_bridge && Map[at].IsUnderBridge && !Map[at].IsBridgeDamaged) {
			return;
		}
		if (Map.Is_Shrouded_Apparent(at) || Map.Is_Fogged_Apparent(at) || (!gl_ctx.Pool && blocks_light(at))) {
			return;
		}
		// Vehicle lamps read brighter and more saturated than a plain glow (they looked dull).
		float const vlum = 0.299f * red + 0.587f * green + 0.114f * blue;
		float const vsat = _GpuLights ? GpuLightLook::VEHICLE_SATURATION : 1.0f;
		add_glow(at, reach, std::clamp(vlum + (red - vlum) * vsat, 0.0f, 1.0f), std::clamp(vlum + (green - vlum) * vsat, 0.0f, 1.0f), std::clamp(vlum + (blue - vlum) * vsat, 0.0f, 1.0f), strength * (_GpuLights ? GpuLightLook::VEHICLE_GAIN : 1.0f) * Dev_Look(DEVLOOK_VEHICLE_LIGHTS));
	};

	/*
	 * The view pixel of a lamp, in whole ones from the pixel its machine is drawn at. Rounded on its own it would step at
	 * other moments than the machine does, and in the zoomed view a step is up to four pixels on screen.
	 */
	Coord lamps_of(0, 0, 0);	// Where the machine stands.
	auto const lamp_pixel = [&](Coord const & lamp) -> Point2D {
		double const dx = static_cast<double>(lamp.X - lamps_of.X);
		double const dy = static_cast<double>(lamp.Y - lamps_of.Y);
		double const across = (dx - dy) * ISO_TILE_PIXEL_W / (2.0 * CELL_LEPTON);
		double const down = (dx + dy) * ISO_TILE_PIXEL_H / (2.0 * CELL_LEPTON) - static_cast<double>(lamp.Z - lamps_of.Z) * Gpu_Light_ZPix();
		return(tac.Coord_To_Pixel_Absolute(lamps_of) - Point2D(tac.TacPixelX, tac.TacPixelY)
			+ Point2D(static_cast<int>(std::lround(across)), static_cast<int>(std::lround(down))));
	};

	auto add_unit_flare = [&](Coord const & pos, float r, float g, float b, float strength, float rad_px, int flags, float const * exact_px = nullptr) {
		if (!_GpuLights || strength < 0.025f) return;
		if (Map.Is_Shrouded_Apparent(pos) || Map.Is_Fogged_Apparent(pos)) return;
		float fx = 0.0f;
		float fy = 0.0f;
		if (exact_px != nullptr) {
			fx = exact_px[0];
			fy = exact_px[1];
		} else {
			Point2D const pt = lamp_pixel(pos);
			fx = static_cast<float>(pt.X);
			fy = static_cast<float>(pt.Y);
		}
		float const sx = fx + static_cast<float>(TacticalRect.X);
		float const sy = fy + static_cast<float>(TacticalRect.Y);
		if (sx < static_cast<float>(ground_clip.X - 16) || sx >= static_cast<float>(ground_clip.X + ground_clip.Width + 16) ||
			sy < static_cast<float>(ground_clip.Y - 16) || sy >= static_cast<float>(ground_clip.Y + ground_clip.Height + 16)) return;
		float const s_scaled = std::clamp(strength * Dev_Look(DEVLOOK_VEHICLE_LIGHTS), 0.0f, 1.0f);
		GpuWorldLight fl;
		fl.Kind = GPU_LIGHT_FLARE;
		fl.Flags = GPU_LIGHT_UNIT_FLARE;
		fl.X = fx;
		fl.Y = fy;
		fl.Z = static_cast<float>(pos.X + pos.Y) * (12.0f / 256.0f) - static_cast<float>(tac.TacPixelY) + 24.0f;
		fl.Reach = rad_px * 2.1f;
		fl.R = r * s_scaled * 0.42f;
		fl.G = g * s_scaled * 0.42f;
		fl.B = b * s_scaled * 0.42f;
		Gpu_Light_Add_World(fl, NULL);
		fl.Flags = flags | GPU_LIGHT_UNIT_FLARE;
		fl.Reach = rad_px;
		fl.R = (0.52f + 0.48f * r) * s_scaled;
		fl.G = (0.52f + 0.48f * g) * s_scaled;
		fl.B = (0.52f + 0.48f * b) * s_scaled;
		Gpu_Light_Add_World(fl, NULL);
	};

	auto light_object = [&](FootClass * obj, VehicleLightDef const * def, bool fallback_to_default, bool infantry, bool harvester) {
		if (def == NULL) {
			if (!fallback_to_default) return;
			def = &_DefaultVehicleLight;
		}
		bool const rail_tail_car = !infantry && obj->RTTI == RTTI_UNIT && RailTraffic::Is_Consist_Tail_Car(obj->Fetch_ID());
		bool const vlf_none = (def->Flags & VLF_NONE) != 0;
		if (vlf_none && !rail_tail_car) return;

		if (obj->CurrentTube >= 0) return;	// Riding a tunnel: its lamps are under the hill, not on it.
		if (!UnitLamps::On_Surface(obj->Techno_Type_Class()->IsSubterranean, obj->In_Which_Layer() == LAYER_UNDERGROUND, obj->HeightAGL, obj->Locomotion->Is_Surfacing())) {
			auto const gone = _LightTracks.find(obj);
			if (gone != _LightTracks.end()) gone->second.PoolInit = false;	// Its pools start afresh where it surfaces.
			return;
		}
		Coord center = obj->Center_Coord();
		{
			Point2D const cpx = tac.Coord_To_Pixel_Absolute(center) - Point2D(tac.TacPixelX, tac.TacPixelY);
			int const unit_margin = 512;
			if (cpx.X < -unit_margin || cpx.X > TacticalRect.Width + unit_margin
				|| cpx.Y < -unit_margin || cpx.Y > TacticalRect.Height + unit_margin) {
				auto const gone = _LightTracks.find(obj);
				if (gone != _LightTracks.end()) gone->second.PoolInit = false;
				// Keep lightweight EMP and headlight grace history current off-screen without interpolation or beam raymarching.
				if (!Map.Is_Shrouded_Apparent(center) && !Map.Is_Fogged_Apparent(center)) {
					bool const active = UnitActivity::Is_Active(obj, harvester);
					bool const stunned = obj->StunDuration > 0;
					if (gone != _LightTracks.end() || active || stunned) {
						LightTrack & track = (gone != _LightTracks.end()) ? gone->second : _LightTracks[obj];
						track.Seen = now;
						if (!track.EmpInit) {
							track.EmpInit = true;
							track.WasStunned = stunned;
							track.EmpEventSec = stunned ? light_game_sec : -10.0;
						} else if (stunned != track.WasStunned) {
							track.WasStunned = stunned;
							track.EmpEventSec = light_game_sec;
						}
						if (active) {
							track.Active = now;
						}
					}
				}
				return;
			}
		}
		unsigned short body_raw = static_cast<unsigned short>(obj->PrimaryFacing.Current().As_Int());
		unsigned short turret_raw = static_cast<unsigned short>(obj->SecondaryFacing.Current().As_Int());
		RenderInterp::Lerp(obj, center, &body_raw, &turret_raw);
		if (Map.Is_Shrouded_Apparent(center) || Map.Is_Fogged_Apparent(center)) return;

		bool const on_bridge = obj->IsOnBridge;
		bool const under_way = UnitActivity::Under_Way(obj);
		bool const held_up = UnitActivity::Held_Up(obj);
		bool const working = UnitActivity::Working(obj, harvester);	// Harvesting or unloading: lights stay on.

		LightTrack & track = _LightTracks[obj];
		track.Seen = now;
		uint32_t const unit_id = static_cast<uint32_t>(obj->Fetch_ID());
		uint32_t const unit_hash = Cell_Hash(static_cast<int>(unit_id), 17);

		bool const stunned = obj->StunDuration > 0;
		if (!track.EmpInit) {
			track.EmpInit = true;
			track.WasStunned = stunned;
			track.EmpEventSec = stunned ? light_game_sec : -10.0;
		} else if (stunned != track.WasStunned) {
			track.WasStunned = stunned;
			track.EmpEventSec = light_game_sec;
		}
		float const emp_elapsed = static_cast<float>(std::max(0.0, light_game_sec - track.EmpEventSec));
		float const emp_mul = HeadlightLook::Emp_Factor(stunned, stunned ? emp_elapsed : 0.0f, stunned ? 0.0f : emp_elapsed, unit_hash, calm_ion);

		float const unit_head_level = _GpuLights ? HeadlightLook::Staggered_Level(lamp_dark, 0.20f, 0.35f, unit_hash) : head_level;
		float const unit_tail_level = _GpuLights ? HeadlightLook::Staggered_Level(lamp_dark, 0.10f, 0.35f, unit_hash) : tail_level;

		CLSID const loco_id = obj->Techno_Type_Class()->Locomotor;
		bool const legged = loco_id == CLSID_MechLocomotion || loco_id == CLSID_WalkLocomotion
			|| loco_id == CLSID_JumpjetLocomotion || loco_id == CLSID_LevitateLocomotion;
		bool const sprite_art = !infantry && !static_cast<UnitClass const *>(obj)->Class->IsVoxel;
		bool const non_vehicle = !infantry && static_cast<UnitClass const *>(obj)->Class->IsNonVehicle;
		bool const hover = loco_id == CLSID_HoverLocomotion;
		bool const tracked = obj->Techno_Type_Class()->Speed == SPEED_TRACK;
		bool const is_nod_side = ProductionFaction::Nod_Look(obj->ActLike, obj->House);
		InfantryClass const * inf_obj = infantry ? static_cast<InfantryClass const *>(obj) : NULL;
		bool const is_prone = (inf_obj != NULL && inf_obj->IsProne);

		/*
		 * Beam level: 1 while active, held for the grace period after, then eased to 0 (parking).
		 */
		float beam = 0.0f;
		if (under_way || held_up || working) {
			track.Active = now;
			beam = 1.0f;
		} else {
			long const idle = now - track.Active;
			if (idle >= 0 && idle < LIGHT_GRACE) {
				beam = 1.0f;
			} else if (idle >= 0 && idle < LIGHT_GRACE + LIGHT_FADE) {
				beam = 1.0f - static_cast<float>(idle - LIGHT_GRACE) / static_cast<float>(LIGHT_FADE);
			}
		}

		DirType const forward = DirType(static_cast<int>(body_raw));
		DirType const turret_dir = DirType(static_cast<int>(turret_raw));
		DirType const left = forward.Left_90();
		DirType const right = forward.Right_90();
		DirType const back = forward.Right_180();

		if (emp_mul <= 0.002f) {
			track.PoolInit = false;
			return;
		}

		GpuMeshPose::LampPlace const * const on_model = (_GpuLights && !infantry) ? Vehicle3D::Lamps(*obj) : nullptr;
		float const unit_agl = (_GpuLights && !infantry) ? std::clamp(static_cast<float>(obj->Get_Height_AGL()), 0.0f, 160.0f) : 0.0f;
		VehicleAttitude::Pose pose{};
		if (_GpuLights && obj->RTTI == RTTI_UNIT) {
			VehicleAttitude::Compute_Pose(*static_cast<UnitClass const *>(obj), pose);
		}
		// Interpolated Z already includes hover bob and bridge deck height.
		float anchor_z = static_cast<float>(center.Z) + pose.HeaveVox * GPU_LIGHT_LEPTONS_PER_PX;
		if (_GpuLights && !on_bridge && obj->Get_Height_AGL() == 0 && obj->In_Which_Layer() == LAYER_GROUND) {
			anchor_z += static_cast<float>(light_ground_z(center, false) - Map.Get_Height_GL(center));
			if (GpuTerrain_Soft_Mesh_Active()) {
				anchor_z += GpuTerrain_Soft_Delta_Levels(center.X, center.Y) * LEVEL_LEPTON_H;
			}
		}
		Coord const axis = Move_Coord(center, forward, CELL_LEPTON);
		float const fx = static_cast<float>(axis.X - center.X) / CELL_LEPTON;
		float const fy = static_cast<float>(axis.Y - center.Y) / CELL_LEPTON;
		auto lamp_z_at = [&](Coord const & p, int lift) {
			float const dx = static_cast<float>(p.X - center.X);
			float const dy = static_cast<float>(p.Y - center.Y);
			float const tilt = (dx * fx + dy * fy) * pose.PitchRad + (dx * fy - dy * fx) * pose.RollRad;
			return static_cast<int>(std::lround(anchor_z + lift + tilt));
		};
		// The nodes of a model have the heave in them.
		lamps_of = Coord(center.X, center.Y, static_cast<int>(std::lround(anchor_z - pose.HeaveVox * GPU_LIGHT_LEPTONS_PER_PX)));
		bool const head_want = !vlf_none && (unit_head_level > 0.0f) && ((def->Flags & VLF_NO_HEAD) == 0);
		if (head_want) {
			float const on = 0.22f + 0.78f * beam;
			HeadlampPlace lamp;
			Vehicle3D::LampStand stand;
			bool posed = false;		// It is drawn as a model, and stand has the lamp where that part of it was drawn.
			if (_GpuLights) {
				lamp = Headlamp_Place(obj->Techno_Type_Class(), *def, infantry);
				bool const model_has_head = (on_model != nullptr && on_model->Head.Z > 0.0f);
				if (model_has_head) {
					Put_On_Model(lamp, on_model->Head);
					if (lamp.Turret && obj->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(obj)->Class != nullptr) {
						lamp.Pivot = static_cast<float>(static_cast<UnitClass const *>(obj)->Class->TurretOffset);
						lamp.Fwd -= lamp.Pivot;		// The model's place is counted from the middle of the machine.
					}
				}
				if (infantry) {
					posed = !lamp.HasArtOverride && Infantry3D::Head_Lamp(*static_cast<InfantryClass const *>(obj), lamps_of, stand.Left, stand.Aim, &stand.LeftPx, &stand.HasPx);
					stand.Right = stand.Left;
					stand.RightPx[0] = stand.LeftPx[0];
					stand.RightPx[1] = stand.LeftPx[1];
				} else {
					posed = Vehicle3D::Lamp_Stand(*obj, model_has_head ? on_model->Head : Spot_Of(lamp), lamps_of, stand);
				}
			} else {
				lamp.Pair = (def->Flags & VLF_ONE_HEAD) == 0;
			}
			HeadlightLook::HeadlightProfile const profile = HeadlightLook::Classify_Unit(
				obj->Techno_Type_Class()->Name(), infantry, legged && !infantry, hover, tracked, lamp.Pair, is_nod_side);
			bool const prone_suppressed = (is_prone && profile.OffWhenProne);
			if (!prone_suppressed) {
				float const rock_impulse = std::fabs(obj->AngleRotatedForwards) + 0.5f * std::fabs(obj->AngleRotatedSideways);
				HeadlightLook::DamageLightState const dmg = _GpuLights
					? HeadlightLook::Damage_State(obj->HealthRatio, static_cast<double>(Rule->ConditionYellow), static_cast<double>(Rule->ConditionRed), lamp.Pair && !infantry, unit_id, light_game_sec, rock_impulse, calm_ion)
					: HeadlightLook::DamageLightState{};
				float jumpjet_atten = 1.0f;
				if (_GpuLights && profile.IsJumpjet && obj->HeightAGL > 24) {
					float const jj = std::clamp(static_cast<float>(obj->HeightAGL) / 420.0f, 0.0f, 1.0f);
					jumpjet_atten = (1.0f - jj) * (1.0f - jj);
				}
				float const prone_str_mul = is_prone ? 0.50f : 1.0f;
				float const prone_reach_mul = is_prone ? 0.55f : 1.0f;
				float const s = unit_head_level * on * def->Strength * profile.StrengthScale * dmg.FlickerMul * emp_mul * prone_str_mul * jumpjet_atten;

				float hr = profile.R, hg = profile.G, hb = profile.B;
				if (_GpuLights) {
					HeadlightLook::Filament_Color(profile.R, profile.G, profile.B, on * emp_mul, profile.WarmFilament, hr, hg, hb);
				}

				// Without a model to go by, a step and a look around are made up.
				HeadlightLook::BobResult const bob = (_GpuLights && !posed)
					? HeadlightLook::Walk_Bob(under_way, legged && !infantry, infantry, is_prone, unit_hash, light_game_sec)
					: HeadlightLook::BobResult{};
				float const sweep_target = (_GpuLights && !posed && infantry && !under_way && !is_prone && obj->TarCom == NULL && !stunned)
					? HeadlightLook::Idle_Sweep_Rad(true, unit_hash, light_game_sec)
					: 0.0f;

				Coord origin = center;
				DirType aim = forward;
				int head_fwd = def->HeadFwd;
				int pool1_dist = def->Pool1Dist;
				int pool2_dist = def->Pool2Dist;
				float pool1_reach = static_cast<float>(def->Pool1Reach);
				float pool2_reach = static_cast<float>(def->Pool2Reach);
				int lamp_lift = infantry ? 132 : 90;
				float beam_start = 0.0f;
				if (_GpuLights) {
					if (!lamp.HasArtOverride) {
						if (infantry && is_prone) {
							lamp.Height = profile.ProneHeight;
						} else if (infantry) {
							lamp.Height = std::max(lamp.Height, profile.StandingHeight);
						}
					}
					if (posed && infantry) {
						lamp.Height = static_cast<float>(stand.Left.Z - lamps_of.Z);		// Also while he lies down or gets up.
					}
					lamp.Height = std::max(12.0f, lamp.Height + bob.DzLeptons);
					float const k = std::clamp(lamp.Height / static_cast<float>(lamp_lift), 1.0f, HEADLAMP_SCALE_MAX);
					Coord base = center;
					if (lamp.Turret) {
						base = Move_Coord(center, forward, static_cast<int>(lamp.Pivot));
						aim = turret_dir;
					}
					origin = Move_Coord(base, aim, static_cast<int>(lamp.Fwd));
					if (lamp.CenterSide != 0.0f) {
						origin = Move_Coord(origin, aim.Right_90(), static_cast<int>(lamp.CenterSide));
					}
					if (!lamp.Pair && lamp.Side != 0.0f) {
						origin = Move_Coord(origin, aim.Right_90(), static_cast<int>(lamp.Side));
					}
					if (posed) {
						aim = DirType(stand.Aim);
						origin = stand.Middle();
					}
					head_fwd = 0;
					float const rscale = std::sqrt(k) * profile.ReachScale * prone_reach_mul * dmg.ReachMul;
					float const dscale = k * profile.ReachScale * prone_reach_mul * dmg.ReachMul;
					pool1_dist = static_cast<int>(static_cast<float>(def->Pool1Dist - def->HeadFwd) * dscale);
					pool2_dist = static_cast<int>(static_cast<float>(def->Pool2Dist - def->HeadFwd) * dscale);
					pool1_reach *= rscale;
					pool2_reach *= rscale;
					lamp_lift = std::max(1, static_cast<int>(lamp.Height));
					beam_start = infantry ? std::max(lamp.Height * 0.45f, 24.0f)
						: (hover ? std::max((lamp.Height + unit_agl) * 0.68f, 44.0f) : std::max(lamp.Height * HEADLAMP_START_PER_HEIGHT, HEADLAMP_START_MIN));
					if (profile.IsJumpjet && obj->HeightAGL > 24) {
						pool1_dist = static_cast<int>(static_cast<float>(pool1_dist) * (0.4f + 0.6f * jumpjet_atten));
					}
				}

				auto const head_z = [&](Coord const & p) -> int { return(posed ? origin.Z : lamp_z_at(p, lamp_lift)); };
				Coord const nose = Move_Coord(origin, aim, head_fwd);
				Coord const ahead_ref = Move_Coord(nose, aim, CELL_LEPTON);
				float const adx = static_cast<float>(ahead_ref.X - nose.X);
				float const ady = static_cast<float>(ahead_ref.Y - nose.Y);
				float const adlen = std::max(1.0f, std::sqrt(adx * adx + ady * ady));
				float const base_ux = adx / adlen;
				float const base_uy = ady / adlen;
				float const yaw_off = _GpuLights ? (sweep_target + bob.YawRad) : 0.0f;
				float const cy = std::cos(yaw_off);
				float const sy = std::sin(yaw_off);
				float const ux = base_ux * cy - base_uy * sy;
				float const uy = base_ux * sy + base_uy * cy;
				float facing_flare = _GpuLights ? HeadlightLook::Facing_Flare_Gain(ux, uy, false) : 0.0f;
				if (_GpuLights && _stricmp(obj->Techno_Type_Class()->Name(), "MMCH") == 0 && (ux + uy) > -0.15f) {
					facing_flare = std::max(facing_flare, 0.45f);
				}

				float const dot = static_cast<float>(def->DotReach);
				if (_GpuLights) {
					Coord at = nose;
					at.Z = head_z(at);
					float const flare_rad = infantry ? (profile.IsCyborg ? 1.95f : 1.65f) : (profile.Archetype == HeadlightLook::BeamArchetype::Mech ? 2.85f : 2.35f);
					int const flare_flags = (!infantry && facing_flare > 0.65f && beam > 0.5f && s > 0.45f) ? GPU_LIGHT_STREAK : 0;
					float const flare_str = std::clamp(0.92f * s * facing_flare, 0.0f, 1.0f);
					if (lamp.Pair) {
						Coord l_pos = Move_Coord(at, aim.Left_90(), static_cast<int>(lamp.Side));
						l_pos.Z = lamp_z_at(l_pos, lamp_lift);
						Coord r_pos = Move_Coord(at, aim.Right_90(), static_cast<int>(lamp.Side));
						r_pos.Z = lamp_z_at(r_pos, lamp_lift);
						if (posed) {
							l_pos = stand.Left;
							r_pos = stand.Right;
						}
						if (dmg.BlownSide != -1) {
							add_unit_glow(l_pos, on_bridge, dot, hr, hg, hb, 0.52f * s);
							add_unit_flare(l_pos, hr, hg, hb, flare_str, flare_rad, flare_flags, (posed && stand.HasPx) ? stand.LeftPx : nullptr);
						}
						if (dmg.BlownSide != 1) {
							add_unit_glow(r_pos, on_bridge, dot, hr, hg, hb, 0.52f * s);
							add_unit_flare(r_pos, hr, hg, hb, flare_str, flare_rad, flare_flags, (posed && stand.HasPx) ? stand.RightPx : nullptr);
						}
					} else {
						add_unit_glow(at, on_bridge, dot * (infantry ? 0.85f : 1.0f), hr, hg, hb, 0.54f * s);
						float mid_px[2];
						stand.Middle_Px(mid_px);
						add_unit_flare(at, hr, hg, hb, flare_str * (profile.IsCyborg ? 1.15f : 1.0f), flare_rad, flare_flags, (posed && stand.HasPx) ? mid_px : nullptr);
					}
				} else if ((def->Flags & VLF_ONE_HEAD) != 0) {
					add_unit_glow(nose, on_bridge, dot, hr, hg, hb, 0.60f * s);
				} else {
					add_unit_glow(Move_Coord(nose, left, def->HeadHalf), on_bridge, dot, hr, hg, hb, 0.60f * s);
					add_unit_glow(Move_Coord(nose, right, def->HeadHalf), on_bridge, dot, hr, hg, hb, 0.60f * s);
				}

				float tx[2] = { 0, 0 }, ty[2] = { 0, 0 }, tz[2] = { 0, 0 }, tr[2] = { 0, 0 }, ts[2] = { 0, 0 };
				float beam_slope = 0.0f;
				float beam_cut = 2048.0f;
				if (def->Pool1Reach > 0) {
					int const ground0 = light_ground_z(origin, on_bridge);
					int const lamp_z = _GpuLights ? head_z(origin) : ground0 + lamp_lift;
					int const far_dist = std::max(48, def->Pool2Reach > 0 ? pool2_dist : pool1_dist);
					float base_slope = static_cast<float>(lamp_z - ground0) / static_cast<float>(far_dist);
					float pitch_reach_scale = 1.0f;
					if (_GpuLights) {
						int const z_ahead = light_ground_z(Move_Coord(origin, aim, 64), on_bridge);
						int const z_behind = light_ground_z(Move_Coord(origin, aim.Right_180(), 64), on_bridge);
						HeadlightLook::PitchResult const pitch = HeadlightLook::Slope_And_Rock_Pitch(
							base_slope, static_cast<float>(z_ahead), static_cast<float>(z_behind), static_cast<float>(ground0), obj->AngleRotatedForwards);
						base_slope = pitch.Slope;
						pitch_reach_scale = pitch.ReachScale;
					}
					int const max_dist = static_cast<int>(static_cast<float>(far_dist + (far_dist / 2)) * pitch_reach_scale);
					int const step = CELL_LEPTON / 8;

					float hit_dist = -1.0f;
					bool hit_structure = false;
					float hit_z = static_cast<float>(ground0);
					int last_z = ground0;
					float prev_gap = static_cast<float>(lamp_z - ground0);
					int prev_z = ground0;
					for (int d = head_fwd + step; d <= max_dist; d += step) {
						Coord const sample = Move_Coord(origin, aim, d);
						int const gz = light_ground_z(sample, on_bridge);
						last_z = gz;
						if (!on_bridge && blocks_light(sample)) {
							hit_dist = static_cast<float>(std::max(head_fwd, d - step));
							hit_z = static_cast<float>(prev_z);
							hit_structure = true;
							break;
						}
						float const gap = (static_cast<float>(lamp_z) - base_slope * static_cast<float>(d)) - static_cast<float>(gz);
						if (gap <= 0.0f) {
							float const f = prev_gap / std::max(0.001f, prev_gap - gap);
							hit_dist = static_cast<float>(d - step) + f * static_cast<float>(step);
							hit_z = static_cast<float>(prev_z) + f * static_cast<float>(gz - prev_z);
							break;
						}
						prev_gap = gap;
						prev_z = gz;
					}

					beam_slope = base_slope;
					if (hit_structure) {
						beam_cut = hit_dist - static_cast<float>(head_fwd) + 384.0f;
					}

					auto set_slot = [&](int slot, float dist, float z, float reach, float str) {
						Coord const p = Move_Coord(origin, aim, static_cast<int>(dist + 0.5f));
						tx[slot] = static_cast<float>(p.X);
						ty[slot] = static_cast<float>(p.Y);
						tz[slot] = z;
						tr[slot] = reach;
						ts[slot] = str;
					};
					auto ground_at = [&](float dist) -> float {
						return static_cast<float>(light_ground_z(Move_Coord(origin, aim, static_cast<int>(dist + 0.5f)), on_bridge));
					};

					float const p1 = static_cast<float>(pool1_dist) * pitch_reach_scale;
					float const p2 = static_cast<float>(pool2_dist) * pitch_reach_scale;
					if (hit_dist >= 0.0f && hit_dist < p1) {
						set_slot(0, hit_dist, hit_z, pool1_reach * 0.65f, 0.32f);
					} else {
						set_slot(0, p1, ground_at(p1), pool1_reach, 0.24f);
						if (def->Pool2Reach > 0) {
							if (hit_dist >= 0.0f && hit_dist < p2) {
								set_slot(1, hit_dist, hit_z, pool2_reach * 0.7f, 0.19f);
							} else if (hit_dist >= 0.0f) {
								set_slot(1, p2, ground_at(p2), pool2_reach, 0.14f);
							} else {
								float const fall = std::clamp(static_cast<float>(ground0 - last_z) / 416.0f, 0.0f, 1.0f);
								set_slot(1, static_cast<float>(max_dist), static_cast<float>(last_z),
									pool2_reach * (1.0f + 0.3f * fall), 0.14f * (1.0f - 0.5f * fall));
							}
						}
					}
				}

				for (int slot = 0; slot < 2; slot++) {
					if (ts[slot] <= 0.0f) {
						track.Str[slot] = 0.0f;
						continue;
					}
					float const want = ts[slot] * beam;
					track.Str[slot] += (want - track.Str[slot]) * pool_ease;
					if (!track.PoolInit && want > 0.0f && track.Str[slot] < 0.005f) {
						track.Str[slot] = want * std::max(pool_ease, 0.18f);
					}
				}

				if (_GpuLights) {
					float const str0 = track.Str[0];
					float const str1 = track.Str[1];
					float const peak_str = std::max(str0, str1);
					if (peak_str > 0.005f) {
						Coord beam_origin = nose;
						float beam_half = 0.0f;
						if (lamp.Pair && !infantry) {
							if (dmg.BlownSide != 0) {
								beam_origin = posed
									? ((dmg.BlownSide < 0) ? stand.Right : stand.Left)
									: Move_Coord(nose, (dmg.BlownSide < 0) ? aim.Right_90() : aim.Left_90(), static_cast<int>(lamp.Side));
							} else {
								beam_half = posed
									? 0.5f * static_cast<float>(std::hypot(static_cast<double>(stand.Left.X - stand.Right.X), static_cast<double>(stand.Left.Y - stand.Right.Y)))
									: lamp.Side;
							}
						}
						float const near_end = std::max(0.0f, (tx[0] - static_cast<float>(nose.X)) * ux + (ty[0] - static_cast<float>(nose.Y)) * uy) + tr[0] * 0.85f;
						float const far_end = (str1 > 0.005f)
							? (std::max(0.0f, (tx[1] - static_cast<float>(nose.X)) * ux + (ty[1] - static_cast<float>(nose.Y)) * uy) + tr[1] * 0.90f)
							: near_end;
						float const max_beam_r = infantry ? 620.0f : 1500.0f;
						float const beam_reach = std::clamp(std::max(near_end, far_end), infantry ? 120.0f : 160.0f, max_beam_r);
						float const base_w0 = (beam_half > 2.0f) ? (beam_half * 1.15f + 24.0f) : std::max(36.0f, static_cast<float>(def->HeadHalf) * 1.15f + 28.0f);
						float const w0 = std::max(infantry ? 26.0f : 36.0f, base_w0 * profile.W0Scale);
						float const ref_dist = std::max(static_cast<float>(pool1_dist - head_fwd), infantry ? 96.0f : 160.0f);
						float const spread = std::clamp((tr[0] * 0.62f) / ref_dist, profile.SpreadMin, profile.SpreadMax);
						float const beam_gain = (Options.HeadlightBeams ? 1.42f : 1.25f) * (infantry ? 1.24f : 1.0f);
						Coord mid(
							beam_origin.X + static_cast<int>(ux * beam_reach * 0.5f + 0.5f),
							beam_origin.Y + static_cast<int>(uy * beam_reach * 0.5f + 0.5f),
							static_cast<int>(tz[0] + 0.5f));
						gl_ctx.Pool = true;
						gl_ctx.Wash = false;
						gl_ctx.LampX = static_cast<float>(beam_origin.X);
						gl_ctx.LampY = static_cast<float>(beam_origin.Y);
						gl_ctx.LampZ = static_cast<float>(head_z(beam_origin));
						gl_ctx.Cut = beam_cut;
						gl_ctx.DirX = ux;
						gl_ctx.DirY = uy;
						gl_ctx.Slope = beam_slope;
						gl_ctx.Start = (profile.Archetype == HeadlightLook::BeamArchetype::Mech)
							? std::max(lamp.Height * 0.72f, 42.0f)
							: (hover ? std::max((lamp.Height + unit_agl) * 0.68f, 44.0f)
								: (Options.HeadlightBeams ? std::min(beam_start, 34.0f) : beam_start));
						gl_ctx.BeamW0 = w0;
						gl_ctx.BeamSpread = spread;
						gl_ctx.BeamHalf = beam_half;
						gl_ctx.BeamTight = profile.Tight;
						add_unit_glow(mid, on_bridge, beam_reach, hr, hg, hb, std::min(1.0f, peak_str * beam_gain * s));
						gl_ctx = GpuGroundLightCtx();

						if (fx_cones_ok && !infantry) {
							float const toward_cam = (ux + uy) * 0.70710678f;
							float const shaft_a = HeadlightLook::Storm_Shaft_Alpha(precip_01, dust_01, blizz_01, ion_01, toward_cam, std::min(1.0f, peak_str * 2.2f * s));
							if (shaft_a > 0.004f) {
								float const shaft_len = std::min(beam_reach * 0.72f, beam_cut);
								if (shaft_len > 64.0f) {
									bool const twin_mmch = lamp.Pair && dmg.BlownSide == 0 && _stricmp(obj->Techno_Type_Class()->Name(), "MMCH") == 0;
									int const cone_count = twin_mmch ? 2 : 1;
									for (int ci = 0; ci < cone_count; ci++) {
										Coord const cone_org = twin_mmch
											? (posed
												? ((ci == 0) ? stand.Left : stand.Right)
												: Move_Coord(beam_origin, (ci == 0) ? aim.Left_90() : aim.Right_90(), static_cast<int>(lamp.Side)))
											: beam_origin;
										float const apex_back = twin_mmch ? 48.0f : 90.0f;
										float const far_hw = twin_mmch
											? (w0 * 0.45f + spread * shaft_len * 0.55f)
											: ((beam_half > 2.0f ? beam_half : 0.0f) + w0 * 0.75f + spread * shaft_len * 0.85f);
										int const gz_src = light_ground_z(cone_org, on_bridge);
										Coord const c_apex(cone_org.X - static_cast<int>(ux * apex_back), cone_org.Y - static_cast<int>(uy * apex_back), head_z(cone_org));
										Coord const c_tip(cone_org.X + static_cast<int>(ux * shaft_len), cone_org.Y + static_cast<int>(uy * shaft_len), gz_src + std::max(8, lamp_lift / 3));
										Coord const c_left(c_tip.X + static_cast<int>(uy * far_hw), c_tip.Y - static_cast<int>(ux * far_hw), c_tip.Z);
										Coord const c_right(c_tip.X - static_cast<int>(uy * far_hw), c_tip.Y + static_cast<int>(ux * far_hw), c_tip.Z);
										Point2D p_a, p_l, p_r;
										if (tac.Coord_To_Pixel(c_apex, p_a) && tac.Coord_To_Pixel(c_left, p_l) && tac.Coord_To_Pixel(c_right, p_r)) {
											auto fx_d = [&](Coord const & cp, Point2D const & pp) -> float {
												return static_cast<float>(-Tactical::Z_Lepton_To_Pixel(cp.Z + 220)) + 32768.0f - static_cast<float>(pp.Y);
											};
											float const lamp_frac = apex_back / (apex_back + shaft_len);
											GpuPost_Fx_Soft_Cone(GPU_FX_LIGHT, GPU_FX_ADD,
												static_cast<float>(p_a.X) + 0.5f, static_cast<float>(p_a.Y) + 0.5f,
												static_cast<float>(p_l.X) + 0.5f, static_cast<float>(p_l.Y) + 0.5f,
												static_cast<float>(p_r.X) + 0.5f, static_cast<float>(p_r.Y) + 0.5f,
												hr, hg, hb, shaft_a * (twin_mmch ? 0.65f : 1.0f) * Dev_Look(DEVLOOK_VEHICLE_LIGHTS), lamp_frac,
												fx_d(c_apex, p_a), fx_d(c_left, p_l), fx_d(c_right, p_r));
										}
									}
								}
							}
						}
					}
				} else {
					for (int slot = 0; slot < 2; slot++) {
						if (track.Str[slot] > 0.005f) {
							Coord p(static_cast<int>(tx[slot] + 0.5f), static_cast<int>(ty[slot] + 0.5f), static_cast<int>(tz[slot] + 0.5f));
							add_unit_glow(p, on_bridge, tr[slot], hr, hg, hb, track.Str[slot] * s);
						}
					}
				}
				track.PoolInit = true;
			} else {
				track.PoolInit = false;
			}
		}

		// A walker and a hovercraft show none, whatever lenses their models have,
		// except Tokyo street-hover transit vehicles (TKTAXI/TKSHTL) that ride urban roads.
		bool const street_hover = hover && TokyoVehLight::Is_Street_Hover(obj->Techno_Type_Class()->Name());
		bool const military_hover = hover && !street_hover;
		bool const model_has_tail = on_model != nullptr && on_model->Tail.Z > 0.0f && !legged && !military_hover;
		if (!vlf_none && unit_tail_level > 0.0f && (model_has_tail || UnitLamps::Has_Taillights((def->Flags & VLF_NO_TAIL) != 0, infantry, legged, sprite_art, non_vehicle, military_hover))) {
			float const on = held_up ? 1.0f : (0.22f + 0.32f * beam);
			float const s = unit_tail_level * on * def->Strength * emp_mul;
			GpuMeshPose::LampSpot const * const tail = (on_model != nullptr && on_model->Tail.Z > 0.0f) ? &on_model->Tail : nullptr;
			int tail_back_len = (tail != nullptr) ? static_cast<int>(-tail->X * GPU_LIGHT_LEPTONS_PER_PX) : def->TailBack;
			int const tail_half = (tail != nullptr) ? static_cast<int>(tail->Y * GPU_LIGHT_LEPTONS_PER_PX) : def->TailHalf;
			int const tail_lift = (tail != nullptr) ? static_cast<int>(tail->Z * GPU_LIGHT_LEPTONS_PER_PX) : 34;
			bool const one_tail = (tail != nullptr) ? tail->One : (def->Flags & VLF_ONE_TAIL) != 0;
			bool const tail_on_turret = (tail != nullptr) && tail->OnTurret;
			Coord tail_base = center;
			DirType tail_fwd = forward;
			if (tail_on_turret) {
				int const t_off = (obj->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(obj)->Class != nullptr)
					? static_cast<UnitClass const *>(obj)->Class->TurretOffset : 0;
				tail_base = Move_Coord(center, forward, t_off);
				tail_fwd = turret_dir;
				tail_back_len += t_off;		// The model's place is counted from the middle of the machine.
			}
			Vehicle3D::LampStand stand;
			GpuMeshPose::LampSpot const by_voxel{ -tail_back_len / GPU_LIGHT_LEPTONS_PER_PX, one_tail ? 0.0f : tail_half / GPU_LIGHT_LEPTONS_PER_PX,
				tail_lift / GPU_LIGHT_LEPTONS_PER_PX, one_tail };
			bool const posed = _GpuLights && !infantry && Vehicle3D::Lamp_Stand(*obj, (tail != nullptr) ? *tail : by_voxel, lamps_of, stand);
			if (posed) {
				tail_fwd = DirType(stand.Aim);
			}
			DirType const tail_back = tail_fwd.Right_180();
			DirType const tail_left = tail_fwd.Left_90();
			DirType const tail_right = tail_fwd.Right_90();
			Coord const rear = posed ? stand.Middle() : Move_Coord(tail_base, tail_back, tail_back_len);
			auto const tail_z = [&](Coord const & p) -> int { return(posed ? rear.Z : lamp_z_at(p, tail_lift)); };
			bool const tail_aside = !posed && tail != nullptr && tail->Y != 0.0f;	// The one there is, beside the middle.
			Coord const behind = Move_Coord(tail_base, tail_back, CELL_LEPTON);
			float const rear_facing = _GpuLights ? HeadlightLook::Facing_Flare_Gain(
				static_cast<float>(behind.X - tail_base.X) / CELL_LEPTON, static_cast<float>(behind.Y - tail_base.Y) / CELL_LEPTON, false) : 0.0f;
			float const tail_rad = held_up ? 2.15f : 1.55f;
			// Weak lamps that look level: they shine themselves and throw nothing on the ground.
			if (one_tail) {
				Coord rpt = tail_aside ? Move_Coord(rear, tail_left, tail_half) : rear;
				if (_GpuLights) rpt.Z = tail_z(rpt);
				float tail_px[2];
				stand.Middle_Px(tail_px);
				add_unit_flare(rpt, 1.0f, 0.08f, 0.04f, std::clamp(0.85f * s * rear_facing, 0.0f, 1.0f), tail_rad, 0, (posed && stand.HasPx) ? tail_px : nullptr);
			} else {
				Coord rl = Move_Coord(rear, tail_left, tail_half);
				Coord rr = Move_Coord(rear, tail_right, tail_half);
				if (_GpuLights) {
					rl.Z = tail_z(rl);
					rr.Z = tail_z(rr);
				}
				if (posed) {
					rl = stand.Left;
					rr = stand.Right;
				}
				add_unit_flare(rl, 1.0f, 0.08f, 0.04f, std::clamp(0.85f * s * rear_facing, 0.0f, 1.0f), tail_rad, 0, (posed && stand.HasPx) ? stand.LeftPx : nullptr);
				add_unit_flare(rr, 1.0f, 0.08f, 0.04f, std::clamp(0.85f * s * rear_facing, 0.0f, 1.0f), tail_rad, 0, (posed && stand.HasPx) ? stand.RightPx : nullptr);
			}
			if (_GpuLights && obj->IsReverseDriving) {
				float const rev_s = unit_tail_level * emp_mul * def->Strength;
				if (one_tail) {
					Coord rv = tail_aside ? Move_Coord(rear, tail_left, tail_half) : rear;
					rv.Z = tail_z(rv);
					float tail_px[2];
					stand.Middle_Px(tail_px);
					add_unit_flare(rv, 0.95f, 0.96f, 1.00f, std::clamp(0.75f * rev_s * rear_facing, 0.0f, 1.0f), 1.65f, 0, (posed && stand.HasPx) ? tail_px : nullptr);
				} else {
					int const inboard = std::max(8, tail_half / 2);
					Coord rv1 = posed
						? Coord((3 * stand.Left.X + stand.Right.X) / 4, (3 * stand.Left.Y + stand.Right.Y) / 4, (3 * stand.Left.Z + stand.Right.Z) / 4)
						: Move_Coord(rear, tail_left, inboard);
					Coord rv2 = posed
						? Coord((stand.Left.X + 3 * stand.Right.X) / 4, (stand.Left.Y + 3 * stand.Right.Y) / 4, (stand.Left.Z + 3 * stand.Right.Z) / 4)
						: Move_Coord(rear, tail_right, inboard);
					if (!posed) {
						rv1.Z = tail_z(rv1);
						rv2.Z = tail_z(rv2);
					}
					float rv1_px[2] = { 0.75f * stand.LeftPx[0] + 0.25f * stand.RightPx[0], 0.75f * stand.LeftPx[1] + 0.25f * stand.RightPx[1] };
					float rv2_px[2] = { 0.25f * stand.LeftPx[0] + 0.75f * stand.RightPx[0], 0.25f * stand.LeftPx[1] + 0.75f * stand.RightPx[1] };
					add_unit_flare(rv1, 0.95f, 0.96f, 1.00f, std::clamp(0.72f * rev_s * rear_facing, 0.0f, 1.0f), 1.50f, 0, (posed && stand.HasPx) ? rv1_px : nullptr);
					add_unit_flare(rv2, 0.95f, 0.96f, 1.00f, std::clamp(0.72f * rev_s * rear_facing, 0.0f, 1.0f), 1.50f, 0, (posed && stand.HasPx) ? rv2_px : nullptr);
				}
			}
		}

		// 2-pass additive lighting:
		//   Pass 1: Tokyo Blue-Zone specialty beacons, patlites, andon signs & hover/UV underglow (TokyoVehLight::Evaluate).
		//   Pass 2: Additive traffic status lights (brake/hazard/turn/stock responder lightbars via RoadTraffic::Evaluate_Status_Light),
		//           which already applies TokyoVehLight::Rear_Facing_Gain to low rear/front status emitters (so Pass 2 does not attenuate them twice),
		//           plus twin crimson tail-markers on the rear end of RailTraffic consists.
		if (_GpuLights && !infantry) {
			char const * const unit_name = obj->Techno_Type_Class()->Name();
			float const spec_night = std::max(head_level, lamp_dark);
			float const tokyo_rear_gain = TokyoVehLight::Rear_Facing_Gain(static_cast<int>(forward.As_Dir256()));
			auto emit_tokyo_lights = [&](TokyoVehLight::Result const & res) {
				for (int ei = 0; ei < res.Count; ei++) {
					TokyoVehLight::Emitter const & em = res.Emitters[ei];
					Coord pos = center;
					if (em.FwdLeptons != 0) {
						pos = Move_Coord(pos, em.FwdLeptons > 0 ? forward : back, std::abs(em.FwdLeptons));
					}
					if (em.SideLeptons != 0) {
						pos = Move_Coord(pos, em.SideLeptons > 0 ? right : left, std::abs(em.SideLeptons));
					}
					if (em.GroundStrength > 0.005f && em.GroundReach > 1.0f) {
						add_unit_glow(pos, on_bridge, em.GroundReach, em.R, em.G, em.B, em.GroundStrength);
					}
					float const flare_str = em.FlareStrength;
					if (flare_str > 0.025f && em.FlareRadiusPx > 0.1f) {
						Coord fpos = pos;
						fpos.Z = lamp_z_at(fpos, em.HeightLeptons);
						Vehicle3D::LampStand stand;
						GpuMeshPose::LampSpot const spot{ em.FwdLeptons / GPU_LIGHT_LEPTONS_PER_PX, -em.SideLeptons / GPU_LIGHT_LEPTONS_PER_PX,
							em.HeightLeptons / GPU_LIGHT_LEPTONS_PER_PX, true };
						bool const em_posed = Vehicle3D::Lamp_Stand(*obj, spot, lamps_of, stand);
						if (em_posed) {
							fpos = stand.Left;
						}
						add_unit_flare(fpos, em.R, em.G, em.B, flare_str, em.FlareRadiusPx, em.Streak ? GPU_LIGHT_STREAK : 0, (em_posed && stand.HasPx) ? stand.LeftPx : nullptr);
					}
				}
			};
			bool const has_spec_type = !vlf_none && TokyoVehLight::Has_Specialty_Lights(unit_name);
			if (has_spec_type) {
				bool const spec_active = under_way || held_up || working || RoadTraffic::Is_Managed_Unit(obj->Fetch_ID());
				TokyoVehLight::Result const spec = TokyoVehLight::Evaluate(
					unit_name, light_game_sec, unit_hash, spec_night, emp_mul, spec_active, calm_ion);
				if (spec.Count > 0) {
					emit_tokyo_lights(spec);
				}
			}
			if (!vlf_none) {
				TokyoVehLight::Result status_lights;
				if (RoadTraffic::Evaluate_Status_Light(
						obj->Fetch_ID(), light_game_sec, unit_hash, spec_night, emp_mul, calm_ion, has_spec_type, status_lights)) {
					emit_tokyo_lights(status_lights);
				}
			}
			if (rail_tail_car && tokyo_rear_gain > 0.02f) {
				int const tail_back_len = (def->TailBack > 0) ? def->TailBack : 150;
				int const tail_half_w = (def->TailHalf > 0) ? def->TailHalf : 28;
				float const marker_vis = (0.52f + 0.48f * spec_night) * emp_mul;
				float const marker_str = std::clamp(0.92f * marker_vis * tokyo_rear_gain, 0.0f, 1.0f);
				if (marker_str > 0.025f) {
					TokyoVehLight::Result rail_tail;
					TokyoVehLight::Emitter & t0 = rail_tail.Emitters[rail_tail.Count++];
					t0.FwdLeptons = -tail_back_len;
					t0.SideLeptons = -tail_half_w;
					t0.HeightLeptons = 40;
					t0.R = 1.00f; t0.G = 0.07f; t0.B = 0.05f;
					t0.FlareStrength = marker_str;
					t0.FlareRadiusPx = 2.05f;
					t0.GroundStrength = (spec_night > 0.15f) ? std::clamp(0.16f * spec_night * emp_mul, 0.0f, 0.24f) : 0.0f;
					t0.GroundReach = 110.0f;

					TokyoVehLight::Emitter & t1 = rail_tail.Emitters[rail_tail.Count++];
					t1.FwdLeptons = -tail_back_len;
					t1.SideLeptons = tail_half_w;
					t1.HeightLeptons = 40;
					t1.R = 1.00f; t1.G = 0.07f; t1.B = 0.05f;
					t1.FlareStrength = marker_str;
					t1.FlareRadiusPx = 2.05f;
					emit_tokyo_lights(rail_tail);
				}
			}
		}
	};

	if (head_level > 0.0f || tail_level > 0.0f || lamp_dark > 0.04f || RoadTraffic::Has_Active_Lighting()) {
		for (int ui = 0; ui < Units.Count() && ground_count < max_ground_glows - 8; ui++) {
			UnitClass * u = Units[ui];
			if (u == NULL || u->IsInLimbo || !u->IsActive || u->Class == NULL) continue;
			if (u->Cloak != UNCLOAKED || u->Visual_Character() != VISUAL_NORMAL) continue;	// Any stealth state: no light.
			if (u->Class->HabitatTerms.IsLocked) continue;	// An animal carries no lamps.
			light_object(u, find_def(u->Class, u->Class->Name()), true, false, u->Class->IsToHarvest || u->Class->IsToVeinHarvest);
		}
		for (int ii = 0; ii < Infantry.Count() && ground_count < max_ground_glows - 4; ii++) {
			InfantryClass * inf = Infantry[ii];
			if (inf == NULL || inf->IsInLimbo || !inf->IsActive || inf->Class == NULL) continue;
			if (inf->Cloak != UNCLOAKED || inf->Visual_Character() != VISUAL_NORMAL || inf->Is_Disguise_Shown()) continue;
			light_object(inf, find_def(inf->Class, inf->Class->Name()), false, true, false);
		}
		double const air_sec = RenderInterp::Game_Seconds();
		for (int ai = 0; ai < Aircraft.Count() && ground_count < max_ground_glows - 4; ai++) {
			AircraftClass * a = Aircraft[ai];
			if (a == NULL || a->IsInLimbo || !a->IsActive || a->Class == NULL) continue;
			if (a->Cloak != UNCLOAKED || a->Visual_Character() != VISUAL_NORMAL) continue;
			VehicleLightDef const * def = find_def(a->Class, a->Class->Name());
			if (def == NULL || (def->Flags & VLF_AIRCRAFT) == 0) continue;

			Coord air_pos = a->Center_Coord();
			{
				Point2D const apx = tac.Coord_To_Pixel_Absolute(air_pos) - Point2D(tac.TacPixelX, tac.TacPixelY);
				int const air_margin = 512;
				if (apx.X < -air_margin || apx.X > TacticalRect.Width + air_margin
					|| apx.Y < -air_margin || apx.Y > TacticalRect.Height + air_margin) {
					auto const gone = _LightTracks.find(a);
					bool const air_unloading = a->Get_Mission() == MISSION_UNLOAD && a->Cargo.Is_Something_Attached();
					bool const air_needed = UnitActivity::Aircraft_Lights_Needed(
						a->HeightAGL > 0, UnitActivity::Under_Way(a) || a->Locomotion->Is_Moving(), UnitActivity::Held_Up(a), air_unloading);
					if (gone != _LightTracks.end() || air_needed) {
						LightTrack & air_track = (gone != _LightTracks.end()) ? gone->second : _LightTracks[a];
						air_track.PoolInit = false;
						air_track.Seen = now;
						if (air_needed) {
							air_track.Active = now;
						}
					}
					continue;
				}
			}

			LightTrack & air_track = _LightTracks[a];
			air_track.Seen = now;
			bool const air_unloading = a->Get_Mission() == MISSION_UNLOAD && a->Cargo.Is_Something_Attached();
			if (UnitActivity::Aircraft_Lights_Needed(a->HeightAGL > 0, UnitActivity::Under_Way(a) || a->Locomotion->Is_Moving(), UnitActivity::Held_Up(a), air_unloading)) {
				air_track.Active = now;
			}
			float const air_lit = UnitActivity::Level(now - air_track.Active);
			if (air_lit <= 0.0f) continue;

			unsigned short raw_facing = static_cast<unsigned short>(a->SecondaryFacing.Current().As_Int());
			RenderInterp::Lerp(a, air_pos, nullptr, &raw_facing);
			if (Map.Is_Shrouded_Apparent(air_pos) || Map.Is_Fogged_Apparent(air_pos)) continue;

			DirType const aim(static_cast<int>(raw_facing));
			DirType const left = aim.Left_90();
			DirType const right = aim.Right_90();

			int const ground_z = light_ground_z(air_pos, a->IsOnBridge);
			int const agl = std::max(0, air_pos.Z - ground_z);
			float const agl_norm = std::clamp(static_cast<float>(agl) / 640.0f, 0.0f, 1.0f);
			float const wash_atten = (1.0f - agl_norm) * (1.0f - agl_norm);
			float const air_night = (0.25f + 0.75f * head_level) * air_lit;
			if (wash_atten > 0.02f) {
				Coord wash_at = Move_Coord(air_pos, aim, static_cast<int>(static_cast<float>(def->Pool1Dist) * (0.35f + 0.65f * (1.0f - agl_norm))));
				wash_at.Z = light_ground_z(wash_at, a->IsOnBridge);
				float const wash_reach = static_cast<float>(def->Pool1Reach) * (0.75f + 0.25f * (1.0f - agl_norm));
				float const wash_strength = 0.28f * air_night * def->Strength * wash_atten;
				if (_GpuLights) gl_ctx.Wash = true;
				add_unit_glow(wash_at, a->IsOnBridge, wash_reach, 1.0f, 0.94f, 0.78f, wash_strength);
				gl_ctx = GpuGroundLightCtx();
			}

			if (_GpuLights) {
				float wing_pulse = 1.0f, tail_strobe = 0.0f;
				Gpu_Aircraft_Nav_Pulse(static_cast<int>(a->Fetch_ID()), air_sec, wing_pulse, tail_strobe);
				lamps_of = air_pos;
				auto add_nav_flare = [&](Coord const & pos, float r, float g, float b, float s, float rad_px, int flags, float const * exact_px = nullptr) {
					if (s < 0.03f) return;
					float fx = 0.0f;
					float fy = 0.0f;
					if (exact_px != nullptr) {
						fx = exact_px[0];
						fy = exact_px[1];
					} else {
						Point2D const pt = lamp_pixel(pos);
						fx = static_cast<float>(pt.X);
						fy = static_cast<float>(pt.Y);
					}
					float const sx = fx + static_cast<float>(TacticalRect.X);
					float const sy = fy + static_cast<float>(TacticalRect.Y);
					if (sx < static_cast<float>(ground_clip.X - 16) || sx >= static_cast<float>(ground_clip.X + ground_clip.Width + 16) ||
						sy < static_cast<float>(ground_clip.Y - 16) || sy >= static_cast<float>(ground_clip.Y + ground_clip.Height + 16)) return;
					GpuWorldLight fl;
					fl.Kind = GPU_LIGHT_FLARE;
					fl.X = fx;
					fl.Y = fy;
					fl.Z = static_cast<float>(pos.X + pos.Y) * (12.0f / 256.0f) - static_cast<float>(tac.TacPixelY) + 64.0f;
					fl.Reach = rad_px * 2.0f;
					fl.R = r * s * 0.45f;
					fl.G = g * s * 0.45f;
					fl.B = b * s * 0.45f;
					Gpu_Light_Add_World(fl, NULL);
					fl.Flags = flags;
					fl.Reach = rad_px;
					fl.R = (0.5f + 0.5f * r) * s;
					fl.G = (0.5f + 0.5f * g) * s;
					fl.B = (0.5f + 0.5f * b) * s;
					Gpu_Light_Add_World(fl, NULL);
				};
				// Its lights on its 3D model, where they are not where the voxel has them.
				GpuMeshPose::LampPlace const * const on_model = Vehicle3D::Lamps(*a);
				GpuMeshPose::LampSpot wing{ 0.0f, def->HeadHalf / GPU_LIGHT_LEPTONS_PER_PX };
				GpuMeshPose::LampSpot landing{ def->HeadFwd / GPU_LIGHT_LEPTONS_PER_PX, 0.0f, 0.0f, true };
				GpuMeshPose::LampSpot tail{ -def->TailBack / GPU_LIGHT_LEPTONS_PER_PX, 0.0f, 0.0f, true };
				if (on_model != nullptr) {
					if (on_model->Wing.Z > 0.0f) wing = on_model->Wing;
					if (on_model->Head.Z > 0.0f) landing = on_model->Head;
					if (on_model->Tail.Z > 0.0f) tail = on_model->Tail;
				}
				// They bank and pitch with the model.
				auto const stand_at = [&](GpuMeshPose::LampSpot const & spot) {
					Vehicle3D::LampStand stand;
					if (!Vehicle3D::Lamp_Stand(*a, spot, air_pos, stand)) {
						int const half = static_cast<int>(spot.Y * GPU_LIGHT_LEPTONS_PER_PX);
						Coord mid = Move_Coord(air_pos, aim, static_cast<int>(spot.X * GPU_LIGHT_LEPTONS_PER_PX));
						mid.Z += static_cast<int>(spot.Z * GPU_LIGHT_LEPTONS_PER_PX);
						stand.Left = Move_Coord(mid, left, half);
						stand.Right = spot.One ? stand.Left : Move_Coord(mid, right, half);
					}
					return(stand);
				};
				Vehicle3D::LampStand const wings = stand_at(wing);
				add_nav_flare(wings.Left, 1.0f, 0.14f, 0.10f, 0.62f * air_night * wing_pulse, 2.5f, 0, wings.HasPx ? wings.LeftPx : nullptr);
				add_nav_flare(wings.Right, 0.18f, 1.0f, 0.28f, 0.62f * air_night * wing_pulse, 2.5f, 0, wings.HasPx ? wings.RightPx : nullptr);
				Vehicle3D::LampStand const tail_stand = stand_at(tail);
				float tail_px[2];
				tail_stand.Middle_Px(tail_px);
				add_nav_flare(tail_stand.Middle(), 1.0f, 0.85f, 0.80f, 0.85f * tail_strobe * (0.45f + 0.55f * night) * air_lit, 3.5f, GPU_LIGHT_STREAK, tail_stand.HasPx ? tail_px : nullptr);
				float const land_level = 1.0f - std::clamp(static_cast<float>(agl) / 520.0f, 0.0f, 1.0f);
				Vehicle3D::LampStand const nose = stand_at(landing);
				add_nav_flare(nose.Left, 1.0f, 0.94f, 0.76f, 0.55f * air_night * land_level, 2.5f, 0, nose.HasPx ? nose.LeftPx : nullptr);
				if (!landing.One) {
					add_nav_flare(nose.Right, 1.0f, 0.94f, 0.76f, 0.55f * air_night * land_level, 2.5f, 0, nose.HasPx ? nose.RightPx : nullptr);
				}
			}
		}
	} else if (_GpuLights) {
		for (int ui = 0; ui < Units.Count() && ground_count < max_ground_glows - 8; ui++) {
			UnitClass * u = Units[ui];
			if (u == NULL || u->IsInLimbo || !u->IsActive || u->Class == NULL || !u->Class->IsTrain) continue;
			if (u->Cloak != UNCLOAKED || u->Visual_Character() != VISUAL_NORMAL) continue;
			if (!RailTraffic::Is_Consist_Tail_Car(u->Fetch_ID())) continue;
			light_object(u, find_def(u->Class, u->Class->Name()), true, false, false);
		}
	}
}


/// <summary>
/// Renders the tactical map for one display pass.
/// A frame is assembled from several passes. The pan pass scrolls the cached surfaces, the
/// background pass rebuilds the terrain layers into them, and the foreground pass draws the
/// objects and overlays on top. A caller with no reason to split the work asks for
/// DRAW_PASS_FULL and gets all of it in one call.
/// </summary>
/// <param name="surface">The composite surface the foreground objects are drawn onto.</param>
/// <param name="fullredraw">Redraw the whole view rather than just the scrolled strips?</param>
/// <param name="drawpass">Which rendering pass to perform. See DrawPassType.</param>
void Tactical::Render(Surface & surface, bool fullredraw, int drawpass)
{
	BStart(BENCH_TACTICAL);
	++_GpuHeatSerial;
	if (_GpuHeatSerial == 0) {
		_GpuHeatSerial = 1;
		_GpuHeatBuiltSerial = 0;
	}

	/*
	 * The view is always drawn at the tick's own TacPixel position (no camera sub-pixel
	 * offset): the cached tile surface is only valid for whole-pixel pans, as upstream.
	 */

	/*
	 * Set true when the view scrolled further than one screen, so the still-valid region can no
	 * longer be blitted and a full redraw is forced. It persists across the passes of a frame.
	 */
	static bool scrolled_off_screen = false;
	static bool copied_tiles = false;
	static bool light_frame_begun = false;

	/*
	 * The composite surface to draw the foreground objects onto. This tracks the front buffer
	 * across the surface swap performed during the pan pass.
	 */
	Surface * composite = &surface;

	SelectableObjects.clear();

	// Presentation-only FPS perspective view: replace isometric tile/overlay passes with frustum 3D gather.
	static bool prev_fps_render = false;
	if (FpsCamera::Active() && GpuSprite_Skip_Cpu && !Debug_Map) {
		prev_fps_render = true;
		if (drawpass == DRAW_PASS_FOREGROUND || drawpass == DRAW_PASS_FULL) {
			int const fw = (VisibleSurface != NULL) ? VisibleSurface->Get_Width() : TacticalRect.Width;
			int const fh = (VisibleSurface != NULL) ? VisibleSurface->Get_Height() : TacticalRect.Height;
			GpuFps_Gather_Scene(*this, FpsCamera::State(), fw, fh);
			Viewdiag_Frame_Drawn();
			LastTacticalCoord.X = TacticalCoord.X;
			LastTacticalCoord.Y = TacticalCoord.Y;
			LastTacPixelX = TacPixelX;
			LastTacPixelY = TacPixelY;
			IsFirstRender = false;
			IsToRedraw = false;
			light_frame_begun = false;
			Reset_Dirty_Rectangles();
			CellRedraw.clear();
		}
		BEnd(BENCH_TACTICAL);
		return;
	}
	if (prev_fps_render) {
		prev_fps_render = false;
		fullredraw = true;
		IsFirstRender = true;
		Skip_Buffers_Forget();
	}

	if (!GpuSprite_Skip_Cpu && _CpuBuffersSkipped) {
		fullredraw = true;
	}
	if (!GpuSprite_Skip_Cpu || IsFirstRender) {
		Skip_Buffers_Forget();	// GPU world view buffer resets: only from one skip frame to the next.
	}

	/*
	 * Once per frame (the pan pass opens it), dirty any building body whose appearance changed
	 * without the building flagging itself, before the passes decide whether to rebuild.
	 */
	if ((drawpass == DRAW_PASS_PAN || drawpass == DRAW_PASS_FULL) && !Debug_Map && MainWindow) {
		Refresh_Changed_Building_Bodies(*this, Rect(TacticalRect.X - 64, TacticalRect.Y - 64, TacticalRect.Width + 128, TacticalRect.Height + 128), fullredraw);
	}

	bool has_selectable_buildings = Contains_Selectable_Buildings(TacticalRect);

	/*
	 * Work out how far the view has panned since the last frame. A pan smaller than the view can be
	 * satisfied by blitting the still-valid region and only redrawing the strips that scrolled in;
	 * a larger pan forces a full redraw.
	 */
	int xoffset = LastTacPixelX - TacPixelX;
	int yoffset = LastTacPixelY - TacPixelY;

	if (drawpass == DRAW_PASS_PAN) {
		copied_tiles = false;

		/*
		 * A map that does not fill an axis has no legal pan there. Sliding the tile
		 * cache on that axis copies the terrain into the empty margins as a frozen still.
		 * The first frame must also rebuild from scratch: LastTacPixel starts at zero, so a
		 * pan blit would otherwise shift an empty cache and only redraw the exposed strips.
		 */
		Point2D minimum;
		Point2D maximum;
		Tactical_Position_Limits(minimum, maximum);
		if (maximum.X < minimum.X) {
			xoffset = 0;
		}
		if (maximum.Y < minimum.Y) {
			yoffset = 0;
		}

		/*
		 * Stock behaviour: only the first frame, an off-screen jump or a whole-map view
		 * rebuilds everything. Otherwise the tile cache is panned and only the exposed strips
		 * and dirty areas are redrawn. (A forced every-frame rebuild at >800px / Modern HD
		 * used to live here and cost ~10x the tactical time at 4K.)
		 */
		if (IsFirstRender || (View_Shows_Whole_Map() && (LastTacPixelX != TacPixelX || LastTacPixelY != TacPixelY))) {
			fullredraw = true;
			scrolled_off_screen = true;
		} else if (abs(xoffset) < TacticalRect.Width && abs(yoffset) < TacticalRect.Height) {
			scrolled_off_screen = false;
		} else {
			fullredraw = true;
			scrolled_off_screen = true;
		}
	} else {
		if (scrolled_off_screen) {
			fullredraw = true;
		}
	}

	/*
	 * Either the whole view, or just the strips the pan exposed.
	 */
	if (fullredraw) {
		xoffset = 0;
		yoffset = 0;
	}
	if (fullredraw || xoffset != 0 || yoffset != 0 || IsFirstRender) {
		CompositeDirty_Notify_Full_Tactical();
	}

	/*
	 * Decide whether the cached layers actually need to be rebuilt this pass. A pending redraw,
	 * selectable buildings, dirty areas or a pixel pan all force a rebuild; but once the first
	 * frame has been rendered, a pan is only honoured if the world coordinate also changed. The
	 * foreground pass never rebuilds the cached layers.
	 */
	// Rising walls register their dirty areas before the decision, so the cached layers are rebuilt under them.
	if (drawpass != DRAW_PASS_FOREGROUND) {
		WallRise::Frame_Begin();
	}
	bool render;
	/*
	 * Either the whole view, or just the strips the pan exposed.
	 */
	if (fullredraw) {
		render = true;
	} else if (IsFirstRender) {
		if (has_selectable_buildings) {
			render = true;
		} else {
			render = IsToRedraw || DirtyAreas.Count() != 0 || TacPixelX != LastTacPixelX || TacPixelY != LastTacPixelY;
		}
	} else if (has_selectable_buildings) {
		render = true;
	} else if (DirtyAreas.Count() == 0 && IsToRedraw) {
		render = true;
	} else if (DirtyAreas.Count() == 0 && TacticalCoord.X == LastTacticalCoord.X && TacticalCoord.Y == LastTacticalCoord.Y) {
		render = false;
	} else {
		render = IsToRedraw || DirtyAreas.Count() != 0 || TacPixelX != LastTacPixelX || TacPixelY != LastTacPixelY;
	}

	if (drawpass == DRAW_PASS_PAN || drawpass == DRAW_PASS_FULL) {
		light_frame_begun = false;
	}
	if (drawpass != DRAW_PASS_PAN && !light_frame_begun) {
		light_frame_begun = true;
		/*
		 * GPU world view light pass (gpulight.h): initialized before DRAW_PASS_BACKGROUND so
		 * buildings, bibs, walls, overlays, veins, and trees draw with the same _LightFrame,
		 * sun, glow, and cast-shadow state as DRAW_PASS_FOREGROUND / DRAW_PASS_FULL.
		 */
		_GpuLights = GpuSprite_Skip_Cpu && TacticalMap != NULL
			&& GpuLight_Is_Available() && GpuTerrain_Get_World_Depth(NULL);
		_GpuObjLights.clear();
		_GpuObjOwners.clear();
		_GpuObjIndex.clear();
		_GpuObjLightGrid.Invalidate();
		if (_GpuLights) {
			GpuLightView light_view;
			light_view.TacPixelX = TacPixelX;
			light_view.TacPixelY = TacPixelY;
			light_view.Width = TacticalRect.Width;
			light_view.Height = TacticalRect.Height;
			light_view.ZPixPerLepton = Gpu_Light_ZPix();
			if (Gpu_Night_Lamps() && Theater_Traits(Scen->Theater).IsNightLamps) {
				light_view.ReliefHouses = Viewdiag_Light_Tune(6, GpuMaterialLook::LAMP_NIGHT_HOUSES);
				light_view.ReliefThings = Viewdiag_Light_Tune(5, GpuMaterialLook::LAMP_NIGHT_THINGS);
			}
			light_view.DepthBias = Gpu_Light_Depth_Bias(TacticalRect.Width, TacticalRect.Height);
			light_view.Water = true;			// _GpuLights already means a GPU-drawn Modern HD frame.
			light_view.WaterClock = Gpu_Water_Clock();
			// Wet pavement (docs/gpu_weather_surfaces.md section 2): lights reflect on it while it is wet.
			GpuSurfaceWeather const surface = Gpu_Surface_Weather();
			light_view.PaveWet = surface.Wet;
			light_view.PaveRain = surface.Rain;
			light_view.UrbanRain = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
			light_view.NightHeadroom = IonStormClass::Render_Night_Headroom(false);
			light_view.NightHeadroomObject = IonStormClass::Render_Night_Headroom(true);
			IonStormClass::Render_Night_Tint(light_view.NightTint);
			GpuLight_Begin_Frame(light_view);
			if (VfxDemo::RainSim || VfxDemo::WaterSim) VfxDemo::Begin_Rain_Lights();
			Gpu_Light_Update_Occluders();		// Shadows: ground and structure heights per cell.
		} else {
			GpuLight_Clear();
			_GpuTibLights.clear();
			_GpuPrevUnitLights.clear();
			_GpuDrawnInfantry.clear();
		}
		{
			bool light_changed = false;
			for (int bi = 0; bi < Buildings.Count(); bi++) {
				BuildingClass * b = Buildings[bi];
				if (b != NULL && b->IsActive && b->Class != NULL && b->LightSource != NULL) {
					bool const want_gpu_3d = Building_Uses_Gpu_3D_Light(b->Class, _GpuLights);
					if (b->LightSource->IsGpu3DLight != want_gpu_3d) {
						b->LightSource->IsGpu3DLight = want_gpu_3d;
						light_changed = true;
					}
				}
			}
			bool const night_lamps = Gpu_Night_Lamps();
			for (int index = 0; index < LightSourceClass::Night_Terrain().Count(); index++) {
				LightSourceClass * light = LightSourceClass::Night_Terrain()[index]->Light_Source();
				if (light != NULL && light->IsGpu3DLight != night_lamps) {
					light->IsGpu3DLight = night_lamps;
					light_changed = true;
				}
			}
			if (light_changed) {
				LightSourceClass::Refresh_Enabled_Lights();
			}
		}
		GpuSprite_Set_Light_Frame(_GpuLights);
		{
			float const glow_night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
			float const glow_dark = std::max(glow_night, IonStormClass::Render_Storm_Darkness() * GpuMaterialLook::EM_STORM_SHARE);
			Gpu_Glow_Begin_Frame(_GpuLights && Options.BuildingNightLights, Gpu_Light_Smooth(GpuMaterialLook::EM_NIGHT_ON, GpuMaterialLook::EM_NIGHT_FULL, glow_dark));
		}
		{
			GpuSunState sun;
			bool const sun_on = Gpu_Sun_State(sun);
			GpuSprite_Set_Sun(_GpuLights && sun_on, sun);
			// Painted shadows by the hour and weather (gpu_lighting.md section 20).
			DaylightLookType look;
			IonStormClass::Render_Daylight_Look(look);
			float const day_k = Dev_Look(DEVLOOK_DAYLIGHT);
			float const shadow_dark = 0.5f + (look.ShadowDark - 0.5f) * day_k;
			float const shadow_stretch = 1.0f + (look.ShadowStretch - 1.0f) * day_k;
			bool const snow_theatre = (Scen != NULL && Scen->Theater == THEATER_SNOW);
			float const snow_day = snow_theatre ? (1.0f - std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f)) : 0.0f;
			Backend_Set_Hdr_Snow(snow_theatre);
			GpuSprite_Set_Painted_Shadow(shadow_dark, shadow_stretch, snow_day);
			GpuMesh_Set_Map_Corner(TacPixelX, TacPixelY);
			// The shadow cliffs cast on the ground and on objects takes the same two numbers.
			_SunShadow = SunShadow::Make_State(_GpuLights && GpuLight_Get_Occluder_Texture(NULL), shadow_dark, shadow_stretch);
			if ((Viewdiag_Effects_Off() & VIEWDIAG_OFF_SPAN_SHELTER) != 0) {
				_SunShadow.Shelter = 0.0f;
			}
			GpuTerrain_Set_Sun_Shadow(_SunShadow);
			GpuSprite_Set_Cast_Shadows(_SunShadow.On);		// Structure shadows are drawn as cast shadows with it.

			// Targeted Pacific Northwest and Tokyo post-rain sunbreak and misty twilight volumetric shafts.
			GpuGodRaysParams gr;
			if (Gpu_GodRays_Enabled() && _GpuLights && GpuLight_Get_Occluder_Texture(NULL)) {
				float wet = 0.0f, surf_rain = 0.0f, surf_snow = 0.0f, surf_dust = 0.0f;
				IonStormClass::Render_Surface_State(wet, surf_rain, surf_snow, surf_dust);
				float const cloud = IonStormClass::Render_Cloud_Cover();
				float const daylight = static_cast<float>(std::clamp(IonStormClass::Weather_Daylight(), 0, 1024)) / 1024.0f;
				float const ion = std::clamp(IonStormClass::Render_Ion_Storm(), 0.0f, 1.0f);
				float const ray_gate = Atmosphere::Sunbreak_Rays(
					static_cast<Atmosphere::Env>(IonStormClass::Render_Env()), wet, surf_rain, cloud, look.Fog, daylight, look.LowSun, ion);
				if (ray_gate > 0.005f) {
					SunShadow::State const ray_sun = _SunShadow.On
						? _SunShadow
						: SunShadow::Make_State(true, 1.0f, std::max(shadow_stretch, 0.85f));
					float vis = 0.0f, dust_density = 0.0f, angle_k = 1.0f;
					Gpu_GodRays_Look(look, shadow_stretch, gr.BeamRgb, vis, dust_density, angle_k);
					float const strength = 0.72f * ray_gate * dust_density * vis * angle_k * Dev_Look(DEVLOOK_WEATHER) * Dev_Look(DEVLOOK_DAYLIGHT);
					gr.Active = (strength > 0.003f);
					gr.SunX = ray_sun.SunX;
					gr.SunY = ray_sun.SunY;
					gr.Tan = ray_sun.Tan;
					gr.Stretch = shadow_stretch;
					gr.Strength = strength;
					gr.Clock = static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 100000.0));
					gr.GapMask = 0.85f;
					gr.GapShift = 3.7f;
				}
				if (Viewdiag_Logging()) {
					DebugString("[GODRAYS] active=%d gate=%.3f strength=%.3f wet=%.2f rain=%.2f cloud=%.2f fog=%.3f daylight=%.2f low=%.2f\n",
						gr.Active ? 1 : 0, ray_gate, gr.Strength, wet, surf_rain, cloud, look.Fog, daylight, look.LowSun);
				}
			}
			GpuLight_Set_God_Rays(gr);
		}
	}

	if (drawpass != DRAW_PASS_FOREGROUND && render) {

		/*
		 * The magnitude of the pan, and the source/destination rectangles for shifting the
		 * still-valid portion of the cached surface across by that amount.
		 */
		unsigned panwidth = abs(xoffset);
		unsigned panheight = abs(yoffset);
		int ystart = (yoffset >= 0) ? 0 : -yoffset;
		int xstart = (xoffset >= 0) ? 0 : -xoffset;

		Rect sourcerect(TacticalDimensions.X + xstart, TacticalDimensions.Y + ystart,
					TacticalDimensions.Width - panwidth, TacticalDimensions.Height - panheight);
		Rect destrect(TacticalDimensions.X + ((xoffset <= 0) ? 0 : xoffset),
					TacticalDimensions.Y + ((yoffset <= 0) ? 0 : yoffset),
					TacticalDimensions.Width - panwidth, TacticalDimensions.Height - panheight);

		if (GpuSprite_Skip_Cpu) {
			_CpuBuffersSkipped = true;
		} else if (xoffset != 0 || yoffset != 0) {
			if (drawpass == DRAW_PASS_PAN || drawpass == DRAW_PASS_FULL) {
				TileSurface->Blit_From(destrect, *TileSurface, sourcerect);
			}
			if (drawpass == DRAW_PASS_PAN || drawpass == DRAW_PASS_FULL) {
				DepthBuffer->Pan(-xoffset, -yoffset, 0xFFFFu);
			}
			if (drawpass == DRAW_PASS_PAN || drawpass == DRAW_PASS_FULL) {
				AlphaBuffer->Pan(-xoffset, -yoffset, 0x7Fu);
			}
		} else {
			/*
			 * Phase 1 (A): the PAN pass no longer fills. gscreen.cpp always follows PAN with
			 * BACKGROUND under the same redraw flag, and BACKGROUND's fullredraw is a superset of
			 * PAN's (scrolled_off_screen carries it), so the fill below in the BACKGROUND/FULL
			 * branch always runs on the same frames. DRAW_PASS_FULL keeps its fill here.
			 */
			bool pan_fill = Phase1_Optimisations ? (drawpass == DRAW_PASS_FULL) : (drawpass == DRAW_PASS_PAN || drawpass == DRAW_PASS_FULL);
			if (fullredraw && pan_fill) {
				DepthBuffer->Fill(0xFFFFu);
				AlphaBuffer->Fill(127u);
			}
		}

		if (drawpass == DRAW_PASS_PAN) {
			BEnd(BENCH_TACTICAL);
			return;
		}

		if (!Debug_Map && !(GpuSprite_Skip_Cpu && fullredraw)) {
			Register_Dirty_Buildings(Rect(TacticalRect.X - 64, TacticalRect.Y - 64, TacticalRect.Width + 128, TacticalRect.Height + 128));
		}

		Surface * prevlogical = LogicalSurface;
		LogicalSurface = TileSurface;
		{
			CompositeDirtyKnownLockScope known_lock;
			LogicalSurface->Lock();
		}

		if (drawpass == DRAW_PASS_BACKGROUND || drawpass == DRAW_PASS_FULL) {

			/*
			 * Build the two redraw strips that the pan exposed. 'xpanrect' is the full-height strip
			 * revealed by horizontal scrolling (left edge if scrolled right, right edge if scrolled
			 * left), 'ypanrect' the strip revealed by vertical scrolling. 'bounds' is the region
			 * that the blit above preserved, used to clip the depth wipe and shroud.
			 */
			bool scrolled_left = LastTacPixelX > TacPixelX;
			bool scrolled_right = LastTacPixelX < TacPixelX;
			bool scrolled_up = LastTacPixelY > TacPixelY;
			bool scrolled_down = LastTacPixelY < TacPixelY;

			Rect leftstrip(TacticalRect.X, TacticalRect.Y, panwidth, TacticalRect.Height);
			Rect rightstrip(TacticalRect.X + TacticalRect.Width - panwidth, TacticalRect.Y, panwidth, TacticalRect.Height);
			Rect leftclip = Intersect(leftstrip, TacticalRect);
			Rect rightclip = Intersect(rightstrip, TacticalRect);

			Rect topstrip;
			Rect bottomstrip;
			if (scrolled_left || scrolled_right) {
				int stripx = scrolled_left ? TacticalRect.X + panwidth : TacticalRect.X;
				topstrip = Rect(stripx, TacticalRect.Y, TacticalRect.Width - panwidth, panheight);
				bottomstrip = Rect(stripx, TacticalRect.Y + TacticalRect.Height - panheight, TacticalRect.Width - panwidth, panheight);
			} else {
				topstrip = Rect(TacticalRect.X, TacticalRect.Y, TacticalRect.Width, panheight);
				bottomstrip = Rect(TacticalRect.X, TacticalRect.Y + TacticalRect.Height - panheight, TacticalRect.Width, panheight);
			}
			Rect topclip = Intersect(topstrip, TacticalRect);
			Rect bottomclip = Intersect(bottomstrip, TacticalRect);

			Rect bounds(TacticalRect.X + (scrolled_left ? panwidth : 0),
					TacticalRect.Y + (scrolled_up ? panheight : 0),
					TacticalRect.Width - panwidth, TacticalRect.Height - panheight);

			Rect xpanrect(0, 0, 0, 0);
			Rect ypanrect(0, 0, 0, 0);
			if (scrolled_left) {
				xpanrect = leftclip;
			} else if (scrolled_right) {
				xpanrect = rightclip;
			}
			if (scrolled_up) {
				ypanrect = topclip;
			} else if (scrolled_down) {
				ypanrect = bottomclip;
			}

			/*
			 * Cells are isometric diamonds. Pixels the map does not own â€” the margins around a
			 * small map, and the corners of edge tiles â€” keep whatever the cache last held,
			 * which reads as a still copy of the terrain. Paint those pixels black before the
			 * cells are drawn so the leftover space matches the shroud.
			 */
			if (fullredraw) {
				Tactical_Perf_FullRedraws++;
			} else {
				Tactical_Perf_DirtyRebuilds++;
			}

			if (fullredraw) {
				// GPU world view, slice 2: the tile layer is not shown while the GPU draws the world.
				if (!GpuSprite_Skip_Cpu) {
					LogicalSurface->Fill_Rect(TacticalRect, TBLACK);
				}
				/*
				 * The colour cache is linear on a full rebuild. If the depth/alpha pan origin
				 * still sits mid-ring from an earlier scroll, shroud and z-tests land on the
				 * wrong pixels and out-of-view draws stamp the opposite rim.
				 * GPU world view: from one skip frame to the next only the pixels written since
				 * are reset (Skip_Depth_Reset, Skip_Alpha_Reset); same content as the full fill.
				 */
				FrameProf::Scope prof_fill(FrameProf::S_Buf_Fill);
				bool const depth_reset = GpuSprite_Skip_Cpu && Skip_Depth_Reset();
				bool const alpha_reset = GpuSprite_Skip_Cpu && Skip_Alpha_Reset();
				if (DepthBuffer != NULL && !depth_reset) {
					DepthBuffer->Fill(0xFFFFu);
				}
				if (AlphaBuffer != NULL && !alpha_reset) {
					AlphaBuffer->Fill(127u);
				}
				if (!GpuSprite_Skip_Cpu) {
					_CpuBuffersSkipped = false;
				}
			} else if (GpuSprite_Skip_Cpu) {
				Skip_Buffers_Forget();
			}

			{
				FrameProf::Scope prof_wipe(FrameProf::S_Buf_Fill);
				Wipe_Depth(fullredraw, xoffset, yoffset, bounds);
			}
			Render_Shroud(xpanrect, ypanrect, bounds, fullredraw);
			if (GpuSprite_Skip_Cpu) {
				if (fullredraw && ShroudFX_Replaces_Edges()) {
					// The buffers now hold what Skip_Depth_Reset and Skip_Alpha_Reset undo next frame.
					Skip_Alpha_Note(TacPixelX, TacPixelY);
					_SkipDepthClean = DepthBuffer;
					_SkipAlphaClean = AlphaBuffer;
				} else {
					Skip_Buffers_Forget();
				}
			}
			FrameProf::Mark prof_scans;
			{
				FrameProf::Scope prof_part(FrameProf::S_Bg_Tiles);
				Render_Tiles(xpanrect, ypanrect, fullredraw);
			}
#if OPENTS_GPU_TERRAIN
			if (fullredraw && GpuTerrain_Want_Compare(Frame) && LogicalSurface != NULL) {
				GpuTerrain_Capture_Cpu_Compare(Frame, *LogicalSurface);
				_LastTerrainCompareFrame = Frame;
			}
#endif
			// Models or pictures: decided once for the whole picture, before anything of a bridge or a tunnel is drawn.
			Bridge3D::Update();
			LowBridge3D::Update();
			NarrowBridge3D::Update();
			Suspension3D::Update();
			Tunnel3D::Update();
			Cliff3D::Update();
			{
				FrameProf::Scope prof_part(FrameProf::S_Bg_Fogged);
				Render_Fogged_Objects(xpanrect, ypanrect, fullredraw);
			}
			{
				FrameProf::Scope prof_part(FrameProf::S_Bg_Overlays);
				Render_Overlays(xpanrect, ypanrect, fullredraw);
			}
			{
				FrameProf::Scope prof_part(FrameProf::S_Bg_Terrain);
				Render_Terrain(xpanrect, ypanrect, fullredraw);
			}
			{
				FrameProf::Scope prof_part(FrameProf::S_Bg_TShadows);
				Render_Tile_Shadows(xpanrect, ypanrect, fullredraw);
			}
			{
				FrameProf::Scope prof_part(FrameProf::S_Bg_Buildings);
				Render_Buildings(xpanrect, ypanrect, fullredraw);
			}
			prof_scans.Stop(FrameProf::S_Bg_Scans);

			for (int index = DirtyAreas.Count() - 1; index >= 0; index--) {
				Rect redraw = DirtyAreas[index].Area;
				redraw.Y += TacticalRect.Y;
				CompositeDirty_Notify_Tile_Updated(Intersect(TacticalRect, redraw));
				DirtyAreas.Delete_Index(index);
			}

			LogicalSurface->Unlock();
			LogicalSurface = prevlogical;
			CellRedraw.clear();
		}
	}

	/*
	 * Remember this frame's position for the next pan calculation.
	 */
	LastTacticalCoord.X = TacticalCoord.X;
	LastTacticalCoord.Y = TacticalCoord.Y;
	LastTacPixelX = TacPixelX;
	LastTacPixelY = TacPixelY;

	if (drawpass == DRAW_PASS_FOREGROUND || drawpass == DRAW_PASS_FULL) {
		int i;
		FrameProf::Mark prof_fg_pre;

		if (!copied_tiles || drawpass == DRAW_PASS_FULL) {
			CompositeDirty_Begin_Foreground_Restore(*composite, *TileSurface, TacticalRect, Frame);
			copied_tiles = true;
		}

		Add_Buildings_To_Selectable(TacticalRect);
		{
			CompositeDirtyKnownLockScope known_lock;
			composite->Lock();
		}
		Surface * savedlogical = LogicalSurface;
		LogicalSurface = composite;

		/*
		 * Interface scopes (video.h; weather_audit.md section 9): everything drawn inside one is
		 * kept out of the weather grade, clouds, dust veil and lightning flash. Draw order is
		 * unchanged; the objects drawn after these first markers still cover them.
		 */
		Video_Ui_Begin_Frame(composite);
		GameModes::Draw_Hill(*composite);	// King of the Hill zone (gamemode.h): under the build grid, the objects and the cursor.
		BuildGrid_Draw_Deploy_Preview(*composite);	// Faint build zone of a selected MCV (buildgrid.h).
		BuildGrid_Draw(*composite);	// Build-range grid while placing (buildgrid.h): under the objects and the cursor.
		BuildPlan::Draw_Ground(*composite);	// Wall plans and waiting placements (buildplan.h).
		PavePlan::Draw_Ground(*composite);	// The carried pavement's levelling and paint plan (paveplan.h).
		BuildLevelPlan::Draw_Ground(*composite);	// The carried building's terrain levelling plan (buildlevelplan.h).
		RangeRing_Draw();	// Minimum / maximum range rings of selected artillery (rangering.h): GPU overlay lists only.
		ZoneDraw_World(composite);	// Sole Survivor's shrinking zone (zonedraw.h): GPU overlay lists + Classic CPU fallback.
		Video_Ui_Scope_Open();
		Draw_Waypoints(false);
		Draw_Rally_Points(false);
		Draw_Placement(false);
		Video_Ui_Scope_Close();
		prof_fg_pre.Stop(FrameProf::S_Fg_Prelude);

#ifdef _DEBUG
		if (DrawOccupierLinks) Debug_Draw_Occupier_Links();
		if (OccupationBitPrint) Debug_Draw_Occupation_Flags();
#endif

		/*
		 * Ground lighting, render-only: soft glows from powered structures and from vehicle head and
		 * taillights. They are blended into the composite here, after the terrain and before any object
		 * is drawn, so structures and vehicles (voxels included) always stand above the light. Strongest
		 * at night. Vehicle lights follow each model's own size (vehiclelights_data.h, generated from the
		 * body voxel bounds). Lights in shroud or fog and cloaked vehicles are never shown.
		 */
		{
			FrameProf::Scope prof_ground_light(FrameProf::S_Ground_Light);
			static const int MAX_GROUND_GLOWS = 1024;
			static TacticalGlow _GroundGlows[MAX_GROUND_GLOWS];
			static int _GroundAtX[MAX_GROUND_GLOWS];	// World point each glow stands for (occlusion).
			static int _GroundAtY[MAX_GROUND_GLOWS];

			int ground_count = 0;
			Rect const ground_clip = Intersect(TacticalRect, composite->Get_Rect());
			GpuGroundLightCtx gl_ctx;

			if (ground_clip.Is_Valid() && (GpuSprite_Skip_Cpu || composite->Bytes_Per_Pixel() == 2)) {
				float const night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
				if (!_GlowFalloffReady) {
					Glow_Build_Falloff();
				}

				auto add_glow = [&](Coord const & at, float reach, float red, float green, float blue, float strength) {
					if (ground_count >= MAX_GROUND_GLOWS || strength < 0.02f) {
						return;
					}
					if (_GpuLights) {
						Gpu_Light_Ground(at, reach, red, green, blue, strength, gl_ctx);
						return;
					}
					Point2D lpt;
					if (!Coord_To_Pixel(at, lpt)) {
						return;
					}
					lpt += Point2D(TacticalRect.X, TacticalRect.Y);
					int const radius = static_cast<int>(reach * (33.94f / static_cast<float>(CELL_LEPTON)) + 0.5f);
					if (Glow_Make(_GroundGlows[ground_count], lpt, radius, red, green, blue, strength, ground_clip)) {
						_GroundAtX[ground_count] = at.X;
						_GroundAtY[ground_count] = at.Y;
						ground_count++;
					}
				};

				/*
				 * The structure mask for occluding these lights (see Glow_Draw_Occluded). Not needed while
				 * the GPU draws the world: its lights go down before the sprites, so they are covered there.
				 */
				_GroundOcc.clear();
				_GroundOccluders.clear();
				_ShapedLights.clear();
				if (!GpuSprite_Skip_Cpu) {
					_GroundOccRect = ground_clip;
					_GroundOccW = (ground_clip.Width + 3) / 4;
					_GroundOccH = (ground_clip.Height + 3) / 4;
					_GroundOcc.assign(size_t(_GroundOccW) * size_t(_GroundOccH), 0);
					for (int bi = 0; bi < Buildings.Count() && _GroundOccluders.size() < 65000; bi++) {
						BuildingClass * b = Buildings[bi];
						if (b == NULL || b->IsInLimbo || !b->IsActive || b->Class == NULL || b->Class->IsInvisibleInGame) continue;
						// A structure the player is not shown blocks no light (it would outline itself).
						if (!b->IsDown || (MainWindow && !Debug_Map && b->Visual_Character() == VISUAL_HIDDEN)) continue;
						ShapeSet const * mask_shape = static_cast<ShapeSet const *>(b->Get_Image_Data());
						int mask_frame = b->Shape_Number();
						TurretSink::Body(b, mask_shape, mask_frame);
						StructureMask const * mask = Structure_Frame_Mask(mask_shape, mask_frame);
						if (mask == NULL) continue;
						Point2D bp;
						Coord_To_Pixel(b->Render_Coord(), bp);
						bp += Point2D(TacticalRect.X, TacticalRect.Y);
						int const left = bp.X + mask->X;
						int const top = bp.Y + mask->Y;
						if (left >= ground_clip.X + ground_clip.Width || left + mask->Width <= ground_clip.X ||
							top >= ground_clip.Y + ground_clip.Height || top + mask->Height <= ground_clip.Y) {
							continue;
						}
						Coord const corner = b->Render_Coord();
						GroundOccluder occluder = { corner.X + b->Class->Width() * CELL_LEPTON, corner.Y + b->Class->Height() * CELL_LEPTON, corner.X, corner.Y };
						_GroundOccluders.push_back(occluder);
						unsigned short const id = static_cast<unsigned short>(_GroundOccluders.size());
						int const depth = occluder.X1 + occluder.Y1;

						int const qx0 = std::max(0, (left - ground_clip.X) / 4);
						int const qx1 = std::min(_GroundOccW - 1, (left + mask->Width - ground_clip.X) / 4);
						int const qy0 = std::max(0, (top - ground_clip.Y) / 4);
						int const qy1 = std::min(_GroundOccH - 1, (top + mask->Height - ground_clip.Y) / 4);
						for (int qy = qy0; qy <= qy1; qy++) {
							int const my = ground_clip.Y + qy * 4 + 2 - top;
							if (my < 0 || my >= mask->Height) continue;
							unsigned char const * mrow = &mask->Opaque[size_t(my) * size_t(mask->Width)];
							unsigned short * orow = &_GroundOcc[size_t(qy) * size_t(_GroundOccW)];
							for (int qx = qx0; qx <= qx1; qx++) {
								int const mx = ground_clip.X + qx * 4 + 2 - left;
								if (mx < 0 || mx >= mask->Width || !mrow[mx]) continue;
								unsigned short const cur = orow[qx];
								if (cur == 0 || _GroundOccluders[cur - 1].X1 + _GroundOccluders[cur - 1].Y1 < depth) {
									orow[qx] = id;
								}
							}
						}
					}
				}

				/*
				 * Structures. Two layers, both on the ground around the building and under its art:
				 *  - the rules light source (LightIntensity etc.) as one broad glow, as before;
				 *  - lamps found in the building's own art (windows, lamps, beacons; structlights.cpp), each
				 *    thrown onto the ground at the foundation's front edge below it, wider and softer the
				 *    higher it sits on the building. Lamps are a night feature.
				 * Unbuilt structures are dark; switched off, stunned or power-short ones fade out
				 * (Lights_Dark). A damaged structure's lamps waver slowly and the worst hit go out.
				 */
				float const day_factor = 0.35f + 0.65f * night;
				float const lamp_night = std::clamp((night - 0.05f) / 0.40f, 0.0f, 1.0f);

				/*
				 * Screen pixels per cell along the world X and Y axes (iso projection), for placing lamps.
				 */
				float ax = 0.0f, ay = 0.0f, bx = 0.0f, by = 0.0f;
				{
					Point2D p0, px, py;
					Coord_To_Pixel(Coord(0, 0, 0), p0);
					Coord_To_Pixel(Coord(CELL_LEPTON * 8, 0, 0), px);
					Coord_To_Pixel(Coord(0, CELL_LEPTON * 8, 0), py);
					ax = static_cast<float>(px.X - p0.X) / 8.0f;
					ay = static_cast<float>(px.Y - p0.Y) / 8.0f;
					bx = static_cast<float>(py.X - p0.X) / 8.0f;
					by = static_cast<float>(py.Y - p0.Y) / 8.0f;
				}

				/*
				 * GPU view lamp log (2026-11-15, "[GPULIGHT_LAMPS]"): every 256th light frame, a few of
				 * the lamps sent as flares (building type, cell, sprite-space offset from the building's
				 * Render_Coord pixel, final view pixel) and how many structures gave no light because
				 * the player is not shown them. Logging only.
				 */
				struct LampLogEntry { char const * Type; int CellX, CellY, DX, DY, SX, SY, PX, PY; bool Overlay; };
				static unsigned int _LampLogFrames = 0;
				LampLogEntry lamp_log[6];
				int lamp_log_count = 0;
				int lamp_log_total = 0;
				int lamp_log_hidden = 0;
				// A bench run with shots logs every 32nd light frame: it is over before the 256th.
				bool const lamp_log_on = _GpuLights && ((_LampLogFrames++ & (Viewdiag_Active() ? 31u : 255u)) == 0u);

				struct LightFadeState { float Level; unsigned int Gen; float LampSum; bool Offscreen; };
				static std::unordered_map<BuildingClass const *, LightFadeState> _LightFade;
				static unsigned int _LightFadeGen = 0;
				static double _LightFadeLastSec = 0.0;
				static bool _LightFadeInit = false;
				unsigned int const light_fade_gen = ++_LightFadeGen;
				double const lamp_clock_s = RenderInterp::Game_Seconds();
				float const light_fade_dt = GameClock::Step_Dt(lamp_clock_s, _LightFadeLastSec, _LightFadeInit, 0.1f);

				// A blinking animation lamp's light eases toward its frame on the game clock, a panel's toward the colour of its picture.
				struct BlinkState { float Env; unsigned int Gen; BuildingClass const * Owner; int Slot; float Colour[3]; };
				static std::unordered_map<AnimClass const *, BlinkState> _LampBlink;

				// Damage waver: smooth value noise, 0..1, at LAMP_DAMAGE_HZ.
				auto lamp_waver = [&](int seed) {
					return Gpu_Smooth_Flicker(seed, lamp_clock_s, GpuLightLook::LAMP_DAMAGE_HZ);
				};

				/*
				 * Lamp lights (GPU_LIGHT_LAMP) light the ground, units and trees; each building's body takes one key light
				 * from the lamps near it, made after the loop. The list share is fixed here, before the first building, so
				 * which lamps get a light does not change with what was added before them.
				 */
				struct LampKeyBuilding { BuildingClass const * B; float X0, Y0, X1, Y1, BaseZ, ArtH, ScreenX, ScreenY, Diag; };
				static std::vector<LampKeyBuilding> lamp_key_buildings;
				static std::vector<GpuWorldLight> lamp_lights_frame;
				struct LampCand { GpuWorldLight L; float Rank; bool Blink; float Key; };
				static std::vector<LampCand> lamp_lights_bld;
				static std::vector<GpuWorldLight> own_lights_bld;		// The building's lamps on its own body (ownbodylight.h).
				static std::vector<OwnBodyLight::Candidate> own_rank;
				lamp_key_buildings.clear();
				lamp_lights_frame.clear();
				lamp_lights_bld.clear();
				own_lights_bld.clear();
				own_rank.clear();
				int lamp_budget = GPU_LIGHT_MAX * 3 / 4 - GpuLight_Count(GPU_LIGHT_WORLD);
				// Bench aid ([Benchmark] LampDebug / LampMarks, viewdiag.h): every lamp site and what became of it is logged for the shot frames.
				bool const lamp_dbg = Viewdiag_Lamp_Debug();
				bool const lamp_marks = Viewdiag_Lamp_Marks();
				float dbg_shown[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
				if (lamp_dbg) Camera_Zoom_Shown(dbg_shown[0], dbg_shown[1], dbg_shown[2], dbg_shown[3]);
				if (lamp_dbg) DebugString("[LAMPDBG_FRAME] frame=%d night=%.2f lamp_night=%.2f gpu_lights=%d BuildingNightLights=%d lamp_budget=%d world_lights_so_far=%d dev_lights=%.2f dev_building_lamps=%.2f ground_count=%d tactical_rect=%d,%d,%d,%d tac_pixel=%d,%d zoom=%.2f shown=%.1f,%.1f,%.1f,%.1f\n", (int)Frame, night, lamp_night, _GpuLights ? 1 : 0, Options.BuildingNightLights ? 1 : 0, lamp_budget, GpuLight_Count(GPU_LIGHT_WORLD), Dev_Look(DEVLOOK_LIGHTS), Dev_Look(DEVLOOK_BUILDING_LAMPS), ground_count, TacticalRect.X, TacticalRect.Y, TacticalRect.Width, TacticalRect.Height, (int)TacPixelX, (int)TacPixelY, Camera_Zoom(), dbg_shown[0], dbg_shown[1], dbg_shown[2], dbg_shown[3]);

				/*
				 * Alpha images drawn as light (alphalight.h; gputerrain.cpp leaves them out of the alpha buffer under the same
				 * test, Gpu_Alpha_Image_Is_Light): one GPU_LIGHT_DIFFUSE point light per image, at its owner's centre, with the
				 * image's own lift at the centre, its cone and its rim, faded out over AlphaLight::EDGE_SHARE of the rim radius
				 * centred on the old rim. Neutral, at every hour as the image was; by day it gives what the image gave through
				 * the terrain's remap (AlphaLight::Day_Share here, the shoulder in fs_worldlight.sc).
				 */
				if (_GpuLights) {
					float const zpx = Gpu_Light_ZPix();
					auto const hidden = [](ObjectClass const & obj) {
						if (!obj.IsActive || obj.IsInLimbo || !obj.IsDown) return true;
						if (MainWindow && !Debug_Map && obj.Visual_Character() == VISUAL_HIDDEN) return true;
						if (obj.RTTI != RTTI_BUILDING) return false;
						auto const * type = static_cast<BuildingClass const &>(obj).Class;
						return type == nullptr || type->IsInvisibleInGame;
					};
					for (int ai = 0; ai < AlphaShapes.Count(); ai++) {
						AlphaShapeClass const * ashp = AlphaShapes[ai];
						if (ashp == NULL || ashp->IsToDelete || ashp->Owner == NULL || hidden(*ashp->Owner) || !Gpu_Alpha_Image_Is_Light(ashp)) continue;
						if (ashp->Owner->RTTI == RTTI_BUILDING && Building3D::Has_Custom_Lights(*static_cast<BuildingClass const *>(ashp->Owner))) continue;
						if (ashp->Owner->RTTI == RTTI_ANIM) {
							AnimClass const & anim = *static_cast<AnimClass const *>(ashp->Owner);
							BuildingClass const * owner = anim.IsBuildingAnim ? anim.Building_Owner() : nullptr;
							if (owner && hidden(*owner)) continue;
							if (owner && ((Building3D::Hides_Building_Anim(anim, *owner) && !Building3D::Shows_Sign(anim, *owner)) || Vehicle3D::Hides_Building_Anim(anim, *owner))) continue;
						}
						AlphaLight::Profile const & ap = Alpha_Light_Profile(Alpha_Image_Of(ashp));
						Coord c = ashp->Owner->Center_Coord();
						RenderInterp::Lerp(ashp->Owner, c);
						if (Map.Is_Shrouded_Apparent(c) || Map.Is_Fogged_Apparent(c)) continue;
						float const edge = ap.RimLeptons * AlphaLight::EDGE_SHARE;
						float const reach = AlphaLight::Reach(ap);
						int const shade = Map.In_Radar(c.As_Cell()) ? GpuTerrain_Cell_Shade(Map[c.As_Cell()]) : 127;
						float const day = AlphaLight::Day_Share(shade, ap.Lift);
						GpuWorldLight dl;
						dl.Kind = GPU_LIGHT_POINT;
						dl.Flags = GPU_LIGHT_DIFFUSE;
						dl.X = static_cast<float>(c.X);
						dl.Y = static_cast<float>(c.Y);
						dl.Z = static_cast<float>(c.Z);
						dl.Reach = reach;
						dl.KZ = 1.0f;
						dl.R = dl.G = dl.B = std::min(1.0f, 0.5f * ap.Lift * day);
						dl.ShadowZ = dl.Z + ((zpx > 0.0f) ? GpuLightLook::PANEL_ROWS / zpx : 140.0f);	// The head: the direction surfaces are lit from.
						dl.DiffuseRim = ap.RimLeptons / reach;
						dl.DiffuseEdge = 0.5f * edge / reach;
						dl.DiffuseCone = ap.Cone;
						dl.DiffuseShade = static_cast<float>(shade) / 127.0f;
						float const dsx = (dl.X - dl.Y) * (24.0f / 256.0f) - static_cast<float>(TacPixelX);
						float const dsy = (dl.X + dl.Y) * (12.0f / 256.0f) - static_cast<float>(TacPixelY) - dl.Z * zpx;
						float const margin = reach * (33.94f / static_cast<float>(CELL_LEPTON)) + 256.0f;
						if (dsx >= -margin && dsy >= -margin && dsx <= static_cast<float>(TacticalRect.Width) + margin && dsy <= static_cast<float>(TacticalRect.Height) + margin) {
							Gpu_Light_Add_World(dl, ashp->Owner);
							if (lamp_dbg) DebugString("[LAMPDBG] frame=%d alpha-light owner=%s at=%d,%d,%d lift=%.3f day=%.3f shade=%d rim=%.0f reach=%.0f cone=%.3f edge=%.0f\n", (int)Frame,
								ashp->Owner->Class_Of() != NULL ? ashp->Owner->Class_Of()->Name() : "?", c.X, c.Y, c.Z, ap.Lift, day, shade, ap.RimLeptons, reach, ap.Cone, edge);
						}
					}
				}

				Gpu_Light_Terrain_Lamps();
				if (Gpu_Night_Lamps() && Suspension::Has_Any()) {
					float const susp_night = static_cast<float>(IonStormClass::Night_Lamp_Level()) / static_cast<float>(TerrainLight::FULL_NIGHT) * Dev_Look(DEVLOOK_LIGHTS);
					Suspension::Collect_Night_Lights(susp_night, Gpu_Light_ZPix(), Gpu_Light_Add_World);
				}
				if (Gpu_Night_Lamps()) {
					float const tun_night = Building3D::Bridge_Lamps() * Dev_Look(DEVLOOK_LIGHTS);
					Tunnel3D::Collect_Night_Lights(tun_night, Gpu_Light_ZPix(), Gpu_Light_Add_World);
				}

				auto update_light_fade = [&](BuildingClass const * b, bool offscreen) -> LightFadeState & {
					float const target = (b->Lights_Dark() || Gpu_Building_Is_Quarantined(b)) ? 0.0f : 1.0f;
					auto fade = _LightFade.find(b);
					if (fade == _LightFade.end()) fade = _LightFade.emplace(b, LightFadeState{ target, light_fade_gen, -1.0f, offscreen }).first;
					LightFadeState & st = fade->second;
					st.Gen = light_fade_gen;
					st.Offscreen = offscreen;
					if (st.Level < target) st.Level = std::min(target, st.Level + light_fade_dt * 2.0f);
					else if (st.Level > target) st.Level = std::max(target, st.Level - light_fade_dt * 2.0f);
					if (offscreen && st.Level <= 0.0f) st.LampSum = -1.0f;
					return st;
				};

				int const bld_margin_x = std::max(512, static_cast<int>(GpuLightLook::LAMP_KEY_CELLS * ISO_TILE_PIXEL_W) + 384);
				int const bld_margin_y_top = 512;
				int const bld_margin_y_bot = 640;
				/*
				 * Finding a structure's lamps in its pictures takes milliseconds the first time. So the structures
				 * that a zoom from here would show go through once before: with the first picture of a match all of
				 * them, later one each time.
				 */
				static std::unordered_set<uint64_t> lamps_found;
				int lamps_ahead = 1;
				if (_GpuLights && _LampsNew) {
					_LampsNew = false;
					lamps_found.clear();
					lamps_ahead = INT_MAX;
				}
				Rect far_view = Camera_Zoom_Part(CAMERA_ZOOM_MIN);
				far_view = Rect(far_view.X - bld_margin_x, far_view.Y - bld_margin_y_top, far_view.Width + 2 * bld_margin_x, far_view.Height + bld_margin_y_top + bld_margin_y_bot);
				auto const lamps_unknown = [&](BuildingClass const & b) {
					return lamps_found.insert(uint64_t(uint32_t(b.Class->HeapID)) << 32 | uint32_t(b.Shape_Number())).second;
				};
				for (int bi = 0; bi < Buildings.Count(); bi++) {
					BuildingClass * b = Buildings[bi];
					if (ground_count >= 512) {
						if (lamp_dbg && b != NULL && b->Class != NULL) DebugString("[LAMPDBG] frame=%d bld=%s id=%d SKIPPED whole structure: ground glow count %d reached 512\n", (int)Frame, b->Class->IniName, (int)b->Fetch_ID(), ground_count);
						continue;
					}
					if (b == NULL || b->IsInLimbo || !b->IsActive || b->Class == NULL) continue;
					if (b->Class->IsWall || b->BState == BSTATE_CONSTRUCTION || b->Class->IsInvisibleInGame) continue;
					Coord const center = b->Center_Coord();
					if (!lamp_dbg) {
						Point2D const cpx = Coord_To_Pixel_Absolute(center) - Point2D(TacPixelX, TacPixelY);
						if (cpx.X < -bld_margin_x || cpx.X > TacticalRect.Width + bld_margin_x
							|| cpx.Y < -bld_margin_y_top || cpx.Y > TacticalRect.Height + bld_margin_y_bot) {
							bool const is_shown = b->IsDown && !Map.Is_Shrouded_Apparent(center) && !Map.Is_Fogged_Apparent(center)
								&& !(MainWindow && !Debug_Map && b->Visual_Character() == VISUAL_HIDDEN);
							if (!is_shown || lamps_ahead <= 0 || !far_view.Is_Point_Within(cpx) || !lamps_unknown(*b)) {
								// Preserve and advance lightweight power-fade state off-screen so panning away and back does not snap transitions.
								if (is_shown) {
									update_light_fade(b, true);
								}
								continue;
							}
							--lamps_ahead;
						} else {
							lamps_unknown(*b);
						}
					}
					if (Building3D::Has_Custom_Lights(*b)) continue;
					if (Vehicle3D::Stands_In(*b)) {
						if (_GpuLights) Vehicle3D::Add_Deployed_Light(*b);
						continue;		// Its lamps are found in pictures that a deployed machine's 3D model replaces.
					}

					/*
					 * GPU view (2026-11-15): a structure the draw leaves out gives no light and no lamps,
					 * by the same test BuildingClass::Render and Draw_Objects use (not down, or
					 * VISUAL_HIDDEN: an enemy structure cloaked by a stealth generator, an invisible
					 * type of another house). Before, its lamps were thrown as flares onto the empty
					 * ground where it stands unseen ("blinking lights off the structure"), and its
					 * light pool showed it. 2026-11-15 (later, user approved): the view-off path
					 * takes the same test, so its lamps and glow pool are gone too; a frame with no
					 * such structure in view is unchanged (compare/parity frames differ only then).
					 */
					if (!b->IsDown || (MainWindow && !Debug_Map && b->Visual_Character() == VISUAL_HIDDEN)) {
						lamp_log_hidden++;
						if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d SKIPPED structure: not drawn (down=%d visual_hidden=%d)\n", (int)Frame, b->Class->IniName, (int)b->Fetch_ID(), b->IsDown ? 1 : 0, b->Visual_Character() == VISUAL_HIDDEN ? 1 : 0);
						continue;
					}

					if (Map.Is_Shrouded_Apparent(center) || Map.Is_Fogged_Apparent(center)) {
						if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d SKIPPED structure: shrouded or fogged\n", (int)Frame, b->Class->IniName, (int)b->Fetch_ID());
						continue;
					}

					if (_GpuLights && !b->Class->IsInvisibleInGame) {
						Coord const kc = b->Render_Coord();
						float const kx0 = static_cast<float>(kc.X);
						float const ky0 = static_cast<float>(kc.Y);
						float const kw = static_cast<float>(b->Class->Width());
						float const kh = static_cast<float>(b->Class->Height());
						lamp_key_buildings.push_back({ b, kx0, ky0, kx0 + kw * CELL_LEPTON, ky0 + kh * CELL_LEPTON, static_cast<float>(kc.Z),
							200.0f * static_cast<float>(std::clamp(b->Class->ZHeight, 1, 8)),
							(kx0 - ky0 + 128.0f * (kw - kh)) * 0.70710678f, (kx0 + ky0 + 128.0f * (kw + kh)) * 0.70710678f,
							std::sqrt(kw * kw + kh * kh) * static_cast<float>(CELL_LEPTON) });
					}

					/*
					 * Lights go out, with a half second ease, when the structure is switched off, stunned
					 * (EMP) or a consumer short of power. A building first seen dark starts dark.
					 */
					float level = 1.0f;
					LightFadeState * lamp_state = NULL;
					{
						LightFadeState & st = update_light_fade(b, false);
						lamp_state = &st;
						if (st.Level <= 0.0f) {
							if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d SKIPPED structure: lights dark (switched off, stunned or power short) level=%.2f\n", (int)Frame, b->Class->IniName, (int)b->Fetch_ID(), st.Level);
							continue;
						}
						if (st.Level < 1.0f) {
							float const flicker = lamp_waver(static_cast<int>(b->Fetch_ID()));
							level = st.Level * (0.65f + 0.35f * flicker);
						}
					}
					/*
					 * GPU world view, stealth on buildings (docs/gpu_water_stealth.md section 2.1): a
					 * structure the player is still shown while it cloaks (his own, an ally's, or an
					 * enemy's in the first part of its fade) gives less light as it fades, and none at a
					 * full cloak, so a stealthed base does not glow. Render-only; view off unchanged.
					 */
					if (GpuSprite_Skip_Cpu && b->TranslucencyLevel > 0) {
						level *= 1.0f - std::clamp(static_cast<float>(b->TranslucencyLevel) / 15.0f, 0.0f, 1.0f);
						if (level <= 0.0f) {
							if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d SKIPPED structure: cloaked (translucency %d)\n", (int)Frame, b->Class->IniName, (int)b->Fetch_ID(), (int)b->TranslucencyLevel);
							continue;
						}
					}
					// A lowered laser turret's lamps dim with it (turretsink.h, render only).
					level *= TurretSink::Pose(b).LightScale;

					bool const dome_lit = _GpuLights && stricmp(b->Class->IniName, "GATECH") == 0;
					// Visible GALITE street posts throw offset downlight pools from the two lamp heads.
					bool const post_panels = _GpuLights && stricmp(b->Class->IniName, "GALITE") == 0;
					if (!dome_lit && (post_panels || !_GpuLights) && b->Class->LightIntensity > 0 && b->LightSource != NULL && b->LightSource->Is_Enabled()) {
						int const rr = post_panels ? std::max(0, b->Class->LightIntensity + b->Class->LightRedTint) : std::max(0, b->Class->LightRedTint);
						int const rg = post_panels ? std::max(0, b->Class->LightIntensity + b->Class->LightGreenTint) : std::max(0, b->Class->LightGreenTint);
						int const rb = post_panels ? std::max(0, b->Class->LightIntensity + b->Class->LightBlueTint) : std::max(0, b->Class->LightBlueTint);
						int const tint_max = std::max({rr, rg, rb});
						if (tint_max > 0) {
							float const reach = std::clamp(static_cast<float>(b->Class->LightVisibility) * 0.4f, 384.0f, 1400.0f);
							float const bright = std::clamp(static_cast<float>(b->Class->LightIntensity) / 200.0f, 0.0f, 1.0f);
							float const inv = 1.0f / static_cast<float>(tint_max);
							gl_ctx.Owner = b;			// Light pass: on the ground at the structure, its own light.
							gl_ctx.OnGround = true;
							// Shadows: cast from high on the structure (art Height=, 200 leptons a unit),
							// its own foundation never in the way.
							gl_ctx.ShadowLift = GpuLightLook::SHADOW_STRUCTURE_LIFT * static_cast<float>(200 * std::clamp(b->Class->ZHeight, 1, 8));
							gl_ctx.Clear = 0.5f * std::sqrt(static_cast<float>(b->Class->Width() * b->Class->Width() + b->Class->Height() * b->Class->Height()))
								* static_cast<float>(CELL_LEPTON) + 64.0f;
							// Its own body is lit only modestly (fs_worldlight.sc), as the CPU leaves it to the cell tint.
							gl_ctx.OwnRadius = gl_ctx.Clear;
							float const tr = rr * inv;
							float const tg = rg * inv;
							float const tb = rb * inv;
							float const rules_strength = (0.32f + 0.18f * bright) * day_factor * level * Dev_Look(DEVLOOK_LIGHTS);
							if (post_panels) {
								/*
								 * GPU light pass, GALITE posts: hooded downlight pools from head height (fs_worldlight.sc GPU_LIGHT_PANEL)
								 * instead of a radial bullseye.
								 */
								float pr = tr, pg = tg, pb = tb;
								if (LampPost::Is_Colorable_Post(b->Class->IniName, b->Class->LightIntensity, b->Class->IsInvisibleInGame)) {
									LampPost::Resolve_Tint(b->LampColor, tr, tg, tb, pr, pg, pb);
								}
								float const zpx = Gpu_Light_ZPix();
								float const ps = std::clamp(rules_strength * GpuLightLook::PANEL_SHARE, 0.0f, 1.0f);
								float const panel_reach = GpuLightLook::PANEL_REACH;
								float const foot = static_cast<float>(Map.Get_Height_GL(center));
								float const lift = (zpx > 0.0f) ? GpuLightLook::PANEL_ROWS / zpx : 140.0f;
								static float const visible_faces[2][2] = { { 0.0f, 1.0f }, { 1.0f, 0.0f } };	// The two panels drawn: toward +Y and +X.
								float const out_dist = GpuLightLook::PANEL_OUT;
								for (int fi = 0; fi < 2; fi++) {
									float const fx = visible_faces[fi][0];
									float const fy = visible_faces[fi][1];
									GpuWorldLight pl;
									pl.Kind = GPU_LIGHT_POINT;
									pl.Flags = GPU_LIGHT_SHADOW | GPU_LIGHT_PANEL;
									pl.X = static_cast<float>(center.X) + fx * out_dist;
									pl.Y = static_cast<float>(center.Y) + fy * out_dist;
									pl.Z = foot + lift;
									pl.Reach = panel_reach;
									pl.KZ = 0.30f;
									pl.R = std::min(1.0f, pr * ps);
									pl.G = std::min(1.0f, pg * ps);
									pl.B = std::min(1.0f, pb * ps);
									pl.ShadowZ = pl.Z;
									pl.Clear = LampPost::Panel_Clear_Radius(gl_ctx.Clear, out_dist);
									pl.OwnRadius = LampPost::PANEL_OWN_RADIUS;
									pl.DirX = fx;
									pl.DirY = fy;
									float const psx = (pl.X - pl.Y) * (24.0f / 256.0f) - static_cast<float>(TacPixelX);
									float const psy = (pl.X + pl.Y) * (12.0f / 256.0f) - static_cast<float>(TacPixelY) - pl.Z * zpx;
									float const margin = panel_reach * (33.94f / static_cast<float>(CELL_LEPTON)) + 256.0f;
									if (std::max({ pl.R, pl.G, pl.B }) * 255.0f < 4.0f || psx < -margin || psy < -margin
										|| psx > static_cast<float>(TacticalRect.Width) + margin || psy > static_cast<float>(TacticalRect.Height) + margin) continue;
									Gpu_Light_Add_World(pl, b);
								}
							} else {
								add_glow(center, reach, tr, tg, tb, rules_strength);
							}
							gl_ctx = GpuGroundLightCtx();
						}
					}

					// The GDI Tech Center's glass dome is the light: a point light at the dome's height, so its roof, the pylons and the ground are lit in 3D.
					if (_GpuLights && lamp_night > 0.0f && b->BState != BSTATE_CONSTRUCTION && stricmp(b->Class->IniName, "GATECH") == 0) {
						gl_ctx.Owner = b;
						gl_ctx.OnGround = true;
						gl_ctx.Lift = 110.0f * static_cast<float>(std::clamp(b->Class->ZHeight, 1, 8));
						gl_ctx.ShadowLift = 48.0f;
						gl_ctx.Clear = 0.5f * std::sqrt(static_cast<float>(b->Class->Width() * b->Class->Width() + b->Class->Height() * b->Class->Height()))
							* static_cast<float>(CELL_LEPTON) + 64.0f;
						gl_ctx.OwnRadius = gl_ctx.Clear;
						add_glow(center, 1000.0f, 1.0f, 0.78f, 0.46f, 0.42f * lamp_night * level * Dev_Look(DEVLOOK_LIGHTS));
						gl_ctx = GpuGroundLightCtx();
					}

					// Crash and wreck objects glow from their emissive art only: no flares, lens glows, streaks or lamp lights.
					if (Structure_Is_Crash_Asset(b->Class->IniName, b->Class->Graphic_Name())) {
						if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d SKIPPED lamps: crash asset\n", (int)Frame, b->Class->IniName, (int)b->Fetch_ID());
						continue;
					}

					// A model has its lamps in places of its own (Building3D::Add_Lights). Those of the picture it replaces hang beside them.
					bool const pictured = !Building3D::Stands_In(*b);

					// Gates and solar panels keep their lamps but throw no horizontal lens streak.
					bool const no_streak = Structure_Has_No_Streak(b->Class->IniName, b->Class->Graphic_Name());

					if (std::fabs(ax) < 1.0f || std::fabs(bx) < 1.0f) continue;	// Window lamps need night; blinkers show faintly by day.

					double const health = b->Get_Health_Ratio();
					bool const yellow = health <= Rule->ConditionYellow;
					bool const red = health <= Rule->ConditionRed;

					Coord const corner = b->Render_Coord();
					float const wl = static_cast<float>(b->Class->Width());		// Foundation, cells along X and Y.
					float const hl = static_cast<float>(b->Class->Height());
					Point2D bpx;
					Coord_To_Pixel(corner, bpx);
					if (lamp_dbg) {
						Cell const dbg_cell = b->Get_Cell();
						DebugString("[LAMPDBG_B] frame=%d bld=%s id=%d cell=%d,%d size=%dx%d view=%d,%d house=%d shape=%d health=%.2f powered=%d\n", (int)Frame, b->Class->IniName, (int)b->Fetch_ID(), (int)dbg_cell.X, (int)dbg_cell.Y, b->Class->Width(), b->Class->Height(), bpx.X, bpx.Y, b->House != NULL ? (int)b->House->HeapID : -1, (int)b->Shape_Number(), health, b->Lights_Dark() ? 0 : 1);
					}

					/*
					 * One lamp as a small lens flare where it physically is on the art. sx/sy are its screen
					 * offset from the building's Render_Coord pixel. Its light point is this structure's front
					 * corner, so the structure never hides its own lamps but anything in front of it does.
					 * Body lamps (windows, floodlights) carry a faint streak; overlay blinkers are small and soft.
					 */
					int const own_x1 = corner.X + b->Class->Width() * CELL_LEPTON;
					int const own_y1 = corner.Y + b->Class->Height() * CELL_LEPTON;
					lamp_lights_bld.clear();
					own_lights_bld.clear();
					/*
					 * kind: LAMP_BODY a body or glow lamp (flare and light); LAMP_PULSE a status dot (flare only, faint
					 * bloom); LAMP_ANIM_FLARE an animation lamp's flare as drawn; LAMP_ANIM_LIGHT an animation's light
					 * at its loop's fixed place, scaled by mod (no flare).
					 */
					enum { LAMP_BODY, LAMP_PULSE, LAMP_ANIM_FLARE, LAMP_ANIM_LIGHT };
					int const bid = static_cast<int>(b->Fetch_ID());
					// The animation type name of the lamps being thrown (or their source kind), for the colour and pool lookups and the debug lines.
					char const * lamp_src = "body";
					static char const * const kind_names[] = { "body", "pulse", "anim-flare", "anim-light" };
					// One "[LAMPDBG]" line (and, with LampMarks, a marker) for a lamp site and what became of it.
					auto lamp_note = [&](StructureLamp const & l, float sx, float sy, int kind, float base, float strength, char const * outcome, int flare_idx, int light_state, int mark) {
						if (!lamp_dbg) return;
						int const vx = bpx.X + static_cast<int>(sx);
						int const vy = bpx.Y + static_cast<int>(sy);
						DebugString("[LAMPDBG] frame=%d bld=%s id=%d src=%s kind=%s view=%d,%d px=%d weight=%.2f house=%.2f rgb=%.2f,%.2f,%.2f base=%.3f strength=%.3f flare_index=%d light=%d outcome=%s\n",
							(int)Frame, b->Class->IniName, bid, lamp_src, kind_names[kind], vx, vy, l.Pixels, l.Weight, l.House, l.Red, l.Green, l.Blue, base, strength, flare_idx, light_state, outcome);
						if (lamp_marks && mark > 0 && _GpuLights) {
							GpuWorldLight m;
							m.Kind = GPU_LIGHT_FLARE;
							m.X = static_cast<float>(vx);
							m.Y = static_cast<float>(vy);
							m.Z = 400.0f;
							m.Reach = 7.0f;
							m.R = (mark == 3) ? 1.0f : 0.0f;
							m.G = (mark == 1 || mark == 2) ? 1.0f : 0.0f;
							m.B = (mark == 4) ? 1.0f : 0.0f;
							if (mark == 2) m.R = 1.0f;
							Gpu_Light_Add_World(m, NULL);
						}
					};
					auto throw_lamp = [&](StructureLamp const & lamp_in, float sx, float sy, int kind, float mod, float reach_scale = 1.0f) {
						if (Viewdiag_Lamps_Off()) return;
						if ((GpuSprite_Skip_Cpu && !_GpuLights) || _ShapedLights.size() >= 1500) {
							lamp_note(lamp_in, sx, sy, kind, 0.0f, 0.0f, "dropped: shaped light list full or cpu path", -1, 0, 3);
							return;
						}
						// A light drawn in the house colour ramp shines in its owner's colour.
						StructureLamp lamp = lamp_in;
						if (lamp.House > 0.0f && b->House != NULL) {
							RGBClass const & owner = b->House->RemapColorRGB;
							float const top = static_cast<float>(std::max({ static_cast<int>(owner.Get_Red()), static_cast<int>(owner.Get_Green()), static_cast<int>(owner.Get_Blue()), 1 }));
							lamp.Red += (static_cast<float>(owner.Get_Red()) / top - lamp.Red) * lamp.House;
							lamp.Green += (static_cast<float>(owner.Get_Green()) / top - lamp.Green) * lamp.House;
							lamp.Blue += (static_cast<float>(owner.Get_Blue()) / top - lamp.Blue) * lamp.House;
						}
						if (kind != LAMP_BODY && kind != LAMP_PULSE) {
							if (StructureLampTint const * const tint = Structure_Lamp_Tint(lamp_src)) {
								lamp.Red = tint->Red;
								lamp.Green = tint->Green;
								lamp.Blue = tint->Blue;
								lamp.House = 0.0f;
							}
						}
						if (kind == LAMP_ANIM_LIGHT && !_GpuLights) return;
						int const place = static_cast<int>(sx) * 1024 + static_cast<int>(sy);
						if (red && (Cell_Hash(bid, place) & 3u) == 0) {
							lamp_note(lamp, sx, sy, kind, 0.0f, 0.0f, "dropped: wrecked building, this lamp is out", -1, 0, 3);
							return;		// Some lamps of a wrecked building are out.
						}
						float lamp_level = level;
						if (yellow && _GpuLights) {
							lamp_level *= GpuLightLook::LAMP_DAMAGE_LOW + (1.0f - GpuLightLook::LAMP_DAMAGE_LOW) * lamp_waver(bid * 4096 + place);
						} else if (yellow) {
							lamp_level *= 0.55f + 0.45f * lamp_waver(bid * 16 + place);
						}
						bool const blinker = kind != LAMP_BODY;
						float const scale = blinker ? 0.85f : 1.0f;
						// In the GPU view an animation lamp's flare goes by its size, so a one-pixel status dot is not as strong as a row of lights.
						float const lamp_weight = (_GpuLights && blinker)
							? std::clamp(0.6f + static_cast<float>(lamp.Pixels) / 30.0f, 0.6f, 1.0f) : lamp.Weight;
						float const base_strength = scale * lamp_weight * lamp_level * (blinker ? (0.50f + 0.50f * lamp_night) : lamp_night) * Dev_Look(DEVLOOK_LIGHTS);	// Blinkers half strength by day.
						float const strength = base_strength * mod;
						if (base_strength < 0.03f) {
							lamp_note(lamp, sx, sy, kind, base_strength, strength, "dropped: base strength under 0.03", -1, 0, 3);
							return;
						}

						int const px = bpx.X + TacticalRect.X + static_cast<int>(sx);
						int const py = bpx.Y + TacticalRect.Y + static_cast<int>(sy);
						// The lamp's light reaches about 80 px, so it is kept while the lamp is that far outside the view.
						int const lamp_margin = 96;
						if (px < ground_clip.X - lamp_margin || px >= ground_clip.X + ground_clip.Width + lamp_margin ||
							py < ground_clip.Y - lamp_margin || py >= ground_clip.Y + ground_clip.Height + lamp_margin) {
							lamp_note(lamp, sx, sy, kind, base_strength, strength, "dropped: outside the view margin", -1, 0, 0);
							return;
						}
						bool const flare_in_view = px >= ground_clip.X - 16 && px < ground_clip.X + ground_clip.Width + 16 &&
							py >= ground_clip.Y - 16 && py < ground_clip.Y + ground_clip.Height + 16;
						if (!_GpuLights && !flare_in_view) {
							lamp_note(lamp, sx, sy, kind, base_strength, strength, "dropped: cpu path, flare out of view", -1, 0, 3);
							return;
						}

						auto peak = [](float c, float s) { return std::clamp(static_cast<int>(c * s * 255.0f), 0, 255); };
						float const core_s = std::min(1.0f, strength * 0.95f);
						bool const vent = lamp.Pixels == 0 && lamp.House > 0.0f;	// A placed lamp in the owner's colour (the Nod factory vents).
						float const halo_s = strength * (blinker ? 0.85f : (vent ? 0.60f : 0.30f));
						// Core: lamp colour washed toward white, as a hot light reads.
						float const cr = 0.5f + 0.5f * lamp.Red;
						float const cg = 0.5f + 0.5f * lamp.Green;
						float const cb = 0.5f + 0.5f * lamp.Blue;
						int const core_r = blinker ? 4 : 3;
						int const halo_r = (blinker || vent) ? GpuLightLook::LAMP_BLINK_HALO_PX : 10;

						if (_GpuLights) {
							/*
							 * Light pass: the same halo and core as emissive flares at the lamp's pixel,
							 * hidden by anything nearer than this structure's front corner.
							 */
							float const front_row = static_cast<float>(own_x1 + own_y1) * (12.0f / 256.0f) - static_cast<float>(TacPixelY);
							GpuWorldLight flare;
							flare.Kind = GPU_LIGHT_FLARE;
							flare.X = static_cast<float>(px - TacticalRect.X);
							flare.Y = static_cast<float>(py - TacticalRect.Y);
							flare.Z = front_row + ((blinker || lamp.Pixels == 0) ? 48.0f : 0.0f);	// A tall mast lamp stands over its own body in the depth key.
							flare.Reach = static_cast<float>(halo_r);
							flare.R = static_cast<float>(peak(lamp.Red, halo_s)) / 255.0f;
							flare.G = static_cast<float>(peak(lamp.Green, halo_s)) / 255.0f;
							flare.B = static_cast<float>(peak(lamp.Blue, halo_s)) / 255.0f;
							bool const show_flare = flare_in_view && kind != LAMP_ANIM_LIGHT;
							int dbg_flare_index = -2;
							if (show_flare) {
								dbg_flare_index = GpuLight_Count(GPU_LIGHT_WORLD);
								Gpu_Light_Add_World(flare, NULL);
								if (GpuLight_Count(GPU_LIGHT_WORLD) == dbg_flare_index) dbg_flare_index = -1;
							}
							int dbg_light = 0;
							flare.Reach = static_cast<float>(core_r);
							flare.R = static_cast<float>(peak(cr, core_s)) / 255.0f;
							flare.G = static_cast<float>(peak(cg, core_s)) / 255.0f;
							flare.B = static_cast<float>(peak(cb, core_s)) / 255.0f;
							flare.Flags = (!blinker && !no_streak && strength > 0.25f) ? GPU_LIGHT_STREAK : 0;
							if (show_flare) Gpu_Light_Add_World(flare, NULL);
							float const lamp_look = Dev_Look(DEVLOOK_BUILDING_LAMPS);
							if (lamp_look > 0.0f) {
								using namespace GpuLightLook;
								// A soft bloom round the lamp, so a lamp reads as a light and not a dot.
								float const bloom_k = (kind == LAMP_PULSE) ? LAMP_BLOOM_PULSE : ((blinker || vent) ? LAMP_BLOOM : LAMP_BLOOM_BODY);
								float const bloom_s = std::min(1.0f, strength * bloom_k * lamp_look);
								if (bloom_s >= 0.01f && show_flare) {
									flare.Flags = 0;
									flare.Reach = static_cast<float>(halo_r) * ((blinker || vent) ? LAMP_BLINK_BLOOM_RADIUS : LAMP_BLOOM_RADIUS);
									flare.R = lamp.Red * bloom_s;
									flare.G = lamp.Green * bloom_s;
									flare.B = lamp.Blue * bloom_s;
									Gpu_Light_Add_World(flare, NULL);
								}
								/*
								 * The lamp as a light on the ground and what stands near it. Its place: the view column
								 * fixes X - Y; it stands on the footprint's face toward the viewer at that column (or on
								 * the roof when the art rises above Height=), LAMP_FRONT in front of it. An animation's
								 * light comes at its loop's mean place, so it never moves. Kept for the building's
								 * choice after its lamps are all gathered.
								 */
								float const zpx = Gpu_Light_ZPix();
								/*
								 * The lamp on its own body (ownbodylight.h): animation lights (beacons, tower and antenna lamps,
								 * the refinery's top lights), the Nod factory vents and the post panels. Window lamps light their
								 * body through its key light already.
								 */
								if ((kind == LAMP_ANIM_LIGHT || (kind == LAMP_BODY && (vent || post_panels))) && zpx > 0.0f) {
									float const own_day = blinker ? 0.2f + 0.8f * lamp_night : 1.0f;
									float const og = ((blinker || vent) ? LAMP_GAIN_BLINK : LAMP_GAIN) * strength * lamp_look * own_day * OwnBodyLight::SHARE;
									GpuWorldLight ob;
									ob.Kind = GPU_LIGHT_POINT;
									ob.Flags = GPU_LIGHT_LAMP | GPU_LIGHT_OWN_BODY | GPU_LIGHT_NOT_UNITS;
									ob.Z = static_cast<float>(corner.Z);
									OwnBodyLight::Place_At_Pixel(flare.X + 0.5f, flare.Y + 0.5f, static_cast<float>(TacPixelX), static_cast<float>(TacPixelY), ob.Z, zpx, ob.X, ob.Y);
									ob.Reach = OwnBodyLight::LAMP_REACH * reach_scale;
									ob.KZ = 0.5f;		// Only its screen circle lights anything; this bins rows enough for it.
									ob.ShadowZ = ob.Z;
									ob.R = std::min(1.0f, lamp.Red * og);
									ob.G = std::min(1.0f, lamp.Green * og);
									ob.B = std::min(1.0f, lamp.Blue * og);
									OwnBodyLight::Building_Key(static_cast<float>(corner.X), static_cast<float>(corner.Y), wl, hl, ob.ScreenX, ob.ScreenY);
									if (std::max({ ob.R, ob.G, ob.B }) * 255.0f >= 2.0f) {
										own_lights_bld.push_back(ob);
									}
								}
								if (vent) {
									dbg_light = -5;	// The Nod factory's roof vents glow where they are: the lamp light is placed on the footprint's front face, which put their light on the ground before the door side and across one end of the pad, cut by the building's own body.
								} else if (post_panels) {
									dbg_light = -5;	// Light posts cast hooded GPU_LIGHT_PANEL downlights from their heads; throw head flares only here.
								} else if (kind != LAMP_BODY && kind != LAMP_PULSE && Structure_Anim_Has_No_Ground_Light(lamp_src)) {
									dbg_light = -5;	// The refinery's top lights throw no ground light (structlight_overrides.h).
								} else if (kind != LAMP_BODY && kind != LAMP_ANIM_LIGHT && Structure_Anim_Ground_Light_Share(lamp_src) < 1.0f) {
									dbg_light = -5;	// A listed animation's ground light is its one steady light, thrown after its flares.
								} else if (base_strength >= LAMP_MIN_STRENGTH && zpx > 0.0f) {
									float const fx0 = static_cast<float>(corner.X);
									float const fy0 = static_cast<float>(corner.Y);
									float const fx1 = static_cast<float>(own_x1);
									float const fy1 = static_cast<float>(own_y1);
									float const base_z = static_cast<float>(corner.Z);
									float const art_h = 200.0f * static_cast<float>(std::clamp(b->Class->ZHeight, 1, 8));
									float const d = std::clamp((flare.X + 0.5f + static_cast<float>(TacPixelX)) * (256.0f / 24.0f), fx0 - fy1, fx1 - fy0);
									float sum = std::min(2.0f * fx1 - d, 2.0f * fy1 + d);
									float const row_lamp = flare.Y + 0.5f;
									float h = ((sum * (12.0f / 256.0f) - static_cast<float>(TacPixelY) - base_z * zpx) - row_lamp) / zpx;
									if (h > art_h) {
										h = art_h;
										sum = std::max((row_lamp + static_cast<float>(TacPixelY) + (base_z + art_h) * zpx) * (256.0f / 12.0f),
											std::max(2.0f * fx0 - d, 2.0f * fy0 + d));
									}
									h = std::max(h, 8.0f);
									// A light high on a mast or door would never reach the ground within its reach: its pool comes from a lower point of the same column.
									if (blinker || vent) h = std::min(h, LAMP_BLINK_Z);
									sum += LAMP_FRONT;
									// A blinker keeps only a fifth of its light by day, so a beacon does not tint the ground in sunlight.
									float const day_share = blinker ? 0.2f + 0.8f * lamp_night : 1.0f;
									float gain = ((blinker || vent) ? LAMP_GAIN_BLINK : LAMP_GAIN) * strength * lamp_look * day_share;
									float ground_share = Structure_Anim_Ground_Light_Share(lamp_src);
									if (ground_share < 1.0f && Viewdiag_Anim_Ground_Share() >= 0.0f) {
										ground_share = Viewdiag_Anim_Ground_Share();
									}
									gain *= ground_share;
									GpuWorldLight ll;
									ll.Kind = GPU_LIGHT_POINT;
									ll.Flags = GPU_LIGHT_SHADOW | GPU_LIGHT_LAMP;
									ll.X = (sum + d) * 0.5f;
									ll.Y = (sum - d) * 0.5f;
									ll.Z = base_z + h;
									ll.Reach = (blinker ? LAMP_REACH_BLINK : LAMP_REACH) * reach_scale;
									if (blinker && strnicmp(lamp_src, "GAPOWR", 6) == 0) {
										ll.Reach *= LAMP_POOL_GAPOWR;	// The GDI power plant's tower pool stays no bigger than the depot's.
										gain *= LAMP_POOL_GAPOWR;
									}
									ll.R = std::min(1.0f, lamp.Red * gain);
									ll.G = std::min(1.0f, lamp.Green * gain);
									ll.B = std::min(1.0f, lamp.Blue * gain);
									ll.KZ = 1.0f;
									ll.ShadowZ = ll.Z;
									ll.Clear = LAMP_CLEAR;
									// Its building, as GpuLight_Add_Building keys it (footprint centre across and into the screen).
									ll.ScreenX = (fx0 - fy0 + 128.0f * (wl - hl)) * 0.70710678f;
									ll.ScreenY = (fx0 + fy0 + 128.0f * (wl + hl)) * 0.70710678f;
									if (std::max({ ll.R, ll.G, ll.B }) * 255.0f >= 3.0f) {
										lamp_lights_bld.push_back({ ll, base_strength * ((blinker || vent) ? LAMP_GAIN_BLINK : LAMP_GAIN), blinker, blinker ? 0.0f : (vent ? LAMP_KEY_VENT_SHARE : 1.0f) });
										dbg_light = 1;
									} else {
										dbg_light = -2;	// Light colour under 3/255.
									}
								} else if (zpx > 0.0f) {
									dbg_light = -3;	// Strength under LAMP_MIN_STRENGTH.
								} else {
									dbg_light = -4;	// A pulse or an anim flare: no light by design.
								}
							}
							lamp_note(lamp, sx, sy, kind, base_strength, strength,
								show_flare ? (dbg_flare_index >= 0 ? "flare submitted" : "flare REFUSED (light list full)") : (kind == LAMP_ANIM_LIGHT ? "light-only site (no flare by design)" : "flare not shown: outside the 16 px view margin"),
								dbg_flare_index, dbg_light, (show_flare && dbg_flare_index >= 0) ? (dbg_light == 1 ? 1 : 2) : ((kind == LAMP_ANIM_LIGHT && dbg_light == 1) ? 4 : 3));
							lamp_log_total++;
							if (lamp_log_on && lamp_log_count < 6) {
								Cell const bc = b->Get_Cell();
								lamp_log[lamp_log_count++] = { b->Class->IniName, bc.X, bc.Y, lamp.DX, lamp.DY,
									static_cast<int>(sx), static_cast<int>(sy), px - TacticalRect.X, py - TacticalRect.Y, blinker };
							}
							return;
						}
						ShapedLight halo = { px, py, halo_r, halo_r, peak(lamp.Red, halo_s), peak(lamp.Green, halo_s), peak(lamp.Blue, halo_s), own_x1, own_y1, true, false };
						ShapedLight core = { px, py, core_r, core_r, peak(cr, core_s), peak(cg, core_s), peak(cb, core_s), own_x1, own_y1, true, !blinker && !no_streak && strength > 0.25f };
						_ShapedLights.push_back(halo);
						_ShapedLights.push_back(core);
					};

					/*
					 * The body's current frame (a damaged frame shows its own lamps, broken ones gone).
					 */
					// A light post's two lamp panels (GALITE frame 0: pale panels either side of its head, centres -5,-7 and 4,-7).
					static short const post_panel_at[2][2] = { { -5, -7 }, { 4, -7 } };
					int const post_rr = std::max(0, b->Class->LightIntensity + b->Class->LightRedTint);
					int const post_rg = std::max(0, b->Class->LightIntensity + b->Class->LightGreenTint);
					int const post_rb = std::max(0, b->Class->LightIntensity + b->Class->LightBlueTint);
					int const post_tint_max = std::max({ post_rr, post_rg, post_rb });
					bool const post_flares = post_panels && b->Shape_Number() == 0 && post_tint_max > 0
						&& b->Class->LightIntensity > 0 && b->LightSource != NULL && b->LightSource->Is_Enabled();
					// A 3D building replaces the 2D body sprite, so 2D sprite lamp offsets do not match its geometry.
					if (pictured) {
						// A lowered laser turret shows its own build-up frame (turretsink.h): its lamps are that frame's.
						ShapeSet const * body_shape = static_cast<ShapeSet const *>(b->Get_Image_Data());
						int body_frame = b->Shape_Number();
						TurretSink::Body(b, body_shape, body_frame);
						ShapeSet const * pane_shape = body_shape;
						int pane_frame = body_frame;
						if (_GpuLights && b->Class->CanBeOccupied) {
							Building3D::Garrison_Pane_Art(*b, pane_shape, pane_frame);
						}
						// The lit windows and signs of its true-colour picture. An 8-bit one gives no light.
						for (StructureLamp const & lamp : Structure_Pane_Lamps(pane_shape, pane_frame)) {
							if (post_flares) {
								// Where the picture shows the panels themselves, the panel flares stand for them.
								bool on_panel = false;
								for (auto const & at : post_panel_at) {
									int const dx = lamp.DX - at[0];
									int const dy = lamp.DY - at[1];
									on_panel = on_panel || dx * dx + dy * dy <= 81;
								}
								if (on_panel) continue;
							}
							throw_lamp(lamp, static_cast<float>(lamp.DX), static_cast<float>(lamp.DY), LAMP_BODY, 1.0f);
						}
						lamp_src = "placed";
						AnimClass const * const prod_anim = b->Anims[BANIM_PRODUCTION];
						bool const active_prod_anim = (prod_anim != NULL && prod_anim->Class != NULL
							&& !Building3D::Hides_Building_Anim(*prod_anim, *b)
							&& !prod_anim->Is_Invisible() && !prod_anim->IsInLimbo
							&& !(prod_anim->Is_Disabled() && b->Powered_Anims_Held()));
						for (StructurePlacedLamp const & placed : StructurePlacedLamps) {
							if (active_prod_anim && (stricmp(placed.Image, "NAWEAP") == 0 || stricmp(placed.Image, "NTWEAP") == 0)) {
								continue;
							}
							if (_GpuLights && Options.BuildingNightLights && stricmp(b->Class->Graphic_Name(), placed.Image) == 0
								&& b->Shape_Number() >= placed.Frame0 && b->Shape_Number() <= placed.Frame1) {
								StructureLamp lamp;
								lamp.DX = placed.DX;
								lamp.DY = placed.DY;
								lamp.Red = placed.Red;
								lamp.Green = placed.Green;
								lamp.Blue = placed.Blue;
								lamp.Weight = placed.Weight;
								lamp.Pixels = 0;
								lamp.House = placed.House;
								throw_lamp(lamp, static_cast<float>(lamp.DX), static_cast<float>(lamp.DY), LAMP_BODY, 1.0f);
							}
						}
					} else if (lamp_dbg) {
						DebugString("[LAMPDBG] frame=%d bld=%s id=%d 2D body/placed lamps SKIPPED: 3D building stands in\n", (int)Frame, b->Class->IniName, bid);
					}

					lamp_src = "post";
					if (pictured && post_flares) {
						float fr = static_cast<float>(post_rr) / static_cast<float>(post_tint_max);
						float fg = static_cast<float>(post_rg) / static_cast<float>(post_tint_max);
						float fb = static_cast<float>(post_rb) / static_cast<float>(post_tint_max);
						if (LampPost::Is_Colorable_Post(b->Class->IniName, b->Class->LightIntensity, b->Class->IsInvisibleInGame)) {
							LampPost::Resolve_Tint(b->LampColor, fr, fg, fb, fr, fg, fb);
						}
						for (auto const & at : post_panel_at) {
							StructureLamp lamp;
							lamp.DX = at[0];
							lamp.DY = at[1];
							lamp.Red = fr;
							lamp.Green = fg;
							lamp.Blue = fb;
							lamp.Weight = 1.0f;
							lamp.Pixels = 0;
							lamp.House = 0.0f;
							throw_lamp(lamp, static_cast<float>(lamp.DX), static_cast<float>(lamp.DY), LAMP_BODY, 1.0f);
						}
					}

					/*
					 * The overlay animations (blinking lights, glowing panels): their flares as the current frame
					 * draws them, their light by the loop's kind (Structure_Anim_Lamps). An overlay is drawn
					 * centred half its height above its own coordinate's pixel, lowered by the type's YDrawOffset.
					 */
					for (int ai = 0; ai < BANIM_COUNT; ai++) {
						AnimClass const * anim = b->Anims[ai];
						if (anim == NULL || (anim->Class != nullptr && FoundryArt::Replaces(b, anim->Class->IniName))) continue;
						lamp_src = (anim->Class != NULL) ? static_cast<char const *>(anim->Class->IniName) : "?";
						if (anim->Is_Invisible() || anim->IsInLimbo || anim->Class == NULL
							|| (Building3D::Hides_Building_Anim(*anim, *b) && !Building3D::Shows_Sign(*anim, *b))) {
							if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d anim=%s SKIPPED: invisible=%d limbo=%d\n", (int)Frame, b->Class->IniName, bid, lamp_src, anim->Is_Invisible() ? 1 : 0, anim->IsInLimbo ? 1 : 0);
							continue;
						}
						// A powered light held still without power gives no light, whatever frame it froze on.
						if (anim->Is_Disabled() && (b->Powered_Anims_Held() || b->Ambient_Anims_Held(ai))) {
							if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d anim=%s SKIPPED: disabled and held without power\n", (int)Frame, b->Class->IniName, bid, lamp_src);
							continue;
						}
						ShapeSet const * ashape = static_cast<ShapeSet const *>(anim->Get_Image_Data());
						if (ashape == NULL) {
							if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d anim=%s SKIPPED: no image data\n", (int)Frame, b->Class->IniName, bid, lamp_src);
							continue;
						}
						SignInterference::Playback play;
						HdPictures::Shown const shown = SignPicture::Shown_Now(*anim, b, play);	// As AnimClass::Draw_It draws it.
						ashape = shown.Shape;
						int const loop0 = shown.First;
						int const loop1 = shown.Last;
						bool const is_panel = SignPicture::Is_Panel(*anim->Class);
						StructureAnimLamps const & aclass = Structure_Anim_Lamps(ashape, loop0, loop1);
						StructureAnimSites const * asites = _GpuLights ? &Structure_Anim_Lamp_Sites(ashape, loop0, loop1) : NULL;
						if (_GpuLights) Structure_Anim_Lamps_Log(b->Class->IniName, anim->Class->IniName, loop0, loop1, aclass, asites);
						int const aframe = shown.Frame;
						if (lamp_dbg) {
							static char const * const class_names[] = { "none", "pulse", "blink", "chase" };
							DebugString("[LAMPDBG] frame=%d bld=%s id=%d anim=%s class=%s aframe=%d loop=%d..%d lit_frames=%d dark_frames=%d maxpx=%d minpx=%d move=%.1f fixed_sites=%d sites=%d image_frames=%d stage=%d delay=%d\n",
								(int)Frame, b->Class->IniName, bid, lamp_src, class_names[std::clamp(int(aclass.Kind), 0, 3)], aframe, loop0, loop1 - 1,
								aclass.LitFrames, aclass.DarkFrames, aclass.MaxPixels, aclass.MinPixels, aclass.Move, (asites != NULL && asites->Fixed) ? 1 : 0,
								asites != NULL ? int(asites->Sites.size()) : -1, (int)ashape->Get_Count(), (int)anim->Fetch_Stage(), (int)anim->Class->Delay);
						}
						if (aclass.Kind == STRUCTURE_ANIM_NONE && !(is_panel && aclass.PanelMost > 4.0f)) continue;
						if (Structure_Anim_Is_Glint(anim->Class->IniName)) {
							if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d anim=%s SKIPPED: glint on a turning surface, not a light\n", (int)Frame, b->Class->IniName, bid, lamp_src);
							continue;
						}
						if (Structure_Anim_Is_Flag(anim->Class->IniName)) {
							if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d anim=%s SKIPPED: flag or banner, not a light\n", (int)Frame, b->Class->IniName, bid, lamp_src);
							continue;
						}
						Point2D apx;
						Coord_To_Pixel(anim->Render_Coord(), apx);
						float const ox = static_cast<float>(apx.X - bpx.X);
						float const oy = static_cast<float>(apx.Y - bpx.Y + anim->Class->YDrawOffset);	// Drawn SHAPE_CENTER at the pixel plus YDrawOffset, like Scanner's frame origin.
						/*
						 * A panel or sign shines as a surface and has no lamps standing on it. What it throws on the ground and on the wall around it
						 * is one light in the middle of its picture, in the colour that picture has at this moment.
						 */
						if (is_panel) {
							PanelLight const & now = Structure_Panel_Light(ashape, aframe);
							PanelLight const * const next = play.NextFrame >= 0 ? &Structure_Panel_Light(ashape, play.NextFrame) : NULL;
							bool const reduced = AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED;
							auto blink = _LampBlink.find(anim);
							bool const fresh = blink == _LampBlink.end();
							if (fresh) blink = _LampBlink.emplace(anim, BlinkState{ 0.0f, light_fade_gen, b, ai, { aclass.Red, aclass.Green, aclass.Blue } }).first;
							BlinkState & bs = blink->second;
							bs.Gen = light_fade_gen;
							bs.Owner = b;
							bs.Slot = ai;
							Panel_Colour_Step(now, next, play.Mix, fresh ? 1.0f : 1.0f - std::exp(-light_fade_dt / (reduced ? 20.0f * PANEL_COLOUR_SECONDS : PANEL_COLOUR_SECONDS)), bs.Colour);
							float const gives = now.Sum + (next != NULL ? (next->Sum - now.Sum) * play.Mix : 0.0f);
							float const share = std::clamp(gives / std::max(aclass.PanelMost, 0.001f), 0.0f, 1.0f);
							StructureLamp panel;
							panel.DX = static_cast<short>(std::lround(aclass.PanelDX));
							panel.DY = static_cast<short>(std::lround(aclass.PanelDY));
							panel.Red = bs.Colour[0];
							panel.Green = bs.Colour[1];
							panel.Blue = bs.Colour[2];
							panel.Weight = aclass.Weight;
							panel.Pixels = std::max(static_cast<int>(aclass.MaxPixels), static_cast<int>(std::lround(aclass.PanelMost)));
							panel.House = 0.0f;
							// Reduce flashes holds the strength at a steady middle level.
							float const held = reduced ? 0.5f : share;
							throw_lamp(panel, ox + aclass.PanelDX, oy + aclass.PanelDY, LAMP_ANIM_LIGHT, GpuLightLook::LAMP_CHASE_LOW + (1.0f - GpuLightLook::LAMP_CHASE_LOW) * held);
							continue;
						}
						std::vector<StructureLamp> const & alamps = Structure_Lamps(ashape, aframe);
						int const flare_kind = (aclass.Kind == STRUCTURE_ANIM_PULSE) ? LAMP_PULSE : LAMP_ANIM_FLARE;
						int frame_pixels = 0;
						for (StructureLamp const & lamp : alamps) {
							frame_pixels += lamp.Pixels;
						}
						/*
						 * GPU view: lamps that stay in place in the art keep one flare place each for the whole loop, its
						 * strength by how many of its pixels this frame lights. Per frame, neighbouring lamps pair up
						 * differently as one dims, and the flares slid along a row of lights.
						 */
						if (asites != NULL && asites->Fixed && aframe >= asites->First && aframe < asites->First + asites->Frames) {
							size_t const nsites = asites->Sites.size();
							unsigned short const * lit = &asites->Lit[size_t(aframe - asites->First) * nsites];
							for (size_t si = 0; si < nsites; si++) {
								if (lit[si] == 0) continue;
								StructureAnimSite const & site = asites->Sites[si];
								StructureLamp lamp;
								lamp.DX = site.DX;
								lamp.DY = site.DY;
								lamp.Red = site.Red;
								lamp.Green = site.Green;
								lamp.Blue = site.Blue;
								lamp.Weight = 1.0f;
								lamp.Pixels = lit[si];
								lamp.House = site.House;
								if (lamp.House > 0.5f && lamp.Pixels >= GpuLightLook::LAMP_PAINT_PATCH) continue;	// A big patch of the owner's colour pulsing is paint (the tower's top ring), not a lamp.
								throw_lamp(lamp, ox + static_cast<float>(lamp.DX), oy + static_cast<float>(lamp.DY), flare_kind, 1.0f);
							}
						} else {
							for (StructureLamp const & lamp : alamps) {
								if (lamp.House > 0.5f && lamp.Pixels >= GpuLightLook::LAMP_PAINT_PATCH) continue;
								throw_lamp(lamp, ox + static_cast<float>(lamp.DX), oy + static_cast<float>(lamp.DY), flare_kind, 1.0f);
							}
						}
						bool const steady = Structure_Anim_Ground_Light_Share(lamp_src) < 1.0f;
						if (aclass.Kind == STRUCTURE_ANIM_PULSE && !steady) continue;
						float mod = 1.0f;
						float steady_rgb[3] = { 0.0f, 0.0f, 0.0f };
						if (steady) {
							// A listed animation lights the ground with one steady light in its lamps' colour, as strong as all of them lit at once (throw_lamp applies the share).
							float sum = 0.0f;
							if (asites != NULL && asites->Fixed) {
								size_t const nsites = asites->Sites.size();
								for (size_t si = 0; si < nsites; si++) {
									unsigned short most = 0;
									for (int f = 0; f < asites->Frames; f++) {
										most = std::max(most, asites->Lit[size_t(f) * nsites + si]);
									}
									if (most > 0) {
										float const w = std::clamp(0.6f + static_cast<float>(most) / 30.0f, 0.6f, 1.0f);
										sum += w;
										steady_rgb[0] += asites->Sites[si].Red * w;
										steady_rgb[1] += asites->Sites[si].Green * w;
										steady_rgb[2] += asites->Sites[si].Blue * w;
									}
								}
							}
							float const own = std::clamp(0.6f + static_cast<float>(aclass.MaxPixels) / 30.0f, 0.6f, 1.0f);
							mod = (sum > 0.0f) ? sum / own : 1.0f;
						} else if (aclass.Kind == STRUCTURE_ANIM_BLINK) {
							auto blink = _LampBlink.find(anim);
							float const lit = alamps.empty() ? 0.0f : 1.0f;
							if (blink == _LampBlink.end()) blink = _LampBlink.emplace(anim, BlinkState{ lit, light_fade_gen, b, ai, { 1.0f, 1.0f, 1.0f } }).first;
							BlinkState & bs = blink->second;
							bs.Gen = light_fade_gen;
							bs.Owner = b;
							bs.Slot = ai;
							float const tau = (lit > bs.Env) ? GpuLightLook::LAMP_BLINK_RISE : GpuLightLook::LAMP_BLINK_FALL;
							bs.Env += (lit - bs.Env) * (1.0f - std::exp(-light_fade_dt / tau));
							mod = GpuLightLook::LAMP_BLINK_LOW + (1.0f - GpuLightLook::LAMP_BLINK_LOW) * bs.Env;
						} else {
							float const share = static_cast<float>(frame_pixels) / static_cast<float>(std::max(aclass.MaxPixels, 1));
							mod = (frame_pixels == 0) ? 0.0f : GpuLightLook::LAMP_CHASE_LOW + (1.0f - GpuLightLook::LAMP_CHASE_LOW) * std::min(share, 1.0f);	// Dark between pulses: a frame that lights nothing throws no pool.
						}
						// Reduce flashes holds the light a blinker throws on its surroundings at a steady middle level; the lamp itself still blinks with the art.
						if (!steady && AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) {
							float const low = (aclass.Kind == STRUCTURE_ANIM_BLINK) ? GpuLightLook::LAMP_BLINK_LOW : GpuLightLook::LAMP_CHASE_LOW;
							mod = 0.5f * (low + 1.0f);
						}
						StructureLamp mean;
						mean.DX = static_cast<short>(std::lround(aclass.DX));
						mean.DY = static_cast<short>(std::lround(aclass.DY));
						mean.Red = aclass.Red;
						mean.Green = aclass.Green;
						mean.Blue = aclass.Blue;
						mean.Weight = aclass.Weight;
						mean.Pixels = aclass.MaxPixels;
						mean.House = aclass.House;
						if (steady_rgb[0] + steady_rgb[1] + steady_rgb[2] > 0.0f) {
							float const top = std::max({ steady_rgb[0], steady_rgb[1], steady_rgb[2] });
							mean.Red = steady_rgb[0] / top;
							mean.Green = steady_rgb[1] / top;
							mean.Blue = steady_rgb[2] / top;
						}
						throw_lamp(mean, ox + aclass.DX, oy + aclass.DY, LAMP_ANIM_LIGHT, mod);
					}

					/*
					 * The building's lamp lights: the strongest by their steady strength, then by place, so the choice
					 * holds from frame to frame; their sum follows the lamps over LAMP_SMOOTH.
					 */
					if (!lamp_lights_bld.empty() && lamp_state != NULL) {
						std::sort(lamp_lights_bld.begin(), lamp_lights_bld.end(), [](LampCand const & a, LampCand const & c) {
							if (a.Rank != c.Rank) return a.Rank > c.Rank;
							if (a.L.X != c.L.X) return a.L.X < c.L.X;
							return a.L.Y < c.L.Y;
						});
						if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d lamp light candidates=%d keep=%d lamp_budget=%d level=%.2f lamp_night=%.2f night=%.2f yellow=%d red=%d\n", (int)Frame, b->Class->IniName, bid, (int)lamp_lights_bld.size(), GpuLightLook::LAMP_LIGHTS_PER_BUILDING, lamp_budget, level, lamp_night, night, yellow ? 1 : 0, red ? 1 : 0);
						{
							int body_kept = 0;
							int blink_kept = 0;
							size_t out = 0;
							for (size_t ci = 0; ci < lamp_lights_bld.size(); ci++) {
								bool const extra = lamp_lights_bld[ci].Key < 1.0f;
								int & kept = extra ? blink_kept : body_kept;
								if (kept >= (extra ? GpuLightLook::LAMP_BLINK_LIGHTS_PER_BUILDING : GpuLightLook::LAMP_LIGHTS_PER_BUILDING)) continue;
								kept++;
								lamp_lights_bld[out++] = lamp_lights_bld[ci];
							}
							if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d lamp lights kept body=%d blink=%d of %d candidates\n", (int)Frame, b->Class->IniName, bid, body_kept, blink_kept, (int)lamp_lights_bld.size());
							lamp_lights_bld.resize(out);
						}
						float target = 0.0f;
						for (LampCand const & c : lamp_lights_bld) {
							target += std::max({ c.L.R, c.L.G, c.L.B });
						}
						LightFadeState & st = *lamp_state;
						if (st.LampSum < 0.0f) st.LampSum = target;
						else st.LampSum += (target - st.LampSum) * (1.0f - std::exp(-light_fade_dt / GpuLightLook::LAMP_SMOOTH));
						float const k = (target > 0.0f) ? st.LampSum / target : 0.0f;
						for (LampCand & c : lamp_lights_bld) {
							if (lamp_budget <= 0) {
								if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d lamp lights DROPPED: lamp budget spent\n", (int)Frame, b->Class->IniName, bid);
								break;
							}
							c.L.R = std::min(1.0f, c.L.R * k);
							c.L.G = std::min(1.0f, c.L.G * k);
							c.L.B = std::min(1.0f, c.L.B * k);
							Gpu_Light_Add_World(c.L, b);
							lamp_budget--;
							// A blinker takes no part in the body key light (an even fill over the whole body): its light on the building is the lamp's own halo, so a dark tower never washes pale.
							if (c.Key > 0.0f) {
								GpuWorldLight key_share = c.L;
								key_share.R *= c.Key;
								key_share.G *= c.Key;
								key_share.B *= c.Key;
								lamp_lights_frame.push_back(key_share);
							}
						}
					}
					// Its lamps on its own body, the strongest few; units and the ground never take them.
					if (!own_lights_bld.empty()) {
						own_rank.clear();
						for (size_t oi = 0; oi < own_lights_bld.size(); oi++) {
							GpuWorldLight const & o = own_lights_bld[oi];
							OwnBodyLight::Candidate c;
							c.Strength = std::max({ o.R, o.G, o.B });
							c.ViewX = o.X - o.Y;
							c.ViewY = o.X + o.Y;
							c.Index = static_cast<int>(oi);
							own_rank.push_back(c);
						}
						OwnBodyLight::Keep_Strongest(own_rank, OwnBodyLight::PER_BUILDING);
						for (OwnBodyLight::Candidate const & c : own_rank) {
							if (lamp_budget <= 0) break;
							GpuLight_Add(GPU_LIGHT_WORLD, own_lights_bld[static_cast<size_t>(c.Index)]);
							lamp_budget--;
						}
						if (lamp_dbg) DebugString("[LAMPDBG] frame=%d bld=%s id=%d own body lights kept=%d of %d\n", (int)Frame, b->Class->IniName, bid, (int)own_rank.size(), (int)own_lights_bld.size());
					}
				}

				/*
				 * One key light per building body (GPU_LIGHT_LAMP_KEY): every lamp light within LAMP_KEY_CELLS of its
				 * footprint, nearer ones counting more, summed at their weighted centre with their mixed colour. So a
				 * building between two lamps is lit from the side they are on, in the tone they make together.
				 */
				for (LampKeyBuilding const & kb : lamp_key_buildings) {
					using namespace GpuLightLook;
					if (lamp_budget <= 0 || lamp_lights_frame.empty()) break;
					float const range = LAMP_KEY_CELLS * static_cast<float>(CELL_LEPTON);
					float const range_sq = range * range;
					float sr = 0.0f, sg = 0.0f, sb = 0.0f, sw = 0.0f, sx = 0.0f, sy = 0.0f, sz = 0.0f;
					for (GpuWorldLight const & l : lamp_lights_frame) {
						float const dx = std::max({ kb.X0 - l.X, 0.0f, l.X - kb.X1 });
						if (dx >= range) continue;
						float const dy = std::max({ kb.Y0 - l.Y, 0.0f, l.Y - kb.Y1 });
						if (dy >= range) continue;
						float const d2 = dx * dx + dy * dy;
						if (d2 >= range_sq) continue;
						float const d = std::sqrt(d2) / range;
						if (d >= 1.0f) continue;
						float const nearness = 1.0f - d * d * (3.0f - 2.0f * d);
						sr += l.R * nearness;
						sg += l.G * nearness;
						sb += l.B * nearness;
						float const wgt = std::max({ l.R, l.G, l.B }) * nearness;
						sw += wgt;
						sx += l.X * wgt;
						sy += l.Y * wgt;
						sz += l.Z * wgt;
					}
					if (sw <= 0.0f || std::max({ sr, sg, sb }) * 255.0f < 3.0f) continue;
					GpuWorldLight key;
					key.Kind = GPU_LIGHT_POINT;
					key.Flags = GPU_LIGHT_LAMP | GPU_LIGHT_LAMP_KEY | GPU_LIGHT_NOT_UNITS;
					key.X = sx / sw;
					key.Y = sy / sw;
					key.Z = sz / sw;
					// At least far enough to bin every tile of the body, so the even fill has no tile edge.
					float const off_centre = std::hypot(key.X - 0.5f * (kb.X0 + kb.X1), key.Y - 0.5f * (kb.Y0 + kb.Y1));
					key.Reach = std::max(std::clamp(LAMP_KEY_REACH * kb.Diag, LAMP_KEY_REACH_MIN, LAMP_KEY_REACH_MAX),
						off_centre + 0.5f * kb.Diag + static_cast<float>(BLD_MARGIN));
					// Only its screen-space path lights anything; this KZ stretches the binned rectangle up to the art's top.
					key.KZ = std::clamp(key.Reach / (key.Reach + kb.ArtH + std::max(kb.BaseZ - key.Z, 0.0f)), 0.25f, 1.0f);
					key.R = std::min(1.0f, sr);
					key.G = std::min(1.0f, sg);
					key.B = std::min(1.0f, sb);
					key.ScreenX = kb.ScreenX;
					key.ScreenY = kb.ScreenY;
					GpuLight_Add(GPU_LIGHT_WORLD, key);
					lamp_budget--;
				}
				for (auto fade = _LightFade.begin(); fade != _LightFade.end();) {
					if (fade->second.Gen != light_fade_gen) fade = _LightFade.erase(fade);
					else ++fade;
				}
				for (auto blink = _LampBlink.begin(); blink != _LampBlink.end();) {
					if (blink->second.Gen == light_fade_gen) {
						++blink;
						continue;
					}
					// Keep blink envelopes for live animations on buildings that were only culled off-screen this frame.
					auto const owner = _LightFade.find(blink->second.Owner);
					if (owner != _LightFade.end() && owner->second.Offscreen && owner->second.Level > 0.0f
						&& blink->second.Slot >= 0 && blink->second.Slot < BANIM_COUNT
						&& blink->second.Owner->Anims[blink->second.Slot] == blink->first) {
						AnimClass const * anim = blink->first;
						if (anim != NULL && anim->Class != NULL && !anim->IsInLimbo && !anim->Is_Invisible()
							&& !(anim->Is_Disabled() && (blink->second.Owner->Powered_Anims_Held() || blink->second.Owner->Ambient_Anims_Held(blink->second.Slot)))) {
							blink->second.Gen = light_fade_gen;
							++blink;
							continue;
						}
					}
					blink = _LampBlink.erase(blink);
				}
				if (lamp_log_on) {
					char line[640];
					int len = std::snprintf(line, sizeof(line), "[GPULIGHT_LAMPS] flares=%d hidden_structures=%d view=%d,%d", lamp_log_total, lamp_log_hidden, TacPixelX, TacPixelY);
					for (int li = 0; li < lamp_log_count && len > 0 && len < static_cast<int>(sizeof(line)); li++) {
						LampLogEntry const & e = lamp_log[li];
						len += std::snprintf(line + len, sizeof(line) - size_t(len), " | %s cell=%d,%d %s lamp=%d,%d off=%d,%d px=%d,%d",
							e.Type, e.CellX, e.CellY, e.Overlay ? "overlay" : "body", e.DX, e.DY, e.SX, e.SY, e.PX, e.PY);
					}
					DebugString("%s\n", line);
					// Tower pool roofs (gpu_lighting.md 26.7): the last staged frame's building records and their body keys.
					GpuLightRoofStats rs;
					GpuLight_Get_Roof_Stats(rs);
					DebugString("[GPULIGHT_ROOF] records=%d owners=%d bodies=%d keyed=%d unmatched=%d box_only=%d profiles=%d roof_columns=%d staged=%d zshape=%d pools=%d pool_records=%d\n",
						rs.Records, rs.Owners, rs.Bodies, rs.Keyed, rs.Unmatched, rs.BoxOnly, rs.Profiles, rs.Columns,
						rs.Staged ? 1 : 0, rs.ZShape ? 1 : 0, rs.Pools, rs.PoolRecords);
					// What the light pass limits cost over the frames since the last line (gpulight.h GpuLightLossStats); every "lost", "refused" and "unlit" is 0 when nothing was dropped.
					GpuLightLossStats ls;
					GpuLight_Take_Loss_Stats(ls);
					DebugString("[GPULIGHT_LOSS] frames=%d view=%dx%d lights world=%d flash=%d of %d refused=%d,%d; tile demand world=%d flash=%d of %d tiles_over=%d,%d entries_lost=%d,%d tiles_unlit=%d; buildings=%d of %d refused=%d tile_demand=%d of %d entries_lost=%d; data_rows=%d held=%d of %d casters_dropped=%d; spill_peak=%d of %d glow_peak=%d of %d\n",
						ls.Frames, TacticalRect.Width, TacticalRect.Height, ls.Lights[GPU_LIGHT_WORLD], ls.Lights[GPU_LIGHT_FLASH], GPU_LIGHT_MAX, ls.Refused[GPU_LIGHT_WORLD], ls.Refused[GPU_LIGHT_FLASH],
						ls.TileDemand[GPU_LIGHT_WORLD], ls.TileDemand[GPU_LIGHT_FLASH], GPU_LIGHT_MAX_PER_TILE, ls.TilesOver[GPU_LIGHT_WORLD], ls.TilesOver[GPU_LIGHT_FLASH],
						ls.EntriesLost[GPU_LIGHT_WORLD], ls.EntriesLost[GPU_LIGHT_FLASH], ls.TilesUnlit,
						ls.Buildings, GpuLightLook::BLD_MAX, ls.BuildingsRefused, ls.BuildingTileDemand, GpuLightLook::BLD_MAX_PER_TILE, ls.BuildingEntriesLost,
						ls.DataRows, ls.DataRowsHeld, ls.DataRowsMax, ls.CastersDropped, _GpuSpillPeak, GpuMaterialLook::SPILL_MAX, _GpuGlowPeak, MAX_TRANSIENT_GLOWS);
					_GpuSpillPeak = 0;
					_GpuGlowPeak = 0;
				}

				/*
				 * Light tower spotlights. The pool on the ground is a crisp, evenly lit disc with a short soft
				 * rim and a hotter centre (the 1999 fixed box ring is left to the classic mode, see
				 * BuildingLightClass::Draw_It). The beam's edge lines are still drawn by the light itself.
				 * Visible by day, stronger at night; dark when the tower is unpowered or hidden in fog.
				 */
				for (int li = 0; li < BuildingLights.Count() && ground_count < MAX_GROUND_GLOWS - 8; li++) {
					BuildingLightClass const * bl = BuildingLights[li];
					if (bl == NULL || bl->Behavior == 0 || bl->Owner == NULL || bl->Owner->RTTI != RTTI_BUILDING) continue;
					BuildingClass const * tower = static_cast<BuildingClass const *>(bl->Owner);
					if (!tower->IsActive || tower->IsInLimbo || !tower->Is_Powered_On() || !tower->Is_Upgrade_Powered_On() || tower->Lights_Dark() || Gpu_Building_Is_Quarantined(tower) || tower->IsFogged) continue;
					if (MainWindow && !Debug_Map && tower->Visual_Character() == VISUAL_HIDDEN) continue;	// A tower the player is not shown lights nothing (both paths since 2026-11-15).

					Coord spot = bl->Get_Coord();
					if (Map.Is_Shrouded_Apparent(spot) || Map.Is_Fogged_Apparent(spot)) continue;
					spot.Z = Map.Get_Height_GL(spot);

					float const s = (0.55f + 0.35f * night) * Dev_Look(DEVLOOK_LIGHTS);
					if (_GpuLights) {
						/*
						 * Light pass: the same evenly lit disc with its soft rim and hotter centre as the
						 * CPU draws (Shaped_Draw spot: 40 x 20 px and 22 x 11 px, flat to 0.82), as ground
						 * discs: 40 px of half width is 302 leptons of radius, 22 px 166.
						 */
						int const peak_r = std::clamp(static_cast<int>(255.0f * 0.46f * s), 0, 255);
						GpuWorldLight disc;
						disc.Kind = GPU_LIGHT_DISC;
						disc.X = static_cast<float>(spot.X);
						disc.Y = static_cast<float>(spot.Y);
						disc.Z = static_cast<float>(bl->Pool_Coord().Z);		// Where the beam ends (Draw_It): on a deck first, and eased over a cliff.
						/*
						 * GPU light pass: evenly lit to 45% of the radius, then the smooth rim (the
						 * CPU's 0.82 read as a hard opaque cream disc on a dark night ground,
						 * 2026-11-15). Only the ground is lit by it (fs_worldlight.sc DISC).
						 */
						disc.KZ = 0.45f;
						/*
						 * Shadows (2026-11-15): a spotlight from the tower's lamp, the point the
						 * beam lines start from (blight.cpp Draw_It: the tower's centre plus 430
						 * leptons); its own foundation never shades it (clear radius as for
						 * structure lights). The lamp is also the apex of the cone the shader
						 * lights: the disc is its cross-section at the ground under the spot.
						 * This disc is the tower's only pool while the light pass runs (Draw_It
						 * then leaves out the 1999 ring).
						 */
						{
							Coord const lamp = tower->Center_Coord();
							disc.Flags = GPU_LIGHT_SHADOW;
							disc.LampX = static_cast<float>(lamp.X);
							disc.LampY = static_cast<float>(lamp.Y);
							disc.LampZ = static_cast<float>(lamp.Z) + GpuLightLook::SHADOW_TOWER_LAMP_Z;
							float const fw = static_cast<float>(tower->Class->Width());
							float const fh = static_cast<float>(tower->Class->Height());
							disc.Clear = 0.5f * std::sqrt(fw * fw + fh * fh) * static_cast<float>(CELL_LEPTON) + 64.0f;
							float const run = std::sqrt((disc.X - disc.LampX) * (disc.X - disc.LampX) + (disc.Y - disc.LampY) * (disc.Y - disc.LampY));
							disc.ConeZ = std::max(disc.LampZ, disc.Z + GpuLightLook::TOWER_CONE_STEEP * run);
							if (Viewdiag_Spot_Debug() & 1) disc.Flags = 0;
							if (Viewdiag_Spot_Debug() & 2) disc.ConeZ = disc.LampZ;
						}
						disc.Reach = 40.0f * GPU_LIGHT_LEPTONS_PER_PX;
						disc.R = static_cast<float>(peak_r) / 255.0f;
						disc.G = static_cast<float>((peak_r * 248) >> 8) / 255.0f;
						disc.B = static_cast<float>((peak_r * 226) >> 8) / 255.0f;
						Gpu_Light_Add_World(disc, tower);
						disc.Reach = 22.0f * GPU_LIGHT_LEPTONS_PER_PX;
						disc.R = static_cast<float>(peak_r / 3) / 255.0f;
						disc.G = static_cast<float>((peak_r * 82) >> 8) / 255.0f;
						disc.B = static_cast<float>((peak_r * 76) >> 8) / 255.0f;
						Gpu_Light_Add_World(disc, tower);
						continue;
					}
					if (GpuSprite_Skip_Cpu) {
						add_glow(spot, 300.0f, 1.0f, 0.97f, 0.88f, 0.50f * s);		// GPU view: its glow path only.
						continue;
					}
					Point2D spx;
					if (!Coord_To_Pixel(spot, spx)) continue;
					spx += Point2D(TacticalRect.X, TacticalRect.Y);
					int const peak_r = std::clamp(static_cast<int>(255.0f * 0.46f * s), 0, 255);
					ShapedLight disc = { spx.X, spx.Y, 40, 20, peak_r, (peak_r * 248) >> 8, (peak_r * 226) >> 8, spot.X, spot.Y, false, false };
					_ShapedLights.push_back(disc);
					ShapedLight hot = { spx.X, spx.Y, 22, 11, peak_r / 3, (peak_r * 82) >> 8, (peak_r * 76) >> 8, spot.X, spot.Y, false, false };
					_ShapedLights.push_back(hot);
				}

				// Non-GPU-light paths paint unit ground glows here before Draw_Objects; GPU light pass gathers them right after Draw_Objects so 3D models already hold this frame's pose.
				if (!_GpuLights) {
					Gpu_Gather_Unit_Lights(*this, ground_clip, night, ground_count, MAX_GROUND_GLOWS, gl_ctx, add_glow);
				}
			}

			/*
			 * GPU world view, slice 2: the composite holds no ground then, so the same glows go to
			 * the GPU, which draws them into the world target before the sprites (same falloff and
			 * screen blend as Glow_Draw), in tactical pixels.
			 */
			if (GpuSprite_Skip_Cpu) {
				static std::vector<GpuGlow> _GpuGroundGlows;
				_GpuGroundGlows.clear();
				for (int gi = ground_count - 1; gi >= 0; gi--) {
					TacticalGlow const & g = _GroundGlows[gi];
					_GpuGroundGlows.push_back(GpuGlow{ g.X - TacticalRect.X, g.Y - TacticalRect.Y, g.Radius, g.Red, g.Green, g.Blue });
				}
				GpuPost_Set_Ground_Glows(_GpuGroundGlows.empty() ? nullptr : _GpuGroundGlows.data(), static_cast<int>(_GpuGroundGlows.size()));
				ground_count = 0;
			}

			if (ground_count > 0 || !_ShapedLights.empty()) {
				unsigned short * ground_pixels = NULL;
				{
					CompositeDirtyKnownLockScope known_lock;
					ground_pixels = static_cast<unsigned short *>(composite->Lock());
				}
				if (ground_pixels != NULL) {
					int const ground_pitch = composite->Stride();
					for (int gi = ground_count - 1; gi >= 0; gi--) {
						TacticalGlow const & g = _GroundGlows[gi];
						Glow_Draw_Occluded(ground_pixels, ground_pitch, ground_clip, g, _GroundAtX[gi], _GroundAtY[gi]);
						CompositeDirty_Mark_Surface(composite, Intersect(ground_clip, Rect(g.X - g.Radius - 1, g.Y - g.Radius - 1, g.Radius * 2 + 3, g.Radius * 2 + 3)));
					}
					for (ShapedLight const & s : _ShapedLights) {
						Shaped_Draw(ground_pixels, ground_pitch, ground_clip, s);
						int const ext = s.Streak ? s.RX * 3 : s.RX;
						CompositeDirty_Mark_Surface(composite, Intersect(ground_clip, Rect(s.X - ext - 1, s.Y - s.RY - 1, ext * 2 + 3, s.RY * 2 + 3)));
					}
					composite->Unlock();
				}
			}
		}

		/*
		 * GPU world view, slice 2: ground marks, soft puffs and the ion blast distortion blend
		 * into (or move) the pixels of the world, which the composite does not hold while the GPU
		 * draws it. They only draw (no state changes), so they are left out then; not yet GPU
		 * effects (see dx12_gpu_plan.md section 12).
		 */
		if (!GpuSprite_Skip_Cpu) {
			GroundMarkSystem::Render_Ground_Marks(TacticalRect);
		}
		VeinholeMonsterClass::Draw_All();
		SpriteFx_Draw_Crate_Ghosts();
		if (!GpuSprite_Skip_Cpu) {
			IonBlastClass::Draw_All();
		}
		BStart(BENCH_OBJECTS);
		{
			FrameProf::Scope prof_rec(FrameProf::S_Sprite_Rec);
			if (GpuSprite_Skip_Cpu) {
				// Drawn before Draw_Objects so collapse cover is current on frame 0 and collapse dust sits behind
				// AnimClass/ShaderFX blasts in GPU_CFX_WORLD instead of masking lifted fireballs outside the hull.
				CollapseFX::Draw();	// Destroyed structures sinking into their footprints (render only).
			}
			Draw_Objects(true);
			UnitInd_Flush_Marks();	// Ring, Arrow and Outline place their marks once every unit of the frame is known.
			if (GpuSprite_Skip_Cpu) {
				InfantryPhysicsFX::Draw();	// Flung/crushed infantry ragdolls (render only).
				PlantFall::Draw();	// Destroyed plants falling, bursting and burning down (render only).
				Flare::Draw_FX();	// Tactical & ambient flares + reworked beacon ground ring (render only).
				Building3D::Draw_Effects();	// 3D-node-anchored building welding, beacons, flare, vapor, and core pulses.
				Sign3D::Draw_Rest();	// Crate signs whose animation ended before they had run their course (render only).
			}
		}
		if (_GpuLights) {
			Rect const unit_clip = Intersect(TacticalRect, composite->Get_Rect());
			if (unit_clip.Is_Valid()) {
				FrameProf::Scope prof_unit_light(FrameProf::S_Ground_Light);
				float const unit_night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
				GpuGroundLightCtx unit_gl_ctx;
				int const unit_ground_count = 0;
				auto add_gpu_unit_glow = [&](Coord const & at, float reach, float red, float green, float blue, float strength) {
					if (strength < 0.02f) {
						return;
					}
					Gpu_Light_Ground(at, reach, red, green, blue, strength, unit_gl_ctx);
				};
				size_t const unit_light_begin = _GpuObjLights.size();
				Gpu_Gather_Unit_Lights(*this, unit_clip, unit_night, unit_ground_count, 1024, unit_gl_ctx, add_gpu_unit_glow);
				Gpu_Light_Finish_Unit_Pass(unit_light_begin);
			} else {
				_GpuPrevUnitLights.clear();
				_GpuDrawnInfantry.clear();
			}
		}
		MovePreview::Draw_Ghosts();	// Over the world, under the interface (moveprev.h).
		BEnd(BENCH_OBJECTS);
		Viewdiag_Frame_Drawn();
		if (!GpuSprite_Skip_Cpu) {
			GroundMarkSystem::Render_Particles(TacticalRect);
		}

		/*
		 * The 1999 spot lights brighten a fixed 255x127 box through a ring bitmap whose size
		 * does not follow the blast. In Modern HD every one of them (Combat_Lighting, spark
		 * systems) has already registered a dynamic light that is drawn below as a soft
		 * ellipse, so the box blit is left to the classic mode. Building search lights and
		 * one-frame particle lights draw through their own objects and are unaffected.
		 */
		/*
		 * Laser beams, radial indicators, rubber band, waypoints, rally points, placement cursor
		 * and order lines: interface (or light) in one scope. Each names its own pixels (beams and
		 * order lines in laser.cpp and actionline.cpp, the radial indicator in building.cpp).
		 */
		FrameProf::Mark prof_fg_ui;
		Video_Ui_Scope_Open();
		LaserDrawClass::Draw_All();
		EBoltDrawClass::Draw_All();

		for (i = 0; i < CurrentObject.Count(); i++) {
			ObjectClass * object = CurrentObject[i];
			if (object->Class_Of() != NULL && object->Class_Of()->IsHasRadialIndicator) {
				object->Draw_Radial_Indicator();
			}
		}

		if (RubberBandStart != Point2D(0, 0) && !GpuSprite_Skip_Cpu) {
			UIBandBoxStyleType const band_style = UIControls.Band_Box_Style();
			int const margin = (band_style.IsThick || band_style.IsDropShadow || band_style.TintTransparency > 0) ? 6 : 4;
			int const span = margin * 2 + 1;
			// Mark both window-relative and absolute coordinates because the fill uses surface space
			// while Draw_Rect uses TacticalRect-relative coordinates.
			for (int k = 0; k < 2; k++) {
				int const ox = (k == 0) ? 0 : TacticalRect.X;
				int const oy = (k == 0) ? 0 : TacticalRect.Y;
				int const bx0 = std::min(RubberBandStart.X, RubberBandEnd.X) + ox;
				int const by0 = std::min(RubberBandStart.Y, RubberBandEnd.Y) + oy;
				int const bx1 = std::max(RubberBandStart.X, RubberBandEnd.X) + ox;
				int const by1 = std::max(RubberBandStart.Y, RubberBandEnd.Y) + oy;
				if (band_style.TintTransparency > 0 && !GpuSprite_Skip_Cpu) {
					Video_Ui_Scope_Rect(bx0 - margin, by0 - margin, bx1 - bx0 + span, by1 - by0 + span);
				} else {
					Video_Ui_Scope_Rect(bx0 - margin, by0 - margin, bx1 - bx0 + span, span);
					Video_Ui_Scope_Rect(bx0 - margin, by1 - margin, bx1 - bx0 + span, span);
					Video_Ui_Scope_Rect(bx0 - margin, by0 - margin, span, by1 - by0 + span);
					Video_Ui_Scope_Rect(bx1 - margin, by0 - margin, span, by1 - by0 + span);
				}
			}
		}
		Draw_Rubber_Band();
		Draw_Waypoints(true);
		Draw_Rally_Points(true);
		Beacon_Draw(*composite);	// Team beacons (beacon.h): interface, over the shroud, never revealing it.
		Draw_Placement(true);
		BuildPlan::Draw_Cursor(*composite);	// A planned wall run in the cursor's look and its count and price (buildplan.h).
		PavePlan::Draw_Hint(*composite);	// The carried pavement's paint size, level work and price (paveplan.h).
		BuildLevelPlan::Draw_Hint(*composite);	// The carried building's terrain levelling surcharge (buildlevelplan.h).
		IceFX::Draw_Hover_Hint(*composite);	// Concise cursor tag when hovering risky or force-targeted ice (icefx.h).
		SimCrowd::Draw_Hover_Hint(*composite);	// Wounded health bars and cursor tag for synced urban civilians (simcrowd.h).
		RoadTraffic::Draw_Hover_Hint(*composite);	// Role & status tag when hovering urban commuters or emergency responders (roadtraffic.h).

		for (i = 0; i < CurrentObject.Count(); i++) {
			ObjectClass * object = CurrentObject[i];
			if (object->Is_Techno() && ((TechnoClass*)object)->IsSelected) {
				if (TechnoClass::ActionLines == true && ((TechnoClass*)object)->House->Is_Player_Control()) {
					((TechnoClass*)object)->Draw_Action_Line();
				}
			}
		}

		/*
		 * An observer commands nothing, but sees every side's attacks: each attacker on the
		 * field draws its line to its target in its owner's colour.
		 */
		if (Session.Type != GAME_NORMAL && PlayerPtr != NULL && Observer_View_Spectating()) {
			for (i = 0; i < Technos.Count(); i++) {
				Technos[i]->Draw_Observer_Attack_Line();
			}
		}
		ThreatSensor_Draw_Lines();	// Threat sensor (threatsensor.h): enemy attacks on the player's structures.
		Video_Ui_Scope_Close();
		prof_fg_ui.Stop(FrameProf::S_Fg_Ui);

		/*
		 * Void blackout already ran on the tile cache. Running it again here cuts units
		 * that sit past a cell origin into the margin.
		 */

		bool const modern_lighting = true;
		float const night_glow = static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f;	// Render-only: glows read stronger at night.
		// Nothing glows past the playable edge: the haze and every glow are clipped to the edge box.
		Rect const glow_clip = Debug_Map ? Intersect(TacticalRect, composite->Get_Rect())
			: Intersect(Intersect(TacticalRect, composite->Get_Rect()), Edge_Box_Screen_Rect());
		_GlowCount = 0;

		BStart(BENCH_GLOW);
		BStart(BENCH_GLOW_GATHER);
		FrameProf::Mark prof_gather;

		int spore_sources = 0;
		int tiberium_samples = 0;
		int total_tiberium_samples = 0;

		/*
		 * Species (0 green, 1 blue, 2 red) per Tiberium type, resolved once per frame instead of
		 * per cell (the colour-scheme name lookup used strstr for every visible Tiberium cell).
		 */
		static const int MAX_TIB_SPECIES_CACHE = 16;
		uint8_t tib_species[MAX_TIB_SPECIES_CACHE];
		for (int ti = 0; ti < MAX_TIB_SPECIES_CACHE; ti++) {
			uint8_t sp = 0;
			if (ti == TIBERIUM_RIPARIUS) {
				sp = 0;
			} else if (ti == TIBERIUM_VINIFERA) {
				sp = 1;
			} else {
				bool is_red = false;
				bool is_blue = (ti == TIBERIUM_CRUENTUS);	// Stock TS Cruentus is NeonBlue (BTIB crystals).
				if (ti < Tiberiums.Count() && Tiberiums[ti]->Color >= 0 && Tiberiums[ti]->Color < ColorSchemes.Count()) {
					char const * sname = ColorSchemes[Tiberiums[ti]->Color]->Name;
					if (sname != NULL) {
						if (strstr(sname, "Red") != NULL || strstr(sname, "RED") != NULL) is_red = true;
						else if (strstr(sname, "Blue") != NULL || strstr(sname, "BLUE") != NULL || strstr(sname, "Cyan") != NULL) is_blue = true;
					}
				}
				sp = is_red ? 2 : (is_blue ? 1 : 0);
			}
			tib_species[ti] = sp;
		}
		float const (&species_rgb)[3][3] = PlantGlow::SPECIES_RGB;

		/*
		 * Visible Tiberium is sampled once per frame in 3x3 cell patches. Patches are anchored at
		 * absolute map cells with X % 3 == 0 and Y % 3 == 0, so the grid is fixed to the map and
		 * never moves with the camera. Every cell feeds the field haze (TibHaze_Splat), and a
		 * hash of the cell coordinates alone decides which Tiberium cells emit spores. The range
		 * is widened by one patch on every side so glows do not pop at the screen edges.
		 */
		struct SporeCand {
			unsigned int hash;
			Coord coord;
			uint8_t species;
		};
		static std::vector<SporeCand> spore_candidates;
		spore_candidates.clear();
		bool has_fallback_spore = false;
		SporeCand fallback_spore = {};

		/*
		 * Tiberium haze grid for this frame (see TibHaze_Begin), anchored to world pixels.
		 * Peak brightness rises a little at night like every other glow.
		 */
		bool const gpu_post = Video_Gpu_Post_Available();
		bool const tib_haze = modern_lighting && glow_clip.Is_Valid();
		int const haze_world_x0 = TacPixelX + (glow_clip.X - TacticalRect.X);
		int const haze_world_y0 = TacPixelY + (glow_clip.Y - TacticalRect.Y);
		// In an ion storm the haze and the patch lights dim with the crystals and the ground (they are drawn after the storm's exposure).
		int const haze_full = tib_haze ? std::clamp(static_cast<int>(255.0f * 0.18f * (1.0f + 0.35f * night_glow) * IonStormClass::Render_Tiberium_Share(true) + 0.5f), 0, 255) : 0;
		// GPU light frames light the ground from the patch lights, so the haze halves.
		int const haze_peak = !_GpuLights ? haze_full : haze_full / 2;
		GpuHazeParams gpu_haze_params = {};
		_GpuHazeSources.clear();
		Gpu_Light_Tib_Begin();
		float const patch_share = static_cast<float>(_GpuTibPatchCells) / 3.0f;	// A plant or a cliff fills a smaller patch as it fills one of 3 x 3.
		if (tib_haze) {
			if (gpu_post) {
				// The GPU field glow (tibglow.h): its own coarser grid, strong at night and faint by day.
				namespace HL = TibGlowLook;
				gpu_haze_params.Active = true;
				int const guard = TibGlow::Haze_Guard(_GpuTibReach);
				gpu_haze_params.GridW = Haze_Grid_Size(glow_clip.Width, HL::SCALE, guard);
				gpu_haze_params.GridH = Haze_Grid_Size(glow_clip.Height, HL::SCALE, guard);
				gpu_haze_params.BaseX = Haze_Floor_Div(haze_world_x0, HL::SCALE) - guard;
				gpu_haze_params.BaseY = Haze_Floor_Div(haze_world_y0, HL::SCALE) - guard;
				gpu_haze_params.OriginX = gpu_haze_params.BaseX * HL::SCALE - TacPixelX + TacticalRect.X;
				gpu_haze_params.OriginY = gpu_haze_params.BaseY * HL::SCALE - TacPixelY + TacticalRect.Y;
				gpu_haze_params.Peak = std::clamp(static_cast<int>(255.0f * TibGlow::Peak(night_glow) * IonStormClass::Render_Tiberium_Share(true) + 0.5f), 0, 255);
				gpu_haze_params.Seconds = static_cast<float>(std::fmod(RenderInterp::Game_Seconds(), 100000.0));
				gpu_haze_params.Reach = _GpuTibReach;
				gpu_haze_params.Night = std::clamp(night_glow, 0.0f, 1.0f);
				float wind_e = 1.0f, wind_n = 0.0f;
				IonStormClass::Render_Wind(wind_e, wind_n);
				float const speed = 0.25f + static_cast<float>(IonStormClass::Sim_Wind_Speed()) / 1024.0f
					+ std::max(IonStormClass::Render_Wind_Storm(), IonStormClass::Render_Blizzard_Level());
				gpu_haze_params.WindX = (wind_e + wind_n) * speed;
				gpu_haze_params.WindY = 0.5f * (wind_e - wind_n) * speed;
				gpu_haze_params.DepthBias = Gpu_Light_Depth_Bias(TacticalRect.Width, TacticalRect.Height);
			} else {
				TibHaze_Begin(glow_clip, haze_world_x0, haze_world_y0, haze_peak);
			}
		}

		struct SpeciesCentroid {
			double sum_x = 0;
			double sum_y = 0;
			double sum_z = 0;
			int count = 0;
			float r = 0, g = 0, b = 0;
		};
		SpeciesCentroid centroids[3];

		// Spores are always emitted from Tiberium fields on screen regardless of weather
		FrameProf::Mark prof_cells;
		{
			int const mx = ISO_TILE_PIXEL_W * 4;
			int const my_top = ISO_TILE_PIXEL_H * 4;
			int const my_bot = ISO_TILE_PIXEL_H * 10;
			int const view_l = -mx;
			int const view_t = -my_top;
			int const view_r = TacticalRect.Width + mx;
			int const view_b = TacticalRect.Height + my_bot;
			Point2D const corners[4] = {
				Point2D(TacPixelX + view_l, TacPixelY + view_t), Point2D(TacPixelX + view_r, TacPixelY + view_t),
				Point2D(TacPixelX + view_l, TacPixelY + view_b), Point2D(TacPixelX + view_r, TacPixelY + view_b)
			};
			int min_cx = INT_MAX, min_cy = INT_MAX, max_cx = INT_MIN, max_cy = INT_MIN;
			for (int ci = 0; ci < 4; ci++) {
				Point2D const lep = Pixel_To_Lepton(corners[ci]);
				int const ccx = lep.X >= 0 ? lep.X / CELL_LEPTON : -((-lep.X + CELL_LEPTON - 1) / CELL_LEPTON);
				int const ccy = lep.Y >= 0 ? lep.Y / CELL_LEPTON : -((-lep.Y + CELL_LEPTON - 1) / CELL_LEPTON);
				min_cx = std::min(min_cx, ccx);
				min_cy = std::min(min_cy, ccy);
				max_cx = std::max(max_cx, ccx);
				max_cy = std::max(max_cy, ccy);
			}
			min_cx = std::max(min_cx, 0) - 2;
			min_cy = std::max(min_cy, 0) - 2;
			max_cx += 2;
			max_cy += 2;
			bool const flora_any = TiberiumFlora::Any();
			bool const flora_gpu = SpriteFx_Active();	// GPU world view: every Tiberium plant's crystals light like the field (spritefx.h 11).
			bool const cover_glows = SpriteFx_Plants_By_Picture();
			float night_rgb[3] = { 1.0f, 1.0f, 1.0f };
			if (cover_glows) IonStormClass::Render_Bright_Tint(night_rgb);
			// Incrementally cache which placed TerrainTypeClass::HeapIDs can glow, so worker threads reject
			// all non-glowing urban trees/lamps/signs/ground cover without scanning unused TerrainTypes or
			// triggering synchronous .TC32 loads on Frame 0 / every frame.
			struct MayGlowCache {
				std::vector<uint8_t> State;		// 0 = unclassified, 1 = non-glowing, 2 = glowing
				std::vector<uint8_t> Glows;		// 0/1 read-only worker lookup
				int TypeCount = -1;
				int MetaRev = -1;
				void const * Rules = NULL;
				bool FloraGpu = false;
				bool CoverGlows = false;
				bool AnyMayGlow = false;
			};
			static MayGlowCache _MayGlow;
			int const tcount = TerrainTypes.Count();
			int const meta_rev = (TiberiumFlora::Revision() << 12) ^ IsometricTileTypeClass::LoadCount;
			if (_MayGlow.TypeCount != tcount || _MayGlow.MetaRev != meta_rev || _MayGlow.Rules != RuleINI
				|| _MayGlow.FloraGpu != flora_gpu || _MayGlow.CoverGlows != cover_glows) {
				_MayGlow.TypeCount = tcount;
				_MayGlow.MetaRev = meta_rev;
				_MayGlow.Rules = RuleINI;
				_MayGlow.FloraGpu = flora_gpu;
				_MayGlow.CoverGlows = cover_glows;
				_MayGlow.AnyMayGlow = false;
				size_t const cap = static_cast<size_t>(std::max(tcount, 0));
				_MayGlow.State.assign(cap, 0u);
				_MayGlow.Glows.assign(cap, 0u);
			}
			if (flora_any || flora_gpu) {
				for (int ti = 0; ti < Terrains.Count(); ti++) {
					TerrainClass const * const t = Terrains[ti];
					if (t == NULL || !t->IsActive || t->IsInLimbo || t->Class == NULL) continue;
					TerrainTypeClass const * const tt = t->Class;
					int const hid = static_cast<int>(tt->HeapID);
					if (hid < 0) continue;
					if (static_cast<size_t>(hid) >= _MayGlow.State.size()) {
						size_t const grown = static_cast<size_t>(hid) + 1;
						_MayGlow.State.resize(grown, 0u);
						_MayGlow.Glows.resize(grown, 0u);
					}
					if (_MayGlow.State[static_cast<size_t>(hid)] != 0u) continue;
					bool glows = (TiberiumFlora::Stage(tt) > 0);
					bool pending = false;
					if (!glows && tt->ImageData == NULL) {
						if (tt->Is_Living()) {
							glows = true;	// Conservative: do not demand-load unused living art; let light_cell inspect if placed.
						} else {
							continue;		// Art not demand-loaded yet; classify once loaded.
						}
					} else if (!glows && tt->ImageData != NULL) {
						if (flora_gpu) {
							SpriteFxFlora const * const fl = SpriteFx_Flora(*tt);
							glows = (fl != NULL && fl->Weight > 0);
						}
						if (!glows && cover_glows) {
							SpriteFxPlantGlow const * pg = SpriteFx_Plant_Glow(*tt, night_rgb);
							if (pg == NULL) {
								if (Tc32_Is_Pending(tt->ImageData)) {
									pending = true;
								} else {
									// Retry once after Tc32_Is_Pending's PollAsyncIfDone in case the worker
									// completed in the window between the first lookup and Tc32_Is_Pending.
									pg = SpriteFx_Plant_Glow(*tt, night_rgb);
									if (pg == NULL && Tc32_Is_Pending(tt->ImageData)) {
										pending = true;
									}
								}
							}
							glows = (pg != NULL && pg->Weight > 0);
						}
					}
					if (!pending) {
						_MayGlow.State[static_cast<size_t>(hid)] = glows ? 2u : 1u;
					}
					if (glows) {
						_MayGlow.Glows[static_cast<size_t>(hid)] = 1u;
						_MayGlow.AnyMayGlow = true;
					}
				}
			}
			int const may_glow_size = static_cast<int>(_MayGlow.Glows.size());
			bool const any_may_glow = (flora_any || flora_gpu) && _MayGlow.AnyMayGlow;
			uint8_t const * const may_glow_data = _MayGlow.Glows.data();
			// Fast glowing-plant predicate (worker-thread safe, read-only).
			auto const has_plant = [&](CellClass const & cell) {
				if (!any_may_glow) return(false);
				if (cell.Cell_Occupier() == NULL) return(false);
				if (!cover_glows && (cell.Flag.Composite & 0x1C) == 0) return(false);
				TerrainClass const * const t = cell.Cell_Terrain();
				if (t == NULL || t->Class == NULL) return(false);
				int const hid = static_cast<int>(t->Class->HeapID);
				return(hid >= 0 && hid < may_glow_size && may_glow_data[static_cast<size_t>(hid)] != 0u);
			};
			bool cliff_glow = tib_haze && night_glow > 0.0f;
			if (cliff_glow) {
				GpuTerrain_Crystal_Cliffs_Prepare();
				cliff_glow = GpuTerrain_Has_Crystal_Cliffs();
			}
			GpuTerrain_Green_Goo_Prepare();
			bool const green_goo = GpuTerrain_Has_Green_Goo();

			/*
			 * A cell's pixel column depends on cx - cy alone, and everything below acts only on cells whose
			 * centre is inside view_l .. view_r, so each row walks just that stretch (two cells wider) of the box.
			 */
			bool const share = RenderPrep::Walks_Shared();
			int const diag_min = Haze_Floor_Div(TacPixelX + view_l, ISO_TILE_PIXEL_W / 2) - 2;
			int const diag_max = Haze_Floor_Div(TacPixelX + view_r, ISO_TILE_PIXEL_W / 2) + 3;

			auto const cell_in_view = [&](Coord const & cell_coord) {
				Point2D const abs_pt = Coord_To_Pixel_Absolute(cell_coord);
				int const qx = abs_pt.X - TacPixelX;
				int const qy = abs_pt.Y - TacPixelY;
				return qx >= view_l && qx <= view_r && qy >= view_t && qy <= view_b;
			};

			// What the walk does for one cell of the box.
			auto const light_cell = [&](int cx, int cy) {
					Cell c(cx, cy);
					if (!Map.In_Local_Radar(c, true) && !EdgeScenery::Shows(c)) return;
					CellClass * cellptr = &Map[c];
					TiberiumType tib = cellptr->Tiberium_Type_Here();
					if (share) {
						// Only a Tiberium cell, a tree, a glowing cliff, or Firestorm green goop does anything below: the others skip the shroud test.
						if (tib == TIBERIUM_NONE && !has_plant(*cellptr)
							&& !(cliff_glow && GpuTerrain_Cell_Is_Crystal_Cliff(*cellptr))
							&& !(green_goo && GpuTerrain_Cell_Green_Goo_Weight(*cellptr) > 0)) {
							return;
						}
					}
					// The soft shroud draws by the apparent rule (height-aware stand-in cell); a glow must reveal at the same edge.
					// Still count shrouded in-view Tiberium/flora/goo cells in total_tiberium_samples so revealed patches do not
					// absorb the entire screen's clustered particle budget.
					bool const shrouded = (!cellptr->IsMapped || cellptr->Get_Height() != 0) && Map.Is_Shrouded_Apparent(cellptr->Cell_Coord());
					if (shrouded) {
						Coord const sc = cellptr->Cell_Coord();
						if (tib != TIBERIUM_NONE) {
							if (cell_in_view(sc)) {
								total_tiberium_samples++;
							}
						} else {
							bool flora_counted = false;
							if (has_plant(*cellptr)) {
								TerrainClass const * tree = cellptr->Cell_Terrain();
								if (tree != NULL && TiberiumFlora::Stage(tree->Class) >= 2 && !(cover_glows && Is_Ground_Cover(tree)) && cell_in_view(sc)) {
									total_tiberium_samples++;
									flora_counted = true;
								}
							}
							if (!flora_counted && green_goo && GpuTerrain_Cell_Green_Goo_Weight(*cellptr) > 0 && cell_in_view(sc)) {
								total_tiberium_samples++;
							}
						}
						return;
					}
					int16_t const haze_lift_px = static_cast<int16_t>(std::clamp(Z_Lepton_To_Pixel(cellptr->Get_Height()), 0, 255));
					if (tib == TIBERIUM_NONE) {
						bool flora_haze_emitted = false;
						bool flora_sampled = false;
						/*
						 * Tiberium-mutated trees (tibflora.cpp) glow softly like a field cell,
						 * centred up in the crown; crystallized ones also shed spores. In the GPU
						 * world view every Tiberium plant (spritefx.h 11) glows and lights from its
						 * crystals instead, and one with an HD picture from the glow of that
						 * (plantglow.h). Ground cover sheds no spores: it can stand in hundreds.
						 */
						if (has_plant(*cellptr)) {
							TerrainClass const * tree = cellptr->Cell_Terrain();
							int const fstage = (tree != NULL) ? TiberiumFlora::Stage(tree->Class) : 0;
							SpriteFxFlora const * flora = (flora_gpu && tree != NULL) ? SpriteFx_Flora(*tree->Class) : NULL;
							if (flora != NULL && flora->Weight <= 0 && fstage == 0) {
								flora = NULL;
							}
							SpriteFxPlantGlow const * const glow = (cover_glows && tree != NULL) ? SpriteFx_Plant_Glow(*tree->Class, night_rgb) : NULL;
							bool const cover = cover_glows && tree != NULL && Is_Ground_Cover(tree);
							if (fstage > 0 || flora != NULL || (glow != NULL && glow->Weight > 0)) {
								Coord const tree_coord = cellptr->Cell_Coord();
								Point2D const tree_pt = Coord_To_Pixel_Absolute(tree_coord) - Point2D(0, TreeLift_Pixels(*cellptr));
								int const tx = tree_pt.X - TacPixelX;
								int const ty = tree_pt.Y - TacPixelY;
								if (tx >= view_l && tx <= view_r && ty >= view_t && ty <= view_b) {
									if (fstage >= 2 && !cover) {
										tiberium_samples++;
										total_tiberium_samples++;
										flora_sampled = true;
										unsigned int const fh = Cell_Hash(cx, cy);
										if ((fh & 3u) == 0u) {
											spore_candidates.push_back({ fh >> 3, tree_coord, 0 });
										} else if (!has_fallback_spore) {
											has_fallback_spore = true;
											fallback_spore = { fh >> 3, tree_coord, 0 };
										}
									}
									if (tib_haze && glow != NULL) {
										// One with a lamp of its own (Gpu_Light_Terrain_Lamps) has its pool from that, and a street lamp has no haze.
										bool const lamp = TerrainLight::Should_Emit_Light(tree->Class->IsLightEnabled, tree->Class->LightIntensity, tree->Class->LightVisibility);
										float const haze = (lamp && fstage == 0) ? 0.0f
											: static_cast<float>(glow->Weight) * PlantGlow::Haze_Gain(glow->HazeMix) * Viewdiag_Light_Tune(4, PlantGlow::HAZE_STRENGTH);
										float const gain = lamp ? 0.0f : Viewdiag_Light_Tune(3, PlantGlow::LIGHT_GAIN) * patch_share * patch_share;
										int const hx = tree_pt.X + glow->OffsetX;
										int const hy = tree_pt.Y + glow->OffsetY;
										for (int s = 0; s < 3 && haze > 0.0f; s++) {
											if (glow->HazeMix[s] >= PlantGlow::LEAST_SHARE) {
												int const part = static_cast<int>(haze * glow->HazeMix[s] + 0.5f);
												if (gpu_post) {
													_GpuHazeSources.push_back(GpuHazeSource{ hx, hy, s, part, haze_lift_px });
												} else {
													TibHaze_Splat(hx, hy, s, part);
												}
											}
											if (_GpuLights && glow->Mix[s] >= PlantGlow::LEAST_SHARE) {
												Gpu_Light_Tib_Add(cx, cy, tree_coord, s, static_cast<int>(static_cast<float>(glow->Weight) * glow->Mix[s] * gain + 0.5f), true);
											}
											flora_haze_emitted = true;
										}
										if (flora_haze_emitted && !cover) {
											ShaderFX::Tiberium_Plant(tree_coord, (glow->Mix[1] > glow->Mix[0]) ? 1 : 0, glow->Weight, Cell_Hash(cx, cy));
										}
									} else if (tib_haze && flora != NULL) {
										// The field's haze from the crystals' centre, and its light, weighted like a Tiberium cell;
										// a mutated tree never less than its 0.2.31 haze (the blue-pod crystallized forms show few remap crystals).
										int const fw = std::max(flora->Weight, (fstage >= 2 ? 190 : (fstage > 0 ? 95 : 0)) / (cover ? 3 : 1));
										int const hx = tree_pt.X + flora->OffsetX;
										int const hy = tree_pt.Y + flora->OffsetY;
										if (gpu_post) {
											_GpuHazeSources.push_back(GpuHazeSource{ hx, hy, flora->Species, fw, haze_lift_px });
										} else {
											TibHaze_Splat(hx, hy, flora->Species, fw);
										}
										flora_haze_emitted = true;
										if (_GpuLights) {
											Gpu_Light_Tib_Add(cx, cy, tree_coord, flora->Species, static_cast<int>(static_cast<float>(fw) * Viewdiag_Light_Tune(2, TIB_FLORA_LIGHT_GAIN) * patch_share * patch_share + 0.5f));
										}
										ShaderFX::Tiberium_Plant(tree_coord, flora->Species, fw, Cell_Hash(cx, cy));
									} else if (tib_haze) {
										int const tree_wt = (fstage >= 2 ? 190 : 95) / (cover ? 3 : 1);
										if (gpu_post) {
											_GpuHazeSources.push_back(GpuHazeSource{ tree_pt.X, tree_pt.Y - 18, 0, tree_wt, haze_lift_px });
										} else {
											TibHaze_Splat(tree_pt.X, tree_pt.Y - 18, 0, tree_wt);
										}
										flora_haze_emitted = true;
									}
								}
							}
						}
						// Firestorm green goop (CrystalTile/ClearToCrystalLat and non-water SwampTile/WaterToSwampLat):
						// matches Riparius Tiberium fields with continuous green field haze day and night, 3x3 patch lights,
						// sparse spores, and subtle rising green motes. Scale down if flora on this cell already emitted haze.
						if (green_goo) {
							int const goo_wt = GpuTerrain_Cell_Green_Goo_Weight(*cellptr);
							if (goo_wt > 0) {
								Coord const goo_coord = cellptr->Cell_Coord();
								Point2D const goo_pt = Coord_To_Pixel_Absolute(goo_coord);
								int const qx = goo_pt.X - TacPixelX;
								int const qy = goo_pt.Y - TacPixelY;
								if (qx >= view_l && qx <= view_r && qy >= view_t && qy <= view_b) {
									if (!flora_sampled) {
										tiberium_samples++;
										total_tiberium_samples++;
									}
									unsigned int const gh = Cell_Hash(cx, cy);
									if ((gh & 15u) == 0u && !flora_sampled) {
										spore_candidates.push_back({ gh >> 4, goo_coord, 0 });
									} else if (!flora_sampled && !has_fallback_spore) {
										has_fallback_spore = true;
										fallback_spore = { gh >> 4, goo_coord, 0 };
									}
									float const goo_richness = (goo_wt >= 150) ? 0.45f : 0.25f;
									ShaderFX::Tiberium_Cell(goo_coord, 0, goo_richness, gh);
									if (modern_lighting && tib_haze) {
										int const adj_wt = flora_haze_emitted ? (goo_wt / 2) : goo_wt;
										if (_GpuLights) {
											Gpu_Light_Tib_Add(cx, cy, goo_coord, 0, adj_wt);
										}
										if (gpu_post) {
											_GpuHazeSources.push_back(GpuHazeSource{ goo_pt.X, goo_pt.Y, 0, adj_wt, haze_lift_px });
										} else {
											TibHaze_Splat(goo_pt.X, goo_pt.Y, 0, adj_wt);
										}
									}
								}
							}
						}
						// Firestorm crystal cliffs: the goo on the face glows at night (fs_gputerrain.sc kind 34), lights the ground and
						// what stands beside it like a Tiberium field and wears its halo; none by day.
						if (cliff_glow && GpuTerrain_Cell_Is_Crystal_Cliff(*cellptr)) {
							Coord const cliff_coord = cellptr->Cell_Coord();
							Point2D const cliff_pt = Coord_To_Pixel_Absolute(cliff_coord);
							int const qx = cliff_pt.X - TacPixelX;
							int const qy = cliff_pt.Y - TacPixelY;
							float const cliff_night = std::min(night_glow, 1.0f);
							int const cw = static_cast<int>(Viewdiag_Light_Tune(0, CRYSTAL_CLIFF_LIGHT_WEIGHT) * patch_share * cliff_night + 0.5f);
							int const chz = static_cast<int>(Viewdiag_Light_Tune(1, CRYSTAL_CLIFF_HAZE_WEIGHT) * cliff_night + 0.5f);
							if (cw > 0 && qx >= view_l && qx <= view_r && qy >= view_t && qy <= view_b) {
								if (_GpuLights) {
									Gpu_Light_Tib_Add(cx, cy, cliff_coord, 0, cw);
								}
								if (gpu_post) {
									_GpuHazeSources.push_back(GpuHazeSource{ cliff_pt.X, cliff_pt.Y, 0, chz, haze_lift_px });
								} else {
									TibHaze_Splat(cliff_pt.X, cliff_pt.Y, 0, chz);
								}
							}
						}
						return;
					}

					/*
					 * Project the cell centre with its terrain height (Coord overload: Z lift), the
					 * same projection the tile and overlay art use. The flat Point2D overload drew
					 * every glow Z pixels too low on raised ground ("glows below the fields").
					 */
					Coord cell_coord = cellptr->Cell_Coord();
					Point2D const abs_pt = Coord_To_Pixel_Absolute(cell_coord);
					int const px = abs_pt.X - TacPixelX;
					int const py = abs_pt.Y - TacPixelY;
					if (px < view_l || px > view_r || py < view_t || py > view_b) {
						return;
					}

					tiberium_samples++;
					total_tiberium_samples++;

					uint8_t const species = (tib >= 0 && tib < MAX_TIB_SPECIES_CACHE) ? tib_species[tib] : 0;
					float const r = species_rgb[species][0];
					float const g = species_rgb[species][1];
					float const b = species_rgb[species][2];

					unsigned int const h = Cell_Hash(cx, cy);
					if ((h & 7u) == 0u) {
						spore_candidates.push_back({ h >> 3, cell_coord, species });
					} else if (!has_fallback_spore) {
						has_fallback_spore = true;
						fallback_spore = { h >> 3, cell_coord, species };
					}
					// GPU world view: rising motes over the field (shaderfx.h group E).
					ShaderFX::Tiberium_Cell(cell_coord, species, std::clamp(static_cast<float>(cellptr->OverlayData) / 11.0f, 0.15f, 1.0f), h);

					if (modern_lighting) {
						if (tib_haze) {
							/*
							 * Weight by growth: OverlayData is the stage, 0 (young sprouts) up to
							 * FrameCount-1 (mature). Young cells give ~30%, mature 100%; blue and
							 * red crystals read a little hotter than Riparius.
							 */
							int max_stage = 11;
							if (tib < Tiberiums.Count() && Tiberiums[tib]->FrameCount > 1) {
								max_stage = Tiberiums[tib]->FrameCount - 1;
							}
							int const stage = std::clamp(static_cast<int>(cellptr->OverlayData), 0, max_stage);
							int weight = 77 + (179 * stage) / max_stage;
							static const int species_gain[3] = { 256, 294, 282 };
							weight = (weight * species_gain[species]) >> 8;
							if (_GpuLights) {
								Gpu_Light_Tib_Add(cx, cy, cell_coord, species, weight);	// Light pass: per 3 x 3 patch.
							}
							if (gpu_post) {
								_GpuHazeSources.push_back(GpuHazeSource{ abs_pt.X, abs_pt.Y, species, weight, haze_lift_px });
							} else {
								TibHaze_Splat(abs_pt.X, abs_pt.Y, species, weight);
							}
						}
						centroids[species].sum_x += cell_coord.X;
						centroids[species].sum_y += cell_coord.Y;
						centroids[species].sum_z += cell_coord.Z;
						centroids[species].count++;
						centroids[species].r = r;
						centroids[species].g = g;
						centroids[species].b = b;
					}
			};

			int const rows = max_cy - min_cy + 1;
			int const parts = (share && RenderPrep::Light_Jobs()) ? RenderJobs::Parts_For(rows, 24) : 1;
			if (parts > 1) {
				// The workers list the cells that pass the cheap tests (Find_Row_Cells); each is then walked here, in order.
				// They list them for a wider box and only every few frames: what stopped glowing meanwhile is passed over by
				// light_cell, and what has begun to is missed for an eighth of a second. Cells keep their order in any box.
				struct LitBox {
					int MinX, MinY, MaxX, MaxY, DiagMin, DiagMax;
					bool Holds(LitBox const & o) const { return(MinX <= o.MinX && MinY <= o.MinY && MaxX >= o.MaxX && MaxY >= o.MaxY && DiagMin <= o.DiagMin && DiagMax >= o.DiagMax); }
				};
				static int const LIT_MARGIN = 12;
				static int const LIT_FRAMES = 8;
				static std::vector<Cell> lit;
				static LitBox _LitBox;
				static int _LitFrame = -1;
				static int _LitRev = 0;
				static int _LitWhat = -1;
				static unsigned _LitMap = 0;
				static int _LitPictures = 0;		// The map editor changes the map while the time is held.
				LitBox const now = { min_cx, min_cy, max_cx, max_cy, diag_min, diag_max };
				int const what = (cliff_glow ? 1 : 0) | (green_goo ? 2 : 0) | (any_may_glow ? 4 : 0) | (cover_glows ? 8 : 0);
				bool const kept = _LitFrame >= 0 && Frame >= _LitFrame && Frame - _LitFrame < LIT_FRAMES && ++_LitPictures < 2 * LIT_FRAMES && _LitRev == meta_rev
					&& _LitWhat == what && _LitMap == ScenarioMapDigest && _LitBox.Holds(now);
				if (!kept) {
					_LitBox = { min_cx - LIT_MARGIN, min_cy - LIT_MARGIN, max_cx + LIT_MARGIN, max_cy + LIT_MARGIN, diag_min - LIT_MARGIN, diag_max + LIT_MARGIN };
					_LitFrame = Frame;
					_LitRev = meta_rev;
					_LitWhat = what;
					_LitMap = ScenarioMapDigest;
					_LitPictures = 0;
					int const tile_types = IsometricTileTypes.Count();
					Find_Row_Cells(_LitBox.MaxY - _LitBox.MinY + 1, parts, [&](int k, std::vector<Cell> & list) {
						int const cy = _LitBox.MinY + k;
						int const row_max = std::min(_LitBox.MaxX, cy + _LitBox.DiagMax);
						for (int cx = std::max(_LitBox.MinX, cy + _LitBox.DiagMin); cx <= row_max; cx++) {
							Cell const c(cx, cy);
							if (!Map.Is_Valid(c)) {
								list.push_back(c);
								continue;
							}
							CellClass const & cc = Map[c];
							if (!Map.In_Local_Radar(&cc, true) && !EdgeScenery::Shows(c)) {
								continue;
							}
							if (cc.Tiberium_Type_Here() != TIBERIUM_NONE || has_plant(cc)
								|| (cliff_glow && ((cc.ITType != ISOTILE_NONE && static_cast<int>(cc.ITType) >= tile_types) || GpuTerrain_Cell_Is_Crystal_Cliff(cc)))
								|| (green_goo && GpuTerrain_Cell_Green_Goo_Weight(cc) > 0)) {
								list.push_back(c);
							}
						}
					}, lit);
				}
				for (Cell const & c : lit) {
					if (c.Y < min_cy || c.Y > max_cy || c.X < min_cx || c.X > max_cx || c.X - c.Y < diag_min || c.X - c.Y > diag_max) continue;
					light_cell(c.X, c.Y);
				}
			} else {
				for (int cy = min_cy; cy <= max_cy; cy++) {
					int const row_min = share ? std::max(min_cx, cy + diag_min) : min_cx;
					int const row_max = share ? std::min(max_cx, cy + diag_max) : max_cx;
					for (int cx = row_min; cx <= row_max; cx++) {
						light_cell(cx, cy);
					}
				}
			}
		}

		prof_cells.Stop(FrameProf::S_Ll_Cells);

		if (spore_candidates.empty() && has_fallback_spore) {
			spore_candidates.push_back(fallback_spore);
		}
		if (spore_candidates.size() > static_cast<size_t>(MAX_SPORE_SOURCES)) {
			std::nth_element(spore_candidates.begin(), spore_candidates.begin() + MAX_SPORE_SOURCES, spore_candidates.end(),
				[](SporeCand const & a, SporeCand const & b) { return(a.hash < b.hash); });
			spore_candidates.resize(MAX_SPORE_SOURCES);
		}
		for (size_t sc = 0; sc < spore_candidates.size(); sc++) {
			_SporeSources[spore_sources] = spore_candidates[sc].coord;
			_SporeSpecies[spore_sources] = spore_candidates[sc].species;
			spore_sources++;
		}

		unsigned int const spore_time = static_cast<unsigned int>(std::max(0.0, RenderInterp::Game_Seconds() * 1000.0));
		IonStormClass::Weather_Set_Spore_Sources(_SporeSources, _SporeSpecies, spore_sources, tiberium_samples, spore_time, total_tiberium_samples);

		if (modern_lighting) {
			if (_LightingBridgeW != TacticalRect.Width || _LightingBridgeH != TacticalRect.Height) {
				_LightingBridge.Initialize(TacticalRect.Width, TacticalRect.Height);
				_LightingBridgeW = TacticalRect.Width;
				_LightingBridgeH = TacticalRect.Height;
			}
			_LightingBridge.ClearTransientLights();
			if (!_GlowFalloffReady) {
				Glow_Build_Falloff();
			}

			// Add at most 3 centroid point lights across the scene for the GPU clustered lighting pass
			for (int sp = 0; sp < 3; sp++) {
				if (centroids[sp].count > 0) {
					opents::gfx::ClusteredPointLightGpu clight{};
					clight.world_leptons[0] = static_cast<float>(centroids[sp].sum_x / centroids[sp].count);
					clight.world_leptons[1] = static_cast<float>(centroids[sp].sum_y / centroids[sp].count);
					clight.world_leptons[2] = static_cast<float>(centroids[sp].sum_z / centroids[sp].count + 24);
					clight.radius_leptons = 650.0f;
					clight.color_rgb[0] = centroids[sp].r;
					clight.color_rgb[1] = centroids[sp].g;
					clight.color_rgb[2] = centroids[sp].b;
					clight.intensity = 0.9f * (1.0f + 0.35f * night_glow);
					_LightingBridge.AddPointLight(clight, opents::subsystems::LightSourceType::PointExplosion, 0.0f);
				}
			}

			// Tiberium cells were splatted into the field haze during the scan above.

			// Active Firestorm wall and online Laser fence glows
			for (int bi = 0; bi < Buildings.Count(); bi++) {
				BuildingClass * b = Buildings[bi];
				if (b == NULL || b->IsInLimbo) continue;
				// A wall or fence post the player is not shown (cloaked) glows nowhere (2026-11-15).
				if (MainWindow && !Debug_Map && b->Visual_Character() == VISUAL_HIDDEN) continue;
				if (MainWindow && !Debug_Map) {
					Cell const bcell = b->Center_Coord().As_Cell();
					if (!EdgeScenery::Is_Uncovered(bcell)) {
						continue;
					}
				}

				if (b->Class->IsFirestormWall && b->House != NULL && b->House->FirestormDefenseActivated) {
					Point2D bpt;
					if (Coord_To_Pixel(b->Center_Coord(), bpt)) {
						bpt += Point2D(TacticalRect.X, TacticalRect.Y);
						TacticalGlow g;
						// Blue only under the GPU view's blue curtain; the classic view keeps the orange of the wall art.
						bool const blue = _GpuLights;
						if (Glow_Make(g, bpt, 28, blue ? 0.30f : 1.0f, blue ? 0.55f : 0.45f, blue ? 1.0f : 0.08f, blue ? 0.22f : 0.40f, glow_clip)) {
							Glow_Next() = g;
							_GlowCount++;
							if (_GpuLights && Gpu_Light_Seen(b->Center_Coord())) {
								Gpu_Light_Flash(b->Center_Coord(), g, false);		// Light pass; a fogged wall shows no live glow.
							}
							if (_GlowCount >= MAX_TRANSIENT_GLOWS) break;
						}
					}
				} else if (b->Class->IsLaserFence && ((b->IsOn && b->Is_Powered_On() && b->LaserFenceFrame < 8) || b->LaserFenceRise > 0)) {
					/*
					 * The red of the beams round each live section, stronger at night, lighting the ground and what
					 * stands beside the fence; a rising section's glow grows with its beam's charge (laserfence.h).
					 */
					float const share = (b->LaserFenceRise > 0) ? b->Laser_Fence_Rise_Glow(0.0f) : 1.0f;
					Point2D bpt;
					if (share > 0.0f && Coord_To_Pixel(b->Center_Coord(), bpt)) {
						bpt += Point2D(TacticalRect.X, TacticalRect.Y);
						TacticalGlow g;
						if (Glow_Make(g, bpt, 22, 1.0f, 0.18f, 0.10f, 0.30f * (0.7f + 0.6f * std::clamp(night_glow, 0.0f, 1.0f)) * share, glow_clip)) {
							Glow_Next() = g;
							_GlowCount++;
							if (_GpuLights && Gpu_Light_Seen(b->Center_Coord())) {
								Gpu_Light_Flash(b->Center_Coord(), g, false);		// Light pass; a fogged wall shows no live glow.
							}
							if (_GlowCount >= MAX_TRANSIENT_GLOWS) break;
						}
					}
				}
			}

			/*
			 * Disruptor sonic wave glows. They follow the wave as drawn (WaveClass::Wave_Shape_AI):
			 * the wave front leaves the emitter and runs out to the target (WaveProgress 0 -> 1);
			 * once the link breaks its tail is drawn in after it (FadeProgress), so the glow lies
			 * only over [FadeProgress, WaveProgress] of the line of fire. The leading front is the
			 * brightest part, the glow widens a little with distance as the wave does, and the
			 * whole train dims as the tail retracts.
			 */
			for (int wi = 0; wi < Waves.Count() && _GlowCount < MAX_TRANSIENT_GLOWS; wi++) {
				WaveClass * w = Waves[wi];
				if (w == NULL || w->Fetch_Wave_Type() != WAVE_SONIC) {
					continue;
				}
				float const head = std::clamp(static_cast<float>(w->Fetch_Progress()), 0.0f, 1.0f);
				float const tail = std::clamp(static_cast<float>(w->Fetch_Fade_Progress()), 0.0f, head);
				if (head - tail < 0.01f) {
					continue;
				}
				float fade = 1.0f;
				if (!w->Is_Wave_Active()) {
					fade = std::clamp((head - tail) / std::max(head, 0.05f), 0.0f, 1.0f);
				}
				fade *= std::clamp(static_cast<float>(w->Fetch_Wave_Life()) / 20.0f, 0.0f, 1.0f);
				if (fade <= 0.02f) {
					continue;
				}

				Coord const start = Vehicle3D::Wave_Start(*w);
				Coord const end = w->Fetch_End();
				float const span_leptons = static_cast<float>((end - start).Length()) * (head - tail);
				int const count = std::clamp(static_cast<int>(span_leptons / static_cast<float>(CELL_LEPTON / 2)) + 1, 1, 10);
				for (int step = 0; step < count && _GlowCount < MAX_TRANSIENT_GLOWS; step++) {
					// Glows sit from the tail to the head, the last one on the wave front itself.
					float const along = (count == 1) ? 1.0f : static_cast<float>(step) / static_cast<float>(count - 1);
					float const t = tail + (head - tail) * along;
					Point2D wpt;
					if (!Coord_To_Pixel(Lerp(start, end, t), wpt)) {
						continue;
					}
					wpt += Point2D(TacticalRect.X, TacticalRect.Y);
					int const radius = 16 + static_cast<int>(10.0f * t);
					float const strength = (0.12f + 0.16f * along) * fade;
					if (Glow_Make(Glow_Next(), wpt, radius, 0.48f, 0.62f, 1.0f, strength, glow_clip)) {
						if (_GpuLights && Gpu_Light_Seen(Lerp(start, end, t))) {
							Gpu_Light_Flash(Lerp(start, end, t), _Glows[_GlowCount]);	// Light pass; none from the fog.
						}
						_GlowCount++;
					}
				}
			}

			/*
			 * Muzzle flashes, explosions and laser points all arrive as registered dynamic
			 * lights. Spot lights and laser beams are not harvested again here, as they already
			 * registered one of these and draw their own effect.
			 */
			for (int dl = 0; dl < LightSourceClass::Get_Dynamic_Lights().Count(); dl++) {
				const auto & dlight = LightSourceClass::Get_Dynamic_Lights()[dl];
				if (dlight.RemainingFrames <= 0 || dlight.Visibility <= 0) {
					continue;
				}
				if (MainWindow && !Debug_Map) {
					Cell const dlcell = dlight.Position.As_Cell();
					if (!EdgeScenery::Is_Uncovered(dlcell)) {
						continue;
					}
				}

				int const tint_max = std::max({dlight.RedTint, dlight.GreenTint, dlight.BlueTint, 1});
				float const r = static_cast<float>(dlight.RedTint) / static_cast<float>(tint_max);
				float const g = static_cast<float>(dlight.GreenTint) / static_cast<float>(tint_max);
				float const b = static_cast<float>(dlight.BlueTint) / static_cast<float>(tint_max);

				opents::gfx::ClusteredPointLightGpu light{};
				light.world_leptons[0] = static_cast<float>(dlight.Position.X);
				light.world_leptons[1] = static_cast<float>(dlight.Position.Y);
				light.world_leptons[2] = static_cast<float>(dlight.Position.Z);
				light.radius_leptons = static_cast<float>(dlight.Visibility);
				light.color_rgb[0] = r;
				light.color_rgb[1] = g;
				light.color_rgb[2] = b;
				light.intensity = static_cast<float>(dlight.Intensity) / 1000.0f;
				_LightingBridge.AddPointLight(light, opents::subsystems::LightSourceType::PointExplosion, 0.0f);

				if (_GlowCount >= MAX_TRANSIENT_GLOWS) {
					continue;
				}

				Point2D pt;
				if (!Coord_To_Pixel(dlight.Position, pt)) {
					continue;
				}
				pt += Point2D(TacticalRect.X, TacticalRect.Y);

				/*
				 * Life runs 1 -> 0 across the light's ticks and is eased within the current
				 * tick by the render fraction, so a two-tick muzzle flash fades over every
				 * frame drawn rather than stepping. Squaring it makes the tail drop quickly.
				 * The radius comes from the light itself (muzzle 8..24 px, explosion up to
				 * 80 px, laser ends 10..14 px) and only spreads a little as it fades.
				 */
				float const total = static_cast<float>(std::max(1, dlight.TotalFrames));
				float const remaining = static_cast<float>(dlight.RemainingFrames) - std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f);
				float const life = std::clamp(remaining / total, 0.0f, 1.0f);
				float const fade = life * life;

				float peak = 0.55f;
				switch (dlight.Kind) {
					case DLIGHT_MUZZLE: peak = 0.70f; break;
					case DLIGHT_EXPLOSION: peak = 0.62f; break;
					case DLIGHT_LASER: peak = 0.55f; break;
					default: break;
				}
				// Reduce flashes (Accessibility) halves the brightness of explosion flashes.
				if (dlight.Kind == DLIGHT_EXPLOSION && AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) {
					peak *= ShaderFxLook::Blast::REDUCED_FLASH;
				}
				float const strength = std::min(0.92f, peak * (1.0f + 0.35f * night_glow)) * fade;

				int const base_radius = std::clamp(dlight.GlowRadius > 0 ? dlight.GlowRadius : (dlight.Visibility * 3) / 64, 0, DLIGHT_MAX_GLOW_RADIUS);
				int const radius = std::min(DLIGHT_MAX_GLOW_RADIUS, static_cast<int>(static_cast<float>(base_radius) * (1.15f - 0.15f * life)));

				if (Glow_Make(Glow_Next(), pt, radius, r, g, b, strength, glow_clip)) {
					if (_GpuLights && Gpu_Light_Seen(dlight.Position)) {
						Gpu_Light_Flash(dlight.Position, _Glows[_GlowCount]);	// Light pass; none from the fog.
					}
					_GlowCount++;
				}
			}

			// Clustered GPU_LIGHT_POINT illumination for active fire, chem and railgun particle streams.
			{
				int stream_clusters = 0;
				static const int MAX_STREAM_CLUSTERS = 48;
				for (int psi = 0; psi < ParticleSystems.Count() && stream_clusters < MAX_STREAM_CLUSTERS; psi++) {
					ParticleSystemClass const * ps = ParticleSystems[psi];
					if (ps == NULL || ps->IsInLimbo || !ps->IsActive || ps->Class == NULL) continue;
					float cr = 0.0f, cg = 0.0f, cb = 0.0f;
					float reach = 0.0f, peak = 0.0f;
					char const * pname = ps->Class->IniName;
					if (_stricmp(pname, "FireStreamSys") == 0) {
						cr = 1.0f; cg = 0.45f; cb = 0.10f; reach = 280.0f; peak = 0.75f;
					} else if (_stricmp(pname, "ChemSpraySys") == 0) {
						cr = 0.38f; cg = 1.0f; cb = 0.16f; reach = 260.0f; peak = 0.68f;
					} else if (_stricmp(pname, "RailgunSys") == 0) {
						cr = 0.22f; cg = 0.88f; cb = 1.0f; reach = 320.0f; peak = 0.85f;
					} else {
						continue;
					}
					DynamicVectorClass<ParticleClass *> const & parts = ps->Particles();
					int const n = parts.Count();
					if (n <= 0) continue;
					int const max_per_sys = std::min(5, MAX_STREAM_CLUSTERS - stream_clusters);
					int const step = std::max(1, (n + max_per_sys - 1) / max_per_sys);
					for (int start = 0; start < n && stream_clusters < MAX_STREAM_CLUSTERS; start += step) {
						int const end = std::min(n, start + step);
						long long sx = 0, sy = 0, sz = 0;
						int valid = 0;
						for (int pi = start; pi < end; pi++) {
							ParticleClass const * pt = parts[pi];
							if (pt == NULL || !pt->IsActive || pt->IsInLimbo) continue;
							Coord const pc = pt->Center_Coord();
							sx += pc.X;
							sy += pc.Y;
							sz += pc.Z;
							valid++;
						}
						if (valid == 0) continue;
						Coord const center(static_cast<int>(sx / valid), static_cast<int>(sy / valid), static_cast<int>(sz / valid));
						if (!Gpu_Light_Seen(center)) continue;
						float const strength = std::min(0.95f, peak * (1.0f + 0.35f * night_glow));
						opents::gfx::ClusteredPointLightGpu cl{};
						cl.world_leptons[0] = static_cast<float>(center.X);
						cl.world_leptons[1] = static_cast<float>(center.Y);
						cl.world_leptons[2] = static_cast<float>(center.Z);
						cl.radius_leptons = reach;
						cl.color_rgb[0] = cr;
						cl.color_rgb[1] = cg;
						cl.color_rgb[2] = cb;
						cl.intensity = strength;
						_LightingBridge.AddPointLight(cl, opents::subsystems::LightSourceType::PointExplosion, 0.0f);

						Point2D spt;
						bool const has_pt = Coord_To_Pixel(center, spt);
						if (has_pt) spt += Point2D(TacticalRect.X, TacticalRect.Y);
						int const rad_px = static_cast<int>(reach * (33.94f / static_cast<float>(CELL_LEPTON)) + 0.5f);
						if (_GpuLights) {
							GpuWorldLight l;
							l.Kind = GPU_LIGHT_POINT;
							l.X = static_cast<float>(center.X);
							l.Y = static_cast<float>(center.Y);
							l.Z = static_cast<float>(center.Z);
							l.Reach = reach;
							l.R = cr * strength;
							l.G = cg * strength;
							l.B = cb * strength;
							l.KZ = GpuLightLook::FLASH_VERTICAL;
							if (has_pt) {
								l.ScreenX = static_cast<float>(spt.X - TacticalRect.X);
								l.ScreenY = static_cast<float>(spt.Y - TacticalRect.Y);
								l.ScreenR = static_cast<float>(rad_px);
							}
							l.Flags = GPU_LIGHT_SHADOW;
							l.ShadowZ = l.Z + GpuLightLook::SHADOW_FLASH_LIFT;
							l.Clear = GpuLightLook::SHADOW_FLASH_CLEAR;
							GpuLight_Add(GPU_LIGHT_FLASH, l);
							if (VfxDemo::RainSim || VfxDemo::WaterSim) VfxDemo::Record_Rain_Light(l.X, l.Y, l.Z, l.Reach, l.R, l.G, l.B, true);
						} else if (has_pt && _GlowCount < MAX_TRANSIENT_GLOWS && Glow_Make(Glow_Next(), spt, rad_px, cr, cg, cb, strength * 0.65f, glow_clip)) {
							_GlowCount++;
						}
						stream_clusters++;
					}
				}
			}

			// Synchronize continuous smooth ambient and weather modulation with clustered bridge
			float smooth_r = 1.0f, smooth_g = 1.0f, smooth_b = 1.0f;
			LightSourceClass::Get_Smooth_Tint(smooth_r, smooth_g, smooth_b);
			float smooth_amb = LightSourceClass::Get_Smooth_Ambient() / 100.0f;
			if (AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED) {
				smooth_amb = Soften_Smooth_Ambient(smooth_amb);
			}
			_LightingBridge.SetAmbientLighting(smooth_r, smooth_g, smooth_b, smooth_amb);
			if (LightSourceClass::Get_Weather_State() == WEATHER_ILLUM_ION_STORM) {
				_LightingBridge.SetIonStormActive(true, smooth_amb, smooth_r, smooth_g, smooth_b);
			} else {
				_LightingBridge.SetIonStormActive(false);
			}

			/*
			 * GPU world view light pass: Tiberium lights, then both lists binned for the presents to
			 * come. The transient glows then do not go to the GPU post layer (they are FLASH lights).
			 */
			if (_GpuLights) {
				_GpuSpillCount = 0;
				float const tib_light = (TIB_LIGHT_DAY + (TIB_LIGHT_NIGHT - TIB_LIGHT_DAY) * std::clamp(night_glow, 0.0f, 1.0f)) * IonStormClass::Render_Tiberium_Share(true);
				Gpu_Light_Tib_Finish(tib_light, species_rgb);
				Gpu_Light_Spill(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f);	// Fires, Firestorm walls.
				Gpu_Light_Silos(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, tib_species, MAX_TIB_SPECIES_CACHE, species_rgb);
				FrameProf::Mark prof_fx_lights;
				ShaderFX::Add_Lights();		// Beams, flashes and fires of the combat effects layer (shaderfx.h).
				DamageFX::Add_Lights();		// Repair welding (damagefx.h).
				CliffFX::Add_Lights();		// Cliff collapse flash (cliffcollapse.h).
				IceFX::Add_Lights();		// Fresh ice crack and break glint (icefx.h).
				CollapseFX::Add_Lights();	// Vehicle destruction flashes (collapsefx.h).
				Flare::Add_Lights();		// Tactical, landing, ambient emergency flares & BEACON strobe (flare.h).
				Building3D::Add_Lights();	// 3D-node-anchored dynamic building lights (building3d.h).
				prof_fx_lights.Stop(FrameProf::S_Ll_Fx);
				_GpuSpillPeak = std::max(_GpuSpillPeak, _GpuSpillCount);
				_GpuGlowPeak = std::max(_GpuGlowPeak, _GlowCount);
				{
					FrameProf::Scope prof_end(FrameProf::S_Ll_End);
					GpuLight_End_Frame();
				}
			}

			BEnd(BENCH_GLOW_GATHER);
			prof_gather.Stop(FrameProf::S_Light_Lists);
			FrameProf::Mark prof_glow;
			BStart(BENCH_GLOW_PIXELS);

			if (gpu_post) {
				if (tib_haze && !_GpuHazeSources.empty()) {
					// Keep _GpuHazeSources intact for GPU splatting.
				} else {
					gpu_haze_params.Active = false;
					_GpuHazeSources.clear();
				}

				_GpuGlows.clear();
				if (glow_clip.Is_Valid() && _GlowCount > 0 && !_GpuLights) {
					_GpuGlows.reserve(static_cast<size_t>(_GlowCount));
					for (int gi = _GlowCount - 1; gi >= 0; gi--) {
						TacticalGlow const & src = _Glows[gi];
						_GpuGlows.push_back(GpuGlow{ src.X, src.Y, src.Radius, src.Red, src.Green, src.Blue });
					}
				}

				bool const want_compare = GpuCompare_Should_Capture(Frame) && composite->Bytes_Per_Pixel() == 2 && glow_clip.Is_Valid() && (!_GpuGlows.empty() || gpu_haze_params.Active);
				if (want_compare) {
					_CompareSnapshot.Clip = glow_clip;
					_CompareSnapshot.Glows.assign(_Glows.begin(), _Glows.begin() + _GlowCount);
					_CompareSnapshot.HasHaze = gpu_haze_params.Active;
					_CompareSnapshot.HazePeak = haze_peak;
					_CompareSnapshot.HazeOriginX = (Haze_Floor_Div(haze_world_x0, TIBHAZE_SCALE) - 1) * TIBHAZE_SCALE - TacPixelX + TacticalRect.X;
					_CompareSnapshot.HazeOriginY = (Haze_Floor_Div(haze_world_y0, TIBHAZE_SCALE) - 1) * TIBHAZE_SCALE - TacPixelY + TacticalRect.Y;
					_CompareSnapshot.WorldX0 = haze_world_x0;
					_CompareSnapshot.WorldY0 = haze_world_y0;
					_CompareSnapshot.HazeSources = _GpuHazeSources;
				}

				Video_Set_Glows_And_Haze(
					Frame,
					glow_clip.Is_Valid() ? glow_clip.X : 0,
					glow_clip.Is_Valid() ? glow_clip.Y : 0,
					glow_clip.Is_Valid() ? glow_clip.Width : 0,
					glow_clip.Is_Valid() ? glow_clip.Height : 0,
					_GpuGlows.empty() ? nullptr : _GpuGlows.data(),
					static_cast<int>(_GpuGlows.size()),
					gpu_haze_params,
					_GpuHazeSources.empty() ? nullptr : _GpuHazeSources.data(),
					static_cast<int>(_GpuHazeSources.size()),
					want_compare ? Tactical_Apply_Compare_Cpu_Post : nullptr);
			} else {
				GpuHazeParams empty_haze = {};
				Video_Set_Glows_And_Haze(Frame, 0, 0, 0, 0, nullptr, 0, empty_haze, nullptr, 0, nullptr);

				bool haze_drawn = false;
				if ((_GlowCount > 0 || (tib_haze && !_TibHaze.Tiles.empty())) && composite->Bytes_Per_Pixel() == 2 && glow_clip.Is_Valid()) {
					unsigned short * pixels = NULL;
					{
						CompositeDirtyKnownLockScope known_lock;
						pixels = static_cast<unsigned short *>(composite->Lock());
					}
					if (pixels != NULL) {
						int const pitch = composite->Stride();

						/*
						 * Faint ambient Tiberium haze first, bright transient flashes on top.
						 */
						if (tib_haze) {
							int const origin_x = _TibHaze.BaseX * TIBHAZE_SCALE - TacPixelX + TacticalRect.X;
							int const origin_y = _TibHaze.BaseY * TIBHAZE_SCALE - TacPixelY + TacticalRect.Y;
							TibHaze_Resolve(pixels, pitch, glow_clip, origin_x, origin_y);
							haze_drawn = true;
							CompositeDirty_Mark_Surface(composite, glow_clip);
						}
						for (int gi = _GlowCount - 1; gi >= 0; gi--) {
							Glow_Draw(pixels, pitch, glow_clip, _Glows[gi]);
							CompositeDirty_Mark_Surface(composite, Intersect(glow_clip, Rect(_Glows[gi].X - _Glows[gi].Radius - 1, _Glows[gi].Y - _Glows[gi].Radius - 1, _Glows[gi].Radius * 2 + 3, _Glows[gi].Radius * 2 + 3)));
						}
						composite->Unlock();
					}
				}
				if (tib_haze && !haze_drawn) {
					TibHaze_Discard();
				}
			}

			prof_glow.Stop(FrameProf::S_Glow_Pixels);
			BEnd(BENCH_GLOW_PIXELS);
		} else {
			BEnd(BENCH_GLOW_GATHER);
			prof_gather.Stop(FrameProf::S_Light_Lists);
			if (tib_haze && !gpu_post) {
				TibHaze_Discard();
			}
			GpuHazeParams empty_haze = {};
			Video_Set_Glows_And_Haze(Frame, 0, 0, 0, 0, nullptr, 0, empty_haze, nullptr, 0, nullptr);
		}

		BEnd(BENCH_GLOW);

		/*
		 * Cosmetic combat layers: tracer glows, missile vapour, impact sparks/dust/splash,
		 * shockwave rings, smoke columns and damage smoke (combatfx.cpp). Render-only pool
		 * of CombatFX::POOL_MAX particles with a per-frame pixel budget.
		 */
		BStart(BENCH_COMBATFX);
		{
			FrameProf::Scope prof_combat(FrameProf::S_Combat_Fx);
			CombatFX::Render(*composite, TacticalRect);
		}
		BEnd(BENCH_COMBATFX);

		// Render dynamic atmospheric weather (Rain streaks, Snow flurries, Tiberium spore drift)
		BStart(BENCH_WEATHER);
		{
			FrameProf::Scope prof_weather(FrameProf::S_Weather);
			IonStormClass::Weather_Render(*composite, TacticalRect);
		}
		BEnd(BENCH_WEATHER);

		/*
		 * Cloud shadows (and dust storm haze): drawn by the GPU at present time (bgfxbackend.cpp),
		 * zero CPU pixels. The noise is laid on the isometric ground plane: a screen pixel (px, py)
		 * of the world maps to the 2:1 diamond axes a = (px + 2py) / 2, b = (2py - px) / 2, so the
		 * texture axes run along the cell diagonals and are squashed by half vertically, like the
		 * tiles. It is anchored to the world through TacPixel, so it stays put while the view
		 * scrolls, and drifts on game time (Frame + render fraction), so it stops while the game
		 * is paused and never jumps on pause/resume. Render-only floats.
		 *
		 * Both layers follow the weather director's one wind (IonStormClass::Render_Wind, west ->
		 * east along the map's E-W axis by default; the same wind steers combat smoke). On the
		 * ground plane a points east (screen down-right) and b points south (down-left), with equal
		 * ground scale, so the wind (east, north) is the ground direction (east, -north) in (a, b).
		 * Each layer is sampled in wind-aligned axes: 'along' the wind and 'across' it. The dust
		 * banks are stretched along the wind and narrow across it, and both layers slide downwind.
		 */
		{
			FrameProf::Scope prof_cloud(FrameProf::S_Cloud_Setup);
			static const double CLOUD_TILE_PX = 1600.0;		// Ground pixels per texture repeat along each iso axis.
			static const double CLOUD_WIND = 6.0;			// Ground pixels per game second (~7 screen px/s, downwind).
			static const double DUST_TILE_A = 2100.0;		// Broad dust banks stretched along the wind ...
			static const double DUST_TILE_B = 850.0;		// ... and narrow across it.
			static const double DUST_WIND = 65.0;			// Ground pixels per game second (downwind).
			static const double DUST_TILE_A2 = 1310.0;		// Second incommensurate layer breaks up tiling.
			static const double DUST_TILE_B2 = 530.0;
			static const double DUST_WIND2 = 95.0;

			double const game_seconds = (static_cast<double>(Frame) + static_cast<double>(std::clamp(RenderInterp::Alpha(), 0.0f, 1.0f))) / static_cast<double>(TICKS_PER_SECOND);
			double const px = static_cast<double>(TacPixelX);
			double const py = static_cast<double>(TacPixelY);
			double const a0 = (px + 2.0 * py) * 0.5;
			double const b0 = (2.0 * py - px) * 0.5;
			auto frac = [](double v) { return v - std::floor(v); };

			float wind_east = 1.0f;
			float wind_north = 0.0f;
			IonStormClass::Render_Wind(wind_east, wind_north);
			static SkyClouds::DriftState cloud_drift;
			static SkyClouds::BankDrift dust_drift, dust_drift2;
			float const wind_scale = SkyClouds::Wind_Scale(IonStormClass::Sim_Wind_Speed());
			SkyClouds::Step_Drift(cloud_drift, game_seconds, wind_east, wind_north, CLOUD_WIND * wind_scale);

			double const along_dx = 0.5;
			double const along_dy = 1.0;
			double const across_dx = -0.5;
			double const across_dy = 1.0;

			double const cu = (a0 - cloud_drift.OffA) / CLOUD_TILE_PX;
			double const cv = (b0 - cloud_drift.OffB) / CLOUD_TILE_PX;
			float const cloud_uv[6] = {
				static_cast<float>(frac(cu)), static_cast<float>(along_dx / CLOUD_TILE_PX), static_cast<float>(along_dy / CLOUD_TILE_PX),
				static_cast<float>(frac(cv)), static_cast<float>(across_dx / CLOUD_TILE_PX), static_cast<float>(across_dy / CLOUD_TILE_PX)
			};

			// A blizzard's banks of blown snow race past far faster than drifting dust, and the light wind
			// storm's gusts speed them up. Integrated ground offsets prevent any pivot snap on wind turns.
			bool const blizzard = IonStormClass::Render_Is_Blizzard();
			float const bliz_level = IonStormClass::Render_Blizzard_Level();
			float const wind_storm = IonStormClass::Render_Wind_Storm();
			double const speed_mul = wind_scale * (1.0 + 3.0 * bliz_level + 1.2 * wind_storm);
			double const ca = a0 + 0.25 * TacticalRect.Width + 0.5 * TacticalRect.Height;
			double const cb = b0 - 0.25 * TacticalRect.Width + 0.5 * TacticalRect.Height;
			SkyClouds::Step_Bank(dust_drift, game_seconds, wind_east, wind_north, DUST_WIND * speed_mul, ca, cb);
			SkyClouds::Step_Bank(dust_drift2, game_seconds, wind_east, wind_north, DUST_WIND2 * speed_mul, ca, cb);
			double const along = a0 * wind_east - b0 * wind_north;
			double const across = b0 * wind_east + a0 * wind_north;
			double const ax = 0.5 * (wind_east + wind_north);
			double const ay = wind_east - wind_north;
			double const bx = -0.5 * ay;
			double const by = 2.0 * ax;
			double const du = (along - dust_drift.Drift.OffA) / DUST_TILE_A;
			double const dv = (across - dust_drift.Drift.OffB) / DUST_TILE_B;
			float const dust_uv[6] = {
				static_cast<float>(frac(du)), static_cast<float>(ax / DUST_TILE_A), static_cast<float>(ay / DUST_TILE_A),
				static_cast<float>(frac(dv)), static_cast<float>(bx / DUST_TILE_B), static_cast<float>(by / DUST_TILE_B)
			};
			double const cs2 = 0.96126;
			double const sn2 = 0.27564;
			double const along2_0 = (along - dust_drift2.Drift.OffA) * cs2 - (across - dust_drift2.Drift.OffB) * sn2;
			double const across2_0 = (along - dust_drift2.Drift.OffA) * sn2 + (across - dust_drift2.Drift.OffB) * cs2;
			double const along2_dx = ax * cs2 - bx * sn2;
			double const along2_dy = ay * cs2 - by * sn2;
			double const across2_dx = ax * sn2 + bx * cs2;
			double const across2_dy = ay * sn2 + by * cs2;
			double const du2 = along2_0 / DUST_TILE_A2 + 0.37;
			double const dv2 = across2_0 / DUST_TILE_B2 + 0.71;
			float const dust_uv2[6] = {
				static_cast<float>(frac(du2)), static_cast<float>(along2_dx / DUST_TILE_A2), static_cast<float>(along2_dy / DUST_TILE_A2),
				static_cast<float>(frac(dv2)), static_cast<float>(across2_dx / DUST_TILE_B2), static_cast<float>(across2_dy / DUST_TILE_B2)
			};

			/*
			 * Fair-weather cloud patches (weather_audit.md section 11): their own, larger repeat on
			 * the same integrated drift, offset so their patches do not sit on the overcast layer's.
			 */
			double const fair_tile = CLOUD_TILE_PX * static_cast<double>(IonStormClass::Render_Fair_Cloud_Tile_Scale());
			double const fu = (a0 - cloud_drift.OffA) / fair_tile + 0.43;
			double const fv = (b0 - cloud_drift.OffB) / fair_tile + 0.19;
			float const fair_uv[6] = {
				static_cast<float>(frac(fu)), static_cast<float>(along_dx / fair_tile), static_cast<float>(along_dy / fair_tile),
				static_cast<float>(frac(fv)), static_cast<float>(across_dx / fair_tile), static_cast<float>(across_dy / fair_tile)
			};
			float fair_core = 0.0f;
			float fair_edge = 0.0f;
			IonStormClass::Render_Fair_Cloud_Cover(fair_core, fair_edge);
			// GPU world view only (docs/gpu_weather_surfaces.md section 4): with the view off the
			// strength is zero, so the presented picture is what it was before these existed.
			float const weather_k = Dev_Look(DEVLOOK_WEATHER);
			Backend_Set_Fair_Clouds(fair_uv, GpuTerrain_World_View_Active() ? IonStormClass::Render_Fair_Cloud_Shadow() * weather_k : 0.0f, fair_core, fair_edge);

			Backend_Set_Storm_Blizzard(blizzard);
			Backend_Set_Storm_Daylight(1.0f - static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f);
			Backend_Set_Dust_Layer2(dust_uv2);
			Video_Set_Cloud_Overlay(TacticalRect.X, TacticalRect.Y, TacticalRect.Width, TacticalRect.Height,
				cloud_uv, IonStormClass::Render_Cloud_Shadow() * weather_k,
				dust_uv, std::min(std::max(IonStormClass::Render_Dust_Level(), wind_storm * 0.30f) * weather_k, 1.0f));
			Render_Sky_Clouds(TacPixelX, TacPixelY, wind_east, wind_north, weather_k);
		}

		/*
		 * Soft shroud: the feathered, hazy edge of the unexplored area, drawn by the GPU at present
		 * time from a per-cell mask that is only rebuilt around cells whose shroud changed.
		 */
		{
			FrameProf::Scope prof_shroudfx(FrameProf::S_Shroudfx_Update);
			ShroudFX_Update(TacticalRect, TacPixelX, TacPixelY);
		}

		if (ShroudFX_Debug_Overlay_Enabled()) {
			int const ox = TacticalRect.X - TacPixelX;
			int const oy = TacticalRect.Y - TacPixelY;
			Rect const full_world(
				-(ISO_TILE_PIXEL_W >> 1) * Map.PlayRect.Width,
				(ISO_TILE_PIXEL_H >> 1) * Map.PlayRect.Width,
				ISO_TILE_PIXEL_W * Map.PlayRect.Width,
				ISO_TILE_PIXEL_H * Map.PlayRect.Height
			);
			Rect const full_screen(ox + full_world.X, oy + full_world.Y, full_world.Width, full_world.Height);
			LogicalSurface->Draw_Rect(TacticalRect, full_screen, DSurface::Build_Hicolor_Pixel(255, 255, 0));

			Rect const play_screen = Play_Area_Screen_Rect();
			if (play_screen.Width > 0 && play_screen.Height > 0) {
				LogicalSurface->Draw_Rect(TacticalRect, play_screen, DSurface::Build_Hicolor_Pixel(0, 255, 255));
			}

			Rect const play_world = Play_Area_World_Rect();
			int const bpx = (int)(std::min(std::max(Options.ShroudBorderWidth, 0.0f), 8.0f) * (float)ISO_TILE_PIXEL_W + 0.5f);
			int const bpy = (int)(std::min(std::max(Options.ShroudBorderWidth, 0.0f), 8.0f) * (float)ISO_TILE_PIXEL_H + 0.5f);
			int const vx0 = ox + play_world.X + 24 + bpx;
			int const vy0 = oy + play_world.Y + 12 + bpy;
			int const vx1 = ox + play_world.X + play_world.Width - 24 - bpx;
			int const vy1 = oy + play_world.Y + play_world.Height - 12 - bpy;
			if (vx1 > vx0 && vy1 > vy0) {
				LogicalSurface->Draw_Rect(TacticalRect, Rect(vx0, vy0, vx1 - vx0, vy1 - vy0), DSurface::Build_Hicolor_Pixel(255, 0, 255));
			}
		}

		LogicalSurface = savedlogical;
		composite->Unlock();

		// Screen text and the visual-mode banner: interface (weather_audit.md section 9), kept at
		// native size over a zoomed view and laid out on the screen area, not the drawn view.
		Rect const & screen = Tactical_Screen_Rect();
		Video_Ui_Screen_Layer(true);
		Video_Ui_Scope_Open();
		if (ScreenText[0] != '\0') {
			Video_Ui_Scope_Rect(screen.X, screen.Y + screen.Height / 2 - 40, screen.Width, 80);
		}
		Draw_Screen_Text(ScreenText);

		if (VisualModeBannerTimer > 0 && VisualModeBannerText[0] != '\0') {
			Video_Ui_Scope_Rect(screen.X + 24 - 40, screen.Y + 24 - 40, 1400, 120);
			Fancy_Text_Print(VisualModeBannerText, *composite, screen,
				Point2D(screen.X + 24, screen.Y + 24),
				Fetch_Scheme_By_Name("Green"), TBLACK,
				TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW));
		}
		Video_Ui_Scope_Close();
		Video_Ui_Screen_Layer(false);

		IsFirstRender = false;
		IsToRedraw = false;

		// GPU lights and weather particles stop at the edge box in both views; the map editor shows the whole map.
		if (Debug_Map) {
			Video_Set_Map_Clip(false, 0, 0, 0, 0);
		} else {
			Rect const edge_clip = Edge_Box_Screen_Rect();
			Video_Set_Map_Clip(true, edge_clip.X, edge_clip.Y, edge_clip.Width, edge_clip.Height);
		}

#if OPENTS_GPU_TERRAIN
		if (VisibleSurface != NULL && TacticalRect.Is_Valid() && !Debug_Map) {
			GpuTerrainView view;
			view.TactX = TacticalRect.X;
			view.TactY = TacticalRect.Y;
			view.TactW = TacticalRect.Width;
			view.TactH = TacticalRect.Height;
			view.TacPixelX = TacPixelX;
			view.TacPixelY = TacPixelY;
			view.FrameW = VisibleSurface ? VisibleSurface->Get_Width() : TacticalRect.Width;
			view.FrameH = VisibleSurface ? VisibleSurface->Get_Height() : TacticalRect.Height;
			view.FrameNumber = Frame;
			view.ReplaceEdges = ShroudFX_Replaces_Edges();
			view.FogOfWar = (Scen != NULL && Scen->Special.IsFogOfWar);
			view.ObiWan = (Session.ObiWan != 0);
			// Water treatment (docs/gpu_water_stealth.md section 3): GPU-drawn frames in Modern HD only.
			view.Water = GpuSprite_Skip_Cpu;
			view.WaterClock = Gpu_Water_Clock();
			// Wet pavement (docs/gpu_weather_surfaces.md section 2): zero unless this is such a frame and it is wet.
			GpuSurfaceWeather const surface = Gpu_Surface_Weather();
			view.PaveWet = surface.Wet;
			view.PaveRain = surface.Rain;
			view.UrbanRain = (Scen != NULL && Scen->Theater == THEATER_TOKYO);
			view.SnowCover = surface.Snow;
			// Dew and dust of the atmosphere options on open ground (Modern HD frames, like the pavement's).
			if (view.Water) {
				IonStormClass::Render_Ground_Film(view.FilmDew, view.FilmDust);
			}
			// Layered water, waterfalls, puddles and mist (docs/gpu_water_stealth.md section 3):
			// the director's state as it is now, read-only. The wind (east, north) is the ground
			// direction (east, -north) in screen axes, as the cloud layers take it.
			if (view.Water) {
				/*
				 * The wind the match began with, not the one that blows now: the waves, the grass bands and the mist have their axes
				 * along it, measured from the world's origin. Each degree these turn moves all of it sideways by a sixtieth of the
				 * distance to that origin, which is far away, so a turning wind sweeps the whole sea over the map.
				 */
				float base_east = 1.0f;
				float base_north = 0.0f;
				IonStormClass::Render_Base_Wind(base_east, base_north);
				// Map (east, north) into 2:1 ground-scaled screen axes (gx = east + north, gy = east - north).
				float const bx = base_east + base_north;
				float const by = base_east - base_north;
				float const bl = std::sqrt(bx * bx + by * by);
				view.WindX = (bl > 0.001f) ? bx / bl : 0.70710678f;
				view.WindY = (bl > 0.001f) ? by / bl : 0.70710678f;
				view.SnowTheatre = (Scen != NULL && Scen->Theater == THEATER_SNOW);
				view.ClearGrass = (Scen != NULL && Theater_Traits(Scen->Theater).IsClearGrass);
				view.Night = std::clamp(static_cast<float>(IonStormClass::Render_Night_Level()) / 1024.0f, 0.0f, 1.0f);
				view.Dust = std::clamp(IonStormClass::Render_Dust_Level(), 0.0f, 1.0f);
				float raw_wind = std::clamp(IonStormClass::Render_Wind_Storm(), 0.0f, 1.0f);
				float atmo_wind = 0.0f;
				IonStormClass::Render_Atmosphere_Sea(atmo_wind, view.AtmoRain, view.AtmoDust);
				// The simulated wind never drops to nothing: what the compass calls calm leaves the water calm.
				float const breeze = (static_cast<float>(IonStormClass::Sim_Wind_Speed()) / 1024.0f - GpuWaterLook::WIND_CALM) / (1.0f - GpuWaterLook::WIND_CALM);
				raw_wind = std::max({raw_wind, atmo_wind, IonStormClass::Render_Blizzard_Level(), breeze});
				static float smooth_wind = 0.0f;
				static int smooth_wind_frame = -1;
				if (smooth_wind_frame < 0 || Frame < smooth_wind_frame || Frame - smooth_wind_frame > 120) {
					smooth_wind = raw_wind;
				} else if (Frame > smooth_wind_frame) {
					float const df = static_cast<float>(Frame - smooth_wind_frame);
					smooth_wind += (raw_wind - smooth_wind) * (1.0f - std::exp(-df / 45.0f));
				}
				smooth_wind_frame = Frame;
				view.Wind = std::clamp(smooth_wind, 0.0f, 1.0f);
				view.Storm = IonStormClass::Is_Ion_Storm_Active() || IonStormClass::Render_Blizzard_Level() > 0.25f;
				view.Ion = std::clamp(IonStormClass::Render_Ion_Storm(), 0.0f, 1.0f);
				view.Flash = IonStormClass::Render_Lightning_Flash();
				StormPaletteType storm_palette;
				IonStormClass::Render_Storm_Palette(storm_palette);
				for (int c = 0; c < 3; ++c) {
					view.StormTint[c] = IonStormClass::Render_Is_Storm_Split() ? StormLight::SplitLook::WATER[c] : storm_palette.Sheen[c];
				}
				DaylightLookType hour_look;
				IonStormClass::Render_Daylight_Look(hour_look);
				for (int c = 0; c < 3; ++c) {
					view.SkyRel[c] = hour_look.SkyRel[c];
					view.SunRel[c] = hour_look.SunRel[c];
				}
				view.MoonLight = std::clamp(hour_look.MoonLight, 0.0f, 1.0f);
				WaterGlint::Input glint;
				glint.Hourly = hour_look.Hourly;
				glint.Hour = hour_look.Hour;
				glint.Phase = hour_look.MoonPhase;
				glint.Night = view.Night;
				glint.MoonLight = view.MoonLight;
				glint.LowSun = hour_look.LowSun;
				glint.Weather = hour_look.Cover;
				view.Glint = WaterGlint::Evaluate(glint, GpuWaterLook::MOON_GLINT);
				Camera_Zoom_Shown(view.ShownX, view.ShownY, view.ShownW, view.ShownH);
				view.ShownX -= TacticalRect.X;
				view.ShownY -= TacticalRect.Y;
				view.LowSun = hour_look.Hourly ? std::clamp((hour_look.ShadowStretch - 1.0f) / 0.3f, 0.0f, 1.0f) : 0.0f;
				view.ZPixPerLepton = Gpu_Light_ZPix();
				view.DepthBias = Gpu_Light_Depth_Bias(TacticalRect.Width, TacticalRect.Height);
			}
			{
				// Sun shading: the ground relief takes the sun's direction on the ground (toward the light), only in
				// frames whose sprites take the sun too (they need the light pass).
				GpuSunState sun;
				if (_GpuLights && Gpu_Sun_State(sun)) {
					float const gl = std::sqrt(sun.Ground[0] * sun.Ground[0] + sun.Ground[1] * sun.Ground[1]);
					if (gl > 1.0e-3f) {
						view.Sun = true;
						view.SunX = sun.Ground[0] / gl;
						view.SunY = sun.Ground[1] / gl;
					}
				}
			}
			view.GpuLights = _GpuLights;
			GpuTerrain_Prepare_Tactical(view);
			if (VfxDemo::WaterSim && view.Water) {
				float sea16[16]{};
				GpuTerrain_Sea_Params(sea16);
				DaylightLookType water_hour;
				IonStormClass::Render_Daylight_Look(water_hour);
				float moon_dir[3] = { view.Glint.Path.Dir[0], view.Glint.Path.Dir[1], view.Glint.Path.Dir[2] };
				if (water_hour.Hourly) {
					float const moon_arc = (WaterGlint::Moon_Age(water_hour.Hour, water_hour.MoonPhase) - 6.0f) / WaterGlint::ARC_HOURS;
					WaterGlint::Arc(moon_arc, moon_dir);
				}
				TheaterTraitsType const & tt = Theater_Traits(Scen != NULL ? Scen->Theater : THEATER_TEMPERATE);
				float const flow_clock = float(std::fmod(RenderInterp::Wall_Seconds() * 15.0, double(GpuWaterLook::FLOW_CYCLE)));
				VfxDemo::Prepare_Water_Frame(
					RenderInterp::Game_Seconds(), view.WaterClock, flow_clock,
					view.WindX, view.WindY, view.Wind,
					sea16[1], sea16[0],
					view.PaveWet, view.PaveRain, view.Night, view.Ion, view.Flash, view.LowSun,
					view.SnowTheatre, view.StormTint, view.SkyRel, view.SunRel,
					view.Glint.Sparkle.Dir, moon_dir, view.Glint.MoonStrength, view.Glint.SunUp,
					tt.WaterShallow, tt.WaterDeep, tt.WaterBed,
					float(view.TacPixelX), float(view.TacPixelY), float(view.TactW), float(view.TactH),
					view.DepthBias, view.ZPixPerLepton,
					view.ShownX, view.ShownY, view.ShownW, view.ShownH,
					GpuField::Side, GpuLight_Get_Occluder_Texture(nullptr));
			}

			// GPU world view: where the presenter puts the world target (composite pixels).
			if (GpuTerrain_World_View_Active()) {
				Video_Set_Gpu_World_Rect(TacticalRect.X, TacticalRect.Y, TacticalRect.Width, TacticalRect.Height);
			}
		}

		if (GpuTerrain_Want_Compare(Frame) && _LastTerrainCompareFrame != Frame && TacticalRect.Is_Valid() && AlphaBuffer != NULL && VisibleSurface != NULL) {
			int const cmp_w = VisibleSurface->Get_Width();
			int const cmp_h = VisibleSurface->Get_Height();
			if (!_CmpSurface || _CmpSurface->Get_Width() != cmp_w || _CmpSurface->Get_Height() != cmp_h) {
				_CmpSurface = std::make_unique<BSurface>(cmp_w, cmp_h, 2);
			}
			if (!_CmpDepth || _CmpDepth->Get_Bounds() != TacticalRect) {
				_CmpDepth = std::make_unique<ZBuffer>(TacticalRect);
			}
			_CmpDepth->Fill(0xFFFFu);
			_CmpDepth->Set_Scroll(ZBUFFER_MAX);

			_CmpSurface->Fill_Rect(TacticalRect, TBLACK);
			_CmpSurface->Lock();

			Surface * const orig_logical = LogicalSurface;
			ZBuffer * const orig_depth = DepthBuffer;

			LogicalSurface = _CmpSurface.get();
			DepthBuffer = _CmpDepth.get();

			Draw_Tiles(TacticalRect, TacticalRect);

			_CmpSurface->Unlock();
			LogicalSurface = orig_logical;
			DepthBuffer = orig_depth;

			GpuTerrain_Capture_Cpu_Compare(Frame, *_CmpSurface);
			_LastTerrainCompareFrame = Frame;
		}

		// The sprite compare measures against the finished composite of the same frame.
		if (_LastTerrainCompareFrame == Frame && CompositeSurface != NULL) {
			GpuSprite_Capture_Cpu_Compare(Frame, *CompositeSurface);
		}
#endif
		light_frame_begun = false;
	}

	BEnd(BENCH_TACTICAL);
}




/// <summary>
/// Sets the caption text shown over the tactical view.
/// The text is pulled from the string table, so the caller only has to know which message it
/// wants displayed.
/// </summary>
/// <param name="text_id">The string table identifier of the caption, or -1 to clear it.</param>
void Tactical::Set_Caption_Text(int text_id)
{
	if (text_id == -1) {
		Clear_Caption_Text();
	} else {
		strcpy(ScreenText, Fetch_String(text_id));
	}
}


/// <summary>
/// Clears the caption text shown over the tactical view.
/// </summary>
void Tactical::Clear_Caption_Text(void)
{
	ScreenText[0] = '\0';
}


/// <summary>
/// Draws a line of text across the middle of the tactical view.
/// This routine paints straight onto the composite surface with GDI, so it does nothing
/// unless that surface can hand out a device context. It also stays quiet while the map
/// editor is running.
/// </summary>
/// <param name="text">The text to display. A NULL or empty string draws nothing.</param>
void Tactical::Draw_Screen_Text(char const * text)
{
	if (Debug_Map) {
		return;
	}
	if (text == NULL || !strlen(text)) {
		return;
	}
	if (CompositeSurface->Is_GDI_Backed()) {
		DSurface * surface = (DSurface *)CompositeSurface;
		Rect const rect = Tactical_Screen_Rect();
		HDC hdc = NULL;
		{
			CompositeDirtyKnownLockScope known_lock;
			hdc = surface->GetDC();
		}
		if (hdc != NULL) {
			CompositeDirty_Mark_Surface(surface, Intersect(rect, Rect(rect.X, rect.Y + rect.Height / 2 - 32, rect.Width, 64)));
			HFONT font = CreateFont(28, 20, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, ANSI_CHARSET, OUT_RASTER_PRECIS, CLIP_DEFAULT_PRECIS, PROOF_QUALITY, FF_SWISS | DEFAULT_PITCH, NULL);
			HGDIOBJ h = SelectObject(hdc, font);
			Point2D point = Point2D(rect.Width / 2, rect.Height / 2);
			SetBkMode(hdc, TRANSPARENT);
			SetTextAlign(hdc, TA_CENTER);
			SetTextColor(hdc, RGB(255, 255, 255));
			TextOut(hdc, rect.X + point.X, rect.Y + point.Y, text, strlen(text));
			SelectObject(hdc, h);
			DeleteObject(font);
			surface->ReleaseDC(hdc);
		}
	}
}


/// <summary>
/// Draws the placement cursor for the object waiting to be built.
/// This routine is used while a pending object is being positioned under the mouse. Every
/// cell of its footprint is marked to show whether it will accept the object, and a wall,
/// fence or firestorm post also previews the run it would connect into.
/// </summary>
/// <param name="drawtrans">Should the placement cursor be drawn translucent?</param>
void Tactical::Draw_Placement(bool drawtrans)
{
	Cell start = Cell(0, 0);

	if (Map.PendingObject == NULL) {
		return;
	}

	Point2D mouse;
	if (!Camera_Zoom_Mouse(mouse)) {
		return;
	}

	/*
	 * Work out the footprint to mark. A gate reaches a cell further out on every side
	 * than the cells it actually occupies, so that the player can see what it will join.
	 */
	Cell dims;
	if (Map.PendingObject->Fetch_RTTI() == RTTI_BUILDINGTYPE && ((BuildingTypeClass *)Map.PendingObject)->IsGate) {
		dims = Cell(3, 3);
		start = Cell(-1, -1);
	} else {
		dims = Map.Get_Occupy_Dimensions(Map.CursorSize);
	}

	/*
	 * Mark every cell of the footprint, remembering whether they all accepted the object.
	 */
	bool all_valid = true;
	for (int cx = start.X; cx < dims.X; cx++) {
		for (int cy = start.Y; cy < dims.Y; cy++) {
			Cell cell = Cell(cx, cy) + Map.ZoneCell + Map.ZoneOffset;
			Coord coord = Coord_Whole(Coord(cell));
			Point2D pixel;
			Coord_To_Pixel(coord, pixel);
			pixel.X = ISO_TILE_PIXEL_W / -2 + pixel.X;
			if (Map.In_Radar(cell)) {
				CellClass * cellptr = &Map[cell];
				// Interface (the caller holds the scope): the cell's cursor, raised up to its height.
				Video_Ui_Scope_Rect(TacticalRect.X + pixel.X - 8, TacticalRect.Y + pixel.Y - 120, ISO_TILE_PIXEL_W + 16, ISO_TILE_PIXEL_H + 140);
				all_valid = cellptr->Draw_Placement_Cursor(pixel, TacticalRect, drawtrans) && all_valid;
			}
		}
	}

	RTTIType rtti = Map.PendingObject->Fetch_RTTI();

	/*
	 * The map editor moves the real object under the cursor and draws it there, so that
	 * the designer sees the artwork rather than just the cursor.
	 */
	if (Debug_Map && Map.PendingObjectPtr != NULL) {
		Coord coord = Coord(start + Map.ZoneCell + Map.ZoneOffset, 0);
		if (rtti == RTTI_BUILDINGTYPE) {
			coord = Coord_Whole(coord);
		}
		coord.Z = Map.Get_Height_GL(coord);
		Map.PendingObjectPtr->Set_Coord(coord);
		Point2D pixel;
		Coord_To_Pixel(coord, pixel);
		if (rtti != RTTI_ISOTILETYPE) {
			Map.PendingObjectPtr->Editor_Draw_It(pixel, TacticalRect);
		}
	}

	/*
	 * A wall, a fence or a firestorm post joins up with its neighbours, so the run it
	 * would connect into is previewed as well. Only do so where the object could
	 * actually be placed.
	 */
	// Not while a planned wall run is shown (buildplan.h): the run is what a release will lay.
	if (all_valid && !BuildPlan::Run_Shown() && Map.PendingObjectPtr != NULL && Map.PendingObjectPtr->Fetch_RTTI() == RTTI_BUILDING) {
		BuildingClass * bptr = (BuildingClass *)Map.PendingObjectPtr;
		// The run previews reach a few cells out: name a generous box round the cursor (interface).
		if (bptr->Class->IsLaserFencePost || bptr->Class->IsFirestormWall || (bptr->Class->ToOverlay != NULL && bptr->Class->ToOverlay->IsWall)) {
			Video_Ui_Scope_Rect(mouse.X - 600, mouse.Y - 360, 1200, 720);
		}
		if (bptr->Class->IsLaserFencePost) {
			Draw_Fence_Placement(drawtrans, Cell(start.X, start.Y) + Map.ZoneCell + Map.ZoneOffset);
		} else if (RuleGate::Smart_Walls()) {
			// A click lays one cell and a drag lays more, so no fill run is promised (map.cpp).
		} else if (bptr->Class->IsFirestormWall) {
			Draw_Firestorm_Wall_Placement(drawtrans, Cell(start.X, start.Y) + Map.ZoneCell + Map.ZoneOffset);
		} else if (bptr->Class->ToOverlay != NULL && bptr->Class->ToOverlay->IsWall) {
			Draw_Wall_Placement(drawtrans, Cell(start.X, start.Y) + Map.ZoneCell + Map.ZoneOffset);
		}
	}
}


/// <summary>
/// Draws the placement preview for a laser-fence connecting from the pending fence to any
/// player-owned laser fence posts in the four cardinal directions, up to the fence's range.
/// </summary>
/// <param name="drawtrans">Draw the preview translucent (valid) or opaque (invalid)?</param>
/// <param name="cell">The cell the fence is being placed on.</param>
void Tactical::Draw_Fence_Placement(bool drawtrans, Cell cell)
{
	for (int index = 0; index < FACING_COUNT; index += FACING_COUNT / 4) {
		Cell scan = cell;
		int count = 0;
		int range = ((BuildingClass *)Map.PendingObjectPtr)->Class->ThreatRange >> 8;
		if (range <= 0) {
			continue;
		}

		/*
		 * Walk outward until a building is met, or the run is broken by terrain, a
		 * ramp, impassable ground, or the limit of the fence's reach.
		 */
		FacingType facing = (FacingType)index;
		BuildingClass * building = NULL;
		bool found = false;
		while (true) {
			scan = Adjacent_Cell(scan, facing);
			building = Map[scan].Cell_Building();
			if (building != NULL) {
				found = true;
				break;
			}
			CellClass * cellptr = &Map[scan];
			if (cellptr->Cell_Terrain(false) != NULL) {
				break;
			}
			if (cellptr->Ramp > 0) {
				break;
			}
			if (cellptr->Passability != 0) {
				break;
			}
			if (++count >= range) {
				break;
			}
		}

		/*
		 * Lay the preview shape over every cell of the run that was walked.
		 */
		if (found && building->Class->IsLaserFencePost && building->House->Is_Player_Control() && count > 0) {
			int flags = drawtrans ? (SHAPE_ZERO_ALPHA | SHAPE_WIN_REL | SHAPE_CENTER | SHAPE_TRANSLUCENT75)
								  : (SHAPE_NONZERO_ALPHA | SHAPE_WIN_REL | SHAPE_CENTER | SHAPE_TRANSLUCENT75);
			Cell drawcell = Adjacent_Cell(cell, facing);
			for (int i = count; i > 0; i--) {
				int yoff = -1 - LEVEL_PIXEL_H_1 * Map[drawcell].Height;
				int zoff = -2 - LEVEL_PIXEL_H_1 * Map[drawcell].Height;
				Coord coord = Coord_Whole(Coord(drawcell));
				Point2D pixel;
				Coord_To_Pixel(coord, pixel);
				Point2D point;
				point.X = ISO_TILE_PIXEL_W / -2 + pixel.X + ISO_TILE_PIXEL_W / 2;
				point.Y = pixel.Y + yoff;
				// The cells the stock click would fill are drawn as cursor cells joined to the cursor (buildgrid.h).
				if (!BuildGrid_Footprint_Cell(Map[drawcell], true, drawtrans)) {
					Draw_Shape(*LogicalSurface, *NormalDrawer, (ShapeSet const *)DisplayClass::PlacementShapes, 0, point, TacticalRect, (ShapeFlags_Type)flags, 0, zoff);
				}
				drawcell = Adjacent_Cell(drawcell, facing);
			}
		}
	}
}


/// <summary>
/// Draws the placement preview for a firestorm wall connecting from the pending wall to any
/// player-owned firestorm wall in the four cardinal directions, up to the wall's range.
/// </summary>
/// <param name="drawtrans">Draw the preview translucent (valid) or opaque (invalid)?</param>
/// <param name="cell">The cell the wall is being placed on.</param>
void Tactical::Draw_Firestorm_Wall_Placement(bool drawtrans, Cell cell)
{
	for (int index = 0; index < FACING_COUNT; index += FACING_COUNT / 4) {
		Cell scan = cell;
		int count = 0;
		BuildingTypeClass * cls = ((BuildingClass *)Map.PendingObjectPtr)->Class;
		int range = cls->ThreatRange >> 8;
		if (range <= 0) {
			continue;
		}

		/*
		 * Walk outward until a matching wall is met, or the run is broken by a cell
		 * that could not be built on, or the limit of the wall's reach.
		 */
		FacingType facing = (FacingType)index;
		bool found = false;
		while (true) {
			scan = Adjacent_Cell(scan, facing);
			BuildingClass * building = Map[scan].Cell_Building();
			if (building != NULL && building->Class->IsFirestormWall && building->House->Is_Player_Control()) {
				found = true;
				break;
			}
			if (Map[scan].Is_Clear_To_Build(cls->Speed, cls, PlayerPtr)) {
				if (++count < range) {
					continue;
				}
			}
			break;
		}

		/*
		 * Lay the preview shape over every cell of the run that was walked.
		 */
		if (found && count > 0) {
			int flags = drawtrans ? (SHAPE_ZERO_ALPHA | SHAPE_WIN_REL | SHAPE_CENTER | SHAPE_TRANSLUCENT75)
								  : (SHAPE_NONZERO_ALPHA | SHAPE_WIN_REL | SHAPE_CENTER | SHAPE_TRANSLUCENT75);
			Cell drawcell = Adjacent_Cell(cell, facing);
			for (int i = count; i > 0; i--) {
				int yoff = -1 - LEVEL_PIXEL_H_1 * Map[drawcell].Height;
				int zoff = -2 - LEVEL_PIXEL_H_1 * Map[drawcell].Height;
				Coord coord = Coord_Whole(Coord(drawcell));
				Point2D pixel;
				Coord_To_Pixel(coord, pixel);
				Point2D point;
				point.X = ISO_TILE_PIXEL_W / -2 + pixel.X + ISO_TILE_PIXEL_W / 2;
				point.Y = pixel.Y + yoff;
				// The cells the stock click would fill are drawn as cursor cells joined to the cursor (buildgrid.h).
				if (!BuildGrid_Footprint_Cell(Map[drawcell], true, drawtrans)) {
					Draw_Shape(*LogicalSurface, *NormalDrawer, (ShapeSet const *)DisplayClass::PlacementShapes, 0, point, TacticalRect, (ShapeFlags_Type)flags, 0, zoff);
				}
				drawcell = Adjacent_Cell(drawcell, facing);
			}
		}
	}
}

/// <summary>
/// Draws the placement preview for a wall connecting from the pending wall to any player-owned
/// matching wall overlay in the four cardinal directions, up to the wall's range.
/// </summary>
/// <param name="drawtrans">Draw the preview translucent (valid) or opaque (invalid)?</param>
/// <param name="cell">The cell the wall is being placed on.</param>
void Tactical::Draw_Wall_Placement(bool drawtrans, Cell cell)
{
	OverlayTypeClass const * to_overlay = ((BuildingClass *)Map.PendingObjectPtr)->Class->ToOverlay;
	if (to_overlay == NULL) {
		return;
	}

	for (int index = 0; index < FACING_COUNT; index += FACING_COUNT / 4) {
		Cell scan = cell;
		int count = 0;
		BuildingTypeClass * cls = ((BuildingClass *)Map.PendingObjectPtr)->Class;
		int range = cls->ThreatRange >> 8;
		if (range <= 0) {
			continue;
		}

		/*
		 * Walk outward until a matching wall overlay is met, or the run is broken by a
		 * cell that could not be built on, or the limit of the wall's reach.
		 */
		FacingType facing = (FacingType)index;
		bool found = false;
		while (true) {
			scan = Adjacent_Cell(scan, facing);
			CellClass * cellptr = &Map[scan];
			if (cellptr->Overlay != OVERLAY_NONE && to_overlay->HeapID == cellptr->Overlay && PlayerPtr->HeapID == Map[scan].Owner) {
				found = true;
				break;
			}
			if (Map[scan].Is_Clear_To_Build(cls->Speed, cls, PlayerPtr)) {
				if (++count < range) {
					continue;
				}
			}
			break;
		}

		/*
		 * Lay the preview shape over every cell of the run that was walked.
		 */
		if (found && count > 0) {
			int flags = drawtrans ? (SHAPE_ZERO_ALPHA | SHAPE_WIN_REL | SHAPE_CENTER | SHAPE_TRANSLUCENT75)
								  : (SHAPE_NONZERO_ALPHA | SHAPE_WIN_REL | SHAPE_CENTER | SHAPE_TRANSLUCENT75);
			Cell drawcell = Adjacent_Cell(cell, facing);
			for (int i = count; i > 0; i--) {
				int yoff = -1 - LEVEL_PIXEL_H_1 * Map[drawcell].Height;
				int zoff = -2 - LEVEL_PIXEL_H_1 * Map[drawcell].Height;
				Coord coord = Coord_Whole(Coord(drawcell));
				Point2D pixel;
				Coord_To_Pixel(coord, pixel);
				Point2D point;
				point.X = ISO_TILE_PIXEL_W / -2 + pixel.X + ISO_TILE_PIXEL_W / 2;
				point.Y = pixel.Y + yoff;
				// The cells the stock click would fill are drawn as cursor cells joined to the cursor (buildgrid.h).
				if (!BuildGrid_Footprint_Cell(Map[drawcell], true, drawtrans)) {
					Draw_Shape(*LogicalSurface, *NormalDrawer, (ShapeSet const *)DisplayClass::PlacementShapes, 0, point, TacticalRect, (ShapeFlags_Type)flags, 0, zoff);
				}
				drawcell = Adjacent_Cell(drawcell, facing);
			}
		}
	}
}


/// <summary>
/// Copies the cached terrain surface onto the logical surface.
/// This routine is used by the render passes to lay down the terrain that was drawn into the
/// tile cache, before the dynamic objects are composited over the top of it.
/// </summary>
/// <returns>bool; Was the terrain copied across?</returns>
bool Tactical::Blit_Tiles(void)
{
	return(LogicalSurface->Blit_From(TacticalRect, *TileSurface, TacticalRect));
}


/// <summary>
/// Sets the dimensions of the tactical view.
/// This routine is called whenever the screen layout changes -- the sidebar sliding out, for
/// example. The tactical position is reapplied so that the new dimensions cannot leave the
/// view sitting off the edge of the map.
/// </summary>
/// <param name="dimensions">The new rectangle the tactical view occupies.</param>
void Tactical::Set_View_Dimensions(Rect const & dimensions)
{
	TacticalDimensions = dimensions;

	/*
	**	Adjust the tactical cell if it is now in an invalid position
	**	because of the changed dimensions.
	*/
	Set_Tactical_Position(DesiredTacticalCoord);
}


/// <summary>
/// Sets the position of the tactical view.
/// The position is first kept on the map, then the list of visible cells is brought up to
/// date and the view is flagged for a redraw.
/// </summary>
/// <param name="point">The desired view position, in absolute pixels.</param>
void Tactical::Set_Tactical_Position(Point2D const & point)
{
	Point2D clamped = Clamp_Pixel_To_Tactical(point);
	int const ref_w = std::max(Tactical_Screen_Rect().Width, std::max(TacticalDimensions.Width, 1));
	int const ref_h = std::max(Tactical_Screen_Rect().Height, std::max(TacticalDimensions.Height, 1));
	if (std::abs(clamped.X - TacticalCoord.X) >= (ref_w * 85) / 100
		|| std::abs(clamped.Y - TacticalCoord.Y) >= (ref_h * 85) / 100) {
		StreamSched::Global().Notify_Camera_Jump();
	}
	TacticalCoord = clamped;
	DesiredTacticalCoord = clamped;
	Update_Visible_Cells();
	IsToRedraw = true;
}


/// <summary>
/// Sets the tactical view position from a world coordinate.
/// This routine converts the coordinate into an absolute pixel position and hands it to the
/// pixel form, so the view is clamped and refreshed in the usual way.
/// </summary>
/// <param name="coord">The world coordinate to move the view to.</param>
void Tactical::Set_Tactical_Position(Coord const & coord)
{
	Point2D pixel = Coord_To_Pixel_Absolute(coord);

	pixel -= Point2D(TacPixelX, TacPixelY);
	pixel += Point2D(TacPixelX, TacPixelY);

	Set_Tactical_Position(pixel);
}


/// <summary>
/// Fetches the current position of the tactical view.
/// </summary>
/// <returns>Returns with the absolute pixel position the view is showing.</returns>
Point2D Tactical::Get_Tactical_Position(void)
{
	return(TacticalCoord);
}


/// <summary>
/// Fetches the tactical view position relative to the visible view.
/// </summary>
/// <returns>Returns with the view position with the tactical pixel origin removed.</returns>
Point2D Tactical::Get_Relative_Tactical_Position(void)
{
	Point2D tac_offset = Point2D(TacPixelX, TacPixelY);
	return(TacticalCoord - tac_offset);
}


/// <summary>
/// Rotates a rectangular world position onto the isometric screen axes.
/// This is the forward half of the tactical map's coordinate pipeline. No scaling and no view
/// offset are applied, so the result comes back in whatever units it was given.
/// </summary>
void Tactical::Rectangular_To_Isometric(int xin, int yin, int & xout, int & yout)
{
	xout = xin * ISO_TILE_PIXEL_W / 2;
	yout = xin * ISO_TILE_PIXEL_H / 2;
	xout += yin * ISO_TILE_PIXEL_W / -2;
	yout += yin * ISO_TILE_PIXEL_H / 2;
}


/*
 * Inverse of Rectangular_To_Isometric: given (xin,yin) in screen-pixel units, outputs
 * world-space rectangular coordinates, biased by -/+65536.
 */

/// <summary>
/// Converts an isometric screen position back onto the rectangular world axes.
/// This is the reverse of Rectangular_To_Isometric and is the integer counterpart of the
/// matrix-based Pixel_To_Lepton.
/// </summary>
void Tactical::Isometric_To_Rectangular(int xin, int yin, int & xout, int & yout)
{
	xout = ((ISO_TILE_PIXEL_W / 2) * yin + (ISO_TILE_PIXEL_H / 2) * xin) / 576 - 65536;
	yout = ((ISO_TILE_PIXEL_W / 2) * yin - (ISO_TILE_PIXEL_H / 2) * xin) / 576 + 65536;
}


/// <summary>
/// Converts an isometric position into rectangular world coordinates.
/// This routine works the same way as Isometric_To_Rectangular, except that the incoming
/// position is scaled up from cells to leptons before the conversion is applied.
/// </summary>
void Tactical::Cell_To_Rectangular(int xin, int yin, int & xout, int & yout)
{
	int xsh = xin << 8;
	int ysh = yin << 8;
	int y = ((ISO_TILE_PIXEL_W / 2) * ysh - (ISO_TILE_PIXEL_H / 2) * xsh) / 576 + 65536;
	int x = ((ISO_TILE_PIXEL_W / 2) * ysh + (ISO_TILE_PIXEL_H / 2) * xsh) / 576 - 65536;
	xout = x;
	yout = y;
}


/// <summary>
/// Converts a rectangular world position into isometric coordinates measured in cells.
/// This routine rotates onto the isometric axes the way Rectangular_To_Isometric does, then
/// reduces the result from leptons to cells and shifts it clear of the map origin.
/// </summary>
void Tactical::Lepton_To_Map_Pixel(int xin, int yin, int & xout, int & yout)
{
	Rectangular_To_Isometric(xin, yin, xout, yout);

	xout = xout / CELL_LEPTON_W;
	yout = yout / CELL_LEPTON_H;

	xout += (ISO_TILE_PIXEL_W / 2) * MAP_CELL_H;
}


/// <summary>
/// Converts a screen position into rectangular world coordinates about the map center.
/// This routine performs the plain inverse conversion and then removes the map-center bias
/// that conversion carries, leaving coordinates measured from the middle of the map.
/// </summary>
void Tactical::Cell_To_Rectangular_Centered(int xin, int yin, int & xout, int & yout)
{
	static int xoff = -1;
	static int yoff = -1;

	int x, y;
	Cell_To_Rectangular(xin, yin, x, y);

	if (xoff == -1 && yoff == -1) {
		xoff = -65536;
		yoff = 65536;
	}

	x -= xoff;
	y -= yoff;

	xout = x;
	yout = y;
}


/// <summary>
/// Resolves a world Coord to the map cell whose rendered footprint contains it, accounting for
/// terrain height (and bridges). Walks back along the isometric axis from a point below the cell,
/// comparing height-adjusted projections, until one lands on or before the source cell. This is
/// the height-aware coord->cell used for picking; it is not the trivial Coord::As_Cell.
/// </summary>
/// <param name="coord">World coordinate in leptons.</param>
/// <returns>The cell visually under the coord; the source cell if none is found.</returns>
Cell Tactical::Coord_To_Cell(Coord const & coord)
{
	Cell cell = coord;
	Coord center = cell.As_Coord();

	bool isbridge = Map[cell].IsBridgeSurface;
	int baseheight = Map[cell].Height;

	Coord scan = center;
	scan.X += CELL_LEPTON_W * 6;
	scan.Y += CELL_LEPTON_H * 6;
	scan.Z = 0;

	Cell scancell = cell;
	while (true) {
		scan -= Coord(8, 8, 0);
		scancell = scan;

		CellClass *cellptr = &Map[scancell];
		int heightdiff = cellptr->Height - baseheight;
		if (isbridge && cellptr->IsUnderBridge && !cellptr->Is_Overlay_Elevated_Rail()) {
			heightdiff += cellptr->Bridge_Height_Levels();
		}

		Cell projected = Coord(scan - Coord(heightdiff * (CELL_LEPTON_H / 2), heightdiff * (CELL_LEPTON_H / 2)));
		if (projected.X <= cell.X && projected.Y <= cell.Y) {
			return(scancell);
		}
		if (scancell == cell) {
			return(cell);
		}
	}
}


/// <summary>
/// Converts a screen pixel to the map cell the player perceives under it, accounting for terrain
/// height and bridges. Projects the pixel back to a base cell, then walks down the iso axis until
/// a cell's height-adjusted footprint reaches the pixel; bridge cells nudge the result to the
/// adjacent cell that the bridge surface visually belongs to.
/// </summary>
/// <param name="pixel">Screen pixel (relative to the tactical view).</param>
/// <returns>The apparent cell under the pixel.</returns>
Cell Tactical::Pixel_To_Cell(Point2D const & pixel)
{
	Point2D lepton = Pixel_To_Lepton(Point2D(TacPixelX + pixel.X - TacticalRect.X, pixel.Y + TacPixelY - TacticalRect.Y));

	Coord frac = Coord_Fraction(Coord(lepton.X, lepton.Y, 0));
	Cell fallback(lepton.X / CELL_LEPTON, lepton.Y / CELL_LEPTON);

	int count = 0;

	/*
	 * This result is never used.
	 */
	Point2D abspixel = Coord_To_Pixel_Absolute(frac);

	int y = pixel.Y - TacticalRect.Y;
	int x = pixel.X - TacticalRect.X;

	int span = 12 * (ISO_TILE_PIXEL_H / 2);
	int scany = span + y;

	while (count < span) {
		abspixel.X = x + TacPixelX;
		abspixel.Y = scany + TacPixelY;

		Point2D scanlepton = Pixel_To_Lepton(abspixel);
		Cell cell(scanlepton.X / CELL_LEPTON, scanlepton.Y / CELL_LEPTON);

		CellClass * cellptr = &Map[cell];
		int celly = scany - cellptr->Height * (ISO_TILE_PIXEL_H / 2);

		if (cellptr->IsUnderBridge && !cellptr->Is_Overlay_Elevated_Rail()) {
			CellClass & east = cellptr->Adjacent_Cell(FACING_E);
			CellClass & south = cellptr->Adjacent_Cell(FACING_S);

			bool bridge1 = cellptr->IsBridgeEastWest && !cellptr->Adjacent_Cell(FACING_N).IsUnderBridge;
			bool bridge2 = !cellptr->IsBridgeEastWest && !cellptr->Adjacent_Cell(FACING_W).IsUnderBridge;
			bool bridge3 = cellptr->IsBridgeEastWest && !south.IsUnderBridge;
			bool bridge4 = !cellptr->IsBridgeEastWest && !east.IsUnderBridge;
			bool bridge5 = cellptr->IsBridgeEastWest && abs(cellptr->Height - east.Height) <= 1 && !east.IsUnderBridge;
			bool bridge6 = !cellptr->IsBridgeEastWest && abs(cellptr->Height - south.Height) <= 1 && !south.IsUnderBridge;

			Coord topcoord = Coord_Whole(Coord(cellptr->CellID, 0));
			Point2D top;
			Coord_To_Pixel(topcoord, top);
			int topy = ISO_TILE_PIXEL_H * cellptr->Height / -2 + top.Y;

			if (topy <= y) {
				if (bridge3 || bridge6) {
					return(Cell(cell.X, cell.Y + 1));
				}
				if (bridge4 || bridge5) {
					return(Cell(cell.X + 1, cell.Y));
				}
			}

			if (bridge1 || bridge2) {
				int dx = x - top.X;
				int dy = y - topy;
				if ((bridge1 && dy - dx / 2 > ISO_TILE_PIXEL_H / 2) ||
					(bridge2 && dx / 2 + dy > ISO_TILE_PIXEL_H / 2)) {
					celly -= (cellptr->IsUnderBridge ? BRIDGE_CELL_HEIGHT * (ISO_TILE_PIXEL_H / 2) : 0);
				}
			} else {
				celly -= (cellptr->IsUnderBridge ? BRIDGE_CELL_HEIGHT * (ISO_TILE_PIXEL_H / 2) : 0);
			}
		}

		if (celly <= y) {
			return(cell);
		}

		scany--;
		count++;
	}

	return(fallback);
}


/// <summary>
/// Fetches the ground height at the given world coordinate.
/// The height is asked of the cell the coordinate falls in, so any ramp or bridge at that
/// spot is taken into account.
/// </summary>
/// <returns>Returns with the height of the ground beneath the coordinate.</returns>
int Tactical::Get_Cell_Height(Coord const & coord)
{
	CellClass *cellptr = &Map[coord];
	return(cellptr->Get_Height(coord));
}


/// <summary>
/// Fetches the ramp type of the cell the coordinate falls in.
/// </summary>
/// <returns>Returns with the ramp index of the cell.</returns>
int Tactical::Get_Cell_Ramp(Coord const & coord)
{
	return(Map[coord].Ramp);
}


/// <summary>
/// Adds a shadow control to the tactical map.
/// The control supplied is copied onto the heap, so the caller's object does not have to
/// outlive the call.
/// </summary>
/// <param name="control">The shadow control to copy and add.</param>
void Tactical::Add_Shadow_Control(ShadowControlClass control)
{
	ShadowControlClass *ctrl = new ShadowControlClass(control);
	ShadowControls.Add(ctrl);
}


/// <summary>
/// Finds the bridge deck cell that covers the given cell.
/// This routine is used when something sits underneath a bridge and the caller needs the deck
/// cell that owns the span above it. Both east-west and north-south bridges are considered.
/// </summary>
/// <param name="cell">The cell to find the covering bridge deck for.</param>
/// <returns>Returns with a pointer to the owning bridge deck cell. Otherwise, NULL is
/// returned.</returns>
CellClass * Tactical::Find_Bridge_Owner_Cell(Cell const & cell)
{
	CellClass * cellptr;
	Cell scan;
	int i;

	/*
	 * Scan south along the two columns an east-west span could reach this cell from.
	 */
	scan = cell + Cell(2, 0);
	for (i = 0; i < 5; ++i) {
		cellptr = &Map[scan];
		if (cellptr->IsBridgeDeck && cellptr->Overlay && cellptr->IsBridgeEastWest) {
			return(cellptr);
		}
		scan.Y++;
	}

	scan = cell + Cell(1, 0);
	for (i = 0; i < 5; ++i) {
		cellptr = &Map[scan];
		if (cellptr->IsBridgeDeck && cellptr->Overlay && cellptr->IsBridgeEastWest) {
			return(cellptr);
		}
		scan.Y++;
	}

	/*
	 * Then scan east along the two rows a north-south span could reach it from.
	 */
	scan = cell + Cell(0, 2);
	for (i = 0; i < 5; ++i) {
		cellptr = &Map[scan];
		if (cellptr->IsBridgeDeck && cellptr->Overlay && !cellptr->IsBridgeEastWest) {
			return(cellptr);
		}
		scan.X++;
	}

	scan = cell + Cell(0, 1);
	for (i = 0; i < 5; ++i) {
		cellptr = &Map[scan];
		if (cellptr->IsBridgeDeck && cellptr->Overlay && !cellptr->IsBridgeEastWest) {
			return(cellptr);
		}
		scan.X++;
	}

	return(NULL);
}


// Raised ground on the top rows of the playable map is drawn whole in the GPU world view with the soft shroud (as gputerrain.cpp), so its overlays are too.
static bool Raised_Top_Overlay_Cell(Cell const & cell)
{
	return(GpuTerrain_World_View_Active() && ShroudFX_Replaces_Edges() && ShroudFX_Raised_Top_Cell(cell));
}


/// <summary>
/// Draws the cell overlays that fall within the given region of the view.
/// This routine is called by Render_Overlays for each part of the tactical view that needs
/// refreshing. The overlay graphics are laid down first and their cast shadows afterwards.
/// </summary>
/// <param name="area">The region of the tactical view to draw the overlays within.</param>
void Tactical::Draw_Overlays(Rect const & area)
{
	Coord lepton = Coord(Pixel_To_Lepton(Point2D(TacPixelX, TacPixelY) + area.Top_Left() - TacticalRect.Top_Left()), 0);
	// The view may start left of or above cell 0 (a map smaller than the view), where Coord::As_Cell rounds towards 0.
	Cell origin(MapBounds::Cell_Of(lepton.X, CELL_LEPTON_W), MapBounds::Cell_Of(lepton.Y, CELL_LEPTON_H));

	// Crystals and walls reach some way above the ground they stand on; suspension towers reach 178 rows and mirror 191 rows down.
	bool const has_susp = Suspension::Has_Any();
	int const rise_px = has_susp ? std::max(Cover_Rise(), SuspensionMath::TOP_ROWS) : Cover_Rise();
	int const walk_left = has_susp ? SuspensionMath::WALK_LEFT : 0;
	int const walk_up = has_susp ? SuspensionMath::WALK_UP : 0;
	int ycount = MapBounds::Walk_Rows(area.Height, rise_px + 3 * ISO_TILE_PIXEL_H) + 2 * walk_up;
	int xcount = area.Width / ISO_TILE_PIXEL_W + 16 + walk_left;

	Rect cliprect = Intersect(TacticalRect, area);
	Cell base(origin.X - 6 - walk_left - walk_up, origin.Y - 6 + walk_left - walk_up);
	auto const overlay_cell_visible = [&](Cell const & cell) {
		if (IsSnapshotPlayAreaOnly) {
			return(Map.In_Local_Radar(cell, false));
		}
		return(Map.In_Local_Radar(cell, true) || Raised_Top_Overlay_Cell(cell) || EdgeScenery::Shows(cell));
	};

	if (area == TacticalRect) {
		Bridge3D::Draw_Supports(cliprect, overlay_cell_visible);
		NarrowBridge3D::Draw_Supports(cliprect, overlay_cell_visible);
		Tunnel3D::Draw(cliprect, overlay_cell_visible);
		Cliff3D::Draw(cliprect, overlay_cell_visible);
	}

	if (RenderPrep::Walks_Shared()) {
		// One walk finds the overlay cells of the band; compute each cell's screen pixel once and reuse
		// across both overlay and shadow passes.
		struct OverlayDrawEntry {
			CellClass * CellPtr;
			Point2D Pixel;
			bool InInterior;
		};
		static std::vector<OverlayDrawEntry> found;
		found.clear();
		bool const full_gpu_view = GpuSprite_Skip_Cpu && (area == TacticalRect);
		int const int_l = cliprect.X + 64;
		int const int_r = cliprect.X + cliprect.Width - 64;
		int const int_t = cliprect.Y + 96;
		int const int_b = cliprect.Y + cliprect.Height - 64;
		auto const push_found = [&](Cell const & cell) {
			CellClass * cellptr = &Map[cell];
			Point2D pixel;
			Coord_To_Pixel(Coord_Whole(cell), pixel);
			pixel.X += ISO_TILE_PIXEL_W / -2;
			bool in_interior = false;
			if (full_gpu_view && cellptr->Overlay != OVERLAY_NONE) {
				int const cx = pixel.X + ISO_TILE_PIXEL_W / 2;
				int const cy = pixel.Y + TacticalRect.Y - LEVEL_PIXEL_H_1 * cellptr->Height + ISO_TILE_PIXEL_H / 2;
				if (!cellptr->IsBridgeDeck) {
					if (cx < cliprect.X - 256 || cx > cliprect.X + cliprect.Width + 256
						|| cy < cliprect.Y - 256 || cy > cliprect.Y + cliprect.Height + 256) {
						return;
					}
				}
				in_interior = (cx >= int_l && cx <= int_r && cy >= int_t && cy <= int_b);
			}
			found.push_back(OverlayDrawEntry{ cellptr, pixel, in_interior });
		};
		int const parts = RenderPrep::Scan_Jobs() ? RenderJobs::Parts_For(ycount, 16) : 1;
		if (parts > 1) {
			static std::vector<Cell> maybe;
			Find_Band_Cells(base, xcount, ycount, true, parts, [](Cell const & cell) {
				return(!Map.Is_Valid(cell) || Map[cell].Overlay != OVERLAY_NONE || Map[cell].WasUnderBridge);
			}, maybe);
			for (Cell const & cell : maybe) {
				if ((Map[cell].Overlay != OVERLAY_NONE || Map[cell].Has_Span_Wreck()) && overlay_cell_visible(cell)) {
					push_found(cell);
				}
			}
		} else {
			for (int iy = ycount - 1; iy >= 0; iy--) {
				Cell cell = base + Cell(iy / 2, (iy + 1) / 2);
				for (int ix = xcount; ix > 0; ix--) {
					if ((Map[cell].Overlay != OVERLAY_NONE || Map[cell].Has_Span_Wreck()) && overlay_cell_visible(cell)) {
						push_found(cell);
					}
					cell += Cell(1, -1);
				}
			}
		}
		for (OverlayDrawEntry const & entry : found) {
			CellClass * cellptr = entry.CellPtr;
			if (entry.InInterior || Intersect(cliprect, cellptr->Overlay_Render_Rect()).Is_Valid()) {
				if (cellptr->Overlay != OVERLAY_NONE) {
					cellptr->Draw_Overlay(entry.Pixel, cliprect);
				} else {
					cellptr->Draw_Span_Wreck(entry.Pixel, cliprect);
				}
			}
		}
		bool const sun_shadow_casts = GpuTerrain_Sun_Shadow_Casts();
		for (OverlayDrawEntry const & entry : found) {
			CellClass * cellptr = entry.CellPtr;
			OverlayType const ov = cellptr->Overlay;
			if (ov == OVERLAY_NONE || ov == OVERLAY_VEINHOLE || ov == OVERLAY_VEINHOLE_DUMMY) {
				continue;
			}
			if (cellptr->IsBridgeDeck && (Overlay_Is_Truss(ov) || (sun_shadow_casts && Overlay_Is_High_Deck(ov)))) {
				continue;
			}
			if (entry.InInterior || Intersect(cliprect, cellptr->Overlay_Shadow_Render_Rect()).Is_Valid()) {
				cellptr->Draw_Overlay_Shadow(entry.Pixel, cliprect);
			}
		}
		return;
	}

	/*
	 * The overlay graphics first...
	 */
	int ix, iy;
	for (iy = ycount - 1; iy >= 0; iy--) {
		Cell step(iy / 2, (iy + 1) / 2);
		Cell cell = base + step;

		for (ix = xcount; ix > 0; ix--) {
			if (overlay_cell_visible(cell)) {
				CellClass * cellptr = &Map[cell];
				if (cellptr->Overlay != OVERLAY_NONE) {
					Rect render = cellptr->Overlay_Render_Rect();
					if (Intersect(cliprect, render).Is_Valid()) {
						Point2D pixel;
						Coord_To_Pixel(Coord_Whole(cell), pixel);
						pixel.X += ISO_TILE_PIXEL_W / -2;
						cellptr->Draw_Overlay(pixel, cliprect);
					}
				} else if (cellptr->Has_Span_Wreck() && Intersect(cliprect, cellptr->Overlay_Render_Rect()).Is_Valid()) {
					Point2D pixel;
					Coord_To_Pixel(Coord_Whole(cell), pixel);
					pixel.X += ISO_TILE_PIXEL_W / -2;
					cellptr->Draw_Span_Wreck(pixel, cliprect);
				}
			}
			cell += Cell(1, -1);
		}
	}

	/*
	 * ...and the shadows they cast over the same band afterwards.
	 */
	bool const sun_shadow_casts = GpuTerrain_Sun_Shadow_Casts();
	for (iy = ycount - 1; iy >= 0; iy--) {
		Cell step(iy / 2, (iy + 1) / 2);
		Cell cell = base + step;

		for (ix = xcount; ix > 0; ix--) {
			if (overlay_cell_visible(cell)) {
				CellClass * cellptr = &Map[cell];
				OverlayType const ov = cellptr->Overlay;
				if (ov != OVERLAY_NONE && ov != OVERLAY_VEINHOLE && ov != OVERLAY_VEINHOLE_DUMMY
					&& !(cellptr->IsBridgeDeck && (Overlay_Is_Truss(ov) || (sun_shadow_casts && Overlay_Is_High_Deck(ov))))) {
					Rect shadow = cellptr->Overlay_Shadow_Render_Rect();
					if (Intersect(cliprect, shadow).Is_Valid()) {
						Point2D pixel;
						Coord_To_Pixel(Coord_Whole(cell), pixel);
						pixel.X += ISO_TILE_PIXEL_W / -2;
						cellptr->Draw_Overlay_Shadow(pixel, cliprect);
					}
				}
			}
			cell += Cell(1, -1);
		}
	}
}


/// <summary>
/// Returns the cells that Draw_Shroud visits for the given region of the tactical view.
/// </summary>
ShroudSync::Band Tactical::Shroud_Band(Rect const & area)
{
	Coord lepton = Coord(Pixel_To_Lepton(Point2D(TacPixelX, TacPixelY) + area.Top_Left() - TacticalRect.Top_Left()), 0);
	Cell origin = lepton.As_Cell();

	ShroudSync::Band band;
	band.BaseX = origin.X - 6;
	band.BaseY = origin.Y - 6;
	band.XCount = area.Width / ISO_TILE_PIXEL_W + 16;
	band.YCount = MapBounds::Walk_Rows(area.Height, Cover_Rise());
	return(band);
}


/// <summary>
/// Draws the shroud and fog for the iso tiles whose visual footprint falls within the given
/// clip rectangle. The rectangle origin is projected back into cell space to find the start
/// cell, then the resulting diagonal band of cells is scanned and each cell that is in the
/// radar window and clips against the tactical rectangle has its shroud and fog drawn. Finishes
/// by drawing all alpha shapes within the clip rectangle.
/// </summary>
/// <param name="area">The region of the tactical view to draw the shroud and fog within.</param>
/// <param name="alpha_is_neutral">The alpha buffer is known to hold 127 everywhere and the
/// shroud art passed Shroud_Tiles_Are_Disjoint, so the per-cell alpha clear can be skipped.</param>
void Tactical::Draw_Shroud(Rect const & area, bool alpha_is_neutral)
{
	FrameProf::Mark prof_cells;	// The cell walk alone; the alpha shapes below are S_Shroud_Alpha.
	ShroudSync::Band const band = Shroud_Band(area);

	int ycount = band.YCount;
	int xcount = band.XCount;

	Cell base(band.BaseX, band.BaseY);

	/*
	 * Phase 1 (S4): the clip rectangle does not depend on the cell, so it is worked out once.
	 */
	Rect const hoisted_drawrect = Intersect(TacticalRect, area);

	if (MainWindow != NULL) {
		int ix, iy;
		for (iy = 0; iy < ycount; iy++) {
			Cell step(iy / 2, (iy + 1) / 2);
			Cell cell = base + step;

			for (ix = xcount; ix > 0; ix--) {
				if (Map.In_Radar(cell)) {
					CellClass * cellptr = &Map[cell];

					Coord coord = Coord_Whole(Coord(cell));
					Point2D pixel;
					Coord_To_Pixel(coord, pixel);
					pixel.X += ISO_TILE_PIXEL_W / -2;

					Rect ground(pixel.X, TacticalRect.Y + pixel.Y, ISO_TILE_PIXEL_W, ISO_TILE_PIXEL_H);
					Rect cover = Union(ground, cellptr->Cell_Render_Rect());
					Rect drawrect = Phase1_Optimisations ? hoisted_drawrect : Intersect(TacticalRect, area);

					if (drawrect.Is_Valid() && Intersect(cover, area).Is_Valid()) {
						cellptr->Draw_Shroud_And_Fog(pixel + TacticalRect.Top_Left(), drawrect, alpha_is_neutral);
					}
				}
				cell += Cell(1, -1);
			}
		}
	}

	prof_cells.Stop(FrameProf::S_Shroud_Cells);
	AlphaShapeClass::Draw_All(area);
}


/// <summary>
/// Brings ShadowFrame and FogFrame up to date for the cells in the view, for frames where the
/// shroud shapes are drawn by the GPU and the alpha buffer needs no clearing. Cells are
/// rewritten only after a flag changed or the view moved; the result is what the full cell
/// walk of Draw_Shroud leaves behind. The alpha shapes are drawn as Draw_Shroud does.
/// </summary>
/// <param name=area>The region of the tactical view to cover.</param>
void Tactical::Sync_Shroud_Frames(Rect const & area)
{
	ShroudSync::Tracker & tracker = ShroudSync::Get();
	ShroudSync::View const view = {
		TacPixelX, TacPixelY, area.X, area.Y, area.Width, area.Height,
		Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height, Map.PlayRect.Width, TacticalRect.Y
	};
	ShroudSync::Band const band = Shroud_Band(area);

	ShroudSync::Plan const plan = tracker.Plan_For(view);
	if (plan == ShroudSync::Plan::Full) {
		// Every cell of the band: to ask of each whether it is in view costs more than its frames do.
		if (MainWindow != NULL) {
			FrameProf::Mark prof_cells;
			static std::vector<Cell> rest;
			Find_Row_Cells(band.YCount, RenderJobs::Parts_For(band.YCount, 8), [&](int iy, std::vector<Cell> & list) {
				Cell cell(band.BaseX + iy / 2, band.BaseY + (iy + 1) / 2);
				for (int ix = band.XCount; ix > 0; ix--) {
					if (Map.In_Radar(cell)) {
						bool const inside = Map.In_Radar(cell + Cell(-1, -1)) && Map.In_Radar(cell + Cell(1, 1))
							&& Map.In_Radar(cell + Cell(1, -1)) && Map.In_Radar(cell + Cell(-1, 1));
						if (inside) {
							Map[cell].Sync_Shroud_Frames();		// Its own two bytes, from the flags of the cells round it.
						} else {
							list.push_back(cell);
						}
					}
					cell += Cell(1, -1);
				}
			}, rest);
			for (Cell const & cell : rest) {
				Map[cell].Sync_Shroud_Frames();
			}
			prof_cells.Stop(FrameProf::S_Shroud_Cells);
		}
		tracker.Done(view, band);
		AlphaShapeClass::Draw_All(area);
		return;
	}

	if (plan != ShroudSync::Plan::Skip && MainWindow != NULL) {
		FrameProf::Mark prof_cells;
		Rect const clip = Intersect(TacticalRect, area);
		if (clip.Is_Valid()) {
			// The same test the full walk applies to each cell of the band.
			auto refresh = [&](int x, int y) {
				Cell const cell(x, y);
				if (!band.Contains(cell.X, cell.Y) || !Map.In_Radar(cell)) {
					return;
				}
				CellClass * cellptr = &Map[cell];

				Point2D pixel;
				Coord_To_Pixel(Coord_Whole(Coord(cell)), pixel);
				pixel.X += ISO_TILE_PIXEL_W / -2;

				Rect const ground(pixel.X, TacticalRect.Y + pixel.Y, ISO_TILE_PIXEL_W, ISO_TILE_PIXEL_H);
				Rect const cover = Union(ground, cellptr->Cell_Render_Rect());
				if (Intersect(cover, area).Is_Valid()) {
					cellptr->Sync_Shroud_Frames();
				}
			};

			if (plan == ShroudSync::Plan::Moved) {
				if (!tracker.Rise_Known()) {
					tracker.Set_Max_Rise(Scan_Max_Cover_Rise(0, 2 * Map.PlayRect.Height) + LEVEL_PIXEL_H);
				}
				ShroudSync::View const & was = tracker.Walked_View();
				ShroudSync::Window const old_win = {area.X + was.PixelX, area.Y - was.TacticalY + was.PixelY, area.Width, area.Height};
				ShroudSync::Window const new_win = {area.X + TacPixelX, area.Y - TacticalRect.Y + TacPixelY, area.Width, area.Height};
				ShroudSync::Enter_Cells(tracker.Walked_Band(), band, old_win, new_win, ISO_TILE_PIXEL_W, ISO_TILE_PIXEL_H, tracker.Max_Rise(), refresh);
			}

			std::vector<uint32_t> const & dirty = tracker.Dirty_Cells();
			for (size_t i = 0; i < dirty.size(); i++) {
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						refresh(ShroudSync::Tracker::Unpack_X(dirty[i]) + dx, ShroudSync::Tracker::Unpack_Y(dirty[i]) + dy);
					}
				}
			}
		}
		prof_cells.Stop(FrameProf::S_Shroud_Cells);
	}

	if (plan != ShroudSync::Plan::Skip) {
		tracker.Done(view, band);
	}
	AlphaShapeClass::Draw_All(area);
}


/// <summary>
/// Returns the most pixels the terrain art of any cell in these rows of the map reaches above its
/// ground rectangle. The map has two rows for each cell of its height, the first at the top.
/// </summary>
int Tactical::Scan_Max_Cover_Rise(int first_row, int end_row)
{
	int const width = Map.PlayRect.Width;
	int rise = 0;
	for (int row = first_row; row < std::min(end_row, 2 * Map.PlayRect.Height); row++) {
		int const sum = width + 1 + row;
		for (int column = 1 - width + (row & 1); column < width; column += 2) {
			Cell const cell((sum + column) / 2, (sum - column) / 2);
			if (Map.In_Radar(cell)) {
				rise = std::max(rise, Map[cell].Render_Rise());
			}
		}
	}
	return(rise);
}


/// <summary>
/// Returns the most pixels the terrain art of any cell of the map reaches above its ground
/// rectangle, for the walks over a view (MapBounds::Walk_Rows). The whole map is read when it is
/// new, and a few rows every game frame after that, since the ground can change.
/// </summary>
int Tactical::Cover_Rise(void)
{
	int const ROWS_A_FRAME = 2;
	int const NEW_AFTER = 60;		// A leap in game frames, as when a save is loaded, can mean another map of the same size.

	static Rect _map;
	static int _frame = -1;
	static int _row = 0;
	static int _rise = 0;		// The last whole turn over the map,
	static int _turn = 0;		// and what this one has found so far.

	if (_map != Map.PlayRect || Frame < _frame || Frame > _frame + NEW_AFTER) {
		_map = Map.PlayRect;
		_rise = Scan_Max_Cover_Rise(0, 2 * _map.Height);
		_turn = 0;
		_row = 0;
	} else if (Frame != _frame) {
		_turn = std::max(_turn, Scan_Max_Cover_Rise(_row, _row + ROWS_A_FRAME));
		_row += ROWS_A_FRAME;
		if (_row >= 2 * _map.Height) {
			_rise = _turn;
			_turn = 0;
			_row = 0;
		}
	}
	_frame = Frame;
	return(std::max(_rise, _turn));
}


/// <summary>
/// Draws the iso tiles whose visual footprint falls within the given pixel rectangle. The
/// rectangle origin is projected back into cell space to find the start cell, then the resulting
/// diagonal band of cells is scanned and each cell whose render rect clips against the area has
/// its tile drawn.
/// </summary>
/// <param name="area">The pixel rectangle to draw tiles within.</param>
/// <param name="cliprect">The clip rectangle passed to each cell's Draw_It.</param>
void Tactical::Draw_Tiles(Rect const & area, Rect const & cliprect)
{
	Coord lepton = Coord(Pixel_To_Lepton(Point2D(TacPixelX, TacPixelY) + area.Top_Left() - TacticalRect.Top_Left()), 0);
	Cell origin = lepton.As_Cell();
	Cell base(origin.X - 6, origin.Y - 6);

	int ycount = MapBounds::Walk_Rows(area.Height, Cover_Rise());
	int xcount = area.Width / ISO_TILE_PIXEL_W + 16;

	// The GPU world view draws the ground itself (Draw_Tile returns at once), so a cell with a drawer and no smudge has nothing to do here.
	// Sub-50 us band scan runs serially to avoid RenderJobs worker wake/join overhead.
	bool const tiles_skipped = RenderPrep::Walks_Shared() && GpuSprite_Skip_Cpu && LogicalSurface == TileSurface;
	bool const play_only = IsSnapshotPlayAreaOnly;

	int ix, iy;
	for (iy = 0; iy < ycount; iy++) {
		Cell step(iy / 2, (iy + 1) / 2);
		Cell cell = base + step;

		for (ix = xcount; ix > 0; ix--) {
			bool const local = play_only ? Map.In_Radar(cell) : (Map.In_Local_Radar(cell, true) || EdgeScenery::Shows(cell));
			if (local) {
				CellClass * cellptr = &Map[cell];
				if (tiles_skipped && cellptr->Smudge == SMUDGE_NONE && cellptr->Drawer != NULL) {
					cell += Cell(1, -1);
					continue;
				}
				Coord coord = Coord_Whole(Coord(cell));
				Point2D pixel;
				Coord_To_Pixel(coord, pixel);
				pixel.X += ISO_TILE_PIXEL_W / -2;
				Rect render = cellptr->Cell_Render_Rect();
				Rect inter = Intersect(area, render);
				if (render.Is_Valid() && inter.Is_Valid()) {
					cellptr->Draw_It(pixel, cliprect, 0);
				}
			}
			cell += Cell(1, -1);
		}
	}
}


/// <summary>
/// Draws the cast shadows for the iso tiles whose visual footprint falls within the given
/// pixel rectangle. The rectangle is projected back into cell space (the start cell is
/// computed twice; the first result is unused), and the resulting diagonal band of cells is
/// scanned ascending so each cell's tile shadow caster is drawn into the clip rectangle.
/// </summary>
/// <param name="area">The pixel rectangle to draw shadows within.</param>
/// <param name="cliprect">The clip rectangle passed to each cell's shadow caster.</param>
void Tactical::Draw_Tile_Shadows(Rect const & area, Rect const & cliprect)
{
	Coord lepton = Coord(Pixel_To_Lepton(Point2D(TacPixelX, TacPixelY) + area.Top_Left() - TacticalRect.Top_Left()), 0);
	Cell origin = lepton.As_Cell();
	Cell base(origin.X - 6, origin.Y - 6);

	lepton = Coord(Pixel_To_Lepton(Point2D(TacPixelX, TacPixelY) + area.Top_Left() - TacticalRect.Top_Left()), 0);
	origin = Map[lepton].CellID;
	base = Cell(origin.X - 6, origin.Y - 6);

	int ycount = MapBounds::Walk_Rows(area.Height, Cover_Rise());
	int xcount = area.Width / ISO_TILE_PIXEL_W + 16;
	// Sub-50 us band scan runs serially to avoid RenderJobs worker wake/join overhead.
	bool const casters_only = RenderPrep::Walks_Shared();

	int ix, iy;
	for (iy = 0; iy < ycount; iy++) {
		Cell step(iy / 2, (iy + 1) / 2);
		Cell cell = base + step;

		for (ix = xcount; ix > 0; ix--) {
			if (Map.In_Radar(cell) && (!casters_only || Map[cell].Casts_Tile_Shadow())) {
				Coord coord = Coord_Whole(Coord(cell));
				Point2D pixel;
				Coord_To_Pixel(coord, pixel);
				pixel.X += ISO_TILE_PIXEL_W / -2;
				Map[cell].Draw_Shadow_Cast(pixel, cliprect);
			}
			cell += Cell(1, -1);
		}
	}
}


/// <summary>
/// Draws the iso tile of a cell along with any taller tiles that overhang it.
/// This routine is used to refresh a single dirty cell of the terrain. Artwork standing on
/// higher ground hangs down over the cells in front of it, so those tiles have to be redrawn
/// as well or the repaired cell punches a hole through the cliff face above it.
/// </summary>
/// <param name="cell">The cell whose tile needs refreshing.</param>
/// <param name="cliprect">The region being refreshed (Cell_Redraw_Region). Every tile drawn
/// here is clipped to it: the overhanging tiles are only redrawn to repair the cell's own
/// footprint, and Render_Overlays only redraws the overlays over this region, so a tile
/// painted beyond it would cover overlay artwork (high bridge railings) for good.</param>
void Tactical::Draw_Tiles(Cell const & cell, Rect const & cliprect)
{
	CellClass * basecell = &Map[cell];

	Rect const clip = Intersect(TacticalRect, cliprect);
	if (!clip.Is_Valid()) {
		return;
	}

	Coord coord = Coord_Whole(Coord(cell));
	Point2D screen = Coord_To_Pixel_Absolute(coord);
	if (basecell->Height < 2) {
		Point2D pixel = screen - Point2D(TacPixelX, TacPixelY);
		pixel.X -= ISO_TILE_PIXEL_W / 2;
		basecell->Draw_It(pixel, clip, 0);
	}

	int x = cell.X;
	int y = cell.Y;
	for (int level = 0; level < 24; level += 2) {
		for (int col = 0; col < 3; col++) {
			int cx = x + ((col + 1) >> 1);
			int cy = y - (col >> 1) + 1;
			if (Map.In_Local_Radar(Cell(cx, cy), true)) {
				CellClass * cellptr = &Map[Cell(cx, cy)];
				bool draw = false;
				int height = cellptr->Height;
				bool overlap = false;

				if (col != 1) {
					if (height == level + 1) {
						draw = true;
						overlap = true;
					}
				} else if (height > level && height < level + 4) {
					draw = true;
					overlap = true;
				}

				if (cellptr->Elevation > 0 && !draw) {
					int diff = height - level - 1;
					if (col != 1) {
						if (diff < 0 && cellptr->Elevation + diff >= 0) {
							draw = true;
						} else {
							draw = overlap;
						}
					} else if (height - level > 0) {
						draw = overlap;
					} else {
						draw = true;
						if (cellptr->Elevation + height - level <= 0) {
							draw = overlap;
						}
					}
				}

				if (height == level) {
					if (!draw) {

						/*
						 * Same height and not already flagged for redraw: the tile only needs
						 * redrawing if its iso tile carries extra (overhanging) image data.
						 */
						int subtile = cellptr->SubTile;
						int ittype = cellptr->ITType;
						if (ittype == ISOTILE_NONE || ittype == ISOTILE_NONE_LEGACY) {
							continue;
						}
						IsometricTileTypeClass * type = IsometricTileTypes[ittype];
						if (type == NULL) {
							continue;
						}
						IsoTileSet const * set = (IsoTileSet const *)type->Get_Image_Data();
						if (set == NULL) {
							continue;
						}
						if (subtile >= set->Tile_Count() - 1) {
							subtile = set->Tile_Count() - 1;
						}
						IsoTileRecord const * record = set->Fetch_Record_Pointer_Unsafe(subtile);
						if (record == NULL || !record->IsHasExtraData) {
							continue;
						}
					}
				} else if (!draw) {
					continue;
				}

				Cell above(cx, cy);
				coord = Coord_Whole(Coord(above));
				Point2D pixel;
				Coord_To_Pixel(coord, pixel);
				pixel.X -= ISO_TILE_PIXEL_W / 2;
				Map[above].Draw_It(pixel, clip, 0);
			}
		}
		x++;
		y++;
	}
}


/// <summary>
/// Draws the shadows cast by the iso tiles over a region of the view.
/// This routine differs from its sibling only in clipping the casters against the same
/// region it scans instead of against a clip rectangle of its own.
/// </summary>
/// <param name="area">The area of the view to draw the tile shadows within.</param>
void Tactical::Draw_Tile_Shadows(int, Rect const & area)
{
	Coord lepton = Coord(Pixel_To_Lepton(Point2D(TacPixelX, TacPixelY) + area.Top_Left() - TacticalRect.Top_Left()), 0);
	Cell origin = lepton.As_Cell();
	Cell base(origin.X - 2, origin.Y + 3);

	int xcount = area.Width / ISO_TILE_PIXEL_W + 7;
	int ycount = area.Height / (ISO_TILE_PIXEL_H / 2) + 20;

	int ix, iy;
	for (iy = 0; iy < ycount; iy++) {
		Cell step(iy / 2, (iy + 1) / 2);
		Cell cell = base + step;

		for (ix = xcount; ix > 0; ix--) {
			if (Map.In_Radar(cell)) {
				Point2D pixel;
				Coord_To_Pixel(Coord_Whole(cell), pixel);
				pixel.X += ISO_TILE_PIXEL_W / -2;
				Map[cell].Draw_Shadow_Cast(pixel, area);
			}
			cell += Cell(1, -1);
		}
	}
}


/// <summary>
/// Keeps a tactical view position from wandering off the map.
/// This routine is used by Set_Tactical_Position before the new view position is committed.
/// While the map editor is running the position is passed through untouched, so the view is
/// free to roam past the edge of the map.
/// </summary>
/// <param name="pixel">The desired view position, in absolute pixels.</param>
/// <returns>Returns with the clamped position, or the position as supplied if it was not
/// clamped.</returns>
Point2D Tactical::Clamp_Pixel_To_Tactical(Point2D const & pixel)
{
	Point2D clamped = pixel;
	if (Clamp_To_Tactical_Rect(clamped) && !Debug_Map) {
		return(clamped);
	} else {
		return(pixel);
	}
}


/// <summary>Scrolls the tactical map in the direction specified.
/// This routine moves the desired view position rather than the view itself; the tactical AI
/// commits the view to it on its next pass.</summary>
/// <param name="facing">The direction to scroll the view in.</param>
/// <param name="distance">The number of pixels to scroll by.</param>
void Tactical::Scroll_Map(FacingType facing, int distance)
{
	static Point2D _scroll[FACING_COUNT] = 	{
		Point2D(0, -1),
		Point2D(1, -1),
		Point2D(1, 0),
		Point2D(1, 1),
		Point2D(0, 1),
		Point2D(-1, 1),
		Point2D(-1, 0),
		Point2D(-1, -1)
	};

	Point2D minimum;
	Point2D maximum;
	Tactical_Position_Limits(minimum, maximum);

	int & old_x = TacticalCoord.X;
	int & old_y = TacticalCoord.Y;

	int new_x = old_x + distance * _scroll[facing].X;
	int new_y = old_y + distance * _scroll[facing].Y;

	/*
	 * An axis the map cannot fill has only one legal view position. Adding a scroll
	 * delta there would be clamped straight back, which snaps the picture in the window.
	 */
	if (maximum.X < minimum.X) {
		new_x = old_x;
	}
	if (maximum.Y < minimum.Y) {
		new_y = old_y;
	}

	if (old_x != new_x || old_y != new_y) {
		new_x = new_x - old_x;
		new_y = new_y - old_y;
		DesiredTacticalCoord.X += new_x;
		DesiredTacticalCoord.Y += new_y;
	}
}


/// <summary>
/// Works out the limits a tactical view position may take.
/// An axis whose playable area is smaller than the view comes back with its maximum below its
/// minimum.
/// </summary>
void Tactical::Tactical_Position_Limits(Point2D & minimum, Point2D & maximum)
{
	Rect camera;
	if (Camera_World_Rect(camera)) {
		// The view stops where the shroud over the map outside the playable area is complete.
		MapBounds::Limits const soft = MapBounds::Camera_Limits(MapBounds::Box{ camera.X, camera.Y, camera.Width, camera.Height }, TacticalRect.Width, TacticalRect.Height);
		minimum.X = soft.MinX;
		maximum.X = soft.MaxX;
		minimum.Y = soft.MinY;
		maximum.Y = soft.MaxY;
		return;
	}

	/*
	 * Without the soft edge the sides and the bottom stop on the outer tips of the outermost cells, as in
	 * the original game. Above the top tips the view may run six half-rows in the GPU world view, so tall
	 * art on the first row can be seen and clicked, and half a row otherwise.
	 */
	Rect const play = Play_Area_World_Rect();
	int bx = 0;
	int by = 0;
	ShroudFX_Border_Pixels(bx, by);
	int const top_buffer = GpuTerrain_World_View_Active() ? std::max(by, MapBounds::TOP_HALF_ROWS * (ISO_TILE_PIXEL_H >> 1)) : by;

	MapBounds::Box box;
	box.X = play.X;
	box.Y = play.Y;
	box.Width = play.Width;
	box.Height = play.Height;
	// With no shroud overlay the valleys of the cell sawtooth are never filled, so the view stops half a cell inside the tips.
	bool const whole_cells_only = !ShroudFX_Replaces_Edges();
	MapBounds::Limits const limits = MapBounds::View_Limits(box, TacticalRect.Width, TacticalRect.Height, top_buffer,
		whole_cells_only ? ISO_TILE_PIXEL_W / 2 : 0, whole_cells_only ? ISO_TILE_PIXEL_H / 2 : 0);
	minimum.X = limits.MinX;
	maximum.X = limits.MaxX;
	minimum.Y = limits.MinY;
	maximum.Y = limits.MaxY;
	int const overscroll = Viewdiag_Edge_Overscroll();
	if (overscroll > 0) {
		minimum.X -= overscroll;
		maximum.X += overscroll;
		minimum.Y -= overscroll;
		maximum.Y += overscroll;
	}
}


/// <summary>
/// The box the view is kept inside when the soft edge is drawn, in absolute world pixels: the line the
/// shroud over the map outside the playable area is complete on, or on a side with land beyond the edge the
/// end of the view's reach over it. It does not depend on the view's size.
/// </summary>
/// <returns>bool; Is the soft edge drawn? Without it nothing is written.</returns>
bool Tactical::Camera_World_Rect(Rect & box) const
{
	MapBounds::SoftEdge soft;
	if (!ShroudFX_Soft_Edge(soft)) {
		return(false);
	}
	int const overscroll = std::max(Viewdiag_Edge_Overscroll(), 0);
	box = Rect(soft.Outer.X - overscroll, soft.Outer.Y - overscroll, soft.Outer.Width + 2 * overscroll, soft.Outer.Height + 2 * overscroll);
	return(true);
}


/***********************************************************************************************
 * Tactical::Play_Area_World_Rect -- Playable map bounds in world pixels.                      *
 *                                                                                             *
 *    Matches Tactical_Position_Limits so scroll bounds, GPU shroud clipping, and border       *
 *    vignettes share a single definition of the playable area.                                *
 *                                                                                             *
 * OUTPUT:   Returns the playable area rectangle in absolute world pixel coordinates.          *
 *=============================================================================================*/
Rect Tactical::Play_Area_World_Rect(void) const
{
	MapBounds::Box const box = MapBounds::Play_Area(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height);
	return Rect(box.X, box.Y, box.Width, box.Height);
}


/// <summary>
/// The box lights, glows, haze and particles are cut off at, in tactical view pixels and clipped to the
/// view: the line the soft edge's shroud or haze is complete on, or without the soft edge the line through the
/// centres of the outermost playable cells. Empty when it lies outside the view.
/// </summary>
Rect Tactical::Edge_Box_Screen_Rect(void) const
{
	MapBounds::Box const play = MapBounds::Play_Area(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height);
	MapBounds::SoftEdge soft;
	MapBounds::Box const world = ShroudFX_Soft_Edge(soft) ? soft.Haze : MapBounds::Edge_Box(play);
	MapBounds::Box const edge = MapBounds::To_View(world, TacticalRect.X, TacticalRect.Y, TacPixelX, TacPixelY);
	MapBounds::Box const view = { TacticalRect.X, TacticalRect.Y, TacticalRect.Width, TacticalRect.Height };
	MapBounds::Box const shown = MapBounds::Intersect(edge, view);
	return Rect(shown.X, shown.Y, shown.Width, shown.Height);
}


/***********************************************************************************************
 * Tactical::Play_Area_Screen_Rect -- Playable map bounds clipped to TacticalRect.             *
 *                                                                                             *
 * OUTPUT:   Returns the visible playable area in tactical viewport pixel coordinates.         *
 *=============================================================================================*/
Rect Tactical::Play_Area_Screen_Rect(void) const
{
	Rect world = Play_Area_World_Rect();
	Rect screen(
		TacticalRect.X + world.X - TacPixelX,
		TacticalRect.Y + world.Y - TacPixelY,
		world.Width,
		world.Height
	);
	return Intersect(screen, TacticalRect);
}


/// <summary>
/// Reports whether the playable map fits inside the tactical view on both axes.
/// When it does, the view sits still at the centre and the margins around the map are empty.
/// </summary>
/// <returns>bool; Does the map fit entirely inside the view?</returns>
bool Tactical::View_Shows_Whole_Map(void)
{
	Point2D minimum;
	Point2D maximum;
	Tactical_Position_Limits(minimum, maximum);
	return(maximum.X < minimum.X && maximum.Y < minimum.Y);
}


/// <summary>
/// Clamps a tactical view position to the limits of the map.
/// This routine is used by the scroll logic to keep the view from wandering off the edge of
/// the playable area. The position is adjusted in place.
/// </summary>
/// <param name="pixel">The tactical view position to clamp; adjusted in place.</param>
/// <returns>bool; Did the position have to be pulled back?</returns>
bool Tactical::Clamp_To_Tactical_Rect(Point2D & pixel)
{
	Point2D minimum;
	Point2D maximum;
	Tactical_Position_Limits(minimum, maximum);

	if (maximum.X < minimum.X) {
		minimum.X = maximum.X = (minimum.X + maximum.X) / 2;
	}

	if (maximum.Y < minimum.Y) {
		minimum.Y = maximum.Y = (minimum.Y + maximum.Y) / 2;
	}

	bool clamped = false;

	if (pixel.Y < minimum.Y) {
		clamped = true;
		pixel.Y = minimum.Y;
	} else if (pixel.Y > maximum.Y) {
		pixel.Y = maximum.Y;
		clamped = true;
	}

	if (pixel.X < minimum.X) {
		pixel.X = minimum.X;
		clamped = true;
	} else if (pixel.X > maximum.X) {
		pixel.X = maximum.X;
		clamped = true;
	}

	return(clamped);
}


/***********************************************************************************************
 * DisplayClass::Cell_Shadow   -- Determine what shadow icon to use for the cell.              *
 *                                                                                             *
 *    This routine will examine the specified cell and adjacent cells to                       *
 *    determine what shadow icon to use.                                                       *
 *                                                                                             *
 * INPUT:   cell     -- The cell to examine.                                                   *
 *                                                                                             *
 * OUTPUT:  Returns with the shadow icon to use. -2= all black.                                *
 *                                                -1= map cell.                                *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/01/1994 JLB : Created.                                                                 *
 *   04/04/1994 JLB : Revamped for new shadow icon method.                                     *
 *   04/30/1994 JLB : Converted to member function.                                            *
 *=============================================================================================*/
int Tactical::Cell_Shadow(Cell const & cell, bool fog)
{
	static char const _shadow[1 << FACING_COUNT]={
		-1,33, 2, 2,34,37, 2, 2,
		 4,26, 6, 6, 4,26, 6, 6,
		35,45,17,17,38,41,17,17,
		 4,26, 6, 6, 4,26, 6, 6,
		 8,21,10,10,27,31,10,10,
		12,23,14,14,12,23,14,14,
		 8,21,10,10,27,31,10,10,
		12,23,14,14,12,23,14,14,

		32,36,25,25,44,40,25,25,
		19,30,20,20,19,30,20,20,
		39,43,29,29,42,46,29,29,
		19,30,20,20,19,30,20,20,
		 8,21,10,10,27,31,10,10,
		12,23,14,14,12,23,14,14,
		 8,21,10,10,27,31,10,10,
		12,23,14,14,12,23,14,14,

		 1, 1, 3, 3,16,16, 3, 3,
		 5, 5, 7, 7, 5, 5, 7, 7,
		24,24,18,18,28,28,18,18,
		 5, 5, 7, 7, 5, 5, 7, 7,
		 9, 9,11,11,22,22,11,11,
		13,13,-2,-2,13,13,-2,-2,
		 9, 9,11,11,22,22,11,11,
		13,13,-2,-2,13,13,-2,-2,

		 1, 1, 3, 3,16,16, 3, 3,
		 5, 5, 7, 7, 5, 5, 7, 7,
		24,24,18,18,28,28,18,18,
		 5, 5, 7, 7, 5, 5, 7, 7,
		 9, 9,11,11,22,22,11,11,
		13,13,-2,-2,13,13,-2,-2,
		 9, 9,11,11,22,22,11,11,
		13,13,-2,-2,13,13,-2,-2
	};

	int index = 0, value = -1;

	if (!Map.In_Local_Radar(cell, true)) {
		return(-2);
	}

	CellClass const * cellptr = &Map[cell];

	static struct {
		int dx;
		int dy;
		int bit;
	} const _neighbors[8] = {
		{-1, -1, 0x40},
		{+0, -1, 0x80},
		{+1, -1, 0x01},
		{-1, +0, 0x20},
		{+1, +0, 0x02},
		{-1, +1, 0x10},
		{+0, +1, 0x08},
		{+1, +1, 0x04},
	};

	if (fog) {
		/*
		**	Presume solid black if that is what is here already.
		*/
		if (!cellptr->IsFogVisible && !cellptr->IsFogMapped) value = -2;

		if (cellptr->IsFogMapped /*&& !cellptr->IsFogVisible*/) {
			/*
			**	Build an index into the lookup table using all 8 surrounding cells.
			**	We're mapping a revealed cell and we only care about the existence
			**	of black cells.  Bit numbering starts at the upper-right corner and
			**	goes around the cell clockwise, so 0x80 = directly north.
			*/
			for (int i = 0; i < 8; i++) {
				Cell c = cell + Cell(_neighbors[i].dx, _neighbors[i].dy);
				if (Map.In_Local_Radar(c, true) && !Map[c].IsFogMapped) {
					index |= _neighbors[i].bit;
				}
			}

			value = _shadow[index];
		}
	} else {

		/*
		**	Presume solid black if that is what is here already.
		*/
		if (!cellptr->IsVisible && !cellptr->IsMapped) value = -2;

		if (cellptr->IsMapped /*&& !cellptr->IsVisible*/) {
			/*
			**	Build an index into the lookup table using all 8 surrounding cells.
			**	We're mapping a revealed cell and we only care about the existence
			**	of black cells.  Bit numbering starts at the upper-right corner and
			**	goes around the cell clockwise, so 0x80 = directly north.
			*/
			for (int i = 0; i < 8; i++) {
				Cell c = cell + Cell(_neighbors[i].dx, _neighbors[i].dy);
				if (Map.In_Local_Radar(c, true) && !Map[c].IsMapped) {
					index |= _neighbors[i].bit;
				}
			}

			value = _shadow[index];
		}
	}
	return(value);
}


/// <summary>
/// Is the cell within the visible portion of the tactical map?
/// </summary>
/// <returns>bool; Does the cell lie within the visible cell rectangle?</returns>
bool Tactical::Is_Cell_Visible(Cell const & cell)
{
	Point2D point = Point2D(cell.X, cell.Y);
	if (VisibleCellRect.Is_Point_Within(point)) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Recalculates the range of cells the tactical view covers.
/// The render passes and Is_Cell_Visible both work from the cell rectangle this routine
/// produces, rather than testing every cell on the map.
/// </summary>
/// <remarks>Call this routine whenever the view scrolls or its dimensions change.</remarks>
void Tactical::Update_Visible_Cells(void)
{
	TacPixelX = TacticalCoord.X;
	TacPixelY = TacticalCoord.Y;
	TacPixelX -= TacticalDimensions.Width / 2;
	TacPixelY -= TacticalDimensions.Height / 2;

	Point2D lepton = Pixel_To_Lepton(Point2D(TacPixelX - ISO_TILE_PIXEL_W, TacPixelY - ISO_TILE_PIXEL_H));

	VisibleCellRect.X = lepton.X / CELL_LEPTON;
	VisibleCellRect.Y = lepton.Y / CELL_LEPTON;
	VisibleCellRect.Width = TacticalDimensions.Width / ISO_TILE_PIXEL_W + 2;
	VisibleCellRect.Height = TacticalDimensions.Height / (ISO_TILE_PIXEL_H / 2) + 4;
}


/*
 * ============================================================================================
 *  Show hidden objects (docs/gpu_hidden_objects.md, Options.ShowHiddenObjects). GPU world view
 *  frames only; render-only (reads the game, changes nothing, no simulation random numbers).
 * ============================================================================================
 */

/// One unit's overlay fade, carried between rendered frames on the game-frame clock.
struct HiddenFadeState
{
	float Fade;
	float Clock;
	unsigned Serial;
};
static std::unordered_map<ObjectClass const *, HiddenFadeState> _HiddenFades;
static unsigned _HiddenFadeSerial = 0;


/// <summary>
/// Moves obj's overlay fade toward target (0 or 1) by the game frames passed since the last
/// rendered frame (smoothed between ticks, still while paused) and returns it. Entries of
/// objects not drawn for a while are dropped now and then; a reused pointer only inherits a fade.
/// </summary>
static float Hidden_Fade_Step(ObjectClass const * obj, bool target)
{
	float const clock = Gpu_Water_Clock();
	auto it = _HiddenFades.find(obj);
	if (it == _HiddenFades.end()) {
		if (!target) {
			return 0.0f;
		}
		it = _HiddenFades.emplace(obj, HiddenFadeState{ 0.0f, clock, _HiddenFadeSerial }).first;
	}
	HiddenFadeState & s = it->second;
	float dt = clock - s.Clock;
	if (dt < 0.0f || dt > 60.0f || s.Serial + 8u < _HiddenFadeSerial) {
		dt = 0.0f;
		s.Fade = target ? 0.0f : s.Fade;	// Back after a break (load, long pause in drawing): start over.
	}
	s.Clock = clock;
	s.Serial = _HiddenFadeSerial;
	float const step = dt / GpuHiddenLook::FADE_FRAMES;
	s.Fade = target ? std::min(1.0f, s.Fade + step) : std::max(0.0f, s.Fade - step);
	float const fade = s.Fade;
	if (!target && fade <= 0.0f) {
		_HiddenFades.erase(it);
	}
	return fade;
}


/// <summary>
/// Once per drawn tactical frame: ages the fade table.
/// </summary>
static void Hidden_Fade_Frame(void)
{
	++_HiddenFadeSerial;
	if ((_HiddenFadeSerial & 63u) == 0u) {
		for (auto it = _HiddenFades.begin(); it != _HiddenFades.end();) {
			if (it->second.Serial + 64u < _HiddenFadeSerial) {
				it = _HiddenFades.erase(it);
			} else {
				++it;
			}
		}
	}
}


/// <summary>
/// Is this unit or soldier travelling through a map tunnel (TubeClass)? It is then under the
/// hill, drawn only through the covered-unit outline.
/// </summary>
static bool Hidden_In_Tube(ObjectClass const * obj)
{
	RTTIType const rtti = obj->RTTI;
	return (rtti == RTTI_UNIT || rtti == RTTI_INFANTRY) && static_cast<FootClass const *>(obj)->CurrentTube >= 0;
}


/// <summary>
/// May the local player see this tunnelling unit? Only his own and his allies' (and everything for
/// an observer): nothing marks an enemy in a tunnel in the original game, whose depth test hides the
/// body, whose box and bar only follow sensed units below the ground (HeightAGL, which stays 0 in a
/// tunnel), and a sensor reveals it no further.
/// </summary>
static bool Hidden_Tube_Visible(TechnoClass const * tech)
{
	if (Debug_Map || Session.ObiWan || tech->IsOwnedByPlayer || tech->House == PlayerPtr) {
		return true;
	}
	return PlayerPtr != NULL && tech->House != NULL && (tech->House->Is_Player_Control() || PlayerPtr->Is_Ally(tech->House));
}


/// <summary>
/// May something stand between the viewer and this unit? A cheap gate so the outline costs
/// nothing in the open: a structure, a terrain object (tree, rock) or a bridge in a cell drawn
/// in front of it (up to four cells toward the bottom of the screen, one to either side), a cell
/// there higher than the unit's own, a bridge over the unit, or ground further ahead whose picture
/// reaches up to the unit's feet (a mountain's rock stands on cells as low as the ground round it).
/// The world depth then decides per pixel what is actually covered. For a unit on a bridge only a structure counts: the steel
/// and the parapet before it are its own bridge's near side.
/// </summary>
static bool Hidden_Cover_Near(TechnoClass const * tech)
{
	Cell const cell = tech->Center_Coord().As_Cell();
	if (!Map.In_Radar(cell)) {
		return false;
	}
	CellClass const & here = Map[cell];
	bool const on_bridge = tech->IsOnBridge;
	if (here.IsUnderBridge && !on_bridge) {
		return true;
	}
	for (int dy = -1; dy <= 3; ++dy) {
		for (int dx = -1; dx <= 3; ++dx) {
			int const ahead = dx + dy;
			if (ahead < 1 || ahead > 4) {
				continue;
			}
			Cell const n(cell.X + dx, cell.Y + dy);
			if (!Map.In_Radar(n)) {
				continue;
			}
			CellClass const & c = Map[n];
			BuildingClass const * cover = c.Cell_Building();
			bool const wharf = cover != NULL && cover->Class != NULL
				&& (stricmp(cover->Class->IniName, "HWHARF") == 0 || stricmp(cover->Class->Graphic_Name(), "HWHARF") == 0);
			if ((cover != NULL && !wharf) || (!on_bridge && (c.Height > here.Height || c.IsUnderBridge || c.Cell_Terrain() != NULL))) {
				return true;
			}
		}
	}
	if (on_bridge) {
		return false;
	}
	// The cells in the unit's own column and half a cell to either side of it, row by row down the screen.
	static int const COVER_ROWS = 11;		// The highest mountains stand eleven levels high, as many rows.
	bool const has_susp = Suspension::Has_Any();
	int const cover_rows = has_susp ? SuspensionMath::COVER_ROWS : COVER_ROWS;
	int const row = ISO_TILE_PIXEL_H / 2;
	for (int ahead = 1; ahead <= cover_rows; ++ahead) {
		int const beside = 2 - (ahead & 1);
		int const feet = LEVEL_PIXEL_H * (int)here.Height + row * (ahead - 1);
		for (int side = -beside; side <= beside; side += 2) {
			Cell const n(cell.X + (ahead + side) / 2, cell.Y + (ahead - side) / 2);
			if (Map.In_Radar(n)) {
				int const rise = has_susp ? std::max(Map[n].Render_Rise(), Suspension::Tower_Rise_At(n)) : Map[n].Render_Rise();
				if (rise > feet) {
					return true;
				}
			}
		}
	}
	return false;
}


/// <summary>
/// Is this object one of the player's own or an ally's (or does the player see everything)?
/// The same entitlement the cloak uses (TechnoClass::Is_Cloak_Visible_To_Local_Player).
/// </summary>
static bool Hidden_Is_Friendly(TechnoClass const * tech)
{
	return tech->Is_Cloak_Visible_To_Local_Player();
}


/// <summary>
/// Covered units: called round obj->Render for a unit or soldier the draw has let through.
/// Opens the outline (GpuSprite_Set_Hidden_Outline) when the option is on, the unit is seen
/// normally (any cloak state, a ripple or a stealth fade takes nothing), its cell is neither
/// shrouded nor fogged, and something near could cover it; fades it in and out. Returns
/// whether it opened one (then Hidden_Outline_End must follow).
/// </summary>
static bool Hidden_Outline_Begin(ObjectClass * obj)
{
	RTTIType const rtti = obj->RTTI;
	if (!GpuSprite_Skip_Cpu || (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY)) {
		return false;
	}
	// The dock intentionally hides the tank as the loader takes it under the roof.
	if (rtti == RTTI_UNIT && FoundryArt::At_Bay(*static_cast<UnitClass const *>(obj))) {
		return false;
	}
	// An animal that lies in wait is not given away by its outline.
	if (Wildlife::Is_Hidden(obj)) {
		return false;
	}
	TechnoClass const * tech = static_cast<TechnoClass const *>(obj);
	// A friendly unit in a tunnel is known to its player wherever the ground above it stands (no sight is cast from inside a tube), and the hill is the cover.
	bool const in_tube = Hidden_In_Tube(obj);
	bool const tube_known = in_tube && Hidden_Tube_Visible(tech);
	bool is_burrowing = false;
	bool burrow_entitled = false;
	if (rtti == RTTI_UNIT && !in_tube) {
		UnitClass const * unit = static_cast<UnitClass const *>(obj);
		if (TunnelLocomotionClass const * tloco = dynamic_cast<TunnelLocomotionClass const *>(unit->Locomotion.GetInterfacePtr())) {
			is_burrowing = tloco->Dig_Stage() != DigPose::LEVEL;
			if (is_burrowing) {
				burrow_entitled = Hidden_Is_Friendly(tech);
				if (!burrow_entitled && PlayerPtr != NULL) {
					CellClass const * cell = tech->Get_Cell_Ptr();
					burrow_entitled = tech->HeightAGL < -20 && cell != NULL && cell->Is_Sensed(PlayerPtr->HeapID);
				}
			}
		}
	}
	HiddenOutlineLogic::SurfaceInput in;
	in.OptionOn = Options.ShowHiddenObjects;
	in.HasHouse = tech->House != NULL;
	in.Uncloaked = tech->Cloak == UNCLOAKED;
	in.VisualNormal = tech->Visual_Character() == VISUAL_NORMAL;
	in.NotInvisible = !tech->TClass->IsInvisible;
	in.InTube = in_tube;
	in.TubeVisible = tube_known;
	if (!tube_known) {
		in.Shrouded = Map.Is_Shrouded_Apparent(obj->PositionCoord);
		in.Fogged = Map.Is_Fogged_Apparent(obj->PositionCoord);
	}
	in.IsBurrowing = is_burrowing;
	in.BurrowEntitled = burrow_entitled;
	if (!in_tube && !(is_burrowing && burrow_entitled) && HiddenOutlineLogic::Can_Fade_Out_Surface(in)) {
		in.CoverNear = VfxDemo::Picture.Cover || Hidden_Cover_Near(tech);
	}
	HiddenOutlineLogic::SurfaceRevealKind const kind = HiddenOutlineLogic::Classify_Surface(in);
	bool const target = kind != HiddenOutlineLogic::SurfaceRevealKind::NONE;
	float const fade = Hidden_Fade_Step(obj, target);
	// While fading out after the conditions ended, only a fade from cover or burrowing (never from a cloak,
	// shroud or fog: those end at once).
	if (fade <= 0.0f || (!target && !HiddenOutlineLogic::Can_Fade_Out_Surface(in))) {
		return false;
	}
	RGBClass const & rgb = tech->House->RemapColorRGB;
	GpuSprite_Set_Hidden_Outline(fade, rgb.Get_Red() / 255.0f, rgb.Get_Green() / 255.0f, rgb.Get_Blue() / 255.0f,
		HiddenOutlineLogic::Reveals_Buried(kind));
	return true;
}


static void Hidden_Outline_End(bool begun)
{
	if (begun) {
		GpuSprite_Set_Hidden_Outline(0.0f, 0.0f, 0.0f, 0.0f);
	}
}


/// The line round a selected unit's shape (UnitIndicatorStyle 3): called round obj->Render for a unit, soldier or aircraft. Stun, shield and limpet show on friendly ones only, as on their bars.
static bool Select_Outline_Begin(ObjectClass const * obj)
{
	RTTIType const rtti = obj->RTTI;
	if (!obj->IsSelected || (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY && rtti != RTTI_AIRCRAFT)) {
		return false;
	}
	// A core defender keeps its brackets and block bar in every look.
	if (rtti == RTTI_UNIT && static_cast<UnitClass const *>(obj)->Class->IsCoreDefender) {
		return false;
	}
	TechnoClass const * tech = static_cast<TechnoClass const *>(obj);
	// As for the bars: a sensed enemy is seen, but its states are not told.
	bool const friendly = PlayerPtr != NULL && tech->House != NULL && tech->House->Shares_View_With(PlayerPtr);
	unsigned rgb = 0;
	if (!UnitInd_Outline_Colour(static_cast<float>(tech->HealthRatio), (Rule != NULL) ? static_cast<float>(Rule->ConditionRed) : 0.25f,
		friendly && tech->StunDuration > 0, friendly && tech->IronCurtainFrames > 0, friendly && tech->LimpetType != 0, rgb)) {
		return false;
	}
	GpuSprite_Set_Select_Outline(rgb);
	return true;
}


/// <summary>
/// The tactical-relative pixel of the ground point above a drawn coordinate; false if off the view.
/// </summary>
static bool Hidden_Ground_Pixel(Coord const & drawn, Point2D & pixel, float * out_soft_rest = nullptr)
{
	if (out_soft_rest != nullptr) {
		*out_soft_rest = 0.0f;
	}
	Coord ground = drawn;
	ground.Z = Map.Get_Height_GL(ground);
	Point2D const saved_offset = RenderInterp::DrawOffset;
	RenderInterp::DrawOffset = Point2D(0, 0);
	bool const visible = TacticalMap->Coord_To_Pixel(ground, pixel);
	RenderInterp::DrawOffset = saved_offset;
	if (visible && GpuSprite_Skip_Cpu && GpuTerrain_Soft_Mesh_Active()) {
		float const dh = GpuTerrain_Soft_Delta_Levels(ground.X, ground.Y);
		if (std::fabs(dh) > 0.002f) {
			float const lift = dh * static_cast<float>(LEVEL_PIXEL_H_1);
			int const whole = static_cast<int>(std::lround(lift));
			pixel.Y -= whole;
			if (out_soft_rest != nullptr) {
				*out_soft_rest = lift - static_cast<float>(whole);
			}
		}
	}
	return visible;
}


/// <summary>
/// Reflections (docs/gpu_water_stealth.md section 3.16): a unit, infantryman or aircraft that stands or flies by a
/// reflecting surface has its records drawn a second time upside down about the ground row under it (where the draw
/// loop places it this frame). A cloaked or hidden object gets none. Render-only.
/// </summary>
static bool Gpu_Mirror_Begin(ObjectClass const * obj, Point2D const & own, int height_agl)
{
	if (!GpuSprite_Skip_Cpu || TacticalMap == NULL || Hidden_In_Tube(obj)) {
		return false;
	}
	/*
	 * On a high bridge the object stands on the deck: a mirror under the bridge sees the slab's underside (fs_waterfx.sc Refl_Soffit),
	 * which hides what stands on it, so it has no image there. The copy would be laid over the searched picture and show through the
	 * underside. A unit on the water under the bridge is not on it and keeps its image, in front of the underside's.
	 */
	if (obj->IsOnBridge) {
		return false;
	}
	if (obj->Is_Techno()) {
		TechnoClass const * techno = static_cast<TechnoClass const *>(obj);
		if (techno->Cloak != UNCLOAKED) {
			return false;
		}
	}
	int foot_y = own.Y;
	if (height_agl != 0) {
		Coord ground = RenderInterp::Drawn_Place(*obj);
		ground.Z = Map.Get_Height_GL(ground);
		float rest_x, rest_y;
		foot_y = RenderInterp::Pixel_Under(*obj, ground, rest_x, rest_y).Y;
	}
	// The image lies below the ground row, as far below it as the object stands above (a flier's height plus its sprite).
	int const lift = std::max(foot_y - own.Y, 0);
	if (!GpuTerrain_Mirrors_Near(own.X - GpuWaterLook::REFLECT_COPY_HALF_W, foot_y, own.X + GpuWaterLook::REFLECT_COPY_HALF_W,
		foot_y + lift + GpuWaterLook::REFLECT_COPY_TALL)) {
		return false;
	}
	if (obj->Is_Techno() && static_cast<TechnoClass const *>(obj)->Visual_Character() != VISUAL_NORMAL) {
		return false;
	}
	GpuSprite_Set_Mirror(true, foot_y);
	return true;
}


/// <summary>
/// Underground units: obj travels underground (its body is not drawn on these frames). The
/// ground mark follows exactly what the game already lets this player know of it: his own and
/// allied units always; another house's only while the cell it is under is sensed by the player
/// and it is deep enough to count as underground (HeightAGL < -20), the test by which
/// TechnoClass::Draw_Post_Render shows a sensed underground unit's box and health bar (and the
/// radar, TechnoClass::Is_Radar_Visible, reports it as DETECTED_SUBTERRANEAN). The draw loop
/// has already left out fogged units, shrouded enemies and anything VISUAL_HIDDEN; the mark is
/// also never drawn over shroud or fog for anyone. drawn: where the unit is drawn this frame.
/// </summary>
static void Hidden_Ground_Mark(ObjectClass * obj, Coord const & drawn)
{
	RTTIType const rtti = obj->RTTI;
	if (!GpuSprite_Skip_Cpu || (rtti != RTTI_UNIT && rtti != RTTI_INFANTRY && rtti != RTTI_AIRCRAFT) || PlayerPtr == NULL) {
		return;
	}
	TechnoClass const * tech = static_cast<TechnoClass const *>(obj);
	CellClass const * cell = tech->Get_Cell_Ptr();
	HiddenOutlineLogic::UndergroundInput in;
	in.OptionOn = Options.ShowHiddenObjects;
	in.HasHouse = tech->House != NULL;
	in.VisualHidden = tech->Visual_Character() == VISUAL_HIDDEN;
	in.Shrouded = Map.Is_Shrouded_Apparent(obj->PositionCoord);
	in.Fogged = Map.Is_Fogged_Apparent(obj->PositionCoord);
	in.Friendly = Hidden_Is_Friendly(tech);
	in.Sensed = cell != NULL && cell->Is_Sensed(PlayerPtr->HeapID);
	in.HeightAGL = tech->HeightAGL;
	bool const target = HiddenOutlineLogic::Should_Reveal_Underground(in);
	float const fade = Hidden_Fade_Step(obj, target);
	if (!target || fade <= 0.0f) {
		return;		// Detection lost, shroud, fog or option off: gone at once, no fade-out hint.
	}
	Point2D pixel;
	float soft_rest = 0.0f;
	if (!Hidden_Ground_Pixel(drawn, pixel, &soft_rest)) {
		return;
	}
	RGBClass const & rgb = tech->House->RemapColorRGB;
	float const hr = rgb.Get_Red() / 255.0f;
	float const hg = rgb.Get_Green() / 255.0f;
	float const hb = rgb.Get_Blue() / 255.0f;

	// Unified 3D mesh silhouette when a 3D model is available (matching covered, burrowing, and tunnel units).
	if (rtti == RTTI_UNIT && GpuTerrain_True_Colour_Frame() && GpuMesh_Available() && GpuMesh_Has_Room()) {
		UnitClass const * unit = static_cast<UnitClass const *>(obj);
		char const * const raw_name = (unit->Class != NULL) ? unit->Class->Graphic_Name() : nullptr;
		char const * const model = (raw_name != nullptr && raw_name[0] != '\0') ? Vehicle3D::Look(*unit, raw_name) : nullptr;
		GpuMeshPose::RigKind const rig = (model != nullptr) ? GpuMesh_Rig(model) : GpuMeshPose::RIG_NONE;
		if (model != nullptr && rig != GpuMeshPose::RIG_NONE) {
			Coord ground = drawn;
			ground.Z = Map.Get_Height_GL(ground);
			float rest_x = 0.0f;
			float rest_y = 0.0f;
			RenderInterp::Draw_Rest(ground, soft_rest, rest_x, rest_y);

			float const fallback_yaw = static_cast<float>(VoxelFacing::Exact_Radian(unit->PrimaryFacing.Current()));
			float yaw = fallback_yaw;
			if (unit->Locomotion != NULL) {
				Coord const dst = unit->Locomotion->Destination();
				if (dst != COORD_NONE) {
					HiddenOutlineLogic::Underground_Heading(float(dst.X - drawn.X), float(dst.Y - drawn.Y), fallback_yaw, yaw);
				}
			}
			Matrix3D hull_mtx(true);
			hull_mtx.Rotate_Z(yaw);
			Cell const gcell = ground.As_Cell();
			if (Map.In_Radar(gcell)) {
				int const ramp = Map[gcell].Ramp;
				if (ramp != 0) {
					hull_mtx = Get_Slope_Matrix(ramp) * hull_mtx;
				}
			}
			GpuMeshPose::Mat34 hull;
			for (int r = 0; r < 3; ++r) {
				hull.M[r * 4 + 0] = hull_mtx[r].X;
				hull.M[r * 4 + 1] = hull_mtx[r].Y;
				hull.M[r * 4 + 2] = hull_mtx[r].Z;
				hull.M[r * 4 + 3] = hull_mtx[r].W;
			}

			GpuMeshInstance inst;
			std::strncpy(inst.Name, model, sizeof(inst.Name) - 1);
			inst.Name[sizeof(inst.Name) - 1] = '\0';
			inst.RevealOnly = true;
			inst.RevealAlways = true;
			inst.UndergroundReveal = true;
			inst.CastShadow = false;
			if (rig == GpuMeshPose::RIG_VEHICLE) {
				inst.Vehicle.Hull = hull;
				if (unit->Class->IsTurretEquipped) {
					inst.Vehicle.HasTurret = true;
					inst.Vehicle.Turret = hull;
					inst.Vehicle.TurretX = GpuMeshPose::Turret_Axis(model, float(unit->Class->TurretOffset / 8));
				}
				if (std::strncmp(model, "TTNK", 4) == 0) {
					int const earth = GpuMesh_Node(model, "earth");
					if (earth >= 0) {
						inst.PartsLeftOut |= (1u << earth);
					}
				}
			} else if (GpuMeshPose::Is_Walker(rig)) {
				inst.Pose.BodyYawRad = yaw;
			} else if (rig == GpuMeshPose::RIG_MAMMOTH) {
				inst.Mammoth.Hull = hull;
			} else if (rig == GpuMeshPose::RIG_REAPER) {
				inst.Reaper.Hull = hull;
			} else if (rig == GpuMeshPose::RIG_CORE_DEFENDER) {
				inst.Defender.Hull = hull;
			}

			GpuMeshShown special_shown;
			if (rig == GpuMeshPose::RIG_VEHICLE && _stricmp(model, "MNTK") == 0 && GpuMesh_Pose(inst, special_shown)) {
				int const n_hood = GpuMesh_Node(model, "hood");
				if (n_hood >= 0 && n_hood < special_shown.NodeCount) {
					special_shown.Nodes[n_hood] = GpuMeshPose::Multiply(special_shown.Nodes[n_hood], GpuMeshPose::Mat34::RotY(GpuMeshPose::Montauk_Mouth_Rad(0.0f)));
				}
				inst.Parts = special_shown.Nodes;
			}

			inst.DrawX = float(pixel.X) + rest_x;
			inst.DrawY = float(pixel.Y) + rest_y;
			inst.ZAdjust = -Tactical::Z_Lepton_To_Pixel(ground.Z) + 64;
			inst.SteppedDepthKey = float(0x8000 + inst.ZAdjust) - inst.DrawY;
			inst.ClipX0 = 0;
			inst.ClipY0 = 0;
			inst.ClipX1 = TacticalRect.Width;
			inst.ClipY1 = TacticalRect.Height;

			GpuSprite_Set_Hidden_Outline(fade, hr, hg, hb);
			bool const drawn_mesh = GpuMesh_Add_Instance(inst);
			GpuSprite_Set_Hidden_Outline(0.0f, 0.0f, 0.0f, 0.0f);
			if (drawn_mesh) {
				return;
			}
		}
	}

	if (ShaderFX::Draws_Underground_Trail()) {
		return;
	}
	GpuSprite_Add_Ground_Mark(float(pixel.X), float(pixel.Y), GpuHiddenLook::MARK_RX,
		hr, hg, hb, fade, Gpu_Water_Clock());
}


/// <summary>
/// Names the composite pixels an object's interface decorations may touch (selection brackets,
/// health bar, pips and group number, insignia, talk bubble) for the open interface scope
/// (video.h; weather_audit.md section 9). Only objects that draw such a decoration are named,
/// so the cost follows what is on screen, not how many objects are in view: selected, under
/// the mouse, speaking, or allied with an insignia or a wounded soldier's health bar.
/// </summary>
static bool Is_Quiet_Managed_Ambient_UI(TechnoClass const * techno)
{
	if (techno == NULL || Session.Type == GAME_NORMAL || techno->House == NULL || techno->House->Class == NULL
		|| !techno->House->Class->IsMultiplayPassive) {
		return(false);
	}
	if (techno->TClass != NULL && techno->Strength < (int)techno->TClass->MaxStrength) {
		return(false);
	}
	int const id = techno->Fetch_ID();
	if (techno->RTTI == RTTI_UNIT) {
		return(RoadTraffic::Is_Managed_Unit(id) || RailTraffic::Is_Managed_Unit(id));
	}
	if (techno->RTTI == RTTI_INFANTRY) {
		return(RoadTraffic::Is_Managed_Infantry(id) && techno->TarCom == NULL);
	}
	return(false);
}


static void Ui_Scope_Object(ObjectClass * object, Point2D const & pixel)
{
	if (object == NULL || !object->Is_Techno()) {
		return;
	}
	TechnoClass const * techno = (TechnoClass const *)object;
	if (Is_Firestorm_Wall_Section(techno)) {
		return;
	}
	bool decorated = object->IsSelected || Map.HoverObject == object || TechnoClass::TalkBubbleOwner == techno;
	// The Accessibility page's Health bars row: every visible object draws a bar (TechnoClass::Draw_Post_Render).
	decorated = decorated || (AccessOptions.HealthBars == ACCESS_BARS_ALL && techno->HeightAGL >= -4 && !Is_Quiet_Managed_Ambient_UI(techno));
	if (!decorated && PlayerPtr != NULL && techno->House != NULL && techno->House->Shares_View_With(PlayerPtr)) {
		decorated = techno->Veterancy.Is_Veteran() || techno->Veterancy.Is_Elite()
			|| (object->RTTI == RTTI_INFANTRY && (techno->Strength < (int)techno->TClass->MaxStrength || techno->Combat_Damage() < 0))
			|| ((object->RTTI == RTTI_UNIT || object->RTTI == RTTI_AIRCRAFT) && (Options.DamagedHealthBars || AccessOptions.HealthBars >= ACCESS_BARS_DAMAGED)
				&& techno->Strength > 0 && techno->Strength * 100 < (int)techno->TClass->MaxStrength * 95 && techno->HeightAGL >= -4)
			|| (object->RTTI == RTTI_BUILDING && AccessOptions.HealthBars >= ACCESS_BARS_DAMAGED
				&& techno->Strength > 0 && techno->Strength * 100 < (int)techno->TClass->MaxStrength * 95);
	}
	if (!decorated) {
		return;
	}
	int const ax = TacticalRect.X + pixel.X + RenderInterp::DrawOffset.X;
	int const ay = TacticalRect.Y + pixel.Y + RenderInterp::DrawOffset.Y;
	Video_Ui_Scope_Rect(ax - 48, ay - 80, 96, 124);
	if (object->RTTI == RTTI_BUILDING || object->IsSelected) {
		Rect const render = object->Get_Render_Rect();
		if (render.Is_Valid()) {
			Video_Ui_Scope_Rect(TacticalRect.X + render.X - 24, TacticalRect.Y + render.Y - 24, render.Width + 48, render.Height + 48);
		}
	}
}


/// <summary>
/// Fast render-only predicate matching every condition under which TechnoClass::Draw_Post_Render
/// (and Draw_Pre_Render for buildings) can emit UI decorations, avoiding empty Video_Ui_Scope
/// open/close pairs and per-object mask work on undecorated units.
/// </summary>
static bool Techno_Needs_Post_Render(TechnoClass const * techno, int height_agl)
{
	if (techno == NULL || Is_Firestorm_Wall_Section(techno)) {
		return false;
	}
	if (techno->IsSelected || (TechnoClass::TalkBubbleOwner == techno && TechnoClass::TalkBubbleType > 0 && (int)TechnoClass::TalkBubbleTimer > 0)) {
		return true;
	}
	if (height_agl < -20 && PlayerPtr != NULL) {
		CellClass const * cell = techno->Get_Cell_Ptr();
		if (cell != NULL && cell->Is_Sensed(PlayerPtr->HeapID)) {
			return true;
		}
	}
	if (Map.HoverObject == techno && techno->Class_Of()->IsSelectable && !techno->IsALoaner) {
		return true;
	}
	if (AccessOptions.HealthBars == ACCESS_BARS_ALL && techno->Strength > 0
		&& techno->Class_Of()->IsSelectable && !techno->IsALoaner && height_agl >= -4 && !Is_Quiet_Managed_Ambient_UI(techno)) {
		return true;
	}
	bool const allied = (PlayerPtr != NULL && techno->House != NULL && techno->House->Shares_View_With(PlayerPtr))
		|| (techno->RTTI == RTTI_BUILDING && static_cast<BuildingClass const *>(techno)->Is_Spied_By_Player());
	if (!allied) {
		return false;
	}
	RTTIType const rtti = techno->RTTI;
	if (rtti == RTTI_INFANTRY && techno->Combat_Damage() < 0) {
		return true;
	}
	if (techno->Strength > 0 && techno->TClass != NULL) {
		if (rtti == RTTI_INFANTRY) {
			if (techno->Strength < (int)techno->TClass->MaxStrength) {
				return true;
			}
		} else if (rtti == RTTI_UNIT || rtti == RTTI_AIRCRAFT) {
			if ((Options.DamagedHealthBars || AccessOptions.HealthBars >= ACCESS_BARS_DAMAGED)
				&& techno->Strength * 100 < (int)techno->TClass->MaxStrength * 95 && height_agl >= -4) {
				return true;
			}
			if (rtti == RTTI_UNIT && techno->Strength < (int)techno->TClass->MaxStrength && Tech_Heal_Indicator(techno) != 0) {
				return true;
			}
		} else if (rtti == RTTI_BUILDING) {
			if (AccessOptions.HealthBars >= ACCESS_BARS_DAMAGED
				&& techno->Strength * 100 < (int)techno->TClass->MaxStrength * 95) {
				return true;
			}
		}
		int zone_seconds = 0;
		if (ZoneMode::Exposed_Seconds(techno, zone_seconds)) {
			return true;
		}
		if (techno->House == PlayerPtr && rtti != RTTI_BUILDING && height_agl >= -4) {
			char const stance_mark = techno->Is_Foot() ? Stance::Mark(static_cast<FootClass const *>(techno)->Stance) : 0;
			if (stance_mark != 0 || techno->CurrentMission == MISSION_STICKY
				|| (techno->Is_Foot() && static_cast<FootClass const *>(techno)->On_Sticky_Post())) {
				return true;
			}
		}
	}
	if (techno->Veterancy.Is_Veteran() || techno->Veterancy.Is_Elite()) {
		return true;
	}
	if (rtti == RTTI_UNIT && techno->TClass != NULL && techno->TClass->PipScale == PIPSCALE_TIBERIUM
		&& techno->Storage.Get_Total_Amount() > 0 && height_agl >= -4) {
		return true;
	}
	return false;
}


/// <summary>
/// Computes an object's on-screen pixel position, clip-tests it against the tactical window
/// (with a 6-tile edge zone), and if visible draws its pre- and post-render decorations.
/// </summary>
/// <param name="object">The object whose pre- and post-render decorations are drawn.</param>
/// <param name="cliprect">The clipping rectangle passed to the draw routines.</param>
void Tactical::Draw_Render_Hooks(ObjectClass * object, Rect const & cliprect)
{
	if (object == NULL || !object->Is_Techno()) {
		return;
	}
	TechnoClass const * tech = static_cast<TechnoClass const *>(object);
	if (!(tech->RTTI == RTTI_BUILDING && tech->IsSelected) && !Techno_Needs_Post_Render(tech, tech->HeightAGL)) {
		return;
	}
	Point2D pixel;
	if (TacticalMap->Coord_To_Pixel(object->Center_Coord(), pixel)) {
		bool const need_scope = !UnitInd_Active();
		if (need_scope) {
			VideoUiScope scope;	// Selection brackets, health bar, pips: interface (weather_audit.md section 9).
			Ui_Scope_Object(object, pixel);
			object->Draw_Pre_Render(pixel, cliprect);
			object->Draw_Post_Render(pixel, cliprect);
		} else {
			object->Draw_Pre_Render(pixel, cliprect);
			object->Draw_Post_Render(pixel, cliprect);
		}
	}
}


// True while the current frame draws the ground layer in screen-depth order; click picking then
// prefers the later-drawn (front-most) of two nearly equally close candidates.
static bool _IsoSortActive = false;

// Screen depth is X + Y; the simulation list is keyed on lepton Y alone and must stay that way.
static int Render_Depth_Key(ObjectClass * obj)
{
	Coord coord = obj->Render_Coord();
	RTTIType rtti = obj->RTTI;
	if (rtti == RTTI_UNIT || rtti == RTTI_AIRCRAFT || rtti == RTTI_INFANTRY) {
		Coord smoothed;
		if (RenderInterp::Lerp(obj, smoothed)) {
			coord = smoothed;
		}
	}
	return((int)coord.X + obj->Sort_Y() - (int)obj->Render_Coord().Y + (int)coord.Y);
}


// Map edge diagnosis (R4): mobile objects on cells past the height-aware play area, drawn or held back by a gate.
static void Note_Edge_Object(ObjectClass const * obj, int gate)
{
	static int _counts[5] = {};
	static int _last_frame = -100000;
	static Cell _first(-1, -1);
	Cell const cell = obj->PositionCoord.As_Cell();
	if (!Map.In_Local_Radar(cell, true)) {
		if (_counts[0] + _counts[1] + _counts[2] + _counts[3] == 0) {
			_first = cell;
		}
		_counts[gate]++;
	}
	if (Frame - _last_frame >= 450) {
		if (_counts[0] + _counts[1] + _counts[2] + _counts[3] + _counts[4] > 0) {
			DebugString("[EDGE_OBJECTS] frame=%d past_local_rect drawn=%d fog_gate=%d shroud_gate=%d hidden=%d kept_by_edge_rule=%d first=%d,%d\n",
				(int)Frame, _counts[0], _counts[1], _counts[2], _counts[3], _counts[4], (int)_first.X, (int)_first.Y);
		}
		_last_frame = Frame;
		_counts[0] = _counts[1] = _counts[2] = _counts[3] = _counts[4] = 0;
	}
}


/*
 * Fog or shroud gate for a mobile object, as drawn. Cells past the height-aware play area are never
 * mapped, even with the shroud off, so a unit on one, or lifted over the top line, would vanish
 * whenever its apparent lookup lands there; it takes the flags of the nearest mappable cell instead.
 */
static bool Mobile_Gate_Hidden(ObjectClass const * obj, bool fog)
{
	Coord const & coord = obj->PositionCoord;
	if (!(fog ? Map.Is_Fogged_Apparent(coord) : Map.Is_Shrouded_Apparent(coord))) {
		return(false);
	}
	Cell const cell = coord.As_Cell();
	int const level = coord.Z / LEVEL_LEPTON_H;
	int const lift = level / 2 + (level & 1);
	// Map.Is_Valid indexes the cell array unchecked, and both an off-map aircraft and the search below can leave it.
	auto const mappable = [](Cell const & c) {
		return(c.X >= 0 && c.Y >= 0 && c.X < MAP_CELL_W && c.Y < MAP_CELL_H && Map.Is_Valid(c) && Map.In_Local_Radar(c, true));
	};
	bool const own_mappable = mappable(cell);
	if (own_mappable && Map.In_Local_Radar(Cell(cell.X - lift, cell.Y - lift), false)) {
		return(true);
	}
	bool hidden = true;
	if (own_mappable) {
		hidden = fog ? !Map[cell].IsFogMapped : !Map[cell].IsMapped;
	} else {
		static int const dirs[8][2] = {{1, 1}, {-1, -1}, {1, -1}, {-1, 1}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}};
		bool found = false;
		for (int k = 1; k <= 16 && !found; k++) {
			for (int d = 0; d < 8; d++) {
				Cell const c(cell.X + dirs[d][0] * k, cell.Y + dirs[d][1] * k);
				if (mappable(c)) {
					hidden = fog ? !Map[c].IsFogMapped : !Map[c].IsMapped;
					found = true;
					break;
				}
			}
		}
	}
	if (!hidden && !fog) {
		Note_Edge_Object(obj, 4);
	}
	return(hidden);
}


/// <summary>
/// Renders every object in each display layer (and, after the ground layer, the overlay sprites
/// of placed buildings). Each object kind takes a slightly different path: buildings and static
/// terrain draw only their selection brackets and decorations here (buildings additionally render
/// their body), animating terrain and animations render normally unless fog hides them, and mobile
/// objects run their pre-render hook, render their body, then run their post-render hook.
/// </summary>
/// <param name="forced">Forwarded to each object's Render to force a full redraw.</param>
void Tactical::Draw_Objects(bool forced)
{
	_GpuDrawnInfantry.clear();
	if (GpuSprite_Skip_Cpu) {
		Hidden_Fade_Frame();	// Show hidden objects: ages the overlay fades (GPU world view only).
	}
	struct GroundSortItem
	{
		ObjectClass * Obj;
		Coord SimCoord;
		Coord DrawCoord;
		int HeightAgl;
		bool HasSimCoord;
		bool Smoothed;
		bool HasHeightAgl;
		bool OrigEdgeOk;
		int ExtraEdgeTop;
		int ExtraEdgeBottom;
	};
	struct GroundSortSlot
	{
		int Key;
		int ItemIdx;
	};
	static std::vector<GroundSortItem> ground_items;
	static std::vector<GroundSortSlot> ground_order;

	int const view_w = TacticalDimensions.Width;
	int const view_h = TacticalDimensions.Height;
	bool const cull_active = view_w > 0 && view_h > 0 && !Viewdiag_Logging();
	bool const lights_active = _GpuLights;
	int const lerp_pad_px = DrawCull::Lerp_Pad_For_Lag(RenderInterp::Behind());
	Point2D const tac_origin(TacPixelX, TacPixelY);

	// Returns false if the object is provably off-screen (preserving IsToDisplay).
	// Populates sim_coord / height_agl when computed so the draw path avoids redundant lookups.
	auto coarse_visible = [&](ObjectClass * obj, Coord & sim_coord, int & height_agl, bool & has_sim_coord, bool & has_height_agl,
		bool & orig_edge_ok, int & extra_edge_top, int & extra_edge_bottom) -> bool {
		RTTIType const rtti = obj->RTTI;
		has_sim_coord = false;
		has_height_agl = false;
		orig_edge_ok = true;
		extra_edge_top = 0;
		extra_edge_bottom = 0;

		if (rtti == RTTI_TERRAIN && !static_cast<TerrainClass *>(obj)->Is_Animating()) {
			return false;
		}
		if (!cull_active) {
			return true;
		}
		if (rtti == RTTI_BUILDING) {
			BuildingClass * b = static_cast<BuildingClass *>(obj);
			Rect const r = b->Get_Render_Rect();
			if (r.Is_Valid() && !DrawCull::Overlaps_View(DrawCull::Building_Box(r.X, r.Y, r.Width, r.Height), view_w, view_h)) {
				return false;
			}
			return true;
		}
		if (rtti == RTTI_TERRAIN) {
			Coord const pos = obj->PositionCoord;
			Point2D const p = Coord_To_Pixel_Absolute(pos) - tac_origin - Point2D(0, TreeLift_Pixels(Map[pos]));
			if (!DrawCull::Overlaps_View(DrawCull::Edge_Zone_Box(p.X, p.Y, 0), view_w, view_h)) {
				return false;
			}
			return true;
		}
		if (rtti == RTTI_ANIM) {
			AnimClass * anim = static_cast<AnimClass *>(obj);
			sim_coord = anim->Center_Coord();
			has_sim_coord = true;
			Point2D const p = Coord_To_Pixel_Absolute(sim_coord) - tac_origin;
			orig_edge_ok = DrawCull::Overlaps_View(DrawCull::Edge_Zone_Box(p.X, p.Y, lerp_pad_px), view_w, view_h);
			if (orig_edge_ok) {
				return true;
			}
			// Tall animations (beams, nuke clouds, skyscraper fire plumes, drop-pod trails) can reach far upward past EDGE_ZONE_H (-144 px).
			int shape_w = 0;
			int shape_h = 0;
			if (anim->Class != NULL && anim->Class->ImageData != NULL) {
				ShapeSet const * const img = static_cast<ShapeSet const *>(anim->Class->ImageData);
				shape_w = img->Get_Width();
				shape_h = img->Get_Height() + std::abs(anim->Class->YDrawOffset);
			}
			DrawCull::ScreenBox const abox = DrawCull::Anim_Box(p.X, p.Y, shape_w, shape_h, lerp_pad_px);
			if (!DrawCull::Overlaps_View(abox, view_w, view_h)) {
				return false;
			}
			extra_edge_top = std::max(0, (abox.Bottom - p.Y) - DrawCull::EDGE_ZONE_H);
			extra_edge_bottom = std::max(0, (p.Y - abox.Top) - DrawCull::EDGE_ZONE_H);
			return true;
		}
		if (rtti == RTTI_UNIT || rtti == RTTI_AIRCRAFT || rtti == RTTI_INFANTRY) {
			sim_coord = obj->Center_Coord();
			has_sim_coord = true;
			int const pad = lerp_pad_px + ((rtti == RTTI_AIRCRAFT) ? DrawCull::DOGFIGHT_PAD_PX : 0);
			Point2D const p = Coord_To_Pixel_Absolute(sim_coord) - tac_origin;
			DrawCull::ScreenBox const edge = DrawCull::Edge_Zone_Box(p.X, p.Y, pad);
			// Horizontal reject is exact (HeightAGL shifts Y only). Vertical reject MUST consider HeightAGL so
			// DropPods (173+ px AGL), high-altitude aircraft water reflections (2*agl + 160 px), and subterranean
			// units under elevated plateaus are never pre-culled before Mobile_Box checks AGL.
			if (!DrawCull::Overlaps_View_X(edge, view_w)) {
				return false;
			}
			orig_edge_ok = DrawCull::Overlaps_View(edge, view_w, view_h);
			bool const has_target_laser = (rtti == RTTI_UNIT && Options.TargetLasers && static_cast<UnitClass const *>(obj)->TargetingLaserTimer != 0 && static_cast<UnitClass const *>(obj)->House != NULL && static_cast<UnitClass const *>(obj)->House->Is_Player_Control());
			if (!has_target_laser) {
				DrawCull::MobileKind const kind = (rtti == RTTI_INFANTRY)
					? DrawCull::MOBILE_INFANTRY
					: ((rtti == RTTI_AIRCRAFT) ? DrawCull::MOBILE_AIRCRAFT : DrawCull::MOBILE_UNIT);
				bool const mirror_possible = GpuSprite_Skip_Cpu && !obj->IsOnBridge;
				DrawCull::ScreenBox const flat_box = DrawCull::Mobile_Box(p.X, p.Y, kind, 0, mirror_possible, lights_active, pad);
				bool visible = orig_edge_ok && DrawCull::Overlaps_View(flat_box, view_w, view_h);
				if (!visible && (p.Y < 0 || p.Y > view_h) && DrawCull::Overlaps_View_X(flat_box, view_w)) {
					height_agl = obj->Get_Height_AGL();
					has_height_agl = true;
					int const agl_px = height_agl >= 0 ? Z_Lepton_To_Pixel(height_agl) : -Z_Lepton_To_Pixel(-height_agl);
					DrawCull::ScreenBox const agl_box = DrawCull::Mobile_Box(p.X, p.Y, kind, agl_px, mirror_possible, lights_active, pad);
					visible = DrawCull::Overlaps_View(agl_box, view_w, view_h);
					if (visible && !orig_edge_ok) {
						extra_edge_top = std::max(0, (agl_box.Bottom - p.Y) - DrawCull::EDGE_ZONE_H);
						extra_edge_bottom = std::max(0, (p.Y - agl_box.Top) - DrawCull::EDGE_ZONE_H);
					}
				}
				if (!visible && (!orig_edge_ok || !obj->IsToDisplay)) {
					return false;
				}
			} else if (!orig_edge_ok) {
				height_agl = obj->Get_Height_AGL();
				has_height_agl = true;
				int const agl_px = height_agl >= 0 ? Z_Lepton_To_Pixel(height_agl) : -Z_Lepton_To_Pixel(-height_agl);
				DrawCull::ScreenBox agl_edge = edge;
				if (agl_px > 0) agl_edge.Bottom += agl_px;
				else if (agl_px < 0) agl_edge.Top += agl_px;
				if (!DrawCull::Overlaps_View(agl_edge, view_w, view_h)) {
					return false;
				}
				extra_edge_top = std::max(0, agl_px);
				extra_edge_bottom = std::max(0, -agl_px);
			}
			return true;
		}
		if (rtti == RTTI_BULLET || rtti == RTTI_VOXELANIM || rtti == RTTI_PARTICLE) {
			sim_coord = obj->Center_Coord();
			has_sim_coord = true;
			int const pad = (rtti == RTTI_BULLET) ? lerp_pad_px + DrawCull::DOGFIGHT_PAD_PX : 0;
			Point2D const p = Coord_To_Pixel_Absolute(sim_coord) - tac_origin;
			if (!DrawCull::Overlaps_View(DrawCull::Edge_Zone_Box(p.X, p.Y, pad), view_w, view_h)) {
				return false;
			}
		}
		return true;
	};

	_IsoSortActive = false;
	for (int layer = LAYER_FIRST; layer < LAYER_COUNT; layer++) {
		FrameProf::Scope prof_layer(static_cast<FrameProf::Stage>(FrameProf::S_Layer_Underground + layer));
		bool const sorted = layer == LAYER_GROUND && GpuSprite_Skip_Cpu && Options.IsoSort;
		if (sorted) {
			FrameProf::Scope prof_sort(FrameProf::S_Obj_Sort);
			ground_items.clear();
			ground_order.clear();
			int const raw_count = DisplayClass::Layer[layer].Count();
			for (int index = 0; index < raw_count; index++) {
				ObjectClass * obj = DisplayClass::Layer[layer][index];
				Coord sim_coord;
				int height_agl = 0;
				bool has_sim_coord = false;
				bool has_height_agl = false;
				bool orig_edge_ok = true;
				int extra_edge_top = 0;
				int extra_edge_bottom = 0;
				if (!coarse_visible(obj, sim_coord, height_agl, has_sim_coord, has_height_agl, orig_edge_ok, extra_edge_top, extra_edge_bottom)) {
					continue;
				}
				RTTIType const rtti = obj->RTTI;
				Coord draw_coord;
				bool smoothed = false;
				int depth_key;
				if (rtti == RTTI_UNIT || rtti == RTTI_AIRCRAFT || rtti == RTTI_INFANTRY) {
					if (!has_sim_coord) {
						sim_coord = obj->Center_Coord();
						has_sim_coord = true;
					}
					smoothed = RenderInterp::Lerp(obj, draw_coord);
					Coord const & key_coord = smoothed ? draw_coord : sim_coord;
					depth_key = (int)key_coord.X + obj->Sort_Y() - (int)sim_coord.Y + (int)key_coord.Y;
				} else {
					depth_key = Render_Depth_Key(obj);
				}
				int const item_idx = static_cast<int>(ground_items.size());
				ground_items.push_back(GroundSortItem{ obj, sim_coord, draw_coord, height_agl, has_sim_coord, smoothed, has_height_agl, orig_edge_ok, extra_edge_top, extra_edge_bottom });
				ground_order.push_back(GroundSortSlot{ depth_key, item_idx });
			}
			std::stable_sort(ground_order.begin(), ground_order.end(),
				[](GroundSortSlot const & a, GroundSortSlot const & b) { return a.Key < b.Key; });
			_IsoSortActive = true;
		}
		int const layer_count = sorted ? (int)ground_order.size() : DisplayClass::Layer[layer].Count();
		for (int index = 0; index < layer_count; index++) {
			GroundSortItem const * pre = sorted ? &ground_items[ground_order[index].ItemIdx] : nullptr;
			ObjectClass * obj = sorted ? pre->Obj : DisplayClass::Layer[layer][index];
			Coord sim_coord;
			Coord draw_coord;
			int height_agl = 0;
			bool has_sim_coord = false;
			bool has_height_agl = false;
			bool pre_smoothed = false;
			bool orig_edge_ok = true;
			int extra_edge_top = 0;
			int extra_edge_bottom = 0;
			if (sorted) {
				sim_coord = pre->SimCoord;
				draw_coord = pre->DrawCoord;
				height_agl = pre->HeightAgl;
				has_sim_coord = pre->HasSimCoord;
				has_height_agl = pre->HasHeightAgl;
				pre_smoothed = pre->Smoothed;
				orig_edge_ok = pre->OrigEdgeOk;
				extra_edge_top = pre->ExtraEdgeTop;
				extra_edge_bottom = pre->ExtraEdgeBottom;
			} else {
				if (!coarse_visible(obj, sim_coord, height_agl, has_sim_coord, has_height_agl, orig_edge_ok, extra_edge_top, extra_edge_bottom)) {
					continue;
				}
			}

			RTTIType const rtti = obj->RTTI;

			if (rtti == RTTI_BUILDING) {

				/*
				 * Buildings render their decorations and attached extras here; static terrain was
				 * already laid into the cached tile surface and skipped in coarse_visible.
				 */
				if (MainWindow && !Debug_Map && ((TechnoClass *)obj)->Visual_Character() == VISUAL_HIDDEN) {
					Viewdiag_Event(obj, "DO:visual_hidden");
					continue;
				}
				Draw_Render_Hooks(obj, TacticalRect);
				bool const weathering = Gpu_Weathering_Begin(obj);	// Temporary weathering (render only).
				bool const fallout = Gpu_Tiberium_Fallout_Begin(obj);
				bool const glow = Gpu_Glow_Begin(obj);				// Window and lamp glow (render only).
				bool const damage = DamageFX::Begin(obj);			// Damage marks (render only).
				bool const sun_shade = Gpu_Sun_Shade_Begin(obj->Center_Coord());
				// A deployed machine that is drawn as its 3D model is lit as a whole, as the machine is.
				bool const object_light = _GpuLights && Vehicle3D::Takes_Over(*static_cast<BuildingClass const *>(obj));
				if (object_light) {
					Gpu_Light_Object(obj, obj->Center_Coord());
				}
				int const vd_before = Viewdiag_Records();
				GpuSprite_Cast_Shadow_Begin();
				bool const vd_ret = obj->Render(TacticalRect, forced, true);
				GpuSprite_Cast_Shadow_End();
				if (object_light) {
					GpuSprite_Set_Object_Light(false, 0.0f, 0.0f, 0.0f);
					GpuSprite_Set_Light_Casters(0, NULL);
				}
				Viewdiag_Event(obj, "DO:extras_ret", vd_ret ? 1 : 0);
				Viewdiag_Describe(obj, "DOx", vd_before);
				Viewdiag_Event(obj, "DO:extras_recs", Viewdiag_Records() - vd_before);
				if (sun_shade) {
					GpuSprite_Set_Sun_Shade(0.0f);
				}
				DamageFX::End(damage);
				Gpu_Glow_End(glow);
				Gpu_Tiberium_Fallout_End(fallout);
				Gpu_Weathering_End(weathering);
			}
			else if (rtti == RTTI_TERRAIN) {

				/*
				 * Terrain that is animating changes from frame to frame, so it cannot be
				 * cached and must render here. Under the fog it stays hidden -- the fog
				 * layer shows it as the player last saw it.
				 */
				if (MainWindow && !Debug_Map && Map.Is_Fogged_Apparent(obj->PositionCoord)) {
					Viewdiag_Event(obj, "DO:terrain_fogged");
					continue;
				}
				int const vd_before = Viewdiag_Records();
				bool const vd_ret = obj->Render(TacticalRect, forced, false);
				Viewdiag_Event(obj, "DO:terrain_anim_ret", vd_ret ? 1 : 0);
				Viewdiag_Event(obj, "DO:terrain_anim_recs", Viewdiag_Records() - vd_before);
			}
			else if (rtti == RTTI_ANIM) {

				/*
				 * Animations render like anything else, with one exception. An animation
				 * that lifts the fog when it plays is held back while its cell is still
				 * fogged, so that it cannot betray what is standing underneath it. The
				 * animations that belong to a building are exempt, since the building has
				 * already given itself away.
				 */
				AnimClass * anim = (AnimClass *)obj;
				if (MainWindow && !Debug_Map && Map.Is_Fogged_Apparent(anim->Center_Coord())
					&& !anim->IsBuildingAnim && anim->Class->IsShouldFogRemove) {
					Viewdiag_Event(obj, "DO:anim_fogged");
					continue;
				}
				// The roof of a tunnel mouth that is drawn as a model (tunnel3d.h). The animation itself lives on.
				if (GpuSprite_Skip_Cpu && anim->IsAttachedToCell && TunnelRoof::Is_Roof(anim->Class->Name())) {
					int family = -1;
					int const number = TunnelRoof::Roof_Number(anim->Class->Name(), &family);
					if (family == 0 && Tunnel3D::Roof_Covered(anim->Render_Coord().As_Cell(), number)) {
						Viewdiag_Event(obj, "DO:roof_model");
						continue;
					}
				}
				// An effect attached to a moving host keeps pace with the host's smoothed position (presentation only).
				int host_dx, host_dy, host_dz;
				if (!anim->IsBuildingAnim && !anim->IsAttachedToCell && Vehicle3D::Anim_Shift(*anim, host_dx, host_dy, host_dz)) {
					Coord const sim_at = has_sim_coord ? sim_coord : anim->Center_Coord();
					RenderInterp::DrawOffset = Coord_To_Pixel_Absolute(Coord(sim_at.X + host_dx, sim_at.Y + host_dy, sim_at.Z + host_dz)) - Coord_To_Pixel_Absolute(sim_at);
				}
				bool sun_shade = false;
				if (anim->IsAttachedToCell && anim->Class->IsGroundLayer && !SpriteFx_Anim_Is_Waterfall(*anim->Class)) {
					Coord const ac_coord = anim->Render_Coord();
					Cell const ac = ac_coord.As_Cell();
					if (Map.Is_Valid(ac)) {
						bool const is_tuntop = TunnelRoof::Is_Roof(anim->Class->Name());
						int const shade_lvl = is_tuntop ? static_cast<int>(Map[ac].Height) : (static_cast<int>(Map[ac].Height) - 2);
						// A roof lit per pixel takes the shadow of the ground under each of its pixels instead (tunnelroofgpu.h).
						sun_shade = !(is_tuntop && TunnelRoofGpu_Per_Pixel()) && Gpu_Sun_Shade_Begin_Level(ac_coord, shade_lvl);
					}
				}
				int const vd_before = Viewdiag_Records();
				bool const saved_anim_display = anim->IsToDisplay;
				bool vd_ret = false;
				{
					CoordEdgeZoneScope const edge_scope(extra_edge_top, extra_edge_bottom);
					vd_ret = anim->Render(TacticalRect, forced, false);
				}
				if (!orig_edge_ok) {
					anim->IsToDisplay = saved_anim_display;
				}
				if (sun_shade) {
					GpuSprite_Set_Sun_Shade(0.0f);
				}
				RenderInterp::DrawOffset = Point2D(0, 0);
				RenderInterp::DrawZAdjust = 0;
				Viewdiag_Event(obj, "DO:anim_ret", vd_ret ? 1 : 0);
				Viewdiag_Event(obj, "DO:anim_recs", Viewdiag_Records() - vd_before);
			}
			else {

				/*
				 * Everything else is a mobile object, and mobile objects are drawn between
				 * their two decoration hooks so that the shadow and the selection box end
				 * up on the correct side of the body.
				 */
				bool const is_mobile_techno = (rtti == RTTI_UNIT || rtti == RTTI_AIRCRAFT || rtti == RTTI_INFANTRY);
				if (is_mobile_techno) {

					/*
					 * A unit that has slipped back under the fog of war is not drawn at
					 * all. What the player remembers of it is drawn by the fog layer.
					 */
					TechnoClass * tech = (TechnoClass *)obj;
					if (MainWindow && !Debug_Map && !Session.ObiWan && !(GpuSprite_Skip_Cpu && Hidden_In_Tube(obj) && Hidden_Tube_Visible(tech))) {
						if (Scen->Special.IsFogOfWar && Mobile_Gate_Hidden(obj, true)) {
							Note_Edge_Object(obj, 1);
							Viewdiag_Event(obj, "DO:fog_gate");
							continue;
						}
						bool const allied = tech->IsOwnedByPlayer || tech->House == PlayerPtr || (PlayerPtr != NULL && tech->House != NULL && PlayerPtr->Is_Ally(tech->House));
						if (!allied && Mobile_Gate_Hidden(obj, false)) {
							Note_Edge_Object(obj, 2);
							Viewdiag_Event(obj, "DO:shroud_gate");
							continue;
						}
					}
					if (MainWindow && !Debug_Map && tech->Visual_Character() == VISUAL_HIDDEN) {
						Note_Edge_Object(obj, 3);
						Viewdiag_Event(obj, "DO:visual_hidden");
						continue;
					}
					Note_Edge_Object(obj, 0);
				}

				/*
				 * A smoothed object is shifted as a whole, so its body, turret, shadow and
				 * decorations stay together. Only drawing sees the shift.
				 */
				if (!has_sim_coord) {
					sim_coord = obj->Center_Coord();
				}
				bool const smoothed = (sorted && is_mobile_techno)
					? pre_smoothed
					: RenderInterp::Lerp(obj, draw_coord);
				RenderInterp::DrawZAdjust = 0;
				if (smoothed) {
					RenderInterp::DrawOffset = Coord_To_Pixel_Absolute(draw_coord) - Coord_To_Pixel_Absolute(sim_coord);
					RenderInterp::DrawZAdjust -= (Z_Lepton_To_Pixel(draw_coord.Z) - Z_Lepton_To_Pixel(sim_coord.Z));
				}
				float rest_lift = 0.0f;
				if (GpuSprite_Skip_Cpu && (rtti == RTTI_UNIT || rtti == RTTI_INFANTRY)) {
					TechnoClass const * lt = static_cast<TechnoClass const *>(obj);
					if (!lt->IsOnBridge && (has_height_agl ? height_agl : obj->Get_Height_AGL()) == 0) {
						Coord const lb_at = smoothed ? draw_coord : sim_coord;
						Cell const lb_cell = lb_at.As_Cell();
						if (Map.In_Radar(lb_cell)) {
							int const lift = LowBridge3D::Lift_Leptons(Map[lb_cell], lb_at.X & 0xFF, lb_at.Y & 0xFF);
							if (lift > 0) {
								RenderInterp::DrawOffset.Y -= Z_Lepton_To_Pixel(lift);
							}
						}
					}
				}
				if (GpuSprite_Skip_Cpu && GpuTerrain_Soft_Mesh_Active()) {
					bool soft_ground = false;
					if ((rtti == RTTI_UNIT || rtti == RTTI_INFANTRY) && obj->In_Which_Layer() == LAYER_GROUND) {
						TechnoClass const * st = static_cast<TechnoClass const *>(obj);
						soft_ground = !st->IsOnBridge && (has_height_agl ? height_agl : obj->Get_Height_AGL()) == 0;
					} else if (rtti == RTTI_TERRAIN) {
						Coord const tc = smoothed ? draw_coord : sim_coord;
						Cell const tcell = tc.As_Cell();
						soft_ground = Map.In_Radar(tcell) && !Map[tcell].IsBridgeDeck && !Map[tcell].IsUnderBridge;
					}
					if (soft_ground) {
						Coord const st_at = smoothed ? draw_coord : sim_coord;
						float const dh = GpuTerrain_Soft_Delta_Levels(st_at.X, st_at.Y);
						if (std::fabs(dh) > 0.002f) {
							float const lift = dh * static_cast<float>(LEVEL_PIXEL_H_1);
							int const whole = static_cast<int>(std::lround(lift));
							RenderInterp::DrawOffset.Y -= whole;
							RenderInterp::DrawZAdjust -= whole;
							rest_lift = lift - static_cast<float>(whole);
						}
					}
				}
				if (is_mobile_techno) {
					RenderInterp::Set_Draw_Rest(smoothed ? &draw_coord : &sim_coord, rest_lift);
				}

				CoordEdgeZoneScope const mobile_edge_scope(extra_edge_top, extra_edge_bottom);
				Point2D pixel;
				bool const in_edge_zone = TacticalMap->Coord_To_Pixel(sim_coord, pixel);
				if (Viewdiag_Logging()) {
					Viewdiag_Event(obj, "DO:coord_to_pixel", in_edge_zone ? 1 : 0);
				}
				if (in_edge_zone) {
					if (is_mobile_techno && !has_height_agl) {
						height_agl = obj->Get_Height_AGL();
					}
					/*
					 * The decorations are interface (weather_audit.md section 9); the body is world.
					 * The pre-render hook draws only for buildings, which take Draw_Render_Hooks.
					 */
					/*
					 * GPU world view light pass: units, infantry and aircraft write no depth, so they are
					 * lit as whole objects from the lights at them (render only; off on every other frame).
					 */
					/*
					 * GPU world view, underground (docs/gpu_hidden_objects.md section 3): a unit
					 * travelling underground (TunnelLocomotionClass, LAYER_UNDERGROUND) is below the
					 * ground the CPU's depth test puts in front of it, so its body is never seen there.
					 * The GPU view records no body for it at all (no image, light, shadow, weathering
					 * or stealth tag can give it away); the decorations (Draw_Post_Render: a selected
					 * unit's box, a sensed one's health bar) are drawn as before. Render-only.
					 */
					bool const gpu_underground = GpuSprite_Skip_Cpu && is_mobile_techno && obj->In_Which_Layer() == LAYER_UNDERGROUND;
					bool const object_light = _GpuLights && !gpu_underground && !Hidden_In_Tube(obj) && is_mobile_techno;
					if (object_light) {
						Gpu_Light_Object(obj, smoothed ? draw_coord : sim_coord);
					}
					bool const sun_shade = !gpu_underground && (rtti == RTTI_UNIT || rtti == RTTI_INFANTRY)
						&& Gpu_Sun_Shade_Begin(smoothed ? draw_coord : sim_coord, obj->IsOnBridge ? static_cast<float>(Map[sim_coord].Bridge_Height_Leptons(sim_coord)) : 0.0f);
					// An airborne caster's painted shadow is soft all round, the more the higher it flies (render only).
					if (is_mobile_techno) {
						GpuSprite_Set_Shadow_Lift(static_cast<float>(std::max(height_agl, 0)));
					}
					bool const mirror = !gpu_underground && is_mobile_techno && Gpu_Mirror_Begin(obj, pixel, height_agl);

					/*
					 * Stealth: a cloaked unit the player may see (own or allied) is drawn as a shimmering
					 * refraction of what is behind it (stealthfx.h), infantry and vehicles alike. Objects
					 * the player may not see are never drawn at all (Visual_Character).
					 */
					StealthFxSnapshot stealth_snap;
					bool stealth_fx = false;
					float stealth_strength = 1.0f;
					float stealth_keep = 0.30f;
					if (!GpuSprite_Skip_Cpu && is_mobile_techno && LogicalSurface != NULL) {
						TechnoClass const * stech = static_cast<TechnoClass const *>(obj);
						VisualType const sv = stech->Visual_Character();
						if (stech->Cloak != UNCLOAKED && sv != VISUAL_NORMAL && sv != VISUAL_HIDDEN) {
							if (sv == VISUAL_INDISTINCT) { stealth_strength = 0.35f; stealth_keep = 0.70f; }
							else if (sv == VISUAL_DARKEN) { stealth_strength = 0.65f; stealth_keep = 0.50f; }
							Rect area = obj->Get_Render_Rect() + Point2D(TacticalRect.X, TacticalRect.Y);
							area.X -= 6; area.Y -= 6; area.Width += 12; area.Height += 12;
							stealth_fx = Stealth_Fx_Begin(*LogicalSurface, Intersect(area, TacticalRect), stealth_snap);
						}
					}
					if (rtti == RTTI_AIRCRAFT) {
						AircraftClass::Clear_Drawn_Lift();
					}
					if (!gpu_underground) {
						bool const weathering = Gpu_Weathering_Begin(obj);	// Temporary weathering: vehicles and aircraft (render only).
						bool const outline = Hidden_Outline_Begin(obj);		// Show hidden objects: outline where covered.
						bool const damage = DamageFX::Begin(obj);			// Damage marks and wounding (render only).
						bool const waterline = Gpu_Waterline_Begin(obj, smoothed ? draw_coord : sim_coord);
						int const vd_before = Viewdiag_Records();
						bool const line = Select_Outline_Begin(obj);
						bool const saved_obj_display = obj->IsToDisplay;
						bool vd_ret = false;
						if (rtti == RTTI_INFANTRY) {
							FrameProf::Scope prof_pose(FrameProf::S_Pose_Infantry);
							vd_ret = obj->Render(TacticalRect, forced, false);
						} else if (rtti == RTTI_UNIT) {
							FrameProf::Scope prof_pose(FrameProf::S_Pose_Vehicle);
							vd_ret = obj->Render(TacticalRect, forced, false);
						} else {
							vd_ret = obj->Render(TacticalRect, forced, false);
						}
						if (!orig_edge_ok) {
							obj->IsToDisplay = saved_obj_display;
						}
						if (line) {
							GpuSprite_End_Select_Outline();
						}
						Viewdiag_Event(obj, "DO:mobile_ret", vd_ret ? 1 : 0);
						Viewdiag_Describe(obj, "DOm", vd_before);
						Viewdiag_Event(obj, "DO:mobile_recs", Viewdiag_Records() - vd_before);
						Gpu_Waterline_End(waterline);
						DamageFX::End(damage);
						Hidden_Outline_End(outline);
						Gpu_Weathering_End(weathering);
					} else {
						// The skipped body is what registers a unit as clickable, so own and allied ones register at their ground point.
						if (Hidden_Is_Friendly(static_cast<TechnoClass const *>(obj))) {
							Point2D ground_pixel;
							if (Hidden_Ground_Pixel(smoothed ? draw_coord : sim_coord, ground_pixel)) {
								Add_To_Selectables(obj, ground_pixel);
							}
						}
						Hidden_Ground_Mark(obj, smoothed ? draw_coord : sim_coord);	// Show hidden objects: underground.
					}
					if (stealth_fx) {
						Stealth_Fx_End(*LogicalSurface, stealth_snap, stealth_strength, stealth_keep, obj->Fetch_ID());
					}
					if (object_light) {
						GpuSprite_Set_Object_Light(false, 0.0f, 0.0f, 0.0f);
						GpuSprite_Set_Light_Casters(0, NULL);
					}
					if (sun_shade) {
						GpuSprite_Set_Sun_Shade(0.0f);
					}
					if (is_mobile_techno) {
						GpuSprite_Set_Shadow_Lift(0.0f);
					}
					if (mirror) {
						GpuSprite_Set_Mirror(false, 0);
					}
					if (is_mobile_techno) {
						TechnoClass const * tech = static_cast<TechnoClass const *>(obj);
						if (!(GpuSprite_Skip_Cpu && Hidden_In_Tube(obj) && !Hidden_Tube_Visible(tech))
							&& Techno_Needs_Post_Render(tech, height_agl)) {
							Point2D post = pixel;
							Point2D const saved_draw_offset = RenderInterp::DrawOffset;
							if (obj->In_Which_Layer() == LAYER_UNDERGROUND && GpuSprite_Skip_Cpu && GpuTerrain_True_Colour_Frame()) {
								Coord ground_sim = sim_coord;
								ground_sim.Z = Map.Get_Height_GL(ground_sim);
								Coord ground_draw = smoothed ? draw_coord : sim_coord;
								ground_draw.Z = Map.Get_Height_GL(ground_draw);
								Point2D ground_offset = Coord_To_Pixel_Absolute(ground_draw) - Coord_To_Pixel_Absolute(ground_sim);
								if (GpuSprite_Skip_Cpu && GpuTerrain_Soft_Mesh_Active()) {
									float const dh = GpuTerrain_Soft_Delta_Levels(ground_draw.X, ground_draw.Y);
									if (std::fabs(dh) > 0.002f) {
										ground_offset.Y -= static_cast<int>(std::lround(dh * static_cast<float>(LEVEL_PIXEL_H_1)));
									}
								}
								RenderInterp::DrawOffset = ground_offset;
								TacticalMap->Coord_To_Pixel(ground_sim, post);
							} else if (rtti == RTTI_AIRCRAFT) {
								post.Y -= static_cast<AircraftClass const *>(obj)->Drawn_Lift();	// Box and bars follow a lifted body (airclear.h).
							}
							Video_Ui_Scope_Open();
							Ui_Scope_Object(obj, post);
							obj->Draw_Post_Render(post, TacticalRect);	// An enemy in a tunnel gets no box or bar.
							Video_Ui_Scope_Close();
							RenderInterp::DrawOffset = saved_draw_offset;
						}
					}
				}
				RenderInterp::DrawOffset = Point2D(0, 0);
				RenderInterp::DrawZAdjust = 0;
				RenderInterp::Set_Draw_Rest(nullptr);
			}
		}

		if (layer == LAYER_GROUND) {
			FrameProf::Scope prof_attach(FrameProf::S_Obj_Attach);

			/*
			 * The ground layer is finished, so the pieces that hang off a building -- its
			 * turret, its sand bags, whatever art is attached to it -- are laid over the
			 * top of it now, before the layers above the ground are drawn.
			 */
			for (int bindex = 0; bindex < Buildings.Count(); bindex++) {
				BuildingClass * bptr = Buildings[bindex];
				if (bptr->IsDown) {
					if (GpuSprite_Skip_Cpu) {
						// BuildingClass::Draw_Overlays only draws UI/status overlays for selected,
						// garrisoned, repairing, or player-controlled powered-off buildings (and
						// skips Garrison_Sandbag_Change_Check under GPU full-redraw world view).
						bool const needs_overlays = !bptr->IsRubble && (
							bptr->IsSelected
							|| (bptr->BState != BSTATE_CONSTRUCTION && (
								bptr->IsRepairing
								|| (!bptr->IsOn && bptr->House != NULL && bptr->House->Is_Player_Control())
								|| (bptr->Class != NULL && bptr->Class->CanBeOccupied && bptr->Cargo.How_Many() > 0))));
						if (!needs_overlays) {
							continue;
						}
					}
					if (cull_active) {
						Rect const r = bptr->Get_Render_Rect();
						if (r.Is_Valid() && !DrawCull::Overlaps_View(DrawCull::Building_Box(r.X, r.Y, r.Width, r.Height), view_w, view_h)) {
							continue;
						}
					}
					if (MainWindow && !Debug_Map && bptr->Visual_Character() == VISUAL_HIDDEN) {
						continue;
					}
					Point2D pixel;
					if (Coord_To_Pixel(bptr->Render_Coord(), pixel)) {
						Rect rect = TacticalRect;
						bptr->Draw_Overlays(pixel, rect);
					}
				}
			}
			// Synced interactive urban civilians (Tier 2) + render-only ambient crowds (Tier 1).
			if (GpuSprite_Active && GpuSprite_Skip_Cpu && GpuSprite_Ui_Depth == 0) {
				FrameProf::Scope prof_crowds(FrameProf::S_Pose_Crowds);
				SimCrowd::Draw_Sprites(TacticalRect);
				GpuCrowds::Draw_Sprites(TacticalRect);
			}
			// Suspension bridge late pass (cables, hangers, stays, lamp posts, near rail):
			// depth-tested with no depth write, after ground units and before aircraft.
			if (Suspension::Has_Any()) {
				Suspension::Draw_Late(TacticalRect);
			}
		}
	}
}


extern uint32_t Terrain_Static_Grid_Revision(void);

/// True when every valid cell in the object's footprint, soft-shroud halo, cast-shadow cone, and tall-art upward
/// overhang is unmapped (deeply shrouded). Callers MUST still clear obj->IsToDisplay = false for rect-overlapping
/// shrouded objects so solo/skirmish ObjectClass::Compute_CRC remains bit-identical.
static bool Is_Footprint_Deeply_Shrouded(Cell const & origin, int width, int height, int up_cells)
{
	if (Map.Is_Valid(origin) && Map[origin].IsMapped) {
		return(false);
	}
	int const cx = origin.X;
	int const cy = origin.Y;
	int const w = std::max(width, 1);
	int const h = std::max(height, 1);
	// Isometric diagonal coordinates: a = x + y decreases upward (2 per cell up); b = x - y increases right.
	int const a_min = (cx + cy) - 2 * up_cells;
	int const a_max = (cx + w - 1) + (cy + h - 1) + 4;
	int const b_min = cx - (cy + h - 1) - 4;
	int const b_max = (cx + w - 1) - cy + 6;
	for (int a = a_min; a <= a_max; ++a) {
		int b0 = b_min;
		if (((a ^ b0) & 1) != 0) {
			++b0;
		}
		for (int b = b0; b <= b_max; b += 2) {
			Cell const c((a + b) / 2, (a - b) / 2);
			if (Map.Is_Valid(c) && Map[c].IsMapped) {
				return(false);
			}
		}
	}
	return(true);
}

static bool Is_Building_Deeply_Shrouded(BuildingClass const * b, Rect const & render)
{
	if (b == NULL || b->Class == NULL || b->IsSelected) {
		return(false);
	}
	int const up_cells = std::clamp(render.Height / ISO_TILE_PIXEL_H + 4, 6, 14);
	return(Is_Footprint_Deeply_Shrouded(b->Get_Cell(), b->Class->Width(), b->Class->Height(false), up_cells));
}

struct StaticTreeEntry
{
	TerrainClass * Obj;
	Rect AbsRect;
	Cell CellID;
	uint32_t Order;
};

struct StaticTreeGrid
{
	static constexpr int SHIFT = 4;		// 16 x 16 cell buckets.
	static constexpr int SIDE = 32;		// Covers cells 0..511.
	static constexpr int COUNT = SIDE * SIDE;

	uint32_t TerrainRev = 0u;
	int TerrainCount = -1;
	ScenarioClass const * ScenPtr = nullptr;
	unsigned MapDigest = 0u;
	bool SpriteFxOn = false;
	bool Valid = false;

	std::vector<StaticTreeEntry> Buckets[COUNT];
	Rect Bounds[COUNT];
	std::vector<int> NonEmpty;
};

static StaticTreeGrid _StaticTreeGrid;

static void Ensure_Static_Tree_Grid(Tactical const & tactical)
{
	uint32_t const rev = Terrain_Static_Grid_Revision();
	int const tcount = Terrains.Count();
	bool const sfx = SpriteFx_Active();
	if (_StaticTreeGrid.Valid
		&& _StaticTreeGrid.TerrainRev == rev
		&& _StaticTreeGrid.TerrainCount == tcount
		&& _StaticTreeGrid.ScenPtr == Scen
		&& _StaticTreeGrid.MapDigest == ScenarioMapDigest
		&& _StaticTreeGrid.SpriteFxOn == sfx) {
		return;
	}
	for (int b : _StaticTreeGrid.NonEmpty) {
		_StaticTreeGrid.Buckets[b].clear();
		_StaticTreeGrid.Bounds[b] = RECT_NONE;
	}
	_StaticTreeGrid.NonEmpty.clear();

	Point2D const scroll(tactical.TacPixelX, tactical.TacPixelY);
	uint32_t order = 0u;
	for (int i = DisplayClass::Layer[LAYER_GROUND].Count() - 1; i >= 0; i--) {
		ObjectClass * const obj = DisplayClass::Layer[LAYER_GROUND][i];
		if (obj->RTTI != RTTI_TERRAIN || obj->Is_Inactive()) {
			continue;
		}
		TerrainClass * const terrain = static_cast<TerrainClass *>(obj);
		if (terrain->Is_Animating()) {
			continue;
		}
		Rect const rel = terrain->Get_Render_Rect();
		if (!rel.Is_Valid()) {
			continue;
		}
		Rect const abs_rect = rel + scroll;
		Cell const cell = terrain->Get_Cell();
		int const bx = std::clamp(static_cast<int>(cell.X), 0, 511) >> StaticTreeGrid::SHIFT;
		int const by = std::clamp(static_cast<int>(cell.Y), 0, 511) >> StaticTreeGrid::SHIFT;
		int const bi = by * StaticTreeGrid::SIDE + bx;
		if (_StaticTreeGrid.Buckets[bi].empty()) {
			_StaticTreeGrid.NonEmpty.push_back(bi);
			_StaticTreeGrid.Bounds[bi] = abs_rect;
		} else {
			_StaticTreeGrid.Bounds[bi] = Union(_StaticTreeGrid.Bounds[bi], abs_rect);
		}
		_StaticTreeGrid.Buckets[bi].push_back(StaticTreeEntry{ terrain, abs_rect, cell, order++ });
	}
	// Capture revision after Get_Render_Rect() warms any uncached rects so the next frame stays valid.
	_StaticTreeGrid.TerrainRev = Terrain_Static_Grid_Revision();
	_StaticTreeGrid.TerrainCount = tcount;
	_StaticTreeGrid.ScenPtr = Scen;
	_StaticTreeGrid.MapDigest = ScenarioMapDigest;
	_StaticTreeGrid.SpriteFxOn = sfx;
	_StaticTreeGrid.Valid = true;
}

/// <summary>
/// Draws the terrain objects that fall within the region specified.
/// This routine is one of the tactical map's render passes. Terrain that is currently
/// animating is left to the animation layer to draw.
/// </summary>
/// <param name="forced">Is this redraw forced by outside circumstances?</param>
/// <param name="area">The screen region that has been disturbed.</param>
/// <param name="cliprect">The clipping rectangle to render within.</param>
void Tactical::Draw_Terrain(bool forced, Rect const & area, Rect const & cliprect)
{
	Rect inter = Intersect(area, cliprect);
	bool const shroud_cull = GpuSprite_Skip_Cpu && GpuTerrain_World_View_Active()
		&& MainWindow && !Debug_Map && !Session.ObiWan && !IsSnapshotPlayAreaOnly && !Viewdiag_Logging();

	if (!Debug_Map && !Viewdiag_Logging() && RenderInterp::DrawOffset.X == 0 && RenderInterp::DrawOffset.Y == 0) {
		Ensure_Static_Tree_Grid(*this);
		Point2D const scroll(TacPixelX, TacPixelY);
		Rect const abs_inter = inter - TacticalRect.Top_Left() + scroll;
		static std::vector<StaticTreeEntry const *> visible;
		visible.clear();
		for (int const bi : _StaticTreeGrid.NonEmpty) {
			if (!_StaticTreeGrid.Bounds[bi].Is_Overlapping(abs_inter)) {
				continue;
			}
			for (StaticTreeEntry const & e : _StaticTreeGrid.Buckets[bi]) {
				if (e.AbsRect.Is_Overlapping(abs_inter)) {
					visible.push_back(&e);
				}
			}
		}
		if (visible.size() > 1u) {
			std::sort(visible.begin(), visible.end(), [](StaticTreeEntry const * a, StaticTreeEntry const * b) {
				return(a->Order < b->Order);
			});
		}
		for (StaticTreeEntry const * const e : visible) {
			TerrainClass * const obj = e->Obj;
			if (obj->Is_Inactive() || obj->Is_Animating()) {
				continue;
			}
			if (IsSnapshotPlayAreaOnly && !Map.In_Local_Radar(e->CellID, false)) {
				continue;
			}
			if (shroud_cull) {
				int const up_cells = std::clamp(e->AbsRect.Height / ISO_TILE_PIXEL_H + 3, 4, 10);
				if (Is_Footprint_Deeply_Shrouded(e->CellID, 1, 1, up_cells)) {
					// Lockstep guard: ObjectClass::Compute_CRC hashes IsToDisplay in solo/skirmish.
					obj->IsToDisplay = false;
					continue;
				}
			}
			Rect clip = cliprect;
			obj->Render(clip, forced, false);
			obj->IsToDisplay = false;
		}
		return;
	}

	for (int i = DisplayClass::Layer[LAYER_GROUND].Count() - 1; i >= 0; i--) {
		ObjectClass * obj = DisplayClass::Layer[LAYER_GROUND][i];
		if (obj->RTTI == RTTI_TERRAIN && !obj->Is_Inactive() && !((TerrainClass*)obj)->Is_Animating()) {
			if (IsSnapshotPlayAreaOnly && !Map.In_Local_Radar(obj->Get_Cell(), false)) {
				continue;
			}
			Rect render = obj->Get_Render_Rect() + Point2D(TacticalRect.X, TacticalRect.Y);
			if (render.Is_Overlapping(inter)) {
				if (shroud_cull) {
					int const up_cells = std::clamp(render.Height / ISO_TILE_PIXEL_H + 3, 4, 10);
					if (Is_Footprint_Deeply_Shrouded(obj->Get_Cell(), 1, 1, up_cells)) {
						obj->IsToDisplay = false;
						continue;
					}
				}
				Rect clip = cliprect;
				int const vd_before = Viewdiag_Records();
				bool const vd_ret = obj->Render(clip, forced, false);
				Viewdiag_Event(obj, "DT:ret", vd_ret ? 1 : 0);
				Viewdiag_Describe(obj, "DT", vd_before);
				Viewdiag_Event(obj, "DT:recs", Viewdiag_Records() - vd_before);
				obj->IsToDisplay = false;
			} else {
				Viewdiag_Event(obj, "DT:no_overlap");
			}
		}
	}
}


/// <summary>
/// Draws the fogged (last-seen) objects within the given screen rectangle by
/// forwarding to the global fog-rendering routine.
/// </summary>
/// <param name="area">Screen rectangle to draw the fogged objects within.</param>
void Tactical::Draw_Fogged_Objects(Rect const & area)
{
	::Draw_Fogged_Objects(area);
}


/// <summary>
/// Draws the buildings that fall within the region specified.
/// This routine is one of the tactical map's render passes. Fogged buildings are left
/// alone, since the fog layer draws them in their remembered state instead.
/// </summary>
/// <param name="forced">Is this redraw forced by outside circumstances?</param>
/// <param name="area">The screen region that has been disturbed.</param>
/// <param name="cliprect">The clipping rectangle to render within.</param>
void Tactical::Draw_Buildings(bool forced, Rect const & area, Rect const & cliprect)
{
	Rect inter = Intersect(area, cliprect);
	bool const shroud_cull = GpuSprite_Skip_Cpu && GpuTerrain_World_View_Active()
		&& MainWindow && !Debug_Map && !Session.ObiWan && !IsSnapshotPlayAreaOnly && !Viewdiag_Logging();
	for (int i = 0; i < DisplayClass::Layer[LAYER_GROUND].Count(); i++) {
		ObjectClass * obj = DisplayClass::Layer[LAYER_GROUND][i];
		if (obj->RTTI == RTTI_BUILDING && ((BuildingClass*)obj)->IsFogged && !Debug_Map) {
			Viewdiag_Event(obj, "DB:fogged");
		}
		if (obj->RTTI == RTTI_BUILDING && (!((BuildingClass*)obj)->IsFogged || Debug_Map)) {
			if (MainWindow && !Debug_Map && ((TechnoClass *)obj)->Visual_Character() == VISUAL_HIDDEN) {
				Viewdiag_Event(obj, "DB:visual_hidden");
				continue;
			}
			Rect render = obj->Get_Render_Rect() + Point2D(TacticalRect.X, TacticalRect.Y);
			if (render.Is_Overlapping(inter)) {
				if (shroud_cull && Is_Building_Deeply_Shrouded(static_cast<BuildingClass const *>(obj), render)) {
					// Lockstep guard: ObjectClass::Compute_CRC hashes IsToDisplay in solo/skirmish.
					obj->IsToDisplay = false;
					continue;
				}
				Rect clip = cliprect;
				bool const weathering = Gpu_Weathering_Begin(obj);	// Temporary weathering (render only).
				bool const fallout = Gpu_Tiberium_Fallout_Begin(obj);
				bool const glow = Gpu_Glow_Begin(obj);
				bool const damage = DamageFX::Begin(obj);
				bool const sun_shade = Gpu_Sun_Shade_Begin(obj->Center_Coord());
				int const vd_before = Viewdiag_Records();
				GpuSprite_Cast_Shadow_Begin();		// The body's shadow frame is drawn as a cast shadow.
				bool const vd_ret = obj->Render(clip, forced, false);
				GpuSprite_Cast_Shadow_End();
				Viewdiag_Event(obj, "DB:ret", vd_ret ? 1 : 0);
				Viewdiag_Describe(obj, "DB", vd_before);
				Viewdiag_Event(obj, "DB:recs", Viewdiag_Records() - vd_before);
				if (sun_shade) {
					GpuSprite_Set_Sun_Shade(0.0f);
				}
				DamageFX::End(damage);
				Gpu_Glow_End(glow);
				Gpu_Tiberium_Fallout_End(fallout);
				Gpu_Weathering_End(weathering);
				obj->IsToDisplay = false;
			} else {
				Viewdiag_Event(obj, "DB:no_overlap");
			}
		}
	}
}


/// <summary>
/// Registers the buildings overlapping the region for redraw.
/// This routine folds any building that still wants to be drawn into the dirty rectangle
/// list, so that the next render pass repaints it.
/// </summary>
/// <param name="area">The screen region that has been disturbed.</param>
void Tactical::Register_Dirty_Buildings(Rect area)
{
	for (int i = 0; i < DisplayClass::Layer[LAYER_GROUND].Count(); i++) {
		ObjectClass * obj = DisplayClass::Layer[LAYER_GROUND][i];
		if (obj->RTTI == RTTI_BUILDING && obj->IsToDisplay) {
			Rect render = obj->Get_Render_Rect();
			if (area.Is_Overlapping(render + Point2D(TacticalRect.X, TacticalRect.Y))) {
				Register_Dirty_Area(render);
				obj->IsToDisplay = false;
			}
		}
	}
}


/// <summary>
/// Is there a building the player could click on in this region?
/// </summary>
/// <param name="rect">The tactical view region to examine.</param>
/// <returns>bool; Was a selectable building found within the region?</returns>
bool Tactical::Contains_Selectable_Buildings(Rect rect)
{
	Point2D top_left;
	Point2D bottom_right;
	top_left.X = rect.X + TacPixelX;
	top_left.Y = rect.Y + TacPixelY;
	bottom_right.X = rect.X + TacPixelX + rect.Width;
	bottom_right.Y = rect.Y + TacPixelY + rect.Height;

	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * bptr = Buildings[i];
		if (bptr->IsActive && bptr->IsToDisplay && bptr->IsDown) {
			Point2D point = Coord_To_Pixel_Absolute(bptr->Render_Coord());
			if (point.X >= top_left.X && point.X <= bottom_right.X && point.Y >= top_left.Y && point.Y <= bottom_right.Y) {
				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Adds the buildings within the region to the clickable list.
/// Buildings do not register themselves as they render, so this routine sweeps the building
/// list on their behalf. Buildings that are invisible in game are passed over.
/// </summary>
/// <param name="rect">The tactical view region to gather buildings from.</param>
void Tactical::Add_Buildings_To_Selectable(Rect rect)
{
	Point2D top_left;
	Point2D bottom_right;
	top_left.X = rect.X + TacPixelX;
	top_left.Y = rect.Y + TacPixelY;
	bottom_right.X = rect.X + TacPixelX + rect.Width;
	bottom_right.Y = rect.Y + TacPixelY + rect.Height;

	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass *bptr = Buildings[i];
		if (bptr->IsActive  && bptr->IsDown && !bptr->Class->IsInvisibleInGame) {
			Point2D point = Coord_To_Pixel_Absolute(bptr->PositionCoord);
			if (point.X >= top_left.X && point.X <= bottom_right.X && point.Y >= top_left.Y && point.Y <= bottom_right.Y) {
				Add_To_Selectables(bptr, point - Point2D(TacPixelX, TacPixelY));
			}
		}
	}
}


/// <summary>
/// Adds an object to the list of clickable objects.
/// Objects register themselves here as they render, which gives the click handler a cheap
/// list of what is on screen and where. An object drawn well outside the tactical view is
/// turned away.
/// </summary>
/// <param name="object">The object that has just been drawn.</param>
/// <param name="point">The pixel, relative to the tactical view, it was drawn at.</param>
/// <returns>bool; Was the object added to the list?</returns>
bool Tactical::Add_To_Selectables(ObjectClass * object, Point2D point)
{
	if (point.X >= -32 && point.X <= TacticalRect.Width + 32 && point.Y >= -32 && point.Y <= TacticalRect.Height + 32) {
		SelectableObjects.push_back({object, point + Point2D(TacPixelX, TacPixelY)});
		return(true);
	}
	return(false);
}


/// <summary>
/// Begins a rubber band selection at the point specified.
/// This routine is called when the player presses the mouse button down over the tactical
/// map. A band that is already in progress is left undisturbed.
/// </summary>
/// <param name="point">The pixel the drag started at.</param>
void Tactical::Start_Rubber_Band(Point2D const & point)
{
	if (RubberBandStart == Point2D(0, 0)) {
		RubberBandStart = point;
		RubberBandEnd = point;
	}
}


/// <summary>
/// Drags the loose corner of the rubber band to a new point.
/// This routine is called as the mouse moves. It is ignored unless a band is in progress.
/// </summary>
/// <param name="point">The pixel the mouse has been dragged to.</param>
void Tactical::Modify_Rubber_Band(Point2D const & point)
{
	if (RubberBandStart != Point2D(0, 0)) {
		RubberBandEnd = point;
	}
}


/// <summary>
/// Selects every object caught within the rubber band.
/// This routine is called when the player finishes the drag. The band is normalized into a
/// proper screen rectangle, handed to the region selector, and then cleared.
/// </summary>
/// <param name="select_callback">Routine to call for each object the band caught.</param>
void Tactical::Select_Rubber_Band(void (*select_callback)(ObjectClass * object))
{
	if (RubberBandStart != Point2D(0, 0)) {

		Point2D start = RubberBandStart;
		Point2D end = RubberBandEnd;

		/*
		**	Ensure that coordinate number one represents the upper left corner
		**	and coordinate number two represents the lower right corner.
		*/
		if (start.X > end.X) {
			std::swap(start.X, end.X);
		}
		if (start.Y > end.Y) {
			std::swap(start.Y, end.Y);
		}

		Select_These(Rect(start, end.X - start.X + 1, end.Y - start.Y + 1), select_callback);
		RubberBandStart = Point2D(0, 0);
	}
}


/// <summary>
/// Abandons the rubber band selection.
/// This routine throws the band away without selecting anything. Use Select_Rubber_Band
/// instead when the player has completed the drag in earnest.
/// </summary>
void Tactical::End_Rubber_Band(void)
{
	RubberBandStart = Point2D(0, 0);
	RubberBandEnd = Point2D(0, 0);
}


// The rubber band over a zoomed view, in display pixels: its loose corner on the mouse's own pixel instead of the
// whole map pixel under it, its lines as thin as they are at a zoom of one. What it selects still goes by map pixels.
static void Draw_Zoomed_Rubber_Band(Point2D const & start, Point2D const & end, UIBandBoxStyleType const & style)
{
	float end_x = end.X + 0.5f;
	float end_y = end.Y + 0.5f;
	if (MouseCursor != NULL) {
		float x = 0.0f;
		float y = 0.0f;
		Observer_Zoom_Screen_To_View_Exact(MouseCursor->Get_Mouse_Point(), x, y);
		if ((int)std::floor(x) == end.X && (int)std::floor(y) == end.Y) {
			end_x = x;
			end_y = y;
		}
	}

	float const line = std::max(1.0f, std::round(UnitInd_Scale())) / std::max(Camera_Zoom(), 1.0f);
	float const left = std::min(start.X + 0.5f, end_x);
	float const top = std::min(start.Y + 0.5f, end_y);
	float const right = std::max(start.X + 0.5f, end_x) + line;
	float const bottom = std::max(start.Y + 0.5f, end_y) + line;

	auto frame = [&](float x0, float y0, float x1, float y1, RGBClass const & color) {
		float const r = color.Get_Red() / 255.0f, g = color.Get_Green() / 255.0f, b = color.Get_Blue() / 255.0f;
		UnitInd_Rect(x0, y0, x1, y0 + line, r, g, b, 1.0f);
		UnitInd_Rect(x0, y1 - line, x1, y1, r, g, b, 1.0f);
		UnitInd_Rect(x0, y0 + line, x0 + line, y1 - line, r, g, b, 1.0f);
		UnitInd_Rect(x1 - line, y0 + line, x1, y1 - line, r, g, b, 1.0f);
	};
	bool const inner = style.IsThick && right - left > 2.0f * line && bottom - top > 2.0f * line;
	if (style.IsDropShadow) {
		frame(left + line, top + line, right + line, bottom + line, style.DropShadowColor);
		if (inner) {
			frame(left + 2.0f * line, top + 2.0f * line, right, bottom, style.DropShadowColor);
		}
	}
	RGBClass const border = style.HasColor ? style.Color : RGBClass(255, 255, 255);
	frame(left, top, right, bottom, border);
	if (inner) {
		frame(left + line, top + line, right - line, bottom - line, border);
	}
}


/// <summary>
/// Draws the rubber band selection rectangle.
/// This routine is called during the render pass while the player is dragging out a
/// multi-select box. Nothing is drawn if no band is being dragged.
/// </summary>
void Tactical::Draw_Rubber_Band(void)
{
	if (RubberBandStart != Point2D(0, 0)) {

		Point2D start = RubberBandStart;
		Point2D end = RubberBandEnd;

		/*
		**	Ensure that coordinate number one represents the upper left corner
		**	and coordinate number two represents the lower right corner.
		*/
		if (end.X < start.X) {
			std::swap(start.X, end.X);
		}
		if (end.Y < start.Y) {
			std::swap(start.Y, end.Y);
		}

		int w = (end.X - start.X) + 1;
		int h = (end.Y - start.Y) + 1;
		UIBandBoxStyleType const style = UIControls.Band_Box_Style();
		bool const zoomed = GpuSprite_Skip_Cpu && UnitInd_Is_Zoomed();
		if (!style.HasColor && !style.IsThick && !style.IsDropShadow && style.TintTransparency <= 0) {
			if (zoomed) {
				Draw_Zoomed_Rubber_Band(RubberBandStart, RubberBandEnd, style);
				return;
			}
			if (GpuSprite_Skip_Cpu) {
				auto const fcol = [&](int c) { return (float)c / 255.0f; };
				float const x0 = (float)start.X, y0 = (float)start.Y, x1 = (float)(start.X + w), y1 = (float)(start.Y + h);
				GpuPost_Add_Overlay_Rect(x0, y0, x1, y0 + 1.0f, fcol(255), fcol(255), fcol(255), 1.0f);
				GpuPost_Add_Overlay_Rect(x0, y1 - 1.0f, x1, y1, fcol(255), fcol(255), fcol(255), 1.0f);
				GpuPost_Add_Overlay_Rect(x0, y0, x0 + 1.0f, y1, fcol(255), fcol(255), fcol(255), 1.0f);
				GpuPost_Add_Overlay_Rect(x1 - 1.0f, y0, x1, y1, fcol(255), fcol(255), fcol(255), 1.0f);
				return;
			}
			int color = NormalDrawer->Convert_Pixel(15);
			Rect rect(start, w, h);
			LogicalSurface->Draw_Rect(TacticalRect, rect, color);
			return;
		}

		if (style.TintTransparency > 0) {
			int const ambient = (Scen != NULL) ? Scen->CurrentAmbientLight : 100;
			BandBoxStyle::Rgb const tint = BandBoxStyle::Interpolate_Tint(
				{style.TintColorDark.Get_Red(), style.TintColorDark.Get_Green(), style.TintColorDark.Get_Blue()},
				{style.TintColorLight.Get_Red(), style.TintColorLight.Get_Green(), style.TintColorLight.Get_Blue()},
				ambient);
			// Fill_Rect_Trans expects absolute surface coordinates, unlike Draw_Rect below.
			Rect const fill_abs = Intersect(TacticalRect, Rect(start.X + TacticalRect.X, start.Y + TacticalRect.Y, w, h));
			if (fill_abs.Is_Valid()) {
				LogicalSurface->Fill_Rect_Trans(fill_abs, RGBClass(tint.R, tint.G, tint.B), static_cast<unsigned int>(style.TintTransparency));
			}
		}

		if (zoomed) {
			Draw_Zoomed_Rubber_Band(RubberBandStart, RubberBandEnd, style);
			return;
		}
		BandBoxStyle::Geometry const geo = BandBoxStyle::Build_Geometry(start.X, start.Y, w, h, style.IsThick, style.IsDropShadow);
		if (GpuSprite_Skip_Cpu) {
			auto emit_box = [](BandBoxStyle::Geometry::Box const & box, RGBClass const & c) {
				float const x0 = (float)box.X, y0 = (float)box.Y, x1 = (float)(box.X + box.W), y1 = (float)(box.Y + box.H);
				float const r = c.Get_Red() / 255.0f, g = c.Get_Green() / 255.0f, b = c.Get_Blue() / 255.0f;
				GpuPost_Add_Overlay_Rect(x0, y0, x1, y0 + 1.0f, r, g, b, 1.0f);
				GpuPost_Add_Overlay_Rect(x0, y1 - 1.0f, x1, y1, r, g, b, 1.0f);
				GpuPost_Add_Overlay_Rect(x0, y0, x0 + 1.0f, y1, r, g, b, 1.0f);
				GpuPost_Add_Overlay_Rect(x1 - 1.0f, y0, x1, y1, r, g, b, 1.0f);
			};
			for (int i = 0; i < geo.ShadowCount; i++) {
				emit_box(geo.Shadows[i], style.DropShadowColor);
			}
			RGBClass const bcol = style.HasColor ? style.Color : RGBClass(255, 255, 255);
			for (int i = 0; i < geo.BorderCount; i++) {
				emit_box(geo.Borders[i], bcol);
			}
			return;
		}
		if (geo.ShadowCount > 0) {
			int const shadow_color = DSurface::Build_Hicolor_Pixel(style.DropShadowColor);
			for (int i = 0; i < geo.ShadowCount; i++) {
				BandBoxStyle::Geometry::Box const & box = geo.Shadows[i];
				LogicalSurface->Draw_Rect(TacticalRect, Rect(box.X, box.Y, box.W, box.H), shadow_color);
			}
		}

		int const border_color = style.HasColor
			? DSurface::Build_Hicolor_Pixel(style.Color)
			: NormalDrawer->Convert_Pixel(15);
		for (int i = 0; i < geo.BorderCount; i++) {
			BandBoxStyle::Geometry::Box const & box = geo.Borders[i];
			LogicalSurface->Draw_Rect(TacticalRect, Rect(box.X, box.Y, box.W, box.H), border_color);
		}
	}
}


/*
 * FACING_N		-> FACING_N
 * FACING_NE	-> FACING_N
 * FACING_E		-> FACING_E
 * FACING_SE	-> FACING_SE
 * FACING_S		-> FACING_S
 * FACING_SW	-> FACING_SW
 * FACING_W		-> FACING_N
 * FACING_NW	-> FACING_N
 * no move		-> FACING_NONE
 */

/// <summary>
/// Determines the direction the map is actually able to scroll in.
/// This routine is used by the scroll handler so that the view slides along the edge of the
/// map rather than stopping dead when only part of the requested movement is possible.
/// </summary>
/// <param name="dir">The direction the view has been asked to scroll in.</param>
/// <returns>Returns with the direction the view can scroll in, or FACING_NONE if it cannot
/// move at all.</returns>
FacingType Tactical::Scroll_Dir(FacingType dir)
{
	static Point2D _scroll[FACING_COUNT] = 	{
		Point2D(0, -1),
		Point2D(1, -1),
		Point2D(1, 0),
		Point2D(1, 1),
		Point2D(0, 1),
		Point2D(-1, 1),
		Point2D(-1, 0),
		Point2D(-1, -1)
	};

	static FacingType _newdir[9] = {
		FACING_NW, FACING_N, FACING_NE,
		FACING_W, FACING_NONE, FACING_E,
		FACING_SW, FACING_S, FACING_SE
	};

	Point2D oldpos = TacticalCoord;
	Point2D newpos = oldpos + _scroll[dir];

	if (newpos != oldpos) {
		Point2D diff = TacticalCoord - Clamp_Pixel_To_Tactical(newpos);
		return(_newdir[(diff.Y + 1) * 3 + diff.X + 1]);
	}
	return(dir);
}


/// This is a stub that hands back the cell it was given.

/// <summary>
/// Fetches the cell that the mouse cursor should settle on.
/// This routine is called by the cursor placement code with the cell under the mouse and a
/// list of candidates to consider alongside it.
/// </summary>
/// <returns>Returns with the cell chosen.</returns>
Cell Tactical::Clamp_Cursor_To_Tactical(Cell const & cell, Cell const * list)
{
	return(cell);
}


void Tactical::Noop(int)
{

}


/// <summary>
/// Fetches the object that the player has clicked on.
/// This routine picks the closest eligible object to the pixel specified. Objects in limbo
/// are ignored, as is any cloaked object the player has no business seeing. When nothing
/// suitable is near enough, the occupier of the cell under the pixel is returned instead.
/// </summary>
/// <param name="point">The pixel, relative to the tactical view, that was clicked on.</param>
/// <returns>Returns with a pointer to the object found, or NULL if there is nothing
/// there.</returns>
ObjectClass * Tactical::Get_Selectable_Object(Point2D const & point)
{
	ObjectClass * best = NULL;
	unsigned int bestdist = -1;
	unsigned int nearest = -1;

	Point2D pixel;
	pixel.X = point.X + TacPixelX;
	pixel.Y = point.Y + TacPixelY;

	for (int index = 0; index < (int)SelectableObjects.size(); index++) {
		Selectable & sel = SelectableObjects[index];
		ObjectClass * obj = sel.Object;

		if (obj != NULL) {

			TechnoClass const * tech = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)obj);
			bool pass = false;

			if (tech != NULL) {
				if (obj->IsActive && !tech->IsInLimbo) {
					if (tech->Visual_Character() != VISUAL_HIDDEN && !Wildlife::Is_Hidden(tech)) {
						pass = true;
					}
				}
			}

			if (tech == NULL) {
				if (obj->Class_Of() != NULL && obj->Class_Of()->RTTI == RTTI_TERRAINTYPE) {
					TerrainTypeClass * type = (TerrainTypeClass *)obj->Class_Of();
					if (type->IsVeinhole) {
						pass = true;
					}
				}
			}

			if (pass) {
				Point2D pos = sel.Position - pixel;
				unsigned int dist = int(double(pos.X * pos.X) + double(pos.Y * pos.Y) * 0.5);
				if (dist < 200 && (dist < bestdist || (_IsoSortActive && dist <= nearest + 8))) {
					best = obj;
					bestdist = dist;
				}
				if (dist < nearest) {
					nearest = dist;
				}
			}
		}
	}
	if (best != NULL) {
		return(best);
	}

	Cell cell = Pixel_To_Cell(TacticalRect.Top_Left() + point);
	for (ObjectClass * occupier = Map[cell].Cell_Solid_Occupier(); occupier != NULL; occupier = occupier->Next) {
		TechnoClass const * occupier_tech = Dynamic_Cast<TechnoClass const *>((AbstractClass const *)occupier);
		if (occupier_tech == NULL || (occupier_tech->Visual_Character() != VISUAL_HIDDEN && !Wildlife::Is_Hidden(occupier_tech))) {
			return(occupier);
		}
	}
	return(NULL);
}


/// <summary>
/// Removes the target from the list of clickable objects.
/// This routine is called when an object leaves the game, so that the click handler cannot
/// hand back a pointer to something that no longer exists.
/// </summary>
void Tactical::Detach(AbstractClass const * target, bool all)
{
	MovePreview::Detach(target);
	for (int index = 0; index < (int)SelectableObjects.size(); index++) {
		Selectable & sel = SelectableObjects[index];
		if (sel.Object == (ObjectClass *)target) {
			sel.Object = NULL;
		}
	}
}


/***********************************************************************************************
 * DisplayClass::Select_These -- All selectable objects in region are selected.                *
 *                                                                                             *
 *    Use this routine to simultaneously select all objects within the coordinate region       *
 *    specified. This routine is used by the multi-select rubber band handler.                 *
 *                                                                                             *
 * INPUT:   coord1   -- Coordinate of one corner of the selection region.                      *
 *                                                                                             *
 *          coord2   -- The opposite corner of the selection region.                           *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   01/19/1995 JLB : Created.                                                                 *
 *   04/25/1995 JLB : Limited to non-building type.                                            *
 *   03/06/1996 JLB : Allows selection of aircraft with bounding box.                          *
 *=============================================================================================*/
void Bandbox_Selection_Callback(ObjectClass * object);

namespace {
	bool Is_Harvester_Unit(ObjectClass const * object)
	{
		UnitClass const * unit = (object != NULL && object->RTTI == RTTI_UNIT) ? static_cast<UnitClass const *>(object) : NULL;
		return(unit != NULL && unit->Class != NULL && (unit->Class->IsToHarvest || unit->Class->IsToVeinHarvest));
	}

	bool Is_Type_Band_Filtered(ObjectClass const * object)
	{
		return(object != NULL && object->Is_Techno() && static_cast<TechnoClass const *>(object)->TClass != NULL && static_cast<TechnoClass const *>(object)->TClass->IsFilterFromBandBoxSelection);
	}

	bool Is_Band_Filtered_Object(ObjectClass const * object)
	{
		return(GroupSelect::Is_Filtered(Options.FilterBandBoxSelection, Is_Type_Band_Filtered(object), Options.BoxSelectSkipsHarvesters, Is_Harvester_Unit(object)));
	}

	// Would a band box select this object, matching Bandbox_Selection_Callback and ObjectClass::Select?
	bool Is_Band_Selectable(ObjectClass const * object)
	{
		if (object == NULL || !object->IsActive || object->IsInLimbo) {
			return(false);
		}
		if (!Debug_Map && Session.Type != GAME_NORMAL && PlayerPtr != NULL && PlayerPtr->IsObserver) {
			return(false);
		}
		if (Map.PendingObject != NULL) {
			return(false);
		}
		HouseClass * house = object->Owner_HouseClass();
		if (house == NULL || !house->Is_Player_Control() || object->Class_Of() == NULL || !object->Class_Of()->IsSelectable) {
			return(false);
		}
		if (!Debug_Map && object->Can_Player_Move() && object->Is_Techno() && static_cast<TechnoClass const *>(object)->IsALoaner) {
			return(false);
		}
		if (object->RTTI == RTTI_BUILDING) {
			BuildingTypeClass const * type = static_cast<BuildingClass const *>(object)->Class;
			return(type != NULL && type->UndeploysInto != NULL && !type->IsConstructionYard && !type->IsMobileWar);
		}
		return(true);
	}

	bool Is_Band_Alt_Held(void)
	{
		return(Keyboard != NULL && (Keyboard->Down(KN_LALT) || Keyboard->Down(KN_RALT)));
	}
}


/// <summary>
/// Reports whether the rubber band holds anything that closing it would select.
/// </summary>
bool Tactical::Rubber_Band_Holds_Unit(void) const
{
	if (RubberBandStart == Point2D(0, 0)) {
		return(false);
	}

	Point2D const start(std::min(RubberBandStart.X, RubberBandEnd.X), std::min(RubberBandStart.Y, RubberBandEnd.Y));
	Point2D const end(std::max(RubberBandStart.X, RubberBandEnd.X), std::max(RubberBandStart.Y, RubberBandEnd.Y));
	Rect const rect(start, end.X - start.X + 1, end.Y - start.Y + 1);

	for (Selectable const & entry : SelectableObjects) {
		ObjectClass const * obj = entry.Object;
		if (!Is_Band_Selectable(obj) || !rect.Is_Point_Within(entry.Position - Point2D(TacPixelX, TacPixelY))) {
			continue;
		}
		return(true);
	}
	return(false);
}


void Tactical::Select_These(Rect const & rect, void (*select_callback)(ObjectClass * object))
{
	struct RestoreVoiceGuard {
		~RestoreVoiceGuard() { AllowVoice = true; }
	} restore_voice;

	AllowVoice = true;

	if (!rect.Is_Valid()) {
		return;
	}

	if (select_callback == Bandbox_Selection_Callback) {
		struct BandCandidate {
			TargetClass Target;
			bool Filtered;
		};

		std::vector<BandCandidate> candidates;
		for (Selectable const & sel : SelectableObjects) {
			ObjectClass * obj = sel.Object;
			if (!Is_Band_Selectable(obj)) {
				continue;
			}
			Point2D const pos = sel.Position - Point2D(TacPixelX, TacPixelY);
			if (!rect.Is_Point_Within(pos)) {
				continue;
			}
			candidates.push_back({TargetClass(obj), Is_Band_Filtered_Object(obj)});
		}

		bool has_existing = false;
		bool existing_has_filtered = false;
		for (int index = 0; index < CurrentObject.Count(); index++) {
			ObjectClass const * obj = CurrentObject[index];
			if (obj == NULL || !obj->IsActive) {
				continue;
			}
			HouseClass * hptr = obj->Owner_HouseClass();
			if (hptr == NULL || !hptr->Is_Player_Control()) {
				continue;
			}
			has_existing = true;
			if (Is_Band_Filtered_Object(obj)) {
				existing_has_filtered = true;
				break;
			}
		}

		bool const sweep_has_unfiltered = GroupSelect::Sweep_Has_Unfiltered(candidates, [](BandCandidate const & c) {
			return(c.Filtered ? GroupSelect::Kind::FILTERED : GroupSelect::Kind::UNFILTERED);
		});
		bool const skip_filtered = GroupSelect::Skips_Filtered(Is_Band_Alt_Held(), has_existing, existing_has_filtered, sweep_has_unfiltered);

		GroupSelect::Run_Band_Selection(
			candidates,
			skip_filtered,
			[](BandCandidate const & c) { return(c.Filtered); },
			[](BandCandidate const & c) {
				ObjectClass * obj = c.Target.As_Object();
				if (obj == NULL || !Is_Band_Selectable(obj) || obj->IsSelected) {
					return(false);
				}
				return(obj->Select());
			},
			[](BandCandidate const & c) {
				TechnoClass * techno = c.Target.As_Techno();
				return(techno != NULL && techno->IsActive && !techno->IsInLimbo && techno->IsSelected && techno->House != NULL && techno->House->Is_Player_Control());
			},
			[](BandCandidate const & c) {
				TechnoClass * techno = c.Target.As_Techno();
				if (techno != NULL) {
					techno->Response_Select();
				}
			},
			[](bool allow) { AllowVoice = allow; });
		return;
	}

	/*
	 * Sweep through all selectable objects and select the ones within the
	 * bounding box.
	 */
	for (int index = 0; index < (int)SelectableObjects.size(); index++) {
		Selectable & sel = SelectableObjects[index];
		ObjectClass * obj = sel.Object;

		if (obj == NULL || !obj->IsActive) {
			continue;
		}

		Point2D pos = sel.Position - Point2D(TacPixelX, TacPixelY);

		/*
		**	Only try to select objects that are owned by the player, are allowed to be
		**	selected, and are within the bounding box.
		*/
		if (!rect.Is_Point_Within(pos)) {
			continue;
		}

		if (select_callback == NULL) {

			bool force = false;

			if (obj->RTTI == RTTI_BUILDING) {
				BuildingTypeClass * type = ((BuildingClass *)obj)->Class;
				if (type->UndeploysInto && !type->IsConstructionYard) {
					force = true;
				}
			}

			HouseClass * hptr = obj->Owner_HouseClass();
			if (hptr != NULL && hptr->Is_Player_Control() &&
				obj->Class_Of()->IsSelectable &&
				(obj->RTTI != RTTI_BUILDING || force)) {
				if (obj->Select()) {
					AllowVoice = false;
				}
			}
		} else {
			select_callback(sel.Object);
		}
	}
}


/***********************************************************************************************
 * DisplayClass::Flag_Cell -- Flag the specified cell to be redrawn.                           *
 *                                                                                             *
 *    This will flag the cell to be redrawn.                                                   *
 *                                                                                             *
 * INPUT:   cell  -- The cell to be flagged.                                                   *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   10/20/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
void Tactical::Flag_Cell(CellClass & cell)
{
	if (Map.DrawFlags == GS_REDRAW_DIRTY && cell.LastRedrawFrame != Frame && cell.IsMapped) {
		cell.LastRedrawFrame = Frame;

		Coord coord = cell.Cell_Coord();

		Coord ground = Coord(coord.X, coord.Y, 0);

		Point2D pixel;
		if (cell.IsMapped && cell.IsVisible) {
			Coord_To_Pixel(ground, pixel);
		} else {
			pixel = Coord_To_Pixel_Absolute(ground);
			pixel -= Point2D(TacPixelX, TacPixelY);
		}

		if (pixel.X >= TacticalRect.X - ISO_TILE_PIXEL_W / 2
			&& pixel.Y >= -ISO_TILE_PIXEL_H
			&& pixel.X <= TacticalRect.X + TacticalRect.Width + ISO_TILE_PIXEL_W / 2
			&& pixel.Y <= TacticalRect.Y + TacticalRect.Height + ISO_TILE_PIXEL_H / 2) {

			CellRedraw.push_back(&cell);
			IsToRedraw = true;
		}
	}
}


/// <summary>
/// Discards every registered dirty rectangle.
/// This routine is called when a new map is being brought up, so that nothing left over
/// from the previous one is repainted over it.
/// </summary>
void Tactical::Reset_Dirty_Rectangles(void)
{
	while (DirtyAreas.Count() > 0) {
		DirtyAreas.Delete_Index(0);
	}
}


/// <summary>
/// Draws rally point lines for the player's selected production buildings. For every selected,
/// player-owned factory that has a rally point assigned, a green dashed line is drawn from the
/// building to its rally point cell. Rally points that fall under a high bridge are raised by
/// the bridge height so the line terminates at the correct screen position.
/// </summary>
/// <param name="inshroud">Should the line be drawn through shrouded/unmapped cells?</param>
void Tactical::Draw_Rally_Points(bool inshroud)
{
	bool const gpu_vector = GpuSprite_Skip_Cpu && GpuPost_Overlay_Available();
	if (gpu_vector && !inshroud) {
		// Post-zoom GPU vector overlay draws once on the post-shroud pass covering both visible and shrouded segments.
		return;
	}

	bool pattern[WaypointLine::PATTERN_LENGTH];
	WaypointLine::Copy_Dash_Pattern(pattern);

	unsigned const clock = Spawner_Render_Clock_Ms();
	int const phase = WaypointLine::Dash_Phase(clock, WaypointLine::RALLY_STEP_MS);
	float const slide = WaypointLine::Dash_Slide(clock, WaypointLine::RALLY_STEP_MS);
	unsigned const line_color = DSurface::Build_Hicolor_Pixel(0, 255, 0);
	unsigned const shadow_color = DSurface::Build_Hicolor_Pixel(0, 0, 0);

	for (int index = CurrentObject.Count() - 1; index >= 0; index--) {

		ObjectClass * object = CurrentObject[index];

		/*
		 * Only player-owned, selected, factory buildings with an assigned rally
		 * point (and not currently deconstructing) should display a rally line.
		 */
		if (object->What_Am_I() != RTTI_BUILDING) {
			continue;
		}

		BuildingClass * building = (BuildingClass *)object;

		if (!building->IsActive) {
			continue;
		}

		if (!building->IsSelected) {
			continue;
		}

		if (building->House != PlayerPtr) {
			continue;
		}

		if (!building->Is_Move_Override()) {
			continue;
		}

		if (building->ArchiveTarget == NULL) {
			continue;
		}

		if (building->CurrentMission == MISSION_DECONSTRUCTION) {
			continue;
		}

		/*
		 * Compute the screen-space start point at the building's center.
		 */
		Point2D start;
		Coord_To_Pixel(building->Center_Coord(), start);
		start += Point2D(TacticalRect.X, TacticalRect.Y);

		/*
		 * Compute the screen-space end point at the rally point. Snap the rally
		 * coordinate to the ground height and lift it onto the bridge if needed.
		 */
		Coord rally = building->ArchiveTarget->Center_Coord();
		rally.Z = Map.Get_Height_GL(rally);
		if (Map[rally].IsUnderBridge && !Map[rally].Is_Overlay_Elevated_Rail()) {
			rally.Z += Map[rally].Bridge_Height_Leptons(rally);
		}

		Point2D end;
		Coord_To_Pixel(rally, end);
		end += Point2D(TacticalRect.X, TacticalRect.Y);

		/*
		 * Clip each shifted stroke pass to the tactical view and draw the shadowed marching green dash.
		 */
		if (gpu_vector) {
			float const ox = (float)TacticalRect.X;
			float const oy = (float)TacticalRect.Y;
			float const s = UnitInd_Scale();
			float const half_w = 0.75f * s;
			for (WaypointLine::StrokePass const & pass : WaypointLine::STROKE_PASSES) {
				Point2D seg_start(start.X, start.Y + pass.Dy);
				Point2D seg_end(end.X, end.Y + pass.Dy);
				if (!Clip_Line_To_Rect(seg_start, seg_end, TacticalRect)) {
					continue;
				}
				float const r = 0.0f;
				float const g = pass.IsShadow ? 0.0f : 1.0f;
				float const b = 0.0f;
				float const a = pass.IsShadow ? 0.85f : 1.0f;
				float const dx = (float)(seg_end.X - seg_start.X);
				float const dy = (float)(seg_end.Y - seg_start.Y);
				int const steps = std::max(1, (int)std::max(std::fabs(dx), std::fabs(dy)));
				int run_start = -2;		// Step -1 is the dash that is sliding in at the start.
				for (int step = -1; step <= steps; step++) {
					bool const on = (step < steps) && pattern[(step + phase + WaypointLine::PATTERN_LENGTH) % WaypointLine::PATTERN_LENGTH];
					if (on && run_start < -1) {
						run_start = step;
					} else if (!on && run_start >= -1) {
						float const t0 = std::max((float)run_start + slide, 0.0f) / (float)steps;
						float const t1 = std::min((float)step + slide, (float)steps) / (float)steps;
						UnitInd_Line(seg_start.X + dx * t0 - ox + 0.5f, seg_start.Y + dy * t0 - oy + 0.5f,
							seg_start.X + dx * t1 - ox + 0.5f, seg_start.Y + dy * t1 - oy + 0.5f, half_w, r, g, b, a);
						run_start = -2;
					}
				}
			}
			// Crisp post-zoom rally point endpoint marker when the rally end lies inside the tactical view.
			if (end.X >= TacticalRect.X && end.X < TacticalRect.X + TacticalRect.Width
				&& end.Y >= TacticalRect.Y && end.Y < TacticalRect.Y + TacticalRect.Height) {
				float const rx = (float)end.X - ox + 0.5f;
				float const ry = (float)end.Y - oy + 0.5f;
				UnitInd_Marker(rx, ry, 3.0f * s, 0.0f, 0.0f, 0.0f, 0.9f);
				UnitInd_Marker(rx, ry, 2.0f * s, 0.0f, 1.0f, 0.0f, 1.0f);
			}
			continue;
		}

		for (WaypointLine::StrokePass const & pass : WaypointLine::STROKE_PASSES) {
			Point2D seg_start(start.X, start.Y + pass.Dy);
			Point2D seg_end(end.X, end.Y + pass.Dy);
			if (Clip_Line_To_Rect(seg_start, seg_end, TacticalRect)) {
				Video_Ui_Scope_Line(seg_start.X, seg_start.Y, seg_end.X, seg_end.Y, WaypointLine::UI_SCOPE_PAD);	// Interface (the caller holds the scope).
				unsigned const stroke_color = pass.IsShadow ? shadow_color : line_color;
				LogicalSurface->Draw_Masked_Dashed_Line(seg_start, seg_end, stroke_color, pattern, phase, inshroud);
			}
		}
	}
}


/// <summary>
/// Draws the local player's waypoint paths over the tactical view.
/// Each waypoint on screen is marked with the waypoint cursor and its number within the
/// path, and consecutive waypoints are joined by a line. The path the player currently has
/// selected is drawn with an animated dashed line so it stands out from the rest.
/// </summary>
/// <param name="inshroud">Draw the waypoints under shroud rather than the visible ones?</param>
void Tactical::Draw_Waypoints(bool inshroud)
{
	bool pattern[WaypointLine::PATTERN_LENGTH];
	WaypointLine::Copy_Dash_Pattern(pattern);

	unsigned const clock = Spawner_Render_Clock_Ms();
	int phase = WaypointLine::Dash_Phase(clock, WaypointLine::WAYPOINT_STEP_MS);
	float const slide = WaypointLine::Dash_Slide(clock, WaypointLine::WAYPOINT_STEP_MS);
	int frame = Map.Get_Mouse_Start_Frame(MOUSE_WAYPOINT);
	frame += WaypointAnimCounter % Map.Get_Mouse_Frame_Count(MOUSE_WAYPOINT);

	if (Debug_Map) {
		return;
	}

	bool const gpu_vector = GpuSprite_Skip_Cpu && GpuPost_Overlay_Available();

	/*
	 * The animated dashed-line drawer cycles a few entries near the start of the mouse
	 * drawer's translation table to make the line "march". Preserve those entries up front
	 * and restore them once every path has been drawn.
	 */
	int * dashtable = (int *)((unsigned short *)MouseDrawer->Get_Translate_Table() + 1);
	int dashsave0 = dashtable[0];
	int dashsave1 = dashtable[1];
	int dashsave2 = dashtable[2];
	int dashsave3 = dashtable[3];

	ShapeSet const * mouseshapes = (ShapeSet const *)MixFileClass::Retrieve("MOUSE.SHP");
	ColorScheme * label_scheme = Fetch_Scheme_By_Name("White");
	if (label_scheme == NULL) {
		label_scheme = ColorSchemes[LTGREY];
	}
	unsigned const line_color = MouseDrawer->Convert_Pixel(3);
	unsigned const shadow_color = DSurface::Build_Hicolor_Pixel(0, 0, 0);

	// Decode 16-bit hicolor pixel into normalized RGB for GPU vector waypoint paths.
	auto decode_hicolor = [](unsigned pixel, float & r, float & g, float & b) {
		static unsigned mask[3] = {};
		static int shift[3] = {};
		static int bits[3] = {};
		static bool probed = false;
		if (!probed) {
			unsigned const probe[3] = {
				(unsigned)DSurface::Build_Hicolor_Pixel(255, 0, 0),
				(unsigned)DSurface::Build_Hicolor_Pixel(0, 255, 0),
				(unsigned)DSurface::Build_Hicolor_Pixel(0, 0, 255)
			};
			for (int ch = 0; ch < 3; ++ch) {
				mask[ch] = probe[ch] & 0xFFFFu;
				shift[ch] = 0;
				while (shift[ch] < 16 && !((mask[ch] >> shift[ch]) & 1u)) shift[ch]++;
				bits[ch] = 0;
				while (shift[ch] + bits[ch] < 16 && ((mask[ch] >> (shift[ch] + bits[ch])) & 1u)) bits[ch]++;
			}
			probed = true;
		}
		auto ch_f = [&](int ch) -> float {
			if (bits[ch] <= 0) return 1.0f;
			unsigned const v = (pixel & mask[ch]) >> shift[ch];
			unsigned const maxv = (1u << bits[ch]) - 1u;
			return (maxv > 0u) ? (float)v / (float)maxv : 1.0f;
		};
		r = ch_f(0);
		g = ch_f(1);
		b = ch_f(2);
	};

	for (PathType path = PATH_FIRST; path < PATH_COUNT; path++) {
		PlayerPtr->Ensure_Path(path);

		int count = PlayerPtr->Paths[path]->Waypoint_Count();
		if (count != 0) {
			Map.Update_Waypoint_Color(path);
		}
		float path_r = 0.95f, path_g = 0.95f, path_b = 0.95f;
		if (gpu_vector && count != 0) {
			decode_hicolor(MouseDrawer->Convert_Pixel(3), path_r, path_g, path_b);
		}

		for (int index = 0; index < count; index++) {
			WaypointClass * waypoint = PlayerPtr->Paths[path]->Get_Waypoint(index);

			Point2D pixel;

			/*
			 * The waypoint cursor itself is drawn only when the waypoint lies within the
			 * (generously padded) view and on the requested side of the shroud.
			 */
			bool onscreen = false;
			if (Coord_To_Pixel(waypoint->Location, pixel)) {
				if (inshroud) {
					onscreen = Map.Is_Shrouded_Apparent(waypoint->Location);
				} else {
					onscreen = !Map.Is_Shrouded_Apparent(waypoint->Location);
				}
			}

			pixel.Y += TacticalRect.Y;

			if (onscreen) {
				static char buffer[4];
				sprintf(buffer, "%d", index);
				if (gpu_vector) {
					float const s = UnitInd_Scale();
					float const wx = (float)pixel.X + 0.5f;
					float const wy = (float)(pixel.Y - TacticalRect.Y) + 0.5f;
					float const r_dia = (path == PlayerPtr->SelectedPath ? 5.5f : 4.5f) * s;
					float const line_h = 0.85f * s;
					float const out_h = 1.65f * s;
					// Crisp post-zoom display-space diamond node anchored to the waypoint world pixel.
					float const dx[4] = { 0.0f, r_dia, 0.0f, -r_dia };
					float const dy[4] = { -r_dia * 0.6f, 0.0f, r_dia * 0.6f, 0.0f };
					for (int e = 0; e < 4; ++e) {
						int const ne = (e + 1) & 3;
						UnitInd_Anchored_Line(wx, wy, dx[e], dy[e], dx[ne], dy[ne], out_h, 0.0f, 0.0f, 0.0f, 0.9f);
					}
					for (int e = 0; e < 4; ++e) {
						int const ne = (e + 1) & 3;
						UnitInd_Anchored_Line(wx, wy, dx[e], dy[e], dx[ne], dy[ne], line_h, path_r, path_g, path_b, 1.0f);
					}
					UnitInd_Marker(wx, wy, 1.6f * s, 0.0f, 0.0f, 0.0f, 0.9f);
					UnitInd_Marker(wx, wy, 1.0f * s, path_r, path_g, path_b, 1.0f);
					Point2D const label_anchor(pixel.X, pixel.Y - TacticalRect.Y);
					if (!UnitInd_Text(label_anchor, buffer, 0xF4F8FCu, 10.5f, 1, 0.5f, -14.0f * s)) {
						Video_Ui_Scope_Rect(TacticalRect.X + pixel.X - 24, pixel.Y - 36, 48, 32);
						Simple_Text_Print(buffer, *LogicalSurface, TacticalRect, Point2D(pixel.X - 1, pixel.Y - (TacticalRect.Y + 1) - 25), label_scheme, 0, (TextPrintType)(TPF_CENTER | TPF_EFNT | TPF_FULLSHADOW), 1);
					}
				} else {
					Video_Ui_Scope_Rect(TacticalRect.X + pixel.X - 40, pixel.Y - 72, 80, 112);	// Cursor and number: interface (the caller holds the scope).
					Point2D cursor(pixel.X, pixel.Y - (TacticalRect.Y + 1));
					Draw_Shape(*LogicalSurface, *MouseDrawer, mouseshapes, frame, cursor, TacticalRect, (ShapeFlags_Type)(SHAPE_CENTER | SHAPE_WIN_REL));

					Point2D label(pixel.X - 1, pixel.Y - (TacticalRect.Y + 1) - 25);
					Simple_Text_Print(buffer, *LogicalSurface, TacticalRect, label, label_scheme, 0, (TextPrintType)(TPF_CENTER | TPF_EFNT | TPF_FULLSHADOW), 1);
				}
			}

			/*
			 * Join this waypoint to the next one in the path with shadowed, clipped lines.
			 */
			WaypointClass * next = PlayerPtr->Paths[path]->Get_Next_Waypoint(waypoint);
			if (next != NULL) {
				Point2D nextpixel;
				Coord_To_Pixel(next->Location, nextpixel);
				nextpixel.Y += TacticalRect.Y;

				if (gpu_vector) {
					if (inshroud) {
						float const ox = (float)TacticalRect.X;
						float const oy = (float)TacticalRect.Y;
						float const s = UnitInd_Scale();
						float const half_w = 0.75f * s;
						int next_phase = phase;
						bool have_phase = false;
						for (WaypointLine::StrokePass const & pass : WaypointLine::STROKE_PASSES) {
							Point2D seg_start(pixel.X + TacticalRect.X, pixel.Y + pass.Dy);
							Point2D seg_end(nextpixel.X + TacticalRect.X, nextpixel.Y + pass.Dy);
							if (!Clip_Line_To_Rect(seg_start, seg_end, TacticalRect)) {
								continue;
							}
							float const r = pass.IsShadow ? 0.0f : path_r;
							float const g = pass.IsShadow ? 0.0f : path_g;
							float const b = pass.IsShadow ? 0.0f : path_b;
							float const a = pass.IsShadow ? 0.85f : 1.0f;
							if (path == PlayerPtr->SelectedPath) {
								float const dx = (float)(seg_end.X - seg_start.X);
								float const dy = (float)(seg_end.Y - seg_start.Y);
								int const steps = std::max(1, (int)std::max(std::fabs(dx), std::fabs(dy)));
								int run_start = -2;		// Step -1 is the dash that is sliding in at the start.
								for (int step = -1; step <= steps; step++) {
									bool const on = (step < steps) && pattern[(step + phase + WaypointLine::PATTERN_LENGTH) % WaypointLine::PATTERN_LENGTH];
									if (on && run_start < -1) {
										run_start = step;
									} else if (!on && run_start >= -1) {
										float const t0 = std::max((float)run_start + slide, 0.0f) / (float)steps;
										float const t1 = std::min((float)step + slide, (float)steps) / (float)steps;
										UnitInd_Line(seg_start.X + dx * t0 - ox + 0.5f, seg_start.Y + dy * t0 - oy + 0.5f,
											seg_start.X + dx * t1 - ox + 0.5f, seg_start.Y + dy * t1 - oy + 0.5f, half_w, r, g, b, a);
										run_start = -2;
									}
								}
								if (pass.Dy == 0 || !have_phase) {
									next_phase = (phase + steps) % WaypointLine::PATTERN_LENGTH;
									have_phase = true;
								}
							} else {
								UnitInd_Line((float)seg_start.X - ox + 0.5f, (float)seg_start.Y - oy + 0.5f,
									(float)seg_end.X - ox + 0.5f, (float)seg_end.Y - oy + 0.5f, half_w, r, g, b, a);
							}
						}
						if (path == PlayerPtr->SelectedPath && have_phase) {
							phase = next_phase;
						}
					}
					continue;
				}

				int next_phase = phase;
				bool have_phase = false;
				for (WaypointLine::StrokePass const & pass : WaypointLine::STROKE_PASSES) {
					Point2D seg_start(pixel.X, pixel.Y + pass.Dy);
					Point2D seg_end(nextpixel.X, nextpixel.Y + pass.Dy);
					if (Clip_Line_To_Rect(seg_start, seg_end, TacticalRect)) {
						Video_Ui_Scope_Line(seg_start.X, seg_start.Y, seg_end.X, seg_end.Y, WaypointLine::UI_SCOPE_PAD);
						unsigned const stroke_color = pass.IsShadow ? shadow_color : line_color;
						if (path == PlayerPtr->SelectedPath) {
							int const result = LogicalSurface->Draw_Masked_Dashed_Line(
								seg_start, seg_end, stroke_color, pattern, phase, inshroud);
							if (pass.Dy == 0 || !have_phase) {
								next_phase = result;
								have_phase = true;
							}
						} else {
							LogicalSurface->Draw_Masked_Line(seg_start, seg_end, stroke_color, inshroud);
						}
					}
				}
				if (path == PlayerPtr->SelectedPath && have_phase) {
					phase = next_phase;
				}
			}
		}
	}

	/*
	 * Restore the translation table entries the dashed-line drawer animated.
	 */
	dashtable[0] = dashsave0;
	dashtable[1] = dashsave1;
	dashtable[2] = dashsave2;
	dashtable[3] = dashsave3;
}


/// <summary>
/// Draws the cell occupier and object list links.
/// This routine is a debugging aid that joins each cell to the object occupying it, on the
/// ground and on any bridge above it, and chains together the objects that share a cell.
/// </summary>
void Tactical::Debug_Draw_Occupier_Links(void)
{
	Map.Reset_Iterator();
	CellClass *cellptr = Map.Iterate();
	int ocolor1 = DSurface::Build_Hicolor_Pixel(255, 255, 0);
	int lcolor = DSurface::Build_Hicolor_Pixel(255, 0, 255);
	int ocolor2 = DSurface::Build_Hicolor_Pixel(0, 255, 255);
	while (cellptr != NULL) {
		ObjectClass *object;

		/*
		 * Join the cell to whatever stands on the ground within it...
		 */
		object = cellptr->Cell_Occupier(false);
		if (object != NULL) {
			Coord coord1 = cellptr->Cell_Coord();
			Point2D start;
			Coord_To_Pixel(coord1, start);
			Coord coord2 = object->Center_Coord();
			Point2D end;
			Coord_To_Pixel(coord2, end);
			Rect rect(start - Point2D(1, 1), 3, 3);
			LogicalSurface->Fill_Rect(TacticalRect, rect, ocolor1);
			LogicalSurface->Draw_Line(TacticalRect, start, end, ocolor1);
		}

		/*
		 * ...and to whatever stands on the bridge deck above it.
		 */
		object = cellptr->Cell_Occupier(true);
		if (object != NULL) {
			Coord coord1 = cellptr->Cell_Coord();
			Point2D start;
			Coord_To_Pixel(coord1, start);
			start.Y -= CELL_PIXEL_H;
			Coord coord2 = object->Center_Coord();
			Point2D end;
			Coord_To_Pixel(coord2, end);
			Rect rect(start - Point2D(1, 1), 3, 3);
			LogicalSurface->Fill_Rect(TacticalRect, rect, ocolor2);
			LogicalSurface->Draw_Line(TacticalRect, start, end, ocolor2);
		}
		cellptr = Map.Iterate();
	}

	/*
	 * Chain together the objects that share a cell.
	 */
	for (int i = Objects.Count() - 1; i >= 0; i--) {
		ObjectClass *object = Objects[i];
		if (object->Next != NULL) {
			Coord coord1 = object->Center_Coord();
			Point2D start;
			Coord_To_Pixel(coord1, start);
			Coord coord2 = object->Next->Center_Coord();
			Point2D end;
			Coord_To_Pixel(coord2, end);
			LogicalSurface->Draw_Line(TacticalRect, start, end, lcolor);
		}
	}
}


/// <summary>
/// Draws the occupation flags of the visible cells.
/// This routine is a debugging aid that plots a small block for each occupation bit a cell
/// carries, both for the ground and for any bridge deck above it.
/// </summary>
void Tactical::Debug_Draw_Occupation_Flags(void)
{
	Map.Reset_Iterator();
	CellClass *cellptr = Map.Iterate();
	int color = DSurface::Build_Hicolor_Pixel(255, 255, 0);
	while (cellptr != NULL) {
		Rect render = cellptr->Cell_Render_Rect();
		Rect inter = Intersect(render, TacticalRect);
		if (inter.Is_Valid()) {
			Coord coord = cellptr->Cell_Coord();
			Point2D abspixel = Coord_To_Pixel_Absolute(coord);

			Rect rect(Point2D(0, TacticalRect.Y) + (abspixel - Point2D(TacPixelX + 2, TacPixelY + 2)), 4, 4);

			/*
			 * The occupation bits of the ground...
			 */
			if (cellptr->Flag.Occupy.NE) {
				LogicalSurface->Fill_Rect(rect + Point2D(10, 0), color);
			}
			if (cellptr->Flag.Occupy.SE) {
				LogicalSurface->Fill_Rect(rect + Point2D(0, 6), color);
			}
			if (cellptr->Flag.Occupy.SW) {
				LogicalSurface->Fill_Rect(rect + Point2D(-10, 0), color);
			}
			if (cellptr->Flag.Occupy.Building || cellptr->Flag.Occupy.Monolith || cellptr->Flag.Occupy.Vehicle) {
				LogicalSurface->Fill_Rect(rect, color);
			}

			/*
			 * ...and those of the bridge deck above it, plotted a level higher.
			 */
			if (cellptr->BridgeFlag.Occupy.NE) {
				LogicalSurface->Fill_Rect(rect + Point2D(10, -(CELL_PIXEL_H / 4) * BRIDGE_CELL_HEIGHT), color);
			}
			if (cellptr->BridgeFlag.Occupy.SE) {
				LogicalSurface->Fill_Rect(rect + Point2D(0, 6 - (CELL_PIXEL_H / 4) * BRIDGE_CELL_HEIGHT), color);
			}
			if (cellptr->BridgeFlag.Occupy.SW) {
				LogicalSurface->Fill_Rect(rect + Point2D(-10, -(CELL_PIXEL_H / 4) * BRIDGE_CELL_HEIGHT), color);
			}
			if (cellptr->BridgeFlag.Occupy.Building || cellptr->BridgeFlag.Occupy.Monolith || cellptr->BridgeFlag.Occupy.Vehicle) {
				LogicalSurface->Fill_Rect(rect + Point2D(0, -(CELL_PIXEL_H / 4) * BRIDGE_CELL_HEIGHT), color);
			}
		}
		cellptr = Map.Iterate();
	}
}


/// <summary>
/// Draws a depth shaded line between two world coordinates.
/// This routine converts both endpoints into screen pixels and hands them to the surface's
/// depth shaded line drawer, so the line is hidden where terrain stands in front of it.
/// </summary>
/// <param name="color">The raw color value to draw the line with.</param>
bool Tactical::Draw_3D_Line(Coord const & coord1, Coord const & coord2, int color, bool write_depth)
{
	Point2D start;
	Coord_To_Pixel(coord1, start);
	Point2D end;
	Coord_To_Pixel(coord2, end);

	LogicalSurface->Draw_Depth_Shaded_Line(TacticalRect, start, end, color,
		14 - Z_Lepton_To_Pixel(coord1.Z), 14 - Z_Lepton_To_Pixel(coord2.Z), write_depth);
	return(true);
}


/// <summary>
/// Fetches the class identifier of the tactical map.
/// This routine is used by the persistence system to recognize the object when it is read
/// back out of a save game.
/// </summary>
/// <returns>Returns with S_OK, or E_POINTER if no destination was supplied.</returns>
HRESULT STDMETHODCALLTYPE Tactical::GetClassID(CLSID * retval)
{
	if (retval == NULL) return(E_POINTER);
	*retval = CLSID_TacticalMapClass;
	return(S_OK);
}


/// <summary>
/// Lists the members the tactical map carries.
/// </summary>
/// <param name="stream">The stream carrying the members.</param>
void Tactical::Serialize(SaveStreamClass & stream)
{
	BASECLASS::Serialize(stream);

	stream.Serialize(ScreenText);
	stream.Serialize(LastAIFrame);
	stream.Serialize(field_58);
	stream.Serialize(field_59);
	stream.Serialize(TacPixelX);
	stream.Serialize(TacPixelY);
	stream.Serialize(LastTacPixelX);
	stream.Serialize(LastTacPixelY);
	stream.Serialize(ZoomFactor);
	// SelectableObjects -- the click list is built afresh by the next render pass.
	stream.Serialize(MoveFrom);
	stream.Serialize(MoveTo);
	stream.Serialize(MoveSpeed);
	stream.Serialize(MoveFactor);
	stream.Serialize(CellRedraw);
	stream.Serialize(TacticalCoord);
	stream.Serialize(LastTacticalCoord);
	stream.Serialize(DesiredTacticalCoord);
	stream.Serialize(IsFirstRender);
	stream.Serialize(IsToRedraw);
	stream.Serialize(UnusedBool);
	stream.Serialize(VisibleCellRect);
	stream.Serialize(RubberBandStart);
	stream.Serialize(RubberBandEnd);
	stream.Serialize(WaypointAnimCounter);
	stream.Serialize(WaypointAnimTimer);
	// CoordToPixelMatrix -- the isometric projections, built from constants as the map is
	// constructed.
	// PixelToCoordMatrix
	// DirtyAreas -- redraw work outstanding for the running session rather than state the map
	// owns.
	// ShadowControls
}


/// <summary>
/// Draws the radial range indicators for the selected objects.
/// This routine is used by the tactical map render pass to show the effect radius of any
/// currently selected object whose type asks for one.
/// </summary>
void Tactical::Draw_Radial_Indicators(void)
{
	for (int i = 0; i < CurrentObject.Count(); i++) {
		ObjectClass * obj = CurrentObject[i];
		if (obj->Class_Of() && obj->Class_Of()->IsHasRadialIndicator) {
			obj->Draw_Radial_Indicator();
		}
	}
}
