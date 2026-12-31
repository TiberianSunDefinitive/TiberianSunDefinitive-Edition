/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "point.h"
#include "rect.h"
#include "theater.hh"

#include <functional>
#include <string>
#include <vector>


class AnimTypeClass;
class BuildingTypeClass;
class ObjectTypeClass;
class ShapeSet;
class TerrainClass;


/*
 * Pictures that only the HD artwork has: files with names the stock game never asks for, each paired with a
 * true-colour twin. Presentation only: nothing here is saved, checksummed or read by the simulation.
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

	// Whether a picture came from Kept_Hd (has an HD-only true-colour twin).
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

	// Has the true-colour art of what stands on the map and of what comes up in play read in the background. For the end of a map's loading:
	// what is not read when it is first drawn shows its 1999 frame until it is.
	void Read_Ahead(void);
	// The same for the structures on the map that have no model, and for the build-ups of what is in production or can unfold. For
	// after the models are read.
	void Read_Structures(void);
	// The build-up of a structure that may be wanted soon.
	void Read_Buildup(BuildingTypeClass const & type);
	// Requests body frames of a 3D-covered plant on the background threads (burning flames, crumbling) so drawing does not stall.
	void Prepare_Plant_Body(TerrainClass const & terrain);

	// The images of the structures without a model, animations, growth, overlays and smudges within a part of the map, with their places, in
	// pixels from the drawn view's corner, and the frame that is drawn, -1 for all frames, -2 for shadow frames only, or -3 for 1x only.
	void For_Each_Near(Rect const & part, std::function<void(ShapeSet const *, int, Point2D const &)> const & each);

	// In-play look-ahead for sign sheets within two screens of the view (same distance order as models).
	void Look_Ahead_Signs(double clock_sec);

	// Centre and size of the shown part of the view in 1x world pixels (for detecting view jumps).
	bool Shown_View_Center(int & cx, int & cy, int & view_w, int & view_h);

	// Forgets what was looked up for the types of a scenario; the pictures stay.
	void Clear(void);
}
