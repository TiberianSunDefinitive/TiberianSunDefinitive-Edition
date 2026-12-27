/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

/*
 * Sun shadows on the ground (docs/gpu_lighting.md section 27): render-only helpers that need no engine types, so a
 * test can run them. The terrain shader (fs_gputerrain.sc, "Sun shadow") repeats Horizon_Slope, Face_Cover and
 * Occlusion, and the per-object shade of the sprite pass calls them directly; keep the constants and the arithmetic
 * equal.
 *
 * The sun is the one the painted unit shadows follow: a direction fixed on the map, a shadow length per unit of
 * height set by the hour's stretch and a darkness set by the hour's shadow darkness (ion.cpp DAYLIGHT_ROWS). While
 * the state is on, this cast shadow stands in for the stock cliff shadow shapes (isotype.cpp), which are not drawn.
 *
 * Geometry. A cliff of the tile art is a wall on a cell border between a low and a high cell, so the heights are a
 * step, not a slope. The receiver is a point of the world (plan position in cells, height in leptons) and the test is
 * a march from it toward the sun over the fine field, four values per cell: the cell heights bilinear, with a step of
 * two levels or more sharpened to a quarter cell across its mid contour. A straight wall stands on its cell border,
 * so its shadow begins on the foot line; a cliff line that runs diagonally over the cells is one line instead of a
 * staircase, so neither the shadow's edge nor the lit side of such a cliff shows the cells.
 */
namespace SunShadow
{
	// Map units: a cell is 256 leptons.
	inline constexpr float CELL_LEPTONS = 256.0f;
	inline constexpr float LEVEL_LEPTONS = 104.0f;
	inline constexpr float OCC_SCALE = 16.0f;			// gpulight.h GPU_LIGHT_OCC_SCALE.

	// The painted shadow direction on the screen (gpusprite.cpp PAINTED_SHADOW_DIR_X, _Y).
	inline constexpr float PAINTED_DIR_X = 0.9597f;
	inline constexpr float PAINTED_DIR_Y = -0.2809f;

	// Tuning constants (docs/gpu_lighting.md section 27.6).
	inline constexpr float CLIFF_TAN = 1.8f;			// Horizontal shadow length per unit of height at stretch 1: a four level cliff's shadow is at half strength 2.25 cells from its foot, where the stock cliff shadow shapes end.
	inline constexpr float DARK_NOON = 0.5f;			// Darkness of a painted shadow at noon (a darkening blit removes half).
	inline constexpr float MARCH_START = 64.0f;			// Leptons from the receiver to the first sample.
	inline constexpr float MARCH_STEP = 176.0f;			// Leptons between the later linear samples (narrower than a cell); the first four step at half this width so narrow ridges are not straddled.
	inline constexpr int MARCH_LINEAR = 12;				// Samples at linear spacing (6.4 cells); each later one lies MARCH_GROW times farther.
	inline constexpr float MARCH_GROW = 1.25f;
	inline constexpr int MARCH_STEPS = 18;				// 24.6 cells: past the whole shadow of a fourteen level cliff, the tallest a map holds, at stretch 1.3 (18 cells).
	inline constexpr int MARCH_REFINE = 3;				// Halvings round the best sample: the cliff's edge is found to an eighth of a step, or the shadow's edge shows the steps as bands.
	inline constexpr int MARCH_REFINE_ROCK = 5;			// And on a map with mountains: their crests lie many cells off, where the steps are long.
	inline constexpr float BIAS = 96.0f;				// Leptons the occluder must stand above the receiver: a ramp (104 a cell) shades nothing.
	inline constexpr float SOFT = 0.15f;					// Half width of the edge, in units of the threshold slope: keeps 1-level ramps lit (1 - SOFT = 0.85) while widening edges 1.5x.
	inline constexpr float CAST_INNER_SOFT = 0.25f;			// Minimum inward penumbra width on cast shadows (keeps 4+ level and dusk shadows softly feathered while preserving hour stretch ratio).
	inline constexpr float CAST_PENUMBRA_LEPTONS = 128.0f;	// Minimum world-space inner penumbra ramp (leptons), so short and close cliffs still feather gently.
	inline constexpr float CAST_PENUMBRA_CAP = 0.38f;		// Maximum inner edge expansion in units of threshold slope (keeps face cast tests solidly grounded).
	inline constexpr float CAST_PENUMBRA_MIN_DIST = 96.0f;	// Floor ray distance (leptons) near cliff feet so inner edge expansion stays bounded.
	inline constexpr float GRAZE_LO = 0.08f;			// Minimum alignment (uphill . SunDir) where a grazing cast shadow begins to appear.
	inline constexpr float GRAZE_HI = 0.58f;			// Alignment at which a cliff wall casts at full strength (east +X is 0.253, north -Y is 0.967).
	inline constexpr float GRAZE_WIDE = 2.5f;			// Extra inner edge width added at full grazing angle, in units of SOFT (without lowering 1 - SOFT).
	inline constexpr float GRAZE_GRAD = 1.35f;			// Half-span in cells over which the occluder's wall orientation is sampled (straddles staircase tread + riser).
	inline constexpr float FACE_FOOT_LO = 8.0f;			// Leptons above low ground where a bridge head's foot begins to clear cast shadows ...
	inline constexpr float FACE_FOOT_HI = 56.0f;		// ... and is whole above low ground (below rail ends at 60).
	inline constexpr float SPRITE_SHARE = 0.8f;			// Share of the darkness an object standing in the shadow takes.
	inline constexpr float FACTOR_MIN = 0.35f;			// The terrain colour is never scaled below this.

	inline constexpr int FINE = 4;						// Fine field values per cell and axis.
	inline constexpr float CLIFF_STEP = 200.0f;			// Height range of four neighbouring cells (leptons) from which the fine field holds a wall: two levels.
	inline constexpr int MARCH_BURY = 3;				// A receiver the fine field has inside a cliff whose ray is still inside after this many samples (0.94 cells, d = 240) takes continuous buried slope.
	inline constexpr float WALL_LO = 130.0f;			// Ground this much higher behind an upright pixel than in front of it begins to make it a face,
	inline constexpr float WALL_HI = 190.0f;			// and makes it one in full from here (one level is a ramp, two are a cliff).
	inline constexpr float REACH_STRETCH = 1.5f;		// The longest stretch the reach map allows for (the hour table's longest is 1.3); beyond it the march is never skipped.
	inline constexpr int REACH_CELLS = 27;				// Cells toward the sun the reach map looks (the march's 24.6 and the slack).
	inline constexpr int REACH_SLACK = 3;				// Cells of distance the reach map forgives an occluder (the cells its samples stand for).
	inline constexpr float REACH_MARGIN = 1.5f;			// Cells added to the distance the reach map lets a march end at.
	inline constexpr float FACE_REACH = 0.5f;			// Cells to either side of a face pixel at which the fine field gives its low and its high ground.
	inline constexpr float FACE_PUSH = 0.4f;			// Cells a face pixel's ray starts in front of its wall.
	inline constexpr float FACE_LIT = 0.10f;			// A face whose outward direction has at least this much of the sun direction is lit,
	inline constexpr float FACE_DARK = -0.6f;			// and one at or below this is in its own shade; between them the shade eases in, so a face the sun grazes from behind (an east face, -0.25) takes half.
	inline constexpr float FACE_SHARE = 0.25f;			// Share of the darkness a face takes of its own when turned from the sun: a little modelling only. The shade a cliff makes is the shadow it casts on the ground, which continues up its face from the foot (Face_Cover's cast); a whole face in its own shade read as a dark block stuck on the rock.
	// A face's facing is the fine field's slope over FACE_WIDE_1 and FACE_WIDE_2 cells round it as well as FACE_REACH: a diagonal cliff line is a staircase of walls a cell or two long, and only the wider slope gives the line's own direction, so its steps do not switch between lit and shaded.
	inline constexpr float FACE_WIDE_1 = 1.0f;
	inline constexpr float FACE_WIDE_2 = 1.5f;
	inline constexpr float FACE_NEAR_WEIGHT = 2.0f;		// Weight of the FACE_REACH difference in the facing (the shader's Face_Frame: vec2(gx, gy) * 2.0).
	// The shader eases a face's own shade where the art is painted dark (its crevices hold their painted shade already): full from TURN_LUM_HI, TURN_FLOOR of it at TURN_LUM_LO and below.
	inline constexpr float TURN_LUM_LO = 0.06f;
	inline constexpr float TURN_LUM_HI = 0.35f;
	inline constexpr float TURN_FLOOR = 0.35f;
	// Snow theatre: a shadow keeps the sky's blue (the share of the darkness each of red, green and blue takes).
	inline constexpr float SNOW_SHADE_R = 1.06f;
	inline constexpr float SNOW_SHADE_G = 1.0f;
	inline constexpr float SNOW_SHADE_B = 0.84f;

	/*
	 * Water painted on cliff and ramp pieces (the waterfall, cliff/water, water cave and water slope sets; gputerrain.cpp
	 * Water_Piece_Tile; in the snow theatre the waterfall sets only, whose ice is as bright as their foam elsewhere). The
	 * shader weighs each pixel of such a piece's upright image by how much its unlit art looks like falling water:
	 * Fall_Likeness over FALL_TAPS_X x FALL_TAPS_Y taps round it (FALL_TAP_DX, FALL_TAP_DY pixels apart, taller than wide
	 * because falls are drawn as vertical streaks), then Fall_Weight. Falling water takes no face shade of its own; other
	 * cliffs' shadows fall on it, and on the churned pool at its foot, lighter (FALL_CAST) and with an edge FALL_SOFT times
	 * as wide, averaged over FALL_SPREAD cells to either side along its wall.
	 */
	inline constexpr float FALL_LUM_LO = 0.30f;			// Temperate: foam and spray are bright (cliff rock's median is 0.24, the falls' 0.69),
	inline constexpr float FALL_LUM_HI = 0.45f;
	inline constexpr float FALL_BROWN = 0.08f;			// and not brown ((r - b) / (r + g + b) of rock).
	inline constexpr float FALL_SNOW_LUM_LO = 0.40f;	// Snow: bright,
	inline constexpr float FALL_SNOW_LUM_HI = 0.55f;
	inline constexpr float FALL_SNOW_BLUE_LO = 0.06f;	// less blue than ice ((b - r) / (r + g + b); ice's median 0.10, the falls' 0.06),
	inline constexpr float FALL_SNOW_BLUE_HI = 0.12f;
	inline constexpr float FALL_SNOW_SAT_LO = 0.20f;	// and greyer (ice's median saturation 0.27, the falls' 0.16).
	inline constexpr float FALL_SNOW_SAT_HI = 0.32f;
	inline constexpr int FALL_TAPS_X = 3;
	inline constexpr int FALL_TAPS_Y = 5;
	inline constexpr float FALL_TAP_DX = 2.0f;
	inline constexpr float FALL_TAP_DY = 2.0f;
	inline constexpr float FALL_WEIGHT_LO = 0.30f;		// Mean likeness at which a pixel begins to count as water,
	inline constexpr float FALL_WEIGHT_HI = 0.65f;		// and counts in full.
	inline constexpr float FALL_CAST = 0.55f;			// Share of a cast shadow's darkness falling water and the churned pool take.
	inline constexpr float FALL_SOFT = 2.5f;			// Edge width of a cast shadow on them, in units of SOFT (0.375 at SOFT = 0.15).
	inline constexpr float FALL_SPREAD = 0.3f;			// Cells along the wall to either side the cast on falling water is averaged over.
	inline constexpr float FALL_FLAT = 0.6f;			// Share of the face's slope falling water drops from its normal for the lights: spray takes lamp light from every side.
	/*
	 * The lighter cast fades in from an open end of a run of water pieces along its wall (the next cell along the wall is no
	 * water piece, so its rock takes the full cast): over FALL_END_PX pixels of an upright image, FALL_END_CELLS of a diamond.
	 * The run's ends and the wall's axis travel in the piece's kind code (Fall_Piece_Code, Fall_Shore_Code, Fall_Ends).
	 * A diamond's water is read over FALL_DIAMOND_TAPS_X x FALL_DIAMOND_TAPS_Y taps (FALL_TAP_DX_DIAMOND, FALL_TAP_DY_DIAMOND
	 * apart: wider than tall, as the same 15 taps) and weighed gently (Fall_Diamond_Weight), so the lighter cast eases over the
	 * art's own rock/water border in steps of a fifth. In the snow theatre a diamond's art is not read (snow and ice pass for
	 * foam pixel by pixel): there the churn and the shore's blue count alone.
	 */
	inline constexpr float FALL_END_PX = 12.0f;
	inline constexpr float FALL_END_CELLS = 0.5f;
	inline constexpr int FALL_DIAMOND_TAPS_X = 5;
	inline constexpr int FALL_DIAMOND_TAPS_Y = 3;
	inline constexpr float FALL_TAP_DX_DIAMOND = 3.0f;
	inline constexpr float FALL_TAP_DY_DIAMOND = 5.0f;
	inline constexpr float FALL_DIAMOND_LO = 0.15f;		// Mean likeness at which a diamond's pixel begins to count as water,
	inline constexpr float FALL_DIAMOND_HI = 0.85f;		// and counts in full.
	inline constexpr int FALL_ENDS_AXIS_Y = 1;			// Fall_Ends bits: the wall runs along the cell Y axis,
	inline constexpr int FALL_ENDS_OPEN_LEFT = 2;		// the run ends at the screen-left side of this cell,
	inline constexpr int FALL_ENDS_OPEN_RIGHT = 4;		// and at its screen-right side.
	inline constexpr int FALL_PIECE_BASE = 48;			// Kind of a water piece's diamond or image (gputerrain.h WATER_PIECE_CODE): 48 + kind (0 or 2) + axis + 4 left + 8 right, 48 .. 63.
	inline constexpr int FALL_SHORE_BASE = 37;			// Kind of its shore diamond (gputerrain.h SHORE_FALL_CODE): 37 + the Fall_Ends bits, 37 .. 44.

