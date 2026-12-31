/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The arithmetic of the standing structure effects (structfx.h): an upgrade settling onto its structure, the steam of
// the cooling towers, the refinery's flame and its steam while a harvester unloads. Pure: no engine types.

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cmath>
#include <cstring>


namespace StructFxMath
{
	// An upgrade appears above its place and fades in as it settles down onto it.
	float const DROP_S = 1.1f;			// Game seconds from appearing to resting in place.
	float const DROP_LIFT_PX = 40.0f;	// Pixels above its place it appears at, at full strength.
	float const DROP_FADE_SHARE = 0.6f;	// Share of the descent over which it fades in.

	struct DropPose
	{
		bool Active = false;			// False once it rests in place (or with the effect off).
		float LiftPx = 0.0f;			// Pixels above its place.
		float Opacity = 1.0f;			// 0 .. 1.
	};

	// The pose t game seconds after the upgrade was installed, at strength 0 .. 2 (the Developer page scale).
	inline DropPose Drop_Pose(float t, float strength)
	{
		DropPose pose;
		if (!(strength > 0.0f) || !(t < DROP_S)) {
			return(pose);
		}
		float const u = std::clamp(t / DROP_S, 0.0f, 1.0f);
		float const left = 1.0f - u;
		pose.Active = true;
		pose.LiftPx = DROP_LIFT_PX * std::min(strength, 2.0f) * left * left * left;		// Eases out: quick at first, slow as it seats.
		float const f = std::clamp(u / DROP_FADE_SHARE, 0.0f, 1.0f);
		pose.Opacity = f * f * (3.0f - 2.0f * f);
		return(pose);
	}

	/*
	 * The drop every upgrade comes down with (the Upgrade Center's plug-ins, the power plant's turbines and the Component
	 * Tower's weapon alike). It is timed in seconds the player sees (Drop_Clock), so it is seen at every game speed. It
	 * fades in at the top, then is lowered, easing in and out, so the travel is seen.
	 */
	struct DropLook
	{
		float Seconds;					// Appearing to resting.
		float LiftPx;					// Start height above its place, art pixels at strength 1.
		float FadeShare;				// Share of the time over which it fades in.
		float DescentStart;				// Share of the time at which it starts to come down.
		bool SeenClock;					// Timed by Drop_Clock (false: game seconds, the first drop's way).
	};

	// The looks put to the owner: 0 the first drop (low and quick: the cubic Drop_Pose above, on game seconds), 1 higher
	// and longer (26.12.14's default), 2 highest and longest, 3 look 1's height and length fading in all the way down,
	// 4 look 1's height in 0.6 s (the default since the owner found look 1 too slow).
	int const DROP_LOOK_COUNT = 5;
	int const DROP_LOOK_DEFAULT = 4;
	inline DropLook const DROP_LOOKS[DROP_LOOK_COUNT] = {
		{ DROP_S, DROP_LIFT_PX, DROP_FADE_SHARE, 0.0f, false },
		{ 1.4f, 96.0f, 0.18f, 0.30f, true },
		{ 2.2f, 160.0f, 0.15f, 0.30f, true },
		{ 1.4f, 96.0f, 0.60f, 0.0f, true },
		{ 0.6f, 96.0f, 0.25f, 0.15f, true },
	};

	/*
	 * The depth offset of a piece drawn lift_px above its place, in keys (negative is nearer). Lowering the offset by the
	 * lift keeps the key of its seat; an upright surface is a third of a key nearer per pixel of height (ZGRAD_90DEG, the
	 * building z-shape), so the piece also comes a third of its lift nearer. Without that the upper rows of its own
	 * structure, nearer than its seat, hide it on the way down. The third is rounded up, so a part standing right behind
	 * the seat never ties with it.
	 */
	inline int Drop_Depth_Px(int lift_px)
	{
		return((lift_px > 0) ? -(lift_px + (lift_px + 2) / 3) : 0);
	}

	inline int Drop_Look_Index(int look)
	{
		return((look >= 0 && look < DROP_LOOK_COUNT) ? look : DROP_LOOK_DEFAULT);
	}

