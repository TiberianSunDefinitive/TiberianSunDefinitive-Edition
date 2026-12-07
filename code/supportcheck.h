/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Why a support power refuses a target before it is paid for, and what it gives back when a paid call still
// fails on the way (super.cpp). Pure: nothing here reads or writes game state.
namespace SupportCheck
{
	enum Refusal
	{
		REFUSE_NONE = 0,
		REFUSE_OUTSIDE,			// The aim point is outside the play area.
		REFUSE_SHROUD,			// Unexplored ground, for a power that may not be aimed there (cursor only).
		REFUSE_NO_TARGET,		// An air raid with no enemy structure in its area.
		REFUSE_NO_LANDING,		// A drop with no cell near the aim where the transport can set down and unload.
		REFUSE_NO_GROUND,		// A seeding run with no cell in its area that can take Tiberium.
		REFUSE_NO_SURFACE,		// A tunnelling drop with no flat, open ground near the aim to surface on.
		REFUSE_COUNT
	};

	// The few words the cursor's message shows.
	constexpr char const * Reason(int refusal)
	{
		switch (refusal) {
			case REFUSE_OUTSIDE:	return("Outside the battlefield");
			case REFUSE_SHROUD:		return("Unexplored ground");
			case REFUSE_NO_TARGET:	return("No enemy structure in the area");
			case REFUSE_NO_LANDING:	return("No landing zone");
			case REFUSE_NO_GROUND:	return("No ground that can take Tiberium");
			case REFUSE_NO_SURFACE:	return("No open ground to surface on");
			default:				return("");
		}
	}

	// What one craft of a call gives back when it leaves without delivering anything: an equal share of the price,
	// so a call none of whose craft delivered is refunded in full. The share of a single craft is the whole price.
	constexpr int Craft_Refund(int cost, int craft)
	{
		if (cost <= 0) {
			return(0);
		}
		if (craft <= 1) {
			return(cost);
		}
		return(cost / craft);
	}

	// What a transport gives back when it leaves with passengers still aboard: their share of the price, the whole
	// price when none got out. A power whose payload list is empty gives back nothing.
	constexpr int Cargo_Refund(int cost, int aboard, int carried)
	{
		if (cost <= 0 || aboard <= 0 || carried <= 0) {
			return(0);
		}
		if (aboard >= carried) {
			return(cost);
		}
		return(static_cast<int>((static_cast<long long>(cost) * aboard) / carried));
	}

	// Did a strike craft deliver? It has spent ammunition, or a shot is fired and its round not yet counted. A craft
	// without an ammunition count cannot tell, so it counts as delivered and gives nothing back.
	constexpr bool Craft_Delivered(int ammo, int max_ammo, bool spend_pending)
	{
		return(spend_pending || max_ammo <= 0 || ammo < max_ammo);
	}

	// The charge a failed share of a call gives back: the frames still to wait, less that share of the full
	// recharge time, never below zero. A whole call that failed (parts >= of) leaves nothing to wait.
	constexpr int Charge_Left(int remaining, int recharge, int parts, int of)
	{
		if (parts <= 0 || of <= 0 || remaining <= 0) {
			return(remaining > 0 ? remaining : 0);
		}
		if (parts >= of) {
			return(0);
		}
		long long const back = (static_cast<long long>(recharge > 0 ? recharge : 0) * parts) / of;
		long long const left = static_cast<long long>(remaining) - back;
		return(left > 0 ? static_cast<int>(left) : 0);
	}

	// The cells a landed transport needs next to it to unload: one for each vehicle and one for every five
	// infantry (a cell holds five), at least one.
	constexpr int Room_Needed(int vehicles, int infantry)
	{
		int const need = (vehicles > 0 ? vehicles : 0) + (infantry > 0 ? (infantry + 4) / 5 : 0);
		return(need > 0 ? need : 1);
	}

