/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "battleoverlay.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

#include "_map.h"
#include "_rect.h"
#include "_surface.h"
#include "_tactica.h"
#include "accessoptions.h"
#include "building.h"
#include "cell.h"
#include "compositedirty.h"
#include "coord.h"
#include "dbgprint.h"
#include "dsurface.h"
#include "globals.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "house.h"
#include "houstype.h"
#include "object.h"
#include "rect.h"
#include "revent.h"
#include "scenario.h"
#include "spawner.h"
#include "surface.h"
#include "tactical.h"
#include "techno.h"
#include "video.h"


namespace {

/*
 * Events. A threat is a place on the map and the time something last happened there. A new
 * event within THREAT_MERGE_CELLS cells of a threat renews it instead of making another. A
 * threat shows at full strength for THREAT_HOLD_MS and is gone THREAT_LIFE_MS after its last
 * event. Enemy contacts and the radar's alerts are looked for every THREAT_SCAN_FRAMES frames.
 */
int const THREAT_MAX = 24;
int const THREAT_MERGE_CELLS = 8;
unsigned const THREAT_HOLD_MS = 1500;
unsigned const THREAT_LIFE_MS = 5000;
int const THREAT_SCAN_FRAMES = 15;
int const THREAT_BASE_BUCKET = 8;					// Cells. A contact counts within one to two buckets of a player building.
float const THREAT_ATTACK_STRENGTH = 1.00f;
float const THREAT_ALERT_STRENGTH = 0.85f;
float const THREAT_CONTACT_STRENGTH = 0.55f;

/*
 * Look. Sizes are fractions of the view's shorter side, so the glow keeps its proportions at
 * any resolution. The band is THREAT_DEPTH deep; a threat lights THREAT_HALF_LENGTH of the
 * edge to either side of where its direction leaves the view, more the nearer it is. Hot
 * amber at the very edge, turning red inward. The scanlines are a pair of lit rows and a pair
 * of dark ones at 4K (one and one at 1080p), always level, like a display tube.
 */
float const THREAT_DEPTH = 0.050f;
float const THREAT_HALF_LENGTH = 0.17f;
float const THREAT_FAR_SIZE = 0.55f;					// Size and strength of the farthest threats, against 1 for one just off the view.
float const THREAT_FAR_DISTANCE = 3.0f;				// In view lengths: that far off the view and beyond counts as farthest.
float const THREAT_PEAK_ALPHA = 0.78f;
/*
 * Pulse: a new threat beats quickly for THREAT_NEW_MS; an acute one (an attack or radar alert renewed
 * within THREAT_HOLD_MS) beats once a second; anything else glows steadily at THREAT_CALM_LEVEL.
 * Reduce flashes trades both beats for one slow, shallow swell.
 */
float const THREAT_PULSE_LOW = 0.45f;
unsigned const THREAT_NEW_MS = 2400;
unsigned const THREAT_NEW_PERIOD_MS = 600;
float const THREAT_NEW_LOW = 0.20f;
unsigned const THREAT_ACUTE_PERIOD_MS = 1000;
float const THREAT_CALM_LEVEL = 0.70f;
unsigned const THREAT_SOFT_PERIOD_MS = 2400;
float const THREAT_SOFT_LOW = 0.75f;
int const THREAT_EDGE_COLOR[3] = { 255, 176, 56 };
int const THREAT_DEEP_COLOR[3] = { 255, 40, 24 };
int const THREAT_SHROUD_BLOCK = 16;					// Pixels: the grain the shroud is looked up at under the glow.
int const THREAT_GPU_BLOCK = 24;						// GPU world view: pixels along a scanline per quad.

struct Threat {
	bool Live;
	Coord Where;
	unsigned FirstTime;
	unsigned LastTime;
	float Strength;
};

Threat _Threats[THREAT_MAX];
int _LastFrame = -1;
int _ScanFrame = -1000000;

// The radar events already turned into threats (told apart by address, place and kind).
struct SeenEvent {
	void const * Event;
	Cell Where;
	int Type;
};
std::vector<SeenEvent> _SeenEvents;


void Note(Coord const & where, float strength)
{
	unsigned const now = GetTickCount();
	Cell const cell = where.As_Cell();

	// The slot a new threat takes: a free one, or failing that the one longest quiet.
	int slot = -1;
	bool slot_free = false;
	unsigned slot_age = 0;
	for (int index = 0; index < THREAT_MAX; index++) {
		Threat & threat = _Threats[index];
		if (!threat.Live) {
			if (!slot_free) {
				slot = index;
				slot_free = true;
			}
			continue;
		}
		Cell const at = threat.Where.As_Cell();
		if (std::abs(at.X - cell.X) <= THREAT_MERGE_CELLS && std::abs(at.Y - cell.Y) <= THREAT_MERGE_CELLS) {
			threat.LastTime = now;
			threat.Strength = std::max(threat.Strength, strength);
			return;
		}
		unsigned const age = now - threat.LastTime;
		if (!slot_free && (slot < 0 || age > slot_age)) {
			slot = index;
			slot_age = age;
		}
	}
	Threat & threat = _Threats[slot];
	DebugString("Threat indicator: new threat at cell %d,%d strength %.2f\n", cell.X, cell.Y, strength);
	threat.Live = true;
	threat.Where = where;
	threat.FirstTime = now;
	threat.LastTime = now;
	threat.Strength = strength;
}


void Forget_All(void)
{
	for (int index = 0; index < THREAT_MAX; index++) {
		_Threats[index].Live = false;
	}
	_SeenEvents.clear();
}


/*
 * The radar's own alerts: a base or harvester under attack, combat, an enemy sensed. Each
 * event is taken once, when it first appears in the radar's list.
 */
void Scan_Radar_Events(void)
{
	static std::vector<SeenEvent> now_seen;
	now_seen.clear();
	for (int index = 0; index < RadarEventClass::RadarEvents.Count(); index++) {
		RadarEventClass const * event = RadarEventClass::RadarEvents[index];
		if (event == NULL) {
			continue;
		}
		if (event->Type != RADAREVENT_BASE_ATTACKED && event->Type != RADAREVENT_HARVESTER_ATTACKED
				&& event->Type != RADAREVENT_COMBAT && event->Type != RADAREVENT_ENEMY_SENSED) {
			continue;
		}
		SeenEvent const seen = { event, event->Location, (int)event->Type };
		now_seen.push_back(seen);
		bool known = false;
		for (SeenEvent const & old : _SeenEvents) {
			if (old.Event == seen.Event && old.Where == seen.Where && old.Type == seen.Type) {
				known = true;
				break;
			}
		}
		if (!known && Map.In_Radar(event->Location)) {
			Coord where(event->Location);
			where.Z = Map.Get_Height_GL(where);
			Note(where, THREAT_ALERT_STRENGTH);
		}
	}
	_SeenEvents.swap(now_seen);
}


/*
 * Enemy units near the player's buildings that the player can see. "Can see" is the radar's own
 * rule (TechnoClass::Is_Radar_Visible: not cloaked or underground unless sensed), and never a
 * unit under the shroud or the fog. "Near" is looked up in a coarse grid of the buildings.
 */
void Scan_Contacts(void)
{
	int const buckets_w = MAP_CELL_W / THREAT_BASE_BUCKET;
	int const buckets_h = MAP_CELL_H / THREAT_BASE_BUCKET;
	static std::vector<unsigned char> near_base;
	near_base.assign((size_t)buckets_w * (size_t)buckets_h, 0);
	bool any = false;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || building->IsInLimbo || !building->IsActive || building->House != PlayerPtr) {
			continue;
		}
		Cell const at = building->Center_Coord().As_Cell();
		int const bx = at.X / THREAT_BASE_BUCKET;
		int const by = at.Y / THREAT_BASE_BUCKET;
		for (int y = std::max(by - 1, 0); y <= std::min(by + 1, buckets_h - 1); y++) {
			for (int x = std::max(bx - 1, 0); x <= std::min(bx + 1, buckets_w - 1); x++) {
				near_base[(size_t)y * buckets_w + x] = 1;
				any = true;
			}
		}
	}
	if (!any) {
		return;
	}

	bool const fog_of_war = (Scen != NULL && Scen->Special.IsFogOfWar);
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass const * techno = Technos[index];
		if (techno == NULL || !techno->IsActive || techno->IsInLimbo || techno->RTTI == RTTI_BUILDING) {
			continue;
		}
		HouseClass const * house = techno->House;
		if (house == NULL || house == PlayerPtr || house->Is_Ally(PlayerPtr) || house->Class == NULL || house->Class->IsMultiplayPassive) {
			continue;
		}
		Coord const where = techno->Center_Coord();
		Cell const at = where.As_Cell();
		if (at.X < 0 || at.Y < 0 || at.X >= MAP_CELL_W || at.Y >= MAP_CELL_H) {
			continue;
		}
		if (!near_base[(size_t)(at.Y / THREAT_BASE_BUCKET) * buckets_w + (at.X / THREAT_BASE_BUCKET)]) {
			continue;
		}
		if (Map.Is_Shrouded_Apparent(where) || (fog_of_war && Map.Is_Fogged_Apparent(where))) {
			continue;
		}
		DetectedType detected = DETECTED_NONE;
		if (!techno->Is_Radar_Visible(detected)) {
			continue;
		}
		Note(where, THREAT_CONTACT_STRENGTH);
	}
}