	/*
	 * Elevated bridges. An intact span is a slab over the cells under its deck (CellClass::IsUnderBridge): its top at the
	 * deck (cell height + BRIDGE_LEPTON_HEIGHT), its underside DECK_THICK below (the girder and rails the art paints).
	 * The air under it is open, so a ray that passes beneath the underside or above the top is not stopped. Only a
	 * receiver below the underside takes the slab's shadow; the deck, the rails and the bridge heads never take it.
	 */
	inline constexpr float BRIDGE_LEPTONS = 416.0f;		// globals BRIDGE_LEPTON_HEIGHT: the deck above the cell's ground.
	inline constexpr float DECK_THICK = 280.0f;			// Deck top to the span's underside (the art's girder: about 30 of its 48 pixels).
	inline constexpr float DECK_THICK_THIN = 70.0f;		// Thin suspension deck slab (about 8 screen rows).
	inline constexpr uint16_t DECK_THIN_MARK = 1u;		// Lowest bit of a deck height code: set for thin suspension slabs (heights are integer leptons x OCC_SCALE).
	inline constexpr float DECK_BIAS = 16.0f;			// A receiver must lie this far below the underside to take the slab's shadow.

	/// Encodes the thin-slab flag into bit 0 of a deck code (0 stays 0).
	inline constexpr uint16_t Pack_Deck_Code(uint16_t code, bool thin)
	{
		uint16_t const base = static_cast<uint16_t>(code & ~DECK_THIN_MARK);
		return (base == 0) ? uint16_t(0) : (thin ? static_cast<uint16_t>(base | DECK_THIN_MARK) : base);
	}

	inline constexpr bool Deck_Code_Is_Thin(uint16_t code)
	{
		return (code & DECK_THIN_MARK) != 0;
	}

	inline constexpr float Deck_Code_Top(uint16_t code)
	{
		return static_cast<float>(code & ~DECK_THIN_MARK) * (1.0f / OCC_SCALE);
	}
	inline constexpr int DECK_SAMPLES = 4;				// Samples of the deck's footprint over the stretch of the ray that lies at the slab's height.
	inline constexpr int DECK_REACH = 10;				// Cells toward the sun the deck reach looks: a deck 416 above the receiver shades at most 4.8 cells away at stretch 1.5, and the slack.
	inline constexpr float DECK_SHELTER = 0.65f;		// Shade under a deck where the sun reaches, as a share of the full shadow: the span shuts out most of the sky there.
	inline constexpr float DECK_SHELTER_REACH = 0.5f;	// Cells from the receiver to the four samples of the deck's footprint for it: it begins at the deck's edge and is whole about half a cell further in.

	// Painted shadows of objects drawn with a soft edge (fs_gpusprite.sc Shadow_Soft_Cover): the edge's radius in pixels.
	inline constexpr float PENUMBRA_MIN = 0.5f;			// At the caster's foot.
	inline constexpr float PENUMBRA_FOOT = 1.25f;		// The first stretch of the run grows a quarter pixel a pixel up to this,
	inline constexpr float PENUMBRA_RUN = 0.067f;		// then this much a pixel of run (gpulight.h CAST_SOFT_GROW 0.008 px a lepton along the painted direction),
	inline constexpr float PENUMBRA_LIFT = 0.008f;		// and this much a lepton the caster is above the ground (an aircraft, a jumpjet),
	inline constexpr float PENUMBRA_MAX = 4.5f;			// never wider than this (gpusprite.cpp CAST_SHADOW_MARGIN leaves room for it).

	/// The soft edge's radius (px) of a painted shadow `run_px` pixels from its caster along the painted direction, the caster `lift` leptons above the ground.
	inline float Penumbra_Px(float run_px, float lift)
	{
		float const run = std::max(run_px, 0.0f);
		float const r = std::min(run * 0.25f, PENUMBRA_FOOT) + PENUMBRA_RUN * run + PENUMBRA_LIFT * std::max(lift, 0.0f);
		return std::clamp(r, PENUMBRA_MIN, PENUMBRA_MAX);
	}

	struct State
	{
		bool On = false;
		float SunX = 0.0f;			// Map direction toward the sun (unit), the opposite of the way shadows fall.
		float SunY = 1.0f;
		float Tan = CLIFF_TAN;		// Shadow length per unit of height now.
		float Shelter = DECK_SHELTER;	// Shade under the deck of an elevated span.
		float Dark = DARK_NOON;		// Share of the light a shadow removes now.
	};

	/// Map direction (unit) of a shadow that falls along screen direction (dx, dy): X = (Gx + Gy) / 2, Y = (Gy - Gx) / 2 with G = (dx, 2 dy).
	inline void Map_Dir_From_Screen(float dx, float dy, float & mx, float & my)
	{
		float const gx = dx;
		float const gy = 2.0f * dy;
		float const x = (gx + gy) * 0.5f;
		float const y = (gy - gx) * 0.5f;
		float const l = std::sqrt(x * x + y * y);
		if (l < 1.0e-6f) {
			mx = 0.0f;
			my = -1.0f;
			return;
		}
		mx = x / l;
		my = y / l;
	}

	/// The shared state from the hour's darkness and stretch (the values GpuSprite_Set_Painted_Shadow takes).
	inline State Make_State(bool on, float dark, float stretch)
	{
		State s;
		s.On = on;
		float mx, my;
		Map_Dir_From_Screen(PAINTED_DIR_X, PAINTED_DIR_Y, mx, my);
		s.SunX = -mx;
		s.SunY = -my;
		s.Tan = CLIFF_TAN * std::clamp(stretch, 0.25f, 4.0f);
		s.Dark = std::clamp(dark, 0.0f, 0.95f);
		return s;
	}

	/// Length of the shadow a caster of this height throws, in leptons.
	inline float Shadow_Length(State const & s, float height_leptons)
	{
		return std::max(height_leptons, 0.0f) * s.Tan;
	}

	inline float Smooth(float e0, float e1, float x)
	{
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	}

	// Lowest bit of a cell's height code: the cell belongs to a mountain whose rock the code holds (rockrise.h RockRise::MARK).
	inline constexpr uint16_t ROCK_MARK = 1;

	// The ground heights, one per cell (the light pass's ground map, with the mountains' rock on it).
	struct Field
	{
		int W = 0;
		int H = 0;
		uint16_t const * Cells = nullptr;	// Row-major, leptons x OCC_SCALE.
		bool Marks = false;					// The map has mountains: every fine texel says in its lowest bit whether it lies at one (ROCK_MARK).
	};

	inline uint16_t Cell_Code(Field const & f, int x, int y)
	{
		x = std::clamp(x, 0, f.W - 1);
		y = std::clamp(y, 0, f.H - 1);
		return f.Cells[static_cast<size_t>(y) * static_cast<size_t>(f.W) + static_cast<size_t>(x)];
	}

	inline float Cell_Height(Field const & f, int x, int y)
	{
		return static_cast<float>(Cell_Code(f, x, y)) * (1.0f / OCC_SCALE);
	}

	/// Bilinear height between four cell heights (a at the lower x and y, b beyond it in x, c in y, d in both), tx and ty of the way across.
	inline float Fine_Blend(float a, float b, float c, float d, float tx, float ty)
	{
		float const diag_main = std::abs(a - d);
		float const diag_anti = std::abs(b - c);
		if (diag_main < diag_anti) {
			if (ty >= tx) {
				return a * (1.0f - ty) + c * (ty - tx) + d * tx;
			}
			return a * (1.0f - tx) + b * (tx - ty) + d * ty;
		}
		if (diag_anti < diag_main) {
			if (tx + ty <= 1.0f) {
				return a * (1.0f - tx - ty) + b * tx + c * ty;
			}
			return b * (1.0f - ty) + c * (1.0f - tx) + d * (tx + ty - 1.0f);
		}
		return (a + (b - a) * tx) * (1.0f - ty) + (c + (d - c) * tx) * ty;
	}

	/// A bilinear height between a wall's low and high ground, sharpened to a quarter cell across the mid contour.
	inline float Fine_Step(float hb, float lo, float hi)
	{
		return lo + (hi - lo) * std::clamp(4.0f * (hb - lo) / (hi - lo) - 1.5f, 0.0f, 1.0f);
	}

	/// The fine field's value (leptons) between four cell heights: bilinear, and a wall where they span CLIFF_STEP or more. slope: all four lie in a mountain, whose rock slopes from cell to cell.
	inline float Fine_Mix(float a, float b, float c, float d, float tx, float ty, bool slope = false)
	{
		float const hb = Fine_Blend(a, b, c, d, tx, ty);
		float const lo = std::min(std::min(a, b), std::min(c, d));
		float const hi = std::max(std::max(a, b), std::max(c, d));
		if (slope || hi - lo < CLIFF_STEP) {
			return hb;
		}
		return Fine_Step(hb, lo, hi);
	}

