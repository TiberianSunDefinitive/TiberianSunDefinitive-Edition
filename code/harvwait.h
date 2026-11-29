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

// Where a harvester waits for its refinery in the Definitive queue, kept free of game state so it can be
// tested. Everything works on a window of cells round the refinery, uses integers only, allocates nothing
// and breaks every tie by cell position, so every peer reaches the same answer.
namespace HarvWait
{
	constexpr int RADIUS = 24;						// farthest waiting cell, in steps from the pad
	constexpr int MARGIN = RADIUS + 1;				// window cells beyond the footprint on each side
	constexpr int MAX_SIDE = 8;						// largest footprint side handled
	constexpr int SPAN = MAX_SIDE + 2 * MARGIN;
	constexpr int CELLS = SPAN * SPAN;
	constexpr int MAX_TESTS = 2 * RADIUS;			// cells refused for cutting the way in before Pick gives up
	constexpr int MAX_KEEP = 4;
	constexpr int CLEAR = 3;						// free cells kept between a waiting harvester and any dock lane
	constexpr int UNREACHED = -1;

	struct Point
	{
		int X = 0;
		int Y = 0;
	};

	struct Rect
	{
		int X = 0;
		int Y = 0;
		int W = 0;
		int H = 0;

		constexpr bool Contains(Point p) const { return(p.X >= X && p.X < X + W && p.Y >= Y && p.Y < Y + H); }
	};

	enum class Status { Ok, Full, Sealed, Unsupported };

	struct Request
	{
		Rect Footprint;					// the refinery's cells
		Point Pad;						// where a docking harvester stops; inside the footprint
		Point Mouth;					// the cell in front of the dock; nearer cells win ties
		Rect Keep[MAX_KEEP];			// cells kept clear for the docking harvester
		int KeepCount = 0;
		Point Self;						// the asking harvester's cell
	};

	// Which window cells a harvester may drive through (structures and ground only) and how many steps
	// each lies from the pad, UNREACHED where no way leads.
	struct Grid
	{
		Rect Area;
		bool Valid = false;
		bool Border = false;			// the way from the pad reaches the window's edge
		unsigned char Open[CELLS] = {};
		short Ring[CELLS] = {};
	};


	constexpr Rect Window_Of(Rect footprint)
	{
		return(Rect{footprint.X - MARGIN, footprint.Y - MARGIN, footprint.W + 2 * MARGIN, footprint.H + 2 * MARGIN});
	}


	// Straight-line distance in tenths of a cell, a diagonal step counting 14.
	constexpr int Octile(Point a, Point b)
	{
		int const dx = a.X < b.X ? b.X - a.X : a.X - b.X;
		int const dy = a.Y < b.Y ? b.Y - a.Y : a.Y - b.Y;
		int const lo = dx < dy ? dx : dy;
		int const hi = dx < dy ? dy : dx;
		return((hi - lo) * 10 + lo * 14);
	}


	// Rings out from a rectangle: 0 inside it, 1 for the cells touching it, and so on.
	constexpr int Rings_From(Rect r, Point p)
	{
		int const ox = p.X < r.X ? r.X - p.X : (p.X > r.X + r.W - 1 ? p.X - (r.X + r.W - 1) : 0);
		int const oy = p.Y < r.Y ? r.Y - p.Y : (p.Y > r.Y + r.H - 1 ? p.Y - (r.Y + r.H - 1) : 0);
		return(ox > oy ? ox : oy);
	}


	// The cells a docking harvester drives through to reach the pad: x 2 to width + 1 of the footprint, 3 rows.
	constexpr Rect Lane_Of(Rect footprint) { return(Rect{footprint.X + 2, footprint.Y, footprint.W, 3}); }


	// Does the cell lie in the lane or fewer than CLEAR free cells from it?
	constexpr bool Near_Lane(Rect lane, Point p) { return(Rings_From(lane, p) <= CLEAR); }


	// Could a cell of the area be near the lane?
	constexpr bool Lane_Reaches(Rect lane, Rect area)
	{
		return(lane.X - CLEAR < area.X + area.W && area.X < lane.X + lane.W + CLEAR && lane.Y - CLEAR < area.Y + area.H && area.Y < lane.Y + lane.H + CLEAR);
	}


