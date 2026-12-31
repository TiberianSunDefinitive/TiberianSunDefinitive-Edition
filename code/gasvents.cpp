/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "gasvents.h"

#include "_rules.h"
#include "ccini.h"
#include "cheats.h"
#include "dbgprint.h"
#include "globals.h"
#include "infantry.h"
#include "infatype.h"
#include "rules.h"
#include "savestream.h"
#include "stimer.h"
#include "terrain.h"
#include "viewdiag.h"
#include "warhead.h"

#include <algorithm>


namespace
{
	static_assert(GasVent::FRAMES_PER_SECOND == TICKS_PER_SECOND);

	GasVent::Settings _Theater;		// What the theatre's control file says,
	GasVent::Settings _Match;		// and what counts in this match.


	GasVent::Settings Read(CCINIClass const & ini, GasVent::Settings s)
	{
		char const * const SECTION = "GasVents";
		s.Damage = ini.Get_Int(SECTION, "Damage", s.Damage);
		s.Rate = ini.Get_Int(SECTION, "Rate", s.Rate);
		s.Reach = static_cast<int>(std::clamp(ini.Get_Float(SECTION, "Reach", s.Reach / double(CELL_LEPTON)), 0.0, 100.0) * CELL_LEPTON + 0.5);
		s.Floor = ini.Get_Int(SECTION, "Floor", s.Floor);
		return(GasVent::Sanitize(s));
	}


	GasVent::Breather Breather_Of(InfantryClass const & soldier)
	{
		GasVent::Breather who;
		who.IsInfantry = true;
		who.IsCyborg = soldier.Class->IsCyborg;
		who.IsTiberiumSafe = !soldier.Is_Hurt_By_Tiberium();
		who.IsAnimal = soldier.Class->HabitatTerms.IsLocked || soldier.Class->WildTraits.Behavior != WildRules::BEHAVIOR_NONE;
		return(who);
	}
}


void GasVents::Read_Theater(CCINIClass const & ini)
{
	_Theater = Read(ini, GasVent::Settings());
	_Match = _Theater;
}


void GasVents::Clear(void)
{
	_Match = _Theater;
}


void GasVents::Read_Map(CCINIClass const & ini)
{
	_Match = Read(ini, _Match);
	if (_Match.Damage > 0) {
		DebugString("[GASVENTS] a puff every %d seconds takes %d strength a second within %d leptons, down to %d percent\n", _Match.Rate, _Match.Damage, _Match.Reach, _Match.Floor);
	}
}


void GasVents::Serialize(SaveStreamClass & stream)
{
	stream.Serialize(_Match.Damage);
	stream.Serialize(_Match.Rate);
	stream.Serialize(_Match.Reach);
	stream.Serialize(_Match.Floor);
	if (stream.Is_Loading()) {
		_Match = GasVent::Sanitize(_Match);
	}
}


GasVent::Settings const & GasVents::Settings(void)
{
	return(_Match);
}


void GasVents::AI(TerrainClass const & vent)
{
	if (_Match.Damage <= 0) {
		return;
	}
	Coord const at = vent.Get_Coord();
	Cell const cell = at.As_Cell();
	if (!GasVent::Is_Hit(GasVent::Since_Puff(Frame, cell.X, cell.Y, _Match.Rate))) {
		return;
	}
	// A hit can set off a trigger of the map, and that can remove anybody.
	for (int index = Infantry.Count() - 1; index >= 0; index = std::min(index, Infantry.Count()) - 1) {
		InfantryClass * const soldier = Infantry[index];
		if (!soldier->IsActive || soldier->IsInLimbo || soldier->Strength <= 0 || !GasVent::Is_Hurt(Breather_Of(*soldier)) || Cheats::Spares(soldier)) {
			continue;
		}
		Coord const where = soldier->Get_Coord();
		if (!GasVent::Is_In_Reach(where.X - at.X, where.Y - at.Y, where.Z - at.Z, _Match.Reach)) {
			continue;
		}
		int damage = GasVent::Loss(soldier->Strength, soldier->Class->MaxStrength, _Match);
		if (damage > 0) {
			if (Viewdiag_Gas_Log()) {
				DebugString("[GASVENTS] frame %d, vent %d:%d takes %d of the %d of %s %d\n", Frame, cell.X, cell.Y, damage, soldier->Strength, soldier->Class->Name(), soldier->ID);
			}
			// Like the Tiberium a soldier walks through: nobody did it, so there is no kill to credit, nobody to answer and no call for help.
			soldier->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true);
		}
	}
}