	/// The fine field's value (leptons) at fine texel (fx, fy) of the cell grid: texel i lies at (i + 0.5) / FINE cells.
	inline float Fine_Value(Field const & f, int fx, int fy)
	{
		float const px = (static_cast<float>(fx) + 0.5f) * (1.0f / FINE) - 0.5f;
		float const py = (static_cast<float>(fy) + 0.5f) * (1.0f / FINE) - 0.5f;
		float const ix = std::floor(px);
		float const iy = std::floor(py);
		int const x = static_cast<int>(ix);
		int const y = static_cast<int>(iy);
		bool const slope = (Cell_Code(f, x, y) & Cell_Code(f, x + 1, y) & Cell_Code(f, x, y + 1) & Cell_Code(f, x + 1, y + 1) & ROCK_MARK) != 0;
		return Fine_Mix(Cell_Height(f, x, y), Cell_Height(f, x + 1, y), Cell_Height(f, x, y + 1), Cell_Height(f, x + 1, y + 1), px - ix, py - iy, slope);
	}

	/// A fine field value as the maps store it (leptons x OCC_SCALE).
	inline uint16_t Fine_Code(float leptons)
	{
		return static_cast<uint16_t>(std::clamp(leptons * OCC_SCALE + 0.5f, 0.0f, 65535.0f));
	}

	/// A fine texel's value with the mark of the cells round it (cells: their codes, or-ed) in its lowest bit.
	inline uint16_t Fine_Marked(uint16_t code, int cells)
	{
		return static_cast<uint16_t>((code & ~int(ROCK_MARK)) | (cells & int(ROCK_MARK)));
	}

	/// The codes of the four cells round fine texel (fx, fy), or-ed.
	inline int Fine_Cells(Field const & f, int fx, int fy)
	{
		int const x = static_cast<int>(std::floor((static_cast<float>(fx) + 0.5f) * (1.0f / FINE) - 0.5f));
		int const y = static_cast<int>(std::floor((static_cast<float>(fy) + 0.5f) * (1.0f / FINE) - 0.5f));
		return Cell_Code(f, x, y) | Cell_Code(f, x + 1, y) | Cell_Code(f, x, y + 1) | Cell_Code(f, x + 1, y + 1);
	}

	/// Fills the fine texels of cells [x0, x1) x [y0, y1) of a square fine map `side` cells wide, one value a texel (leptons x OCC_SCALE).
	inline void Build_Fine(Field const & f, int x0, int y0, int x1, int y1, uint16_t * out, int side)
	{
		x0 = std::clamp(x0, 0, side);
		y0 = std::clamp(y0, 0, side);
		x1 = std::clamp(x1, 0, side);
		y1 = std::clamp(y1, 0, side);
		size_t const pitch = static_cast<size_t>(side) * FINE;
		for (int fy = y0 * FINE; fy < y1 * FINE; ++fy) {
			uint16_t * row = out + static_cast<size_t>(fy) * pitch;
			for (int fx = x0 * FINE; fx < x1 * FINE; ++fx) {
				uint16_t const code = Fine_Code(Fine_Value(f, fx, fy));
				row[fx] = f.Marks ? Fine_Marked(code, Fine_Cells(f, fx, fy)) : code;
			}
		}
	}

	/// The sixteen fine texels of cell (cx, cy), row by row, equal to Build_Fine's: the nine cell heights they draw on are read once, and level ground (most of a map) is the cell's own height in every texel.
	inline void Fine_Cell(Field const & f, int cx, int cy, uint16_t out[FINE * FINE])
	{
		static_assert(FINE == 4, "the texel offsets below are a quarter cell apart");
		uint16_t h[3][3];
		bool level = true;
		for (int j = 0; j < 3; ++j) {
			int const y = std::clamp(cy + j - 1, 0, f.H - 1);
			for (int i = 0; i < 3; ++i) {
				int const x = std::clamp(cx + i - 1, 0, f.W - 1);
				h[j][i] = f.Cells[static_cast<size_t>(y) * static_cast<size_t>(f.W) + static_cast<size_t>(x)];
				level = level && h[j][i] == h[0][0];
			}
		}
		if (level) {
			std::fill(out, out + FINE * FINE, h[0][0]);
			return;
		}
		// Texels 0 and 1 of a cell lie between the cell before it and itself, 2 and 3 between itself and the next.
		static constexpr float PART[FINE] = { 0.625f, 0.875f, 0.125f, 0.375f };
		float v[3][3];
		for (int j = 0; j < 3; ++j) {
			for (int i = 0; i < 3; ++i) {
				v[j][i] = static_cast<float>(h[j][i]) * (1.0f / OCC_SCALE);
			}
		}
		for (int qy = 0; qy < 2; ++qy) {
			for (int qx = 0; qx < 2; ++qx) {
				// The four texels between the same four cells: level cells give their height, and whether they hold a wall is found once.
				float const a = v[qy][qx];
				float const b = v[qy][qx + 1];
				float const c = v[qy + 1][qx];
				float const d = v[qy + 1][qx + 1];
				bool const same = h[qy][qx] == h[qy][qx + 1] && h[qy][qx] == h[qy + 1][qx] && h[qy][qx] == h[qy + 1][qx + 1];
				float const lo = std::min(std::min(a, b), std::min(c, d));
				float const hi = std::max(std::max(a, b), std::max(c, d));
				bool const slope = (h[qy][qx] & h[qy][qx + 1] & h[qy + 1][qx] & h[qy + 1][qx + 1] & ROCK_MARK) != 0;
				bool const wall = !(slope || hi - lo < CLIFF_STEP);
				int const marks = h[qy][qx] | h[qy][qx + 1] | h[qy + 1][qx] | h[qy + 1][qx + 1];
				for (int ty = qy * 2; ty < qy * 2 + 2; ++ty) {
					for (int tx = qx * 2; tx < qx * 2 + 2; ++tx) {
						if (same) {
							out[ty * FINE + tx] = h[qy][qx];
							continue;
						}
						float const hb = Fine_Blend(a, b, c, d, PART[tx], PART[ty]);
						uint16_t const code = Fine_Code(wall ? Fine_Step(hb, lo, hi) : hb);
						out[ty * FINE + tx] = f.Marks ? Fine_Marked(code, marks) : code;
					}
				}
			}
		}
	}

	/// For cells [x0, x1) x [y0, y1) of a square map `side` cells wide: the highest ground of the five by five cells round each (leptons x OCC_SCALE).
	inline void Build_High(Field const & f, int x0, int y0, int x1, int y1, uint16_t * out, int side)
	{
		x0 = std::clamp(x0, 0, side);
		y0 = std::clamp(y0, 0, side);
		x1 = std::clamp(x1, 0, side);
		y1 = std::clamp(y1, 0, side);
		for (int y = y0; y < y1; ++y) {
			for (int x = x0; x < x1; ++x) {
				uint16_t h = 0;
				for (int j = std::max(y - 2, 0); j <= std::min(y + 2, f.H - 1); ++j) {
					for (int i = std::max(x - 2, 0); i <= std::min(x + 2, f.W - 1); ++i) {
						h = std::max(h, f.Cells[static_cast<size_t>(j) * static_cast<size_t>(f.W) + static_cast<size_t>(i)]);
					}
				}
				out[static_cast<size_t>(y) * static_cast<size_t>(side) + static_cast<size_t>(x)] = h;
			}
		}
	}

	/// Leptons of height a shadow's upper edge loses per cell of distance at the longest stretch the reach map allows for: the least it can lose.
	inline constexpr float Reach_Fall(void)
	{
		return (1.0f - SOFT) * CELL_LEPTONS / (CLIFF_TAN * REACH_STRETCH);
	}

	// The reach map's samples: sample k of a cell lies (Dx[k], Dy[k]) cells from it toward the sun, where a shadow's upper edge has lost Fall[k] (leptons x OCC_SCALE; it never shrinks with k).
	struct Taps
	{
		int Dx[REACH_CELLS + 1];
		int Dy[REACH_CELLS + 1];
		float Fall[REACH_CELLS + 1];
	};

	inline Taps Make_Taps(void)
	{
		Taps t;
		float mx, my;
		Map_Dir_From_Screen(PAINTED_DIR_X, PAINTED_DIR_Y, mx, my);
		float const fall = Reach_Fall() * OCC_SCALE;
		for (int k = 0; k <= REACH_CELLS; ++k) {
			t.Dx[k] = static_cast<int>(std::lround(-mx * static_cast<float>(k)));
			t.Dy[k] = static_cast<int>(std::lround(-my * static_cast<float>(k)));
			t.Fall[k] = fall * static_cast<float>(std::max(k - REACH_SLACK, 0));
		}
		return t;
	}

	/// The reach of cell (x, y) from Build_High's map. ceiling: a height no cell of that map exceeds; the samples end where even ground that high could add nothing.
	inline uint16_t Reach_Cell(uint16_t const * high, int side, int x, int y, Taps const & t, float ceiling = 65535.0f)
	{
		float best = 0.0f;
		for (int k = 0; k <= REACH_CELLS; ++k) {
			if (ceiling - t.Fall[k] <= best) {
				break;
			}
			// Past the map's edge the march reads the edge (the texture clamps), so this does too.
			int const sx = std::clamp(x + t.Dx[k], 0, side - 1);
			int const sy = std::clamp(y + t.Dy[k], 0, side - 1);
			best = std::max(best, static_cast<float>(high[static_cast<size_t>(sy) * static_cast<size_t>(side) + static_cast<size_t>(sx)]) - t.Fall[k]);
		}
		return static_cast<uint16_t>(std::min(best, 65535.0f));
	}

	/// The reach map, for cells [x0, x1) x [y0, y1): the height (leptons x OCC_SCALE) under which a receiver in the cell or one beside it can be in shadow at any stretch up to REACH_STRETCH. A receiver whose height plus the bias is at or above it stands in the open, and its march is skipped (the shader's first fetch reads it). `high` is Build_High's map: it covers the cells a sample of the march, a texel of the fine field or a face's ray start can draw on.
	inline void Build_Reach(uint16_t const * high, int x0, int y0, int x1, int y1, uint16_t * out, int side, float ceiling = 65535.0f)
	{
		x0 = std::clamp(x0, 0, side);
		y0 = std::clamp(y0, 0, side);
		x1 = std::clamp(x1, 0, side);
		y1 = std::clamp(y1, 0, side);
		Taps const taps = Make_Taps();
		for (int y = y0; y < y1; ++y) {
			for (int x = x0; x < x1; ++x) {
				out[static_cast<size_t>(y) * static_cast<size_t>(side) + static_cast<size_t>(x)] = Reach_Cell(high, side, x, y, taps, ceiling);
			}
		}
	}

	/// Leptons toward the sun beyond which no ground can shade a receiver whose cell's reach stands `room` leptons above its height plus the bias, at shadow length `tan`: the march may end there. An occluder k cells away is no higher than the reach plus the fall over k - REACH_SLACK cells, and must stand (1 - SOFT) x k cells / tan above the receiver to shade it.
	inline float March_Limit(float room, float tan)
	{
		float const gap = (1.0f - SOFT) * CELL_LEPTONS / tan - Reach_Fall();
		float const cells = (room - Reach_Fall() * static_cast<float>(REACH_SLACK)) / std::max(gap, 1.0e-3f);
		return (std::max(cells, static_cast<float>(REACH_SLACK)) + REACH_MARGIN) * CELL_LEPTONS;
	}

	/// True when the reach map says a receiver of height z in cell (x, y) stands in the open.
	inline bool Reach_Skips(uint16_t const * reach, int side, int x, int y, float z)
	{
		if (x < 0 || y < 0 || x >= side || y >= side) {
			return false;
		}
		return static_cast<float>(reach[static_cast<size_t>(y) * static_cast<size_t>(side) + static_cast<size_t>(x)]) * (1.0f / OCC_SCALE) - z - BIAS <= 0.0f;
	}