float Smoothstep01(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return(t * t * (3.0f - 2.0f * t));
}


float Beat(unsigned now, unsigned period, float low)
{
	float const phase = (float)(now % period) * (6.2831853f / (float)period);
	return low + (1.0f - low) * (0.5f - 0.5f * std::cos(phase));
}


// The glow's strength share (0 - 1) for one threat now: beating while new or acute, steady otherwise.
float Threat_Pulse(Threat const & threat, unsigned now, bool soft)
{
	bool const is_new = now - threat.FirstTime < THREAT_NEW_MS;
	bool const acute = threat.Strength >= THREAT_ALERT_STRENGTH && now - threat.LastTime <= THREAT_HOLD_MS;
	if (!is_new && !acute) {
		return THREAT_CALM_LEVEL;
	}
	// Each beat is phased from the threat's start so it begins at its peak and the quick beats hand over at a peak.
	unsigned const since = now - threat.FirstTime;
	if (soft) {
		return Beat(since + THREAT_SOFT_PERIOD_MS / 2, THREAT_SOFT_PERIOD_MS, THREAT_SOFT_LOW);
	}
	if (is_new) {
		return Beat(since + THREAT_NEW_PERIOD_MS / 2, THREAT_NEW_PERIOD_MS, THREAT_NEW_LOW);
	}
	return Beat(since + THREAT_ACUTE_PERIOD_MS + THREAT_ACUTE_PERIOD_MS / 2 - THREAT_NEW_MS % THREAT_ACUTE_PERIOD_MS, THREAT_ACUTE_PERIOD_MS, THREAT_PULSE_LOW);
}


