/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#include "always.h"

#include "vox.h"
#include "audiolog.h"

#include "accessoptions.h"
#include "announceduckgame.h"
#include "audio.h"
#include "missiontrace.h"
#include "ccfile.h"
#include "ccini.h"
#include "dbgprint.h"
#include "savestamps.h"
#include "savestream.h"
#include "side.h"
#include <unordered_set>
#include "dsaudio.h"
#include "gamemode.h"
#include "globals.h"
#include "goptions.h"
#include "house.h"
#include "soundint.h"
#include "speechcaptions.h"
#include "speechdefeat.h"
#include "speechneutral.h"
#include "speechqueue.h"
#include "stimer.h"
#include "timer.h"

#include "miniaudio.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>

CDTimerClass<SystemTimerClass> SpeakTimer;

/*
**	This elaborates all the EVA speech voices.
*/
char const * Speech[VOX_COUNT] =  {
	"00-I026",		/// VOX_ACCOMPLISHED
	"00-I028",		/// VOX_FAIL
	"00-I064",		/// VOX_NO_FACTORY
	"00-I018",		/// VOX_CONSTRUCTION
	"00-I076",		/// VOX_UNIT_READY
	"00-I032",		/// VOX_NEW_CONSTRUCT
	"00-I016",		/// VOX_DEPLOY
	"00-I008",		/// VOX_STRUCTURE_DESTROYED
	"00-I022",		/// VOX_NO_CASH
	"00-I012",		/// VOX_CONTROL_EXIT
	"00-I038",		/// VOX_REINFORCEMENTS
	"00-I220",		/// VOX_CANCELED
	"00-I216",		/// VOX_BUILDING
	"00-I024",		/// VOX_LOW_POWER
	"00-I082",		/// VOX_BASE_UNDER_ATTACK
	"00-I034",		/// VOX_PRIMARY_SELECTED
	"00-I074",		/// VOX_UNIT_LOST
	"00-I042",		/// VOX_SELECT_TARGET
	"00-I044",		/// VOX_NEED_MO_CAPACITY
	"00-I218",		/// VOX_SUSPENDED
	"00-I040",		/// VOX_REPAIRING
	"00-I062",		/// VOX_TRAINING
	"00-I068",		/// VOX_UPGRADE_ARMOR
	"00-I070",		/// VOX_UPGRADE_FIREPOWER
	"00-I080",		/// VOX_UPGRADE_SPEED
	"00-I078",		/// VOX_UNIT_REPAIRED
	"00-I228",		/// VOX_STRUCTURE_SOLD
	"00-I090",		/// VOX_HARVESTER_UNDER_ATTACK
	"00-I172",		/// VOX_CLOAKED_DETECTED
	"00-I174",		/// VOX_SUBTERRANEAN_DETECTED
	"00-I122",		/// VOX_TIME_20
	"00-I124",		/// VOX_TIME_10
	"00-I126",		/// VOX_TIME_5
	"00-I128",		/// VOX_TIME_4
	"00-I130",		/// VOX_TIME_3
	"00-I132",		/// VOX_TIME_2
	"00-I134",		/// VOX_TIME_1
	"00-I226",		/// VOX_UNIT_SOLD
	"00-I056",		/// VOX_BUILDING_CAPTURED
	"00-I200",		/// VOX_CONTROL_ESTABLISHED
	"00-I176",		/// VOX_ION_STORM_APPROACHING
	"00-I178",		/// VOX_METEOR_STORM
	"00-I198",		/// VOX_NEW_TERRAIN
	"00-I150",		/// VOX_MISSILE_LAUNCH_DETECTED
	"00-I152",		/// VOX_CHEMICAL_MISSILE_READY
	"00-I154",		/// VOX_CLUSTER_MISSILE_READY
	"00-I156",		/// VOX_ION_CANNON_READY
	"00-I158",		/// VOX_EM_PULSE_CANNON_READY
	"00-I162",		/// VOX_FIRESTORM_DEFENSE_READY
	"00-I170",		/// VOX_FIRESTORM_DEFENSE_OFFLINE
	"00-I100",		/// VOX_PRIMARY_OBJECTIVE_ACHIEVED
	"00-I102",		/// VOX_SECONDARY_OBJECTIVE_ACHIEVED
	"00-I104",		/// VOX_TERTIARY_OBJECTIVE_ACHIEVED
	"00-I106",		/// VOX_QUATERNARY_OBJECTIVE_ACHIEVED
	"00-I194",		/// VOX_CRITICAL_UNIT_LOST
	"00-I196",		/// VOX_CRITICAL_STRUCTURE_LOST
	"00-I208",		/// VOX_MUTANT_SUPPLIES_FOUND
	"00-I210",		/// VOX_COMMANDOS_EN_ROUTE
	"00-I014",		/// VOX_BUILDING_INFILTRATED
	"00-I058",		/// VOX_TIMER_STARTED
	"00-I060",		/// VOX_TIMER_STOPPED
	"00-I118",		/// VOX_BRIDGE_REPAIRED
	"00-I180",		/// VOX_BASE_DEFENSES_OFFLINE
	"00-I230",		/// VOX_BUILDING_OFFLINE
	"00-I232",		/// VOX_BUILDING_ONLINE
	"00-I252",		/// VOX_PLAYER_HAS_RESIGNED
	"00-I268",		/// VOX_PLAYER_WAS_DEFEATED
	"00-I284",		/// VOX_YOU_ARE_VICTORIOUS
	"00-I286",		/// VOX_YOU_HAVE_LOST
	"00-I288",		/// VOX_YOU_HAVE_RESIGNED
	"00-I290",		/// VOX_MUTANT_COMMANDOS_AVAILABLE
	"00-I304",		/// VOX_ALLIANCE_FORMED
	"00-I306",		/// VOX_ALLIANCE_BROKEN
	"00-I308",		/// VOX_ALLY_ATTACK
	"00-I310",		/// VOX_TUTORIAL_POWER
	"00-I312",		/// VOX_TUTORIAL_BARRACKS
	"00-I314",		/// VOX_TUTORIAL_HAND_OF_NOD
	"00-I316",		/// VOX_TUTORIAL_REFINERY
	"00-I318",		/// VOX_TUTORIAL_SILOS
	"00-I344",		/// VOX_GDI_TAUNT_01
	"00-I346",		/// VOX_GDI_TAUNT_02
	"00-I348",		/// VOX_GDI_TAUNT_03
	"00-I352",		/// VOX_GDI_TAUNT_04
	"00-I356",		/// VOX_GDI_TAUNT_05
	"00-I360",		/// VOX_GDI_TAUNT_06
	"00-I370",		/// VOX_GDI_TAUNT_07
	"00-I372",		/// VOX_GDI_TAUNT_08
	"00-I374",		/// VOX_GDI_TAUNT_09
	"00-I376",		/// VOX_GDI_TAUNT_10
	"01-I342",		/// VOX_NOD_TAUNT_01
	"01-I350",		/// VOX_NOD_TAUNT_02
	"01-I352",		/// VOX_NOD_TAUNT_03
	"01-I356",		/// VOX_NOD_TAUNT_04
	"01-I360",		/// VOX_NOD_TAUNT_05
	"01-I362",		/// VOX_NOD_TAUNT_06
	"01-I364",		/// VOX_NOD_TAUNT_07
	"01-I366",		/// VOX_NOD_TAUNT_08
	"01-I368",		/// VOX_NOD_TAUNT_09
	"01-I378",		/// VOX_NOD_TAUNT_10
	"33-N000",		/// VOX_33_N000
	"33-N002",		/// VOX_33_N002
	"33-N004",		/// VOX_33_N004
	"33-N008",		/// VOX_33_N008
	"33-N010",		/// VOX_33_N010
	"33-N012",		/// VOX_33_N012
	"33-N014",		/// VOX_33_N014
	"33-N020",		/// VOX_33_N020
	"33-N022",		/// VOX_33_N022
	"33-N024",		/// VOX_33_N024
	"35-N000",		/// VOX_35_N000
	"35-N002",		/// VOX_35_N002
	"35-N004",		/// VOX_35_N004
	"35-N008",		/// VOX_35_N008
	"35-N010",		/// VOX_35_N010
	"35-N012",		/// VOX_35_N012
	"35-N014",		/// VOX_35_N014
	"40-N000",		/// VOX_40_N000_1
	"00-N000",		/// VOX_00_N000
	"00-N002",		/// VOX_00_N002
	"00-N004",		/// VOX_00_N004
	"00-N006",		/// VOX_00_N006
	"00-N018",		/// VOX_00_N018
	"00-N020",		/// VOX_00_N020
	"00-N022",		/// VOX_00_N022
	"00-N024",		/// VOX_00_N024
	"00-N032",		/// VOX_00_N032
	"00-N034",		/// VOX_00_N034
	"00-N040",		/// VOX_00_N040
	"00-N042",		/// VOX_00_N042
	"00-N044",		/// VOX_00_N044
	"00-N052",		/// VOX_00_N052
	"00-N054",		/// VOX_00_N054
	"00-N055",		/// VOX_00_N055
	"00-N056",		/// VOX_00_N056
	"00-N058",		/// VOX_00_N058
	"00-N059",		/// VOX_00_N059
	"01-N320",		/// VOX_01_N320
	"01-N322",		/// VOX_01_N322
	"01-N324",		/// VOX_01_N324
	"01-N326",		/// VOX_01_N326
	"00-N068",		/// VOX_00_N068
	"00-N070",		/// VOX_00_N070
	"00-N072",		/// VOX_00_N072
	"00-N074",		/// VOX_00_N074
	"00-N075",		/// VOX_00_N075
	"01-N900",		/// VOX_01_N900
	"01-N901",		/// VOX_01_N901
	"00-N084",		/// VOX_00_N084
	"00-N086",		/// VOX_00_N086
	"00-N088",		/// VOX_00_N088
	"00-N090",		/// VOX_00_N090
	"00-N092",		/// VOX_00_N092
	"00-N094",		/// VOX_00_N094
	"00-N096",		/// VOX_00_N096
	"00-N098",		/// VOX_00_N098
	"01-N328",		/// VOX_01_N328
	"01-N330",		/// VOX_01_N330
	"00-N112",		/// VOX_00_N112
	"00-N114",		/// VOX_00_N114
	"00-N128",		/// VOX_00_N128
	"00-N130",		/// VOX_00_N130
	"00-N132",		/// VOX_00_N132
	"00-N134",		/// VOX_00_N134
	"00-N136",		/// VOX_00_N136
	"00-N138",		/// VOX_00_N138
	"00-N140",		/// VOX_00_N140
	"00-N142",		/// VOX_00_N142
	"00-N156",		/// VOX_00_N156
	"00-N158",		/// VOX_00_N158
	"00-N160",		/// VOX_00_N160
	"00-N162",		/// VOX_00_N162
	"00-N166",		/// VOX_00_N166
	"00-N168",		/// VOX_00_N168
	"00-N180",		/// VOX_00_N180
	"00-N182",		/// VOX_00_N182
	"00-N188",		/// VOX_00_N188
	"00-N190",		/// VOX_00_N190
	"00-N192",		/// VOX_00_N192
	"00-N206",		/// VOX_00_N206
	"00-N208",		/// VOX_00_N208
	"00-N210",		/// VOX_00_N210
	"00-N224",		/// VOX_00_N224
	"00-N226",		/// VOX_00_N226
	"00-N228",		/// VOX_00_N228
	"00-N236",		/// VOX_00_N236
	"00-N238",		/// VOX_00_N238
	"00-N240",		/// VOX_00_N240
	"00-N239",		/// VOX_00_N239
	"00-N241",		/// VOX_00_N241
	"00-N243",		/// VOX_00_N243
	"00-N245",		/// VOX_00_N245
	"00-N247",		/// VOX_00_N247
	"00-N248",		/// VOX_00_N248
	"00-N249",		/// VOX_00_N249
	"00-N250",		/// VOX_00_N250
	"00-N251",		/// VOX_00_N251
	"00-N252",		/// VOX_00_N252
	"00-N254",		/// VOX_00_N254
	"00-N255",		/// VOX_00_N255
	"38-N000",		/// VOX_38_N000
	"38-N002",		/// VOX_38_N002
	"38-N006",		/// VOX_38_N006
	"40-N000",		/// VOX_40_N000
	"41-N000",		/// VOX_41_N000
	"41-N002",		/// VOX_41_N002
	"41-N004",		/// VOX_41_N004
	"41-N006",		/// VOX_41_N006
	"43-N000",		/// VOX_43_N000
	"01-N000",		/// VOX_01_N000
	"01-N002",		/// VOX_01_N002
	"01-N004",		/// VOX_01_N004
	"01-N006",		/// VOX_01_N006
	"01-N008",		/// VOX_01_N008
	"01-N010",		/// VOX_01_N010
	"01-N005",		/// VOX_01_N005
	"01-N007",		/// VOX_01_N007
	"01-N009",		/// VOX_01_N009
	"01-N011",		/// VOX_01_N011
	"01-N020",		/// VOX_01_N020
	"01-N022",		/// VOX_01_N022
	"01-N024",		/// VOX_01_N024
	"01-N026",		/// VOX_01_N026
	"01-N027",		/// VOX_01_N027
	"01-N032",		/// VOX_01_N032
	"01-N034",		/// VOX_01_N034
	"01-N036",		/// VOX_01_N036
	"01-N038",		/// VOX_01_N038
	"01-N040",		/// VOX_01_N040
	"01-N054",		/// VOX_01_N054
	"01-N055",		/// VOX_01_N055
	"01-N064",		/// VOX_01_N064
	"01-N066",		/// VOX_01_N066
	"01-N068",		/// VOX_01_N068
	"01-N070",		/// VOX_01_N070
	"01-N072",		/// VOX_01_N072
	"01-N074",		/// VOX_01_N074
	"01-N076",		/// VOX_01_N076
	"01-N086",		/// VOX_01_N086
	"01-N088",		/// VOX_01_N088
	"01-N090",		/// VOX_01_N090
	"01-N100",		/// VOX_01_N100
	"01-N102",		/// VOX_01_N102
	"01-N114",		/// VOX_01_N114
	"01-N116",		/// VOX_01_N116
	"01-N128",		/// VOX_01_N128
	"01-N130",		/// VOX_01_N130
	"01-N132",		/// VOX_01_N132
	"01-N134",		/// VOX_01_N134
	"01-N136",		/// VOX_01_N136
	"01-N144",		/// VOX_01_N144
	"01-N156",		/// VOX_01_N156
	"01-N158",		/// VOX_01_N158
	"01-N160",		/// VOX_01_N160
	"01-N162",		/// VOX_01_N162
	"01-N164",		/// VOX_01_N164
	"01-N174",		/// VOX_01_N174
	"01-N176",		/// VOX_01_N176
	"01-N178",		/// VOX_01_N178
	"01-N180",		/// VOX_01_N180
	"01-N192",		/// VOX_01_N192
	"01-N194",		/// VOX_01_N194
	"01-N196",		/// VOX_01_N196
	"01-N208",		/// VOX_01_N208
	"01-N210",		/// VOX_01_N210
	"01-N212",		/// VOX_01_N212
	"01-N228",		/// VOX_01_N228
	"01-N230",		/// VOX_01_N230
	"01-N232",		/// VOX_01_N232
	"01-N233",		/// VOX_01_N233
	"01-N227",		/// VOX_01_N227
	"01-N229",		/// VOX_01_N229
	"01-N231",		/// VOX_01_N231
	"01-N234",		/// VOX_01_N234
	"01-N256",		/// VOX_01_N256
	"01-N258",		/// VOX_01_N258
	"01-N260",		/// VOX_01_N260
	"01-N262",		/// VOX_01_N262
	"01-N264",		/// VOX_01_N264
	"01-N266",		/// VOX_01_N266
	"01-N268",		/// VOX_01_N268
	"01-N270",		/// VOX_01_N270
	"01-N284",		/// VOX_01_N284
	"01-N286",		/// VOX_01_N286
	"10-N032",		/// VOX_10_N032
	"10-N034",		/// VOX_10_N034
	"10-N036",		/// VOX_10_N036
	"10-N038",		/// VOX_10_N038
	"10-N040",		/// VOX_10_N040
	"10-N042",		/// VOX_10_N042
	"10-N044",		/// VOX_10_N044
	"10-N046",		/// VOX_10_N046
	"44-N000",		/// VOX_44_N000
	"36-N000",		/// VOX_36_N000
	"36-N002",		/// VOX_36_N002
	"36-N004",		/// VOX_36_N004
	"36-N008",		/// VOX_36_N008
	"37-N000",		/// VOX_37_N000
	"37-N002",		/// VOX_37_N002
	"38-N004",		/// VOX_38_N004
	"38-N008",		/// VOX_38_N008
	"38-N010",		/// VOX_38_N010
	"38-N012",		/// VOX_38_N012
	"38-N014",		/// VOX_38_N014
	"38-N016",		/// VOX_38_N016
	"38-N018",		/// VOX_38_N018
	"38-N020",		/// VOX_38_N020
	"38-N022",		/// VOX_38_N022
	"38-N024",		/// VOX_38_N024
	"38-N026",		/// VOX_38_N026
	"38-N028",		/// VOX_38_N028
	"39-N000",		/// VOX_39_N000
	"47-N000",		/// VOX_47_N000
	"00-I020",		/// VOX_INCOMING_TRANSMISSION
	"00-I500",		/// VOX_OBJECTIVE_COMPLETE
	"00-I502",		/// VOX_FINAL_OBJECTIVE_COMPLETE
	"00-I504",		/// VOX_MOBILE_WAR_FACTORY_DEPLOYED
	"00-N400",		/// VOX_00_N400
	"00-N402",		/// VOX_00_N402
	"00-N404",		/// VOX_00_N404
	"00-N406",		/// VOX_00_N406
	"00-N408",		/// VOX_00_N408
	"00-N410",		/// VOX_00_N410
	"00-N412",		/// VOX_00_N412
	"00-N414",		/// VOX_00_N414
	"00-N416",		/// VOX_00_N416
	"00-N418",		/// VOX_00_N418
	"00-N420",		/// VOX_00_N420
	"00-N422",		/// VOX_00_N422
	"00-N424",		/// VOX_00_N424
	"00-N426",		/// VOX_00_N426
	"00-N428",		/// VOX_00_N428
	"00-N430",		/// VOX_00_N430
	"00-N432",		/// VOX_00_N432
	"00-N434",		/// VOX_00_N434
	"00-N436",		/// VOX_00_N436
	"00-N438",		/// VOX_00_N438
	"00-N440",		/// VOX_00_N440
	"00-N442",		/// VOX_00_N442
	"00-N444",		/// VOX_00_N444
	"00-N446",		/// VOX_00_N446
	"00-N448",		/// VOX_00_N448
	"00-N450",		/// VOX_00_N450
	"00-N452",		/// VOX_00_N452
	"00-N454",		/// VOX_00_N454
	"00-N456",		/// VOX_00_N456
	"00-N458",		/// VOX_00_N458
	"00-N460",		/// VOX_00_N460
	"00-N462",		/// VOX_00_N462
	"00-N464",		/// VOX_00_N464
	"00-N466",		/// VOX_00_N466
	"00-N468",		/// VOX_00_N468
	"00-N470",		/// VOX_00_N470
	"00-N472",		/// VOX_00_N472
	"00-N474",		/// VOX_00_N474
	"00-N478",		/// VOX_00_N478
	"00-N479",		/// VOX_00_N479
	"00-N480",		/// VOX_00_N480
	"00-N482",		/// VOX_00_N482
	"00-N484",		/// VOX_00_N484
	"00-N486",		/// VOX_00_N486
	"00-N488",		/// VOX_00_N488
	"00-N490",		/// VOX_00_N490
	"00-N492",		/// VOX_00_N492
	"00-N494",		/// VOX_00_N494
	"00-N496",		/// VOX_00_N496
	"00-N498",		/// VOX_00_N498
	"00-N500",		/// VOX_00_N500
	"00-N502",		/// VOX_00_N502
	"00-N504",		/// VOX_00_N504
	"00-N506",		/// VOX_00_N506
	"00-N508",		/// VOX_00_N508
	"00-N510",		/// VOX_00_N510
	"01-N400",		/// VOX_01_N400
	"01-N402",		/// VOX_01_N402
	"01-N404",		/// VOX_01_N404
	"01-N406",		/// VOX_01_N406
	"01-N408",		/// VOX_01_N408
	"01-N410",		/// VOX_01_N410
	"01-N412",		/// VOX_01_N412
	"01-N414",		/// VOX_01_N414
	"01-N416",		/// VOX_01_N416
	"01-N418",		/// VOX_01_N418
	"01-N420",		/// VOX_01_N420
	"01-N422",		/// VOX_01_N422
	"01-N424",		/// VOX_01_N424
	"01-N426",		/// VOX_01_N426
	"01-N428",		/// VOX_01_N428
	"01-N430",		/// VOX_01_N430
	"01-N432",		/// VOX_01_N432
	"01-N434",		/// VOX_01_N434
	"01-N436",		/// VOX_01_N436
	"01-N438",		/// VOX_01_N438
	"01-N440",		/// VOX_01_N440
	"01-N442",		/// VOX_01_N442
	"01-N444",		/// VOX_01_N444
	"01-N446",		/// VOX_01_N446
	"01-N448",		/// VOX_01_N448
	"01-N450",		/// VOX_01_N450
	"01-N452",		/// VOX_01_N452
	"99-N454",		/// VOX_99_N454
	"99-N456",		/// VOX_99_N456
	"99-N458",		/// VOX_99_N458
	"99-N460",		/// VOX_99_N460
	"01-N462",		/// VOX_01_N462
	"99-N464",		/// VOX_99_N464
	"99-N466",		/// VOX_99_N466
	"01-N468",		/// VOX_01_N468
	"01-N470",		/// VOX_01_N470
	"01-N472",		/// VOX_01_N472
	"01-N474",		/// VOX_01_N474
	"01-N476",		/// VOX_01_N476
	"01-N478",		/// VOX_01_N478
	"19-N100",		/// VOX_19_N100
	"19-N102",		/// VOX_19_N102
	"38-N100",		/// VOX_38_N100
	"38-N102",		/// VOX_38_N102
	"38-N104",		/// VOX_38_N104
	"38-N106",		/// VOX_38_N106
	"38-N108",		/// VOX_38_N108
	"38-N110",		/// VOX_38_N110
	"38-N112",		/// VOX_38_N112
	"38-N114",		/// VOX_38_N114
	"38-N116",		/// VOX_38_N116
	"38-N118",		/// VOX_38_N118
	"38-N120",		/// VOX_38_N120
	"38-N122",		/// VOX_38_N122
	"38-N124",		/// VOX_38_N124
	"38-N126",		/// VOX_38_N126
	"38-N128",		/// VOX_38_N128
	"38-N130",		/// VOX_38_N130
	"38-N132",		/// VOX_38_N132
	"38-N134",		/// VOX_38_N134
	"38-N136",		/// VOX_38_N136
	"38-N138",		/// VOX_38_N138
	"38-N140",		/// VOX_38_N140
	"38-N142",		/// VOX_38_N142
	"38-N144",		/// VOX_38_N144
	"38-N146",		/// VOX_38_N146
	"38-N148",		/// VOX_38_N148
	"38-N150",		/// VOX_38_N150
	"38-N152",		/// VOX_38_N152
	"38-N154",		/// VOX_38_N154
	"38-N156",		/// VOX_38_N156
	"52-N000",		/// VOX_52_N000
	"52-N002",		/// VOX_52_N002
	"52-N004",		/// VOX_52_N004
	"54-N000",		/// VOX_54_N000
	"54-N002",		/// VOX_54_N002
	"54-N004",		/// VOX_54_N004
	"54-N006",		/// VOX_54_N006
	"54-N008",		/// VOX_54_N008
	"54-N010",		/// VOX_54_N010
	"54-N012",		/// VOX_54_N012
	"54-N014",		/// VOX_54_N014
	"54-N016",		/// VOX_54_N016
	"54-N018",		/// VOX_54_N018
	"54-N020",		/// VOX_54_N020
	"55-N000",		/// VOX_55_N000
	"55-N002",		/// VOX_55_N002
	"55-N004",		/// VOX_55_N004
	"55-N006",		/// VOX_55_N006
	"55-N008",		/// VOX_55_N008
	"55-N010",		/// VOX_55_N010
	"55-N012",		/// VOX_55_N012
	"55-N014",		/// VOX_55_N014
	"55-N016",		/// VOX_55_N016
	"55-N018",		/// VOX_55_N018
	"55-N020",		/// VOX_55_N020
	"55-N022",		/// VOX_55_N022
	"55-N024",		/// VOX_55_N024
	"55-N026",		/// VOX_55_N026
	"55-N028",		/// VOX_55_N028
	"55-N030",		/// VOX_55_N030
	"55-N032",		/// VOX_55_N032
	"55-N034",		/// VOX_55_N034
	"55-N036",		/// VOX_55_N036
	"55-N038",		/// VOX_55_N038
	"55-N040",		/// VOX_55_N040
	"55-N042",		/// VOX_55_N042
	"55-N044",		/// VOX_55_N044
	"56-N000",		/// VOX_56_N000
	"56-N002",		/// VOX_56_N002
	"56-N004",		/// VOX_56_N004
	"56-N006",		/// VOX_56_N006
	"56-N008",		/// VOX_56_N008
	"56-N010",		/// VOX_56_N010
	"56-N012",		/// VOX_56_N012
	"56-N014",		/// VOX_56_N014
	"56-N016",		/// VOX_56_N016
	"56-N018",		/// VOX_56_N018
	"56-N020",		/// VOX_56_N020
	"57-N100",		/// VOX_57_N100
	"57-N102",		/// VOX_57_N102
	"57-N104",		/// VOX_57_N104
	"57-N106",		/// VOX_57_N106
	"57-N108",		/// VOX_57_N108
	"57-N110",		/// VOX_57_N110
	"57-N112",		/// VOX_57_N112
	"57-N114",		/// VOX_57_N114
	"57-N116",		/// VOX_57_N116
	"57-N118",		/// VOX_57_N118
	"57-N120",		/// VOX_57_N120
	"57-N122",		/// VOX_57_N122
	"57-N124",		/// VOX_57_N124
	"58-N100",		/// VOX_58_N100
	"58-N102",		/// VOX_58_N102
	"58-N104",		/// VOX_58_N104
	"58-N106",		/// VOX_58_N106
	"58-N108",		/// VOX_58_N108
	"58-N110",		/// VOX_58_N110
	"58-N112",		/// VOX_58_N112
	"58-N114",		/// VOX_58_N114
	"58-N116",		/// VOX_58_N116
	"58-N118",		/// VOX_58_N118
	"58-N120",		/// VOX_58_N120
	"58-N122",		/// VOX_58_N122
	"58-N124",		/// VOX_58_N124
	"58-N126",		/// VOX_58_N126
	"58-N128",		/// VOX_58_N128
	"58-N130",		/// VOX_58_N130
	"58-N132",		/// VOX_58_N132
	"58-N134",		/// VOX_58_N134
	"58-N136",		/// VOX_58_N136
	"58-N138",		/// VOX_58_N138
	"58-N140",		/// VOX_58_N140
	"58-N142",		/// VOX_58_N142
	"59-N100",		/// VOX_59_N100
	"59-N102",		/// VOX_59_N102
	"59-N104",		/// VOX_59_N104
	"61-N000",		/// VOX_61_N000
	"61-N002",		/// VOX_61_N002
	"61-N004",		/// VOX_61_N004
	"61-N006",		/// VOX_61_N006
	"61-N008",		/// VOX_61_N008
	"61-N010",		/// VOX_61_N010
	"61-N012",		/// VOX_61_N012
	"22-N100",		/// VOX_22_N100
	"22-N102",		/// VOX_22_N102
	"22-N104",		/// VOX_22_N104
	"22-N106",		/// VOX_22_N106
	"22-N108",		/// VOX_22_N108
	"22-N110",		/// VOX_22_N110
	"22-N112",		/// VOX_22_N112
	"22-N114",		/// VOX_22_N114
	"22-N116",		/// VOX_22_N116
	"22-N118",		/// VOX_22_N118
	"22-N120",		/// VOX_22_N120
	"71-N000",		/// VOX_71_N000
	"71-N100",		/// VOX_71_N100
	"71-N102",		/// VOX_71_N102
	"71-N104",		/// VOX_71_N104
	"71-N106",		/// VOX_71_N106
	"71-N108",		/// VOX_71_N108
	"71-N110",		/// VOX_71_N110
	"71-N112",		/// VOX_71_N112
	"71-N114",		/// VOX_71_N114
	"71-N116",		/// VOX_71_N116
	"71-N118",		/// VOX_71_N118
	"71-N120",		/// VOX_71_N120
	"71-N122",		/// VOX_71_N122
	"71-N124",		/// VOX_71_N124
	"71-N126",		/// VOX_71_N126
	"71-N128",		/// VOX_71_N128
	"71-N130",		/// VOX_71_N130
	"71-N132",		/// VOX_71_N132
	"71-N134",		/// VOX_71_N134
	"71-N136",		/// VOX_71_N136
	"00-I506",		/// VOX_DROP_PODS_READY
	"62-N000",		/// VOX_62_N000
	"62-N002",		/// VOX_62_N002
	"62-N004",		/// VOX_62_N004
	"62-N006",		/// VOX_62_N006
	"62-N008",		/// VOX_62_N008
	"62-N010",		/// VOX_62_N010
	"62-N012",		/// VOX_62_N012
	"00-I600",		// VOX_KOTH_HILL_CAPTURED
	"00-I601",		// VOX_KOTH_HILL_ENEMY
	"00-I602",		// VOX_KOTH_HILL_CONTESTED
	"00-I603",		// VOX_TIME_30_SEC
	"00-I604",		// VOX_TIME_10_SEC
	"00-I605",		// VOX_SURV_RESPAWN
	"00-I606",		// VOX_CRATE_VETERAN
	"00-I607",		// VOX_CRATE_CLOAK
	"00-I608",		// VOX_CRATE_INVULN
	"00-I609",		// VOX_SURV_FINAL_KILL
	"00-I610",		// VOX_SIEGE_TRUCE_START
	"00-I611",		// VOX_SIEGE_TRUCE_1MIN
	"00-I612",		// VOX_SIEGE_TRUCE_OVER
	"00-I613",		// VOX_DERRICK_CAPTURED
	"00-I614",		// VOX_MODE_UNHOLY
	"00-I615",		// VOX_ENEMY_ION_READY
	"00-I616",		// VOX_ENEMY_ION_LAUNCHED
	"00-I617",		// VOX_ENEMY_CLUSTER_READY
	"00-I618",		// VOX_ENEMY_CHEM_READY
	"00-I619",		// VOX_ENEMY_EMP_READY
	"00-I620",		// VOX_ENEMY_FIRESTORM_ACTIVE
	"00-I621",		// VOX_HUNTER_SEEKER_READY
	"00-I622",		// VOX_ENEMY_HUNTER_LAUNCHED
	"00-I623",		// VOX_ENEMY_DROPPODS_INCOMING
	"00-I624",		// VOX_BEACON_PLACED
	"00-I625",		// VOX_OBSERVER_JOIN
	"00-I626",		// VOX_WDT_TERRITORY_WON
	"00-I627",		// VOX_WDT_TERRITORY_LOST
	"00-I628",		// VOX_WDT_CONTINENT_WON
	"00-I629",		// VOX_WDT_STRIKE_FORCE
	"00-I630",		// VOX_WDT_CAPITAL_SIEGE
	"00-I631",		// VOX_UPGRADE_NO_SLOT
	"00-I632",		// VOX_DROP_WAVE_INBOUND
	"00-I633",		// VOX_DROP_ZONE_CAPTURED
	"00-I634",		// VOX_DROP_ZONE_ENEMY
	"00-I635",		// VOX_DROP_ZONE_CONTESTED
	"00-I636",		// VOX_DROP_WAVE_DELAYED
	"00-I637",		// VOX_DROP_BAY_LOST
	"00-I638",		// VOX_SPY_FUNDS_STOLEN
	"00-I639",		// VOX_SPY_POWER_SABOTAGED
	"00-I640",		// VOX_SPY_RADAR_OFFLINE
	"00-I641",		// VOX_CHEAT_UNRATED
	"00-I642",		// VOX_STRUCTURE_GARRISONED
	"00-I643",		// VOX_STRUCTURE_ABANDONED
	"00-I644",		// VOX_KOTH_KING_OF_THE_HILL
	"00-I645",		// VOX_GARRISON_LOST
	"00-I646",		// VOX_GARRISON_UNDER_ATTACK
	"00-I647",		// VOX_TECH_CAPTURED
	"00-I648",		// VOX_HOSPITAL_CAPTURED
	"00-I649",		// VOX_ARMORY_CAPTURED
	"00-I650",		// VOX_MECH_BAY_CAPTURED
	"00-I651",		// VOX_MUTANT_HOVEL_CAPTURED
	"00-I652",		// VOX_ARRAY_CAPTURED
	"00-I653",		// VOX_TECH_LOST
	"00-I654",		// VOX_TECH_DESTROYED
	"00-I655",		// VOX_TECH_UNDER_ATTACK
	"00-I656",		// VOX_OUR_BUILDING_CAPTURED
	"00-I657",		// VOX_BASE_DEFENSES_UNDER_ATTACK
	"00-I658",		// VOX_POWER_RESTORED
	"00-I659",		// VOX_CONYARD_LOST
	"00-I660",		// VOX_WAR_FACTORY_LOST
	"00-I661",		// VOX_REFINERY_LOST
	"00-I662",		// VOX_LAST_STRUCTURE
	"00-I663",		// VOX_HARVESTER_LOST
	"00-I664",		// VOX_MCV_LOST
	"00-I665",		// VOX_ENGINEER_LOST
	"00-I666",		// VOX_ENEMY_UNITS_DETECTED
	"00-I667",		// VOX_ENEMY_SPOTTED
	"00-I668",		// VOX_ENEMY_TECH_CAPTURED
	"00-I669",		// VOX_KOTH_HILL_LOST
	"00-I670",		// VOX_KOTH_VICTORY
	"00-I671",		// VOX_KOTH_DEFEAT
	"00-I672",		// VOX_SURV_START
	"00-I673",		// VOX_SURV_ENEMY_RESPAWN
	"00-I674",		// VOX_SURV_CHAMPION
	"00-I675",		// VOX_CRATE_DARKNESS
	"00-I676",		// VOX_CRATE_TRAP
	"00-I677",		// VOX_MEGA_START
	"00-I678",		// VOX_DERRICK_UNDER_ATTACK
	"00-I679",		// VOX_DERRICK_LOST
	"00-I680",		// VOX_MODE_MEATGRINDER
	"00-I681",		// VOX_MODE_LANDRUSH
	"00-I682",		// VOX_MODE_DUEL
	"00-I683",		// VOX_MODE_TEAM_ALLIANCE
	"00-I684",		// VOX_MODE_FFA
	"00-I685",		// VOX_ENEMY_ION_CHARGING
	"00-I686",		// VOX_ENEMY_CLUSTER_CHARGING
	"00-I687",		// VOX_ENEMY_CHEM_CHARGING
	"00-I688",		// VOX_ENEMY_EMP_CHARGING
	"00-I689",		// VOX_ENEMY_EMP_LAUNCHED
	"00-I690",		// VOX_ENEMY_FIRESTORM_READY
	"00-I691",		// VOX_BEACON_UPDATED
	"00-I692",		// VOX_BEACON_REMOVED
	"00-I693",		// VOX_OBSERVER_MATCH_END
	"00-I694",		// VOX_WDT_CONTINENT_LOST
	"00-I695",		// VOX_WDT_TOUR_WON
	"00-I696",		// VOX_UPGRADE_INSTALLED
	"00-I697",		// VOX_TRANSMISSION_ABORTED
	"00-I698",		// VOX_TRANSMISSION_ENDED
	"00-I699",		// VOX_BUILDING_QUEUE_FULL
	"00-I700",		// VOX_CANNOT_SELL
	"00-I701",		// VOX_RETIRED_I701
	"00-I702",		// VOX_ACHIEVEMENT_UNLOCKED
	"00-I703",		// VOX_DROP_NO_BAY_NO_ZONE
	"00-I704",		// VOX_DROP_LZ_SET
	"00-I705",		// VOX_SPY_FUNDS_ACQUIRED
	"00-I706",		// VOX_HORDE_APPROACHING
	"00-I707",		// VOX_HORDE_LEVEL_CLEARED
	"00-I708",		// VOX_HORDE_TECH_UP
	"00-I709",		// VOX_SUDDEN_DEATH
	"00-I710",		// VOX_TIME_EXPIRED
	"00-I711",		// VOX_TACITUS_FRAGMENT_LOST
	"00-I712",		// VOX_TACITUS_FRAGMENT_RECOVERED
	"00-I713",		// VOX_TACITUS_BASE_RAIDED
	"00-I714",		// VOX_TACITUS_ENEMY_DECODING
	"00-I715",		// VOX_RALLY_POINT_SET
	"00-I716",		// VOX_ION_STORM_ACTIVE
	"00-I717",		// VOX_ION_STORM_CLEAR
	"00-I718",		// VOX_DEFEATED_GDI_TRAYNOR
	"00-I719",		// VOX_DEFEATED_GDI_MERCER
	"00-I720",		// VOX_DEFEATED_GDI_NOVAK
	"00-I721",		// VOX_DEFEATED_GDI_SUNDIATA
	"00-I722",		// VOX_DEFEATED_GDI_REYES
	"00-I723",		// VOX_DEFEATED_GDI_HALVORSEN
	"00-I724",		// VOX_DEFEATED_NOD_MALACHI
	"00-I725",		// VOX_DEFEATED_NOD_VESPER
	"00-I726",		// VOX_DEFEATED_NOD_DRAKOV
	"00-I727",		// VOX_DEFEATED_NOD_GIDEON
	"00-I728",		// VOX_DEFEATED_NOD_KAEL
	"00-I729",		// VOX_DEFEATED_NOD_MOROS
	"00-I730",		// VOX_COMPUTER_WAS_DEFEATED
};