	// The fine map: square, `Side` cells wide, FINE x FINE texels a cell (Build_Fine), and the cell heights it was built from (Side x Side).
	// Decks and DeckReach (optional, Side x Side, leptons x OCC_SCALE): the deck top of an intact elevated span over the cell (0: none), and the deck reach (Ground::Deck_Reach_Cell).
	// Own (optional, OwnPitch cells a row, at least Side rows): the cells' own heights, for the cells whose height in Cells is a mountain's rock.
	struct Fine
	{
		int Side = 0;
		uint16_t const * Texels = nullptr;
		uint16_t const * Cells = nullptr;
		uint16_t const * Decks = nullptr;
		uint16_t const * DeckReach = nullptr;
		uint16_t const * Own = nullptr;
		int OwnPitch = 0;
		bool Marks = false;			// Field::Marks of the texels.
	};

	inline float Fine_Texel(Fine const & f, int fx, int fy)
	{
		int const n = f.Side * FINE;
		fx = std::clamp(fx, 0, n - 1);
		fy = std::clamp(fy, 0, n - 1);
		return static_cast<float>(f.Texels[static_cast<size_t>(fy) * static_cast<size_t>(n) + static_cast<size_t>(fx)]) * (1.0f / OCC_SCALE);
	}

	/// The fine field (leptons) at a position in cells, bilinear between texel centres, edges clamped as the texture is.
	inline float Fine_At(Fine const & f, float cx, float cy)
	{
		float const px = cx * FINE - 0.5f;
		float const py = cy * FINE - 0.5f;
		float const ix = std::floor(px);
		float const iy = std::floor(py);
		float const tx = px - ix;
		float const ty = py - iy;
		int const x = static_cast<int>(ix);
		int const y = static_cast<int>(iy);
		float const a = Fine_Texel(f, x, y);
		float const b = Fine_Texel(f, x + 1, y);
		float const c = Fine_Texel(f, x, y + 1);
		float const d = Fine_Texel(f, x + 1, y + 1);
		return (a + (b - a) * tx) * (1.0f - ty) + (c + (d - c) * tx) * ty;
	}

	/// True where the fine texel that holds a position in cells lies at a mountain.
	inline bool Rock_At(Fine const & f, float cx, float cy)
	{
		if (!f.Marks) {
			return false;
		}
		int const n = f.Side * FINE;
		int const fx = std::clamp(static_cast<int>(std::floor(cx * FINE)), 0, n - 1);
		int const fy = std::clamp(static_cast<int>(std::floor(cy * FINE)), 0, n - 1);
		return (f.Texels[static_cast<size_t>(fy) * static_cast<size_t>(n) + static_cast<size_t>(fx)] & ROCK_MARK) != 0;
	}

	/// The own height (leptons) of the cell that holds a position in cells, without the rock of a mountain on it; zero outside the map.
	inline float Cell_At(Fine const & f, float cx, float cy)
	{
		int const x = static_cast<int>(std::floor(cx));
		int const y = static_cast<int>(std::floor(cy));
		if (x < 0 || y < 0 || x >= f.Side || y >= f.Side) {
			return 0.0f;
		}
		uint16_t code = f.Cells[static_cast<size_t>(y) * static_cast<size_t>(f.Side) + static_cast<size_t>(x)];
		if ((code & ROCK_MARK) != 0 && f.Own != nullptr) {
			code = f.Own[static_cast<size_t>(y) * static_cast<size_t>(f.OwnPitch) + static_cast<size_t>(x)];
		}
		return static_cast<float>(code) * (1.0f / OCC_SCALE);
	}

	/// The steepest slope (rise over run, leptons) up toward the sun over the fine field from a receiver at (cx, cy) cells and height z, plus the distance `out_dist` (leptons, 0 for buried/open) to that occluding edge.
	inline float Horizon_Slope_Hit(Fine const & f, float cx, float cy, float z, State const & s, float & out_dist, float limit = 1.0e9f)
	{
		out_dist = 0.0f;
		auto const rise = [&](float d) {
			float const dc = d * (1.0f / CELL_LEPTONS);
			return Fine_At(f, cx + s.SunX * dc, cy + s.SunY * dc) - z - BIAS;
		};
		float const r0 = Fine_At(f, cx, cy) - z - BIAS;
		bool open = !(r0 > 0.0f);
		float open_d = open ? 0.0f : 1.0e9f;
		float const open_at = std::max(0.5f * (r0 + BIAS) - BIAS, 0.0f);
		float best = 0.0f;
		float best_d = MARCH_START;
		float best_step = MARCH_STEP;
		float d = MARCH_START;
		float prev = 0.0f;
		for (int i = 0; i < MARCH_STEPS && d <= limit; ++i) {
			float const r = rise(d);
			if (!open && r <= open_at) {
				open = true;
				open_d = d;
			}
			float const w_open = open ? 1.0f : Smooth(8.0f, 64.0f, r - r0);
			float const v = (w_open * r) / d;
			if (v > best) {
				best = v;
				best_d = d;
				best_step = d - prev;
			}
			if (i + 1 == MARCH_BURY && !open) {
				float const bury_slope = r0 * (1.0f / 48.0f);
				out_dist = best_d;
				return std::max(bury_slope, best);
			}
			prev = d;
			float const step_inc = (i < 4) ? 0.5f * MARCH_STEP : MARCH_STEP;
			d = (i + 1 < MARCH_LINEAR) ? d + step_inc : d * MARCH_GROW;
		}
		if (best <= 0.0f) {
			return 0.0f;
		}
		auto const refine_slope = [&](float dd) {
			float const rr = rise(dd);
			float const w = (dd >= open_d) ? 1.0f : Smooth(8.0f, 64.0f, rr - r0);
			return (w * rr) / dd;
		};
		float half = best_step * 0.5f;
		int const halvings = f.Marks ? MARCH_REFINE_ROCK : MARCH_REFINE;
		for (int k = 0; k < halvings; ++k) {
			float const lo = std::max(best_d - half, 8.0f);
			float const hi = best_d + half;
			float const r_lo = refine_slope(lo);
			float const r_hi = refine_slope(hi);
			if (r_lo > best) {
				best = r_lo;
				best_d = lo;
			}
			if (r_hi > best) {
				best = r_hi;
				best_d = hi;
			}
			half *= 0.5f;
		}
		out_dist = best_d;
		return best;
	}

	inline float Horizon_Slope(Fine const & f, float cx, float cy, float z, State const & s, float limit = 1.0e9f)
	{
		float hit_d = 0.0f;
		return Horizon_Slope_Hit(f, cx, cy, z, s, hit_d, limit);
	}

	/// Grazing attenuation of a wall's cast shadow from its uphill alignment with the sun at the hit point `dist` leptons along the ray. A mountain is no wall: its shadow is whole from every side.
	inline float Graze_Factor(Fine const & f, float cx, float cy, State const & s, float slope, float dist)
	{
		if (slope <= 0.0f || dist <= 0.0f) {
			return 1.0f;
		}
		float const dc = dist * (1.0f / CELL_LEPTONS);
		float const hx = cx + s.SunX * dc;
		float const hy = cy + s.SunY * dc;
		if (Rock_At(f, hx, hy)) {
			return 1.0f;
		}
		float const rn = 0.50f;
		float const near_x = Fine_At(f, hx + rn, hy) - Fine_At(f, hx - rn, hy);
		float const near_y = Fine_At(f, hx, hy + rn) - Fine_At(f, hx, hy - rn);
		float const rw = GRAZE_GRAD;
		float const rs = 0.80f;
		float const wide_x = (Fine_At(f, hx + rw, hy - rs) - Fine_At(f, hx - rw, hy - rs))
			+ (Fine_At(f, hx + rw, hy) - Fine_At(f, hx - rw, hy))
			+ (Fine_At(f, hx + rw, hy + rs) - Fine_At(f, hx - rw, hy + rs));
		float const wide_y = (Fine_At(f, hx - rs, hy + rw) - Fine_At(f, hx - rs, hy - rw))
			+ (Fine_At(f, hx, hy + rw) - Fine_At(f, hx, hy - rw))
			+ (Fine_At(f, hx + rs, hy + rw) - Fine_At(f, hx + rs, hy - rw));
		float const gx = near_x * 1.6f + wide_x;
		float const gy = near_y * 1.6f + wide_y;
		float const gl = std::sqrt(gx * gx + gy * gy);
		if (gl <= 1.0f) {
			return 1.0f;
		}
		return Smooth(GRAZE_LO, GRAZE_HI, (gx * s.SunX + gy * s.SunY) / gl);
	}

	/// Share of the pixel in shadow for a sun whose shadows are `tan` long per unit of height: the ray to the sun climbs 1 / tan per unit run.
	inline float Occlusion(float slope, float tan)
	{
		return Smooth(1.0f - SOFT, 1.0f + SOFT, slope * tan);
	}

	/// Cast shadow share with grazing wall attenuation and inward penumbra softening (keeps the 1 - SOFT reach cutoff unchanged).
	inline float Occlusion_Cast(Fine const & f, float cx, float cy, State const & s, float slope, float dist)
	{
		float const t = slope * s.Tan;
		if (t <= 1.0f - SOFT) {
			return 0.0f;
		}
		float const graze = Graze_Factor(f, cx, cy, s, slope, dist);
		float const wide = 1.0f + GRAZE_WIDE * (1.0f - graze);
		float const k_in = std::max(CAST_INNER_SOFT, std::min(CAST_PENUMBRA_CAP, CAST_PENUMBRA_LEPTONS / std::max(dist, CAST_PENUMBRA_MIN_DIST)));
		return Smooth(1.0f - SOFT, 1.0f + k_in * wide, t) * graze;
	}

	// A per-cell map read as the texture reads it: each cell's value in its FINE x FINE texels, bilinear between texel centres, edges clamped.
	template <typename Value>
	inline float Cell_Texels_At(int side, float cx, float cy, Value const & value)
	{
		int const n = side * FINE;
		float const px = cx * FINE - 0.5f;
		float const py = cy * FINE - 0.5f;
		float const ix = std::floor(px);
		float const iy = std::floor(py);
		float const tx = px - ix;
		float const ty = py - iy;
		auto const at = [&](int fx, int fy) {
			fx = std::clamp(fx, 0, n - 1);
			fy = std::clamp(fy, 0, n - 1);
			return value(static_cast<size_t>(fy / FINE) * static_cast<size_t>(side) + static_cast<size_t>(fx / FINE));
		};
		int const x = static_cast<int>(ix);
		int const y = static_cast<int>(iy);
		float const a = at(x, y);
		float const b = at(x + 1, y);
		float const c = at(x, y + 1);
		float const d = at(x + 1, y + 1);
		return (a + (b - a) * tx) * (1.0f - ty) + (c + (d - c) * tx) * ty;
	}

	/// Share of a position in cells covered by an intact deck (the deck page's R channel).
	inline float Deck_At(Fine const & f, float cx, float cy)
	{
		return Cell_Texels_At(f.Side, cx, cy, [&](size_t i) { return f.Decks[i] != 0 ? 1.0f : 0.0f; });
	}

	/// The deck reach at a position in cells, leptons (the deck page's G channel; the fine page's G holds the larger of it and the reach).
	inline float Deck_Top_At(Fine const & f, float cx, float cy)
	{
		return Cell_Texels_At(f.Side, cx, cy, [&](size_t i) { return Deck_Code_Top(f.DeckReach[i]); });
	}