bool Surface_Is_565(void)
{
	static bool const is565 = ((unsigned)DSurface::Build_Hicolor_Pixel(255, 0, 0) & 0xFFFFu) == 0xF800u
		&& ((unsigned)DSurface::Build_Hicolor_Pixel(0, 255, 0) & 0xFFFFu) == 0x07E0u
		&& ((unsigned)DSurface::Build_Hicolor_Pixel(0, 0, 255) & 0xFFFFu) == 0x001Fu;
	return(is565);
}


/*
 * The glow, laid out round the edge of the view. Profile holds the strength (0 - 256, pulse
 * included) at every pixel of the perimeter, walked from the top left corner along the top
 * edge, down the right edge, back along the bottom and up the left. The bands of two edges meet
 * on the diagonal of their corner, so no pixel is lit twice.
 */
struct GlowFrame {
	int Width;
	int Height;
	int Depth;
	int Period;						// Scanline period in rows; the first half of each period is lit.
	std::vector<int> Profile;
	std::vector<int> Falloff;		// By depth, 0 - 256.
	std::vector<unsigned> Spread;	// By depth, the colour as a spread 5-6-5 pixel (see Blend).
	std::vector<float> Red;			// By depth, the colour for the GPU.
	std::vector<float> Green;
	std::vector<float> Blue;
};

GlowFrame _Glow;


inline bool Row_Is_Lit(int y)
{
	return((y % _Glow.Period) < (_Glow.Period + 1) / 2);
}


/*
 * Whether the ground behind a pixel of the view is under the shroud, looked up once per block
 * of pixels and kept for the frame. The interface is drawn over the shroud, so a translucent
 * glow there is laid on black: it must not let the unexplored ground show through.
 */
