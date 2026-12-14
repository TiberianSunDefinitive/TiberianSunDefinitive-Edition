/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <vector>

class AITriggerTypeClass;
class FootClass;
class HouseClass;
class TeamClass;
class TechnoClass;

namespace AIArmy
{
	struct Army;
}

/*
 * The engine side of stage 6, learning within a match (rules in ailearn.h): keeps each "new" computer house's LERN record
 * of the memory block, which goes into the frame check. Simulation code: whole numbers, no random numbers, game state
 * only, every input a simulation event (a kill credited, a hit on its base, a wave sent). A classic house never changes
 * here. The hooks below are called by stages 2, 3 and 4 (aidefend.cpp, aiattackctl.cpp, aiarmyctl.cpp), by the scout's
 * sensor code (aiscoutctl.cpp) and by the base planner (HouseClass::AI_Build_Defense).
 */
namespace AILearnControl
{
	/// Does stage 6 run for the house: AIFix::New_Learn and a memory slot?
	bool Runs(HouseClass const * house);

	/// Every frame for every house, after the army's step: every 15 frames (staggered) the adaptations, the defenders'
	/// side, a tower toward it, the sensor at home.
	void House_AI(HouseClass * house);

	/// victim is recorded as killed by source (AIAttackControl::Note_Kill): a "new" house notes what killed its units.
	void Note_Kill(TechnoClass const * victim, TechnoClass const * source);

	/// A team pick of a "new" house is about to add the triggers that can be drawn (indices in AITriggerTypes, ascending;
	/// TeamTypeClass's AI team pick, before any weight is added): sets each one's evidence factor for this draw so that the
	/// weight of each group (attack, defence) stays as it was (AILearn::Draw_Factors).
	void Draw_Prepare(HouseClass const * house, std::vector<int> const & drawable);

	/// A "new" house's weight of a trigger in its draw: own (stage 3's weight: the data value and the result offset) plus
	/// the data value times (the factor of this draw - 100). own unchanged for any other house, no evidence, or a trigger
	/// not in the draw last prepared.
	int Weight(HouseClass const * house, AITriggerTypeClass * trigger, int index, int own);

	/// The team pick drew trigger (index in AITriggerTypes, -1 none): a LEARNPICK line when learning moved its weight.
	void Pick_Made(HouseClass const * house, int trigger);

	/// An attack team left without an army (AIAttackControl::Team_Sent where stage 4 does not run): a wave for the fading.
	void Wave_Sent(HouseClass const * house);

	/// The house's base defence opened an incident (an attack on its base): the attack's time, and an event for the fading.
	void Base_Attack(HouseClass const * house);

	/// An attacker new to the incident hit the house's base: the side it came from and its worth.
	void Base_Attacker(HouseClass const * house, TechnoClass const * enemy);

	/// The army leaves home with target (x,y) (aiarmyctl.cpp Leave_Home, before its staging points): the less guarded spot
	/// of that base, if one was seen. Moves (x,y).
	void Weak_Target(HouseClass const * house, int & x, int & y);

	/// The army left home, its staging points set: a wave for the fading, and the way through another crossing when the
	/// one it took twice was lost (the staging points then lie at that crossing first).
	void Army_Left(HouseClass const * house, AIArmy::Army & army);

	/// Frames more the army at home should wait before it leaves (around an expected attack on its base; for want of
	/// another crossing). 0 for none.
	int Home_Wait(HouseClass const * house, AIArmy::Army const & army);

	/// The army's step on the march (aiarmyctl.cpp Update), with its ground units: which crossing it takes.
	void Army_Step(HouseClass const * house, AIArmy::Army const & army, FootClass * const * members, int count);

	/// The army reached its point on the march (AIArmy::Stage_Due): true when that point was the other crossing; its
	/// staging points are back and it marches on (the caller starts the new point).
	bool Via_Reached(HouseClass const * house, AIArmy::Army & army);

	/// The army ends (its teams go to their scripts) with members ground units: what its crossing achieved.
	void Army_End(HouseClass const * house, AIArmy::Army const & army, int members);

	/// HouseClass::AI_Build_Defense, its weakest quadrant picked: the quadrant (DirType::As_Dir4) of a tower the house
	/// learned to want toward a side when that quadrant is allowed (bit per quadrant the planner may place in), else
	/// quadrant unchanged.
	int Tower_Quadrant(HouseClass * house, int quadrant, int allowed);

	/// The mobile sensor the house wants for home from a factory (AIScoutControl::Build_Request); false for none.
	bool Sensor_Request(HouseClass * house, int & type);

	/// AIScoutControl::Just_Built: true when product is the sensor ordered for home (it is kept back from the teams).
	bool Sensor_Built(HouseClass * house, TechnoClass * product);

	/// The LEARNSUM part of a new house's match summary; "" for any other house.
	void Summary(HouseClass const * house, char * buffer, int size);

	/// The adaptations of the house so far (the score screen's moments), and the line of one of them.
	int Adapt_Count(HouseClass const * house);
	bool Adapt_Text(HouseClass const * house, int index, char * buffer, int size);
}
