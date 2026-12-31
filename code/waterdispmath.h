/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The displaced water of the GPU world view (docs/gpu_water_displacement.md): the pure half of waterdisp.cpp. A field of wave
// heights lies over the map, SUB texels a cell, in a square texture that wraps round: a map texel's place in it is its
// coordinate modulo the texture's side, so the camera can move without the field being copied. It is kept in blocks of
// BLOCK_CELLS cells; a block that comes into the window takes over the place of one that left it and starts level.
// Nothing here touches the simulation.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace WaterDispMath {

constexpr int SUB = 8;						// Field texels a cell, each way.
constexpr int BLOCK_CELLS = 8;
constexpr int BLOCK_TEXELS = BLOCK_CELLS * SUB;
constexpr int MARGIN_CELLS = 10;			// The field reaches this far past the view, so a wave is not cut at the screen's edge.
constexpr int MIN_BLOCKS = 8;				// Window sizes, blocks a side.
constexpr int MAX_BLOCKS = 32;

constexpr float STEPS_PER_FRAME = 2.0f;		// Fixed steps per game frame (30 a second at 15 game frames a second).
constexpr int MAX_STEPS = 5;				// Steps drawn in one picture; time past that is dropped, never caught up.
constexpr float MAX_GAP = 150.0f;			// Game frames: a longer jump of the clock (a load, a new map) levels the water.

// Two layers of waves lie on each other, as a real wave's speed depends on its length: what a blast throws up is long and fast,
// what a hull drags behind it short and slow. A hull outruns the slow layer, so its waves close up into a wake.
struct Layer
{
	float Speed;			// Cells per game frame in deep water.
	float KeepVelocity;		// Per step.
	float KeepHeight;
	float Viscosity;		// Takes the grid's own short ripples out.
};
constexpr Layer FAST = { 0.18f, 0.975f, 0.9960f, 0.030f };
constexpr Layer SLOW = { 0.034f, 0.985f, 0.9976f, 0.020f };

constexpr float SHOAL_SPEED = 0.45f;		// Share of the speed at the bank of a beach.
constexpr float SHOAL_CELLS = 1.4f;
constexpr float BEACH_CELLS = 0.9f;			// A beach takes the waves in within this distance; a steep bank is never nearer than 1.5.
constexpr float BEACH_DRAG = 0.16f;
constexpr float RIM_DRAG = 0.20f;			// The window's rim takes waves in too (fs_wdstep.sc, 24 texels wide).
constexpr float HEIGHT_LIMIT = 48.0f;		// Ground pixels.
constexpr int QUIET_STEPS = 600;			// Steps after the last push until the field is level and rests; it fades over the last FADE_STEPS.
constexpr int FADE_STEPS = 150;
constexpr int RISE_STEPS = 30;				// A push on fading water brings the picture back over this many steps.
constexpr float REACH_CELLS = 26.0f;			// A wave that has run this far no longer shows.
constexpr float HIGH_CELLS = 7.0f;			// Water 14 levels up lies this much further along both axes than the ground it hides.


// The factor (c dt / dx)^2 of one step in deep water.
constexpr float Courant2(Layer const & layer)
{
	float const r = layer.Speed * float(SUB) / STEPS_PER_FRAME;
	return r * r;
}


constexpr int Floor_Div(int a, int b)
{
	return (a >= 0) ? a / b : -((-a + b - 1) / b);
}


constexpr int Wrap(int a, int n)
{
	int const m = a % n;
	return (m < 0) ? m + n : m;
}


/*
 * A blast's push over time, a share of its strength a step: the water is thrown out, falls back and swings a few times, which
 * sends a train of rings out instead of one. It sums to about nothing, so no water is gained.
 */
constexpr int BLAST_STEPS = 42;

inline float Blast_Push(int step)
{
	float const t = float(step) / float(BLAST_STEPS);
	if (t < 0.0f || t >= 1.0f) {
		return 0.0f;
	}
	float const fade = (1.0f - t) * (1.0f - t);
	return std::cos(t * 3.0f * 6.2831853f) * fade;
}


struct Window
{
	int X0 = 0;			// First block, map blocks.
	int Y0 = 0;
	int Side = 0;		// Blocks a side; 0: none.

	bool Has(int bx, int by) const { return Side > 0 && bx >= X0 && by >= Y0 && bx < X0 + Side && by < Y0 + Side; }
};


struct Box
{
	int X0 = 0;
	int Y0 = 0;
	int X1 = 0;		// Past the last.
	int Y1 = 0;
};