/*
 * The loose file names of the Definitive Edition lines, in enum order from VOX_EXTENDED_FIRST:
 * Speech\EVA\<name>.wav and Speech\CABAL\<name>.wav.
 */
static char const * const ExtendedNames[] = {
	"VOX_KOTH_HILL_CAPTURED",
	"VOX_KOTH_HILL_ENEMY",
	"VOX_KOTH_HILL_CONTESTED",
	"VOX_TIME_30_SEC",
	"VOX_TIME_10_SEC",
	"VOX_SURV_RESPAWN",
	"VOX_CRATE_VETERAN",
	"VOX_CRATE_CLOAK",
	"VOX_CRATE_INVULN",
	"VOX_SURV_FINAL_KILL",
	"VOX_SIEGE_TRUCE_START",
	"VOX_SIEGE_TRUCE_1MIN",
	"VOX_SIEGE_TRUCE_OVER",
	"VOX_DERRICK_CAPTURED",
	"VOX_MODE_UNHOLY",
	"VOX_ENEMY_ION_READY",
	"VOX_ENEMY_ION_LAUNCHED",
	"VOX_ENEMY_CLUSTER_READY",
	"VOX_ENEMY_CHEM_READY",
	"VOX_ENEMY_EMP_READY",
	"VOX_ENEMY_FIRESTORM_ACTIVE",
	"VOX_HUNTER_SEEKER_READY",
	"VOX_ENEMY_HUNTER_LAUNCHED",
	"VOX_ENEMY_DROPPODS_INCOMING",
	"VOX_BEACON_PLACED",
	"VOX_OBSERVER_JOIN",
	"VOX_WDT_TERRITORY_WON",
	"VOX_WDT_TERRITORY_LOST",
	"VOX_WDT_CONTINENT_WON",
	"VOX_WDT_STRIKE_FORCE",
	"VOX_WDT_CAPITAL_SIEGE",
	"VOX_UPGRADE_NO_SLOT",
	"VOX_DROP_WAVE_INBOUND",
	"VOX_DROP_ZONE_CAPTURED",
	"VOX_DROP_ZONE_ENEMY",
	"VOX_DROP_ZONE_CONTESTED",
	"VOX_DROP_WAVE_DELAYED",
	"VOX_DROP_BAY_LOST",
	"VOX_SPY_FUNDS_STOLEN",
	"VOX_SPY_POWER_SABOTAGED",
	"VOX_SPY_RADAR_OFFLINE",
	"VOX_CHEAT_UNRATED",
	"VOX_STRUCTURE_GARRISONED",
	"VOX_STRUCTURE_ABANDONED",
	"VOX_KOTH_KING_OF_THE_HILL",
	"VOX_GARRISON_LOST",
	"VOX_GARRISON_UNDER_ATTACK",
	"VOX_TECH_CAPTURED",
	"VOX_HOSPITAL_CAPTURED",
	"VOX_ARMORY_CAPTURED",
	"VOX_MECH_BAY_CAPTURED",
	"VOX_MUTANT_HOVEL_CAPTURED",
	"VOX_ARRAY_CAPTURED",
	"VOX_TECH_LOST",
	"VOX_TECH_DESTROYED",
	"VOX_TECH_UNDER_ATTACK",
	"VOX_OUR_BUILDING_CAPTURED",
	"VOX_BASE_DEFENSES_UNDER_ATTACK",
	"VOX_POWER_RESTORED",
	"VOX_CONYARD_LOST",
	"VOX_WAR_FACTORY_LOST",
	"VOX_REFINERY_LOST",
	"VOX_LAST_STRUCTURE",
	"VOX_HARVESTER_LOST",
	"VOX_MCV_LOST",
	"VOX_ENGINEER_LOST",
	"VOX_ENEMY_UNITS_DETECTED",
	"VOX_ENEMY_SPOTTED",
	"VOX_ENEMY_TECH_CAPTURED",
	"VOX_KOTH_HILL_LOST",
	"VOX_KOTH_VICTORY",
	"VOX_KOTH_DEFEAT",
	"VOX_SURV_START",
	"VOX_SURV_ENEMY_RESPAWN",
	"VOX_SURV_CHAMPION",
	"VOX_CRATE_DARKNESS",
	"VOX_CRATE_TRAP",
	"VOX_MEGA_START",
	"VOX_DERRICK_UNDER_ATTACK",
	"VOX_DERRICK_LOST",
	"VOX_MODE_MEATGRINDER",
	"VOX_MODE_LANDRUSH",
	"VOX_MODE_DUEL",
	"VOX_MODE_TEAM_ALLIANCE",
	"VOX_MODE_FFA",
	"VOX_ENEMY_ION_CHARGING",
	"VOX_ENEMY_CLUSTER_CHARGING",
	"VOX_ENEMY_CHEM_CHARGING",
	"VOX_ENEMY_EMP_CHARGING",
	"VOX_ENEMY_EMP_LAUNCHED",
	"VOX_ENEMY_FIRESTORM_READY",
	"VOX_BEACON_UPDATED",
	"VOX_BEACON_REMOVED",
	"VOX_OBSERVER_MATCH_END",
	"VOX_WDT_CONTINENT_LOST",
	"VOX_WDT_TOUR_WON",
	"VOX_UPGRADE_INSTALLED",
	"VOX_TRANSMISSION_ABORTED",
	"VOX_TRANSMISSION_ENDED",
	"VOX_BUILDING_QUEUE_FULL",
	"VOX_CANNOT_SELL",
	"VOX_RETIRED_I701",
	"VOX_ACHIEVEMENT_UNLOCKED",
	"VOX_DROP_NO_BAY_NO_ZONE",
	"VOX_DROP_LZ_SET",
	"VOX_SPY_FUNDS_ACQUIRED",
	"VOX_HORDE_APPROACHING",
	"VOX_HORDE_LEVEL_CLEARED",
	"VOX_HORDE_TECH_UP",
	"VOX_SUDDEN_DEATH",
	"VOX_TIME_EXPIRED",
	"VOX_TACITUS_FRAGMENT_LOST",
	"VOX_TACITUS_FRAGMENT_RECOVERED",
	"VOX_TACITUS_BASE_RAIDED",
	"VOX_TACITUS_ENEMY_DECODING",
	"VOX_RALLY_POINT_SET",
	"VOX_ION_STORM_ACTIVE",
	"VOX_ION_STORM_CLEAR",
	"VOX_DEFEATED_GDI_TRAYNOR",
	"VOX_DEFEATED_GDI_MERCER",
	"VOX_DEFEATED_GDI_NOVAK",
	"VOX_DEFEATED_GDI_SUNDIATA",
	"VOX_DEFEATED_GDI_REYES",
	"VOX_DEFEATED_GDI_HALVORSEN",
	"VOX_DEFEATED_NOD_MALACHI",
	"VOX_DEFEATED_NOD_VESPER",
	"VOX_DEFEATED_NOD_DRAKOV",
	"VOX_DEFEATED_NOD_GIDEON",
	"VOX_DEFEATED_NOD_KAEL",
	"VOX_DEFEATED_NOD_MOROS",
	"VOX_COMPUTER_WAS_DEFEATED",
};
static_assert(sizeof(ExtendedNames) / sizeof(ExtendedNames[0]) == VOX_COUNT - VOX_EXTENDED_FIRST, "ExtendedNames must match the extended VoxType ids");