struct ShroudLookup {
	int Cols;
	int Rows;
	float OriginX;					// The map's origin and its axes on the screen, for turning a pixel back into a cell.
	float OriginY;
	float XX, XY, YX, YY;
	float Det;
	std::vector<unsigned char> State;	// 0 not looked up, 1 clear, 2 shrouded.

	void Begin(int width, int height)
	{
		Cols = (width + THREAT_SHROUD_BLOCK - 1) / THREAT_SHROUD_BLOCK;
		Rows = (height + THREAT_SHROUD_BLOCK - 1) / THREAT_SHROUD_BLOCK;
		State.assign((size_t)Cols * (size_t)Rows, 0);
		Point2D const origin = TacticalMap->Coord_To_Pixel_Absolute(Coord(0, 0, 0));
		Point2D const alongx = TacticalMap->Coord_To_Pixel_Absolute(Coord(CELL_LEPTON_W * 64, 0, 0));
		Point2D const alongy = TacticalMap->Coord_To_Pixel_Absolute(Coord(0, CELL_LEPTON_H * 64, 0));
		OriginX = (float)(origin.X - TacticalMap->TacPixelX);
		OriginY = (float)(origin.Y - TacticalMap->TacPixelY);
		XX = (float)(alongx.X - origin.X) / 64.0f;
		XY = (float)(alongx.Y - origin.Y) / 64.0f;
		YX = (float)(alongy.X - origin.X) / 64.0f;
		YY = (float)(alongy.Y - origin.Y) / 64.0f;
		Det = XX * YY - YX * XY;
	}

	bool Is_Shrouded(int x, int y)
	{
		unsigned char & state = State[(size_t)(y / THREAT_SHROUD_BLOCK) * Cols + (x / THREAT_SHROUD_BLOCK)];
		if (state == 0) {
			state = 1;
			if (std::fabs(Det) > 0.001f) {
				float const px = (float)((x / THREAT_SHROUD_BLOCK) * THREAT_SHROUD_BLOCK + THREAT_SHROUD_BLOCK / 2) - OriginX;
				float const py = (float)((y / THREAT_SHROUD_BLOCK) * THREAT_SHROUD_BLOCK + THREAT_SHROUD_BLOCK / 2) - OriginY;
				float const cx = (px * YY - py * YX) / Det;
				float const cy = (py * XX - px * XY) / Det;
				Coord const ground((int)(cx * CELL_LEPTON_W), (int)(cy * CELL_LEPTON_H), 0);
				if (cx < 0.0f || cy < 0.0f || cx >= (float)MAP_CELL_W || cy >= (float)MAP_CELL_H || Map.Is_Shrouded_Apparent(ground)) {
					state = 2;
				}
			}
		}
		return(state == 2);
	}
};

ShroudLookup _Shroud;


// Blends the glow's colour for this depth into one 5-6-5 pixel, alpha in 32nds; over black under the shroud.
inline void Blend(unsigned short * pixel, unsigned spread, int alpha32, bool shrouded)
{
	unsigned dest = 0;
	if (!shrouded) {
		dest = *pixel;
		dest = (dest | (dest << 16)) & 0x07E0F81Fu;
	}
	dest = (dest + (((spread - dest) * (unsigned)alpha32) >> 5)) & 0x07E0F81Fu;
	*pixel = (unsigned short)(dest | (dest >> 16));
}


/*
 * The strength of the glow at a pixel of the view (0 - 1, before the scanlines): the profile at
 * the nearest point of the perimeter times the falloff with depth. Used by the GPU world view,
 * which lays the glow down in small quads; the composite path walks the bands directly.
 */
float Glow_At(int x, int y, int & depth)
{
	int const w = _Glow.Width;
	int const h = _Glow.Height;
	int const top = y;
	int const bottom = h - 1 - y;
	int const left = x;
	int const right = w - 1 - x;
	int s;
	if (top <= bottom && top <= left && top <= right) {
		depth = top;
		s = x;
	} else if (bottom <= left && bottom <= right) {
		depth = bottom;
		s = w + h + (w - 1 - x);
	} else if (right <= left) {
		depth = right;
		s = w + y;
	} else {
		depth = left;
		s = 2 * w + h + (h - 1 - y);
	}
	if (depth < 0 || depth >= _Glow.Depth) {
		return(0.0f);
	}
	return((float)(_Glow.Profile[(size_t)s] * _Glow.Falloff[(size_t)depth]) / 65536.0f);
}

}	// namespace


