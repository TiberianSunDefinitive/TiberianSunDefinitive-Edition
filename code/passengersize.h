/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure arithmetic of a transport's hold: the room its passengers take (Size), what it accepts
// (SizeLimit, IsVehicleTransport) and the pip row. Free of engine headers so CTests compile
// standalone. With every Size at one, each answer equals the old head count.
namespace PassengerSize
{
	/// <summary>
	/// Sums the Size of every passenger along a hold's chain.
	/// </summary>
	/// <param name="head">The first passenger, or null for an empty hold.</param>
	/// <param name="next">Returns the passenger after the one given, or null at the end.</param>
	/// <param name="size">Returns the room the passenger given takes.</param>
	template<typename NodeT, typename NextFn, typename SizeFn>
	inline int Total(NodeT const * head, NextFn next, SizeFn size)
	{
		int total = 0;
		for (NodeT const * node = head; node != nullptr; node = next(node)) {
			total += size(node);
		}
		return(total);
	}


	/// <summary>
	/// Whether a hold accepts one more passenger: its kind, then its Size against both the
	/// largest single passenger allowed and the room left.
	/// </summary>
	/// <param name="is_vehicle">The passenger is a vehicle.</param>
	/// <param name="size">The room the passenger takes.</param>
	/// <param name="takes_vehicles">The transport carries vehicles.</param>
	/// <param name="size_limit">The largest single passenger the transport carries.</param>
	/// <param name="used">The room already taken in the hold.</param>
	/// <param name="capacity">The room the hold has in all.</param>
	inline bool Fits(bool is_vehicle, int size, bool takes_vehicles, int size_limit, int used, int capacity)
	{
		if (is_vehicle && !takes_vehicles) {
			return(false);
		}
		return(size <= size_limit && used + size <= capacity);
	}


	/// <summary>
	/// Whether a hold has no room left. A hold filled directly, as a delivery fills it, may
	/// carry more than its capacity, so this is never a test for equality.
	/// </summary>
	inline bool Hold_Full(int used, int capacity)
	{
		return(used >= capacity);
	}


	/// <summary>
	/// Counts one pip against the passenger being drawn. A passenger claims as many pips as it
	/// claims hold space, and at least one.
	/// </summary>
	/// <param name="remaining">The pips this passenger has yet to claim; one is taken off.</param>
	/// <returns>bool; Has the passenger claimed all its pips, so that the next one is due?</returns>
	inline bool Pip_Done(int & remaining)
	{
		remaining--;
		return(remaining <= 0);
	}
}