	// A harvester needs room for its whole load before it docks (or for as much as the silos can ever hold),
	// so one bail of room does not send every queued harvester round the bay for nothing.
	constexpr bool Room_Short(int stored, int capacity, int load)
	{
		int const need = load < capacity ? load : capacity;
		return(need > 0 && capacity - stored < need);
	}


	constexpr bool Kept(Request const & req, Point p)
	{
		for (int k = 0; k < req.KeepCount && k < MAX_KEEP; k++) {
			if (req.Keep[k].Contains(p)) {
				return(true);
			}
		}
		return(false);
	}


	namespace Detail
	{
		constexpr int STEP_X[8] = {0, 1, 1, 1, 0, -1, -1, -1};
		constexpr int STEP_Y[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
		constexpr int KEY_OCTILE = 2048;
		static_assert(CELLS <= 0x7FFF && (RADIUS + 1) * KEY_OCTILE * CELLS <= 0x7FFFFFFF, "cell indices must fit a short and sort keys an int");


		constexpr int Index(Rect const & area, Point p) { return((p.X - area.X) + (p.Y - area.Y) * area.W); }


		constexpr Point Cell_At(Rect const & area, int index) { return(Point{area.X + index % area.W, area.Y + index / area.W}); }


		constexpr bool On_Edge(Rect const & area, int index)
		{
			int const x = index % area.W;
			int const y = index / area.W;
			return(x == 0 || y == 0 || x == area.W - 1 || y == area.H - 1);
		}


		constexpr int Key_Octile(Point p, Point mouth)
		{
			int const octile = Octile(p, mouth);
			return(octile < KEY_OCTILE ? octile : KEY_OCTILE - 1);
		}


		// Breadth-first steps over cells with pass set, starting from the seeds (which count as reached even
		// when closed). The result does not depend on the order neighbours are visited in.
		inline void Flood(Rect const & area, unsigned char const * pass, short const * seeds, int seedcount, short * ring)
		{
			short queue[CELLS];
			int const count = area.W * area.H;
			for (int i = 0; i < count; i++) {
				ring[i] = UNREACHED;
			}
			int head = 0;
			int tail = 0;
			for (int s = 0; s < seedcount; s++) {
				if (ring[seeds[s]] == UNREACHED) {
					ring[seeds[s]] = 0;
					queue[tail++] = seeds[s];
				}
			}
			while (head < tail) {
				int const i = queue[head++];
				int const x = i % area.W;
				int const y = i / area.W;
				for (int d = 0; d < 8; d++) {
					int const nx = x + STEP_X[d];
					int const ny = y + STEP_Y[d];
					if (nx < 0 || ny < 0 || nx >= area.W || ny >= area.H) {
						continue;
					}
					int const j = nx + ny * area.W;
					if (!pass[j] || ring[j] != UNREACHED) {
						continue;
					}
					ring[j] = (short)(ring[i] + 1);
					queue[tail++] = (short)j;
				}
			}
		}


		// Does a neighbour of the cell, other than skip, have a ring?
		inline bool Touches_Reached(Rect const & area, short const * ring, int index, int skip)
		{
			int const x = index % area.W;
			int const y = index / area.W;
			for (int d = 0; d < 8; d++) {
				int const nx = x + STEP_X[d];
				int const ny = y + STEP_Y[d];
				if (nx < 0 || ny < 0 || nx >= area.W || ny >= area.H) {
					continue;
				}
				int const j = nx + ny * area.W;
				if (j != skip && ring[j] != UNREACHED) {
					return(true);
				}
			}
			return(false);
		}


		// Closing the cell cuts nothing off: every reached neighbour is still reached, and every claimed
		// neighbour that touched the way before still touches it.
		inline bool Keeps_Links(Rect const & area, int index, short const * before, short const * after, unsigned char const * claim)
		{
			int const x = index % area.W;
			int const y = index / area.W;
			for (int d = 0; d < 8; d++) {
				int const nx = x + STEP_X[d];
				int const ny = y + STEP_Y[d];
				if (nx < 0 || ny < 0 || nx >= area.W || ny >= area.H) {
					continue;
				}
				int const j = nx + ny * area.W;
				if (before[j] != UNREACHED && after[j] == UNREACHED) {
					return(false);
				}
				if (claim[j] && Touches_Reached(area, before, j, -1) && !Touches_Reached(area, after, j, index)) {
					return(false);
				}
			}
			return(true);
		}
	}


