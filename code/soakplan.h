/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * When a soak run's event injector acts, and which of its orders it gives. The numbers come from
 * a private generator seeded per machine, never from the scenario generator, so injecting orders
 * cannot change what the simulation draws. What the orders do travels through the ordinary event
 * queue and is replayed on every machine.
 */

class SoakPlan {
public:
	/// A zero interval turns the injector off.
	void Configure(int every_frames, unsigned int seed, int house)
	{
		Every = every_frames > 0 ? every_frames : 0;
		State = seed * 2654435761u + static_cast<unsigned int>(house + 1) * 40503u + 1u;
		if (State == 0) {
			State = 0x9E3779B9u;
		}
		NextFrame = Every;
	}

	bool Enabled(void) const {return(Every > 0);}

	/// True once when the frame reaches the next scheduled one, which is then moved on by the interval
	/// plus up to a quarter of it, so two machines do not act on the same frames.
	bool Due(int frame)
	{
		if (Every <= 0 || frame < NextFrame) {
			return(false);
		}
		NextFrame = frame + Every + static_cast<int>(Next() % static_cast<unsigned int>(Every / 4 + 1));
		return(true);
	}

	unsigned int Next(void)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return(State);
	}

	/// Picks the order to give: 0 a move, 1 a scatter, 2 a stop. Mostly moves.
	int Pick_Order(void)
	{
		unsigned int const roll = Next() % 20u;
		return(roll < 14 ? 0 : (roll < 17 ? 1 : 2));
	}

private:
	int Every = 0;
	int NextFrame = 0;
	unsigned int State = 1;
};