// The blocks both hold; an empty box when they share none.
inline Box Shared(Box const & a, Window const & b)
{
	Box r = { std::max(a.X0, b.X0), std::max(a.Y0, b.Y0), std::min(a.X1, b.X0 + b.Side), std::min(a.Y1, b.Y0 + b.Side) };
	if (r.X1 <= r.X0 || r.Y1 <= r.Y0) {
		r = Box();
	}
	return r;
}


// Blocks a side for a view that spans span_cells cells along a map axis; 0 when that is more than the field holds.
inline int Side_For(float span_cells)
{
	int const need = int(std::ceil((span_cells + 2.0f * float(MARGIN_CELLS)) / float(BLOCK_CELLS))) + 1;
	for (int side = MIN_BLOCKS; side <= MAX_BLOCKS; side += 4) {
		if (side >= need) {
			return side;
		}
	}
	return 0;
}


// The same for a view that can grow to widest_cells: the field is as large as that one needs, so zooming does not make it anew.
inline int Side_For(float span_cells, float widest_cells)
{
	int const need = Side_For(span_cells);
	return need > 0 ? std::max(need, Side_For(widest_cells)) : 0;
}


// The window of that size round a map position (cells). It keeps the old place while the view still lies inside it.
inline Window Place(Window const & old, int side, float centre_x, float centre_y, float half_span)
{
	Window w = old;
	float const reach = half_span + float(MARGIN_CELLS) * 0.5f;
	auto inside = [&](float c, int b0) {
		return c - reach >= float(b0 * BLOCK_CELLS) && c + reach <= float((b0 + side) * BLOCK_CELLS);
	};
	if (old.Side != side || !inside(centre_x, old.X0)) {
		w.X0 = int(std::lround(centre_x / float(BLOCK_CELLS) - 0.5f * float(side)));
	}
	if (old.Side != side || !inside(centre_y, old.Y0)) {
		w.Y0 = int(std::lround(centre_y / float(BLOCK_CELLS) - 0.5f * float(side)));
	}
	w.Side = side;
	return w;
}


/// <summary>
/// Which map block each place of the wrapped texture holds. Move() hands places over to the blocks of a new window; a place that
/// changed hands is stale, its texels another block's, until a step has written it.
/// </summary>
class Slots
{
public:
	void Reset(int side)
	{
		_Side = side;
		_Slots.assign(size_t(side) * size_t(side), Slot());
	}

	void Move(Window const & w)
	{
		if (w.Side != _Side) {
			Reset(w.Side);
		}
		for (int by = w.Y0; by < w.Y0 + w.Side; ++by) {
			for (int bx = w.X0; bx < w.X0 + w.Side; ++bx) {
				Slot & s = At(bx, by);
				if (s.X != bx || s.Y != by) {
					s = { bx, by, true, 0 };
				}
			}
		}
	}

	void Renew_All(void)
	{
		for (Slot & s : _Slots) {
			s.Stale = true;
			s.Level = 0;
		}
	}

	bool Stale(int bx, int by) const { return _Slots[Index(bx, by)].Stale; }
	// Level water stays level without being drawn once both of the field's textures hold it.
	bool Rests(int bx, int by) const { return _Slots[Index(bx, by)].Level >= 2; }
	void Drawn(int bx, int by, bool level)
	{
		Slot & s = At(bx, by);
		s.Stale = false;
		s.Level = level ? std::min(s.Level + 1, 2) : 0;
	}

private:
	struct Slot
	{
		int X = INT32_MIN;
		int Y = INT32_MIN;
		bool Stale = true;
		int Level = 0;		// Steps in a row it was written level.
	};
	size_t Index(int bx, int by) const { return size_t(Wrap(bx, _Side)) + size_t(Wrap(by, _Side)) * size_t(_Side); }
	Slot & At(int bx, int by) { return _Slots[Index(bx, by)]; }

	int _Side = 0;
	std::vector<Slot> _Slots;
};


/// <summary>
/// Where waves can be: the blocks that were pushed, and how far the fast layer has run from them since. Only those are stepped.
/// </summary>
class Reach
{
public:
	void Clear(void) { _Spots.clear(); }

	void Push(int bx, int by, int step)
	{
		for (Spot & s : _Spots) {
			if (s.X == bx && s.Y == by) {
				s.Last = step;
				return;
			}
		}
		_Spots.push_back({ bx, by, step, step });
	}

