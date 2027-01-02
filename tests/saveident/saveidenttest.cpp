/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The save stamp list, the compatibility check, the stamp's independence of the release number, and
// the network build identity on date-based release numbers.

// A release number that is huge and unrelated to every stamp. The stamp header must not read it.
#define OPENTS_VERSION_PACKED 0x7F7F7F

#include "buildid.h"
#include "empimmunity.h"
#include "savehighlights.h"
#include "savestamps.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// The release number the way GitStamp.cmake packs it: one byte for year, month and patch.
unsigned int Pack(unsigned int major, unsigned int minor, unsigned int patch)
{
	return((major << 16) | (minor << 8) | patch);
}


void Test_Stamp_List()
{
	// Every stamp ever issued keeps its value: these are the values older builds wrote.
	bool all_known = SaveStamps::Is_Known(0x000100) && SaveStamps::Is_Known(0x000200);
	for (unsigned int stamp = 0x000201; stamp <= 0x00023D; stamp++) {
		all_known = all_known && SaveStamps::Is_Known(stamp);
	}
	Check(all_known, "0.1.0, the bare 0.2.0 stamp and 0x000201 to 0x00023D all load");
	Check(SaveStamps::Is_Known(SaveStamps::Newest), "the newest stamp loads");
	Check(!SaveStamps::Is_Known(SaveStamps::Newest + 1), "a stamp newer than this build does not");
	Check(!SaveStamps::Is_Known(0), "zero is not a stamp");
	Check(!SaveStamps::Is_Known(0x000101) && !SaveStamps::Is_Known(0x0001FF), "the gap between 0.1.0 and 0.2.0 is not accepted");
	Check(!SaveStamps::Is_Known(0x03000300), "upstream's 0x03000300 stamp is not accepted");
	Check(SaveStamps::Newest >= 0x00023D, "the stamp counter never goes backwards");
	Check(SaveStamps::Immunity_Tristate == 0x000237 && SaveStamps::Newest > SaveStamps::Immunity_Tristate, "the three-valued ImmuneToEMP takes stamp 0x000237");
	Check(SaveStamps::Build_Queue_Numbers == 0x000238 && SaveStamps::Newest > SaveStamps::Build_Queue_Numbers, "the build queue numbers take stamp 0x000238");
	Check(SaveStamps::Unit_Stances == 0x000239 && SaveStamps::Newest > SaveStamps::Unit_Stances, "the unit stances take stamp 0x000239");
	Check(SaveStamps::Tertiary_Weapon == 0x00023A && SaveStamps::Newest > SaveStamps::Tertiary_Weapon, "the tertiary weapon timer takes stamp 0x00023A");
	Check(SaveStamps::Shrinking_Zone == 0x00023B && SaveStamps::Newest > SaveStamps::Shrinking_Zone, "the shrinking zone takes stamp 0x00023B");
	Check(SaveStamps::Friendly_Fire == 0x00023C && SaveStamps::Newest > SaveStamps::Friendly_Fire, "the friendly fire option takes stamp 0x00023C");
	Check(SaveStamps::Pave_Remove == 0x00023D && SaveStamps::Newest > SaveStamps::Pave_Remove, "PaveRemove= takes stamp 0x00023D");
	Check(SaveStamps::Horde_Routes == 0x00023E && SaveStamps::Newest > SaveStamps::Horde_Routes, "the Horde stuck counts take stamp 0x00023E");
	Check(SaveStamps::Cliff_Leap == 0x00023F && SaveStamps::Newest > SaveStamps::Cliff_Leap, "the cliff leap keys and locomotor take stamp 0x00023F");
	Check(SaveStamps::Horde_Scale == 0x000240 && SaveStamps::Newest > SaveStamps::Horde_Scale, "the Horde tables saved by use take stamp 0x000240");
	Check(SaveStamps::Leap_Damage_Water_Hover == 0x000241 && SaveStamps::Newest > SaveStamps::Leap_Damage_Water_Hover, "the leap damage and water hover take stamp 0x000241");
	Check(SaveStamps::Is_Known(SaveStamps::Leap_Damage_Water_Hover), "saves of 0x000241 load");
	Check(SaveStamps::Laser_Fence_Rise == 0x000242 && SaveStamps::Newest > SaveStamps::Laser_Fence_Rise, "rising laser fence sections take stamp 0x000242");
	Check(SaveStamps::HTOL_Airstrip == 0x000243 && SaveStamps::Newest > SaveStamps::HTOL_Airstrip, "HTOL airstrip, Wave 1800 fields, and MZONE_WATER take stamp 0x000243");
	Check(SaveStamps::Wave_2000 == 0x000244 && SaveStamps::Newest > SaveStamps::Wave_2000, "Wave 2000 schema additions take stamp 0x000244");
	Check(SaveStamps::Ion_Storms_Option == 0x000245 && SaveStamps::Newest > SaveStamps::Ion_Storms_Option, "Ion storms option takes stamp 0x000245");
	Check(SaveStamps::Voice_Seed == 0x000246 && SaveStamps::Newest > SaveStamps::Voice_Seed, "the chatter voice seed takes stamp 0x000246");
	Check(SaveStamps::Ion_Storms_Option + 1 == SaveStamps::Voice_Seed && SaveStamps::Is_Known(SaveStamps::Voice_Seed), "saves of 0x000246 load");
	Check(SaveStamps::Scan_Wave == 0x000247 && SaveStamps::Newest > SaveStamps::Scan_Wave, "the radar scan wave takes stamp 0x000247");
	Check(SaveStamps::Voice_Seed + 1 == SaveStamps::Scan_Wave && SaveStamps::Is_Known(SaveStamps::Scan_Wave), "saves of 0x000247 load");
	Check(SaveStamps::AI_Memory == 0x000248 && SaveStamps::Newest > SaveStamps::AI_Memory, "the computer seat and memory take stamp 0x000248");
	Check(SaveStamps::Scan_Wave + 1 == SaveStamps::AI_Memory && SaveStamps::Is_Known(SaveStamps::AI_Memory), "saves of 0x000248 load");
	Check(SaveStamps::AI_Attack == 0x000249 && SaveStamps::Newest > SaveStamps::AI_Attack, "the AI trigger start weight and new-seat flag take stamp 0x000249");
	Check(SaveStamps::AI_Memory + 1 == SaveStamps::AI_Attack && SaveStamps::Is_Known(SaveStamps::AI_Attack), "saves of 0x000249 load");
	Check(SaveStamps::Depot_Line == 0x00024A && SaveStamps::Newest > SaveStamps::Depot_Line, "the depot line order takes stamp 0x00024A");
	Check(SaveStamps::AI_Attack + 1 == SaveStamps::Depot_Line && SaveStamps::Is_Known(SaveStamps::Depot_Line), "saves of 0x00024A load");
	Check(SaveStamps::Bullet_Launch_Ground == 0x00024B && SaveStamps::Newest > SaveStamps::Bullet_Launch_Ground, "the projectile launch ground takes stamp 0x00024B");
	Check(SaveStamps::Issue_Keys == 0x00024C && SaveStamps::Newest > SaveStamps::Issue_Keys, "the issue keys take stamp 0x00024C");
	Check(SaveStamps::Parity3_Keys == 0x00024D && SaveStamps::Newest > SaveStamps::Parity3_Keys, "the trigger variables take stamp 0x00024D");
	Check(SaveStamps::Foot_Mines == 0x00024E && SaveStamps::Newest > SaveStamps::Foot_Mines, "the land mines laid on foot take stamp 0x00024E");
	Check(SaveStamps::Parity3_Keys + 1 == SaveStamps::Foot_Mines && SaveStamps::Is_Known(SaveStamps::Foot_Mines), "saves of 0x00024E load");
	Check(SaveStamps::Start_Delivery == 0x00024F && SaveStamps::Newest > SaveStamps::Start_Delivery, "the delivered start takes stamp 0x00024F");
	Check(SaveStamps::Foot_Mines + 1 == SaveStamps::Start_Delivery && SaveStamps::Is_Known(SaveStamps::Start_Delivery), "saves of 0x00024F load");
	Check(SaveStamps::Drop_Diggers == 0x000250 && SaveStamps::Newest > SaveStamps::Drop_Diggers, "the transports underground take stamp 0x000250");
	Check(SaveStamps::Shared_Credits == 0x000251 && SaveStamps::Newest > SaveStamps::Shared_Credits, "the shared credits option takes stamp 0x000251");
	Check(SaveStamps::Survivor_Carriers == 0x000252 && SaveStamps::Newest > SaveStamps::Survivor_Carriers, "the respawn transports take stamp 0x000252");
	Check(SaveStamps::Wide_Tube_Sight == 0x000253 && SaveStamps::Newest > SaveStamps::Wide_Tube_Sight, "the wide tunnel index and sight bonus take stamp 0x000253");
	Check(SaveStamps::Passenger_Size == 0x000254 && SaveStamps::Newest > SaveStamps::Passenger_Size, "the passenger size keys take stamp 0x000254");
	Check(SaveStamps::Band_Box_Filter == 0x000255 && SaveStamps::Newest > SaveStamps::Band_Box_Filter, "the band-box filter key takes stamp 0x000255");
	Check(SaveStamps::Passenger_Size + 1 == SaveStamps::Band_Box_Filter && SaveStamps::Is_Known(SaveStamps::Band_Box_Filter), "saves of 0x000255 load");
	Check(SaveStamps::Healer_Escort_Cohort == 0x000256 && SaveStamps::Newest > SaveStamps::Healer_Escort_Cohort, "the healer escort cohort takes stamp 0x000256");
	Check(SaveStamps::Band_Box_Filter + 1 == SaveStamps::Healer_Escort_Cohort && SaveStamps::Is_Known(SaveStamps::Healer_Escort_Cohort), "saves of 0x000256 load");
	Check(SaveStamps::Combat_Options == 0x000257 && SaveStamps::Newest > SaveStamps::Combat_Options, "the combat options take stamp 0x000257");
	Check(SaveStamps::Healer_Escort_Cohort + 1 == SaveStamps::Combat_Options && SaveStamps::Is_Known(SaveStamps::Combat_Options), "saves of 0x000257 load");
	Check(SaveStamps::Anim_And_Visual_Options == 0x000258 && SaveStamps::Newest > SaveStamps::Anim_And_Visual_Options, "the animation and visual options take stamp 0x000258");
	Check(SaveStamps::Combat_Options + 1 == SaveStamps::Anim_And_Visual_Options && SaveStamps::Is_Known(SaveStamps::Anim_And_Visual_Options), "saves of 0x000258 load");
	Check(SaveStamps::Unit_And_Economy_Options == 0x000259 && SaveStamps::Newest > SaveStamps::Unit_And_Economy_Options, "the unit and economy options take stamp 0x000259");
	Check(SaveStamps::Anim_And_Visual_Options + 1 == SaveStamps::Unit_And_Economy_Options && SaveStamps::Is_Known(SaveStamps::Unit_And_Economy_Options), "saves of 0x000259 load");
	Check(SaveStamps::Production_And_Trigger_Options == 0x00025A && SaveStamps::Newest > SaveStamps::Production_And_Trigger_Options, "the production and trigger options take stamp 0x00025A");
	Check(SaveStamps::Unit_And_Economy_Options + 1 == SaveStamps::Production_And_Trigger_Options && SaveStamps::Is_Known(SaveStamps::Production_And_Trigger_Options), "saves of 0x00025A load");
	Check(SaveStamps::Terrain_And_Tiberium_Options == 0x00025B && SaveStamps::Newest > SaveStamps::Terrain_And_Tiberium_Options, "the terrain and tiberium options take stamp 0x00025B");
	Check(SaveStamps::Production_And_Trigger_Options + 1 == SaveStamps::Terrain_And_Tiberium_Options && SaveStamps::Is_Known(SaveStamps::Terrain_And_Tiberium_Options), "saves of 0x00025B load");
	Check(SaveStamps::Combat_And_Trigger_Refinements == 0x00025C && SaveStamps::Newest > SaveStamps::Combat_And_Trigger_Refinements, "the combat and trigger refinements take stamp 0x00025C");
	Check(SaveStamps::Terrain_And_Tiberium_Options + 1 == SaveStamps::Combat_And_Trigger_Refinements && SaveStamps::Is_Known(SaveStamps::Combat_And_Trigger_Refinements), "saves of 0x00025C load");
	Check(SaveStamps::Extended_Vars_Prereqs_And_Bridges == 0x00025D && SaveStamps::Newest > SaveStamps::Extended_Vars_Prereqs_And_Bridges, "the extended vars, prereqs, and bridges take stamp 0x00025D");
	Check(SaveStamps::Combat_And_Trigger_Refinements + 1 == SaveStamps::Extended_Vars_Prereqs_And_Bridges && SaveStamps::Is_Known(SaveStamps::Extended_Vars_Prereqs_And_Bridges), "saves of 0x00025D load");
	Check(SaveStamps::IronCurtain_Side_Ambient_And_RunId == 0x00025E && SaveStamps::Newest > SaveStamps::IronCurtain_Side_Ambient_And_RunId, "the Iron Curtain, sidebar side, ambient sound, and run identity take stamp 0x00025E");
	Check(SaveStamps::Extended_Vars_Prereqs_And_Bridges + 1 == SaveStamps::IronCurtain_Side_Ambient_And_RunId && SaveStamps::Is_Known(SaveStamps::IronCurtain_Side_Ambient_And_RunId), "saves of 0x00025E load");
	Check(SaveStamps::Armor_And_Eva_Registries == 0x00025F && SaveStamps::Newest > SaveStamps::Armor_And_Eva_Registries, "the armor and EVA registries take stamp 0x00025F");
	Check(SaveStamps::IronCurtain_Side_Ambient_And_RunId + 1 == SaveStamps::Armor_And_Eva_Registries && SaveStamps::Is_Known(SaveStamps::Armor_And_Eva_Registries), "saves of 0x00025F load");
	Check(SaveStamps::Storage_And_Harvester_Refinery == 0x000260 && SaveStamps::Newest > SaveStamps::Storage_And_Harvester_Refinery, "variable Tiberium storage and harvester last-refinery take stamp 0x000260");
	Check(SaveStamps::Armor_And_Eva_Registries + 1 == SaveStamps::Storage_And_Harvester_Refinery && SaveStamps::Is_Known(SaveStamps::Storage_And_Harvester_Refinery), "saves of 0x000260 load");
	Check(SaveStamps::Aircraft_Spawner_Lifecycle == 0x000261 && SaveStamps::Newest > SaveStamps::Aircraft_Spawner_Lifecycle, "the aircraft spawner lifecycle takes stamp 0x000261");
	Check(SaveStamps::Storage_And_Harvester_Refinery + 1 == SaveStamps::Aircraft_Spawner_Lifecycle && SaveStamps::Is_Known(SaveStamps::Aircraft_Spawner_Lifecycle), "saves of 0x000261 load");
	Check(SaveStamps::Rocket_Spawner_And_Reveal == 0x000262 && SaveStamps::Newest > SaveStamps::Rocket_Spawner_And_Reveal, "rocket spawners and reveal-on-fire take stamp 0x000262");
	Check(SaveStamps::Aircraft_Spawner_Lifecycle + 1 == SaveStamps::Rocket_Spawner_And_Reveal && SaveStamps::Is_Known(SaveStamps::Rocket_Spawner_And_Reveal), "saves of 0x000262 load");
	Check(SaveStamps::AllyBuild_Sort_And_Silo_Phases == 0x000263 && SaveStamps::Newest > SaveStamps::AllyBuild_Sort_And_Silo_Phases, "ally build, cameo sort, and silo phases take stamp 0x000263");
	Check(SaveStamps::Rocket_Spawner_And_Reveal + 1 == SaveStamps::AllyBuild_Sort_And_Silo_Phases && SaveStamps::Is_Known(SaveStamps::AllyBuild_Sort_And_Silo_Phases), "saves of 0x000263 load");
	Check(SaveStamps::Modern_Queues_And_Start_Options == 0x000264 && SaveStamps::Newest > SaveStamps::Modern_Queues_And_Start_Options, "modern Tiberium queues and ranked random starts take stamp 0x000264");
	Check(SaveStamps::AllyBuild_Sort_And_Silo_Phases + 1 == SaveStamps::Modern_Queues_And_Start_Options && SaveStamps::Is_Known(SaveStamps::Modern_Queues_And_Start_Options), "saves of 0x000264 load");
	Check(SaveStamps::Audit_State_And_CRC == 0x000265 && SaveStamps::Newest > SaveStamps::Audit_State_And_CRC, "audit state and CRC coverage take stamp 0x000265");
	Check(SaveStamps::Tertiary_Contact == 0x000266 && SaveStamps::Newest > SaveStamps::Tertiary_Contact, "contact weapons of the third slot take stamp 0x000266");
	Check(SaveStamps::Habitats == 0x000267 && SaveStamps::Is_Known(SaveStamps::Habitats), "the animals' habitats take stamp 0x000267");
	Check(SaveStamps::Wide_Maps == 0x000268 && SaveStamps::Is_Known(SaveStamps::Wide_Maps), "regions sized by the map take stamp 0x000268");
	Check(SaveStamps::Edge_Scenery == 0x000269 && SaveStamps::Newest > SaveStamps::Edge_Scenery && SaveStamps::Is_Known(SaveStamps::Edge_Scenery), "the land beyond the edge takes stamp 0x000269");
	Check(SaveStamps::Tactical_Flares == 0x00026A && SaveStamps::Newest > SaveStamps::Tactical_Flares && SaveStamps::Is_Known(SaveStamps::Tactical_Flares), "tactical flares take stamp 0x00026A");
	Check(SaveStamps::Edge_Scenery + 1 == SaveStamps::Tactical_Flares, "0x000269 and 0x00026A are consecutive");
	Check(SaveStamps::Rail_Traffic == 0x00026B && SaveStamps::Newest > SaveStamps::Rail_Traffic && SaveStamps::Is_Known(SaveStamps::Rail_Traffic), "live rail traffic takes stamp 0x00026B");
	Check(SaveStamps::Tactical_Flares + 1 == SaveStamps::Rail_Traffic, "0x00026A and 0x00026B are consecutive");
	Check(SaveStamps::Leave_Rubble == 0x00026C && SaveStamps::Newest > SaveStamps::Leave_Rubble && SaveStamps::Is_Known(SaveStamps::Leave_Rubble), "LeaveRubble takes stamp 0x00026C");
	Check(SaveStamps::Rail_Traffic + 1 == SaveStamps::Leave_Rubble, "0x00026B and 0x00026C are consecutive");
	Check(SaveStamps::Upstream_Sync_1226 == 0x00026D && SaveStamps::Newest > SaveStamps::Upstream_Sync_1226 && SaveStamps::Is_Known(SaveStamps::Upstream_Sync_1226), "upstream sync 1226 takes stamp 0x00026D");
	Check(SaveStamps::Leave_Rubble + 1 == SaveStamps::Upstream_Sync_1226, "0x00026C and 0x00026D are consecutive");
	Check(SaveStamps::Infantry_Physics == 0x00026E && SaveStamps::Newest > SaveStamps::Infantry_Physics && SaveStamps::Is_Known(SaveStamps::Infantry_Physics), "infantry physics takes stamp 0x00026E");
	Check(SaveStamps::Upstream_Sync_1226 + 1 == SaveStamps::Infantry_Physics, "0x00026D and 0x00026E are consecutive");
	Check(SaveStamps::Flight_And_Vehicle_Dynamics == 0x00026F && SaveStamps::Newest > SaveStamps::Flight_And_Vehicle_Dynamics && SaveStamps::Is_Known(SaveStamps::Flight_And_Vehicle_Dynamics), "flight and vehicle dynamics take stamp 0x00026F");
	Check(SaveStamps::Infantry_Physics + 1 == SaveStamps::Flight_And_Vehicle_Dynamics, "0x00026E and 0x00026F are consecutive");
	Check(SaveStamps::Aerial_Harvester == 0x000270 && SaveStamps::Newest > SaveStamps::Aerial_Harvester && SaveStamps::Is_Known(SaveStamps::Aerial_Harvester), "AerialHarvester takes stamp 0x000270");
	Check(SaveStamps::Flight_And_Vehicle_Dynamics + 1 == SaveStamps::Aerial_Harvester, "0x00026F and 0x000270 are consecutive");
	Check(SaveStamps::Sim_Crowds == 0x000271 && SaveStamps::Newest > SaveStamps::Sim_Crowds && SaveStamps::Is_Known(SaveStamps::Sim_Crowds), "interactive urban crowds take stamp 0x000271");
	Check(SaveStamps::Aerial_Harvester + 1 == SaveStamps::Sim_Crowds, "0x000270 and 0x000271 are consecutive");
	Check(SaveStamps::Road_Traffic == 0x000272 && SaveStamps::Newest > SaveStamps::Road_Traffic && SaveStamps::Is_Known(SaveStamps::Road_Traffic), "urban road traffic and emergency responders take stamp 0x000272");
	Check(SaveStamps::Sim_Crowds + 1 == SaveStamps::Road_Traffic, "0x000271 and 0x000272 are consecutive");
	Check(SaveStamps::Road_Traffic_Civic == 0x000273 && SaveStamps::Newest > SaveStamps::Road_Traffic_Civic && SaveStamps::Is_Known(SaveStamps::Road_Traffic_Civic), "civic alert state, municipal stations, and hospital evacuation take stamp 0x000273");
	Check(SaveStamps::Road_Traffic + 1 == SaveStamps::Road_Traffic_Civic, "0x000272 and 0x000273 are consecutive");
	Check(SaveStamps::Urban_Civilians_WaveC == 0x000274 && SaveStamps::Newest > SaveStamps::Urban_Civilians_WaveC && SaveStamps::Is_Known(SaveStamps::Urban_Civilians_WaveC), "urban civilians lobby toggle, dismounted emergency crews, and bailouts take stamp 0x000274");
	Check(SaveStamps::Road_Traffic_Civic + 1 == SaveStamps::Urban_Civilians_WaveC, "0x000273 and 0x000274 are consecutive");
	Check(SaveStamps::Urban_Civilians_WaveE == 0x000275 && SaveStamps::Newest > SaveStamps::Urban_Civilians_WaveE && SaveStamps::Is_Known(SaveStamps::Urban_Civilians_WaveE), "urban riot police deterrent and station-loss tracking take stamp 0x000275");
	Check(SaveStamps::Urban_Civilians_WaveC + 1 == SaveStamps::Urban_Civilians_WaveE, "0x000274 and 0x000275 are consecutive");
	Check(SaveStamps::Tile_Allow_Building == 0x000276 && SaveStamps::Is_Known(SaveStamps::Tile_Allow_Building), "per-tileset AllowBuilding takes stamp 0x000276");
	Check(SaveStamps::Badlands_Flood == 0x000277 && SaveStamps::Newest > SaveStamps::Badlands_Flood
		&& SaveStamps::Is_Known(SaveStamps::Badlands_Flood), "Badlands floods take stamp 0x000277");
	Check(SaveStamps::Building_Level == 0x000278 && SaveStamps::Newest > SaveStamps::Building_Level
		&& SaveStamps::Is_Known(SaveStamps::Building_Level), "building terrain levelling takes stamp 0x000278");
	Check(SaveStamps::Urban_Civilians_WaveE + 1 == SaveStamps::Tile_Allow_Building, "0x000275 and 0x000276 are consecutive");
	Check(SaveStamps::Tile_Allow_Building + 1 == SaveStamps::Badlands_Flood, "0x000276 and 0x000277 are consecutive");
	Check(SaveStamps::Badlands_Flood + 1 == SaveStamps::Building_Level, "0x000277 and 0x000278 are consecutive");
	Check(SaveStamps::Turns_Posts_Pads == 0x000279 && SaveStamps::Newest > SaveStamps::Turns_Posts_Pads
		&& SaveStamps::Is_Known(SaveStamps::Turns_Posts_Pads), "turns, guard posts and pads take stamp 0x000279");
	Check(SaveStamps::Building_Level + 1 == SaveStamps::Turns_Posts_Pads, "0x000278 and 0x000279 are consecutive");
	Check(SaveStamps::Urban_Director == 0x00027A && SaveStamps::Newest == SaveStamps::Urban_Director
		&& SaveStamps::Is_Known(SaveStamps::Urban_Director), "urban director and geofencing take stamp 0x00027A");
	Check(SaveStamps::Turns_Posts_Pads + 1 == SaveStamps::Urban_Director, "0x000279 and 0x00027A are consecutive");
	Check(SaveStamps::Audit_State_And_CRC + 1 == SaveStamps::Tertiary_Contact && SaveStamps::Is_Known(SaveStamps::Tertiary_Contact), "saves of 0x000266 load");
	Check(SaveStamps::Modern_Queues_And_Start_Options + 1 == SaveStamps::Audit_State_And_CRC && SaveStamps::Is_Known(SaveStamps::Audit_State_And_CRC), "saves of 0x000265 load");
	Check(SaveStamps::Wide_Tube_Sight + 1 == SaveStamps::Passenger_Size && SaveStamps::Is_Known(SaveStamps::Passenger_Size), "saves of 0x000254 load");
	Check(SaveStamps::Survivor_Carriers + 1 == SaveStamps::Wide_Tube_Sight && SaveStamps::Is_Known(SaveStamps::Wide_Tube_Sight), "saves of 0x000253 load");
	Check(SaveStamps::Shared_Credits + 1 == SaveStamps::Survivor_Carriers && SaveStamps::Is_Known(SaveStamps::Survivor_Carriers), "saves of 0x000252 load");
	Check(SaveStamps::Drop_Diggers + 1 == SaveStamps::Shared_Credits && SaveStamps::Is_Known(SaveStamps::Shared_Credits), "saves of 0x000251 load");
	Check(SaveStamps::Start_Delivery + 1 == SaveStamps::Drop_Diggers && SaveStamps::Is_Known(SaveStamps::Drop_Diggers), "saves of 0x000250 load");
	Check(SaveStamps::Issue_Keys + 1 == SaveStamps::Parity3_Keys && SaveStamps::Is_Known(SaveStamps::Parity3_Keys), "saves of 0x00024D load");
	Check(SaveStamps::Bullet_Launch_Ground + 1 == SaveStamps::Issue_Keys && SaveStamps::Is_Known(SaveStamps::Issue_Keys), "saves of 0x00024C load");
	Check(SaveStamps::Depot_Line + 1 == SaveStamps::Bullet_Launch_Ground && SaveStamps::Is_Known(SaveStamps::Bullet_Launch_Ground), "saves of 0x00024B load");
	Check(SaveStamps::Horde_Scale + 1 == SaveStamps::Leap_Damage_Water_Hover && SaveStamps::Leap_Damage_Water_Hover + 1 == SaveStamps::Laser_Fence_Rise && SaveStamps::Laser_Fence_Rise + 1 == SaveStamps::HTOL_Airstrip && SaveStamps::HTOL_Airstrip + 1 == SaveStamps::Wave_2000 && SaveStamps::Wave_2000 + 1 == SaveStamps::Ion_Storms_Option, "0x000240 through 0x000245 are consecutive");
	Check(SaveStamps::Is_Known(SaveStamps::Laser_Fence_Rise) && SaveStamps::Is_Known(SaveStamps::HTOL_Airstrip) && SaveStamps::Is_Known(SaveStamps::Wave_2000) && SaveStamps::Is_Known(SaveStamps::Ion_Storms_Option), "saves of 0x000242 through 0x000245 load");
	Check(SaveStamps::Horde_Routes + 1 == SaveStamps::Cliff_Leap && SaveStamps::Cliff_Leap + 1 == SaveStamps::Horde_Scale, "0x00023E, 0x00023F and 0x000240 are consecutive");
	Check(SaveStamps::Is_Known(SaveStamps::Cliff_Leap) && SaveStamps::Is_Known(SaveStamps::Horde_Scale), "saves of 0x00023F and 0x000240 load");
	Check(SaveStamps::Is_Known(SaveStamps::Horde_Routes) && SaveStamps::Is_Known(SaveStamps::Pave_Remove), "saves of 26.12.1 (0x00023E) with the 512-entry Horde table and 0x00023D with the 256-entry table still load");
	Check(SaveStamps::Is_Known(SaveStamps::Pave_Remove) && SaveStamps::Is_Known(SaveStamps::Friendly_Fire), "saves of 0x00023D and 26.12.0 (0x00023C) still load");
	Check(SaveStamps::Is_Known(0x000229) && SaveStamps::Is_Known(0x000237), "saves from before the queue numbers still load");
	Check(SaveStamps::Is_Known(0x000236) && SaveStamps::Is_Known(0x000235), "saves with the plain ImmuneToEMP flag still load");
}