	// The time since the install that the drop follows: no faster than the game and no faster than the clock on the
	// wall, so at the fastest game speed it still lasts its seconds, at slow speeds it keeps pace with the game, and it
	// waits while the game is paused (both clocks stand still then).
	inline float Drop_Clock(double game_s, double seen_s, bool seen_clock)
	{
		return(static_cast<float>(seen_clock ? std::min(game_s, seen_s) : game_s));
	}

	// The pose t seconds (Drop_Clock) after the upgrade was installed, in look 'look', at strength 0 .. 2.
	inline DropPose Drop_Pose_Look(float t, float strength, int look)
	{
		int const index = Drop_Look_Index(look);
		if (index == 0) {
			return(Drop_Pose(t, strength));
		}
		DropLook const & l = DROP_LOOKS[index];
		float const dur = l.Seconds;
		DropPose pose;
		if (!(strength > 0.0f) || !(t < dur) || t < 0.0f) {
			return(pose);
		}
		float const u = std::clamp(t / dur, 0.0f, 1.0f);
		pose.Active = true;
		float const f = std::clamp(u / l.FadeShare, 0.0f, 1.0f);
		pose.Opacity = f * f * (3.0f - 2.0f * f);
		float const d = std::clamp((u - l.DescentStart) / (1.0f - l.DescentStart), 0.0f, 1.0f);
		float const lowered = d * d * (3.0f - 2.0f * d);
		pose.LiftPx = l.LiftPx * std::min(strength, 2.0f) * (1.0f - lowered);
		return(pose);
	}


	/*
	 * A vent on a structure's art: the centre of its mouth in pixels from the point the body frame is centred on (the
	 * structure's render coordinate), and the mouth's half width. Measured on frame 0 of each shape (frame 1, the damaged
	 * frame, keeps them). KeyPx is the depth key the body itself has at the mouth's centre, less 0x8000 - (the centre's
	 * row) - (its height in pixels): the body is drawn ZGRAD_90DEG with BUILDNGZ.SHP (building.cpp, gpusprite.cpp
	 * Compute_Depth), so it is -(the frame's bottom row below the centre - 1) - (the z-shape byte at the mouth), read from the
	 * SHP and the z-shape placed as building.cpp places it. The snow art has the same frames.
	 */
	struct Vent
	{
		float Dx;
		float Dy;
		float HalfPx;
		float KeyPx;
	};

	enum VentKind {
		VENT_NONE = 0,
		VENT_STEAM = 1,					// A cooling tower: a white plume of steam.
		VENT_FLARE = 2,					// A refinery flare stack: the art's own flame drawn as a shader flame.
		VENT_DUMP = 3,					// A refinery stack that lets off light steam while a harvester unloads.
		VENT_FACTORY = 4,				// A war factory's stacks that steam while it produces a unit.
		VENT_YARD = 5,					// A Construction Yard's stack that vents while it builds a structure.
		VENT_TORCH = 6					// The offshore platform's flare, which burns all the time; half destroyed it smokes.
	};

	struct VentSet
	{
		char const * Graphic;			// The structure's art (its Image=).
		VentKind Kind;
		int Count;
		Vent Vents[3];
	};

	inline VentSet const VENT_SETS[] = {
		{ "NAPOWR", VENT_STEAM, 1, { { 7.0f, -23.0f, 11.0f, -99.0f } } },
		{ "NAAPWR", VENT_STEAM, 3, { { -17.5f, -10.0f, 11.0f, -111.0f }, { 2.5f, -5.0f, 6.0f, -103.0f }, { 20.5f, 4.0f, 6.0f, -94.0f } } },
		{ "GAPOWR", VENT_STEAM, 1, { { 0.0f, -28.0f, 5.0f, -107.0f } } },
		{ "NAREFN", VENT_FLARE, 1, { { -18.5f, -36.0f, 3.0f, -133.0f } } },
	};

	// The refinery's steam while a harvester unloads: the taller of the two short stacks in the middle of its deck.
	inline VentSet const DUMP_SETS[] = {
		{ "NAREFN", VENT_DUMP, 1, { { 1.5f, -13.0f, 2.5f, -130.0f } } },
	};

