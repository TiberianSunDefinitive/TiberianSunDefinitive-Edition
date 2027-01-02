// Generated from tools/mapeditor/catalog.json by tools/mapeditor/make_catalog.py.
// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "mapcatalog.h"

#include <iterator>

namespace MapCatalog {

namespace {

constexpr Choice kChoices_0[] = {
	{0, "Greater than"},
	{1, "Less than"},
	{2, "Equals"},
	{3, "Not equal"},
	{4, "At least"},
	{5, "At most"},
	{6, "Shares bits with"},
	{7, "Either has bits"},
	{8, "Differs in bits"},
};

constexpr Choice kChoices_1[] = {
	{0, "Reveal shroud and fog"},
	{1, "Reveal shroud only"},
};

constexpr Choice kChoices_2[] = {
	{0, "None"},
	{1, "Anything"},
	{2, "Buildings"},
	{3, "Harvesters and refineries"},
	{4, "Infantry"},
	{5, "Vehicles"},
	{6, "Factories"},
	{7, "Base defenses"},
	{8, "Base threats"},
	{9, "Power plants"},
	{10, "Harvesters"},
};

constexpr Choice kChoices_3[] = {
	{-1, "Instant"},
	{0, "Very slow"},
	{1, "Slow"},
	{2, "Medium"},
	{3, "Fast"},
	{4, "Very fast"},
};

constexpr Choice kChoices_4[] = {
	{0, "Off"},
	{1, "Sweep"},
	{2, "Circle"},
	{3, "Follow"},
	{4, "Hold"},
	{5, "Sweep north"},
	{6, "Sweep east"},
	{7, "Sweep south"},
	{8, "Sweep west"},
};

constexpr Choice kChoices_5[] = {
	{0, "Combat"},
	{1, "Non-combat"},
	{2, "Drop zone"},
	{3, "Base attacked"},
	{4, "Harvester attacked"},
	{5, "Enemy sensed"},
};

constexpr Choice kChoices_6[] = {
	{0, "Light"},
	{1, "Medium"},
	{2, "Heavy"},
	{3, "Extreme"},
};

constexpr Choice kChoices_7[] = {
	{0, "None"},
	{1, "Speech"},
	{2, "Question"},
	{3, "Exclamation"},
};

constexpr Choice kChoices_8[] = {
	{0, "Sleep"},
	{1, "Attack"},
	{2, "Move"},
	{3, "Queue move"},
	{4, "Retreat"},
	{5, "Guard"},
	{6, "Sticky"},
	{7, "Enter"},
	{8, "Capture"},
	{9, "Harvest"},
	{10, "Area guard"},
	{11, "Return"},
	{12, "Stop"},
	{13, "Ambush"},
	{14, "Hunt"},
	{15, "Unload"},
	{16, "Sabotage"},
	{17, "Construction"},
	{18, "Deconstruction"},
	{19, "Repair"},
	{20, "Rescue"},
	{21, "Missile"},
	{22, "Harmless"},
	{23, "Open"},
	{24, "Patrol"},
};

constexpr Choice kChoices_9[] = {
	{0, "Set to"},
	{1, "Add"},
	{2, "Subtract"},
	{3, "Multiply by"},
	{4, "Divide by"},
	{5, "Remainder of"},
	{6, "Negate"},
	{7, "Shift left"},
	{8, "Shift right"},
	{9, "Invert bits"},
	{10, "Toggle bits"},
	{11, "Set bits"},
	{12, "Mask bits"},
	{13, "Maximum of"},
	{14, "Minimum of"},
};

constexpr Choice kChoices_10[] = {
	{0, "Firepower"},
	{1, "Armor"},
	{2, "Ground speed"},
	{3, "Air speed"},
	{4, "Rate of fire"},
	{5, "Cost"},
	{6, "Build time"},
};

constexpr Choice kChoices_11[] = {
	{0, "Keep transports and units"},
	{1, "Keep transports, drop units"},
	{2, "Drop transports, keep units"},
	{3, "Drop transports and units"},
};

constexpr Choice kChoices_12[] = {
	{0, "Idle 1"},
	{1, "Idle 2"},
};

constexpr Choice kChoices_13[] = {
	{0, "North"},
	{1, "North-east"},
	{2, "East"},
	{3, "South-east"},
	{4, "South"},
	{5, "South-west"},
	{6, "West"},
	{7, "North-west"},
};

constexpr Choice kChoices_14[] = {
	{0, "Untrained"},
	{1, "Regular"},
	{2, "Veteran"},
	{3, "Elite"},
};

constexpr Choice kChoices_15[] = {
	{0, "GDI", "GDI"},
	{1, "Nod", "Nod"},
	{2, "Civilian", "Civilian"},
	{3, "Mutant", "Mutant"},
};

constexpr Choice kChoices_16[] = {
	{-1, "Own house"},
};

constexpr Choice kChoices_17[] = {
	{0, "North", "North"},
	{1, "East", "East"},
	{2, "South", "South"},
	{3, "West", "West"},
	{4, "Air", "Air"},
};

constexpr Choice kAI_Conditions[] = {
	{-1, "Always"},
	{0, "Enemy owns"},
	{1, "House owns"},
	{2, "Enemy power yellow"},
	{3, "Enemy power red"},
	{4, "Enemy credits"},
};

constexpr Choice kAI_Compares[] = {
	{0, "Less than"},
	{1, "At most"},
	{2, "Equals"},
	{3, "At least"},
	{4, "Greater than"},
	{5, "Not equal"},
};

constexpr Choice kAI_Sides[] = {
	{0, "All sides"},
	{1, "GDI"},
	{2, "Nod"},
};

constexpr Choice kRepeats[] = {
	{0, "Once"},
	{1, "Once all finish"},
	{2, "Repeating"},
};

constexpr Param kEventParams_1[] = {
	{2, Value::HOUSE, "House", "House whose unit must enter.", {}, true, true, false},
};

constexpr Param kEventParams_3[] = {
	{2, Value::HOUSE, "House", "House that steals funds.", {}, false, false, false},
};

constexpr Param kEventParams_5[] = {
	{2, Value::HOUSE, "House", "House to uncover.", {}, false, false, false},
};

constexpr Param kEventParams_9[] = {
	{2, Value::HOUSE, "House", "House whose units must be gone.", {}, false, false, false},
};

constexpr Param kEventParams_10[] = {
	{2, Value::HOUSE, "House", "House whose buildings must be gone.", {}, false, false, false},
};

constexpr Param kEventParams_11[] = {
	{2, Value::HOUSE, "House", "House that must be wiped out.", {}, false, false, false},
};

constexpr Param kEventParams_12[] = {
	{2, Value::CREDITS, "Credits", "Minimum credits required.", {}, false, false, false},
};

constexpr Param kEventParams_13[] = {
	{2, Value::SECONDS, "Delay", "Time to wait before triggering.", {}, false, false, false},
};

constexpr Param kEventParams_15[] = {
	{2, Value::NUMBER, "Count", "Minimum buildings lost.", {}, false, false, false},
};

constexpr Param kEventParams_16[] = {
	{2, Value::NUMBER, "Count", "Minimum units lost.", {}, false, false, false},
};

constexpr Param kEventParams_19[] = {
	{2, Value::BUILDING, "Building", "Building type to construct.", {}, false, false, false},
};

constexpr Param kEventParams_20[] = {
	{2, Value::UNIT, "Vehicle", "Vehicle type to build.", {}, false, false, false},
};

constexpr Param kEventParams_21[] = {
	{2, Value::INFANTRY, "Infantry", "Infantry type to train.", {}, false, false, false},
};

constexpr Param kEventParams_22[] = {
	{2, Value::AIRCRAFT, "Aircraft", "Aircraft type to build.", {}, false, false, false},
};

constexpr Param kEventParams_23[] = {
	{2, Value::TEAM, "Team", "Team that must leave the map.", {}, false, false, false},
};

constexpr Param kEventParams_24[] = {
	{2, Value::HOUSE, "House", "House whose unit must enter.", {}, true, true, false},
};

constexpr Param kEventParams_25[] = {
	{2, Value::HOUSE, "House", "House whose unit crosses the row.", {}, true, true, false},
};

constexpr Param kEventParams_26[] = {
	{2, Value::HOUSE, "House", "House whose unit crosses the column.", {}, true, true, false},
};

constexpr Param kEventParams_27[] = {
	{2, Value::GLOBAL, "Global", "Global variable to check.", {}, false, false, false},
};

constexpr Param kEventParams_28[] = {
	{2, Value::GLOBAL, "Global", "Global variable to check.", {}, false, false, false},
};

constexpr Param kEventParams_30[] = {
	{2, Value::HOUSE, "House", "House to check for low power.", {}, false, false, false},
};

constexpr Param kEventParams_32[] = {
	{2, Value::BUILDING, "Building", "Building type to look for.", {}, false, false, false},
};

constexpr Param kEventParams_34[] = {
	{2, Value::WAYPOINT, "Waypoint", "Waypoint to approach.", {}, false, false, false},
};

constexpr Param kEventParams_36[] = {
	{2, Value::LOCAL, "Local", "Local variable to check.", {}, false, false, false},
};

constexpr Param kEventParams_37[] = {
	{2, Value::LOCAL, "Local", "Local variable to check.", {}, false, false, false},
};

constexpr Param kEventParams_44[] = {
	{2, Value::HOUSE, "House", "Attacking house.", {}, false, false, false},
};

constexpr Param kEventParams_45[] = {
	{2, Value::NUMBER, "Level", "Light level from 0 to 100.", {}, false, false, false},
};

constexpr Param kEventParams_46[] = {
	{2, Value::NUMBER, "Level", "Light level from 0 to 100.", {}, false, false, false},
};

constexpr Param kEventParams_47[] = {
	{2, Value::SECONDS, "Time", "Elapsed match time.", {}, false, false, false},
};

constexpr Param kEventParams_51[] = {
	{2, Value::SECONDS, "Base delay", "Center of the random delay.", {}, false, false, false},
};

constexpr Param kEventParams_52[] = {
	{2, Value::CREDITS, "Credits", "Maximum credits allowed.", {}, false, false, false},
};

constexpr Param kEventParams_56[] = {
	{2, Value::GLOBAL, "Global", "Global variable to test.", {}, false, false, false},
	{3, Value::CHOICE, "Comparison", "How to compare the two values.", kChoices_0, false, false, false},
	{4, Value::NUMBER, "Number", "Number to compare against.", {}, false, false, false},
};

constexpr Param kEventParams_57[] = {
	{2, Value::GLOBAL, "Global", "First global variable.", {}, false, false, false},
	{3, Value::CHOICE, "Comparison", "How to compare the two values.", kChoices_0, false, false, false},
	{4, Value::GLOBAL, "Other global", "Second global variable.", {}, false, false, false},
};

constexpr Param kEventParams_58[] = {
	{2, Value::GLOBAL, "Global", "Global variable to test.", {}, false, false, false},
	{3, Value::CHOICE, "Comparison", "How to compare the two values.", kChoices_0, false, false, false},
	{4, Value::LOCAL, "Local", "Local variable to compare against.", {}, false, false, false},
};

constexpr Param kEventParams_59[] = {
	{2, Value::GLOBAL, "Global", "Global variable to test.", {}, false, false, false},
	{3, Value::NUMBER, "Number", "Number to match.", {}, false, false, false},
};

constexpr Param kEventParams_60[] = {
	{2, Value::GLOBAL, "Global", "First global variable.", {}, false, false, false},
	{3, Value::GLOBAL, "Other global", "Second global variable.", {}, false, false, false},
};

constexpr Param kEventParams_61[] = {
	{2, Value::GLOBAL, "Global", "Global variable to test.", {}, false, false, false},
	{3, Value::LOCAL, "Local", "Local variable to match.", {}, false, false, false},
};

constexpr Param kEventParams_62[] = {
	{2, Value::GLOBAL, "Global", "Global variable to test.", {}, false, false, false},
	{3, Value::NUMBER, "Number", "Number it must exceed.", {}, false, false, false},
};

constexpr Param kEventParams_63[] = {
	{2, Value::GLOBAL, "Global", "First global variable.", {}, false, false, false},
	{3, Value::GLOBAL, "Other global", "Second global variable.", {}, false, false, false},
};

constexpr Param kEventParams_64[] = {
	{2, Value::GLOBAL, "Global", "Global variable to test.", {}, false, false, false},
	{3, Value::LOCAL, "Local", "Local variable to compare against.", {}, false, false, false},
};

constexpr Param kEventParams_65[] = {
	{2, Value::GLOBAL, "Global", "Global variable to test.", {}, false, false, false},
	{3, Value::NUMBER, "Number", "Number it must stay below.", {}, false, false, false},
};

constexpr Param kEventParams_66[] = {
	{2, Value::GLOBAL, "Global", "First global variable.", {}, false, false, false},
	{3, Value::GLOBAL, "Other global", "Second global variable.", {}, false, false, false},
};

constexpr Param kEventParams_67[] = {
	{2, Value::GLOBAL, "Global", "Global variable to test.", {}, false, false, false},
	{3, Value::LOCAL, "Local", "Local variable to compare against.", {}, false, false, false},
};

constexpr Param kEventParams_68[] = {
	{2, Value::LOCAL, "Local", "Local variable to test.", {}, false, false, false},
	{3, Value::CHOICE, "Comparison", "How to compare the two values.", kChoices_0, false, false, false},
	{4, Value::NUMBER, "Number", "Number to compare against.", {}, false, false, false},
};

constexpr Param kEventParams_69[] = {
	{2, Value::LOCAL, "Local", "Local variable to test.", {}, false, false, false},
	{3, Value::CHOICE, "Comparison", "How to compare the two values.", kChoices_0, false, false, false},
	{4, Value::GLOBAL, "Global", "Global variable to compare against.", {}, false, false, false},
};

constexpr Param kEventParams_70[] = {
	{2, Value::LOCAL, "Local", "First local variable.", {}, false, false, false},
	{3, Value::CHOICE, "Comparison", "How to compare the two values.", kChoices_0, false, false, false},
	{4, Value::LOCAL, "Other local", "Second local variable.", {}, false, false, false},
};

constexpr Param kEventParams_71[] = {
	{2, Value::LOCAL, "Local", "Local variable to test.", {}, false, false, false},
	{3, Value::NUMBER, "Number", "Number to match.", {}, false, false, false},
};

constexpr Param kEventParams_72[] = {
	{2, Value::LOCAL, "Local", "Local variable to test.", {}, false, false, false},
	{3, Value::GLOBAL, "Global", "Global variable to match.", {}, false, false, false},
};

constexpr Param kEventParams_73[] = {
	{2, Value::LOCAL, "Local", "First local variable.", {}, false, false, false},
	{3, Value::LOCAL, "Other local", "Second local variable.", {}, false, false, false},
};

constexpr Param kEventParams_74[] = {
	{2, Value::LOCAL, "Local", "Local variable to test.", {}, false, false, false},
	{3, Value::NUMBER, "Number", "Number it must exceed.", {}, false, false, false},
};

constexpr Param kEventParams_75[] = {
	{2, Value::LOCAL, "Local", "Local variable to test.", {}, false, false, false},
	{3, Value::GLOBAL, "Global", "Global variable to compare against.", {}, false, false, false},
};

constexpr Param kEventParams_76[] = {
	{2, Value::LOCAL, "Local", "First local variable.", {}, false, false, false},
	{3, Value::LOCAL, "Other local", "Second local variable.", {}, false, false, false},
};

constexpr Param kEventParams_77[] = {
	{2, Value::LOCAL, "Local", "Local variable to test.", {}, false, false, false},
	{3, Value::NUMBER, "Number", "Number it must stay below.", {}, false, false, false},
};

constexpr Param kEventParams_78[] = {
	{2, Value::LOCAL, "Local", "Local variable to test.", {}, false, false, false},
	{3, Value::GLOBAL, "Global", "Global variable to compare against.", {}, false, false, false},
};

constexpr Param kEventParams_79[] = {
	{2, Value::LOCAL, "Local", "First local variable.", {}, false, false, false},
	{3, Value::LOCAL, "Other local", "Second local variable.", {}, false, false, false},
};

constexpr Param kEventParams_80[] = {
	{2, Value::BUILDING, "Building", "Building type that must be absent.", {}, false, false, false},
};

constexpr Entry kEvents[] = {
	{0, "No event", "Never happens.", {}, 0, true},
	{1, "Entered by house", "Happens when a unit of the chosen house enters the attached cell or building.", kEventParams_1, 0, false},
	{2, "Spied upon", "Unused event that never happens.", {}, 0, true},
	{3, "Thieved by house", "Unused event that never happens.", kEventParams_3, 0, true},
	{4, "Discovered by player", "Happens when the player uncovers the attached object or cell from shroud.", {}, 0, false},
	{5, "House discovered", "Happens once the chosen house has been revealed from shroud.", kEventParams_5, 0, false},
	{6, "Attacked by any house", "Happens when the attached object takes combat damage from an enemy.", {}, 0, false},
	{7, "Destroyed by any house", "Happens when the attached object is destroyed in combat.", {}, 0, false},
	{8, "Any event", "Always true whenever checked.", {}, 0, false},
	{9, "All units destroyed", "Happens when the chosen house has no vehicles or infantry left.", kEventParams_9, 0, false},
	{10, "All buildings destroyed", "Happens when the chosen house has no buildings left.", kEventParams_10, 0, false},
	{11, "Everything destroyed", "Happens when the chosen house has no buildings, vehicles, or infantry left.", kEventParams_11, 0, false},
	{12, "Credits at least", "Happens when the trigger house has at least this many credits.", kEventParams_12, 0, false},
	{13, "Elapsed time", "Happens after this many seconds pass on the trigger timer.", kEventParams_13, 0, false},
	{14, "Mission timer expired", "Happens when the mission countdown timer reaches zero.", {}, 0, false},
	{15, "Buildings lost", "Happens when the trigger house has lost at least this many buildings.", kEventParams_15, 0, false},
	{16, "Units lost", "Happens when the trigger house has lost at least this many units.", kEventParams_16, 0, false},
	{17, "No factories left", "Happens when the trigger house has no standing production buildings left.", {}, 0, false},
	{18, "Civilians evacuated", "Unused event that never happens.", {}, 0, true},
	{19, "Building built", "Happens when the trigger house finishes building this structure.", kEventParams_19, 0, false},
	{20, "Vehicle built", "Happens when the trigger house finishes building this vehicle.", kEventParams_20, 0, false},
	{21, "Infantry built", "Happens when the trigger house finishes training this infantry.", kEventParams_21, 0, false},
	{22, "Aircraft built", "Happens when the trigger house finishes building this aircraft.", kEventParams_22, 0, false},
	{23, "Team leaves map", "Happens when the chosen team leaves the map.", kEventParams_23, 1, false},
	{24, "Zone entered by house", "Happens when a unit of the chosen house enters the same area as the attached cell.", kEventParams_24, 0, false},
	{25, "Crosses horizontal line", "Happens when a unit of the chosen house reaches the attached cell's row.", kEventParams_25, 0, false},
	{26, "Crosses vertical line", "Happens when a unit of the chosen house reaches the attached cell's column.", kEventParams_26, 0, false},
	{27, "Global is set", "Happens while the chosen global variable is set.", kEventParams_27, 0, false},
	{28, "Global is clear", "Happens while the chosen global variable is clear.", kEventParams_28, 0, false},
	{29, "Destroyed (not entered)", "Happens when the attached object is destroyed by anything other than infiltration.", {}, 0, false},
	{30, "Low power", "Happens while the chosen house does not have enough power.", kEventParams_30, 0, false},
	{31, "Bridge destroyed", "Happens when the bridge over the attached cell is destroyed.", {}, 0, false},
	{32, "Building exists", "Happens while the trigger house owns at least one building of this type.", kEventParams_32, 0, false},
	{33, "Selected by player", "Happens when the player selects the attached object.", {}, 0, false},
	{34, "Comes near waypoint", "Happens when the attached object moves within 5 cells of the waypoint.", kEventParams_34, 0, false},
	{35, "Enemy in spotlight", "Happens when an enemy enters the attached building's spotlight.", {}, 0, false},
	{36, "Local is set", "Happens while the chosen local variable is set.", kEventParams_36, 0, false},
	{37, "Local is clear", "Happens while the chosen local variable is clear.", kEventParams_37, 0, false},
	{38, "First damaged (combat)", "Happens the first time the attached object takes combat damage.", {}, 0, false},
	{39, "Half health (combat)", "Happens when combat damage brings the attached object to yellow health.", {}, 0, false},
	{40, "Quarter health (combat)", "Happens when combat damage brings the attached object to red health.", {}, 0, false},
	{41, "First damaged (any)", "Happens the first time the attached object takes damage from any cause.", {}, 0, false},
	{42, "Half health (any)", "Happens when damage from any cause brings the attached object to yellow health.", {}, 0, false},
	{43, "Quarter health (any)", "Happens when damage from any cause brings the attached object to red health.", {}, 0, false},
	{44, "Attacked by house", "Happens when a unit of the chosen house attacks the attached object.", kEventParams_44, 0, false},
	{45, "Ambient light at most", "Happens while the map's ambient light is at or below this level.", kEventParams_45, 0, false},
	{46, "Ambient light at least", "Happens while the map's ambient light is at or above this level.", kEventParams_46, 0, false},
	{47, "Scenario time elapsed", "Happens once the match has run for at least this many seconds.", kEventParams_47, 0, false},
	{48, "Destroyed by anything", "Happens when the attached object is destroyed for any reason.", {}, 0, false},
	{49, "Unit picks up crate", "Happens when the attached unit picks up a crate.", {}, 0, false},
	{50, "Any crate picked up", "Happens whenever any unit picks up a crate.", {}, 0, false},
	{51, "Random delay", "Happens after a random time between half and one and a half times the delay.", kEventParams_51, 0, false},
	{52, "Credits at most", "Happens when the trigger house has at most this many credits.", kEventParams_52, 0, false},
	{53, "Paralyzed", "Happens when the attached object is disabled by an EMP pulse or web.", {}, 0, false},
	{54, "Enemy in spotlight (repeat)", "Happens each time an enemy is inside the attached building's spotlight.", {}, 0, false},
	{55, "Limped", "Happens when a limpet drone attaches to the attached unit.", {}, 0, false},
	{56, "Global compares to number", "Happens while the comparison between a global variable and a number holds.", kEventParams_56, 4, false},
	{57, "Global compares to global", "Happens while the comparison between two global variables holds.", kEventParams_57, 4, false},
	{58, "Global compares to local", "Happens while the comparison between a global and a local variable holds.", kEventParams_58, 4, false},
	{59, "Global equals number", "Happens while a global variable equals the given number.", kEventParams_59, 3, false},
	{60, "Global equals global", "Happens while two global variables have the same value.", kEventParams_60, 3, false},
	{61, "Global equals local", "Happens while a global variable and a local variable have the same value.", kEventParams_61, 3, false},
	{62, "Global above number", "Happens while a global variable is greater than the given number.", kEventParams_62, 3, false},
	{63, "Global above global", "Happens while the first global variable is greater than the second.", kEventParams_63, 3, false},
	{64, "Global above local", "Happens while a global variable is greater than a local variable.", kEventParams_64, 3, false},
	{65, "Global below number", "Happens while a global variable is less than the given number.", kEventParams_65, 3, false},
	{66, "Global below global", "Happens while the first global variable is less than the second.", kEventParams_66, 3, false},
	{67, "Global below local", "Happens while a global variable is less than a local variable.", kEventParams_67, 3, false},
	{68, "Local compares to number", "Happens while the comparison between a local variable and a number holds.", kEventParams_68, 4, false},
	{69, "Local compares to global", "Happens while the comparison between a local and a global variable holds.", kEventParams_69, 4, false},
	{70, "Local compares to local", "Happens while the comparison between two local variables holds.", kEventParams_70, 4, false},
	{71, "Local equals number", "Happens while a local variable equals the given number.", kEventParams_71, 3, false},
	{72, "Local equals global", "Happens while a local variable and a global variable have the same value.", kEventParams_72, 3, false},
	{73, "Local equals local", "Happens while two local variables have the same value.", kEventParams_73, 3, false},
	{74, "Local above number", "Happens while a local variable is greater than the given number.", kEventParams_74, 3, false},
	{75, "Local above global", "Happens while a local variable is greater than a global variable.", kEventParams_75, 3, false},
	{76, "Local above local", "Happens while the first local variable is greater than the second.", kEventParams_76, 3, false},
	{77, "Local below number", "Happens while a local variable is less than the given number.", kEventParams_77, 3, false},
	{78, "Local below global", "Happens while a local variable is less than a global variable.", kEventParams_78, 3, false},
	{79, "Local below local", "Happens while the first local variable is less than the second.", kEventParams_79, 3, false},
	{80, "Building does not exist", "Happens while the trigger house owns no buildings of this type.", kEventParams_80, 0, false},
};

constexpr Param kActionParams_1[] = {
	{2, Value::HOUSE, "House", "Winning house.", {}, false, false, false},
};

constexpr Param kActionParams_2[] = {
	{2, Value::HOUSE, "House", "Losing house.", {}, false, false, false},
};

constexpr Param kActionParams_3[] = {
	{2, Value::HOUSE, "House", "Computer house to start.", {}, false, false, false},
};

constexpr Param kActionParams_4[] = {
	{2, Value::TEAM, "Team", "Team to assemble.", {}, false, false, false},
};

constexpr Param kActionParams_5[] = {
	{2, Value::TEAM, "Team", "Team to disband.", {}, false, false, false},
};

constexpr Param kActionParams_6[] = {
	{2, Value::HOUSE, "House", "House whose units hunt.", {}, false, false, false},
};

constexpr Param kActionParams_7[] = {
	{2, Value::TEAM, "Team", "Reinforcement team to send.", {}, false, false, false},
};

constexpr Param kActionParams_8[] = {
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Where the flare appears.", {}, false, false, false},
};

constexpr Param kActionParams_9[] = {
	{2, Value::HOUSE, "House", "House to sell off.", {}, false, false, false},
};

constexpr Param kActionParams_10[] = {
	{2, Value::MOVIE, "Movie", "Movie to play.", {}, false, false, false},
};

constexpr Param kActionParams_11[] = {
	{2, Value::TEXT, "Text", "Message text to show.", {}, false, false, false},
	{3, Value::COLOUR, "Color", "Optional message color.", {}, false, false, true},
	{4, Value::SECONDS, "Duration", "Optional time the message stays on screen.", {}, false, false, true},
};

constexpr Param kActionParams_12[] = {
	{2, Value::TRIGGER, "Trigger", "Trigger to delete.", {}, false, false, false},
};

constexpr Param kActionParams_13[] = {
	{2, Value::HOUSE, "House", "Computer house to alert.", {}, false, false, false},
};

constexpr Param kActionParams_14[] = {
	{2, Value::HOUSE, "House", "New owner of the objects.", {}, false, false, false},
};

constexpr Param kActionParams_16[] = {
	{2, Value::CHOICE, "Mode", "Whether fog of war is lifted too.", kChoices_1, false, false, true},
};

constexpr Param kActionParams_17[] = {
	{2, Value::WAYPOINT, "Waypoint", "Center of the revealed area.", {}, false, false, false},
};

constexpr Param kActionParams_18[] = {
	{2, Value::WAYPOINT, "Waypoint", "Waypoint inside the area to reveal.", {}, false, false, false},
};

constexpr Param kActionParams_19[] = {
	{2, Value::SOUND, "Sound", "Sound effect to play.", {}, false, false, false},
};

constexpr Param kActionParams_20[] = {
	{2, Value::THEME, "Music", "Music track to play.", {}, false, false, false},
};

constexpr Param kActionParams_21[] = {
	{2, Value::SPEECH, "Speech", "EVA line to speak.", {}, false, false, false},
};

constexpr Param kActionParams_22[] = {
	{2, Value::TRIGGER, "Trigger", "Trigger to run.", {}, false, false, false},
};

constexpr Param kActionParams_25[] = {
	{2, Value::SECONDS, "Seconds", "Time to add.", {}, false, false, false},
};

constexpr Param kActionParams_26[] = {
	{2, Value::SECONDS, "Seconds", "Time to subtract.", {}, false, false, false},
};

constexpr Param kActionParams_27[] = {
	{2, Value::SECONDS, "Seconds", "Starting time on the clock.", {}, false, false, false},
};

constexpr Param kActionParams_28[] = {
	{2, Value::GLOBAL, "Global", "Global variable to set.", {}, false, false, false},
};

constexpr Param kActionParams_29[] = {
	{2, Value::GLOBAL, "Global", "Global variable to clear.", {}, false, false, false},
};

constexpr Param kActionParams_30[] = {
	{2, Value::YESNO, "Enable", "Whether automatic base building is on.", {}, false, false, false},
};

constexpr Param kActionParams_33[] = {
	{2, Value::SUPERWEAPON, "Superweapon", "Superweapon to grant.", {}, false, false, false},
};

constexpr Param kActionParams_34[] = {
	{2, Value::SUPERWEAPON, "Superweapon", "Superweapon to grant.", {}, false, false, false},
};

constexpr Param kActionParams_35[] = {
	{2, Value::CHOICE, "Targets", "Target category to favor.", kChoices_2, false, false, false},
};

constexpr Param kActionParams_36[] = {
	{2, Value::HOUSE, "House", "House receiving the forces.", {}, false, false, false},
};

constexpr Param kActionParams_37[] = {
	{2, Value::HOUSE, "House", "House to ally with.", {}, false, false, false},
};

constexpr Param kActionParams_38[] = {
	{2, Value::HOUSE, "House", "House to turn hostile.", {}, false, false, false},
};

constexpr Param kActionParams_39[] = {
	{2, Value::NUMBER, "Zoom", "Unused zoom level.", {}, false, false, false},
};

constexpr Param kActionParams_40[] = {
	{3, Value::NUMBER, "Left", "Left column of the playable area.", {}, false, false, false},
	{4, Value::NUMBER, "Top", "Top row of the playable area.", {}, false, false, false},
	{5, Value::NUMBER, "Width", "Width in cells.", {}, false, false, false},
	{6, Value::NUMBER, "Height", "Height in cells.", {}, false, false, false},
};

constexpr Param kActionParams_41[] = {
	{2, Value::ANIMATION, "Animation", "Animation to play.", {}, false, false, false},
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Where to play it.", {}, false, false, false},
};

constexpr Param kActionParams_42[] = {
	{2, Value::WEAPON, "Weapon", "Weapon whose blast fires.", {}, false, false, false},
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Where the blast hits.", {}, false, false, false},
};

constexpr Param kActionParams_43[] = {
	{2, Value::VOXEL_ANIMATION, "Meteor", "Meteor effect to spawn.", {}, false, false, false},
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Impact waypoint.", {}, false, false, false},
};

constexpr Param kActionParams_44[] = {
	{2, Value::SECONDS, "Duration", "How long the storm lasts.", {}, false, false, false},
};

constexpr Param kActionParams_48[] = {
	{2, Value::CHOICE, "Speed", "How fast the camera scrolls.", kChoices_3, false, false, false},
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Where to center the view.", {}, false, false, false},
};

constexpr Param kActionParams_52[] = {
	{2, Value::CHOICE, "Behavior", "Spotlight motion pattern.", kChoices_4, false, false, false},
};

constexpr Param kActionParams_53[] = {
	{2, Value::TRIGGER, "Trigger", "Trigger to enable.", {}, false, false, false},
};

constexpr Param kActionParams_54[] = {
	{2, Value::TRIGGER, "Trigger", "Trigger to disable.", {}, false, false, false},
};

constexpr Param kActionParams_55[] = {
	{2, Value::CHOICE, "Alert", "Kind of radar ping.", kChoices_5, false, false, false},
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Where the ping appears.", {}, false, false, false},
};

constexpr Param kActionParams_56[] = {
	{2, Value::LOCAL, "Local", "Local variable to set.", {}, false, false, false},
};

constexpr Param kActionParams_57[] = {
	{2, Value::LOCAL, "Local", "Local variable to clear.", {}, false, false, false},
};

constexpr Param kActionParams_58[] = {
	{2, Value::CHOICE, "Intensity", "How many meteors fall.", kChoices_6, false, false, false},
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Center of the shower.", {}, false, false, false},
};

constexpr Param kActionParams_59[] = {
	{2, Value::WAYPOINT, "Waypoint", "Center of the cleared area.", {}, false, false, false},
};

constexpr Param kActionParams_63[] = {
	{2, Value::WAYPOINT, "Waypoint", "Center of the blasts.", {}, false, false, false},
};

constexpr Param kActionParams_64[] = {
	{2, Value::WAYPOINT, "Waypoint", "Where the light flashes.", {}, false, false, false},
};

constexpr Param kActionParams_65[] = {
	{2, Value::WAYPOINT, "Waypoint", "Where the light flashes.", {}, false, false, false},
};

constexpr Param kActionParams_66[] = {
	{2, Value::WAYPOINT, "Waypoint", "Where the light flashes.", {}, false, false, false},
};

constexpr Param kActionParams_70[] = {
	{2, Value::TAG, "Tag", "Tag to delete.", {}, false, false, false},
};

constexpr Param kActionParams_71[] = {
	{2, Value::FLOAT_BITS, "Step", "Change in light per step.", {}, false, false, false},
};

constexpr Param kActionParams_72[] = {
	{2, Value::FLOAT_BITS, "Rate", "Minutes between fade steps.", {}, false, false, false},
};

constexpr Param kActionParams_73[] = {
	{2, Value::NUMBER, "Level", "Target light level from 0 to 100.", {}, false, false, false},
};

constexpr Param kActionParams_74[] = {
	{2, Value::HOUSE, "House", "Computer house to enable.", {}, false, false, false},
};

constexpr Param kActionParams_75[] = {
	{2, Value::HOUSE, "House", "Computer house to pause.", {}, false, false, false},
};

constexpr Param kActionParams_76[] = {
	{2, Value::NUMBER, "Percent", "Chance from 0 to 100.", {}, false, false, false},
};

constexpr Param kActionParams_77[] = {
	{2, Value::NUMBER, "Percent", "Share from 0 to 100.", {}, false, false, false},
};

constexpr Param kActionParams_78[] = {
	{2, Value::NUMBER, "Percent", "Share from 0 to 100.", {}, false, false, false},
};

constexpr Param kActionParams_79[] = {
	{2, Value::NUMBER, "Percent", "Share from 0 to 100.", {}, false, false, false},
};

constexpr Param kActionParams_80[] = {
	{2, Value::TEAM, "Team", "Reinforcement team to send.", {}, false, false, false},
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Arrival waypoint.", {}, false, false, false},
};

constexpr Param kActionParams_84[] = {
	{2, Value::NUMBER, "Group", "Group number to wake.", {}, false, false, false},
};

constexpr Param kActionParams_85[] = {
	{2, Value::YESNO, "Enable", "Whether veins spread.", {}, false, false, false},
};

constexpr Param kActionParams_86[] = {
	{2, Value::YESNO, "Enable", "Whether Tiberium grows.", {}, false, false, false},
};

constexpr Param kActionParams_87[] = {
	{2, Value::YESNO, "Enable", "Whether cracked ice freezes back.", {}, false, false, false},
};

constexpr Param kActionParams_88[] = {
	{2, Value::PARTICLE, "Particles", "Particle effect to spawn.", {}, false, false, false},
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Where to spawn it.", {}, false, false, false},
};

constexpr Param kActionParams_89[] = {
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Cell to clear.", {}, false, false, false},
};

constexpr Param kActionParams_90[] = {
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Strike waypoint.", {}, false, false, false},
};

constexpr Param kActionParams_94[] = {
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Target waypoint.", {}, false, false, false},
};

constexpr Param kActionParams_95[] = {
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Target waypoint.", {}, false, false, false},
};

constexpr Param kActionParams_96[] = {
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Target waypoint.", {}, false, false, false},
};

constexpr Param kActionParams_98[] = {
	{2, Value::SOUND, "Sound", "Sound effect to play.", {}, false, false, false},
};

constexpr Param kActionParams_99[] = {
	{2, Value::SOUND, "Sound", "Sound effect to play.", {}, false, false, false},
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Where the sound plays.", {}, false, false, false},
};

constexpr Param kActionParams_100[] = {
	{2, Value::MOVIE, "Movie", "Transmission movie to play.", {}, false, false, false},
};

constexpr Param kActionParams_101[] = {
	{2, Value::TEAM, "Team", "Team to flash.", {}, false, false, false},
	{7, Value::FRAMES, "Duration", "How long the team flashes.", {}, false, false, false},
};

constexpr Param kActionParams_104[] = {
	{2, Value::NUMBER, "Group", "Group number to assign.", {}, false, false, false},
};

constexpr Param kActionParams_105[] = {
	{2, Value::TEAM, "Team", "Team to mark, or none to clear.", {}, false, false, true},
	{7, Value::CHOICE, "Bubble", "Bubble icon to show.", kChoices_7, false, false, true},
};

constexpr Param kActionParams_106[] = {
	{2, Value::HOUSE, "House", "House whose credits change.", {}, false, false, false},
	{3, Value::CREDITS, "Credits", "Amount to add, or negative to remove.", {}, false, false, false},
};

constexpr Param kActionParams_109[] = {
	{2, Value::HOUSE, "House", "Owner of the new building.", {}, false, false, false},
	{3, Value::BUILDING, "Building", "Building type to place.", {}, false, false, false},
	{4, Value::YESNO, "Force", "Skip buildup and ignore ground checks.", {}, false, false, false},
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Where to place the building.", {}, false, false, false},
};

constexpr Param kActionParams_110[] = {
	{2, Value::HOUSE, "House", "House to eliminate.", {}, false, false, false},
};

constexpr Param kActionParams_116[] = {
	{2, Value::CHOICE, "Mission", "Mission to assign.", kChoices_8, false, false, false},
};

constexpr Param kActionParams_117[] = {
	{2, Value::HOUSE, "House", "House to treat as ally.", {}, false, false, false},
};

constexpr Param kActionParams_118[] = {
	{2, Value::HOUSE, "House", "House to declare war on.", {}, false, false, false},
};

constexpr Param kActionParams_119[] = {
	{2, Value::GLOBAL, "Global", "Global variable to change.", {}, false, false, false},
	{3, Value::CHOICE, "Operation", "Calculation to apply.", kChoices_9, false, false, false},
	{4, Value::NUMBER, "Number", "Number used in the calculation.", {}, false, false, false},
};

constexpr Param kActionParams_120[] = {
	{2, Value::GLOBAL, "Global", "Global variable to change.", {}, false, false, false},
	{3, Value::CHOICE, "Operation", "Calculation to apply.", kChoices_9, false, false, false},
	{4, Value::GLOBAL, "Other global", "Global variable used in the calculation.", {}, false, false, false},
};

constexpr Param kActionParams_121[] = {
	{2, Value::GLOBAL, "Global", "Global variable to change.", {}, false, false, false},
	{3, Value::CHOICE, "Operation", "Calculation to apply.", kChoices_9, false, false, false},
	{4, Value::LOCAL, "Local", "Local variable used in the calculation.", {}, false, false, false},
};

constexpr Param kActionParams_122[] = {
	{2, Value::GLOBAL, "Global", "Global variable to raise.", {}, false, false, false},
};

constexpr Param kActionParams_123[] = {
	{2, Value::GLOBAL, "Global", "Global variable to lower.", {}, false, false, false},
};

constexpr Param kActionParams_124[] = {
	{2, Value::LOCAL, "Local", "Local variable to change.", {}, false, false, false},
	{3, Value::CHOICE, "Operation", "Calculation to apply.", kChoices_9, false, false, false},
	{4, Value::NUMBER, "Number", "Number used in the calculation.", {}, false, false, false},
};

constexpr Param kActionParams_125[] = {
	{2, Value::LOCAL, "Local", "Local variable to change.", {}, false, false, false},
	{3, Value::CHOICE, "Operation", "Calculation to apply.", kChoices_9, false, false, false},
	{4, Value::GLOBAL, "Global", "Global variable used in the calculation.", {}, false, false, false},
};

constexpr Param kActionParams_126[] = {
	{2, Value::LOCAL, "Local", "Local variable to change.", {}, false, false, false},
	{3, Value::CHOICE, "Operation", "Calculation to apply.", kChoices_9, false, false, false},
	{4, Value::LOCAL, "Other local", "Local variable used in the calculation.", {}, false, false, false},
};

constexpr Param kActionParams_127[] = {
	{2, Value::LOCAL, "Local", "Local variable to raise.", {}, false, false, false},
};

constexpr Param kActionParams_128[] = {
	{2, Value::LOCAL, "Local", "Local variable to lower.", {}, false, false, false},
};

constexpr Param kActionParams_129[] = {
	{2, Value::GLOBAL, "Global", "Global variable to set.", {}, false, false, false},
	{3, Value::NUMBER, "Lowest", "Lowest possible number.", {}, false, false, false},
	{4, Value::NUMBER, "Highest", "Highest possible number.", {}, false, false, false},
};

constexpr Param kActionParams_130[] = {
	{2, Value::LOCAL, "Local", "Local variable to set.", {}, false, false, false},
	{3, Value::NUMBER, "Lowest", "Lowest possible number.", {}, false, false, false},
	{4, Value::NUMBER, "Highest", "Highest possible number.", {}, false, false, false},
};

constexpr Param kActionParams_131[] = {
	{2, Value::GLOBAL, "Global", "Global variable to display.", {}, false, false, false},
};

constexpr Param kActionParams_132[] = {
	{2, Value::LOCAL, "Local", "Local variable to display.", {}, false, false, false},
};

constexpr Param kActionParams_133[] = {
	{2, Value::TEXT, "Text", "Message text or template.", {}, false, false, false},
	{3, Value::COLOUR, "Color", "Optional banner color.", {}, false, false, true},
};

constexpr Param kActionParams_135[] = {
	{2, Value::CHOICE, "Bonus", "House stat to adjust.", kChoices_10, false, false, false},
	{3, Value::NUMBER, "Percent", "Percentage points to add or subtract.", {}, false, false, false},
};

constexpr Param kActionParams_136[] = {
	{2, Value::YESNO, "Force", "Skip the building, power, and recharge checks.", {}, false, false, false},
};

constexpr Param kActionParams_137[] = {
	{7, Value::WAYPOINT_LETTER, "Waypoint", "Waypoint whose sounds stop.", {}, false, false, false},
};

constexpr Param kActionParams_138[] = {
	{2, Value::SOUND, "Sound", "Sound effect to attach.", {}, false, false, false},
};

constexpr Param kActionParams_140[] = {
	{2, Value::COLOUR_NAME, "Color", "Color scheme for the trigger house.", {}, false, false, false},
};

constexpr Entry kActions[] = {
	{0, "No action", "Does nothing.", {}, 0, true},
	{1, "Winner is", "Declares the chosen house the winner and ends the mission.", kActionParams_1, 0, false},
	{2, "Loser is", "Declares the chosen house defeated and ends the mission.", kActionParams_2, 0, false},
	{3, "Begin production", "Starts factory production for the chosen computer house.", kActionParams_3, 0, false},
	{4, "Create team", "Forms a team from existing recruitable units without spawning new ones.", kActionParams_4, 1, false},
	{5, "Destroy team", "Disbands all active copies of the team while leaving its units alive.", kActionParams_5, 1, false},
	{6, "All to hunt", "Sends every unit of the chosen house out to hunt enemies.", kActionParams_6, 0, false},
	{7, "Reinforcements", "Sends the chosen team onto the map from its own starting point.", kActionParams_7, 1, false},
	{8, "Drop zone flare", "Drops a signal flare at the chosen waypoint without lifting shroud.", kActionParams_8, 0, false},
	{9, "Fire sale", "Makes the chosen house sell all its buildings and attack with everything.", kActionParams_9, 0, false},
	{10, "Play movie", "Pauses the battle and plays a full-screen movie.", kActionParams_10, 0, false},
	{11, "Show text", "Shows a message on screen with optional color and duration.", kActionParams_11, 0, false},
	{12, "Destroy trigger", "Permanently deletes the chosen trigger so it can no longer run.", kActionParams_12, 2, false},
	{13, "Autocreate begins", "Allows the chosen computer house to build automatic attack teams.", kActionParams_13, 0, false},
	{14, "Change house", "Gives attached objects to the chosen house.", kActionParams_14, 0, false},
	{15, "Allow win", "Holds back victory until the tag carrying this action is destroyed.", {}, 0, false},
	{16, "Reveal entire map", "Reveals the whole battlefield to the player.", kActionParams_16, 0, false},
	{17, "Reveal around waypoint", "Lifts shroud in a circle around the chosen waypoint.", kActionParams_17, 0, false},
	{18, "Reveal zone", "Reveals the entire ground area connected to the chosen waypoint.", kActionParams_18, 0, false},
	{19, "Play sound", "Plays a sound effect everywhere on the map.", kActionParams_19, 6, false},
	{20, "Play music", "Queues a music track to play next.", kActionParams_20, 7, false},
	{21, "Play speech", "Plays an EVA voice announcement.", kActionParams_21, 5, false},
	{22, "Force trigger", "Runs the chosen trigger right away, skipping its events.", kActionParams_22, 2, false},
	{23, "Start mission timer", "Starts the mission countdown timer and announces it.", {}, 0, false},
	{24, "Stop mission timer", "Stops the mission countdown timer and announces it.", {}, 0, false},
	{25, "Extend mission timer", "Adds seconds to the mission countdown timer.", kActionParams_25, 0, false},
	{26, "Shorten mission timer", "Subtracts seconds from the mission countdown timer.", kActionParams_26, 0, false},
	{27, "Set mission timer", "Sets the mission countdown timer and starts it running.", kActionParams_27, 0, false},
	{28, "Set global", "Turns the chosen global variable on.", kActionParams_28, 0, false},
	{29, "Clear global", "Turns the chosen global variable off.", kActionParams_29, 0, false},
	{30, "Auto base building", "Turns automatic base expansion on or off for the trigger house.", kActionParams_30, 0, false},
	{31, "Grow shroud", "Moves map shroud inward by one cell.", {}, 0, false},
	{32, "Destroy attached", "Blows up every attached object and damages bridges on attached cells.", {}, 0, false},
	{33, "Grant one-shot superweapon", "Gives the trigger house a single-use superweapon.", kActionParams_33, 0, false},
	{34, "Grant repeating superweapon", "Permanently gives the trigger house a recharging superweapon.", kActionParams_34, 0, false},
	{35, "Set preferred target", "Chooses what kind of targets the trigger house prefers to attack.", kActionParams_35, 0, false},
	{36, "All change house", "Transfers every unit and building of the trigger house to another house.", kActionParams_36, 0, false},
	{37, "Make ally", "Forms a mutual alliance between the trigger house and the chosen house.", kActionParams_37, 0, false},
	{38, "Make enemy", "Declares war both ways between the trigger house and the chosen house.", kActionParams_38, 0, false},
	{39, "Change radar zoom", "Unused action that does nothing.", kActionParams_39, 0, true},
	{40, "Resize playable area", "Changes the playable map border to the given rectangle.", kActionParams_40, 0, false},
	{41, "Play animation", "Plays a visual animation at the chosen waypoint.", kActionParams_41, 0, false},
	{42, "Weapon explosion", "Detonates the chosen weapon's blast at the waypoint.", kActionParams_42, 0, false},
	{43, "Meteor impact", "Drops a meteor at the waypoint and announces a meteor storm.", kActionParams_43, 0, false},
	{44, "Start ion storm", "Starts an ion storm lasting this many seconds.", kActionParams_44, 0, false},
	{45, "Stop ion storm", "Ends an active ion storm.", {}, 0, false},
	{46, "Lock player input", "Locks out player controls during a scripted sequence.", {}, 0, false},
	{47, "Unlock player input", "Gives control back to the player.", {}, 0, false},
	{48, "Center camera", "Scrolls the camera to the chosen waypoint.", kActionParams_48, 0, false},
	{49, "Zoom camera in", "Zooms the camera in close and locks player input.", {}, 0, false},
	{50, "Zoom camera out", "Returns the camera to normal zoom and restores control.", {}, 0, false},
	{51, "Reshroud entire map", "Covers the whole map with shroud again.", {}, 0, false},
	{52, "Spotlight behavior", "Changes how attached spotlights sweep or track.", kActionParams_52, 0, false},
	{53, "Enable trigger", "Turns the chosen trigger on.", kActionParams_53, 2, false},
	{54, "Disable trigger", "Turns the chosen trigger off.", kActionParams_54, 2, false},
	{55, "Create radar alert", "Shows a radar ping at the chosen waypoint.", kActionParams_55, 0, false},
	{56, "Set local", "Turns the chosen local variable on.", kActionParams_56, 0, false},
	{57, "Clear local", "Turns the chosen local variable off.", kActionParams_57, 0, false},
	{58, "Meteor shower", "Rains meteors around the waypoint and announces a meteor storm.", kActionParams_58, 0, false},
	{59, "Reduce Tiberium", "Shrinks Tiberium patches around the chosen waypoint.", kActionParams_59, 0, false},
	{60, "Sell attached buildings", "Sells every active attached building.", {}, 0, false},
	{61, "Power off attached", "Shuts down power on every active attached building.", {}, 0, false},
	{62, "Power on attached", "Restores power to every active attached building.", {}, 0, false},
	{63, "Explosion damage", "Triggers explosive damage around the waypoint and damages bridges there.", kActionParams_63, 0, false},
	{64, "Small light flash", "Flashes a small burst of light at the waypoint without dealing damage.", kActionParams_64, 0, false},
	{65, "Medium light flash", "Flashes a medium burst of light at the waypoint without dealing damage.", kActionParams_65, 0, false},
	{66, "Large light flash", "Flashes a bright burst of light at the waypoint without dealing damage.", kActionParams_66, 0, false},
	{67, "Announce win", "Declares player victory right away.", {}, 0, false},
	{68, "Announce lose", "Declares player defeat right away.", {}, 0, false},
	{69, "End scenario now", "Ends the scenario immediately.", {}, 0, false},
	{70, "Destroy tag", "Deletes the chosen tag and detaches it from every object and cell.", kActionParams_70, 3, false},
	{71, "Ambient fade step", "Sets how far ambient light moves on each fade step.", kActionParams_71, 0, false},
	{72, "Ambient fade rate", "Sets how often ambient light steps toward its target.", kActionParams_72, 0, false},
	{73, "Set ambient light", "Starts fading the map's ambient light to the chosen level.", kActionParams_73, 0, false},
	{74, "Begin AI triggers", "Turns AI build triggers on for the chosen house.", kActionParams_74, 0, false},
	{75, "Stop AI triggers", "Turns AI build triggers off for the chosen house.", kActionParams_75, 0, false},
	{76, "AI trigger team ratio", "Sets the chance percentage that the trigger house picks AI trigger teams.", kActionParams_76, 0, false},
	{77, "Team aircraft ratio", "Sets the share of aircraft the trigger house reserves for teams.", kActionParams_77, 0, false},
	{78, "Team infantry ratio", "Sets the share of infantry the trigger house reserves for teams.", kActionParams_78, 0, false},
	{79, "Team vehicle ratio", "Sets the share of vehicles the trigger house reserves for teams.", kActionParams_79, 0, false},
	{80, "Reinforcements at waypoint", "Sends the chosen team as reinforcements arriving at the waypoint.", kActionParams_80, 1, false},
	{81, "Wake up attached", "Wakes attached sleeping or harmless units into guard mode.", {}, 0, false},
	{82, "Wake up enemy sleepers", "Wakes all sleeping units belonging to other houses into guard mode.", {}, 0, false},
	{83, "Wake up own harmless", "Wakes all harmless units of the trigger house into guard mode.", {}, 0, false},
	{84, "Wake up group", "Wakes all sleeping or harmless units in the chosen group into guard mode.", kActionParams_84, 0, false},
	{85, "Set vein growth", "Turns vein spread on or off across the map.", kActionParams_85, 0, false},
	{86, "Set Tiberium growth", "Turns Tiberium growth on or off across the map.", kActionParams_86, 0, false},
	{87, "Set ice growth", "Turns ice regrowth on or off across the map.", kActionParams_87, 0, false},
	{88, "Create particle effect", "Spawns a particle effect at ground level at the waypoint.", kActionParams_88, 0, false},
	{89, "Remove particle effects", "Removes all active particle effects on the waypoint's cell.", kActionParams_89, 0, false},
	{90, "Lightning strike", "Calls down a single ion storm lightning bolt at the waypoint.", kActionParams_90, 0, false},
	{91, "Attached go berserk", "Makes every attached infantry unit go berserk.", {}, 0, false},
	{92, "Activate Firestorm", "Turns on the trigger house's Firestorm defense if it is off.", {}, 0, false},
	{93, "Deactivate Firestorm", "Turns off the trigger house's Firestorm defense if it is on.", {}, 0, false},
	{94, "Ion cannon strike", "Fires an Ion Cannon blast at the chosen waypoint.", kActionParams_94, 0, false},
	{95, "Cluster missile strike", "Launches a cluster missile from the nearest map edge to the waypoint.", kActionParams_95, 0, false},
	{96, "Chemical missile strike", "Launches a chemical missile from the nearest map edge to the waypoint.", kActionParams_96, 0, false},
	{97, "Toggle train cargo crate", "Flips whether destroyed cargo trains drop a crate.", {}, 0, false},
	{98, "Play sound at random spot", "Plays a sound effect at a randomly picked waypoint.", kActionParams_98, 6, false},
	{99, "Play sound at waypoint", "Plays a positional sound effect at the chosen waypoint.", kActionParams_99, 6, false},
	{100, "Play in-game movie", "Plays a short transmission movie without pausing the battle.", kActionParams_100, 0, false},
	{101, "Flash team", "Highlights every member of the chosen team by flashing them.", kActionParams_101, 4, false},
	{102, "Disable EVA speech", "Mutes EVA voice announcements.", {}, 0, false},
	{103, "Enable EVA speech", "Restores EVA voice announcements.", {}, 0, false},
	{104, "Set group", "Assigns the triggering unit or building to the chosen group number.", kActionParams_104, 0, false},
	{105, "Talk bubble", "Shows or clears a speech bubble above a member of the chosen team.", kActionParams_105, 4, false},
	{106, "Give credits", "Adds or subtracts credits for the chosen house.", kActionParams_106, 0, false},
	{107, "Enable short game", "Turns short game on so houses lose once all buildings are gone.", {}, 0, false},
	{108, "Disable short game", "Turns short game off so houses fight until every unit is gone.", {}, 0, false},
	{109, "Create building", "Places a building for the chosen house at the waypoint.", kActionParams_109, 0, false},
	{110, "Destroy all of house", "Destroys everything the chosen house owns and defeats it.", kActionParams_110, 0, false},
	{111, "Promote attached to elite", "Promotes every attached unit and building to elite rank.", {}, 0, false},
	{112, "Enable ally reveal", "Lets allied houses share the terrain they uncover.", {}, 0, false},
	{113, "Disable ally reveal", "Stops allied houses from sharing uncovered terrain.", {}, 0, false},
	{114, "Create autosave", "Saves the game automatically right away.", {}, 0, false},
	{115, "Delete attached", "Removes attached units and buildings silently without explosions.", {}, 0, false},
	{116, "All assign mission", "Orders every unit of the trigger house onto the chosen mission.", kActionParams_116, 0, false},
	{117, "Make ally (one-way)", "Makes the trigger house friendly toward the chosen house only.", kActionParams_117, 0, false},
	{118, "Make enemy (one-way)", "Makes the trigger house hostile toward the chosen house.", kActionParams_118, 0, false},
	{119, "Change global by number", "Updates a global variable using an operation and a number.", kActionParams_119, 0, false},
	{120, "Change global by global", "Updates a global variable using another global variable.", kActionParams_120, 0, false},
	{121, "Change global by local", "Updates a global variable using a local variable.", kActionParams_121, 0, false},
	{122, "Increment global", "Adds 1 to the chosen global variable.", kActionParams_122, 0, false},
	{123, "Decrement global", "Subtracts 1 from the chosen global variable.", kActionParams_123, 0, false},
	{124, "Change local by number", "Updates a local variable using an operation and a number.", kActionParams_124, 0, false},
	{125, "Change local by global", "Updates a local variable using a global variable.", kActionParams_125, 0, false},
	{126, "Change local by local", "Updates a local variable using another local variable.", kActionParams_126, 0, false},
	{127, "Increment local", "Adds 1 to the chosen local variable.", kActionParams_127, 0, false},
	{128, "Decrement local", "Subtracts 1 from the chosen local variable.", kActionParams_128, 0, false},
	{129, "Random global", "Sets a global variable to a random whole number in the chosen range.", kActionParams_129, 0, false},
	{130, "Random local", "Sets a local variable to a random whole number in the chosen range.", kActionParams_130, 0, false},
	{131, "Show global value", "Displays the chosen global variable's number on screen.", kActionParams_131, 0, false},
	{132, "Show local value", "Displays the chosen local variable's number on screen.", kActionParams_132, 0, false},
	{133, "Show banner text", "Displays a persistent banner message that updates with live variable values.", kActionParams_133, 0, false},
	{134, "Hide banner text", "Clears the persistent banner message from the screen.", {}, 0, false},
	{135, "Adjust house bonus", "Raises or lowers one of the trigger house's combat or build bonuses.", kActionParams_135, 0, false},
	{136, "Apply Iron Curtain", "Makes attached objects and the triggering object briefly invulnerable.", kActionParams_136, 0, false},
	{137, "Stop sounds at waypoint", "Stops trigger sounds playing at the chosen waypoint.", kActionParams_137, 0, false},
	{138, "Attach sound", "Plays a sound effect that follows every attached object.", kActionParams_138, 6, false},
	{139, "Detach sound", "Stops trigger sounds attached to this trigger's objects.", {}, 0, false},
	{140, "Change house color", "Changes the trigger house's color scheme in place without transferring ownership.", kActionParams_140, 0, false},
};

constexpr Param kScriptParams_0[] = {
	{1, Value::CHOICE, "Targets", "Target category to attack.", kChoices_2, false, false, false},
};

constexpr Param kScriptParams_1[] = {
	{1, Value::WAYPOINT, "Waypoint", "Target waypoint.", {}, false, false, false},
};

constexpr Param kScriptParams_3[] = {
	{1, Value::WAYPOINT, "Waypoint", "Destination waypoint.", {}, false, false, false},
};

constexpr Param kScriptParams_4[] = {
	{1, Value::CELL, "Cell", "Destination cell coordinates.", {}, false, false, false},
};

constexpr Param kScriptParams_5[] = {
	{1, Value::SECONDS, "Duration", "How long to guard.", {}, false, false, false},
};

constexpr Param kScriptParams_6[] = {
	{1, Value::NUMBER, "Line", "Step number to jump to, starting at 1.", {}, false, false, false},
};

constexpr Param kScriptParams_8[] = {
	{1, Value::CHOICE, "Unload", "Who stays in the team after unloading.", kChoices_11, false, false, false},
};

constexpr Param kScriptParams_11[] = {
	{1, Value::CHOICE, "Mission", "Mission to assign.", kChoices_8, false, false, false},
};

constexpr Param kScriptParams_12[] = {
	{1, Value::GLOBAL, "Global", "Global variable to set.", {}, false, false, false},
};

constexpr Param kScriptParams_13[] = {
	{1, Value::CHOICE, "Animation", "Which idle animation to play.", kChoices_12, false, false, false},
};

constexpr Param kScriptParams_15[] = {
	{1, Value::WAYPOINT, "Waypoint", "Waypoint holding the target.", {}, false, false, false},
};

constexpr Param kScriptParams_16[] = {
	{1, Value::WAYPOINT, "Waypoint", "Patrol destination.", {}, false, false, false},
};

constexpr Param kScriptParams_17[] = {
	{1, Value::SCRIPT, "Script", "New script for the team.", {}, false, false, false},
};

constexpr Param kScriptParams_18[] = {
	{1, Value::TEAM, "Team", "New team to join.", {}, false, false, false},
};

constexpr Param kScriptParams_20[] = {
	{1, Value::HOUSE, "House", "New owner of the team.", {}, false, false, false},
};

constexpr Param kScriptParams_24[] = {
	{1, Value::SPEECH, "Speech", "EVA line to speak.", {}, false, false, false},
};

constexpr Param kScriptParams_25[] = {
	{1, Value::SOUND, "Sound", "Sound effect to play.", {}, false, false, false},
};

constexpr Param kScriptParams_26[] = {
	{1, Value::MOVIE, "Movie", "Movie to play.", {}, false, false, false},
};

constexpr Param kScriptParams_27[] = {
	{1, Value::THEME, "Music", "Music track to play.", {}, false, false, false},
};

constexpr Param kScriptParams_32[] = {
	{1, Value::FRAMES, "Duration", "How long the ion storm lasts.", {}, false, false, false},
};

constexpr Param kScriptParams_34[] = {
	{1, Value::CHOICE, "Speed", "How fast the camera scrolls.", kChoices_3, false, false, false},
};

constexpr Param kScriptParams_38[] = {
	{1, Value::GLOBAL, "Global", "Global variable to clear.", {}, false, false, false},
};

constexpr Param kScriptParams_39[] = {
	{1, Value::LOCAL, "Local", "Local variable to set.", {}, false, false, false},
};

constexpr Param kScriptParams_40[] = {
	{1, Value::LOCAL, "Local", "Local variable to clear.", {}, false, false, false},
};

constexpr Param kScriptParams_42[] = {
	{1, Value::CHOICE, "Facing", "Compass direction to face.", kChoices_13, false, false, false},
};

constexpr Param kScriptParams_46[] = {
	{1, Value::BUILDING_PROPERTY, "Building", "Building type and which one to pick.", {}, false, false, false},
};

constexpr Param kScriptParams_47[] = {
	{1, Value::BUILDING_PROPERTY, "Building", "Building type and which one to pick.", {}, false, false, false},
};

constexpr Param kScriptParams_50[] = {
	{1, Value::FRAMES, "Duration", "How long the team flashes.", {}, false, false, false},
};

constexpr Param kScriptParams_51[] = {
	{1, Value::ANIMATION_LOOPS, "Animation", "Animation and how many times it repeats.", {}, false, false, false},
};

constexpr Param kScriptParams_52[] = {
	{1, Value::CHOICE, "Bubble", "Bubble icon to show.", kChoices_7, false, false, false},
};

constexpr Entry kScriptActions[] = {
	{0, "Attack target type", "Finds and attacks the biggest threat in the chosen target category.", kScriptParams_0, 0, false},
	{1, "Attack waypoint", "Orders the team to attack the target or bridge at the waypoint.", kScriptParams_1, 0, false},
	{2, "Go berserk", "Makes every member of the team go berserk.", {}, 0, false},
	{3, "Move to waypoint", "Moves the team to the chosen waypoint.", kScriptParams_3, 0, false},
	{4, "Move to cell", "Moves the team to a specific map cell.", kScriptParams_4, 0, false},
	{5, "Guard area", "Holds and guards the team's position for this many seconds.", kScriptParams_5, 0, false},
	{6, "Jump to line", "Jumps to another numbered step in this script.", kScriptParams_6, 0, false},
	{7, "Player wins", "Declares player victory.", {}, 0, false},
	{8, "Unload transports", "Unloads team transports and decides which units stay in the team.", kScriptParams_8, 0, false},
	{9, "Deploy", "Orders deployable vehicles in the team to deploy.", {}, 0, false},
	{10, "Follow friendlies", "Follows the nearest friendly unit and helps it fight.", {}, 0, false},
	{11, "Assign mission", "Gives every member of the team the chosen mission.", kScriptParams_11, 0, false},
	{12, "Set global", "Turns the chosen global variable on.", kScriptParams_12, 0, false},
	{13, "Play idle animation", "Plays an idle animation on infantry in the team.", kScriptParams_13, 0, false},
	{14, "Load into transport", "Orders passengers in the team to board the team's transports.", {}, 0, false},
	{15, "Attack object at waypoint", "Attacks the object standing at the waypoint, waiting if none is there.", kScriptParams_15, 0, false},
	{16, "Patrol to waypoint", "Moves toward the waypoint while engaging enemies along the way.", kScriptParams_16, 0, false},
	{17, "Change script", "Switches the team onto a different script.", kScriptParams_17, 0, false},
	{18, "Change team", "Transfers all members into a different team.", kScriptParams_18, 0, false},
	{19, "Panic", "Makes infantry in the team panic and take cover.", {}, 0, false},
	{20, "Change house", "Transfers every member of the team to the chosen house.", kScriptParams_20, 0, false},
	{21, "Scatter", "Orders every team member to move to an adjacent cell.", {}, 0, false},
	{22, "Move to shroud", "Moves the team toward the nearest unexplored cell.", {}, 0, false},
	{23, "Player loses", "Declares player defeat.", {}, 0, false},
	{24, "Play speech", "Plays an EVA voice announcement.", kScriptParams_24, 0, false},
	{25, "Play sound", "Plays a sound effect everywhere on the map.", kScriptParams_25, 0, false},
	{26, "Play movie", "Pauses the battle and plays a full-screen movie.", kScriptParams_26, 0, false},
	{27, "Play music", "Queues a music track to play next.", kScriptParams_27, 0, false},
	{28, "Reduce Tiberium", "Shrinks Tiberium around each member of the team.", {}, 0, false},
	{29, "Begin production", "Starts factory production for the team's owning house.", {}, 0, false},
	{30, "Fire sale", "Makes the team's owning house sell all its buildings and attack.", {}, 0, false},
	{31, "Self-destruct", "Blows up every member of the team.", {}, 0, false},
	{32, "Start ion storm", "Starts an ion storm for this duration.", kScriptParams_32, 0, false},
	{33, "Stop ion storm", "Ends an active ion storm.", {}, 0, false},
	{34, "Center camera on team", "Scrolls the camera to the team's position.", kScriptParams_34, 0, false},
	{35, "Reshroud map", "Covers the whole map with shroud again.", {}, 0, false},
	{36, "Reveal map", "Reveals the whole battlefield to the player.", {}, 0, false},
	{37, "Delete team members", "Removes every member of the team silently without explosions.", {}, 0, false},
	{38, "Clear global", "Turns the chosen global variable off.", kScriptParams_38, 0, false},
	{39, "Set local", "Turns the chosen local variable on.", kScriptParams_39, 0, false},
	{40, "Clear local", "Turns the chosen local variable off.", kScriptParams_40, 0, false},
	{41, "Stop panic", "Calms panicked infantry in the team.", {}, 0, false},
	{42, "Force facing", "Turns stationary team members to face the chosen direction.", kScriptParams_42, 0, false},
	{43, "Wait until loaded", "Waits on this step until every transport in the team is full.", {}, 0, false},
	{44, "Show truck empty", "Swaps loaded cargo trucks in the team to their empty look.", {}, 0, false},
	{45, "Show truck loaded", "Swaps empty cargo trucks in the team to their loaded look.", {}, 0, false},
	{46, "Attack enemy building", "Picks an enemy building of the chosen type and attacks it.", kScriptParams_46, 0, false},
	{47, "Move to enemy building", "Picks an enemy building of the chosen type and moves beside it.", kScriptParams_47, 0, false},
	{48, "Scout enemy bases", "Sends the team to visit each unscouted enemy base.", {}, 0, false},
	{49, "Record AI success", "Marks this AI team as successful so the computer favors it more.", {}, 0, false},
	{50, "Flash team", "Highlights every member of the team by flashing them.", kScriptParams_50, 0, false},
	{51, "Play animation on team", "Plays an animation over every member of the team.", kScriptParams_51, 0, false},
	{52, "Show talk bubble", "Shows or clears a speech bubble above the first member of the team.", kScriptParams_52, 0, false},
};

constexpr Field kTeamFields[] = {
	{"House", "House", "House that owns this team.", Value::HOUSE_NAME, "", {}, 0, 0, false},
	{"TaskForce", "Task force", "Units that make up this team.", Value::TASKFORCE, "", {}, 0, 0, false},
	{"Script", "Script", "Orders this team follows once formed.", Value::SCRIPT, "", {}, 0, 0, false},
	{"Tag", "Tag", "Tag attached to units in this team.", Value::TAG, "", {}, 0, 0, false},
	{"Waypoint", "Waypoint", "Starting waypoint for this team.", Value::WAYPOINT_LETTER, "", {}, 0, 0, false},
	{"VeteranLevel", "Veterancy", "Starting rank of units created for this team.", Value::CHOICE, "1", kChoices_14, 0, 0, false},
	{"Priority", "Priority", "Recruiting priority compared to other teams.", Value::NUMBER, "7", {}, 0, 0, false},
	{"Max", "Max active", "Maximum copies of this team active at once.", Value::NUMBER, "0", {}, 0, 0, false},
	{"Group", "Group", "Unit group number used when recruiting members.", Value::NUMBER, "-1", {}, 0, 0, false},
	{"SkirmishGroup", "Skirmish group", "Recruiting group used in skirmish instead of the main group.", Value::NUMBER, "-1", {}, 0, 0, false},
	{"TechLevel", "Tech level", "Unused setting kept for compatibility.", Value::NUMBER, "0", {}, 0, 0, true},
	{"Loadable", "Loadable", "Team can load into transports.", Value::YESNO, "no", {}, 0, 0, false},
	{"Full", "Start full", "Transports and harvesters arrive already loaded.", Value::YESNO, "no", {}, 0, 0, false},
	{"Annoyance", "Annoyance", "Team breaks off and falls back when attacked.", Value::YESNO, "no", {}, 0, 0, false},
	{"GuardSlower", "Guard slower", "Faster members stay back to protect slower ones.", Value::YESNO, "no", {}, 0, 0, false},
	{"Recruiter", "Recruiter", "Team can pull units from lower-priority teams.", Value::YESNO, "no", {}, 0, 0, false},
	{"Autocreate", "Autocreate", "Computer builds this team automatically once alerted.", Value::YESNO, "no", {}, 0, 0, false},
	{"Prebuild", "Prebuild", "Computer builds units for this team ahead of time.", Value::YESNO, "no", {}, 0, 0, false},
	{"Reinforce", "Reinforce", "Lost members are replaced while the team is active.", Value::YESNO, "no", {}, 0, 0, false},
	{"Droppod", "Drop pod", "Reinforcements arrive by orbital drop pod.", Value::YESNO, "no", {}, 0, 0, false},
	{"Whiner", "Whiner", "Computer house responds when this team is attacked.", Value::YESNO, "no", {}, 0, 0, false},
	{"Suicide", "Suicide", "Team presses on and ignores enemies attacking it.", Value::YESNO, "no", {}, 0, 0, false},
	{"Aggressive", "Aggressive", "Team attacks nearby enemies instead of holding back.", Value::YESNO, "no", {}, 0, 0, false},
	{"OnTransOnly", "Tag transports", "Attaches the team's tag only to transports, not passengers.", Value::YESNO, "no", {}, 0, 0, false},
	{"AvoidThreats", "Avoid threats", "Team routes around enemy defenses where possible.", Value::YESNO, "no", {}, 0, 0, false},
	{"IonImmune", "Ion immune", "Members ignore ion storm lightning and interference.", Value::YESNO, "no", {}, 0, 0, false},
	{"IsBaseDefense", "Base defense", "Counts this team as a base defense team.", Value::YESNO, "no", {}, 0, 0, false},
	{"OnlyTargetHouseEnemy", "Target house enemy", "Team only targets the house's chosen enemy.", Value::YESNO, "no", {}, 0, 0, false},
	{"TransportsReturnOnUnload", "Transports return", "Transports leave the map after unloading passengers.", Value::YESNO, "no", {}, 0, 0, false},
	{"AreTeamMembersRecruitable", "Recruitable", "Other teams may recruit members away from this team.", Value::YESNO, "yes", {}, 0, 0, false},
	{"LooseRecruit", "Loose recruit", "Unused setting kept for compatibility.", Value::YESNO, "no", {}, 0, 0, true},
};

constexpr Field kHouseFields[] = {
	{"Color", "Color", "Color scheme for this house's units and buildings.", Value::COLOUR_NAME, "", {}, 0, 0, false},
	{"Side", "Side", "Faction that sets technology and voice for this house.", Value::CHOICE_NAME, "", kChoices_15, 0, 0, false},
	{"ActsLike", "Acts like", "House whose side and build tree this house follows.", Value::HOUSE, "-1", kChoices_16, 0, 0, false},
	{"Edge", "Map edge", "Map edge where reinforcements arrive for this house.", Value::CHOICE_NAME, "North", kChoices_17, 0, 0, false},
	{"Credits", "Credits (x100)", "Starting money, in hundreds of credits.", Value::NUMBER, "0", {}, 0, 0, false},
	{"TechLevel", "Tech level", "Highest technology level this house can build.", Value::NUMBER, "", {}, 0, 0, false},
	{"IQ", "IQ", "Computer intelligence level, from 0 to 5.", Value::NUMBER, "0", {}, 0, 5, false},
	{"PlayerControl", "Player control", "Human player controls this house.", Value::YESNO, "no", {}, 0, 0, false},
	{"Allies", "Allies", "Houses this house treats as friendly.", Value::HOUSE_NAMES, "", {}, 0, 0, false},
	{"RatioAITriggerTeam", "AI trigger ratio", "Chance percentage to pick an AI trigger team.", Value::NUMBER, "100", {}, 0, 100, false},
	{"RatioTeamAircraft", "Aircraft ratio", "Percentage of aircraft reserved for teams.", Value::NUMBER, "75", {}, 0, 100, false},
	{"RatioTeamInfantry", "Infantry ratio", "Percentage of infantry reserved for teams.", Value::NUMBER, "75", {}, 0, 100, false},
	{"RatioTeamUnits", "Vehicle ratio", "Percentage of vehicles reserved for teams.", Value::NUMBER, "75", {}, 0, 100, false},
	{"PercentBuilt", "Percent built", "Unused base setting kept for compatibility.", Value::NUMBER, "0", {}, 0, 100, true},
	{"Firepower", "Firepower", "Weapon damage multiplier for this house.", Value::NAME, "1.0", {}, 0, 0, false},
	{"Armor", "Armor", "Armor durability multiplier for this house.", Value::NAME, "1.0", {}, 0, 0, false},
	{"Groundspeed", "Ground speed", "Movement speed multiplier for ground units.", Value::NAME, "1.0", {}, 0, 0, false},
	{"Airspeed", "Air speed", "Movement speed multiplier for aircraft.", Value::NAME, "1.0", {}, 0, 0, false},
	{"ROF", "Rate of fire", "Reload time multiplier for weapons of this house.", Value::NAME, "1.0", {}, 0, 0, false},
	{"Cost", "Cost", "Production cost multiplier for this house.", Value::NAME, "1.0", {}, 0, 0, false},
	{"BuildTime", "Build time", "Production time multiplier for this house.", Value::NAME, "1.0", {}, 0, 0, false},
	{"Multiplay", "Multiplayer", "Allows players to pick this house in skirmish and multiplayer.", Value::YESNO, "no", {}, 0, 0, false},
	{"MultiplayPassive", "Passive", "Treats this house as neutral and passive in skirmish and multiplayer.", Value::YESNO, "no", {}, 0, 0, false},
	{"WallOwner", "Owns walls", "Walls placed by this house keep its ownership.", Value::YESNO, "yes", {}, 0, 0, false},
	{"SmartAI", "Smart AI", "Unused setting kept for compatibility.", Value::YESNO, "no", {}, 0, 0, true},
	{"Prefix", "Prefix", "Unused single-letter house prefix.", Value::NAME, "A", {}, 0, 0, true},
	{"Suffix", "Suffix", "Short label shown after this house in reports.", Value::NAME, "", {}, 0, 0, false},
};

Entry const * Find_Entry(std::span<Entry const> table, int id)
{
	if (id >= 0 && static_cast<std::size_t>(id) < table.size() && table[id].Id == id) return &table[id];
	for (Entry const & entry : table) {
		if (entry.Id == id) return &entry;
	}
	return nullptr;
}

}

std::span<Entry const> Events() {return kEvents;}
std::span<Entry const> Actions() {return kActions;}
std::span<Entry const> Script_Actions() {return kScriptActions;}
Entry const * Event(int id) {return Find_Entry(kEvents, id);}
Entry const * Action(int id) {return Find_Entry(kActions, id);}
Entry const * Script_Action(int id) {return Find_Entry(kScriptActions, id);}

std::span<Field const> Team_Fields() {return kTeamFields;}
std::span<Field const> House_Fields() {return kHouseFields;}
std::span<Choice const> AI_Conditions() {return kAI_Conditions;}
std::span<Choice const> AI_Compares() {return kAI_Compares;}
std::span<Choice const> AI_Sides() {return kAI_Sides;}
std::span<Choice const> Repeats() {return kRepeats;}

}