	// What a landing cell is, as the drop's checks see it.
	struct LandingFacts
	{
		bool Inside = false;		// In the play area (not the hidden border past the map's edge).
		bool Occupied = false;		// A unit, structure or wall stands there.
		bool Clear = false;			// A tracked vehicle can stand there: not water, cliff face or rock.
		bool Bridge = false;		// A bridge spans the cell: the deck and the ground under it are both a level.
		bool Burrow = false;		// A tunnelling unit can surface there: flat, its tile allows it, no tree.
	};

	// May a transport set down on the cell? A tunnelling one also needs ground it can surface through.
	constexpr bool Landing_Ok(LandingFacts const & facts, bool tunnelling)
	{
		return(facts.Inside && !facts.Occupied && facts.Clear && !facts.Bridge && (!tunnelling || facts.Burrow));
	}

	// The cell nearest (x, y) out to max_radius, ring by ring and in rows within a ring, that accept(x, y)
	// takes. The order is the simulation's, so every machine picks the same cell.
	template<typename Accept>
	bool Find_Landing(int x, int y, int max_radius, Accept accept, int & found_x, int & found_y)
	{
		for (int radius = 0; radius <= max_radius; radius++) {
			for (int dy = -radius; dy <= radius; dy++) {
				for (int dx = -radius; dx <= radius; dx++) {
					int const ax = dx < 0 ? -dx : dx;
					int const ay = dy < 0 ? -dy : dy;
					if ((ax > ay ? ax : ay) != radius) continue;
					if (accept(x + dx, y + dy)) {
						found_x = x + dx;
						found_y = y + dy;
						return(true);
					}
				}
			}
		}
		return(false);
	}

	// Counts the cells around (x, y), not (x, y) itself, that open(x, y) takes and that join it through such
	// cells: the room passengers have to step out into. Stops once it has found `needed`, or after 64 cells
	// were looked at, so a cursor can ask every frame. open() is asked about each cell once at most.
	template<typename Open>
	int Room_Around(int x, int y, int needed, Open open)
	{
		int const LIMIT = 64;
		int seen_x[LIMIT];			// Every cell asked about, open or not, so none is asked twice.
		int seen_y[LIMIT];
		int walk_x[LIMIT];			// The open cells, in the order they were found; the walk goes on from them.
		int walk_y[LIMIT];
		int seen = 0;
		int walk = 0;
		int head = 0;
		seen_x[seen] = x;
		seen_y[seen] = y;
		seen++;
		walk_x[walk] = x;
		walk_y[walk] = y;
		walk++;
		int room = 0;
		while (head < walk && room < needed && seen < LIMIT) {
			int const cx = walk_x[head];
			int const cy = walk_y[head];
			head++;
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					if (room >= needed || seen >= LIMIT || (dx == 0 && dy == 0)) continue;
					int const nx = cx + dx;
					int const ny = cy + dy;
					bool known = false;
					for (int at = 0; at < seen && !known; at++) {
						known = seen_x[at] == nx && seen_y[at] == ny;
					}
					if (known) continue;
					seen_x[seen] = nx;
					seen_y[seen] = ny;
					seen++;
					if (open(nx, ny)) {
						walk_x[walk] = nx;
						walk_y[walk] = ny;
						walk++;
						room++;
					}
				}
			}
		}
		return(room);
	}

	// Returns true when an AI-controlled Firestorm CABAL house should not be granted or fire
	// subterranean reinforcement support powers (its NARADR acts as RadarScan only). Human
	// players (e.g. if they capture CABAL's NARADR) and genuine Nod houses are unaffected.
	constexpr bool Forbids_Subterranean_Support(bool is_human, char const * house_ini, bool is_support_power, bool is_support_drop, bool is_aircraft_transport)
	{
		if (is_human || house_ini == nullptr || !is_support_power || !is_support_drop || is_aircraft_transport) {
			return(false);
		}
		return(
			(house_ini[0] == 'C' || house_ini[0] == 'c') &&
			(house_ini[1] == 'A' || house_ini[1] == 'a') &&
			(house_ini[2] == 'B' || house_ini[2] == 'b') &&
			(house_ini[3] == 'A' || house_ini[3] == 'a') &&
			(house_ini[4] == 'L' || house_ini[4] == 'l'));
	}
}