/*
 * Original lines the audit found missing for one voice. Each may play from the same loose file
 * convention, for that voice only and only while the original archive does not carry it.
 */
struct MissingVoxType {
	VoxType Voice;
	bool Cabal;
	char const * Name;
};
static MissingVoxType const MissingLines[] = {
	{VOX_DROP_PODS_READY, true, "VOX_DROP_PODS_READY"},
};


static SpeechQueueLogic::QueueState SpeakQueueState;
static SpeechQueueLogic::ReplayState SpeakReplay;
static EvaRegistry::Registry EvaReg;
static EvaRegistry::PriorityQueue EvaQueue;
static int CurrentEvaIndex = -1;
static std::unordered_set<std::string> MissingEvaNamesLogged;
using SpeechQueueLogic::Is_Extended;

static void Log_Missing_Eva_Name_Once(char const * name)
{
	if (name == NULL || name[0] == '\0') {
		return;
	}
	std::string key(name);
	for (char & ch : key) {
		ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	}
	if (MissingEvaNamesLogged.insert(key).second) {
		DebugString("EVA: missing announcement \"%s\"; staying silent.\n", name);
	}
}

static bool Is_Eva_Metadata_Key(char const * key)
{
	return(_stricmp(key, "Sound") == 0 ||
		_stricmp(key, "Text") == 0 ||
		_stricmp(key, "Category") == 0 ||
		_stricmp(key, "Priority") == 0 ||
		_stricmp(key, "Delay") == 0 ||
		_stricmp(key, "FShift") == 0 ||
		_stricmp(key, "Volume") == 0 ||
		_stricmp(key, "Control") == 0);
}

