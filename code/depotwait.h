/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "harvwait.h"

// The waiting line at a service depot (repair bay), kept free of game state so it can be tested. It places
// waiting vehicles with the harvester planner (harvwait.h) and orders them by integers only.
namespace DepotWait
{
	// Describes a depot to the planner. The pad is the cell a vehicle drives onto; the ring of cells touching the
	// footprint is kept clear, so the way onto the pad and the exit cells stay open.
	inline HarvWait::Request Make_Request(HarvWait::Rect footprint, HarvWait::Point pad, HarvWait::Point mouth, HarvWait::Point self)
	{
		HarvWait::Request req;
		req.Footprint = footprint;
		req.Pad = pad;
		req.Mouth = mouth;
		req.Keep[0] = HarvWait::Rect{footprint.X - 1, footprint.Y - 1, footprint.W + 2, 1};
		req.Keep[1] = HarvWait::Rect{footprint.X - 1, footprint.Y + footprint.H, footprint.W + 2, 1};
		req.Keep[2] = HarvWait::Rect{footprint.X - 1, footprint.Y, 1, footprint.H};
		req.Keep[3] = HarvWait::Rect{footprint.X + footprint.W, footprint.Y, 1, footprint.H};
		req.KeepCount = 4;
		req.Self = self;
		return(req);
	}


	// Does the vehicle (game frame it was sent to the busy depot, distance to the depot in leptons, unit ID) go
	// before the other in the line? The line is served in the order vehicles were sent; vehicles sent on the same
	// frame go nearest first, then by the lower ID.
	constexpr bool Ahead(int joined, int distance, int id, int other_joined, int other_distance, int other_id)
	{
		if (joined != other_joined) {
			return(joined < other_joined);
		}
		return(distance < other_distance || (distance == other_distance && id < other_id));
	}
}