	/// True when the cell's deck reach code carries the thin-slab bit (point-sampled so bilinear filtering never corrupts bit 0).
	inline bool Deck_Thin_At(Fine const & f, float cx, float cy)
	{
		int const n = f.Side * FINE;
		int const fx = std::clamp(static_cast<int>(std::floor(cx * FINE)), 0, n - 1);
		int const fy = std::clamp(static_cast<int>(std::floor(cy * FINE)), 0, n - 1);
		return Deck_Code_Is_Thin(f.DeckReach[static_cast<size_t>(fy / FINE) * static_cast<size_t>(f.Side) + static_cast<size_t>(fx / FINE)]);
	}

	/// Share of a receiver at (cx, cy) cells and height z in the shadow of an elevated span's slab. The ray toward the sun lies at the slab's height over [(underside - z) tan, (top - z) tan]; that stretch, widened by the edge's share of the distance, is averaged over the deck's footprint, so a ray that passes under the span is lit and the edge widens with the distance from the deck.
	inline float Deck_Cover(Fine const & f, float cx, float cy, float z, State const & s)
	{
		if (f.Decks == nullptr || f.DeckReach == nullptr || f.Side <= 0) {
			return 0.0f;
		}
		float const top = Deck_Top_At(f, cx, cy);
		float const thick = Deck_Thin_At(f, cx, cy) ? DECK_THICK_THIN : DECK_THICK;
		float const under = top - thick;
		if (top <= 0.0f || z + DECK_BIAS >= under) {
			return 0.0f;
		}
		float const d0 = (under - z) * s.Tan * (1.0f - SOFT);
		float const d1 = (top - z) * s.Tan * (1.0f + SOFT);
		float sum = 0.0f;
		for (int i = 0; i < DECK_SAMPLES; ++i) {
			float const dc = (d0 + (d1 - d0) * (static_cast<float>(i) + 0.5f) / static_cast<float>(DECK_SAMPLES)) * (1.0f / CELL_LEPTONS);
			sum += Deck_At(f, cx + s.SunX * dc, cy + s.SunY * dc);
		}
		return sum / static_cast<float>(DECK_SAMPLES);
	}

	/// Share of the light a receiver at (cx, cy) cells and height z lacks because the deck of an elevated span lies over it, wherever the sun stands. An east-west span's shadow falls behind the span: without this the ground seen under it would be as light as the open ground.
	inline float Deck_Shelter(Fine const & f, float cx, float cy, float z, State const & s)
	{
		if (s.Shelter <= 0.0f || f.Decks == nullptr || f.DeckReach == nullptr || f.Side <= 0) {
			return 0.0f;
		}
		float const top = Deck_Top_At(f, cx, cy);
		float const thick = Deck_Thin_At(f, cx, cy) ? DECK_THICK_THIN : DECK_THICK;
		if (top <= 0.0f || z + DECK_BIAS >= top - thick) {
			return 0.0f;
		}
		float const r = DECK_SHELTER_REACH;
		float const over = Deck_At(f, cx - r, cy) + Deck_At(f, cx + r, cy) + Deck_At(f, cx, cy - r) + Deck_At(f, cx, cy + r);
		return s.Shelter * std::clamp(0.5f * over - 1.0f, 0.0f, 1.0f);
	}

	/// Share of a ground point in shadow.
	inline float Ground_Cover(Fine const & f, float cx, float cy, float z, State const & s)
	{
		float hit_d = 0.0f;
		float const slope = Horizon_Slope_Hit(f, cx, cy, z, s, hit_d);
		return std::max(std::max(Occlusion_Cast(f, cx, cy, s, slope, hit_d), Deck_Cover(f, cx, cy, z, s)), Deck_Shelter(f, cx, cy, z, s));
	}

	/// Share in shade of a pixel of an upright image (a cliff face, a rock) at plan position (cx, cy) and height z. A pixel between the low and the high ground of a wall is a face: it is shaded when the wall is turned away from the sun, and takes other cliffs' shadows from a point in front of its wall. Any other pixel is shaded as ground at its height.
	/// piece: the image belongs to a bridge head. Its deck edge, rail ends and abutment stand on the cell border in the depth bytes as a face does, but the rail end is painted lit up to 170 leptons below the deck, so no height tells it from the wall under it: the whole image takes no shade of its own and other cliffs' shadows as the deck does, at the height of the ground behind it.
	/// The fine field's slope at a position in cells over a ring of radius r (x, y uphill): the axis pair and the two diagonal pairs, each a difference across the ring's diameter, divided by r. On a plane that is four times the rise per cell, whatever r is.
	inline void Face_Ring(Fine const & f, float cx, float cy, float r, float & sx, float & sy)
	{
		float const k = r * 0.70710678f;
		float const gx = Fine_At(f, cx + r, cy) - Fine_At(f, cx - r, cy);
		float const gy = Fine_At(f, cx, cy + r) - Fine_At(f, cx, cy - r);
		float const ga = Fine_At(f, cx + k, cy + k) - Fine_At(f, cx - k, cy - k);
		float const gb = Fine_At(f, cx + k, cy - k) - Fine_At(f, cx - k, cy + k);
		sx += (gx + (ga + gb) * 0.70710678f) / r;
		sy += (gy + (ga - gb) * 0.70710678f) / r;
	}

	/// The way a face at (cx, cy) looks (map axes, unit): downhill over FACE_REACH, FACE_WIDE_1 and FACE_WIDE_2 cells together. The FACE_REACH term is the difference across a cell times 2 (twice the rise per cell, half a ring's weight), as fs_gputerrain.sc Face_Frame has it. (nx, ny) is kept where the field is level.
	inline void Face_Facing(Fine const & f, float cx, float cy, float & nx, float & ny)
	{
		float sx = (Fine_At(f, cx + FACE_REACH, cy) - Fine_At(f, cx - FACE_REACH, cy)) * FACE_NEAR_WEIGHT;
		float sy = (Fine_At(f, cx, cy + FACE_REACH) - Fine_At(f, cx, cy - FACE_REACH)) * FACE_NEAR_WEIGHT;
		Face_Ring(f, cx, cy, FACE_WIDE_1, sx, sy);
		Face_Ring(f, cx, cy, FACE_WIDE_2, sx, sy);
		float const l = std::sqrt(sx * sx + sy * sy);
		if (l > 1.0f) {
			nx = -sx / l;
			ny = -sy / l;
		}
	}

	/// Share of the sun's darkness a face takes of its own from the way it looks (unit, map axes).
	inline float Face_Turned(float nx, float ny, State const & s)
	{
		return Smooth(FACE_LIT, FACE_DARK, nx * s.SunX + ny * s.SunY) * FACE_SHARE;
	}

	/// The share of a face's own shade the shader keeps on art of this luminance (0 .. 1).
	inline float Turn_Weight(float lum)
	{
		return TURN_FLOOR + (1.0f - TURN_FLOOR) * Smooth(TURN_LUM_LO, TURN_LUM_HI, lum);
	}

	/// How much an unlit art colour (0 .. 1 per channel) looks like falling water: 0 .. 1.
	inline float Fall_Likeness(float r, float g, float b, bool snow)
	{
		float const lum = 0.299f * r + 0.587f * g + 0.114f * b;
		float const sum = std::max(r + g + b, 0.02f);
		if (!snow) {
			return Smooth(FALL_LUM_LO, FALL_LUM_HI, lum) * (1.0f - Smooth(0.0f, FALL_BROWN, (r - b) / sum));
		}
		float const hi = std::max(std::max(r, g), b);
		float const sat = (hi - std::min(std::min(r, g), b)) / std::max(hi, 0.02f);
		return Smooth(FALL_SNOW_LUM_LO, FALL_SNOW_LUM_HI, lum) * (1.0f - Smooth(FALL_SNOW_BLUE_LO, FALL_SNOW_BLUE_HI, (b - r) / sum))
			* (1.0f - Smooth(FALL_SNOW_SAT_LO, FALL_SNOW_SAT_HI, sat));
	}

	/// A pixel's water weight from the mean Fall_Likeness of its taps.
	inline float Fall_Weight(float mean)
	{
		return Smooth(FALL_WEIGHT_LO, FALL_WEIGHT_HI, mean);
	}

	/// A diamond pixel's water weight from the mean Fall_Likeness of its taps (gentler than Fall_Weight: it only lightens the cast).
	inline float Fall_Diamond_Weight(float mean)
	{
		return Smooth(FALL_DIAMOND_LO, FALL_DIAMOND_HI, mean);
	}

	/// A face pixel's (cast, own) shade with its water weight w: falling water has none of its own and takes cast shadows lighter.
	inline void Fall_Cover(float & cast, float & own, float w)
	{
		cast *= 1.0f - (1.0f - FALL_CAST) * w;
		own *= 1.0f - w;
	}

	/*
	 * The Fall_Ends bits of a water piece's cell. step_x, step_y: the sum of the height steps to its two neighbours along the
	 * cell X axis and along Y (across a wall they step by the cliff, along it hardly). piece_*: whether the neighbour at X - 1,
	 * X + 1, Y - 1, Y + 1 is a water piece too. On screen X + 1 lies down-right and Y + 1 down-left, so along an X wall the left
	 * neighbour is X - 1, along a Y wall Y + 1.
	 */
	inline int Fall_Ends(int step_x, int step_y, bool piece_xm, bool piece_xp, bool piece_ym, bool piece_yp)
	{
		bool const axis_y = step_y < step_x;
		bool const left = axis_y ? piece_yp : piece_xm;
		bool const right = axis_y ? piece_ym : piece_xp;
		return (axis_y ? FALL_ENDS_AXIS_Y : 0) + (left ? 0 : FALL_ENDS_OPEN_LEFT) + (right ? 0 : FALL_ENDS_OPEN_RIGHT);
	}

	/// Kind code of a water piece's diamond or upright image of surface kind 0 or 2 (KIND_FIRST), with its Fall_Ends bits.
	inline int Fall_Piece_Code(int kind, int ends)
	{
		return FALL_PIECE_BASE + kind + (ends & FALL_ENDS_AXIS_Y) + 2 * (ends & (FALL_ENDS_OPEN_LEFT | FALL_ENDS_OPEN_RIGHT));
	}

	/// Kind code of a water piece's shore diamond, with its Fall_Ends bits.
	inline int Fall_Shore_Code(int ends)
	{
		return FALL_SHORE_BASE + ends;
	}

	/// The shader's reading of a kind code (fs_gputerrain.sc main): false for a code of no water piece; else its surface kind
	/// (0, 2 or the shore's 33) and its Fall_Ends bits.
	inline bool Fall_Code_Decode(int code, int & kind, int & ends)
	{
		if (code >= FALL_PIECE_BASE && code < FALL_PIECE_BASE + 16) {
			int const r = code - FALL_PIECE_BASE;
			kind = r & 2;
			ends = (r & 1) + ((r >> 2) & 1) * FALL_ENDS_OPEN_LEFT + ((r >> 3) & 1) * FALL_ENDS_OPEN_RIGHT;
			return true;
		}
		if (code >= FALL_SHORE_BASE && code < FALL_SHORE_BASE + 8) {
			kind = 33;
			ends = code - FALL_SHORE_BASE;
			return true;
		}
		return false;
	}

	/// Share of the lighter cast a water piece's pixel takes at d_left, d_right from its run's ends on its cell's two sides
	/// (pixels of an upright image or cells of a diamond, with width FALL_END_PX or FALL_END_CELLS): nothing at an open end.
	inline float Fall_End_Fade(float d_left, float d_right, int ends, float width)
	{
		float f = 1.0f;
		if ((ends & FALL_ENDS_OPEN_LEFT) != 0) {
			f *= Smooth(0.0f, width, d_left);
		}
		if ((ends & FALL_ENDS_OPEN_RIGHT) != 0) {
			f *= Smooth(0.0f, width, d_right);
		}
		return f;
	}

