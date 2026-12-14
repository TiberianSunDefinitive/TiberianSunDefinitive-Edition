/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Walkers, creatures and infantry never carry tail lamps, whatever the lamp table says.

#include "unitlamps.h"
#include "vehiclelights_data.h"

#include <cstdio>
#include <cstring>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}


int main()
{
	// table_no_tail, infantry, legged_locomotor, sprite_art, non_vehicle[, hover_locomotor]
	Check(UnitLamps::Has_Taillights(false, false, false, false, false), "a tracked voxel hull has tail lamps");
	Check(!UnitLamps::Has_Taillights(true, false, false, false, false), "a hull the table rules out has none");
	Check(!UnitLamps::Has_Taillights(false, false, true, false, false), "a Mech locomotor walker has none (Titan, Mammoth Mk. II)");
	Check(!UnitLamps::Has_Taillights(false, false, true, true, false), "a sprite walker has none (Wolverine, Juggernaut)");
	Check(!UnitLamps::Has_Taillights(false, false, false, true, true), "the Reaper has none without its table entry (Drive, sprite)");
	Check(!UnitLamps::Has_Taillights(false, false, false, false, true), "a NonVehicle unit has none");
	Check(!UnitLamps::Has_Taillights(false, false, false, true, false), "a sprite creature has none (visceroid)");
	Check(!UnitLamps::Has_Taillights(false, true, false, false, false), "infantry has none");
	Check(!UnitLamps::Has_Taillights(false, true, true, false, false), "jumpjet infantry has none");
	Check(!UnitLamps::Has_Taillights(false, false, false, false, false, true), "a Hover locomotor hull has none (Hover MLRS, limpet)");
	Check(UnitLamps::Has_Taillights(false, false, false, false, false, false), "a wheeled or tracked hull keeps them");

	// digger, underground layer, height above ground, surfacing
	Check(UnitLamps::On_Surface(false, false, 0, false), "a vehicle on the ground shows its lamps");
	Check(UnitLamps::On_Surface(false, false, -12, false), "a non-digger a little below its cell height still does");
	Check(UnitLamps::On_Surface(true, false, 0, false), "a digger at rest on the surface shows its lamps");
	Check(!UnitLamps::On_Surface(true, false, -10, false), "a digger sinking into the ground shows none");
	Check(!UnitLamps::On_Surface(true, true, -256, false), "a digger travelling underground shows none");
	Check(!UnitLamps::On_Surface(true, false, -120, true), "a digger rising below the breach shows none");
	Check(!UnitLamps::On_Surface(true, false, UnitLamps::BREACH_HEIGHT, true), "a digger at the breach height still shows none");
	Check(UnitLamps::On_Surface(true, false, UnitLamps::BREACH_HEIGHT + 1, true), "a digger past the breach shows its lamps");
	Check(UnitLamps::On_Surface(true, false, 0, true), "a digger levelling out on the surface shows its lamps");
	Check(!UnitLamps::On_Surface(false, true, -256, false), "anything in the underground layer shows none");

	// The lamp table itself rules out tail lamps for the Cyborg Reaper and every walker (a second, independent gate).
	char const * const walkers[] = { "REAPER", "MMCH", "SMECH", "JUGG", "HMEC", "DEFENDER" };
	for (char const * name : walkers) {
		bool found = false;
		bool no_tail = false;
		for (VehicleLightDef const & def : VehicleLightDefs) {
			if (std::strcmp(def.Name, name) == 0) {
				found = true;
				no_tail = (def.Flags & VLF_NO_TAIL) != 0;
			}
		}
		char what[96];
		std::snprintf(what, sizeof(what), "the lamp table gives %s no tail lamps", name);
		Check(found && no_tail, what);
	}

	std::printf("%s\n", Failures == 0 ? "all checks passed" : "CHECKS FAILED");
	return(Failures == 0 ? 0 : 1);
}