void Init_Eva_Registry(void)
{
	EvaReg.Reset();
	EvaQueue.Clear();
	CurrentEvaIndex = -1;
	MissingEvaNamesLogged.clear();

	CCFileClass eva_file("EVA.INI");
	if (!eva_file.Is_Available()) {
		return;
	}
	CCINIClass ini;
	if (!ini.Load(eva_file, false)) {
		DebugString("EVA: EVA.INI failed to load; keeping built-in announcements.\n");
		return;
	}

	if (ini.Is_Present("Defaults")) {
		EvaReg.DefaultSettings.Priority = EvaRegistry::Parse_Priority(ini.Get_String("Defaults", "Priority", "NORMAL").c_str(), EvaReg.DefaultSettings.Priority);
		EvaReg.DefaultSettings.DelaySeconds = EvaRegistry::Sanitize_Delay(ini.Get_Float("Defaults", "Delay", EvaReg.DefaultSettings.DelaySeconds), EvaReg.DefaultSettings.DelaySeconds);
		EvaReg.DefaultSettings.Volume = EvaRegistry::Sanitize_Volume(ini.Get_Float("Defaults", "Volume", EvaReg.DefaultSettings.Volume), EvaReg.DefaultSettings.Volume);
		EvaReg.DefaultSettings.FShift = EvaRegistry::Sanitize_FShift(ini.Get_Float("Defaults", "FShift", EvaReg.DefaultSettings.FShift), EvaReg.DefaultSettings.FShift);
	}

	int const list_count = ini.Entry_Count("DialogList");
	for (int i = 0; i < list_count; ++i) {
		char const * key = ini.Get_Entry("DialogList", i);
		if (key == NULL || key[0] == '\0') {
			continue;
		}
		std::string const section = ini.Get_String("DialogList", key, "");
		if (section.empty()) {
			continue;
		}
		EvaRegistry::Announcement entry;
		entry.Name = section;
		entry.Sound = section;
		entry.Priority = EvaReg.DefaultSettings.Priority;
		entry.DelaySeconds = EvaReg.DefaultSettings.DelaySeconds;
		entry.Volume = EvaReg.DefaultSettings.Volume;
		entry.FShift = EvaReg.DefaultSettings.FShift;

		if (ini.Is_Present(section.c_str())) {
			std::string const sound = ini.Get_String(section.c_str(), "Sound", "");
			if (!sound.empty()) {
				entry.Sound = sound;
			}
			entry.Text = ini.Get_String(section.c_str(), "Text", "");
			if (ini.Is_Present(section.c_str(), "Category")) {
				entry.Category = EvaRegistry::Parse_Category(ini.Get_String(section.c_str(), "Category", "Scenario").c_str(), entry.Category);
			}
			if (ini.Is_Present(section.c_str(), "Priority")) {
				entry.Priority = EvaRegistry::Parse_Priority(ini.Get_String(section.c_str(), "Priority", "NORMAL").c_str(), entry.Priority);
			}
			if (ini.Is_Present(section.c_str(), "Delay")) {
				entry.DelaySeconds = EvaRegistry::Sanitize_Delay(ini.Get_Float(section.c_str(), "Delay", entry.DelaySeconds), entry.DelaySeconds);
			}
			if (ini.Is_Present(section.c_str(), "Volume")) {
				entry.Volume = EvaRegistry::Sanitize_Volume(ini.Get_Float(section.c_str(), "Volume", entry.Volume), entry.Volume);
			}
			if (ini.Is_Present(section.c_str(), "FShift")) {
				entry.FShift = EvaRegistry::Sanitize_FShift(ini.Get_Float(section.c_str(), "FShift", entry.FShift), entry.FShift);
			}
			if (ini.Is_Present(section.c_str(), "Control")) {
				entry.Control = EvaRegistry::Parse_Control(ini.Get_String(section.c_str(), "Control", "STANDARD").c_str(), entry.Control);
			}
			int const sec_entries = ini.Entry_Count(section.c_str());
			for (int k = 0; k < sec_entries; ++k) {
				char const * ekey = ini.Get_Entry(section.c_str(), k);
				if (ekey != NULL && !Is_Eva_Metadata_Key(ekey)) {
					std::string const side_stem = ini.Get_String(section.c_str(), ekey, "");
					if (!side_stem.empty()) {
						entry.SideSounds.emplace_back(ekey, side_stem);
					}
				}
			}
		}
		EvaReg.Add_Entry(std::move(entry));
	}

	if (!EvaReg.Entries.empty()) {
		EvaReg.IsCustom = true;
		DebugString("EVA: loaded %d custom announcements from EVA.INI.\n", static_cast<int>(EvaReg.Entries.size()));
	} else {
		DebugString("EVA: EVA.INI defined no valid announcements; keeping built-in list.\n");
		EvaReg.Reset();
	}
}

