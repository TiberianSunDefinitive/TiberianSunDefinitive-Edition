/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "hdpictures.h"
#include "signinterference.h"

class AnimClass;
class AnimTypeClass;
class BuildingClass;

/*
 * Which picture a building's sign, screen or lit board shows at this moment. The animation itself (anim.cpp), the light it throws
 * (tactical.cpp) and the model whose wall it is painted on (building3d.cpp) all ask here, so they always agree. Presentation only.
 */
namespace SignPicture
{
	// A neon sign, a screen or a station's lit board, which shines as a surface.
	bool Is_Panel(AnimTypeClass const & type);

	// What a building's animation is drawn with. play is Active for a sign that runs on the clock of the picture.
	HdPictures::Shown Shown_Now(AnimClass const & anim, BuildingClass const * owner, SignInterference::Playback & play);

	// The unrest of a sign: the sputter of a storm or an EMP, or the slight life of a calm night. False when it is still.
	bool Unrest(AnimClass const & anim, BuildingClass const * owner, float & mode, float & packed, float & seed);
}
