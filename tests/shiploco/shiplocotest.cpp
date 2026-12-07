/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "ilocos.h"
#include "shiploco_rules.h"

#include <cstdio>
#include <cstring>
#include <vector>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

bool Guid_Equals(GUID const & a, GUID const & b)
{
	return(std::memcmp(&a, &b, sizeof(GUID)) == 0);
}

} // namespace


int main()
{
	// 1. CLSID_ShipLocomotion matches {2BEA74E1-7CCA-11D3-BE14-00104B62A16C}.
	GUID const expected_ship_clsid = {0x2BEA74E1, 0x7CCA, 0x11D3, {0xBE, 0x14, 0x00, 0x10, 0x4B, 0x62, 0xA1, 0x6C}};
	Check(Guid_Equals(CLSID_ShipLocomotion, expected_ship_clsid), "CLSID_ShipLocomotion matches standard RA2/TS naval GUID");
	Check(!Guid_Equals(CLSID_ShipLocomotion, CLSID_HoverLocomotion)
		&& !Guid_Equals(CLSID_ShipLocomotion, CLSID_DriveLocomotion)
		&& !Guid_Equals(CLSID_ShipLocomotion, CLSID_LeapLocomotion),
		"CLSID_ShipLocomotion is distinct from hover, drive, and leap CLSIDs");

	// 2. MZONE_WATER enum, bitmask, and water-only passability row rules.
	Check(MZONE_WATER == 10 && MZONE_COUNT == 11, "MZONE_WATER is index 10 and MZONE_COUNT is 11");
	Check(MZONEF_WATER == (1 << 10)
		&& (MZONEF_ALL & MZONEF_WATER) == MZONEF_WATER
		&& (MZONEF_ALL & MZONEF_AMPHIBIOUS) == MZONEF_AMPHIBIOUS,
		"MZONEF_ALL includes MZONEF_WATER and MZONEF_AMPHIBIOUS");

	int const water_table[PASSABLE_COUNT] = {
		TRAVERSAL_IMPASSABLE, // PASSABLE_LAND
		TRAVERSAL_IMPASSABLE, // PASSABLE_CRUSH
		TRAVERSAL_IMPASSABLE, // PASSABLE_BLOCKED
		TRAVERSAL_PASSABLE,   // PASSABLE_WATER
		TRAVERSAL_IMPASSABLE, // PASSABLE_PARTIALLY_BLOCKED
		TRAVERSAL_IMPASSABLE, // PASSABLE_NO
		TRAVERSAL_ILLEGAL     // PASSABLE_OUTSIDE
	};

	// 3. Strict water-only cell rules.
	Check(ShipLocoRules::Is_Water_Only_Move(SPEED_FLOAT, MZONE_NORMAL)
		&& ShipLocoRules::Is_Water_Only_Move(SPEED_TRACK, MZONE_WATER)
		&& !ShipLocoRules::Is_Water_Only_Move(SPEED_AMPHIBIOUS, MZONE_AMPHIBIOUS),
		"Is_Water_Only_Move triggers for SPEED_FLOAT or MZONE_WATER");

	Check(ShipLocoRules::Is_Terrain_Passable_For_Move(true, LAND_WATER, 100, false),
		"water-only accepts LAND_WATER with nonzero speed cost");
	Check(!ShipLocoRules::Is_Terrain_Passable_For_Move(true, LAND_CLEAR, 100, false)
		&& !ShipLocoRules::Is_Terrain_Passable_For_Move(true, LAND_BEACH, 100, false)
		&& !ShipLocoRules::Is_Terrain_Passable_For_Move(true, LAND_ROAD, 100, false)
		&& !ShipLocoRules::Is_Terrain_Passable_For_Move(true, LAND_ICE, 100, false)
		&& !ShipLocoRules::Is_Terrain_Passable_For_Move(true, LAND_ROCK, 100, true)
		&& !ShipLocoRules::Is_Terrain_Passable_For_Move(true, LAND_WATER, 0, true),
		"water-only strictly rejects land, beach, road, ice, and bridge overrides");

	// 4. Under-bridge handling: pass under high bridge at ground height, never climb onto deck.
	bool use_bridge = true;
	int const ground_h = 0;
	int const bridge_h = 4;

	Check(ShipLocoRules::Evaluate_Cell_Surface(true, true, ground_h, bridge_h, ground_h, false, use_bridge) && !use_bridge,
		"water-only allows under-bridge water cell even with checkbridge=false and keeps bridge=false");
	use_bridge = true;
	Check(ShipLocoRules::Evaluate_Cell_Surface(true, true, ground_h, bridge_h, -1, true, use_bridge) && !use_bridge,
		"water-only with requested_height=-1 under bridge stays on water surface (bridge=false)");
	use_bridge = false;
	Check(!ShipLocoRules::Evaluate_Cell_Surface(true, true, ground_h, bridge_h, ground_h + bridge_h, true, use_bridge),
		"water-only refuses bridge deck height above water");

	use_bridge = false;
	Check(ShipLocoRules::Evaluate_Cell_Surface(false, true, ground_h, bridge_h, -1, true, use_bridge) && use_bridge,
		"non-water-only with requested_height=-1 under bridge resolves bridge deck");
	Check(!ShipLocoRules::Evaluate_Cell_Surface(false, true, ground_h, bridge_h, ground_h, false, use_bridge),
		"non-water-only at ground height rejects under-bridge cell when checkbridge=false");

	// 5. Legacy pre-0x000243 Zones save layout & MZONE_WATER layer reconstruction.
	Check(SaveStamps::HTOL_Airstrip == 0x000243 && SaveStamps::Newest >= SaveStamps::HTOL_Airstrip,
		"SaveStamps::HTOL_Airstrip is 0x000243 and Newest has not gone backwards");
	Check(ShipLocoRules::Saved_Zone_Layer_Count(SaveStamps::Laser_Fence_Rise) == 10
		&& ShipLocoRules::Saved_Zone_Layer_Count(SaveStamps::HTOL_Airstrip) == 11,
		"pre-0x000243 saves load 10 Zones layers while 0x000243+ saves load 11");

	// Graph of 7 zones:
	// 0: outside, 1: land(YES), 2: bridge blocker(YES), 3: water A, 4: water A (adjacent to 3),
	// 5: beach/cliff blocker(NO), 6: isolated water B.
	enum { ZONE_COUNT = 7 };
	unsigned char const passability[ZONE_COUNT] = {
		PASSABLE_OUTSIDE,
		PASSABLE_LAND,
		PASSABLE_LAND,
		PASSABLE_WATER,
		PASSABLE_WATER,
		PASSABLE_NO,
		PASSABLE_WATER,
	};
	int const n0[] = {0};
	int const n1[] = {3};
	int const n2[] = {3, 4};
	int const n3[] = {1, 2, 4};
	int const n4[] = {2, 3, 5};
	int const n5[] = {4, 6};
	int const n6[] = {5};
	int const * neighbors[ZONE_COUNT] = {n0, n1, n2, n3, n4, n5, n6};
	int const degree[ZONE_COUNT] = {0, 1, 2, 3, 3, 2, 1};
	int stack[ZONE_COUNT] = {};
	int rebuilt[ZONE_COUNT] = {};

	ShipLocoRules::Build_Movement_Zone_Layer(rebuilt, ZONE_COUNT, water_table, passability, neighbors, degree, stack);
	Check(rebuilt[0] == ZoneIds::Void, "rebuilt MZONE_WATER sets zone 0 to ZoneIds::Void");
	Check(rebuilt[1] == 1 && rebuilt[2] == 1 && rebuilt[5] == 1,
		"rebuilt MZONE_WATER marks land, bridge-land, and impassable zones as 1");
	Check(rebuilt[3] >= 2 && rebuilt[3] == rebuilt[4],
		"rebuilt MZONE_WATER connects adjacent water zones under one movement zone id");
	Check(rebuilt[6] >= 2 && rebuilt[6] != rebuilt[3],
		"rebuilt MZONE_WATER separates disconnected water zones across land/NO barrier");

	// 6. Flyer movement zone layer connects disconnected plateaus, cliffs, and islands into zone 2.
	int const flyer_table[PASSABLE_COUNT] = {
		TRAVERSAL_PASSABLE,   // PASSABLE_LAND
		TRAVERSAL_PASSABLE,   // PASSABLE_CRUSH
		TRAVERSAL_PASSABLE,   // PASSABLE_BLOCKED
		TRAVERSAL_PASSABLE,   // PASSABLE_WATER
		TRAVERSAL_PASSABLE,   // PASSABLE_PARTIALLY_BLOCKED
		TRAVERSAL_PASSABLE,   // PASSABLE_NO
		TRAVERSAL_ILLEGAL     // PASSABLE_OUTSIDE
	};
	enum { FLYER_ZONES = 7 };
	unsigned char const flyer_pass[FLYER_ZONES] = {
		PASSABLE_OUTSIDE,
		PASSABLE_LAND,
		PASSABLE_NO,
		PASSABLE_WATER,
		PASSABLE_BLOCKED,
		PASSABLE_LAND,
		PASSABLE_OUTSIDE,
	};
	int const empty_neighbors[1] = {0};
	int const * flyer_neighbors[FLYER_ZONES] = {
		empty_neighbors, empty_neighbors, empty_neighbors, empty_neighbors,
		empty_neighbors, empty_neighbors, empty_neighbors
	};
	int const zero_degree[FLYER_ZONES] = {0, 0, 0, 0, 0, 0, 0};
	int flyer_layer[FLYER_ZONES] = {};
	int flyer_stack[FLYER_ZONES] = {};

	ShipLocoRules::Build_Movement_Zone_Layer(
		flyer_layer, FLYER_ZONES, flyer_table, flyer_pass, flyer_neighbors, zero_degree, flyer_stack);
	Check(flyer_layer[0] == ZoneIds::Void, "MZONE_FLYER sets zone 0 to ZoneIds::Void");
	Check(flyer_layer[6] == 1, "MZONE_FLYER keeps non-zero PASSABLE_OUTSIDE zones marked 1");
	Check(flyer_layer[1] == 2 && flyer_layer[2] == 2 && flyer_layer[3] == 2
		&& flyer_layer[4] == 2 && flyer_layer[5] == 2,
		"MZONE_FLYER merges disconnected land, cliffs, water, and blocked zones into zone 2");

	return(Failures == 0 ? 0 : 1);
}
