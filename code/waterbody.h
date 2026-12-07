/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Water body analysis for the GPU water look (docs/gpu_water_stealth.md section 3.15): labels the
// connected bodies of water, measures how wide the water is at every cell, classifies each cell
// from narrow stream to open sea, and solves a flow direction and speed for river-like channels.
// Pure and deterministic from the arrays it is given; it never reads or writes the simulation, and
// the result is used only to draw. Cells are indexed x + y * n on an n by n grid; the cell axes are
// x east and y south, and flow vectors are returned in cell axes (the caller converts to ground axes).

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <queue>
#include <utility>
#include <vector>

namespace WaterBody {

constexpr float HALF_CAP = 14.0f;		// Half widths are measured up to this many cells (open water from here).
constexpr float RIVER_HALF = 3.5f;		// A cell whose local half width is at most this is channel water, if its run is long enough.
constexpr float CHANNEL_ELONG = 2.5f;	// A run of channel cells is a river when its cells / (pi half^2) reaches this.
constexpr float LIP_RADIUS = 1.6f;		// A channel counts as ending at a waterfall when its nearest cell is within this plus 1.5 cells of the lip.
constexpr float FOOT_RADIUS = 3.5f;		// Source cells: the channel's cells this close to a waterfall's foot.
constexpr float LIP_ACCEL = 4.0f;		// The current quickens to full speed over this many cells before a lip.
constexpr float LIP_ALIGN = 3.0f;		// Within this many cells of a lip the current turns to the fall's direction.
constexpr float SPEED_BASE = 0.60f;		// Flow speed (0..1) in a channel 3 cells wide ...
constexpr float SPEED_REF_WIDTH = 3.0f;	// ... faster in a narrower one, slower in a wider one (speed x width is constant) ...
constexpr float SPEED_MIN = 0.40f;		// ... but never below this: the current always outruns the wind drift of the waves ...
constexpr float SPEED_MAX = 0.90f;		// ... and keeps room for a fall's own current.
constexpr float SPEED_GENTLE = 0.40f;	// A river with no outlet, fall or step: a gentle current along its long axis.
constexpr float AXIS_RATIO = 4.0f;		// ... only when the run's long axis is at least this many times its short one.
constexpr int SMOOTH_PASSES = 2;		// Box smoothing of the direction and speed along the channel.

// A waterfall as found by the map scan, in cells.
struct Fall
{
	float X = 0.0f;			// The foot: the middle of the water below the fall.
	float Y = 0.0f;
	float DirX = 0.0f;		// Downstream, unit; zero when the fall's tiles were not found.
	float DirY = 0.0f;
	float LipX = 0.0f;		// The lip: where the water above goes over.
	float LipY = 0.0f;
	bool HasLip = false;
	int Height = 0;			// The water below.
	int TopHeight = 0;		// The water above.
};

enum FlowMode : uint8_t { FLOW_NONE = 0, FLOW_LIP = 1, FLOW_FOOT = 2, FLOW_MOUTH = 3, FLOW_AXIS = 4 };

struct Body
{
	int Cells = 0;
	float MaxHalf = 0.0f;		// The largest distance to the shore, capped.
	float Elongation = 0.0f;	// Cells / (pi MaxHalf^2): about 1 for an open body, large for a stream.
};

struct Channel
{
	int Cells = 0;
	float Half = 0.0f;			// Largest half width in the run.
	float Elongation = 0.0f;
	int Mouths = 0;				// Separate openings into wider water.
	int Lips = 0;				// Sink cells at a waterfall's lip.
	int Feet = 0;				// Source cells at a waterfall's foot.
	FlowMode Mode = FLOW_NONE;
};

struct Analysis
{
	int N = 0;
	std::vector<int32_t> Label;		// 0 off water, else the body number from 1.
	std::vector<float> Half;		// Local half width in cells (the widest shore-to-shore circle that covers the cell); 0 off water.
	std::vector<float> Class;		// 0 narrow stream .. 1 open sea; 0 off water.
	std::vector<uint8_t> Shape;		// The body's elongation 0 (open) .. 255 (long and thin).
	std::vector<int32_t> Chan;		// 0, or the channel number from 1 for river-like water.
	std::vector<float> FlowX;		// Current in cell axes, length 0..1 (0 where there is none).
	std::vector<float> FlowY;
	std::vector<Body> Bodies;		// Indexed by label - 1.
	std::vector<Channel> Channels;	// Indexed by channel number - 1.
};

/// The width scale of a cell: 0 for a one-cell stream up to 1 for water 24 or more cells wide in a body of 900 or more cells.
inline float Class_From(float half, int area)
{
	float const w = std::max(2.0f * half - 1.0f, 1.0f);
	float const vw = std::clamp(std::log2(w / 1.5f) / std::log2(24.0f / 1.5f), 0.0f, 1.0f);
	float const va = std::clamp(std::log2(float(std::max(area, 1)) / 3.0f) / std::log2(900.0f / 3.0f), 0.0f, 1.0f);
	return std::min(vw, va);
}

namespace detail {

constexpr float PI = 3.14159265f;
constexpr float DIAG = 1.41421356f;
constexpr float UNREACHED = 1.0e9f;

struct Offset { int dx, dy; float step; };
constexpr Offset NB8[8] = {
	{ -1, -1, DIAG }, { 0, -1, 1.0f }, { 1, -1, DIAG }, { -1, 0, 1.0f },
	{ 1, 0, 1.0f }, { -1, 1, DIAG }, { 0, 1, 1.0f }, { 1, 1, DIAG }
};

inline bool In(int n, int x, int y)
{
	return x >= 0 && y >= 0 && x < n && y < n;
}

/// Shortest distance through cells of one channel from the seed cells (8 neighbours, steps 1 and 1.414).
inline void Distances(int n, std::vector<int32_t> const & chan, int32_t id, std::vector<size_t> const & seeds, std::vector<float> & dist)
{
	using Item = std::pair<float, size_t>;
	std::priority_queue<Item, std::vector<Item>, std::greater<Item>> heap;
	for (size_t s : seeds) {
		dist[s] = 0.0f;
		heap.push({ 0.0f, s });
	}
	while (!heap.empty()) {
		Item const top = heap.top();
		heap.pop();
		if (top.first > dist[top.second]) {
			continue;
		}
		int const x = int(top.second % size_t(n));
		int const y = int(top.second / size_t(n));
		for (Offset const & o : NB8) {
			int const nx = x + o.dx;
			int const ny = y + o.dy;
			if (!In(n, nx, ny)) {
				continue;
			}
			size_t const j = size_t(nx) + size_t(ny) * size_t(n);
			if (chan[j] != id) {
				continue;
			}
			float const d = top.first + o.step;
			if (d < dist[j]) {
				dist[j] = d;
				heap.push({ d, j });
			}
		}
	}
}

}	// namespace detail

/// Analyses the water of an n by n map. water: 1 on a water cell; height: the cell's level (water at another level is another body,
/// and its edge is shore); falls: the waterfalls found by the caller; on_map: optional 1 on cells inside the map boundary.
inline void Analyse(int n, uint8_t const * water, int8_t const * height, std::vector<Fall> const & falls, Analysis & out,
	uint8_t const * on_map = nullptr)
{
	using namespace detail;
	size_t const count = size_t(n) * size_t(n);
	out = Analysis();
	out.N = n;
	out.Label.assign(count, 0);
	out.Half.assign(count, 0.0f);
	out.Class.assign(count, 0.0f);
	out.Shape.assign(count, 0);
	out.Chan.assign(count, 0);
	out.FlowX.assign(count, 0.0f);
	out.FlowY.assign(count, 0.0f);

	// 1. Labels: eight-connected water at one level, so a diagonal channel stays one body.
	std::vector<size_t> stack;
	for (size_t i0 = 0; i0 < count; ++i0) {
		if (water[i0] == 0 || out.Label[i0] != 0) {
			continue;
		}
		int32_t const id = int32_t(out.Bodies.size()) + 1;
		out.Bodies.push_back(Body());
		out.Label[i0] = id;
		stack.push_back(i0);
		while (!stack.empty()) {
			size_t const i = stack.back();
			stack.pop_back();
			++out.Bodies.back().Cells;
			int const x = int(i % size_t(n));
			int const y = int(i / size_t(n));
			for (Offset const & o : NB8) {
				int const nx = x + o.dx;
				int const ny = y + o.dy;
				if (!In(n, nx, ny)) {
					continue;
				}
				size_t const j = size_t(nx) + size_t(ny) * size_t(n);
				if (water[j] != 0 && out.Label[j] == 0 && height[j] == height[i]) {
					out.Label[j] = id;
					stack.push_back(j);
				}
			}
		}
	}

	// 2. Distance to the shore inside each body (anything that is not that body is shore; off the map is not).
	std::vector<float> dt(count, 0.0f);
	for (size_t i = 0; i < count; ++i) {
		if (out.Label[i] == 0) {
			continue;
		}
		int const x = int(i % size_t(n));
		int const y = int(i / size_t(n));
		float d = UNREACHED;
		for (Offset const & o : NB8) {
			int const nx = x + o.dx;
			int const ny = y + o.dy;
			if (In(n, nx, ny) && (on_map == nullptr || on_map[size_t(nx) + size_t(ny) * size_t(n)] != 0)
				&& out.Label[size_t(nx) + size_t(ny) * size_t(n)] != out.Label[i]) {
				d = std::min(d, o.step);
			}
		}
		dt[i] = d;
	}
	for (int pass = 0; pass < 2; ++pass) {
		for (int k = 0; k < n * n; ++k) {
			int const idx = (pass == 0) ? k : n * n - 1 - k;
			size_t const i = size_t(idx);
			if (out.Label[i] == 0) {
				continue;
			}
			int const x = idx % n;
			int const y = idx / n;
			for (Offset const & o : NB8) {
				// The first pass looks back (up and left), the second forward.
				bool const back = (o.dy < 0) || (o.dy == 0 && o.dx < 0);
				if (back != (pass == 0)) {
					continue;
				}
				int const nx = x + o.dx;
				int const ny = y + o.dy;
				if (!In(n, nx, ny)) {
					continue;
				}
				size_t const j = size_t(nx) + size_t(ny) * size_t(n);
				if (out.Label[j] == out.Label[i]) {
					dt[i] = std::min(dt[i], dt[j] + o.step);
				}
			}
		}
	}

	// 3. Local half width: the widest shore-to-shore circle that covers the cell. Circles are taken from the ridge of
	// the distance (its local maxima); water at least HALF_CAP from shore is open and gets the cap.
	for (size_t i = 0; i < count; ++i) {
		out.Half[i] = (out.Label[i] != 0) ? std::min(dt[i], HALF_CAP) : 0.0f;
	}
	auto splat = [&](size_t q, float radius, float value) {
		int const x = int(q % size_t(n));
		int const y = int(q / size_t(n));
		int const r = int(std::floor(radius));
		for (int dy = -r; dy <= r; ++dy) {
			for (int dx = -r; dx <= r; ++dx) {
				if (float(dx * dx + dy * dy) > radius * radius || !In(n, x + dx, y + dy)) {
					continue;
				}
				size_t const p = size_t(x + dx) + size_t(y + dy) * size_t(n);
				if (out.Label[p] == out.Label[q]) {
					out.Half[p] = std::max(out.Half[p], value);
				}
			}
		}
	};
	for (size_t q = 0; q < count; ++q) {
		if (out.Label[q] == 0) {
			continue;
		}
		int const x = int(q % size_t(n));
		int const y = int(q / size_t(n));
		if (dt[q] >= HALF_CAP) {
			// Only the rim of the open water needs to spread its cap, to the cells near the shore it still covers.
			if (dt[q] < HALF_CAP + 1.5f) {
				splat(q, HALF_CAP, HALF_CAP);
			}
			continue;
		}
		bool ridge = true;
		for (Offset const & o : NB8) {
			if (In(n, x + o.dx, y + o.dy)) {
				size_t const j = size_t(x + o.dx) + size_t(y + o.dy) * size_t(n);
				if (out.Label[j] == out.Label[q] && dt[j] > dt[q]) {
					ridge = false;
					break;
				}
			}
		}
		if (ridge) {
			splat(q, dt[q], dt[q]);
		}
	}

	// 4. Body statistics and the class of each cell.
	for (size_t i = 0; i < count; ++i) {
		if (out.Label[i] != 0) {
			Body & b = out.Bodies[size_t(out.Label[i] - 1)];
			b.MaxHalf = std::max(b.MaxHalf, std::min(dt[i], HALF_CAP));
		}
	}
	for (Body & b : out.Bodies) {
		float const h = std::max(b.MaxHalf, 1.0f);
		b.Elongation = (b.MaxHalf >= HALF_CAP) ? 1.0f : float(b.Cells) / (PI * h * h);
	}
	for (size_t i = 0; i < count; ++i) {
		if (out.Label[i] == 0) {
			continue;
		}
		Body const & b = out.Bodies[size_t(out.Label[i] - 1)];
		out.Class[i] = Class_From(out.Half[i], b.Cells);
		out.Shape[i] = uint8_t(std::clamp((b.Elongation - 1.0f) / 6.0f, 0.0f, 1.0f) * 255.0f + 0.5f);
	}

	// 5. Channels: runs of narrow water that are long compared with their width.
	std::vector<uint8_t> narrow(count, 0);
	for (size_t i = 0; i < count; ++i) {
		narrow[i] = (out.Label[i] != 0 && out.Half[i] <= RIVER_HALF) ? 1 : 0;
	}
	std::vector<int32_t> run(count, 0);
	std::vector<std::vector<size_t>> run_cells;
	for (size_t i0 = 0; i0 < count; ++i0) {
		if (narrow[i0] == 0 || run[i0] != 0) {
			continue;
		}
		int32_t const id = int32_t(run_cells.size()) + 1;
		run_cells.emplace_back();
		run[i0] = id;
		stack.push_back(i0);
		while (!stack.empty()) {
			size_t const i = stack.back();
			stack.pop_back();
			run_cells.back().push_back(i);
			int const x = int(i % size_t(n));
			int const y = int(i / size_t(n));
			for (Offset const & o : NB8) {
				int const nx = x + o.dx;
				int const ny = y + o.dy;
				if (!In(n, nx, ny)) {
					continue;
				}
				size_t const j = size_t(nx) + size_t(ny) * size_t(n);
				if (narrow[j] != 0 && run[j] == 0 && out.Label[j] == out.Label[i]) {
					run[j] = id;
					stack.push_back(j);
				}
			}
		}
	}
	std::vector<std::vector<size_t>> chan_cells;
	for (std::vector<size_t> const & cells : run_cells) {
		float half = 0.0f;
		for (size_t i : cells) {
			half = std::max(half, out.Half[i]);
		}
		float const elong = float(cells.size()) / (PI * half * half);
		if (elong < CHANNEL_ELONG) {
			continue;
		}
		Channel ch;
		ch.Cells = int(cells.size());
		ch.Half = half;
		ch.Elongation = elong;
		out.Channels.push_back(ch);
		chan_cells.push_back(cells);
		int32_t const id = int32_t(out.Channels.size());
		for (size_t i : cells) {
			out.Chan[i] = id;
		}
	}

	// 6. Flow in each channel.
	std::vector<float> dist(count, UNREACHED);
	std::vector<uint8_t> mouth(count, 0);
	std::vector<float> ux(count, 0.0f);
	std::vector<float> uy(count, 0.0f);
	std::vector<float> spd(count, 0.0f);
	for (int32_t id = 1; id <= int32_t(out.Channels.size()); ++id) {
		Channel & ch = out.Channels[size_t(id - 1)];
		std::vector<size_t> const & cells = chan_cells[size_t(id - 1)];
		int const level
 = height[cells.front()];
		for (size_t i : cells) {
			int const x = int(i % size_t(n));
			int const y = int(i / size_t(n));
			bool m = false;
			for (Offset const & o : NB8) {
				if (In(n, x + o.dx, y + o.dy)) {
					size_t const j = size_t(x + o.dx) + size_t(y + o.dy) * size_t(n);
					if (out.Label[j] == out.Label[i] && narrow[j] == 0) {
						m = true;
						break;
					}
				}
			}
			mouth[i] = m ? 1 : 0;
		}
		// Mouth groups: eight-connected sets of mouth cells.
		std::vector<size_t> mouth_seeds;
		{
			for (size_t i0 : cells) {
				if (mouth[i0] != 1) {
					continue;
				}
				++ch.Mouths;
				mouth[i0] = 2;
				stack.push_back(i0);
				while (!stack.empty()) {
					size_t const i = stack.back();
					stack.pop_back();
					mouth_seeds.push_back(i);
					int const x = int(i % size_t(n));
					int const y = int(i / size_t(n));
					for (Offset const & o : NB8) {
						if (In(n, x + o.dx, y + o.dy)) {
							size_t const j = size_t(x + o.dx) + size_t(y + o.dy) * size_t(n);
							if (out.Chan[j] == id && mouth[j] == 1) {
								mouth[j] = 2;
								stack.push_back(j);
							}
						}
					}
				}
			}
		}
		std::vector<size_t> lip_seeds;
		std::vector<size_t> foot_seeds;
		std::vector<Fall const *> near_lips;
		for (Fall const & f : falls) {
			if (f.HasLip && f.TopHeight == level) {
				size_t best = count;
				float best_d = UNREACHED;
				for (size_t i : cells) {
					float const dx = float(i % size_t(n)) + 0.5f - f.LipX;
					float const dy = float(i / size_t(n)) + 0.5f - f.LipY;
					float const d = std::sqrt(dx * dx + dy * dy);
					if (d < best_d) {
						best_d = d;
						best = i;
					}
				}
				if (best != count && best_d <= LIP_RADIUS + 1.5f) {
					for (size_t i : cells) {
						float const dx = float(i % size_t(n)) + 0.5f - f.LipX;
						float const dy = float(i / size_t(n)) + 0.5f - f.LipY;
						if (std::sqrt(dx * dx + dy * dy) <= best_d + 0.01f) {
							lip_seeds.push_back(i);
						}
					}
					near_lips.push_back(&f);
				}
			}
			if (f.Height == level) {
				for (size_t i : cells) {
					float const dx = float(i % size_t(n)) + 0.5f - f.X;
					float const dy = float(i / size_t(n)) + 0.5f - f.Y;
					if (std::sqrt(dx * dx + dy * dy) <= FOOT_RADIUS) {
						foot_seeds.push_back(i);
					}
				}
			}
		}
		std::sort(lip_seeds.begin(), lip_seeds.end());
		lip_seeds.erase(std::unique(lip_seeds.begin(), lip_seeds.end()), lip_seeds.end());
		std::sort(foot_seeds.begin(), foot_seeds.end());
		foot_seeds.erase(std::unique(foot_seeds.begin(), foot_seeds.end()), foot_seeds.end());
		ch.Lips = int(lip_seeds.size());
		ch.Feet = int(foot_seeds.size());

		bool touches_edge = false;
		if (lip_seeds.empty() && foot_seeds.empty()) {
			for (size_t i : cells) {
				int const x = int(i % size_t(n));
				int const y = int(i / size_t(n));
				for (Offset const & o : NB8) {
					int const nx = x + o.dx;
					int const ny = y + o.dy;
					if (!In(n, nx, ny) || (on_map != nullptr && on_map[size_t(nx) + size_t(ny) * size_t(n)] == 0)) {
						touches_edge = true;
						break;
					}
				}
				if (touches_edge) {
					break;
				}
			}
		}

		std::vector<size_t> seeds;
		float sign = 1.0f;		// +1: the water runs down the distance to the seeds; -1: away from them.
		bool gentle = false;
		if (!lip_seeds.empty()) {
			ch.Mode = FLOW_LIP;
			seeds = lip_seeds;
		} else if (!foot_seeds.empty()) {
			ch.Mode = FLOW_FOOT;
			seeds = foot_seeds;
			sign = -1.0f;
		} else if (!touches_edge) {
			// Landlocked channels with neither a waterfall source nor map-edge inflow stand still.
			ch.Mode = FLOW_NONE;
		} else if (ch.Mouths == 1) {
			ch.Mode = FLOW_MOUTH;
			seeds = mouth_seeds;
		} else {
			// No fall, no step and no single outlet: along the long axis, toward a map-fixed end, if the run has one.
			double mx = 0.0, my = 0.0;
			for (size_t i : cells) {
				mx += double(i % size_t(n));
				my += double(i / size_t(n));
			}
			mx /= double(cells.size());
			my /= double(cells.size());
			double sxx = 0.0, syy = 0.0, sxy = 0.0;
			for (size_t i : cells) {
				double const dx = double(i % size_t(n)) - mx;
				double const dy = double(i / size_t(n)) - my;
				sxx += dx * dx;
				syy += dy * dy;
				sxy += dx * dy;
			}
			double const tr = sxx + syy;
			double const det = sxx * syy - sxy * sxy;
			double const disc = std::sqrt(std::max(tr * tr * 0.25 - det, 0.0));
			double const l1 = tr * 0.5 + disc;
			double const l2 = std::max(tr * 0.5 - disc, 1.0e-6);
			if (l1 / l2 >= double(AXIS_RATIO) * double(AXIS_RATIO) && l1 > 4.0) {
				double ax = (std::abs(sxy) > 1.0e-9) ? sxy : ((sxx >= syy) ? 1.0 : 0.0);
				double ay = (std::abs(sxy) > 1.0e-9) ? (l1 - sxx) : ((sxx >= syy) ? 0.0 : 1.0);
				double const al = std::sqrt(ax * ax + ay * ay);
				ax /= al;
				ay /= al;
				// The sign is fixed by the map: toward ground +x (screen right), then ground +y (screen down).
				double const gx = ax - ay;
				double const gy = ax + ay;
				if (gx < -1.0e-6 || (std::abs(gx) <= 1.0e-6 && gy < 0.0)) {
					ax = -ax;
					ay = -ay;
				}
				double lowest = 1.0e30;
				for (size_t i : cells) {
					lowest = std::min(lowest, (double(i % size_t(n)) - mx) * ax + (double(i / size_t(n)) - my) * ay);
				}
				// The end line (cells within a cell of the lowest), so the current runs square to it.
				for (size_t i : cells) {
					if ((double(i % size_t(n)) - mx) * ax + (double(i / size_t(n)) - my) * ay <= lowest + 1.0) {
						seeds.push_back(i);
					}
				}
				ch.Mode = FLOW_AXIS;
				sign = -1.0f;
				gentle = true;
			}
		}
		if (ch.Mode == FLOW_NONE) {
			continue;
		}
		for (size_t i : cells) {
			dist[i] = UNREACHED;
		}
		Distances(n, out.Chan, id, seeds, dist);

		// Direction: down (or up) the distance, from the least-squares slope round each cell.
		for (size_t i : cells) {
			int const x = int(i % size_t(n));
			int const y = int(i / size_t(n));
			float gx = 0.0f;
			float gy = 0.0f;
			for (Offset const & o : NB8) {
				if (In(n, x + o.dx, y + o.dy)) {
					size_t const j = size_t(x + o.dx) + size_t(y + o.dy) * size_t(n);
					if (out.Chan[j] == id && dist[j] < UNREACHED && dist[i] < UNREACHED) {
						float const w = (dist[j] - dist[i]) / float(o.dx * o.dx + o.dy * o.dy);
						gx += w * float(o.dx);
						gy += w * float(o.dy);
					}
				}
			}
			float const gl = std::sqrt(gx * gx + gy * gy);
			if (gl > 1.0e-4f) {
				ux[i] = -sign * gx / gl;
				uy[i] = -sign * gy / gl;
			}
			float const width = std::max(2.0f * out.Half[i] - 1.0f, 1.0f);
			spd[i] = gentle ? SPEED_GENTLE : std::clamp(SPEED_BASE * SPEED_REF_WIDTH / width, SPEED_MIN, SPEED_MAX);
		}
		// Smoothed along the channel, so the current bends with it and a ragged bank does not jitter it.
		for (int pass = 0; pass < SMOOTH_PASSES; ++pass) {
			std::vector<std::pair<float, float>> nu(cells.size());
			std::vector<float> ns(cells.size());
			for (size_t k = 0; k < cells.size(); ++k) {
				size_t const i = cells[k];
				int const x = int(i % size_t(n));
				int const y = int(i / size_t(n));
				float sx = ux[i];
				float sy = uy[i];
				float ss = spd[i];
				int m = 1;
				for (Offset const & o : NB8) {
					if (In(n, x + o.dx, y + o.dy)) {
						size_t const j = size_t(x + o.dx) + size_t(y + o.dy) * size_t(n);
						if (out.Chan[j] == id) {
							sx += ux[j];
							sy += uy[j];
							ss += spd[j];
							++m;
						}
					}
				}
				float const sl = std::sqrt(sx * sx + sy * sy);
				nu[k] = (sl > 1.0e-4f) ? std::make_pair(sx / sl, sy / sl) : std::make_pair(ux[i], uy[i]);
				ns[k] = ss / float(m);
			}
			for (size_t k = 0; k < cells.size(); ++k) {
				ux[cells[k]] = nu[k].first;
				uy[cells[k]] = nu[k].second;
				spd[cells[k]] = ns[k];
			}
		}
		for (size_t i : cells) {
			float s = spd[i];
			float dx = ux[i];
			float dy = uy[i];
			// Into a lip the water quickens and turns to the fall's own direction.
			for (Fall const * f : near_lips) {
				float const lx = float(i % size_t(n)) + 0.5f - f->LipX;
				float const ly = float(i / size_t(n)) + 0.5f - f->LipY;
				float const d = std::sqrt(lx * lx + ly * ly);
				if (d < LIP_ACCEL) {
					s = s + (1.0f - s) * std::clamp(1.0f - (d - 1.0f) / (LIP_ACCEL - 1.0f), 0.0f, 1.0f);
				}

				if (d < LIP_ALIGN && f->DirX * f->DirX + f->DirY * f->DirY > 0.25f) {
					float const t = 1.0f - d / LIP_ALIGN;
					float ax = dx * (1.0f - t) + f->DirX * t;
					float ay = dy * (1.0f - t) + f->DirY * t;
					float const al = std::sqrt(ax * ax + ay * ay);
					if (al > 1.0e-4f) {
						dx = ax / al;
						dy = ay / al;
					}
				}
			}
			out.FlowX[i] = dx * s;
			out.FlowY[i] = dy * s;
		}
	}
}

}	// namespace WaterBody