	void Drop_Old(int step)
	{
		_Spots.erase(std::remove_if(_Spots.begin(), _Spots.end(), [step](Spot const & s) { return step - s.Last >= QUIET_STEPS; }), _Spots.end());
	}

	bool Has(int bx, int by, int step) const
	{
		for (Spot const & s : _Spots) {
			float const dx = float(std::max(std::abs(bx - s.X) - 1, 0) * BLOCK_CELLS);
			float const dy = float(std::max(std::abs(by - s.Y) - 1, 0) * BLOCK_CELLS);
			float const run = std::min(float(step - s.First) * FAST.Speed / STEPS_PER_FRAME + 2.0f, REACH_CELLS);
			if (dx * dx + dy * dy <= run * run) {
				return true;
			}
		}
		return false;
	}

private:
	struct Spot
	{
		int X;
		int Y;
		int First;
		int Last;
	};
	std::vector<Spot> _Spots;
};


/// <summary>
/// Turns the water clock into fixed steps, so the waves are the same at every frame rate, follow the game speed and stand still
/// while the game is paused. Fraction() is how far the picture lies between the last two steps.
/// </summary>
class Stepper
{
public:
	enum Result { STEADY, JUMPED };

	Result Advance(double clock, int & steps)
	{
		steps = 0;
		if (!_Started || clock < _Clock - 1.5 || clock - _Clock > double(MAX_GAP)) {
			_Started = true;
			_Clock = clock;
			_Owed = 0.0;
			return JUMPED;
		}
		// The clock can step back a fraction of a frame when a picture is drawn late: that is no time at all.
		double const dt = std::max(clock - _Clock, 0.0);
		_Clock = std::max(clock, _Clock);
		_Owed += dt * double(STEPS_PER_FRAME);
		steps = int(_Owed);
		_Owed -= double(steps);
		steps = std::min(steps, MAX_STEPS);
		return STEADY;
	}

	float Fraction(void) const { return float(_Owed); }
	void Stop(void) { _Started = false; }

private:
	double _Clock = 0.0;
	double _Owed = 0.0;
	bool _Started = false;
};


// Gradient over the ground (x screen right, y toward the viewer, per ground pixel) of a height whose change per cell along the
// map's axes is (hx, hy). A cell's edge is 24 screen pixels across and 12 down, and the ground counts the picture's rows twice.
inline void Ground_Gradient(float hx, float hy, float & gx, float & gy)
{
	gx = (hx - hy) / 48.0f;
	gy = (hx + hy) / 48.0f;
}


/*
 * One step of one layer of fs_wdstep.sc on the CPU, for the tests: state holds height, height a step before and water depth
 * (0 on land) for n by n texels without wrapping; what lies outside is treated as the shader treats land.
 */
struct Texel
{
	float H = 0.0f;
	float Prev = 0.0f;
	float Depth = 0.0f;
};