	/*
	 * The Nod war factory's two roof stacks (NAWEAP, NTWEAP: the same frames), measured on frame 0 as above: the tall stack
	 * (columns 93-96, top row 51) and the short one (columns 77-80, top row 70); z-shape bytes 70 and 59 with BUILDNGZ.SHP at
	 * (120, 112).
	 * The GDI war factory (GAWEAP, GTWEAP: the same frames) has no stack; it vents from the two round fans on its roof that
	 * GAWEAP_C turns: columns 75-83 rows 73-76 and columns 62-70 rows 80-83, each a 9x4 ellipse; z-shape bytes 57 and 51 with
	 * BUILDNGZ.SHP at (120, 112), frame bottom row 143, and its body is drawn with NormalZAdjust -10.
	 * The Construction Yard (GACNST, GTCNST: the same frames, both sides') has one open stack on its roof: columns 75-80, the
	 * dark mouth at rows 57-59 (canvas 144x144, centre 72,72; frame bottom row 141); z-shape byte 66 with BUILDNGZ.SHP at
	 * (144, 124).
	 */
	inline VentSet const FACTORY_SETS[] = {
		{ "NAWEAP", VENT_FACTORY, 2, { { -1.5f, -32.5f, 2.0f, -129.0f }, { -17.5f, -13.5f, 2.0f, -118.0f } } },
		{ "GAWEAP", VENT_FACTORY, 2, { { -17.0f, -9.5f, 4.5f, -125.0f }, { -30.0f, -2.5f, 4.5f, -119.0f } } },
		{ "GACNST", VENT_YARD, 1, { { 5.5f, -13.5f, 3.0f, -134.0f } } },
	};

	// Of structures that only have such a vent as a model; their pictures were painted with it. KeyPx as the model has it there.
	inline VentSet const MESH_SETS[] = {
		{ "GAOLLW", VENT_FACTORY, 2, { { 44.7f, -76.7f, 3.0f, -70.6f }, { 53.2f, -72.5f, 3.0f, -74.8f } } },
		{ "CAPLATS", VENT_TORCH, 1, { { -31.9f, -125.7f, 1.5f, -63.9f } } },
		{ "CAPLATE", VENT_TORCH, 1, { { -40.6f, -89.5f, 1.5f, -100.1f } } },
		{ "CAPLATN", VENT_TORCH, 1, { { 31.9f, -85.2f, 1.5f, -104.4f } } },
		{ "CAPLATW", VENT_TORCH, 1, { { 40.6f, -121.4f, 1.5f, -68.2f } } },
		{ "CAPLAT", VENT_TORCH, 1, { { -31.9f, -125.7f, 1.5f, -63.9f } } },
	};

	inline VentSet const * Mesh_Vents_For(char const * graphic)
	{
		if (graphic == nullptr) {
			return(nullptr);
		}
		for (VentSet const & set : MESH_SETS) {
			size_t i = 0;
			while (graphic[i] != '\0' && (i == 1 || std::toupper(static_cast<unsigned char>(graphic[i])) == set.Graphic[i])) {
				i++;
			}
			if (graphic[i] == '\0' && set.Graphic[i] == '\0') {
				return(&set);
			}
		}
		return(nullptr);
	}

	// The flame of such a flare, in pixels from its mouth: CAPLATS_A showed one this large that leaned a little.
	float const TORCH_HALF = 8.0f;
	float const TORCH_HEIGHT = 30.0f;
	float const TORCH_SMOKE_A = 0.75f;
	float const TORCH_SMOKE_HALF = 3.5f;	// The mouth its smoke spreads as if from.

