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
#include <climits>
#include <cstdlib>
#include <vector>

/*
 * The choices of the Scout order (scoutorder.h), free of engine types so that tests/scoutpick runs
 * them alone. The order is interface automation on the ordering player's machine: these rules read
 * only that player's own view of the map, kept as a coarse grid of square patches, and never run in
 * the simulation. Positions are map cells; times are game frames (15 to a game second).
 */
namespace ScoutPick
{
	constexpr int PATCH_CELLS = 8;				// A patch is 8 x 8 cells.
	constexpr int SPREAD_RADIUS = 3;			// Patches; another scout's goal nearer than this makes a patch cost more.
	constexpr int SPREAD_COST = 12;				// Cells of extra travel that each step of crowding is worth.
	constexpr int STALE_MIN_FRAMES = 150;		// A patch seen in the last ten seconds is not worth a visit.
	constexpr int STALE_FRAMES_PER_CELL = 15;	// Each game second unseen is worth one cell of travel.
	constexpr int ARRIVE_CELLS = 3;
	constexpr int PROGRESS_CELLS = 2;			// Closing in by less than this is no progress.
	constexpr int STUCK_FRAMES = 150;			// Ten game seconds without progress drops the goal.
	constexpr int BLOCK_FRAMES = 1800;			// A dropped goal is left alone for two game minutes.
	constexpr int REAIM_FRAMES = 45;			// One scout gets a new leg at most every three game seconds.
	constexpr int ORDER_FRAMES = 1;				// One player gains one scout order per game frame...
	constexpr int ORDER_BURST = 15;				// ...and holds at most this many in hand.
	constexpr int DECISIONS_PER_FRAME = 4;		// Goal searches per game frame, whatever the orders in hand.

	enum PatchType : unsigned char
	{
		PATCH_OFF,			// No cell of it is on the playable map.
		PATCH_HIDDEN,		// At least half of its playable cells are still under the shroud.
		PATCH_KNOWN,
	};


	inline PatchType Classify(int in_play, int hidden)
	{
		if (in_play <= 0) {
			return(PATCH_OFF);
		}
		return((hidden * 2 >= in_play) ? PATCH_HIDDEN : PATCH_KNOWN);
	}


	// Octile distance in cells: exact along the axes and diagonals, within 6 % elsewhere.
	inline int Distance(int dx, int dy)
	{
		dx = std::abs(dx);
		dy = std::abs(dy);
		return(std::max(dx, dy) + std::min(dx, dy) / 2);
	}


	inline int Center(int patch_coordinate)
	{
		return(patch_coordinate * PATCH_CELLS + PATCH_CELLS / 2);
	}


	struct Grid
	{
		int Width = 0;
		int Height = 0;
		std::vector<unsigned char> Type;
		std::vector<int> SeenFrame;			// The last frame any of its cells was in sight; INT_MIN for never.

		void Resize(int width, int height)
		{
			Width = std::max(width, 0);
			Height = std::max(height, 0);
			Type.assign(static_cast<size_t>(Width) * static_cast<size_t>(Height), PATCH_OFF);
			SeenFrame.assign(static_cast<size_t>(Width) * static_cast<size_t>(Height), INT_MIN);
		}

		int Count(void) const {return(Width * Height);}
		int X(int patch) const {return(patch % Width);}
		int Y(int patch) const {return(patch / Width);}
	};


	struct Blocked
	{
		int Patch;
		int Until;
	};


	inline bool Is_Blocked(std::vector<Blocked> const & blocked, int patch, int now)
	{
		for (Blocked const & entry : blocked) {
			if (entry.Patch == patch && now < entry.Until) {
				return(true);
			}
		}
		return(false);
	}


	/// <summary>
	/// Marks a goal as given up for BLOCK_FRAMES, and forgets goals whose time is over.
	/// </summary>
	inline void Block(std::vector<Blocked> & blocked, int patch, int now)
	{
		blocked.erase(std::remove_if(blocked.begin(), blocked.end(), [now](Blocked const & entry) {return(now >= entry.Until);}), blocked.end());
		for (Blocked & entry : blocked) {
			if (entry.Patch == patch) {
				entry.Until = now + BLOCK_FRAMES;
				return;
			}
		}
		blocked.push_back(Blocked{patch, now + BLOCK_FRAMES});
	}