EvaRegistry::Registry const & Get_Eva_Registry(void)
{
	return(EvaReg);
}

int Eva_Resolve_Name(char const * name)
{
	if (EvaReg.IsCustom) {
		return(EvaReg.Find_By_Name(name));
	}
	return(static_cast<int>(Resolve_Vox_From_Tables(name, Speech, ARRAY_SIZE(Speech), ExtendedNames, ARRAY_SIZE(ExtendedNames))));
}

char const * Eva_Entry_Name(int id)
{
	if (EvaReg.IsCustom) {
		if (id >= 0 && id < static_cast<int>(EvaReg.Entries.size())) {
			return(EvaReg.Entries[static_cast<size_t>(id)].Name.c_str());
		}
		return("none");
	}
	if (id >= VOX_FIRST && id < VOX_COUNT) {
		return(Speech[id]);
	}
	return("none");
}

static VoxType CurrentVoice = VOX_NONE;

static int SpeechVolume = 255;
static bool SpeechEnabled = true;
static CDTimerClass<SystemTimerClass> NewConstructCooldown;
static bool PendingNewConstruct = false;

/***************************************************************************
**	This is the pointer for the speech staging buffer. This buffer is used
**	to hold the currently speaking voice data. Since only one speech sample
**	is played at a time, this buffer is only as big as the largest speech
**	sample that can be played.
*/
void * SpeechBuffer[1];
VoxType SpeechRecord[1];

static int SpeechBufferIndex = 0;

static int const EXTENDED_COUNT = VOX_COUNT - VOX_EXTENDED_FIRST;
static int const EXTENDED_REPEAT_TICKS = TIMER_SECOND * 10;
static int const SPEECH_WAV_MAX_FILE = 8 * 1024 * 1024;
static int SpeechBufferCapacity[ARRAY_SIZE(SpeechBuffer)] = { SPEECH_BUFFER_SIZE };

static bool LooseVoiceCabal = false;
static signed char LooseFound[2][EXTENDED_COUNT];	// 0 not looked for yet, 1 present, -1 absent.
static CDTimerClass<SystemTimerClass> ExtendedRepeat[EXTENDED_COUNT];


static bool Ensure_Speech_Buffer(int slot, int needed)
{
	if (needed <= 0 || needed > SPEECH_WAV_MAX_FILE) {
		return(false);
	}
	if (SpeechBuffer[slot] != NULL && SpeechBufferCapacity[slot] >= needed) {
		return(true);
	}
	char * resized = new (std::nothrow) char[needed];
	if (resized == NULL) {
		return(false);
	}
	if (Audio_Available()) {
		Audio.Stop_Sample_Playing(SpeechBuffer[slot]);
	}
	SpeechRecord[slot] = VOX_NONE;
	delete [] static_cast<char *>(SpeechBuffer[slot]);
	SpeechBuffer[slot] = resized;
	SpeechBufferCapacity[slot] = needed;
	return(true);
}


/// <summary>
/// Fetches the loose file a line may play from for the mounted voice.
/// </summary>
/// <returns>Returns with the path, or NULL when the line never plays from a loose file.</returns>
static char const * Loose_Speech_Path(VoxType voice, char * path, size_t size)
{
	char const * name = NULL;
	if (Is_Extended(voice)) {
		name = ExtendedNames[voice - VOX_EXTENDED_FIRST];
	} else {
		for (MissingVoxType const & line : MissingLines) {
			if (line.Voice == voice && line.Cabal == LooseVoiceCabal) {
				name = line.Name;
			}
		}
	}
	if (name == NULL || !Options.IsExtendedAnnouncer) {
		return(NULL);
	}
	std::snprintf(path, size, "Speech\\%s\\%s.wav", LooseVoiceCabal ? "CABAL" : "EVA", name);
	return(path);
}


static bool Is_Extended_Voice_Present(VoxType voice)
{
	if (!Is_Extended(voice) || !Options.IsExtendedAnnouncer) {
		return(false);
	}
	if (voice >= VOX_DEFINITIVE_ONLY_FIRST && !Rulesets::Is_Definitive()) {
		return(false);
	}
	signed char & found = LooseFound[LooseVoiceCabal ? 1 : 0][voice - VOX_EXTENDED_FIRST];
	if (found == 0) {
		char path[MAX_PATH];
		found = (Loose_Speech_Path(voice, path, sizeof(path)) != NULL && CCFileClass(path).Is_Available()) ? 1 : -1;
	}
	return(found > 0);
}


