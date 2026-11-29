/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class BuildingClass;
class FootClass;
class TechnoClass;
class Coord;
class BulletTypeClass;

/// <summary>
/// Definitive rules answers to attacks ([General] DefenceResponse, ArtilleryDucking). Simulation
/// code: reads synced state only, draws no random numbers and walks the object arrays in order.
/// </summary>
namespace DefenceResponse
{
	/// Sends a human player's idle armed units near both the structure and the attacker against
	/// the attacker. Their own and their allies' structures count; computer houses keep
	/// TechnoClass::Base_Is_Attacked. Does nothing while the rule is off.
	void Structure_Attacked(BuildingClass * building, TechnoClass * enemy);

	/// Runs a responder's guard-area pass (FootClass::DefencePost set). Returns the delay to the
	/// next pass, or 0 once the response is over and the normal guard-area logic should run.
	int Responder_AI(FootClass * foot);

	/// Infantry near an artillery shell's impact take cover. Artillery here is an arcing projectile
	/// fired by anything but infantry. Does nothing while ArtilleryDucking is 0.
	void Shell_Landed(Coord const & coord, BulletTypeClass const * btype, TechnoClass const * firer);
}