	/// <summary>
	/// Records which window cells round the footprint a harvester may drive through, as open(x, y) says, and
	/// how many steps each lies from the pad. open is called once for every window cell, off-map ones
	/// included; it should judge ground, walls and structures and ignore units, which move.
	/// </summary>
	/// <returns>False, leaving the grid invalid, when a footprint side exceeds MAX_SIDE or the pad lies
	/// outside the footprint.</returns>
	template <typename Open>
	inline bool Survey(Grid & grid, Rect footprint, Point pad, Open const & open)
	{
		grid.Valid = false;
		grid.Border = false;
		if (footprint.W < 1 || footprint.H < 1 || footprint.W > MAX_SIDE || footprint.H > MAX_SIDE || !footprint.Contains(pad)) {
			return(false);
		}
		grid.Area = Window_Of(footprint);
		int const count = grid.Area.W * grid.Area.H;
		for (int i = 0; i < count; i++) {
			Point const p = Detail::Cell_At(grid.Area, i);
			grid.Open[i] = open(p.X, p.Y) ? 1 : 0;
		}
		short const seed = (short)Detail::Index(grid.Area, pad);
		Detail::Flood(grid.Area, grid.Open, &seed, 1, grid.Ring);
		for (int i = 0; i < count; i++) {
			if (grid.Ring[i] != UNREACHED && Detail::On_Edge(grid.Area, i)) {
				grid.Border = true;
				break;
			}
		}
		grid.Valid = true;
		return(true);
	}


	// Steps from the pad to the cell, or UNREACHED when no way leads there or it lies outside the window.
	inline int Ring_Of(Grid const & grid, Point cell)
	{
		if (!grid.Valid || !grid.Area.Contains(cell)) {
			return(UNREACHED);
		}
		return(grid.Ring[Detail::Index(grid.Area, cell)]);
	}


	/// <summary>
	/// Could a harvester standing at self drive onto the pad? Inside the window it must stand on or next to a
	/// reached cell, or both it and the pad must have a way to the window's edge; outside the window, the way
	/// from the pad must reach the edge.
	/// </summary>
	inline bool Reachable(Grid const & grid, Point self)
	{
		if (!grid.Valid) {
			return(false);
		}
		if (!grid.Area.Contains(self)) {
			return(grid.Border);
		}
		int const index = Detail::Index(grid.Area, self);
		if (grid.Ring[index] != UNREACHED || Detail::Touches_Reached(grid.Area, grid.Ring, index, -1)) {
			return(true);
		}
		if (!grid.Border) {
			return(false);
		}
		short ring[CELLS];
		short const seed = (short)index;
		Detail::Flood(grid.Area, grid.Open, &seed, 1, ring);
		int const count = grid.Area.W * grid.Area.H;
		for (int i = 0; i < count; i++) {
			if (ring[i] != UNREACHED && Detail::On_Edge(grid.Area, i)) {
				return(true);
			}
		}
		return(false);
	}