inline float Smooth(float lo, float hi, float x)
{
	float const t = std::clamp((x - lo) / (hi - lo), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


inline void Step(Layer const & layer, std::vector<Texel> const & in, std::vector<Texel> & out, int n)
{
	out.resize(in.size());
	for (int y = 0; y < n; ++y) {
		for (int x = 0; x < n; ++x) {
			Texel const & c = in[size_t(x) + size_t(y) * size_t(n)];
			Texel & o = out[size_t(x) + size_t(y) * size_t(n)];
			o = c;
			if (c.Depth <= 0.0f) {
				o.H = o.Prev = 0.0f;
				continue;
			}
			float lap = 0.0f;
			float vlap = 0.0f;
			float const v = c.H - c.Prev;
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					int const nx = x + dx;
					int const ny = y + dy;
					if ((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= n || ny >= n) {
						continue;
					}
					Texel const & t = in[size_t(nx) + size_t(ny) * size_t(n)];
					if (t.Depth <= 0.0f) {
						continue;
					}
					float const w = (dx == 0 || dy == 0) ? 4.0f / 6.0f : 1.0f / 6.0f;
					lap += w * (t.H - c.H);
					vlap += w * ((t.H - t.Prev) - v);
				}
			}
			float const deep = Smooth(0.0f, SHOAL_CELLS, c.Depth);
			float const share = SHOAL_SPEED + (1.0f - SHOAL_SPEED) * deep;
			float const beach = 1.0f - Smooth(0.0f, BEACH_CELLS, c.Depth);
			float const k = Courant2(layer) * share * share;
			float const h = (c.H + v * (layer.KeepVelocity - BEACH_DRAG * beach) + layer.Viscosity * vlap + k * lap) * (layer.KeepHeight - 0.25f * BEACH_DRAG * beach);
			o.Prev = c.H;
			o.H = std::clamp(h, -HEIGHT_LIMIT, HEIGHT_LIMIT);
		}
	}
}


/*
 * The two sides of a dam from the ground round it. Each cell is its height in levels and whether it holds water; the dam is the
 * box x0..x1 by y0..y1. A dam holds water back across its long side, so the two directions square to that side are weighed: the
 * higher water is the reservoir. Where only one side has water, it is the reservoir if the other side lies lower, else the outflow.
 */
struct DamCell
{
	int Height = 0;
	bool Water = false;
	bool Valid = false;
};

struct DamSides
{
	bool Found = false;
	float DownX = 0.0f;		// Unit vector downstream, map axes.
	float DownY = 0.0f;
	bool UpWater = false;	// There is water on that side at all.
	bool DownWater = false;
	int UpHeight = 0;
	int DownHeight = 0;
	int UpCells = 0;		// Cells from the dam's edge to that water.
	int DownCells = 0;
};

template<typename Fetch>
DamSides Find_Dam_Sides(int x0, int y0, int x1, int y1, int reach, Fetch && fetch)
{
	struct Side
	{
		int Water = 0;
		int WaterHeight = 0;
		int Ground = 0;
		int Cells = 0;
		int First = 0;
	};
	auto look = [&](int dx, int dy) {
		Side s;
		long water_sum = 0;
		long ground_sum = 0;
		int ground_n = 0;
		int const lo = (dx != 0) ? y0 : x0;
		int const hi = (dx != 0) ? y1 : x1;
		for (int d = 1; d <= reach; ++d) {
			for (int a = lo - 1; a <= hi + 1; ++a) {
				int const x = (dx > 0) ? x1 + d : ((dx < 0) ? x0 - d : a);
				int const y = (dy > 0) ? y1 + d : ((dy < 0) ? y0 - d : a);
				DamCell const c = fetch(x, y);
				if (!c.Valid) {
					continue;
				}
				ground_sum += c.Height;
				++ground_n;
				if (c.Water) {
					if (s.Water == 0) {
						s.First = d;
					}
					water_sum += c.Height;
					++s.Water;
				}
			}
		}
		s.Ground = (ground_n > 0) ? int(std::lround(double(ground_sum) / double(ground_n) * 16.0)) : 0;
		s.WaterHeight = (s.Water > 0) ? int(std::lround(double(water_sum) / double(s.Water))) : 0;
		return s;
	};
	auto judge = [&](int dx, int dy, int & score) {
		Side const a = look(-dx, -dy);
		Side const b = look(dx, dy);
		DamSides r;
		score = std::min(a.Water, b.Water) * 4 + std::max(a.Water, b.Water);
		if (a.Water == 0 && b.Water == 0) {
			return r;
		}
		bool a_up;
		if (a.Water > 0 && b.Water > 0) {
			a_up = (a.WaterHeight != b.WaterHeight) ? a.WaterHeight > b.WaterHeight : a.Water >= b.Water;
			score += 64 * std::abs(a.WaterHeight - b.WaterHeight);
		} else if (a.Water > 0) {
			a_up = b.Ground <= a.WaterHeight * 16;
		} else {
			a_up = a.Ground > b.WaterHeight * 16;
		}
		Side const & up = a_up ? a : b;
		Side const & down = a_up ? b : a;
		r.Found = true;
		r.DownX = float(a_up ? dx : -dx);
		r.DownY = float(a_up ? dy : -dy);
		r.UpWater = up.Water > 0;
		r.DownWater = down.Water > 0;
		r.UpHeight = up.Water > 0 ? up.WaterHeight : up.Ground / 16;
		r.DownHeight = down.Water > 0 ? down.WaterHeight : down.Ground / 16;
		r.UpCells = up.First;
		r.DownCells = down.First;
		return r;
	};
	int sx = 0;
	int sy = 0;
	DamSides const along_x = judge(1, 0, sx);
	DamSides const along_y = judge(0, 1, sy);
	// Square to the long side unless only the other way has water.
	bool const long_y = (y1 - y0) >= (x1 - x0);
	if (long_y) {
		return along_x.Found ? along_x : along_y;
	}
	return along_y.Found ? along_y : along_x;
}

}	// namespace WaterDispMath
