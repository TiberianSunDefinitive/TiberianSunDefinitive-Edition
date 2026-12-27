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
 * The gas that mouths of Tiberium growth cough up (gaspuff.h) and that ground vents let off (gasvent.h). HD\Terrain\<theatre>\mouths.txt names
 * the mouths of the ground's pictures and mouths_things.txt those of terrain objects; a theatre without these files and without vents that hurt
 * has none. Presentation only: nothing here is saved, checksummed or read by the simulation, and no random number is drawn.
 */
namespace GasFX
{
	/*
	 * Records the puffs of the frame being drawn. Called once a frame from ShaderFX::Render.
	 */
	void Draw(void);

	/*
	 * Forgets the last map's colonies and reads the theatre's files again at the next frame.
	 */
	void Clear(void);
}