void BattleOverlay_Note_Attack(Coord const & where)
{
	if (PlayerPtr == NULL || Debug_Map) {
		return;
	}
	Note(where, THREAT_ATTACK_STRENGTH);
}


void BattleOverlay_Draw_Threats(Surface & composite)
{
	/*
	 * A new game starts with a clean list (the frame counter runs backwards only then).
	 */
	if (Frame < _LastFrame) {
		Forget_All();
		_ScanFrame = -1000000;
	}
	_LastFrame = Frame;

	/*
	 * Only for a player with an active radar: with the radar off, jammed or not yet built there
	 * is no indicator. An observer commands nothing and has no threats; a checksummed run draws
	 * nothing that depends on the wall clock.
	 */
	if (Debug_Map || PlayerPtr == NULL || TacticalMap == NULL || PlayerPtr->IsObserver || PlayerPtr->IsDefeated) {
		return;
	}
	if (!Map.Is_Radar_Active() || Spawner_Frame_Checksum()) {
		return;
	}
	if (&composite != CompositeSurface || composite.Bytes_Per_Pixel() != 2 || !Surface_Is_565()) {
		return;
	}

	if (Frame - _ScanFrame >= THREAT_SCAN_FRAMES) {
		_ScanFrame = Frame;
		Scan_Radar_Events();
		Scan_Contacts();
	}

	int const w = TacticalRect.Width;
	int const h = TacticalRect.Height;
	int const shorter = std::min(w, h);
	int const depth = (int)((float)shorter * THREAT_DEPTH);
	if (depth < 8 || depth * 2 + 2 >= shorter) {
		return;
	}

	/*
	 * Each live threat off the view lights a stretch of the perimeter round the point where the
	 * line from the middle of the view toward it leaves the view.
	 */
	unsigned const now = GetTickCount();
	bool const soft = AccessOptions.ReduceFlashes == ACCESS_FLASHES_REDUCED;
	int const perimeter = 2 * (w + h);
	bool any = false;
	for (int index = 0; index < THREAT_MAX; index++) {
		Threat & threat = _Threats[index];
		if (!threat.Live) {
			continue;
		}
		unsigned const age = now - threat.LastTime;
		if (age >= THREAT_LIFE_MS) {
			threat.Live = false;
			continue;
		}
		Point2D const absolute = TacticalMap->Coord_To_Pixel_Absolute(threat.Where);
		float const px = (float)(absolute.X - TacticalMap->TacPixelX);
		float const py = (float)(absolute.Y - TacticalMap->TacPixelY);
		if (px >= 0.0f && py >= 0.0f && px < (float)w && py < (float)h) {
			continue;		// On the view: the player can see it.
		}

		if (!any) {
			any = true;
			_Glow.Profile.assign((size_t)perimeter, 0);
		}

		float const cx = (float)w * 0.5f;
		float const cy = (float)h * 0.5f;
		float const dx = px - cx;
		float const dy = py - cy;
		float const tx = (std::fabs(dx) > 0.001f) ? cx / std::fabs(dx) : 1.0e9f;
		float const ty = (std::fabs(dy) > 0.001f) ? cy / std::fabs(dy) : 1.0e9f;
		float const t = std::min(std::min(tx, ty), 1.0f);
		int const ex = std::clamp((int)(cx + dx * t), 0, w - 1);
		int const ey = std::clamp((int)(cy + dy * t), 0, h - 1);
		int centre;
		if (tx <= ty) {
			centre = (dx > 0.0f) ? (w + ey) : (2 * w + h + (h - 1 - ey));		// Right or left edge.
		} else {
			centre = (dy > 0.0f) ? (w + h + (w - 1 - ex)) : ex;					// Bottom or top edge.
		}

		float const beyond = std::sqrt(dx * dx + dy * dy) * (1.0f - t);
		float const nearness = 1.0f - std::clamp(beyond / (THREAT_FAR_DISTANCE * (float)std::max(w, h)), 0.0f, 1.0f);
		float const size = THREAT_FAR_SIZE + (1.0f - THREAT_FAR_SIZE) * nearness;
		float const fade = (age <= THREAT_HOLD_MS) ? 1.0f : Smoothstep01(1.0f - (float)(age - THREAT_HOLD_MS) / (float)(THREAT_LIFE_MS - THREAT_HOLD_MS));
		float const level = threat.Strength * fade * size * Threat_Pulse(threat, now, soft) * THREAT_PEAK_ALPHA;
		int const half = std::max((int)((float)shorter * THREAT_HALF_LENGTH * size), 8);
		for (int offset = -half; offset <= half; offset++) {
			float const along = (float)offset / (float)half;
			float const lobe = (1.0f - along * along) * (1.0f - along * along);
			int const value = (int)(level * lobe * 256.0f);
			int & slot = _Glow.Profile[(size_t)(((centre + offset) % perimeter + perimeter) % perimeter)];
			slot = std::max(slot, value);
		}
	}
	static bool was_drawing = false;
	if (any != was_drawing) {
		was_drawing = any;
		DebugString("Threat indicator: %s (gpu=%d)\n", any ? "glow on" : "glow off", GpuSprite_Skip_Cpu ? 1 : 0);
	}
	if (!any) {
		return;
	}

	/*
	 * The band's shape with depth: a square falloff, amber at the edge turning red inward.
	 */
	if (_Glow.Width != w || _Glow.Height != h || _Glow.Depth != depth) {
		_Glow.Width = w;
		_Glow.Height = h;
		_Glow.Depth = depth;
		_Glow.Period = std::max(2, 2 * ((h + 540) / 1080));
		_Glow.Falloff.resize((size_t)depth);
		_Glow.Spread.resize((size_t)depth);
		_Glow.Red.resize((size_t)depth);
		_Glow.Green.resize((size_t)depth);
		_Glow.Blue.resize((size_t)depth);
		for (int d = 0; d < depth; d++) {
			float const inward = (float)d / (float)depth;
			_Glow.Falloff[(size_t)d] = (int)((1.0f - inward) * (1.0f - inward) * 256.0f);
			float const mix = Smoothstep01(inward / 0.35f);
			int rgb[3];
			for (int channel = 0; channel < 3; channel++) {
				rgb[channel] = THREAT_EDGE_COLOR[channel] + (int)((float)(THREAT_DEEP_COLOR[channel] - THREAT_EDGE_COLOR[channel]) * mix);
			}
			unsigned const pixel = (unsigned)(((rgb[0] >> 3) << 11) | ((rgb[1] >> 2) << 5) | (rgb[2] >> 3));
			_Glow.Spread[(size_t)d] = (pixel | (pixel << 16)) & 0x07E0F81Fu;
			_Glow.Red[(size_t)d] = (float)rgb[0] / 255.0f;
			_Glow.Green[(size_t)d] = (float)rgb[1] / 255.0f;
			_Glow.Blue[(size_t)d] = (float)rgb[2] / 255.0f;
		}
	}
	int const * const profile = _Glow.Profile.data();

	// The lit stretch of each edge, in pixels along it (x for the top and bottom, y for the sides).
	int lo[4] = { w, h, w, h };
	int hi[4] = { -1, -1, -1, -1 };
	for (int x = 0; x < w; x++) {
		if (profile[x] > 0) { lo[0] = std::min(lo[0], x); hi[0] = std::max(hi[0], x); }
		if (profile[w + h + (w - 1 - x)] > 0) { lo[2] = std::min(lo[2], x); hi[2] = std::max(hi[2], x); }
	}
	for (int y = 0; y < h; y++) {
		if (profile[w + y] > 0) { lo[1] = std::min(lo[1], y); hi[1] = std::max(hi[1], y); }
		if (profile[2 * w + h + (h - 1 - y)] > 0) { lo[3] = std::min(lo[3], y); hi[3] = std::max(hi[3], y); }
	}

	/*
	 * GPU world view (gpusprite.h GpuSprite_Skip_Cpu): the composite holds no ground to blend
	 * with, so the lit rows go to the GPU overlay as short translucent quads, which the presenter
	 * draws with the interface, over the shroud.
	 */
	if (GpuSprite_Skip_Cpu) {
		int const lit_rows = (_Glow.Period + 1) / 2;
		for (int y = 0; y < h; y += _Glow.Period) {
			bool const in_band = (y < depth || y + lit_rows > h - depth);
			for (int pass = 0; pass < 2; pass++) {
				int x0 = 0;
				int x1 = w;
				if (!in_band) {
					x0 = (pass == 0) ? 0 : w - depth;
					x1 = (pass == 0) ? depth : w;
				} else if (pass == 1) {
					break;
				}
				for (int x = x0; x < x1; x += THREAT_GPU_BLOCK) {
					int const xe = std::min(x + THREAT_GPU_BLOCK, x1);
					int d = 0;
					float const alpha = Glow_At((x + xe) / 2, std::min(y + lit_rows / 2, h - 1), d);
					if (alpha > 0.02f) {
						GpuPost_Add_Overlay_Rect((float)x, (float)y, (float)xe, (float)std::min(y + lit_rows, h),
							_Glow.Red[(size_t)d], _Glow.Green[(size_t)d], _Glow.Blue[(size_t)d], std::min(alpha, 1.0f));
					}
				}
			}
		}
		return;
	}

	/*
	 * Normal display path: blend into the composite. Every lit stretch is marked so the next
	 * frame restores it (compositedirty.h) and named as interface (video.h; the caller holds the
	 * scope), which keeps it above the weather and the shroud.
	 */
	void * base = NULL;
	{
		CompositeDirtyKnownLockScope known_lock;
		base = composite.Lock(Point2D(TacticalRect.X, TacticalRect.Y));
	}
	if (base == NULL) {
		return;
	}
	unsigned char * const pixels = (unsigned char *)base;
	int const stride = composite.Stride();
	_Shroud.Begin(w, h);

	auto name_rect = [&](int x, int y, int width, int height) {
		Rect const rect(TacticalRect.X + x, TacticalRect.Y + y, width, height);
		CompositeDirty_Mark_Surface(&composite, rect);
		Video_Ui_Scope_Rect(rect.X, rect.Y, rect.Width, rect.Height);
	};
	if (hi[0] >= lo[0]) name_rect(lo[0], 0, hi[0] - lo[0] + 1, depth);
	if (hi[2] >= lo[2]) name_rect(lo[2], h - depth, hi[2] - lo[2] + 1, depth);
	if (hi[1] >= lo[1]) name_rect(w - depth, lo[1], depth, hi[1] - lo[1] + 1);
	if (hi[3] >= lo[3]) name_rect(0, lo[3], depth, hi[3] - lo[3] + 1);

	// Top and bottom bands: rows across, cut on the corners' diagonals.
	for (int edge = 0; edge < 4; edge += 2) {
		if (hi[edge] < lo[edge]) {
			continue;
		}
		for (int d = 0; d < depth; d++) {
			int const y = (edge == 0) ? d : h - 1 - d;
			if (!Row_Is_Lit(y)) {
				continue;
			}
			int const falloff = _Glow.Falloff[(size_t)d];
			unsigned const spread = _Glow.Spread[(size_t)d];
			unsigned short * const row = (unsigned short *)(pixels + (size_t)y * stride);
			int const xa = std::max(lo[edge], d);
			int const xb = std::min(hi[edge], w - 1 - d);
			for (int x = xa; x <= xb; x++) {
				int const strength = (edge == 0) ? profile[x] : profile[w + h + (w - 1 - x)];
				int const alpha32 = std::min((strength * falloff) >> 11, 32);
				if (alpha32 > 0) {
					Blend(row + x, spread, alpha32, _Shroud.Is_Shrouded(x, y));
				}
			}
		}
	}

	// Left and right bands: the lit rows only, each as deep as the diagonals allow.
	for (int edge = 1; edge < 4; edge += 2) {
		if (hi[edge] < lo[edge]) {
			continue;
		}
		for (int y = std::max(lo[edge], 1); y <= std::min(hi[edge], h - 2); y++) {
			if (!Row_Is_Lit(y)) {
				continue;
			}
			int const strength = (edge == 1) ? profile[w + y] : profile[2 * w + h + (h - 1 - y)];
			if (strength <= 0) {
				continue;
			}
			unsigned short * const row = (unsigned short *)(pixels + (size_t)y * stride);
			int const reach = std::min(std::min(depth - 1, y - 1), h - 2 - y);
			for (int d = 0; d <= reach; d++) {
				int const alpha32 = std::min((strength * _Glow.Falloff[(size_t)d]) >> 11, 32);
				if (alpha32 > 0) {
					int const x = (edge == 1) ? w - 1 - d : d;
					Blend(row + x, _Glow.Spread[(size_t)d], alpha32, _Shroud.Is_Shrouded(x, y));
				}
			}
		}
	}

	composite.Unlock();
}