void Test_Emp_Immunity()
{
	Check(EMPImmunity::From_Legacy_Flag(true) == std::optional<bool>(true), "an old save's yes loads as yes");
	Check(!EMPImmunity::From_Legacy_Flag(false).has_value(), "an old save's no loads as unset");
	Check(EMPImmunity::Resolve(std::nullopt, true) && !EMPImmunity::Resolve(std::nullopt, false), "unset follows IsCoreDefender");
	Check(EMPImmunity::Resolve(true, false) && EMPImmunity::Resolve(true, true), "yes is immune whatever IsCoreDefender says");
	Check(!EMPImmunity::Resolve(false, true) && !EMPImmunity::Resolve(false, false), "an explicit no makes a core defender vulnerable");
	Check(EMPImmunity::Resolve(EMPImmunity::From_Legacy_Flag(false), true), "a core defender from an old save stays immune");
}


void Test_Release_Number_Is_Not_A_Stamp()
{
	// A dated release packs far above every stamp, and none of them reads as a stamp.
	unsigned int const nov = Pack(26, 11, 0);
	Check(nov == 0x1A0B00, "26.11.0 packs to 0x1A0B00");
	Check(!SaveStamps::Is_Known(nov), "a packed 26.11.0 is not a save stamp");
	Check(!SaveStamps::Is_Known(Pack(26, 12, 3)) && !SaveStamps::Is_Known(Pack(27, 1, 0)), "later dated releases are not save stamps");
	Check(Pack(0, 2, 41) == 0x000229, "the last 0.2.x release packed to 0x000229, below the stamps");

	// The stamp header never reads the release number, so changing it cannot move the stamp.
	Check(SaveStamps::Newest != OPENTS_VERSION_PACKED, "the newest stamp is independent of the version macro");
	std::string const path = SAVESTAMPS_HEADER;
	std::ifstream file(path, std::ios::binary);
	std::string const text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	Check(!text.empty(), "savestamps.h could be read");
	Check(text.find("opents_version.h") == std::string::npos && text.find("OPENTS_VERSION") == std::string::npos,
		"savestamps.h does not reference the release number");
}


