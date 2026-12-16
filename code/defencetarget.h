/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/// <summary>
/// How a structure's own scan of its weapon range chooses a target outside the campaign, for a human's and a
/// computer's structures alike. Units, aircraft and armed structures (a deployed vehicle counts as one) form the first
/// group and are compared by the threat score. Every other structure is a spare target: it is taken only when the scan
/// found nothing of the first group, and dropped for a first-group target a later scan finds.
/// </summary>
namespace DefenceTarget
{
	constexpr bool Is_First_Group(bool structure, bool armed, bool deployed_vehicle)
	{
		return(!structure || armed || deployed_vehicle);
	}


	/// May the scan take a target of this kind at all, as far as its owner's knowledge goes? A structure must have been
	/// seen (seen: explored ground for a human, what the house knows for a computer); anything else in range may be taken,
	/// a deployed vehicle included, so structure is false for one.
	constexpr bool May_Take(bool structure, bool seen)
	{
		return(!structure || seen);
	}


	/// The best spare target of a scan, kept apart from the first group so that it never takes part in that comparison.
	template<typename T>
	struct Spare
	{
		T const * Object = nullptr;
		int Value = -1;

		// The scan's own rule: a higher score replaces, and the score is recorded only when the scan keeps the best.
		void Offer(T const * object, int value, bool keep_best)
		{
			if (Value < value) {
				Object = object;
				if (keep_best) {
					Value = value;
				}
			}
		}
	};


	template<typename T>
	constexpr T const * Choose(T const * first, Spare<T> const & spare)
	{
		return(first != nullptr ? first : spare.Object);
	}


	/// Does a structure busy with this target look for a better one at all? A human's order is never looked past.
	constexpr bool Looks_Again(bool first_group, bool ordered)
	{
		return(!first_group && !ordered);
	}


	/// Is this one of the frames it looks on? The attack mission runs every frame or every second one, so the look takes
	/// two frames of each period; id spreads the structures over it.
	constexpr bool Look_Due(int frame, int id, int period)
	{
		return(period <= 2 || (unsigned)(frame + id) % (unsigned)period < 2);
	}
}