/// <summary>
/// Fetches the neutral recording that replaces the stock line in the mounted voice (speechneutral.h).
/// </summary>
/// <returns>Returns with the path, or NULL when the stock line plays.</returns>
static char const * Neutral_Speech_Path(VoxType voice, char * path, size_t size)
{
	char const * name = SpeechNeutralLogic::Name_For(voice, LooseVoiceCabal);
	if (name == NULL) {
		return(NULL);
	}
	std::snprintf(path, size, "Speech\\%s\\%s.wav", LooseVoiceCabal ? "CABAL" : "EVA", name);
	bool const present = Options.IsExtendedAnnouncer && CCFileClass(path).Is_Available();
	return(SpeechNeutralLogic::Use_Neutral(voice, LooseVoiceCabal, Options.IsExtendedAnnouncer, present) ? path : NULL);
}


/// <summary>
/// Reads a .WAV (PCM or compressed such as IMA-ADPCM), .OGG, or .FLAC into the speech staging slot
/// as an uncompressed AUD sample, growing the slot buffer if needed.
/// </summary>
/// <returns>bool; Was a playable sample written?</returns>
static bool Read_WAV_Into_Slot(char const * path, int slot)
{
	CCFileClass file(path);
	if (!file.Is_Available()) {
		return(false);
	}
	int const size = file.Size();
	if (size <= 12 || size > SPEECH_WAV_MAX_FILE || !file.Open()) {
		return(false);
	}
	std::vector<unsigned char> data(static_cast<size_t>(size));
	int const got = file.Read(data.data(), size);
	file.Close();
	if (got != size) {
		return(false);
	}

	unsigned rate = 0;
	unsigned channels = 0;
	unsigned bits = 0;
	size_t data_offset = 0;
	size_t length = 0;
	size_t const max_payload = static_cast<size_t>(SPEECH_WAV_MAX_FILE) - sizeof(AUDHeaderType);
	if (Parse_Speech_WAV_Memory(data.data(), static_cast<size_t>(size), max_payload, rate, channels, bits, data_offset, length)) {
		int const total = static_cast<int>(sizeof(AUDHeaderType) + length);
		if (!Ensure_Speech_Buffer(slot, total)) {
			DebugString("Speech: %s could not allocate speech buffer (%d bytes)\n", path, total);
			return(false);
		}
		AUDHeaderType header;
		std::memset(&header, 0, sizeof(header));
		header.Rate = static_cast<unsigned short>(rate);
		header.Size = static_cast<int>(length);
		header.UncompSize = static_cast<int>(length);
		header.Flags = static_cast<unsigned char>(((channels == 2) ? AUD_FLAG_STEREO : 0) | ((bits == 16) ? AUD_FLAG_16BIT : 0));
		header.Compression = SCOMP_NONE;
		std::memcpy(SpeechBuffer[slot], &header, sizeof(header));
		std::memcpy(static_cast<unsigned char *>(SpeechBuffer[slot]) + sizeof(header), data.data() + data_offset, length);
		return(true);
	}

	ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 0, 0);
	ma_decoder dec;
	if (ma_decoder_init_memory(data.data(), data.size(), &cfg, &dec) != MA_SUCCESS) {
		DebugString("Speech: %s is not a playable audio file\n", path);
		return(false);
	}
	if (dec.outputChannels > 2 || dec.outputSampleRate > 65535) {
		ma_uint32 const want_ch = (dec.outputChannels > 2) ? 2u : dec.outputChannels;
		ma_uint32 const want_rate = (dec.outputSampleRate > 65535) ? 48000u : dec.outputSampleRate;
		ma_decoder_uninit(&dec);
		cfg = ma_decoder_config_init(ma_format_s16, want_ch, want_rate);
		if (ma_decoder_init_memory(data.data(), data.size(), &cfg, &dec) != MA_SUCCESS) {
			DebugString("Speech: %s is not a playable audio file\n", path);
			return(false);
		}
	}
	channels = dec.outputChannels;
	rate = dec.outputSampleRate;
	std::vector<int16_t> pcm;
	if ((channels == 1 || channels == 2) && rate >= 4000 && rate <= 65535) {
		size_t const max_samples = max_payload / sizeof(int16_t);
		int16_t chunk[4096];
		while (pcm.size() < max_samples) {
			ma_uint64 read_frames = 0;
			ma_decoder_read_pcm_frames(&dec, chunk, 4096 / static_cast<ma_uint64>(channels), &read_frames);
			if (read_frames == 0) break;
			size_t const samples = std::min(static_cast<size_t>(read_frames) * static_cast<size_t>(channels), max_samples - pcm.size());
			pcm.insert(pcm.end(), chunk, chunk + samples);
		}
	}
	ma_decoder_uninit(&dec);
	if (pcm.empty() || (channels != 1 && channels != 2) || rate < 4000 || rate > 65535) {
		DebugString("Speech: %s is not a playable audio file\n", path);
		return(false);
	}
	size_t const decoded_bytes = pcm.size() * sizeof(int16_t);
	int const total = static_cast<int>(sizeof(AUDHeaderType) + decoded_bytes);
	if (!Ensure_Speech_Buffer(slot, total)) {
		DebugString("Speech: %s could not allocate speech buffer (%d bytes)\n", path, total);
		return(false);
	}
	AUDHeaderType header;
	std::memset(&header, 0, sizeof(header));
	header.Rate = static_cast<unsigned short>(rate);
	header.Size = static_cast<int>(decoded_bytes);
	header.UncompSize = static_cast<int>(decoded_bytes);
	header.Flags = static_cast<unsigned char>(((channels == 2) ? AUD_FLAG_STEREO : 0) | AUD_FLAG_16BIT);
	header.Compression = SCOMP_NONE;
	std::memcpy(SpeechBuffer[slot], &header, sizeof(header));
	std::memcpy(static_cast<unsigned char *>(SpeechBuffer[slot]) + sizeof(header), pcm.data(), decoded_bytes);
	return(true);
}


static bool Read_AUD_Into_Slot(char const * path, int slot)
{
	CCFileClass file(path);
	if (!file.Is_Available()) {
		return(false);
	}
	int const size = file.Size();
	int const needed = (size > 0) ? size : SPEECH_BUFFER_SIZE;
	if (needed < static_cast<int>(sizeof(AUDHeaderType)) || !Ensure_Speech_Buffer(slot, needed)) {
		return(false);
	}
	int const got = file.Read(SpeechBuffer[slot], SpeechBufferCapacity[slot]);
	file.Close();
	return(got >= static_cast<int>(sizeof(AUDHeaderType)));
}

static void Start_Eva_Entry(int reg_id)
{
	if (reg_id < 0 || reg_id >= static_cast<int>(EvaReg.Entries.size())) {
		return;
	}
	EvaRegistry::Announcement const & entry = EvaReg.Entries[static_cast<size_t>(reg_id)];
	char const * side_name = LooseVoiceCabal ? "Nod" : "GDI";
	std::string const stem = EvaReg.Resolve_Sound_Stem(reg_id, side_name);
	if (EvaRegistry::Should_Show_Subtitle(Options.SubtitleMode, entry.Category, !entry.Text.empty())) {
		Speech_Caption_Post_Text(stem.c_str(), entry.Text.c_str(), LooseVoiceCabal);
	}
	if (Debug_Quiet || !Audio_Available() || SpeechVolume <= 0) {
		return;
	}

	SpeechBufferIndex = (SpeechBufferIndex + 1) % ARRAY_SIZE(SpeechRecord);
	SpeechRecord[SpeechBufferIndex] = VOX_NONE;

	char path[MAX_PATH];
	void const * sample = NULL;
	_makepath(path, NULL, NULL, stem.c_str(), ".WAV");
	if (Read_WAV_Into_Slot(path, SpeechBufferIndex)) {
		sample = SpeechBuffer[SpeechBufferIndex];
	} else {
		_makepath(path, NULL, NULL, stem.c_str(), ".AUD");
		if (Read_AUD_Into_Slot(path, SpeechBufferIndex)) {
			sample = SpeechBuffer[SpeechBufferIndex];
		}
	}

	if (sample == NULL) {
		MissionTrace::Log("eva %s (%s) has no recording to play", entry.Name.c_str(), stem.c_str());
		return;
	}
	int const vol = EvaRegistry::Effective_Volume(SpeechVolume, entry.Volume);
	int const pitch = EvaRegistry::Pitch_Permille(entry.FShift);
	Announce_Duck_Line(sample, Audio.Play_Sample(sample, 255, vol, 0, pitch));
	CurrentEvaIndex = reg_id;
}

static void Speak_Eva_Index(int reg_id, bool now)
{
	if (!EvaReg.IsCustom || reg_id < 0 || reg_id >= static_cast<int>(EvaReg.Entries.size())) {
		return;
	}
	EvaRegistry::Announcement const & entry = EvaReg.Entries[static_cast<size_t>(reg_id)];
	if (!SpeechEnabled && strncmp(entry.Sound.c_str(), "00-", 3) == 0) {
		return;
	}
	if (Debug_Quiet || !Audio_Available() || SpeechVolume <= 0) {
		if (EvaRegistry::Should_Show_Subtitle(Options.SubtitleMode, entry.Category, !entry.Text.empty())) {
			char const * side_name = LooseVoiceCabal ? "Nod" : "GDI";
			std::string const stem = EvaReg.Resolve_Sound_Stem(reg_id, side_name);
			Speech_Caption_Post_Text(stem.c_str(), entry.Text.c_str(), LooseVoiceCabal);
		}
		return;
	}
	EvaRegistry::PriorityQueue::SubmitResult const res = EvaQueue.Submit(reg_id, entry.Control, entry.Priority, now, CurrentEvaIndex);
	if (res == EvaRegistry::PriorityQueue::SubmitResult::InterruptNow) {
		Audio.Stop_Sample_Playing(SpeechBuffer[SpeechBufferIndex]);
		CurrentEvaIndex = -1;
		SpeakTimer = 0;
		Speak_AI();
	} else if (res == EvaRegistry::PriorityQueue::SubmitResult::Queued) {
		if (now) {
			SpeakTimer = 0;
		} else if (CurrentEvaIndex < 0 && !Audio.Is_Sample_Playing(SpeechBuffer[SpeechBufferIndex])) {
			SpeakTimer = EvaRegistry::Delay_Ticks(entry.DelaySeconds, TIMER_SECOND);
		}
		Speak_AI();
	}
}

void Speak_By_Name(char const * name, bool now)
{
	if (name == NULL || name[0] == '\0' || EvaRegistry::Equals_Ignore_Case(name, "none") || EvaRegistry::Equals_Ignore_Case(name, "<none>")) {
		return;
	}
	if (EvaReg.IsCustom) {
		int const reg_id = EvaReg.Find_By_Name(name);
		if (reg_id < 0) {
			Log_Missing_Eva_Name_Once(name);
			return;
		}
		Speak_Eva_Index(reg_id, now);
		return;
	}
	VoxType const resolved = Vox_From_Name(name);
	if (resolved != VOX_NONE) {
		Speak(resolved, now);
	} else {
		Log_Missing_Eva_Name_Once(name);
	}
}