void Test_Save_Highlights()
{
	using SaveHighlights::Lines;
	using SaveHighlights::Moment;
	SaveHighlights::Record record;
	record.Seconds = 15;
	auto lines = Lines(record);
	Check(lines.size() == 1 && lines[0] == "00:15", "the clock stands alone before combat");

	record.Event = Moment::FIRST_CONTACT;
	record.EventSeconds = record.Seconds;
	lines = Lines(record);
	Check(lines.size() == 1 && lines.front() == "00:15  First contact", "an event at save time shows its clock once");

	record.Seconds = 3723;
	record.Kills = 1;
	record.Losses = 3;
	record.Event = Moment::HILL_TAKEN;
	record.EventSeconds = 63;
	lines = Lines(record);
	Check(lines.size() == 2 && lines[0] == "01:03  First to take the hill"
		&& lines[1] == "1:02:03  \xC2\xB7  1 kill  \xC2\xB7  3 losses", "the event and the match clock each use the time captured for the save");

	record.EventSeconds = 3724;
	Check(Lines(record).size() == 1, "a future event is hidden");
	record.EventSeconds = 12;
	record.Event = static_cast<Moment>(999);
	Check(Lines(record).size() == 1, "an unknown event leaves the score intact");
	record.Kills = -1;
	Check(Lines(record).empty(), "invalid score totals have no caption");
	record.Kills = 1;
	record.Version++;
	Check(Lines(record).empty(), "an unknown preview format is ignored");
}