	// The set of a table for a structure's art, or nullptr. The second letter is the theater's (NAPOWR, NTPOWR), so it is not compared.
	template <size_t N>
	inline VentSet const * Find_Set(VentSet const (&table)[N], char const * graphic)
	{
		if (graphic == nullptr || std::strlen(graphic) != 6) {
			return(nullptr);
		}
		auto same = [](char a, char b) {
			return(std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)));
		};
		for (VentSet const & set : table) {
			bool match = same(graphic[0], set.Graphic[0]);
			for (int i = 2; i < 6 && match; i++) {
				match = same(graphic[i], set.Graphic[i]);
			}
			if (match) {
				return(&set);
			}
		}
		return(nullptr);
	}

	inline VentSet const * Vents_For(char const * graphic)
	{
		return(Find_Set(VENT_SETS, graphic));
	}

	inline VentSet const * Dump_Vents_For(char const * graphic)
	{
		return(Find_Set(DUMP_SETS, graphic));
	}

	/*
	 * The same vents on the 3D models: the middle of each mouth projected from the model. A model has its own depth and not the
	 * z-shape's, which is 60 to 110 keys nearer; with those a plume shows through what stands in front of the structure.
	 */
	inline VentSet const MODEL_SETS[] = {
		{ "NAPOWR", VENT_STEAM, 1, { { 7.4f, -19.0f, 11.0f, -33.5f } } },
		{ "NAAPWR", VENT_STEAM, 3, { { -16.6f, -6.8f, 11.0f, -45.8f }, { 2.0f, -3.4f, 6.0f, -29.1f }, { 20.2f, 5.2f, 6.0f, -35.4f } } },
		{ "GAPOWR", VENT_STEAM, 1, { { 0.0f, -26.4f, 5.0f, -26.2f } } },
		{ "NAREFN", VENT_FLARE, 1, { { -19.0f, -35.4f, 3.0f, -22.9f } } },
		{ "NAWEAP", VENT_FACTORY, 2, { { -1.0f, -32.4f, 2.0f, -50.5f }, { -17.0f, -12.9f, 2.0f, -48.0f } } },
		{ "GAWEAP", VENT_FACTORY, 2, { { -16.4f, -8.9f, 4.5f, -26.7f }, { -30.4f, -1.8f, 4.5f, -34.1f } } },
		{ "GACNST", VENT_YARD, 1, { { 5.9f, -13.0f, 3.0f, -30.1f } } },
	};

	// The refinery's thin chimney behind the tall drum on its deck.
	inline VentSet const MODEL_DUMP_SETS[] = {
		{ "NAREFN", VENT_DUMP, 1, { { 8.7f, -14.1f, 1.5f, -43.7f } } },
	};

	// The set of a structure as it stands, by the set of its art: the model's own when it has one.
	inline VentSet const * Model_Set_For(VentSet const * set)
	{
		VentSet const * const model = set != nullptr ? Find_Set(MODEL_SETS, set->Graphic) : nullptr;
		return(model != nullptr ? model : set);
	}

	inline VentSet const * Model_Dump_For(VentSet const * dump)
	{
		VentSet const * const model = dump != nullptr ? Find_Set(MODEL_DUMP_SETS, dump->Graphic) : nullptr;
		return(model != nullptr ? model : dump);
	}

	inline VentSet const * Factory_Vents_For(char const * graphic)
	{
		return(Find_Set(FACTORY_SETS, graphic));
	}


	/*
	 * Depth of a plume against its own stack. The depth offset (gpucfx.h: key = 0x8000 - row + offset) of a point at screen
	 * row y on the upright face through a vent's mouth, of a structure whose body is centred on row yc and lifted h_px, plus
	 * rel (negative is nearer). The face runs a third of a key nearer per row up, as the body's z-shape does.
	 */
	inline float Face_Offset(Vent const & v, float yc, float h_px, float y, float rel)
	{
		float const my = yc + v.Dy;
		return((y - yc) - h_px + v.KeyPx + (y - my) / 3.0f + rel);
	}

	float const PLUME_FRONT = 4.0f;		// A puff clear of the rim stands this far in front of its stack's face.
	float const PLUME_CUT_SLOPE = 6.0f;	// Across the near rim the puff passes behind the face this steeply (keys per row) ...
	float const PLUME_CUT_MAX = 40.0f;	// ... but never more than this in front of or behind it.
	float const PLUME_RIM_SHARE = 0.25f;	// The near rim's row: this many mouth half widths below the mouth's centre.

	struct DepthPair
	{
		float Top;
		float Bottom;
	};

	// rel at the top and bottom rows of a puff over a mouth whose near rim is on row rim: above the rim the puff stands in
	// front of the stack (and of the far rim), below it behind the stack's face, so the near rim covers the plume's foot.
	inline DepthPair Plume_Rel(float top, float bottom, float rim)
	{
		if (bottom <= rim) {
			return(DepthPair{ -PLUME_FRONT, -PLUME_FRONT });
		}
		if (top >= rim) {
			return(DepthPair{ PLUME_CUT_MAX, PLUME_CUT_MAX });
		}
		float const slope = std::min(PLUME_CUT_SLOPE, PLUME_CUT_MAX / std::max(rim - top, bottom - rim));
		return(DepthPair{ -slope * (rim - top), slope * (bottom - rim) });
	}


	/*
	 * Steam: puffs leave each mouth one after another, rising, widening, drifting downwind and thinning. The pace is half of
	 * 26.12.13's (a puff lived 3.6 s then).
	 */
	int const STEAM_PUFFS = 6;			// Alive at once per vent.
	float const STEAM_CYCLE_2612_S = 3.6f;	// One puff's life in 26.12.13, game seconds.
	float const STEAM_CYCLE_S = 2.0f * STEAM_CYCLE_2612_S;	// One puff's life now: half the pace.
	float const STEAM_RISE = 5.0f;		// Rise over its life, in mouth half widths (plus STEAM_RISE_PX).
	float const STEAM_RISE_PX = 18.0f;
	float const STEAM_GROW = 2.2f;		// Radius at the end, in mouth half widths (it starts at 0.8).
	float const STEAM_A = 0.55f;

	// The wind (0 calm .. 1 storm) leans the plume over, stretches its puffs along the wind and thins them.
	float const STEAM_CALM_DRIFT = 0.06f;	// Drift over a puff's life in calm air, in shares of the column's height.
	float const STEAM_STORM_DRIFT = 0.90f;	// Added at full wind.
	float const STEAM_STORM_FLATTEN = 0.45f;	// Share of the rise a full wind takes away.
	float const STEAM_STORM_STRETCH = 0.8f;	// A puff grows this much longer along the wind at full wind.
	float const STEAM_STORM_THIN = 0.4f;	// Share of its opacity a full wind takes away.

	float const WIND_SMOOTH_S = 1.5f;		// The plumes follow a change of the weather's wind this smoothly (game seconds).

	// The wind level moved toward the weather's over dt game seconds (a jump of the weather becomes a swing of the plumes).
	inline float Wind_Follow(float level, float target, float dt)
	{
		float const k = 1.0f - std::exp(-std::clamp(dt, 0.0f, 10.0f) / WIND_SMOOTH_S);
		return(level + (target - level) * k);
	}

	struct Puff
	{
		float Age;						// 0 .. 1 of its life.
		float RisePx;
		float RadiusPx;
		float DriftPx;					// Along the wind, before the wind's direction is applied.
		float Stretch;					// 1 .. : its length along the wind over its radius.
		float Alpha;					// Before strength.
	};

	// Puff i of a vent of half width half_px at game time now (seconds); seed 0 .. 1 staggers vents; cycle_s is a puff's
	// life; wind 0 .. 1.
	inline Puff Steam_Puff(int i, float half_px, float now, float seed, float cycle_s, float wind)
	{
		float const w = std::clamp(wind, 0.0f, 1.0f);
		float const phase = now / std::max(cycle_s, 0.1f) + static_cast<float>(i) / static_cast<float>(STEAM_PUFFS) + seed;
		float const u = phase - std::floor(phase);
		Puff p;
		p.Age = u;
		float const column = STEAM_RISE * half_px + STEAM_RISE_PX;
		float const rise_u = 1.0f - (1.0f - u) * (1.0f - u) * 0.5f;		// Leaves the mouth quickly, then slows.
		p.RisePx = column * u * rise_u * (1.0f - STEAM_STORM_FLATTEN * w);
		p.RadiusPx = half_px * (0.8f + (STEAM_GROW - 0.8f) * std::sqrt(u));
		p.DriftPx = column * (STEAM_CALM_DRIFT + STEAM_STORM_DRIFT * w) * u * u;
		p.Stretch = 1.0f + STEAM_STORM_STRETCH * w * std::sqrt(u);
		float const in = std::min(1.0f, u / 0.12f);
		p.Alpha = STEAM_A * in * (1.0f - u) * (1.0f - 0.4f * u) * (1.0f - STEAM_STORM_THIN * w);
		return(p);
	}


	// Light steam from the refinery while a harvester unloads: a small, thin plume that comes up as the dump starts and dies
	// away within a few seconds of its end.
	float const DUMP_A = 0.9f;			// Opacity, in shares of a cooling tower's (its puffs are smaller).
	float const DUMP_RISE_S = 0.6f;		// Game seconds from nothing to full once the unloading starts ...
	float const DUMP_FADE_S = 2.5f;		// ... and from full to nothing once it ends.

	// A war factory's stacks steam like a cooling tower (this share of its opacity) while it produces, with the same rise and fade.
	float const FACTORY_A = 1.0f;
	float const FACTORY_PUFF_HALF = 5.0f;	// Its puffs grow as from a mouth this wide (the GDI tower's): from the 2 px stacks they were barely seen.

	// The level 0 .. 1 dt game seconds on from level.
	inline float Dump_Level(float level, bool unloading, float dt)
	{
		float const step = std::max(dt, 0.0f);
		if (unloading) {
			return(std::min(1.0f, level + step / DUMP_RISE_S));
		}
		return(std::max(0.0f, level - step / DUMP_FADE_S));
	}


	/*
	 * The refinery's flame: the art's own animated flame (NAREFN_B / NTREFN_B, the structure's ActiveAnimTwo) drawn as a
	 * shader flame in its place and with its timing, with a warm glow and a light that follow it. Between burns (the
	 * animation's pause) nothing is drawn. Its look follows the art frame for frame: a billow of flame (a ball of fire) as
	 * wide as the art's, over a stem standing on the stack and reaching up to the frame's top, both orange.
	 */
	float const FLAME_FULL_HALF = 7.0f;	// The fullest frame of the art (6): half width and height in pixels.
	float const FLAME_FULL_HEIGHT = 19.0f;
	float const FLAME_SMOOTH_S = 0.08f;	// The shader flame follows the art's frames this smoothly (game seconds).
	float const FLARE_GLOW_PX = 10.0f;	// Glow radius at the fullest frame ...
	float const FLARE_GLOW_A = 0.55f;
	float const FLARE_LIGHT = 0.42f;	// ... light strength at the stack top ...
	float const FLARE_REACH = 2.6f;		// ... and its reach, cells.

	/*
	 * One frame of the art's flame on its 192 x 168 canvas (pixels): the billow (the band of rows at least 0.7 of the
	 * frame's widest, its centre and half sizes) and the stem below it (centre column, half width, the frame's bottom row),
	 * measured on NAREFN_B (NTREFN_B has the same frame rectangles).
	 */
	struct FlameFrame
	{
		float BX, BY, BRx, BRy;
		float SX, Base, SHalf;
	};

	int const FLAME_CANVAS_W = 192;
	int const FLAME_CANVAS_H = 168;
	int const FLAME_FRAMES = 20;
	inline FlameFrame const FLAME_FRAME_TABLE[FLAME_FRAMES] = {
		{ 77.5f, 47.5f, 2.5f, 1.5f, 77.5f, 49.0f, 0.0f },
		{ 77.0f, 43.0f, 4.0f, 4.0f, 76.8f, 49.0f, 1.2f },
		{ 77.5f, 44.0f, 5.5f, 3.0f, 76.5f, 49.0f, 2.0f },
		{ 77.5f, 42.5f, 5.5f, 3.5f, 76.5f, 49.0f, 1.8f },
		{ 77.0f, 42.0f, 6.0f, 3.0f, 76.7f, 48.0f, 2.3f },
		{ 77.0f, 40.5f, 6.0f, 3.5f, 76.1f, 48.0f, 2.6f },
		{ 77.0f, 39.5f, 7.0f, 3.5f, 76.3f, 48.0f, 2.3f },
		{ 77.0f, 38.0f, 7.0f, 3.0f, 76.4f, 49.0f, 2.1f },
		{ 76.5f, 36.5f, 6.5f, 3.5f, 76.3f, 48.0f, 2.3f },
		{ 75.5f, 35.5f, 6.5f, 2.5f, 76.3f, 48.0f, 2.4f },
		{ 75.5f, 37.0f, 5.5f, 7.0f, 75.9f, 48.0f, 2.1f },
		{ 75.0f, 37.0f, 5.0f, 10.0f, 77.0f, 48.0f, 1.0f },
		{ 75.5f, 38.0f, 4.5f, 8.0f, 77.2f, 49.0f, 1.8f },
		{ 75.5f, 37.0f, 5.5f, 9.0f, 77.0f, 49.0f, 2.0f },
		{ 75.5f, 37.5f, 5.5f, 8.5f, 76.5f, 49.0f, 2.2f },
		{ 75.5f, 38.0f, 4.5f, 6.0f, 75.5f, 49.0f, 1.5f },
		{ 74.5f, 36.5f, 3.5f, 6.5f, 75.9f, 49.0f, 1.1f },
		{ 75.0f, 39.5f, 3.0f, 1.5f, 75.7f, 48.0f, 1.3f },
		{ 75.5f, 38.0f, 2.5f, 4.0f, 76.0f, 47.0f, 1.0f },
		{ 76.0f, 41.0f, 1.0f, 3.0f, 75.5f, 45.0f, 0.5f },
	};

	// The flame drawn for a frame, in pixels from the frame canvas' top left: the billow (a ball of fire, fs_cfx.sc kind 20
	// p2 = 1, whose fire reaches about FLAME_BALL_SHARE of its quad's radius) and the stem (an upright tongue, p2 = 0, whose
	// fire is about FLAME_STEM_SHARE of its quad's half width at the base and reaches about FLAME_STEM_REACH of its height).
	float const FLAME_BALL_SHARE = 0.5f;	// Measured in game: 0.6 drew the billow about a fifth narrower than the art's.
	float const FLAME_STEM_SHARE = 0.55f;
	float const FLAME_STEM_REACH = 0.8f;
	float const FLAME_STEM_MIN_HALF = 0.8f;	// A stem is never thinner than this (pixels) ...
	float const FLAME_BALL_ROUND = 0.8f;	// ... and a billow at least this tall for its width.

	struct FlameLook
	{
		float BX, BY, BRx, BRy;			// Billow centre and the quad's half sizes.
		float SX, Base, SHalf, SHeight;	// Stem: base centre, the quad's half width and height.
		float Phase;					// 0 .. 1 through the burn (the billow cools as it rises).
	};

	// The look of art frame `frame` whose rectangle's top row is rect_top (canvas pixels); false for a frame not in the table.
	inline bool Flame_Look(int frame, float rect_top, FlameLook & look)
	{
		if (frame < 0 || frame >= FLAME_FRAMES) {
			return(false);
		}
		FlameFrame const & f = FLAME_FRAME_TABLE[frame];
		look.BX = f.BX;
		look.BY = f.BY;
		look.BRx = f.BRx / FLAME_BALL_SHARE;
		look.BRy = std::max(f.BRy, FLAME_BALL_ROUND * f.BRx) / FLAME_BALL_SHARE;
		look.SX = f.SX;
		look.Base = f.Base;
		look.SHalf = std::max(f.SHalf, FLAME_STEM_MIN_HALF) / FLAME_STEM_SHARE;
		look.SHeight = std::max(f.Base - rect_top, 1.0f) / FLAME_STEM_REACH;
		look.Phase = static_cast<float>(frame) / static_cast<float>(FLAME_FRAMES - 1);
		return(true);
	}

	// Colour and heat of the flame: orange, as the art's (its body is orange to deep red with few pale pixels).
	float const FLAME_TINT_R = 1.0f;
	float const FLAME_TINT_G = 0.40f;	// 0.52 still read yellower than the art in game.
	float const FLAME_TINT_B = 0.20f;
	float const FLAME_STEM_HEAT = 0.35f;	// p3 of the stem (0.9 drew round 1's white-yellow jet).
	float const FLAME_BALL_AGE0 = 0.5f;	// The billow's cooling (age) at the first frame ...
	float const FLAME_BALL_AGE1 = 0.85f;	// ... and at the last.

	// How strongly the flame burns in a frame of half width half and height height: 1 at the fullest frame, by area, at most
	// 1.2; 0 for an empty frame.
	inline float Flame_Strength(float half, float height)
	{
		if (!(half > 0.0f) || !(height > 0.0f)) {
			return(0.0f);
		}
		return(std::min(1.2f, std::sqrt((half * height) / (FLAME_FULL_HALF * FLAME_FULL_HEIGHT))));
	}

	// value moved toward target over dt game seconds with time constant FLAME_SMOOTH_S.
	inline float Flame_Follow(float value, float target, float dt)
	{
		float const k = 1.0f - std::exp(-std::clamp(dt, 0.0f, 0.5f) / FLAME_SMOOTH_S);
		return(value + (target - value) * k);
	}

	// A vent's pixel offset as a world offset in leptons, so a light put there projects onto the mouth: sideways a pixel
	// is 256 / 48 leptons along +X and as many along -Y (the screen row stays), upwards a pixel is 256 / 30 leptons of height.
	struct LeptonOffset
	{
		int X;
		int Y;
		int Z;
	};

	inline LeptonOffset Vent_Leptons(Vent const & vent)
	{
		int const side = static_cast<int>(std::lround(vent.Dx * 256.0f / 48.0f));
		LeptonOffset o;
		o.X = side;
		o.Y = -side;
		o.Z = static_cast<int>(std::lround(-vent.Dy * 256.0f / 30.0f));
		return(o);
	}

	// Localized sparking when a dropped upgrade visually seats onto its structure.
	float const CONNECT_SPARK_S = 0.34f;
	float const CONNECT_FLASH_S = 0.11f;
	int const CONNECT_SPARK_COUNT = 8;
	float const CONNECT_SPARK_GRAVITY = 240.0f;
	float const CONNECT_SPARK_TAIL_S = 0.032f;

	struct ConnectSpark
	{
		bool Live = false;
		float HeadX = 0.0f, HeadY = 0.0f;
		float TailX = 0.0f, TailY = 0.0f;
		float Left = 0.0f;
	};

	inline float Spark_Hash(unsigned seed, unsigned salt)
	{
		unsigned h = seed * 0x9E3779B1u ^ (salt + 0x7F4A7C15u) * 0x85EBCA77u;
		h ^= h >> 15;
		h *= 0x2C1B3C6Du;
		h ^= h >> 12;
		h *= 0x297A2D39u;
		h ^= h >> 15;
		return(static_cast<float>(h >> 8) / 16777216.0f);
	}

	inline float Connect_Flash(float dt)
	{
		if (dt < 0.0f || dt >= CONNECT_FLASH_S) {
			return(0.0f);
		}
		float const u = dt / CONNECT_FLASH_S;
		return(std::min(1.0f, dt / 0.015f) * (1.0f - u) * (1.0f - u));
	}

	inline ConnectSpark Connect_Spark(unsigned seed, int i, float dt, float span_px)
	{
		ConnectSpark out;
		if (dt < 0.0f || dt >= CONNECT_SPARK_S || i < 0 || i >= CONNECT_SPARK_COUNT) {
			return(out);
		}
		unsigned const salt = static_cast<unsigned>(i) * 16u;
		float const delay = 0.05f * Spark_Hash(seed, salt + 1u);
		float const life = 0.16f + 0.12f * Spark_Hash(seed, salt + 2u);
		float const age = dt - delay;
		if (age < 0.0f || age >= life) {
			return(out);
		}
		float const side = ((i & 1) == 0) ? -1.0f : 1.0f;
		float const ox = side * span_px * (0.30f + 0.70f * Spark_Hash(seed, salt + 3u));
		float const oy = (Spark_Hash(seed, salt + 4u) * 2.0f - 1.0f) * 1.5f;
		float const vx = side * (16.0f + 28.0f * Spark_Hash(seed, salt + 5u)) + (Spark_Hash(seed, salt + 6u) * 2.0f - 1.0f) * 5.0f;
		float const vy = -(20.0f + 32.0f * Spark_Hash(seed, salt + 7u));
		float const tail_age = std::max(0.0f, age - CONNECT_SPARK_TAIL_S);
		out.Live = true;
		out.HeadX = ox + vx * age;
		out.HeadY = oy + vy * age + 0.5f * CONNECT_SPARK_GRAVITY * age * age;
		out.TailX = ox + vx * tail_age;
		out.TailY = oy + vy * tail_age + 0.5f * CONNECT_SPARK_GRAVITY * tail_age * tail_age;
		out.Left = 1.0f - age / life;
		return(out);
	}
}