	/// <summary>
	/// Fills crowd with how near each patch is to the goals other scouts hold: SPREAD_RADIUS + 1 on
	/// a goal itself, falling by one per patch of distance to 0 at SPREAD_RADIUS + 1 patches away.
	/// </summary>
	inline void Stamp_Crowd(Grid const & grid, std::vector<int> const & claimed, std::vector<unsigned char> & crowd)
	{
		crowd.assign(grid.Count(), 0);
		for (int patch : claimed) {
			if (patch < 0 || patch >= grid.Count()) {
				continue;
			}
			int const cx = grid.X(patch);
			int const cy = grid.Y(patch);
			for (int y = std::max(0, cy - SPREAD_RADIUS); y <= std::min(grid.Height - 1, cy + SPREAD_RADIUS); y++) {
				for (int x = std::max(0, cx - SPREAD_RADIUS); x <= std::min(grid.Width - 1, cx + SPREAD_RADIUS); x++) {
					int const value = SPREAD_RADIUS + 1 - std::max(std::abs(x - cx), std::abs(y - cy));
					unsigned char & at = crowd[y * grid.Width + x];
					at = (unsigned char)std::max<int>(at, value);
				}
			}
		}
	}


	inline bool Is_Taken(std::vector<unsigned char> const & crowd, int patch)
	{
		return(patch < (int)crowd.size() && crowd[patch] == SPREAD_RADIUS + 1);
	}


	/// <summary>
	/// The hidden patch a scout standing on cell (x, y) should uncover next, or -1 if none is left
	/// that it has not given up on. A patch another scout holds is taken only when no free one is
	/// left; among the rest the cost is the distance plus SPREAD_COST for each step of crowding.
	/// Ties go to the lower patch number.
	/// </summary>
	inline int Pick_Hidden(Grid const & grid, std::vector<unsigned char> const & crowd, std::vector<Blocked> const & blocked, int now, int x, int y)
	{
		for (int pass = 0; pass < 2; pass++) {
			int best = -1;
			int best_cost = INT_MAX;
			for (int patch = 0; patch < grid.Count(); patch++) {
				if (grid.Type[patch] != PATCH_HIDDEN || (pass == 0 && Is_Taken(crowd, patch)) || Is_Blocked(blocked, patch, now)) {
					continue;
				}
				int const crowding = (patch < (int)crowd.size()) ? crowd[patch] : 0;
				int const cost = Distance(Center(grid.X(patch)) - x, Center(grid.Y(patch)) - y) + SPREAD_COST * crowding;
				if (cost < best_cost) {
					best_cost = cost;
					best = patch;
				}
			}
			if (best >= 0) {
				return(best);
			}
		}
		return(-1);
	}


	/// <summary>
	/// Under fog of war, with nothing left to uncover: the known patch most worth seeing again from
	/// cell (x, y), weighing how long it has gone unseen against the distance and the crowding, or
	/// -1 if every patch was seen within STALE_MIN_FRAMES. The patch the scout stands in is skipped.
	/// </summary>
	inline int Pick_Stale(Grid const & grid, std::vector<unsigned char> const & crowd, std::vector<Blocked> const & blocked, int now, int x, int y)
	{
		int const here = (x >= 0 && y >= 0 && x / PATCH_CELLS < grid.Width && y / PATCH_CELLS < grid.Height) ? (y / PATCH_CELLS) * grid.Width + x / PATCH_CELLS : -1;
		for (int pass = 0; pass < 2; pass++) {
			int best = -1;
			long long best_cost = LLONG_MAX;
			for (int patch = 0; patch < grid.Count(); patch++) {
				if (grid.Type[patch] != PATCH_KNOWN || patch == here || (pass == 0 && Is_Taken(crowd, patch)) || Is_Blocked(blocked, patch, now)) {
					continue;
				}
				long long const age = (grid.SeenFrame[patch] == INT_MIN) ? (long long)now + 100000 : (long long)now - grid.SeenFrame[patch];
				if (age < STALE_MIN_FRAMES) {
					continue;
				}
				int const crowding = (patch < (int)crowd.size()) ? crowd[patch] : 0;
				long long const cost = Distance(Center(grid.X(patch)) - x, Center(grid.Y(patch)) - y) + (long long)SPREAD_COST * crowding - age / STALE_FRAMES_PER_CELL;
				if (cost < best_cost) {
					best_cost = cost;
					best = patch;
				}
			}
			if (best >= 0) {
				return(best);
			}
		}
		return(-1);
	}