void Test_Network_Build_Id()
{
	unsigned int const nov = Pack(26, 11, 0);
	unsigned int const id32 = BuildId::Compose(nov, SaveStamps::Newest, false);
	unsigned int const id64 = BuildId::Compose(nov, SaveStamps::Newest, true);
	Check(id32 != id64 && (id64 & 0x80000000u) != 0 && (id32 & 0x80000000u) == 0, "32-bit and 64-bit builds never match");
	Check((id32 & 0x00FFFFFFu) == nov, "the release number sits in the low 24 bits unchanged");
	Check(BuildId::Compose(nov, SaveStamps::Newest + 1, false) != id32, "a new save stamp changes the build id");
	Check(BuildId::Compose(Pack(26, 12, 0), SaveStamps::Newest, false) != id32, "a new release changes the build id");
	Check(BuildId::Compose(Pack(26, 11, 1), SaveStamps::Newest, false) != id32, "a patch release changes the build id");
	Check(BuildId::Compose(Pack(255, 255, 255), 0x7F, false) == 0x7FFFFFFFu, "the largest release number stays inside 31 bits");
	Check(BuildId::Compose(nov, SaveStamps::Newest, false) == BuildId::Compose(nov, SaveStamps::Newest, false), "the id is repeatable");
}

}


int main()
{
	Test_Stamp_List();
	Test_Emp_Immunity();
	Test_Release_Number_Is_Not_A_Stamp();
	Test_Save_Highlights();
	Test_Network_Build_Id();
	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