	/// A diamond's distances (cells) to its left and right sides along its wall, from its place (fx, fy) in the cell (0 .. 1).
	inline void Fall_Diamond_Sides(float fx, float fy, int ends, float & d_left, float & d_right)
	{
		bool const axis_y = (ends & FALL_ENDS_AXIS_Y) != 0;
		d_left = axis_y ? 1.0f - fy : fx;
		d_right = axis_y ? fy : 1.0f - fx;
	}

	/// Other cliffs' shadows on falling water at (cx, cy), height z, from Face_Cover's facing and ground heights: softer (FALL_SOFT)
	/// and averaged over FALL_SPREAD along the wall, raising back-facing (W-C NE / W-B East) test heights to high so a waterfall's
	/// own cliff step casts no horizontal two-tone self-shadow across the falls.
	inline float Fall_Cast(Fine const & f, float cx, float cy, float z, float nx, float ny, float low, float high, float up, State const & s)
	{
		float const wall = Smooth(WALL_LO, WALL_HI, high - low);
		float const push = std::max(FACE_PUSH * wall * Smooth(8.0f, 40.0f, high - z), FACE_PUSH * up);
		float const pfx = cx + nx * push;
		float const pfy = cy + ny * push;
		float const behind = Smooth(0.05f, -0.25f, nx * s.SunX + ny * s.SunY) * wall;
		float const zf = z + (std::max(z, high) - z) * behind;
		bool const has_n = nx * nx + ny * ny > 0.25f;
		float const tx = has_n ? -ny : 0.70710678f;
		float const ty = has_n ? nx : -0.70710678f;
		float const soft = SOFT * FALL_SOFT;
		float sum = 0.0f;
		for (int i = 0; i < 3; ++i) {
			float const off = FALL_SPREAD * static_cast<float>(i - 1);
			float const qx = pfx + tx * off;
			float const qy = pfy + ty * off;
			float hit_d = 0.0f;
			float const slope = Horizon_Slope_Hit(f, qx, qy, zf, s, hit_d);
			float const graze = (slope * s.Tan > 1.0f - soft) ? Graze_Factor(f, qx, qy, s, slope, hit_d) : 1.0f;
			float const occ = Smooth(1.0f - soft, 1.0f + soft, slope * s.Tan) * graze;
			sum += std::max(occ, Deck_Cover(f, qx, qy, z, s));
		}
		return sum * (1.0f / 3.0f);
	}

	inline float Face_Cover(Fine const & f, float cx, float cy, float z, State const & s, bool piece = false, float fall_w = 0.0f)
	{
		float const gx = Fine_At(f, cx + FACE_REACH, cy) - Fine_At(f, cx - FACE_REACH, cy);
		float const gy = Fine_At(f, cx, cy + FACE_REACH) - Fine_At(f, cx, cy - FACE_REACH);
		float const gl = std::sqrt(gx * gx + gy * gy);
		float nx = 0.0f;
		float ny = 0.0f;
		if (gl > 1.0f) {
			nx = -gx / gl;
			ny = -gy / gl;
		}
		float const low = Fine_At(f, cx + nx * FACE_REACH, cy + ny * FACE_REACH);
		float const high = Fine_At(f, cx - nx * FACE_REACH, cy - ny * FACE_REACH);
		if (piece) {
			float const base_t = Smooth(FACE_FOOT_LO, FACE_FOOT_HI, z - low);
			float const push = 0.5f * FACE_PUSH * (1.0f - base_t);
			float const px = cx + nx * push;
			float const py = cy + ny * push;
			float const zf = z + (std::max(z, high) - z) * base_t;
			float hit_d = 0.0f;
			float const slope = Horizon_Slope_Hit(f, px, py, zf, s, hit_d);
			return Occlusion_Cast(f, px, py, s, slope, hit_d);
		}
		float const up = Smooth(12.0f, 40.0f, z - low) * Smooth(8.0f, 40.0f, high - z) * Smooth(WALL_LO, WALL_HI, high - low);
		if (up > 0.0f || fall_w > 0.0f) {
			Face_Facing(f, cx, cy, nx, ny);
		}
		if (fall_w > 0.0f) {
			float const fall_clear = Smooth(0.02f, 0.15f, fall_w);
			float cast = 0.0f;
			float turned = 0.0f;
			if (fall_clear < 1.0f) {
				cast = Ground_Cover(f, cx + nx * FACE_PUSH * up, cy + ny * FACE_PUSH * up, z, s);
				turned = up * Face_Turned(nx, ny, s);
			}
			float const fall_cast = Fall_Cast(f, cx, cy, z, nx, ny, low, high, up, s);
			cast = (cast + (fall_cast - cast) * fall_clear) * (1.0f - (1.0f - FALL_CAST) * fall_w);
			turned *= 1.0f - fall_clear;
			return std::max(cast, turned);
		}
		float const cast = Ground_Cover(f, cx + nx * FACE_PUSH * up, cy + ny * FACE_PUSH * up, z, s);
		float const turned = up * Face_Turned(nx, ny, s);
		return std::max(cast, turned);
	}

	/// Scale for the terrain colour: the whole shadow at the hour's darkness (the tile art holds none of its own).
	inline float Ground_Factor(State const & s, float cover)
	{
		return std::clamp(1.0f - s.Dark * cover, FACTOR_MIN, 1.0f);
	}

	/// Share of the colour an object standing at (cx, cy) on its cell's ground loses, as the sprite pass takes it (0 lit). lift: leptons it stands above that ground (BRIDGE_LEPTONS on a deck, which then shades it no more than the deck is shaded).
	inline float Sprite_Deficit(State const & s, Fine const & f, float cx, float cy, float lift = 0.0f)
	{
		if (!s.On || f.Texels == nullptr || f.Cells == nullptr || f.Side <= 0) {
			return 0.0f;
		}
		return s.Dark * SPRITE_SHARE * Ground_Cover(f, cx, cy, Cell_At(f, cx, cy) + std::max(lift, 0.0f), s);
	}

	/// What an object in the shadow keeps of its colour, a factor for each channel, as fs_gpusprite.sc works it out for a sprite's pixels. deficit: Sprite_Deficit. snow_day: how much of a snow theatre's daylight there is, 0 .. 1 (its shadows are blue).
	inline void Object_Factor(float deficit, float snow_day, float (&rgb)[3])
	{
		constexpr float BLUE[3] = { 1.06f, 1.0f, 0.84f };
		for (int c = 0; c < 3; ++c) {
			rgb[c] = std::clamp(1.0f - (1.0f + (BLUE[c] - 1.0f) * snow_day) * deficit, FACTOR_MIN, 1.0f);
		}
	}

	// A rectangle of cells, [X0, X1) x [Y0, Y1).
	struct Rect
	{
		int X0 = 0;
		int Y0 = 0;
		int X1 = 0;
		int Y1 = 0;
	};

	/*
	 * The maps the shadow reads, kept equal to what Build_Fine, Build_High and Build_Reach make of the ground heights,
	 * at a cost that follows the cells whose height changed and not the rectangle they lie in: the fine texels of the
	 * cells round each changed cell, the highest ground of the cells whose five by five holds it, and the reach of the
	 * cells whose samples meet a cell of that map whose value changed. Static terrain and cliff heights are populated
	 * for every valid map cell regardless of shroud so cliff shadows never pop in on reveal; incremental updates still
	 * handle dynamic changes (bridge spans, map edits) within Work's per-frame budget. Only a new map, a map that
	 * outgrew the maps or a change of more than an eighth of all cells in one box builds everything again.
	 */
	struct Ground
	{
		static constexpr int SIDE_STEP = 128;		// The maps are square and grow in steps of this many cells.
		static constexpr int DIRTY_MAX = 16;		// Rectangles kept for the upload; more are joined to the nearest.
		static constexpr int DIRTY_GAP = 4;			// Cells between two changes that still share a rectangle.
		static constexpr int PENDING_MAX = 96;		// Noted boxes that may wait (the light pass's refresh notes at most one a frame, 64 a round of the map).

		int Side = 0;
		int MinSide = 0;							// The map's width in cells as last given: a change of it is a new map.
		bool Marks = false;							// Field::Marks as last given: a change of it builds everything again.
		std::vector<uint16_t> Cells;				// The ground heights the maps were built from, Side x Side.
		std::vector<uint16_t> Texels;				// Build_Fine.
		std::vector<uint16_t> High;					// Build_High.
		std::vector<uint16_t> Reach;				// Build_Reach.
		std::vector<uint16_t> Decks;				// Deck tops of intact elevated spans (0: none), Side x Side, as Note_Deck gave them.
		std::vector<uint16_t> DeckHigh;				// The highest deck of the five by five round a cell.
		std::vector<uint16_t> DeckReach;			// Deck_Reach_Cell.
		std::vector<Rect> Dirty;					// Cells whose texels, reach or deck maps changed since the list was last cleared (the texture's upload).
		// The last call's work, in cells.
		int Changed = 0;
		int FineCells = 0;
		int HighCells = 0;
		int ReachCells = 0;
		int DeckCells = 0;							// Deck cells that changed.
		bool Whole = false;
		int Rebuilds = 0;							// Whole builds until now.

		static constexpr int DECK_COST = 16;		// Changed cells of the budget one changed deck cell stands for (its five by five and their reach).

		Fine Fine_Map(void) const
		{
			Fine f;
			if (Side > 0) {
				f.Side = Side;
				f.Texels = Texels.data();
				f.Cells = Cells.data();
				f.Decks = Decks.data();
				f.DeckReach = DeckReach.data();
				f.Marks = Marks;
			}
			return f;
		}

		/// Cell (x, y) carries the deck of an intact elevated span with its top at `top` (leptons x OCC_SCALE), or none (0). Waits for Work like a noted box; the latest note of a cell wins.
		void Note_Deck(int x, int y, uint16_t top)
		{
			DeckPending.push_back(DeckNote{ x, y, top });
		}

		/// Every deck is about to be noted again (a new map, a loaded game): a deck not noted again goes.
		void Reset_Decks(void)
		{
			DeckPending.clear();
			for (size_t i = 0; i < Decks.size(); ++i) {
				if (Decks[i] != 0) {
					DeckPending.push_back(DeckNote{ static_cast<int>(i % static_cast<size_t>(Side)), static_cast<int>(i / static_cast<size_t>(Side)), 0 });
				}
			}
		}

		/// The deck reach of cell (x, y) from DeckHigh: the highest deck within DECK_REACH cells toward the sun (leptons x OCC_SCALE; 0: none). A receiver below its underside may lie in a span's shadow; any other receiver does not.
		uint16_t Deck_Reach_Cell(int x, int y) const
		{
			Taps const & taps = Shared_Taps();
			uint16_t best = 0;
			for (int k = 0; k <= DECK_REACH; ++k) {
				int const sx = std::clamp(x + taps.Dx[k], 0, Side - 1);
				int const sy = std::clamp(y + taps.Dy[k], 0, Side - 1);
				best = std::max(best, DeckHigh[static_cast<size_t>(sy) * static_cast<size_t>(Side) + static_cast<size_t>(sx)]);
			}
			return best;
		}

		Field Own(void) const
		{
			Field f;
			f.W = Side;
			f.H = Side;
			f.Cells = Cells.data();
			f.Marks = Marks;
			return f;
		}

		/// Takes the heights of cells [x0, x1) x [y0, y1) of `f` (the only cells that may differ from the last call's), all at once. min_side: see Note.
		void Update(Field const & f, int x0, int y0, int x1, int y1, int min_side)
		{
			Note(f, x0, y0, x1, y1, min_side);
			if (!Whole) {
				Work(f, 0);
			}
		}

