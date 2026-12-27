/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "theater.hh"

#include <functional>
#include <string>


class AnimTypeClass;
class BuildingTypeClass;
class ObjectTypeClass;
class ShapeSet;


/*
 * Pictures that only the HD artwork has ([Video] HdArtwork): files with names the 1999 game never asks for, so that
 * nothing changes while the option is off. Presentation only: nothing here is saved, checksummed or read by the simulation.
 */
namespace HdPictures
{
	/*
	 * A picture file, read the first time it is wanted and kept for the session. It is never freed: pointer-keyed caches
	 * (lamps, materials, true-colour twins) may still hold its address. Kept by file name, because the types are made again
	 * for every scenario. fits(shape, bytes) tells whether it is one that can be used; null when it is not or is missing.
	 */
	ShapeSet const * Kept(std::string const & file, std::function<bool(ShapeSet const *, size_t)> const & fits);

	// The same for a picture that only the HD artwork has: null without a true-colour twin.
	ShapeSet const * Kept_Hd(std::string const & file, int width, int height, int count);

	// A type's file name for a theater, as the game makes it.
	std::string Theater_File(ObjectTypeClass const & type, std::string const & name, TheaterType theater);

	// Kept_Hd for a theater. The temperate picture stands in for a missing one in any theater but snow.
	ShapeSet const * Kept_For_Theater(ObjectTypeClass const & type, std::string const & name, TheaterType theater, int width, int height, int count);

	// Whether a picture came from Kept_Hd: it must not be drawn while the HD artwork is not shown.
	bool Is_Hd_Only(ShapeSet const * shape);

	// Draws a structure's body and build-up with their 1999 art from now on, because a file they belong with is missing.
	void Refuse_Structure(BuildingTypeClass const & type, TheaterType theater);

	// What an animation is drawn with: the picture, its frame, and the frames its loop runs over.
	struct Shown
	{
		ShapeSet const * Shape = nullptr;
		int Frame = 0;
		int First = 0;
		int Last = 0;
	};

	// Puts the HD picture in for the 1999 one of an animation on the structure with this ID. moving: its loop runs.
	bool Replace(AnimTypeClass const & type, int id, bool moving, Shown & shown);

	// The depth offset a structure's body picture is drawn with (NormalZAdjust and what its HD picture needs).
	int Body_ZAdjust(BuildingTypeClass const & type, ShapeSet const * body);

	// Forgets what was looked up for the types of a scenario; the pictures stay.
	void Clear(void);
}