void Serialize_Eva_Registry(SaveStreamClass & stream)
{
	bool custom = EvaReg.IsCustom;
	stream.Serialize(custom);
	int count = custom ? static_cast<int>(EvaReg.Entries.size()) : 0;
	stream.Serialize(count);
	if (stream.Is_Loading()) {
		EvaQueue.Clear();
		CurrentEvaIndex = -1;
		if (count < 0 || count > 4096) {
			stream.Fail();
			return;
		}
		for (int i = 0; i < count; ++i) {
			std::string saved_name;
			stream.Serialize(saved_name);
			if (custom && EvaReg.IsCustom && !EvaReg.Validate_Required_Name(saved_name.c_str())) {
				DebugString("EVA: saved announcement \"%s\" is missing from active EVA.INI.\n", saved_name.c_str());
			}
		}
	} else {
		for (int i = 0; i < count; ++i) {
			stream.Serialize(EvaReg.Entries[static_cast<size_t>(i)].Name);
		}
	}
}


/// <summary>
/// Picks the loose speech voice: CABAL for Nod, EVA for every other side. Prep_Speech_For_Side
/// calls it whenever it mounts a side's speech archive.
/// </summary>
void Set_Speech_Voice(bool cabal)
{
	// Every scenario start and load mounts a voice, so the per-match notes start over here.
	Speech_Clear_Match();
	if (cabal != LooseVoiceCabal) {
		LooseVoiceCabal = cabal;
		for (int index = 0; index < ARRAY_SIZE(SpeechRecord); index++) {
			SpeechRecord[index] = VOX_NONE;
		}
	}
	std::memset(LooseFound, 0, sizeof(LooseFound));
}


/// <summary>
/// Can this Definitive Edition line be spoken now? It needs the option on, a file for the
/// mounted voice, and its repeat delay to have run out.
/// </summary>
bool Is_Extended_Voice_Ready(VoxType voice)
{
	return(Is_Extended_Voice_Present(voice) && ExtendedRepeat[voice - VOX_EXTENDED_FIRST] == 0);
}


/// <summary>
/// Chooses between a Definitive Edition line and the original line spoken at the same event.
/// </summary>
/// <returns>Returns with the new line when it has a file for the mounted voice, the option is on
/// and its repeat delay has run out, otherwise with the fallback (which may be VOX_NONE), so the
/// original line is never lost to the new line's repeat delay.</returns>
VoxType Extended_Voice_Or(VoxType voice, VoxType fallback)
{
	return(Is_Extended_Voice_Ready(voice) ? voice : fallback);
}


/// <summary>
/// Can an original line that the original game never spoke at this event be spoken? Such restored
/// lines follow the Definitive announcer option and need a recording in the mounted voice.
/// </summary>
bool Is_Restored_Voice_Ready(VoxType voice)
{
	return(Options.IsExtendedAnnouncer && Rulesets::Is_Definitive() && Is_Original_Voice_Present(voice));
}


VoxType Restored_Voice_Or(VoxType voice, VoxType fallback)
{
	return(Is_Restored_Voice_Ready(voice) ? voice : fallback);
}


/*
 * Houses that resigned in this match, by heap id. Presentation only: it picks the resignation lines
 * over the defeat lines and is never saved, so a reloaded match speaks the defeat lines.
 */
static std::vector<bool> ResignedHouses;


void Speech_Note_Resign(HouseClass const * house)
{
	if (house == NULL) {
		return;
	}
	int const id = house->Fetch_Heap_ID();
	if (id >= 0) {
		if ((int)ResignedHouses.size() <= id) {
			ResignedHouses.resize(id + 1, false);
		}
		ResignedHouses[id] = true;
	}
}


bool Speech_Has_Resigned(HouseClass const * house)
{
	if (house == NULL) {
		return(false);
	}
	int const id = house->Fetch_Heap_ID();
	return(id >= 0 && id < (int)ResignedHouses.size() && ResignedHouses[id]);
}


void Speech_Clear_Match(void)
{
	ResignedHouses.clear();
}


/// <summary>
/// Fetches the line announced when another house is defeated (speechdefeat.h): a computer is
/// named by its commander when the mounted voice has that recording.
/// </summary>
VoxType Speech_Defeat_Line(HouseClass const * house)
{
	if (house == NULL) {
		return(VOX_PLAYER_WAS_DEFEATED);
	}
	bool const human = house->Is_Human_Player();
	bool const resigned = Speech_Has_Resigned(house);
	VoxType const voice = SpeechDefeatLogic::Defeat_Line(human, resigned, (char const *)house->IniName, Options.IsExtendedAnnouncer,
		Is_Restored_Voice_Ready(VOX_PLAYER_HAS_RESIGNED), [](VoxType line) { return(Is_Extended_Voice_Present(line)); });
	if (MissionTrace::Is_On()) {
		char path[MAX_PATH];
		char const * file = Loose_Speech_Path(voice, path, sizeof(path));
		if (file == NULL) {
			file = Neutral_Speech_Path(voice, path, sizeof(path));
		}
		MissionTrace::Log("defeat line for \"%s\" (%s%s): %s %s", (char const *)house->IniName, human ? "human" : "computer",
			resigned ? ", resigned" : "", Speech[voice], file != NULL ? file : "(speech archive)");
	}
	return(voice);
}

#ifdef _DEBUG
/***********************************************************************************************
 * Speech_Name -- Fetches the name for the voice specified.                                    *
 *                                                                                             *
 *    Use this routine to fetch the ASCII name of the speech id specified. Typical use of this *
 *    would be to build a displayable list of the speech types. The trigger system uses this   *
 *    so that a speech type can be selected.                                                   *
 *                                                                                             *
 * INPUT:   speech   -- The speech type id to convert to ASCII string.                         *
 *                                                                                             *
 * OUTPUT:  Returns with a pointer to the speech ASCII representation of the speech id type.   *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/01/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
char const * Speech_Name(VoxType speech)
{
	if (speech == VOX_NONE) return("none");
	return(Speech[speech]);
}
#endif


/// <summary>
/// Converts a rules voice name or filename stem into its VoxType without remapping absent values.
/// </summary>
VoxType Vox_From_Name(char const * name)
{
	if (EvaReg.IsCustom) {
		int const idx = EvaReg.Find_By_Name(name);
		return(idx >= 0 ? static_cast<VoxType>(idx) : VOX_NONE);
	}
	return(Resolve_Vox_From_Tables(name, Speech, ARRAY_SIZE(Speech), ExtendedNames, ARRAY_SIZE(ExtendedNames)));
}


/// <summary>
/// May the line be spoken while a script has the EVA voice set silenced? Only lines outside the
/// "00-" and "01-" announcer sets may.
/// </summary>
static bool Is_Speech_Allowed(VoxType voice)
{
	return(SpeechEnabled || strncmp(Speech[voice], "00-", 3) && strncmp(Speech[voice], "01-", 3));
}


/// <summary>
/// Shows the caption of a line that is being spoken, or would be with speech muted. These five
/// events print their own message in the same tick, so they get no second text.
/// </summary>
static void Caption_Voice(VoxType voice)
{
	if (voice == VOX_LOW_POWER || voice == VOX_ION_STORM_APPROACHING || voice == VOX_ION_STORM_CLEAR || voice == VOX_ALLIANCE_FORMED || voice == VOX_ALLIANCE_BROKEN) {
		return;
	}
	Speech_Caption_Post(Speech[voice], LooseVoiceCabal);
}


/// <summary>
/// Is there a recording of the line for the mounted voice, in the speech archive or as a loose file?
/// </summary>
static bool Is_Speech_File_Present(VoxType voice)
{
	char name[MAX_PATH];
	_makepath(name, NULL, NULL, Speech[voice], ".WAV");
	if (CCFileClass(name).Is_Available()) {
		return(true);
	}
	_makepath(name, NULL, NULL, Speech[voice], ".AUD");
	if (CCFileClass(name).Is_Available()) {
		return(true);
	}
	return(Loose_Speech_Path(voice, name, sizeof(name)) != NULL && CCFileClass(name).Is_Available());
}


/// <summary>
/// Does the mounted speech archive carry the original recording of this line?
/// </summary>
bool Is_Original_Voice_Present(VoxType voice)
{
	if (voice < VOX_FIRST || voice >= VOX_COUNT) {
		return(false);
	}
	char name[MAX_PATH];
	_makepath(name, NULL, NULL, Speech[voice], ".WAV");
	if (CCFileClass(name).Is_Available()) {
		return(true);
	}
	_makepath(name, NULL, NULL, Speech[voice], ".AUD");
	return(CCFileClass(name).Is_Available());
}


/***********************************************************************************************
 * Speak -- Computer speaks to the player.                                                     *
 *                                                                                             *
 *    This routine is used to have the game computer (EVA) speak to the player.                *
 *                                                                                             *
 * INPUT:   voice -- The voice number to speak (see defines.h).                                *
 *                                                                                             *
 * OUTPUT:  Returns with the handle of the playing speech (-1 if no voice started).            *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   11/12/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void Speak(VoxType voice, bool now)
{
	if (EvaReg.IsCustom) {
		int const reg_id = EvaReg.Translate_Legacy_Id(static_cast<int>(voice), Speech, ARRAY_SIZE(Speech));
		if (reg_id < 0) {
			if (voice >= VOX_FIRST && voice < VOX_COUNT) {
				Log_Missing_Eva_Name_Once(Speech[voice]);
			}
			return;
		}
		Speak_Eva_Index(reg_id, now);
		return;
	}
	MissionTrace::Log("speak %s (volume %d, audio %d, EVA lines %s)", voice >= VOX_FIRST && voice < VOX_COUNT ? Speech[voice] : "none", SpeechVolume, (int)Audio_Available(), SpeechEnabled ? "on" : "muted by DISABLE_SPEECH");
	if (MissionTrace::Is_On()) {
		char neutral[MAX_PATH];
		if (Neutral_Speech_Path(voice, neutral, sizeof(neutral)) != NULL) {
			MissionTrace::Log("speak %s recording %s", Speech[voice], neutral);
		}
	}
	if (voice == VOX_NEW_CONSTRUCT && NewConstructCooldown > 0) {
		return;
	}
	if (voice == VOX_NEW_CONSTRUCT && (!SpeakQueueState.Empty() || (CurrentVoice != VOX_NONE && CurrentVoice != voice))) {
		PendingNewConstruct = true;
		return;
	}
	if (Is_Extended(voice) && !Is_Extended_Voice_Ready(voice)) {
		return;
	}

	// "Unit lost" is news of this moment. As in the original game it does not wait behind a line that is itself waiting,
	// or it would be heard long after the fight, when nothing is being lost.
	if (voice == VOX_UNIT_LOST && SpeakQueueState.Holds_Original()) {
		MissionTrace::Log("speak %s dropped: other lines are waiting", Speech[voice]);
		return;
	}

	// With the volume at zero or no audio device the line cannot play, but its caption still shows.
	if (!Debug_Quiet && (SpeechVolume <= 0 || !Audio_Available())) {
		if (AccessOptions.AnnouncerCaptions && voice != VOX_NONE && Is_Speech_Allowed(voice) && Is_Speech_File_Present(voice)) {
			if (Is_Extended(voice) && !SpeechDefeatLogic::Is_Defeat_Line(voice)) {
				ExtendedRepeat[voice - VOX_EXTENDED_FIRST] = EXTENDED_REPEAT_TICKS;
			}
			if (voice == VOX_NEW_CONSTRUCT) {
				NewConstructCooldown = TIMER_SECOND * 5;
			}
			Caption_Voice(voice);
		}
		return;
	}

	if (!Debug_Quiet && SpeechVolume > 0 && Audio_Available() && voice != VOX_NONE && Is_Speech_Allowed(voice)) {
		bool const was_idle = SpeakQueueState.Empty() && CurrentVoice == VOX_NONE && !Audio.Is_Sample_Playing(SpeechBuffer[SpeechBufferIndex]);
		if (SpeakQueueState.Push(voice, CurrentVoice)) {
			if (Is_Extended(voice) && !SpeechDefeatLogic::Is_Defeat_Line(voice)) {
				ExtendedRepeat[voice - VOX_EXTENDED_FIRST] = EXTENDED_REPEAT_TICKS;
			}
			if (voice == VOX_NEW_CONSTRUCT) {
				NewConstructCooldown = TIMER_SECOND * 5;
			}
			if (now) {
				SpeakTimer = 0;
			} else if (was_idle && SpeakTimer == 0) {
				SpeakTimer = TIMER_SECOND;
			}
			Speak_AI();
		} else {
			MissionTrace::Log("speak %s dropped: already playing, queued, or the queue is full", Speech[voice]);
		}
	} else if (voice != VOX_NONE && !Debug_Quiet) {
		MissionTrace::Log("speak %s not played: %s", Speech[voice], SpeechVolume <= 0 ? "voice volume is zero" : (!Audio_Available() ? "no audio device" : "EVA and CABAL lines are muted"));
	}
}


/***********************************************************************************************
 * Speak_AI -- Handles starting the EVA voices.                                                *
 *                                                                                             *
 *    This starts the EVA voice talking as well. If there is any speech request in the queue,  *
 *    it will be started when the current voice is finished. Call this routine as often as     *
 *    possible (once per game tick is sufficient).                                             *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/27/1994 JLB : Created.                                                                 *
 *   10/11/1996 JLB : Handles multiple speech buffers.                                         *
 *=============================================================================================*/