		/// Cells [x0, x1) x [y0, y1) of `f` may differ from the last call's: the box waits for Work, unless the maps must be built whole now (a new map, a height beyond the maps, more than an eighth of all cells changed). min_side: the map's width in cells, so the maps hold it from the first call on; when it changes (a new map) the maps are sized anew, and may shrink.
		void Note(Field const & f, int x0, int y0, int x1, int y1, int min_side)
		{
			Changed = FineCells = HighCells = ReachCells = 0;
			Whole = false;
			x0 = std::clamp(x0, 0, f.W);
			y0 = std::clamp(y0, 0, f.H);
			x1 = std::clamp(x1, 0, f.W);
			y1 = std::clamp(y1, 0, f.H);
			size_t differ = 0;
			int extent = 0;
			for (int y = y0; y < y1; ++y) {
				uint16_t const * src = f.Cells + static_cast<size_t>(y) * static_cast<size_t>(f.W);
				bool const row_in = y < Side;
				uint16_t const * own = row_in ? Cells.data() + static_cast<size_t>(y) * static_cast<size_t>(Side) : nullptr;
				for (int x = x0; x < x1; ++x) {
					uint16_t const old = (row_in && x < Side) ? own[x] : uint16_t(0);
					if (src[x] != old) {
						differ++;
						if (src[x] != 0) {
							extent = std::max(extent, std::max(x, y) + 1);		// The maps must hold every cell that has a height.
						}
					}
				}
			}
			int const limit = std::min(f.W, f.H);
			int want = Side;
			bool const new_marks = f.Marks != Marks && Side > 0;
			Marks = f.Marks;
			bool const new_map = min_side != MinSide;
			if (new_map) {
				MinSide = min_side;
				want = Round_Side(std::max(min_side, extent), limit);
			} else if (extent > Side) {
				want = Round_Side(extent, limit);
			}
			if (want != Side) {
				// The decks of the same map stay where they are; a new map's are noted anew.
				std::vector<uint16_t> old_decks;
				int const old_side = Side;
				if (!new_map) {
					old_decks.swap(Decks);
				}
				Side = want;
				size_t const cells = static_cast<size_t>(Side) * static_cast<size_t>(Side);
				Cells.assign(cells, 0);
				Texels.assign(cells * FINE * FINE, 0);
				High.assign(cells, 0);
				Reach.assign(cells, 0);
				Decks.assign(cells, 0);
				DeckHigh.assign(cells, 0);
				DeckReach.assign(cells, 0);
				for (int y = 0; y < std::min(old_side, Side) && !old_decks.empty(); ++y) {
					for (int x = 0; x < std::min(old_side, Side); ++x) {
						Decks[static_cast<size_t>(y) * static_cast<size_t>(Side) + static_cast<size_t>(x)] = old_decks[static_cast<size_t>(y) * static_cast<size_t>(old_side) + static_cast<size_t>(x)];
					}
				}
				Stamp.assign(cells, 0);
				StampGather.assign(cells, 0);
				StampNow = 0;
				Rebuild(f);
				return;
			}
			if (differ == 0 && !new_marks) {
				return;
			}
			if (new_marks || differ * 8 > Cells.size()) {
				Rebuild(f);
				return;
			}
			if (static_cast<int>(Pending.size()) >= PENDING_MAX) {
				// Too many boxes wait: one box over everything stands for them all.
				Pending.assign(1, Rect{ 0, 0, f.W, f.H });
			} else {
				Pending.push_back(Rect{ x0, y0, x1, y1 });
			}
		}

		/// True while noted boxes wait for Work.
		bool Behind(void) const
		{
			return !Pending.empty() || !DeckPending.empty();
		}

		/// Brings the maps up to `f` in the noted boxes, oldest first. budget: changed cells after which the rest waits for the next call (0: everything now), so one frame's work has a limit whatever changed; a row is always finished.
		void Work(Field const & f, int budget)
		{
			Changed = FineCells = HighCells = ReachCells = DeckCells = 0;
			Whole = false;
			Work_Ground(f, budget);
			int const left = (budget <= 0) ? 0 : std::max(budget - Changed, DECK_COST) / DECK_COST;
			Work_Decks(left);
			Join_Dirty();
		}

		/// Builds every map again from `f` at the size the maps have.
		void Rebuild(Field const & f)
		{
			Rebuild_Ground(f);
			for (DeckNote const & d : DeckPending) {
				if (d.X >= 0 && d.Y >= 0 && d.X < Side && d.Y < Side) {
					Decks[static_cast<size_t>(d.Y) * static_cast<size_t>(Side) + static_cast<size_t>(d.X)] = d.Top;
				}
			}
			DeckPending.clear();
			for (int y = 0; y < Side; ++y) {
				for (int x = 0; x < Side; ++x) {
					DeckHigh[static_cast<size_t>(y) * static_cast<size_t>(Side) + static_cast<size_t>(x)] = Deck_High_Cell(x, y);
				}
			}
			for (int y = 0; y < Side; ++y) {
				for (int x = 0; x < Side; ++x) {
					DeckReach[static_cast<size_t>(y) * static_cast<size_t>(Side) + static_cast<size_t>(x)] = Deck_Reach_Cell(x, y);
				}
			}
		}

	private:
		struct DeckNote
		{
			int X;
			int Y;
			uint16_t Top;
		};
		std::vector<DeckNote> DeckPending;			// Noted decks Work has not taken, oldest first.
		std::vector<int> DeckList;					// Deck cells of this Work that changed, and cells of DeckHigh that changed.
		std::vector<int> DeckTouched;

		uint16_t Deck_High_Cell(int cx, int cy) const
		{
			uint16_t h = 0;
			for (int y = std::max(cy - 2, 0); y <= std::min(cy + 2, Side - 1); ++y) {
				uint16_t const * row = Decks.data() + static_cast<size_t>(y) * static_cast<size_t>(Side);
				for (int x = std::max(cx - 2, 0); x <= std::min(cx + 2, Side - 1); ++x) {
					h = std::max(h, row[x]);
				}
			}
			return h;
		}

		// Takes up to `count` noted decks (0: all) and brings the deck maps up to them: the deck cell's own texels, DeckHigh of the five by five round it, and the deck reach of every cell whose samples meet a cell of DeckHigh that changed.
		void Work_Decks(int count)
		{
			if (DeckPending.empty() || Side <= 0) {
				return;
			}
			size_t const take = (count <= 0) ? DeckPending.size() : std::min(DeckPending.size(), static_cast<size_t>(count));
			DeckList.clear();
			for (size_t i = 0; i < take; ++i) {
				DeckNote const & d = DeckPending[i];
				if (d.X < 0 || d.Y < 0 || d.X >= Side || d.Y >= Side) {
					continue;
				}
				size_t const n = static_cast<size_t>(d.Y) * static_cast<size_t>(Side) + static_cast<size_t>(d.X);
				if (Decks[n] == d.Top) {
					continue;
				}
				Decks[n] = d.Top;
				Mark(d.X, d.Y);
				DeckList.push_back(static_cast<int>(n));
			}
			DeckPending.erase(DeckPending.begin(), DeckPending.begin() + static_cast<std::ptrdiff_t>(take));
			DeckCells = static_cast<int>(DeckList.size());
			if (DeckList.empty()) {
				return;
			}
			uint32_t stamp = ++StampNow;
			DeckTouched.clear();
			for (int const idx : DeckList) {
				int const cx = idx % Side;
				int const cy = idx / Side;
				for (int y = std::max(cy - 2, 0); y <= std::min(cy + 2, Side - 1); ++y) {
					for (int x = std::max(cx - 2, 0); x <= std::min(cx + 2, Side - 1); ++x) {
						size_t const n = static_cast<size_t>(y) * static_cast<size_t>(Side) + static_cast<size_t>(x);
						if (Stamp[n] == stamp) {
							continue;
						}
						Stamp[n] = stamp;
						uint16_t const h = Deck_High_Cell(x, y);
						if (h != DeckHigh[n]) {
							DeckHigh[n] = h;
							DeckTouched.push_back(static_cast<int>(n));
						}
					}
				}
			}
			Taps const & taps = Shared_Taps();
			stamp = ++StampNow;
			for (int const p : DeckTouched) {
				int const cx = p % Side;
				int const cy = p / Side;
				for (int k = 0; k <= DECK_REACH; ++k) {
					int ax, bx, ay, by;
					Span(cx, taps.Dx[k], ax, bx);
					Span(cy, taps.Dy[k], ay, by);
					for (int y = ay; y <= by; ++y) {
						for (int x = ax; x <= bx; ++x) {
							size_t const q = static_cast<size_t>(y) * static_cast<size_t>(Side) + static_cast<size_t>(x);
							if (Stamp[q] == stamp) {
								continue;
							}
							Stamp[q] = stamp;
							uint16_t const r = Deck_Reach_Cell(x, y);
							if (r != DeckReach[q]) {
								DeckReach[q] = r;
								Mark(x, y);
							}
						}
					}
				}
			}
		}