	struct Point
	{
		int X;
		int Y;
	};


	/// <summary>
	/// The next stop of the map tour for a scout at (x, y). A scout not yet on the tour (current -1)
	/// starts at the nearest stop no other scout is heading for; one on it goes on to the following
	/// stop, stepping over stops other scouts are heading for while a free one remains. Returns -1
	/// only for an empty tour.
	/// </summary>
	inline int Tour_Pick(std::vector<Point> const & stops, int x, int y, int current, std::vector<int> const & taken)
	{
		int const count = (int)stops.size();
		if (count == 0) {
			return(-1);
		}
		auto is_taken = [&taken](int stop) {return(std::find(taken.begin(), taken.end(), stop) != taken.end());};
		if (current < 0 || current >= count) {
			int best = -1;
			int best_free = -1;
			int best_cost = INT_MAX;
			int best_free_cost = INT_MAX;
			for (int stop = 0; stop < count; stop++) {
				int const cost = Distance(stops[stop].X - x, stops[stop].Y - y);
				if (cost < best_cost) {
					best_cost = cost;
					best = stop;
				}
				if (!is_taken(stop) && cost < best_free_cost) {
					best_free_cost = cost;
					best_free = stop;
				}
			}
			return(best_free >= 0 ? best_free : best);
		}
		for (int step = 1; step <= count; step++) {
			int const stop = (current + step) % count;
			if (!is_taken(stop) && stop != current) {
				return(stop);
			}
		}
		return((current + 1) % count);
	}


	/// <summary>
	/// Progress toward a goal. Begin when a leg is sent; Is_Stuck then says whether the scout has
	/// failed to come PROGRESS_CELLS closer than its best for STUCK_FRAMES.
	/// </summary>
	struct Progress
	{
		int Best = INT_MAX;
		int Since = 0;

		void Begin(int distance, int now)
		{
			Best = distance;
			Since = now;
		}

		bool Is_Stuck(int distance, int now)
		{
			if (distance + PROGRESS_CELLS <= Best || now < Since) {
				Best = distance;
				Since = now;
			}
			return(now - Since >= STUCK_FRAMES);
		}
	};


	/// <summary>
	/// The player's allowance of scout orders: ORDER_BURST in hand at most, one more every
	/// ORDER_FRAMES game frames. A clock that runs backwards (a new match) starts it full.
	/// </summary>
	struct Pacer
	{
		int Tokens = ORDER_BURST;
		int Frame = 0;

		void Refill(int now)
		{
			if (now < Frame) {
				Tokens = ORDER_BURST;
				Frame = now;
				return;
			}
			int const gained = (now - Frame) / ORDER_FRAMES;
			if (gained > 0) {
				Tokens = std::min(ORDER_BURST, Tokens + gained);
				Frame += gained * ORDER_FRAMES;
			}
			if (Tokens == ORDER_BURST) {
				Frame = now;
			}
		}

		bool Take(void)
		{
			if (Tokens <= 0) {
				return(false);
			}
			Tokens--;
			return(true);
		}
	};


	// May a scout last sent a leg at frame last (-1 for never) be sent another at frame now?
	inline bool Reaim_Due(int last, int now)
	{
		return(last < 0 || now < last || now - last >= REAIM_FRAMES);
	}
}