void Speak_AI(void)
{
	if (Debug_Quiet || !Audio_Available()) return;

	if (EvaReg.IsCustom) {
		if ((CurrentEvaIndex >= 0 || !EvaQueue.Empty()) && !Audio.Is_Sample_Playing(SpeechBuffer[SpeechBufferIndex]) && SpeakTimer == 0) {
			CurrentEvaIndex = -1;
			if (!EvaQueue.Empty()) {
				int const next_id = EvaQueue.Pop_Next();
				if (next_id >= 0) {
					Start_Eva_Entry(next_id);
				}
			}
		}
		return;
	}

	if ((CurrentVoice != VOX_NONE || !SpeakQueueState.Empty()) && !Audio.Is_Sample_Playing(SpeechBuffer[SpeechBufferIndex]) && SpeakTimer == 0) {
		CurrentVoice = VOX_NONE;
		if (!SpeakQueueState.Empty()) {
			VoxType const next = SpeakQueueState.Pop();
			bool const replay = SpeakReplay.Started(next);

			/*
			**	Try to find a previously loaded copy of the EVA speech in one of the
			**	speech buffers.
			*/
			void const * speech = NULL;
			for (int index = 0; index < ARRAY_SIZE(SpeechRecord); index++) {
				if (SpeechRecord[index] == next) {
					speech = SpeechBuffer[index];
					break;
				}
			}

			/*
			**	If a previous copy could not be located, then load the requested
			**	voice into the oldest buffer available.
			*/
			if (speech == NULL) {
				SpeechBufferIndex = (SpeechBufferIndex + 1) % ARRAY_SIZE(SpeechRecord);
				SpeechRecord[SpeechBufferIndex] = VOX_NONE;

				char name[MAX_PATH];

				_makepath(name, NULL, NULL, Speech[next], ".WAV");
				char neutral[MAX_PATH];
				if ((Neutral_Speech_Path(next, neutral, sizeof(neutral)) != NULL && Read_WAV_Into_Slot(neutral, SpeechBufferIndex)) || Read_WAV_Into_Slot(name, SpeechBufferIndex)) {
					speech = SpeechBuffer[SpeechBufferIndex];
					SpeechRecord[SpeechBufferIndex] = next;
				} else {
					_makepath(name, NULL, NULL, Speech[next], ".AUD");
					if (Read_AUD_Into_Slot(name, SpeechBufferIndex)) {
						speech = SpeechBuffer[SpeechBufferIndex];
						SpeechRecord[SpeechBufferIndex] = next;
					} else if (Loose_Speech_Path(next, name, sizeof(name)) != NULL && Read_WAV_Into_Slot(name, SpeechBufferIndex)) {
						speech = SpeechBuffer[SpeechBufferIndex];
						SpeechRecord[SpeechBufferIndex] = next;
					}
				}
			}

			/*
			**	Since the speech file was loaded, play it.
			*/
			if (speech == NULL) {
				MissionTrace::Log("speech %s has no recording to play", Speech[next]);
			}
			if (speech != NULL) {
				MissionTrace::Log(replay ? "speech %s starts again (losing the focus cut it off)" : "speech %s starts", Speech[next]);
				Announce_Duck_Line(speech, Audio.Play_Sample(speech, 255, SpeechVolume));
				CurrentVoice = next;
				Caption_Voice(next);
			}
		}
	}

	if (PendingNewConstruct && SpeakQueueState.Empty() && CurrentVoice == VOX_NONE && !Audio.Is_Sample_Playing(SpeechBuffer[SpeechBufferIndex])) {
		PendingNewConstruct = false;
		Speak(VOX_NEW_CONSTRUCT);
	}
}


/***********************************************************************************************
 * Stop_Speaking -- Forces the EVA voice to stop talking.                                      *
 *                                                                                             *
 *    Use this routine to immediately stop the EVA voice from speaking. It also clears out     *
 *    the pending voice queue.                                                                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   12/27/1994 JLB : Created.                                                                 *
 *=============================================================================================*/
void Stop_Speaking(void)
{
	SpeakQueueState.Clear();
	EvaQueue.Clear();
	SpeakReplay.Clear();
	CurrentVoice = VOX_NONE;
	CurrentEvaIndex = -1;
	PendingNewConstruct = false;
	NewConstructCooldown = 0;
	Audio.Stop_Sample_Playing(SpeechBuffer[SpeechBufferIndex]);
}


/***********************************************************************************************
 * Is_Speaking -- Checks to see if the eva voice is still playing.                             *
 *                                                                                             *
 *    Call this routine when the EVA voice being played needs to be checked. A typical use     *
 *    of this would be when some action needs to be delayed until the voice has finished --    *
 *    say the end of the game.                                                                 *
 *                                                                                             *
 * INPUT:   none                                                                               *
 *                                                                                             *
 * OUTPUT:  bool; Is the EVA voice still playing?                                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   03/12/1995 JLB : Created.                                                                 *
 *=============================================================================================*/
bool Is_Speaking(void)
{
	Speak_AI();
	if (!Debug_Quiet && Audio_Available() && (!SpeakQueueState.Empty() || !EvaQueue.Empty() || Audio.Is_Sample_Playing(SpeechBuffer[SpeechBufferIndex]))) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Whether a line waits in the queue to be spoken after the one playing now.
/// </summary>
bool Is_Speech_Queued(void)
{
	return(!SpeakQueueState.Empty() || !EvaQueue.Empty());
}


/// <summary>
/// The game loses the focus and every sample is about to stop. Remembers the line being spoken,
/// unless its voice has already been heard to the end, so it can be spoken again on return.
/// </summary>
void Speech_Focus_Lost(void)
{
	bool const playing = !Debug_Quiet && Audio_Available() && CurrentVoice != VOX_NONE && Audio.Is_Sample_Playing(SpeechBuffer[SpeechBufferIndex]);
	SpeakReplay.Focus_Lost(playing ? CurrentVoice : VOX_NONE, playing && Announce_Duck_Line_Voice_Over(), ScenarioActive);
}


/// <summary>
/// The focus is back. A line the loss cut off is spoken again from its start, ahead of the queue
/// and without the lead-in, unless the match it was cut in has ended meanwhile.
/// </summary>
void Speech_Focus_Restored(void)
{
	VoxType const voice = SpeakReplay.Focus_Restored(ScenarioActive);
	if (voice == VOX_NONE) return;
	if (SpeakQueueState.Push_Front(voice)) {
		MissionTrace::Log("speech %s cut off by losing the focus; spoken again", Speech[voice]);
		SpeakTimer = 0;
	}
}


/// <summary>
/// Sets the volume that the EVA voice plays at.
/// The options screen calls this as the player drags the voice slider. Any speech already
/// playing has its volume adjusted to match, so the change is heard immediately.
/// </summary>
/// <param name="volume">The desired volume, where 255 is the loudest.</param>
void Set_Speech_Volume(int volume)
{
	SpeechVolume = std::min(volume, 255);
	if (!Debug_Quiet && Audio_Available()) {
		Audio.Set_Sample_Volume(SpeechBuffer[SpeechBufferIndex], SpeechVolume);
	}
}


/// <summary>
/// Sets whether the EVA voice lines may be spoken.
/// The trigger system uses this to keep EVA quiet while a scripted sequence plays. With
/// it turned off, only the speech outside the EVA voice set is allowed through.
/// </summary>
/// <param name="state">Should EVA be allowed to speak her own lines?</param>
void Set_Speech_State(bool state)
{
	SpeechEnabled = state;
}


/// <summary>
/// Determines if the EVA voice lines are enabled.
/// </summary>
/// <returns>bool; Is EVA allowed to speak her own lines?</returns>
bool Get_Speech_State(void)
{
	return(SpeechEnabled);
}


/// <summary>
/// Records the file of every added announcer line for both voices, and of the duel lines (audiolog.h).
/// </summary>
void Speech_Log_Requests(void)
{
	char path[MAX_PATH];
	for (int cabal = 0; cabal < 2; cabal++) {
		for (char const * name : ExtendedNames) {
			std::snprintf(path, sizeof(path), "Speech\\%s\\%s.wav", cabal ? "CABAL" : "EVA", name);
			Audio_Log_Request("speech", path);
		}
		for (int line = 1; line <= 15; line++) {
			std::snprintf(path, sizeof(path), "Speech\\Duel\\%s\\%02d.wav", cabal ? "CABAL" : "EVA", line);
			Audio_Log_Request("duel", path);
		}
	}
	for (MissingVoxType const & line : MissingLines) {
		std::snprintf(path, sizeof(path), "Speech\\%s\\%s.wav", line.Cabal ? "CABAL" : "EVA", line.Name);
		Audio_Log_Request("speech", path);
	}
	for (SpeechNeutralLogic::NeutralLine const & line : SpeechNeutralLogic::LINES) {
		std::snprintf(path, sizeof(path), "Speech\\%s\\%s.wav", line.Cabal ? "CABAL" : "EVA", line.Name);
		Audio_Log_Request("speech", path);
	}
}