		// The ground maps' share of Work.
		void Work_Ground(Field const & f, int budget)
		{
			List.clear();
			Old.clear();
			size_t taken = 0;
			for (; taken < Pending.size(); ++taken) {
				Rect & r = Pending[taken];
				for (; r.Y0 < r.Y1 && (budget <= 0 || static_cast<int>(List.size()) < budget); ++r.Y0) {
					if (r.Y0 >= Side) {
						r.Y0 = r.Y1 - 1;
						continue;
					}
					uint16_t const * src = f.Cells + static_cast<size_t>(r.Y0) * static_cast<size_t>(f.W);
					uint16_t * own = Cells.data() + static_cast<size_t>(r.Y0) * static_cast<size_t>(Side);
					for (int x = r.X0; x < std::min(r.X1, Side); ++x) {
						if (src[x] != own[x]) {
							List.push_back(r.Y0 * Side + x);
							Old.push_back(own[x]);
							own[x] = src[x];
						}
					}
				}
				if (r.Y0 < r.Y1) {
					break;
				}
			}
			Pending.erase(Pending.begin(), Pending.begin() + static_cast<std::ptrdiff_t>(taken));
			if (List.empty()) {
				return;
			}
			Changed = static_cast<int>(List.size());
			Field const own = Own();
			size_t const pitch = static_cast<size_t>(Side) * FINE;

			// The fine texels of a cell draw on the cells round it.
			uint32_t stamp = ++StampNow;
			for (int const idx : List) {
				int const cx = idx % Side;
				int const cy = idx / Side;
				for (int y = std::max(cy - 1, 0); y <= std::min(cy + 1, Side - 1); ++y) {
					for (int x = std::max(cx - 1, 0); x <= std::min(cx + 1, Side - 1); ++x) {
						size_t const n = static_cast<size_t>(y) * static_cast<size_t>(Side) + static_cast<size_t>(x);
						if (Stamp[n] == stamp) {
							continue;
						}
						Stamp[n] = stamp;
						Write_Fine_Cell(own, x, y, pitch);
						Mark(x, y);
						FineCells++;
					}
				}
			}

			// The highest ground of the five by five round a cell: a height that rose lifts the cells it lies above, one that fell is looked up again only where it was the highest.
			stamp = ++StampNow;
			Touched.clear();
			Was.clear();
			for (size_t i = 0; i < List.size(); ++i) {
				int const cx = List[i] % Side;
				int const cy = List[i] / Side;
				uint16_t const now = Cells[static_cast<size_t>(List[i])];
				uint16_t const old = Old[i];
				for (int y = std::max(cy - 2, 0); y <= std::min(cy + 2, Side - 1); ++y) {
					for (int x = std::max(cx - 2, 0); x <= std::min(cx + 2, Side - 1); ++x) {
						size_t const n = static_cast<size_t>(y) * static_cast<size_t>(Side) + static_cast<size_t>(x);
						uint16_t const had = High[n];
						uint16_t have = had;
						if (now > had) {
							have = now;
						} else if (now < old && had == old && StampGather[n] != stamp) {
							StampGather[n] = stamp;
							have = High_Cell(x, y);
						}
						if (have != had) {
							if (Stamp[n] != stamp) {
								Stamp[n] = stamp;
								Touched.push_back(static_cast<int>(n));
								Was.push_back(had);
							}
							High[n] = have;
						}
					}
				}
			}

			// The reach of every cell one of whose samples meets a cell of that map whose value changed, out to where the larger of its two values still counts. A value that rose can only lift those cells' reach, so it is written through; one that fell has them looked up again.
			Taps const & taps = Shared_Taps();
			stamp = ++StampNow;
			Todo.clear();
			for (size_t i = 0; i < Touched.size(); ++i) {
				size_t const n = static_cast<size_t>(Touched[i]);
				if (High[n] == Was[i]) {
					continue;
				}
				HighCells++;
				bool const rose = High[n] > Was[i];
				float const top = static_cast<float>(std::max(High[n], Was[i]));
				Ceiling = std::max(Ceiling, top);
				int const cx = Touched[i] % Side;
				int const cy = Touched[i] / Side;
				for (int k = 0; k <= REACH_CELLS && top - taps.Fall[k] > 0.0f; ++k) {
					uint16_t const lift = static_cast<uint16_t>(std::min(top - taps.Fall[k], 65535.0f));
					int ax, bx, ay, by;
					Span(cx, taps.Dx[k], ax, bx);
					Span(cy, taps.Dy[k], ay, by);
					for (int y = ay; y <= by; ++y) {
						for (int x = ax; x <= bx; ++x) {
							size_t const p = static_cast<size_t>(y) * static_cast<size_t>(Side) + static_cast<size_t>(x);
							if (rose) {
								if (lift > Reach[p]) {
									Reach[p] = lift;
									Mark(x, y);
									ReachCells++;
								}
							} else if (Stamp[p] != stamp) {
								Stamp[p] = stamp;
								Todo.push_back(static_cast<int>(p));
							}
						}
					}
				}
			}
			for (int const p : Todo) {
				int const x = p % Side;
				int const y = p / Side;
				uint16_t const r = Reach_Cell(High.data(), Side, x, y, taps, Ceiling);
				if (r != Reach[static_cast<size_t>(p)]) {
					Reach[static_cast<size_t>(p)] = r;
					Mark(x, y);
				}
			}
			ReachCells += static_cast<int>(Todo.size());
		}

		void Rebuild_Ground(Field const & f)
		{
			for (int y = 0; y < Side; ++y) {
				uint16_t * own = Cells.data() + static_cast<size_t>(y) * static_cast<size_t>(Side);
				int const n = (y < f.H) ? std::min(Side, f.W) : 0;
				std::copy(f.Cells + static_cast<size_t>(y) * static_cast<size_t>(f.W), f.Cells + static_cast<size_t>(y) * static_cast<size_t>(f.W) + n, own);
				std::fill(own + n, own + Side, uint16_t(0));
			}
			Field const own = Own();
			size_t const pitch = static_cast<size_t>(Side) * FINE;
			for (int y = 0; y < Side; ++y) {
				for (int x = 0; x < Side; ++x) {
					Write_Fine_Cell(own, x, y, pitch);
				}
			}
			// The five by five's highest: along the rows, then along the columns.
			Rows.resize(Cells.size());
			for (int y = 0; y < Side; ++y) {
				uint16_t const * src = Cells.data() + static_cast<size_t>(y) * static_cast<size_t>(Side);
				uint16_t * dst = Rows.data() + static_cast<size_t>(y) * static_cast<size_t>(Side);
				for (int x = 0; x < Side; ++x) {
					uint16_t h = 0;
					for (int i = std::max(x - 2, 0); i <= std::min(x + 2, Side - 1); ++i) {
						h = std::max(h, src[i]);
					}
					dst[x] = h;
				}
			}
			uint16_t top = 0;
			for (int y = 0; y < Side; ++y) {
				uint16_t * dst = High.data() + static_cast<size_t>(y) * static_cast<size_t>(Side);
				for (int x = 0; x < Side; ++x) {
					uint16_t h = 0;
					for (int j = std::max(y - 2, 0); j <= std::min(y + 2, Side - 1); ++j) {
						h = std::max(h, Rows[static_cast<size_t>(j) * static_cast<size_t>(Side) + static_cast<size_t>(x)]);
					}
					dst[x] = h;
					top = std::max(top, h);
				}
			}
			Ceiling = static_cast<float>(top);
			Taps const & taps = Shared_Taps();
			for (int y = 0; y < Side; ++y) {
				for (int x = 0; x < Side; ++x) {
					Reach[static_cast<size_t>(y) * static_cast<size_t>(Side) + static_cast<size_t>(x)] = Reach_Cell(High.data(), Side, x, y, taps, Ceiling);
				}
			}
			Pending.clear();
			Dirty.clear();
			if (Side > 0) {
				Dirty.push_back(Rect{ 0, 0, Side, Side });
			}
			Changed = FineCells = HighCells = ReachCells = Side * Side;
			Whole = true;
			Rebuilds++;
		}

	private:
		std::vector<Rect> Pending;					// Noted boxes Work has not finished.
		std::vector<int> List;						// Changed cells of this Work, and the height each had.
		std::vector<uint16_t> Old;
		std::vector<int> Touched;					// Cells of High this Work changed, and the value each had.
		std::vector<uint16_t> Was;
		std::vector<int> Todo;
		std::vector<uint16_t> Rows;
		std::vector<uint32_t> Stamp;				// Per cell: the step of an Update that last took it.
		std::vector<uint32_t> StampGather;
		uint32_t StampNow = 0;
		float Ceiling = 0.0f;						// No cell of High exceeds it (it only falls on a whole build).

		static int Round_Side(int cells, int limit)
		{
			return std::min(((std::max(cells, 1) + SIDE_STEP - 1) / SIDE_STEP) * SIDE_STEP, limit);
		}

		static Taps const & Shared_Taps(void)
		{
			static Taps const taps = Make_Taps();
			return taps;
		}

		void Write_Fine_Cell(Field const & own, int x, int y, size_t pitch)
		{
			uint16_t texels[FINE * FINE];
			Fine_Cell(own, x, y, texels);
			uint16_t * dst = Texels.data() + static_cast<size_t>(y) * FINE * pitch + static_cast<size_t>(x) * FINE;
			for (int j = 0; j < FINE; ++j) {
				std::copy(texels + j * FINE, texels + (j + 1) * FINE, dst + static_cast<size_t>(j) * pitch);
			}
		}

		uint16_t High_Cell(int cx, int cy) const
		{
			uint16_t h = 0;
			for (int y = std::max(cy - 2, 0); y <= std::min(cy + 2, Side - 1); ++y) {
				uint16_t const * row = Cells.data() + static_cast<size_t>(y) * static_cast<size_t>(Side);
				for (int x = std::max(cx - 2, 0); x <= std::min(cx + 2, Side - 1); ++x) {
					h = std::max(h, row[x]);
				}
			}
			return h;
		}

		// The cells along one axis whose sample at offset d lands on cell c, the clamp at the map's edge included (none: a > b).
		void Span(int c, int d, int & a, int & b) const
		{
			a = c - d;
			b = c - d;
			if (c == 0) {
				a = 0;
			}
			if (c == Side - 1) {
				b = Side - 1;
			}
			a = std::max(a, 0);
			b = std::min(b, Side - 1);
		}

		void Mark(int x, int y)
		{
			for (size_t i = Dirty.size(); i-- > 0;) {
				Rect & r = Dirty[i];
				if (x >= r.X0 - DIRTY_GAP && x < r.X1 + DIRTY_GAP && y >= r.Y0 - DIRTY_GAP && y < r.Y1 + DIRTY_GAP) {
					Grow(r, x, y);
					if (i + 1 != Dirty.size()) {
						std::swap(r, Dirty.back());		// The next cell is most likely beside this one.
					}
					return;
				}
			}
			if (static_cast<int>(Dirty.size()) < DIRTY_MAX) {
				Dirty.push_back(Rect{ x, y, x + 1, y + 1 });
				return;
			}
			size_t best = 0;
			long best_cost = -1;
			for (size_t i = 0; i < Dirty.size(); ++i) {
				Rect r = Dirty[i];
				long const before = static_cast<long>(r.X1 - r.X0) * (r.Y1 - r.Y0);
				Grow(r, x, y);
				long const cost = static_cast<long>(r.X1 - r.X0) * (r.Y1 - r.Y0) - before;
				if (best_cost < 0 || cost < best_cost) {
					best_cost = cost;
					best = i;
				}
			}
			Grow(Dirty[best], x, y);
		}

		static void Grow(Rect & r, int x, int y)
		{
			r.X0 = std::min(r.X0, x);
			r.Y0 = std::min(r.Y0, y);
			r.X1 = std::max(r.X1, x + 1);
			r.Y1 = std::max(r.Y1, y + 1);
		}

		// Rectangles that grew into each other become one, so no cell is uploaded twice.
		void Join_Dirty(void)
		{
			for (bool joined = true; joined;) {
				joined = false;
				for (size_t i = 0; i < Dirty.size() && !joined; ++i) {
					for (size_t j = i + 1; j < Dirty.size(); ++j) {
						Rect & a = Dirty[i];
						Rect const & b = Dirty[j];
						if (a.X0 < b.X1 && b.X0 < a.X1 && a.Y0 < b.Y1 && b.Y0 < a.Y1) {
							a.X0 = std::min(a.X0, b.X0);
							a.Y0 = std::min(a.Y0, b.Y0);
							a.X1 = std::max(a.X1, b.X1);
							a.Y1 = std::max(a.Y1, b.Y1);
							Dirty.erase(Dirty.begin() + static_cast<std::ptrdiff_t>(j));
							joined = true;
							break;
						}
					}
				}
			}
		}
	};

	/// The terrain shader's four vec4 uniforms (u_sunShadow). side: the fine map's width in cells; reach: the texture carries the reach map; marks: Field::Marks of the texels.
	inline void Pack_Uniforms(State const & s, int side, bool reach, float out[16], bool marks = false)
	{
		out[0] = (s.On && side > 0) ? (marks ? 2.0f : 1.0f) : 0.0f;
		out[1] = s.SunX;
		out[2] = s.SunY;
		out[3] = MARCH_GROW;
		out[4] = s.Tan;
		out[5] = static_cast<float>(MARCH_LINEAR);
		out[6] = s.Dark;
		out[7] = FACE_SHARE;
		out[8] = MARCH_START;
		out[9] = MARCH_STEP;
		out[10] = BIAS;
		out[11] = SOFT;
		out[12] = (side > 0) ? 1.0f / static_cast<float>(side) : 0.0f;
		out[13] = FACE_PUSH;
		// The reach map: the fall over its slack (zero: not used), and what a shadow's edge at this length loses per cell beyond that fall.
		bool const use_reach = reach && s.Tan <= CLIFF_TAN * REACH_STRETCH;
		out[14] = use_reach ? Reach_Fall() * static_cast<float>(REACH_SLACK) : 0.0f;
		out[15] = use_reach ? std::max((1.0f - SOFT) * CELL_LEPTONS / s.Tan - Reach_Fall(), 1.0e-3f) : 0.0f;
	}
}