	/// <summary>
	/// Chooses where the asking harvester waits for a dock it can reach: the cell 2 to RADIUS steps from the pad
	/// that is nearest along the ground, then nearest the mouth in a straight line, then the lower Y, then the
	/// lower X. Cells in the footprint or a Keep rectangle, cells claimed(x, y) by another waiting harvester and
	/// cells stand(x, y) refuses are skipped, and so is any cell whose occupation would cut a reached cell or a
	/// waiting harvester off from the pad (claimed cells count as occupied). stand is called only on cells in
	/// that order until one is taken; claimed once for every open cell outside the footprint.
	/// </summary>
	/// <returns>Ok with the cell in out; Full when no cell qualifies or MAX_TESTS cells were refused for cutting
	/// the way; Sealed when self cannot reach the pad; Unsupported when the grid is invalid.</returns>
	template <typename Stand, typename Claimed>
	inline Status Pick(Grid const & grid, Request const & req, Stand const & stand, Claimed const & claimed, Point & out)
	{
		if (!grid.Valid) {
			return(Status::Unsupported);
		}
		if (!Reachable(grid, req.Self)) {
			return(Status::Sealed);
		}

		Rect const & area = grid.Area;
		int const count = area.W * area.H;
		unsigned char pass[CELLS];
		unsigned char claim[CELLS];
		for (int i = 0; i < count; i++) {
			Point const p = Detail::Cell_At(area, i);
			bool const mine = (p.X == req.Self.X && p.Y == req.Self.Y);
			claim[i] = (grid.Open[i] && !mine && !req.Footprint.Contains(p) && claimed(p.X, p.Y)) ? 1 : 0;
			pass[i] = (grid.Open[i] && !claim[i]) ? 1 : 0;
		}

		short ring[CELLS];
		short const seed = (short)Detail::Index(area, req.Pad);
		Detail::Flood(area, pass, &seed, 1, ring);

		int keys[CELLS];
		int candidates = 0;
		for (int i = 0; i < count; i++) {
			int const r = ring[i];
			if (r < 2 || r > RADIUS) {
				continue;
			}
			Point const p = Detail::Cell_At(area, i);
			if (req.Footprint.Contains(p) || Kept(req, p)) {
				continue;
			}
			int const octile = Detail::Key_Octile(p, req.Mouth);
			keys[candidates++] = (r * Detail::KEY_OCTILE + octile) * CELLS + i;
		}
		std::sort(keys, keys + candidates);

		short after[CELLS];
		int refused = 0;
		for (int k = 0; k < candidates; k++) {
			int const i = keys[k] % CELLS;
			Point const p = Detail::Cell_At(area, i);
			if (!stand(p.X, p.Y)) {
				continue;
			}
			pass[i] = 0;
			Detail::Flood(area, pass, &seed, 1, after);
			pass[i] = 1;
			if (Detail::Keeps_Links(area, i, ring, after, claim)) {
				out = p;
				return(Status::Ok);
			}
			if (++refused >= MAX_TESTS) {
				break;
			}
		}
		return(Status::Full);
	}


	/// <summary>
	/// Chooses where a harvester waits by a dock it cannot reach: the cell it can drive to that is fewest rings
	/// from the footprint (at most RADIUS), then nearest the mouth, then the lower Y, then the lower X. The way is
	/// traced from self when self is in the window, else from the window's open edge cells. Footprint, Keep and
	/// claimed cells are skipped and stand(x, y) has the last word, as in Pick; no cell is refused for cutting
	/// the way, since nobody can dock here.
	/// </summary>
	/// <returns>True with the cell in out (possibly self's own cell); false when none qualifies.</returns>
	template <typename Stand, typename Claimed>
	inline bool Park(Grid const & grid, Request const & req, Stand const & stand, Claimed const & claimed, Point & out)
	{
		if (!grid.Valid) {
			return(false);
		}
		Rect const & area = grid.Area;
		int const count = area.W * area.H;

		short seeds[CELLS];
		int seedcount = 0;
		if (area.Contains(req.Self)) {
			seeds[seedcount++] = (short)Detail::Index(area, req.Self);
		} else {
			for (int i = 0; i < count; i++) {
				if (grid.Open[i] && Detail::On_Edge(area, i)) {
					seeds[seedcount++] = (short)i;
				}
			}
		}
		short ring[CELLS];
		Detail::Flood(area, grid.Open, seeds, seedcount, ring);

		int keys[CELLS];
		int candidates = 0;
		for (int i = 0; i < count; i++) {
			if (ring[i] == UNREACHED) {
				continue;
			}
			Point const p = Detail::Cell_At(area, i);
			bool const mine = (p.X == req.Self.X && p.Y == req.Self.Y);
			int const around = Rings_From(req.Footprint, p);
			if (around < 1 || around > RADIUS || (!grid.Open[i] && !mine) || Kept(req, p)) {
				continue;
			}
			int const octile = Detail::Key_Octile(p, req.Mouth);
			keys[candidates++] = (around * Detail::KEY_OCTILE + octile) * CELLS + i;
		}
		std::sort(keys, keys + candidates);

		for (int k = 0; k < candidates; k++) {
			Point const p = Detail::Cell_At(area, keys[k] % CELLS);
			bool const mine = (p.X == req.Self.X && p.Y == req.Self.Y);
			if ((!mine && claimed(p.X, p.Y)) || !stand(p.X, p.Y)) {
				continue;
			}
			out = p;
			return(true);
		}
		return(false);
	}
}
