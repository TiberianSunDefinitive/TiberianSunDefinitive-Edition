/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class ObjectClass;
class TechnoClass;


/*
 * The light of the animals: those with Habitat= (WildGlow= and the keys beside it in their art) and the original
 * Floater, Fiend and visceroids. For drawing only: nothing here is saved, synchronized or read by the simulation.
 */
namespace WildLight {

struct Glow
{
	float Rgb[3] = { 0.0f, 0.0f, 0.0f };	// 0 .. 1; black: no colour of its own.
	float Power = 0.0f;						// Strength of its light on the ground in full darkness.
	float Reach = 0.0f;						// Of that light, in cells.
	float Darkness = 0.0f;					// 0 .. 1, what the glow answers to now.
	float Factor = 1.0f;					// On the emissive plane and the light on the ground.
};


/// Is this one of the original creatures: a Tiberium Floater, a Tiberium Fiend or a visceroid?
bool Is_Original(TechnoClass const & techno);

/// The glow of an animal now. False for anything else.
bool Glow_Of(TechnoClass const & techno, Glow & glow);

/// Between these two, the world's true-colour pictures drawn are this animal's and shine by its glow.
void Begin_Body(TechnoClass const & techno);
void End_Body(void);

}
