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

/* $Header: /counterstrike/SAVELOAD.CPP 9     3/17/97 1:04a Steve_tall $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : SAVELOAD.CPP                                                 *
 *                                                                                             *
 *                   Programmer : Joe L. Bostic                                                *
 *                                                                                             *
 *                   Start Date : August 23, 1994                                              *
 *                                                                                             *
 *                  Last Update : July 8, 1996 [JLB]                                           *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   Code_All_Pointers -- Code all pointers.                                                   *
 *   Decode_All_Pointers -- Decodes all pointers.                                              *
 *   Get_Savefile_Info -- gets description, scenario #, house                                  *
 *   Load_Game -- loads a saved game                                                           *
 *   Load_MPlayer_Values -- Loads multiplayer-specific values                                  *
 *   Load_Misc_Values -- loads miscellaneous variables                                         *
 *   MPlayer_Save_Message -- pops up a "saving..." message                                     *
 *   Put_All -- Store all save game data to the pipe.                                          *
 *   Reconcile_Players -- Reconciles loaded data with the 'Players' vector                     *
 *   Save_Game -- saves a game to disk                                                         *
 *   Save_MPlayer_Values -- Saves multiplayer-specific values                                  *
 *   Save_Misc_Values -- saves miscellaneous variables                                         *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#define INCLUDE_COM
#include "always.h"
#include "badlandsfloodruntime.h"
#include "gasvents.h"
#include "habitatmap.h"
#include "simcache.h"

#include "saveload.h"
#include "savestamps.h"
#include "sidebarside.h"
#include <atomic>
#include <optional>
#include <random>

#include "_logic.h"
#include "_map.h"
#include "_rect.h"
#include "_rules.h"
#include "_script.h"
#include "_tactica.h"
#include "_theater.h"
#include "_uicontrol.h"
#include "_vanim.h"
#include "_warhead.h"
#include "_weapon.h"
#include "achievements.h"
#include "aifix.h"
#include "aimemory.h"
#include "aiseat.h"
#include "horde.h"
#include "aircraft.h"
#include "beacon.h"
#include "flare.h"
#include "buildplan.h"
#include "buildlevelplan.h"
#include "paveplan.h"
#include "queue.h"
#include "wallrise.h"
#include "collapsefx.h"
#include "infantryphysicsfx.h"
#include "plantfall.h"
#include "structfx.h"
#include "hitsparks.h"
#include "rollerfx.h"
#include "amphibfx.h"
#include "leapfx.h"
#include "gpubirds.h"
#include "gpucrowds.h"
#include "gpumesh.h"
#include "gpusprite.h"
#include "gputerrain.h"
#include "roadtraffic.h"
#include "simcrowd.h"
#include "shaderfx.h"
#include "spritefx.h"
#include "cmdstats.h"
#include "cratemath.h"
#include "airctype.h"
#include "aitrig.h"
#include "alphashp.h"
#include "anim.h"
#include "animtype.h"
#include "blight.h"
#include "building.h"
#include "bridge3d.h"
#include "building3d.h"
#include "lowbridge3d.h"
#include "narrowbridge3d.h"
#include "tunnel3d.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "cheats.h"
#include "classlist.h"
#include "commander.h"
#include "data.h"
#include "dbgprint.h"
#include "devoptions.h"
#include "empulse.h"
#include "enviro.h"
#include "factory.h"
#include "fog.h"
#include "gamedirs.h"
#include "globals.h"
#include "liveplay.h"
#include "liveplayfield.h"
#include "goptions.h"
#include "houstype.h"
#include "hud.h"
#include "ilinkstm.h"
#include "infantry.h"
#include "creature3d.h"
#include "sign3d.h"
#include "infantry3d.h"
#include "infatype.h"
#include "init.h"
#include "ion.h"
#include "language/language.h"
#include "loaddlg.h"
#include "light.h"
#include "logic.h"
#include "overlay.h"
#include "overtype.h"
#include "ovrlight.h"
#include "particle.h"
#include "partsys.h"
#include "psystype.h"
#include "psoahead.h"
#include "hdpictures.h"
#include "video.h"
#include "ptype.h"
#include "objective.h"
#include "renderinterp.h"
#include "revent.h"
#include "rules.h"
#include "savehighlights.h"
#include "savemgr.h"
#include "savestream.h"
#include "savever.h"
#include "savethumb.h"
#include "simcrowd.h"
#include "msgbox.h"
#include "scenario.h"
#include "script.h"
#include "session.h"
#include "side.h"
#include "sidebar.h"
#include "smudtype.h"
#include "spawnerconfig.h"
#include "stimer.h"
#include "sun.h"
#include "super.h"
#include "suprtype.h"
#include "swizzle.h"
#include "syncrechook.h"
#include "syncreport.h"
#include "tactical.h"
#include "taction.h"
#include "tag.h"
#include "tagtype.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "terrain.h"
#include "terrtype.h"
#include "tevent.h"
#include "tiberium.h"
#include "tiberium3d.h"
#include "treemesh.h"
#include "trigger.h"
#include "trigsound.h"
#include "kamikazetracker.h"
#include "templatedtext.h"
#include "trigtype.h"
#include "tube.h"
#include "uicontrol.h"
#include "unit.h"
#include "unittype.h"
#include "vanim.h"
#include "vanimtype.h"
#include "vein.h"
#include "vehicle3d.h"
#include "veinslope.h"
#include "vox.h"
#include "warhead.h"
#include "wave.h"
#include "waypoint.h"
#include "weapon.h"
#include "railtraffic.h"
#include "wildlife.h"
#include "worlddom.h"
#include "wdtchallengectl.h"

#include "objheaps.hh"
#include "syncprint.h"

#include "gamemode.h"
#include "halfcliff.h"

#include <algorithm>
#include <string>

//#define	SAVE_BLOCK_SIZE	512
#define	SAVE_BLOCK_SIZE	4096
//#define	SAVE_BLOCK_SIZE	1024

/*
********************************** Defines **********************************
*/
/*
 * Saves record the match's ruleset and game mode from this stamp on. It runs ahead of the
 * project version until a release reaches it, so it is the lowest stamp a save is written with.
 */
static unsigned int const SaveFormat_Rulesets = 0x000201;

/*
 * Saves also carry what a game mode keeps during a match (King of the Hill hold times).
 */
static unsigned int const SaveFormat_ModeState = 0x000202;

/*
 * Saves also carry when each Sole Survivor player respawns.
 */
static unsigned int const SaveFormat_Respawn = 0x000203;

/*
 * Saves also carry the game modes' real-time clock (truce and King of the Hill timing), and
 * hold times in milliseconds rather than game frames.
 */
static unsigned int const SaveFormat_ModeClock = 0x000204;

/*
 * Saves also carry how long each aircraft has been unable to fire on its target.
 */
static unsigned int const SaveFormat_AircraftGiveUp = 0x000205;

/*
 * Saves also carry the match's AllowMCV and AllowSuperweapons rules.
 */
static unsigned int const SaveFormat_MatchBuildRules = 0x000206;

/*
 * Saves also carry each unit's King of the Hill post.
 */
static unsigned int const SaveFormat_HillHold = 0x000207;

/*
 * Saves also carry the weapon each aircraft attacks with on its current pass.
 */
static unsigned int const SaveFormat_AircraftWeapon = 0x000208;

/*
 * Saves also carry each aircraft type's FireWhileMoving flag.
 */
static unsigned int const SaveFormat_AircraftFireMove = 0x000209;

/*
 * Saves also carry the rules' AircraftGiveUpFrames and AircraftFireWhileMoving. Only the
 * Definitive rules set them, so a load must not keep what the last match left behind.
 */
static unsigned int const SaveFormat_AircraftRules = 0x00020A;

/*
 * Saves also carry the match's Weather option and, after the session options, which World
 * Domination territory a tour battle is fought over.
 */
static unsigned int const SaveFormat_TourBattle = 0x00020B;

/*
 * Saves also carry the Orbital Drop match state: drop zones, each house's wave clock and
 * landing zone (GameModes::Serialize).
 */
static unsigned int const SaveFormat_DropshipMode = 0x00020C;

/*
 * Warhead types also carry TiberiumFriendlyHeal. Only the Definitive rules set it, so an older
 * save takes it from the ruleset the save was played on.
 */
static unsigned int const SaveFormat_TiberiumHeal = 0x00020D;

/*
 * Saves also carry the spy infiltration rules (SpyEffects and its values) and each house's
 * radar and power blackout end frames.
 */
static unsigned int const SaveFormat_SpyEffects = 0x00020E;

/*
 * Vehicle types also carry the terrain levelling keys (LevelsTerrain, LevelRate, LevelAnim).
 */
static unsigned int const SaveFormat_TerrainLeveler = 0x00020F;

/*
 * Saves also carry the rules' ApproachGiveUpFrames and each unit's abandon-chase state (the
 * target it is closing on, since when no firing spot is reachable, and the target it gave up).
 */
static unsigned int const SaveFormat_ApproachGiveUp = 0x000210;

/*
 * Saves also carry each unit's last attack order frame and a healer's escort state (the group's
 * order frame and the post it holds behind the group).
 */
static unsigned int const SaveFormat_HealerEscort = 0x000211;

/*
 * Vehicle types also carry LevelCharges and LevelCooldown, and each vehicle its levelling jobs
 * spent, its cooldown and its spent-fade frame.
 */
static unsigned int const SaveFormat_LevelerLimits = 0x000212;

/*
 * Building types also carry TechBuilding. An older save takes it from the rules it was played on.
 */
static unsigned int const SaveFormat_TechBuilding = 0x000213;

/*
 * Building types also carry GrantsVeterancy and the rules GrantedVeterancyCap. An older save takes
 * them from the rules it was played on.
 */
static unsigned int const SaveFormat_GrantedVeterancy = 0x000214;

/*
 * Orbital Drop keeps each house's bought dropship cargo, its last manifests, its hold, standard
 * wave and launch flags, and the pre-match bay's state. An older save loads with empty bays.
 */
static unsigned int const SaveFormat_DropBay = 0x000215;

/*
 * Building types also carry Indestructible. An older save takes it from the rules it was played on.
 */
static unsigned int const SaveFormat_Indestructible = 0x000216;

/*
 * Building types also carry the ProximityMine keys. An older save takes them from the rules it was
 * played on.
 */
static unsigned int const SaveFormat_ProximityMine = 0x000217;

/*
 * Moving units also carry their reverse order (FootClass::ReverseCell, IsReverseDriving) and unit
 * types Reverse=. An older save loads with no unit reversing and every type allowed to.
 */
static unsigned int const SaveFormat_ReverseMove = 0x000218;

/*
 * Houses also carry their Threat Rating Node state (built, lost, host) and building types
 * ThreatNode=. An older save loads with no node built and no type a node.
 */
static unsigned int const SaveFormat_ThreatNode = 0x000219;

/*
 * Warhead types also carry DamageScale and DamageSplit. An older save loads with both at one.
 */
static unsigned int const SaveFormat_DamageSplit = 0x00021A;

/*
 * Super weapon types also carry the support power keys (Cost=, SupportPower=, payload and reveal
 * keys) and the session the Support Powers rule. An older save takes the keys from the rules it was
 * played on and loads with the rule on.
 */
static unsigned int const SaveFormat_SupportPowers = 0x00021B;

/*
 * Infantry also carry the Prone order's hold (InfantryClass::IsHoldingProne). An older save loads
 * with no infantry holding.
 */
static unsigned int const SaveFormat_ProneStance = 0x00021C;

/*
 * The modes' state also carries the Disc Arena match: each house's score, drops sent, next drop
 * and whether it is out, the end frame, sudden death and the winner. An older save loads with it
 * cleared. Projectiles also carry the house that fired them (BulletClass::PaybackHouse); an older
 * save loads with none.
 */
static unsigned int const SaveFormat_DiscArena = 0x00021D;

/*
 * The modes' state also carries the match time limit: the limit, the end time, sudden death and
 * the winner. An older save loads with no limit.
 */
static unsigned int const SaveFormat_TimeLimit = 0x00021E;

/*
 * The crate tables also carry the Sole Survivor super weapon crates (IonCannon, MultiMissile,
 * ChemMissile). An older save loads its tables without them, with those three crates off.
 */
static unsigned int const SaveFormat_SurvivorSupers = 0x00021F;

/*
 * Gas particles carry the house credited with their kills (ParticleClass::CreditHouse); an older
 * save loads with none.
 */
static unsigned int const SaveFormat_KillCredit = 0x000220;

/*
 * The modes' state also carries the Horde Defence match (horde.cpp): the horde's house, the phase
 * and level, the level's queue, entry cells and counts. An older save loads with none.
 */
static unsigned int const SaveFormat_HordeDefence = 0x000221;

/*
 * The Horde Defence state also carries the level each player reached when it went out
 * (horde.cpp); an older save loads with every player still in.
 */
static unsigned int const SaveFormat_HordeRecord = 0x000222;

/*
 * The Horde Defence state also carries the horde director: each player's access class, its air
 * share still to come by ship and by flyer, its next drop time and landing cell, and the soldiers
 * airlifted this level (horde.cpp); an older save loads with every base reached on foot.
 */
static unsigned int const SaveFormat_HordeDirector = 0x000223;

/*
 * Infantry types also carry Commandeer=, vehicle types Commandeerable=, and vehicles the house
 * a soldier took them from (UnitClass::CommandeeredFrom). An older save loads with none of them.
 */
static unsigned int const SaveFormat_Commandeer = 0x000224;

/*
 * Support power types also carry LaunchSound=, ArriveSound=, EffectSound= and AreaRadius=. An
 * older save loads with no sounds and each kind's default area.
 */
static unsigned int const SaveFormat_SupportSounds = 0x000225;

/*
 * Unit types also carry TurretArc=. An older save loads with a full circle for every turret.
 */
static unsigned int const SaveFormat_TurretArc = 0x000226;

/*
 * Horde Defence also keeps the lobby's setup (level cap or Endless, co-op or Versus), the vote to
 * raise the difficulty, its vehicles and its air raids (horde.cpp). An older save plays the cap
 * HORDE.INI gives, co-op, with none of them.
 */
static unsigned int const SaveFormat_HordeSetup = 0x000227;

/*
 * The weather options also carry the light model and the clock start the map's lighting chose
 * (ion.cpp, the hour table under the Definitive rules). An older save keeps the older day curve on
 * top of the map's own lighting.
 */
static unsigned int const SaveFormat_Daylight = 0x000228;

/*
 * Houses also carry their build queues (the selected queue of each kind and the factories of the
 * others) and the session the Multiple build queues rule. An older save loads with one queue per
 * kind and the rule off.
 */
static unsigned int const SaveFormat_BuildQueues = 0x000229;

/*
 * The miscellaneous values also carry the queued wall plans, each house's next wall frame and the
 * placements waiting for units to move off (buildplan.cpp). An older save loads with none.
 */
static unsigned int const SaveFormat_BuildPlans = 0x00022A;

/*
 * Buildings also carry whether a spy has hijacked their Ion Cannon (BuildingClass::IsIonHijacked), and
 * the miscellaneous values each house's command counts (cmdstats.h). An older save loads with no
 * hijack and no commands counted.
 */
static unsigned int const SaveFormat_CommandCounts = 0x00022B;

/*
 * Support power types also carry their levels (UpgradeScore=, UpgradeStrength=, UpgradeArea=). An
 * older save loads with one level for every power.
 */
static unsigned int const SaveFormat_PowerUpgrades = 0x00022C;

/*
 * Moving units also carry the post a defence response returns to (FootClass::DefencePost), and
 * infantry the destination kept while they stop on a move order for one shot (InfantryClass::
 * MoveFireCell, MoveFireFrame, IsMoveFireShot). An older save loads with neither.
 */
static unsigned int const SaveFormat_DefenceResponse = 0x00022D;

/*
 * The modes' state also carries Musical Chairs (musicalchairs.cpp: the swap schedule, its random
 * stream and who took whose holdings). An older save loads with the mode not started.
 */
static unsigned int const SaveFormat_MusicalChairs = 0x00022E;

/*
 * Warhead types also carry GarrisonDamage. Only the Definitive rules set it, so an older save
 * takes it from the ruleset the save was played on.
 */
static unsigned int const SaveFormat_GarrisonDamage = 0x00022F;

/*
 * The modes' state also carries Tacitus Fragments (tacitus.cpp: the fragments, their carriers and
 * stores, raids and the decoding countdown). An older save loads with the mode not started.
 */
static unsigned int const SaveFormat_TacitusFragments = 0x000230;

/*
 * Hover locomotors also carry CombatHoldUntil (hover.h: a RestsOnGround unit stays up through
 * combat). An older save loads with no hold running.
 */
static unsigned int const SaveFormat_HoverCombatHold = 0x000231;

/*
 * Building types also carry the pavement levelling keys (PaveLevels, PaveLevelReach,
 * PaveLevelCost, PaveMaxSpan, PaveSlopeSpan; paveplan.h), and the excavator's vehicle and
 * vehicle type fields are no longer written. An older save loads with PaveLevels off and its
 * excavator fields read and dropped.
 */
static unsigned int const SaveFormat_PaveLevel = 0x000232;

/*
 * Unit types also carry BarrelOffset= (unittype.h). An older save loads with none, so a barrel
 * that needs one is drawn at its file position for the rest of that match.
 */
static unsigned int const SaveFormat_BarrelOffset = 0x000233;

/*
 * Swizzle identities, each record's own and every saved pointer, are eight bytes on both builds
 * (SaveStreamClass::Serialize_Identity). An older save carries the four bytes the 32-bit game
 * wrote and loads them zero-extended; a 32-bit build refuses a save whose identities need more.
 */
static unsigned int const SaveFormat_WideIdentity = 0x000234;

/*
 * Warhead, weapon, techno type, aircraft type and animation type objects also carry the Vinifera
 * parity keys (damage modifiers and MinDamage=, OmniFire=, CanRetaliate=, CurleyShuffle=, StopSound=
 * and their siblings). An older save loads every key at its original-game default.
 */
static unsigned int const SaveFormat_ViniferaParity1 = 0x000235;

/*
 * Zone and subzone ids are 32 bits wide. The cell zone records and the movement zone layers a
 * save carries are written with 32-bit ids, and an older save holds 16-bit ones that are widened
 * as they are read (MouseClass::Load).
 */
static unsigned int const SaveFormat_WideZones = 0x000236;

/*
 * Techno types carry ImmuneToEMP= as unset, yes or no (empimmunity.h). An older save holds a plain
 * flag: yes loads as yes and no as unset, which follows IsCoreDefender as that save always did.
 */
static unsigned int const SaveFormat_ImmunityTristate = 0x000237;

/*
 * A factory building keeps a build queue number for its whole life and a house holds up to 24
 * queues per kind (buildqueue.h). An older save has four queues per kind and no numbers; the
 * numbers are bound again by the old positional rule when it loads.
 */
static unsigned int const SaveFormat_BuildQueueNumbers = 0x000238;

/*
 * A unit carries its stance (stance.h). An older save loads with every unit on guard.
 */
static unsigned int const SaveFormat_UnitStances = 0x000239;

/*
 * A vehicle carries the rearm timer of its tertiary weapon (techno.h). An older save loads with the timer
 * at zero.
 */
static unsigned int const SaveFormat_TertiaryWeapon = 0x00023A;

/*
 * Sole Survivor's shrinking zone keeps its state (zonemode.h) and the lobby option is saved with the session. An older save
 * loads with the zone off.
 */
static unsigned int const SaveFormat_ShrinkingZone = 0x00023B;

/*
 * The match option "Friendly fire" is saved with the session. An older save loads with it on.
 */
static unsigned int const SaveFormat_FriendlyFire = 0x00023C;

/*
 * A building type carries PaveRemove= (paveplan.h). An older save loads with it off.
 */
static unsigned int const SaveFormat_PaveRemove = 0x00023D;

/*
 * Horde Defence keeps a 512-entry soldier table and a stuck count per tracked soldier and vehicle (horde.cpp). An
 * older save loads its 256-entry table into the first half, with no stuck counts.
 */
static unsigned int const SaveFormat_HordeRoutes = 0x00023E;

/*
 * A unit type carries CliffLeap= and CliffLeapLevels=, and a unit in mid leap carries the leap locomotor
 * (cliffleap.h, leap.cpp). An older save loads with no type leaping.
 */
static unsigned int const SaveFormat_CliffLeap = 0x00023F;

/*
 * Horde Defence saves only the soldier and vehicle table entries in use, from tables of 2048 and 256 (horde.cpp). An
 * older save loads its fixed-size tables.
 */
static unsigned int const SaveFormat_HordeScale = 0x000240;

/*
 * A unit type carries CliffLeapDamage= (cliffleap.h) and an aircraft the time it has left hovering over water
 * (hoverhold.h). An older save loads with the 2 percent default and no aircraft hovering over water.
 */
static unsigned int const SaveFormat_LeapDamageWaterHover = 0x000241;

/*
 * A building carries the frames a laser fence section laid during play has left to rise (laserfence.h). An older save
 * loads with every section risen. Taken as 0x000241 on its branch, renumbered at the 26.12.3 merge (units-1287 came first).
 */
static unsigned int const SaveFormat_LaserFenceRise = 0x000242;

/*
 * HTOL aircraft type flag, Airstrip building runway fields, FlyLocomotionClass HTOL phase state,
 * per-lamp post color, and MouseClass::Zones persisting MZONE_WATER (11 layers; older saves load
 * 10 layers and reconstruct Zones[MZONE_WATER] from CellZones and ZoneConnections).
 */
static unsigned int const SaveFormat_HTOLAirstrip = 0x000243;

/*
 * Wave 2000 schema additions: RulesClass::HarvesterUnderAttackThrottleTime, TechnoTypeClass::PipWrap /
 * IsSpawned / destruction screen shake bounds, case-sensitive string-keyed tutorial text &
 * TActionClass::TextKey, TrigSound attached trigger sounds, and SuperWeaponTypeClass::MissileLaunchedVoice.
 */
static unsigned int const SaveFormat_Wave2000 = 0x000244;

/*
 * Match option "Ion Storms" tri-state (GameOptionsType::IonStorms: -1 Auto, 0 Off, 1 On).
 * Older saves load with -1 (Auto).
 */
static unsigned int const SaveFormat_IonStormsOption = 0x000245;

/*
 * Objects carry their chatter voice seed (TechnoClass::VoiceSeed). Older saves load with none.
 */
static unsigned int const SaveFormat_VoiceSeed = 0x000246;

/*
 * A radar scan's reveal wave in flight (super.cpp) and the type's RevealWaveFrames=, RevealWaveSeconds= (as
 * milliseconds) and RevealWaveLook= (scanwave.h). An older save loads with no wave in flight.
 */
static unsigned int const SaveFormat_ScanWave = 0x000247;

/*
 * A house's computer seat (HouseClass::AISeat) and the computer houses' memory, in the AIMEMORY stream
 * (aimemory.h). An older save loads with no memory; its computers take the seat they would be made with now
 * (Load_Game).
 */
static unsigned int const SaveFormat_AIMemory = 0x000248;

/*
 * An AI trigger type's weight at the match start and whether only a "new" computer seat may spring it (aitrig.cpp,
 * stage 3). An older save loads with no such trigger.
 */
static unsigned int const SaveFormat_AIAttack = 0x000249;

/*
 * A vehicle sent to a busy service depot carries the frame it was sent (UnitClass::DepotLineFrame), which orders
 * the waiting line. An older save loads with 0 for every waiting vehicle.
 */
static unsigned int const SaveFormat_DepotLine = 0x00024A;

/*
 * A projectile's launch ground (BulletClass::LaunchGround, shotline.h). An older save loads its projectiles in flight
 * without it, and they burst on any ground they meet.
 */
static unsigned int const SaveFormat_BulletLaunchGround = 0x00024B;

/*
 * The upstream issue keys: waypoints past 100 (scenario.cpp), match tallies (house.cpp), PauseRepairs= (rules.cpp), the
 * order voices and the burrow speeds (techtype.cpp).
 */
static unsigned int const SaveFormat_IssueKeys = 0x00024C;

/*
 * The trigger variables: the numbers of the globals and locals (scenario.h), the globals carried to the next mission
 * (enviro.cpp) and the further event parameters (tevent.cpp). The rank sight keys (techtype.cpp).
 */
static unsigned int const SaveFormat_Parity3Keys = 0x00024D;

/*
 * Land mines laid on foot: the mines a soldier carries (infantry.cpp), the mine keys of his type (infatype.cpp) and of a
 * structure type (builtype.cpp).
 */
static unsigned int const SaveFormat_FootMines = 0x00024E;

/*
 * The delivered match start (startdelivery.cpp).
 */
static unsigned int const SaveFormat_StartDelivery = 0x00024F;

/*
 * Orbital Drop's tunnelling transports on their way (gamemode.cpp).
 */
static unsigned int const SaveFormat_DropDiggers = 0x000250;

/*
 * The match option "Shared credits" is saved with the session. An older save loads with it off.
 */
static unsigned int const SaveFormat_SharedCredits = 0x000251;

/*
 * The transports that bring Sole Survivor's players back (startdelivery.cpp).
 */
static unsigned int const SaveFormat_SurvivorCarriers = 0x000252;

/*
 * FootClass::CurrentTube and TechnoClass::SightIncrease are four bytes each (foot.cpp, techno.cpp).
 */
static unsigned int const SaveFormat_WideTubeSight = 0x000253;

/*
 * TechnoTypeClass::Size, SizeLimit and IsVehicleTransport (techtype.cpp). An older save loads with 1, 1 and no.
 */
static unsigned int const SaveFormat_PassengerSize = 0x000254;

/*
 * TechnoTypeClass::IsFilterFromBandBoxSelection (techtype.cpp). An older save loads with it off.
 */
static unsigned int const SaveFormat_BandBoxFilter = 0x000255;

/*
 * FootClass::EscortCohort (foot.cpp). An older save loads with -1.
 */
static unsigned int const SaveFormat_HealerEscortCohort = 0x000256;

static unsigned int const SaveFormat_CombatOptions = 0x000257;
static unsigned int const SaveFormat_AnimAndVisualOptions = 0x000258;
static unsigned int const SaveFormat_UnitAndEconomyOptions = 0x000259;
static unsigned int const SaveFormat_ProductionAndTriggerOptions = 0x00025A;
static unsigned int const SaveFormat_TerrainAndTiberiumOptions = 0x00025B;
static unsigned int const SaveFormat_CombatAndTriggerRefinements = 0x00025C;
static unsigned int const SaveFormat_ExtendedVarsPrereqsAndBridges = 0x00025D;
static unsigned int const SaveFormat_IronCurtainSideAmbientAndRunId = 0x00025E;
static unsigned int const SaveFormat_ArmorAndEvaRegistries = 0x00025F;
static unsigned int const SaveFormat_StorageAndHarvesterRefinery = 0x000260;
static unsigned int const SaveFormat_AircraftSpawnerLifecycle = 0x000261;
static unsigned int const SaveFormat_RocketSpawnerAndReveal = 0x000262;
static unsigned int const SaveFormat_AllyBuildSortAndSiloPhases = 0x000263;
static unsigned int const SaveFormat_ModernQueuesAndStartOptions = 0x000264;
static unsigned int const SaveFormat_AuditStateAndCRC = 0x000265;
static unsigned int const SaveFormat_TertiaryContact = 0x000266;
static unsigned int const SaveFormat_Habitats = 0x000267;
static unsigned int const SaveFormat_WideMaps = 0x000268;
static unsigned int const SaveFormat_EdgeScenery = 0x000269;
static unsigned int const SaveFormat_TacticalFlares = 0x00026A;
static unsigned int const SaveFormat_RailTraffic = 0x00026B;
static unsigned int const SaveFormat_LeaveRubble = 0x00026C;
static unsigned int const SaveFormat_UpstreamSync1226 = 0x00026D;
static unsigned int const SaveFormat_InfantryPhysics = 0x00026E;
static unsigned int const SaveFormat_FlightAndVehicleDynamics = 0x00026F;
static unsigned int const SaveFormat_AerialHarvester = 0x000270;
static unsigned int const SaveFormat_SimCrowds = 0x000271;
static unsigned int const SaveFormat_RoadTraffic = 0x000272;
static unsigned int const SaveFormat_RoadTrafficCivic = 0x000273;
static unsigned int const SaveFormat_UrbanCiviliansWaveC = 0x000274;
static unsigned int const SaveFormat_UrbanCiviliansWaveE = 0x000275;
static unsigned int const SaveFormat_TileAllowBuilding = 0x000276;

static unsigned int const SaveFormat_BadlandsFlood = 0x000277;
static unsigned int const SaveFormat_BuildingLevel = 0x000278;
static unsigned int const SaveFormat_TurnsPostsPads = 0x000279;
static_assert(SaveFormat_TurnsPostsPads == SaveStamps::Newest && SaveFormat_TurnsPostsPads == SaveStamps::Turns_Posts_Pads);
static_assert(SaveFormat_BuildingLevel + 1 == SaveFormat_TurnsPostsPads, "stamps are consecutive");
static_assert(SaveFormat_BuildingLevel == SaveStamps::Building_Level, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_BadlandsFlood + 1 == SaveFormat_BuildingLevel, "stamps are consecutive");
static_assert(SaveFormat_BadlandsFlood == SaveStamps::Badlands_Flood, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_TileAllowBuilding + 1 == SaveFormat_BadlandsFlood, "stamps are consecutive");
static_assert(SaveFormat_TileAllowBuilding == SaveStamps::Tile_Allow_Building, "the newest stamp constant and savestamps.h must agree");
static_assert(SaveFormat_UrbanCiviliansWaveE + 1 == SaveFormat_TileAllowBuilding, "stamps are consecutive");
static_assert(SaveFormat_UrbanCiviliansWaveE == SaveStamps::Urban_Civilians_WaveE, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_UrbanCiviliansWaveC + 1 == SaveFormat_UrbanCiviliansWaveE, "stamps are consecutive");
static_assert(SaveFormat_UrbanCiviliansWaveC == SaveStamps::Urban_Civilians_WaveC, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_RoadTrafficCivic + 1 == SaveFormat_UrbanCiviliansWaveC, "stamps are consecutive");
static_assert(SaveFormat_RoadTrafficCivic == SaveStamps::Road_Traffic_Civic, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_RoadTraffic + 1 == SaveFormat_RoadTrafficCivic, "stamps are consecutive");
static_assert(SaveFormat_RoadTraffic == SaveStamps::Road_Traffic, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_SimCrowds + 1 == SaveFormat_RoadTraffic, "stamps are consecutive");
static_assert(SaveFormat_SimCrowds == SaveStamps::Sim_Crowds, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_AerialHarvester + 1 == SaveFormat_SimCrowds, "stamps are consecutive");
static_assert(SaveFormat_AerialHarvester == SaveStamps::Aerial_Harvester, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_FlightAndVehicleDynamics + 1 == SaveFormat_AerialHarvester, "stamps are consecutive");
static_assert(SaveFormat_FlightAndVehicleDynamics == SaveStamps::Flight_And_Vehicle_Dynamics, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_InfantryPhysics + 1 == SaveFormat_FlightAndVehicleDynamics, "stamps are consecutive");
static_assert(SaveFormat_InfantryPhysics == SaveStamps::Infantry_Physics, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_UpstreamSync1226 + 1 == SaveFormat_InfantryPhysics, "stamps are consecutive");
static_assert(SaveFormat_UpstreamSync1226 == SaveStamps::Upstream_Sync_1226, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_LeaveRubble + 1 == SaveFormat_UpstreamSync1226, "stamps are consecutive");
static_assert(SaveFormat_LeaveRubble == SaveStamps::Leave_Rubble, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_RailTraffic + 1 == SaveFormat_LeaveRubble, "stamps are consecutive");
static_assert(SaveFormat_RailTraffic == SaveStamps::Rail_Traffic, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_TacticalFlares + 1 == SaveFormat_RailTraffic, "stamps are consecutive");
static_assert(SaveFormat_TacticalFlares == SaveStamps::Tactical_Flares, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_EdgeScenery + 1 == SaveFormat_TacticalFlares, "stamps are consecutive");
static_assert(SaveFormat_EdgeScenery == SaveStamps::Edge_Scenery, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_WideMaps + 1 == SaveFormat_EdgeScenery, "stamps are consecutive");
static_assert(SaveFormat_WideMaps == SaveStamps::Wide_Maps, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_Habitats + 1 == SaveFormat_WideMaps, "stamps are consecutive");
static_assert(SaveFormat_Habitats == SaveStamps::Habitats, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_TertiaryContact + 1 == SaveFormat_Habitats, "stamps are consecutive");
static_assert(SaveFormat_TertiaryContact == SaveStamps::Tertiary_Contact, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_AuditStateAndCRC + 1 == SaveFormat_TertiaryContact, "stamps are consecutive");
static_assert(SaveFormat_AuditStateAndCRC == SaveStamps::Audit_State_And_CRC, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_ModernQueuesAndStartOptions + 1 == SaveFormat_AuditStateAndCRC, "stamps are consecutive");
static_assert(SaveFormat_ModernQueuesAndStartOptions == SaveStamps::Modern_Queues_And_Start_Options, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_AllyBuildSortAndSiloPhases + 1 == SaveFormat_ModernQueuesAndStartOptions, "stamps are consecutive");
static_assert(SaveFormat_AllyBuildSortAndSiloPhases == SaveStamps::AllyBuild_Sort_And_Silo_Phases, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_RocketSpawnerAndReveal + 1 == SaveFormat_AllyBuildSortAndSiloPhases, "stamps are consecutive");
static_assert(SaveFormat_RocketSpawnerAndReveal == SaveStamps::Rocket_Spawner_And_Reveal, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_AircraftSpawnerLifecycle + 1 == SaveFormat_RocketSpawnerAndReveal, "stamps are consecutive");
static_assert(SaveFormat_AircraftSpawnerLifecycle == SaveStamps::Aircraft_Spawner_Lifecycle, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_StorageAndHarvesterRefinery + 1 == SaveFormat_AircraftSpawnerLifecycle, "stamps are consecutive");
static_assert(SaveFormat_StorageAndHarvesterRefinery == SaveStamps::Storage_And_Harvester_Refinery, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_ArmorAndEvaRegistries + 1 == SaveFormat_StorageAndHarvesterRefinery, "stamps are consecutive");
static_assert(SaveFormat_ArmorAndEvaRegistries == SaveStamps::Armor_And_Eva_Registries, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_IronCurtainSideAmbientAndRunId + 1 == SaveFormat_ArmorAndEvaRegistries, "stamps are consecutive");
static_assert(SaveFormat_IronCurtainSideAmbientAndRunId == SaveStamps::IronCurtain_Side_Ambient_And_RunId, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_ExtendedVarsPrereqsAndBridges + 1 == SaveFormat_IronCurtainSideAmbientAndRunId, "stamps are consecutive");
static_assert(SaveFormat_ExtendedVarsPrereqsAndBridges == SaveStamps::Extended_Vars_Prereqs_And_Bridges, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_CombatAndTriggerRefinements + 1 == SaveFormat_ExtendedVarsPrereqsAndBridges, "stamps are consecutive");
static_assert(SaveFormat_CombatAndTriggerRefinements == SaveStamps::Combat_And_Trigger_Refinements, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_TerrainAndTiberiumOptions + 1 == SaveFormat_CombatAndTriggerRefinements, "stamps are consecutive");
static_assert(SaveFormat_TerrainAndTiberiumOptions == SaveStamps::Terrain_And_Tiberium_Options, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_ProductionAndTriggerOptions + 1 == SaveFormat_TerrainAndTiberiumOptions, "stamps are consecutive");
static_assert(SaveFormat_ProductionAndTriggerOptions == SaveStamps::Production_And_Trigger_Options, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_UnitAndEconomyOptions + 1 == SaveFormat_ProductionAndTriggerOptions, "stamps are consecutive");
static_assert(SaveFormat_UnitAndEconomyOptions == SaveStamps::Unit_And_Economy_Options, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_AnimAndVisualOptions + 1 == SaveFormat_UnitAndEconomyOptions, "stamps are consecutive");
static_assert(SaveFormat_AnimAndVisualOptions == SaveStamps::Anim_And_Visual_Options, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_CombatOptions + 1 == SaveFormat_AnimAndVisualOptions, "stamps are consecutive");
static_assert(SaveFormat_CombatOptions == SaveStamps::Combat_Options, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_HealerEscortCohort + 1 == SaveFormat_CombatOptions, "stamps are consecutive");
static_assert(SaveFormat_HealerEscortCohort == SaveStamps::Healer_Escort_Cohort, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_BandBoxFilter + 1 == SaveFormat_HealerEscortCohort, "stamps are consecutive");
static_assert(SaveFormat_BandBoxFilter == SaveStamps::Band_Box_Filter, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_PassengerSize + 1 == SaveFormat_BandBoxFilter, "stamps are consecutive");
static_assert(SaveFormat_PassengerSize == SaveStamps::Passenger_Size, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_WideTubeSight + 1 == SaveFormat_PassengerSize, "stamps are consecutive");
static_assert(SaveFormat_WideTubeSight == SaveStamps::Wide_Tube_Sight, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_SurvivorCarriers + 1 == SaveFormat_WideTubeSight, "stamps are consecutive");
static_assert(SaveFormat_SurvivorCarriers == SaveStamps::Survivor_Carriers, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_SharedCredits + 1 == SaveFormat_SurvivorCarriers, "stamps are consecutive");
static_assert(SaveFormat_SharedCredits == SaveStamps::Shared_Credits, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_DropDiggers + 1 == SaveFormat_SharedCredits, "stamps are consecutive");
static_assert(SaveFormat_DropDiggers == SaveStamps::Drop_Diggers, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_StartDelivery + 1 == SaveFormat_DropDiggers, "stamps are consecutive");
static_assert(SaveFormat_StartDelivery == SaveStamps::Start_Delivery, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_FootMines + 1 == SaveFormat_StartDelivery, "stamps are consecutive");
static_assert(SaveFormat_FootMines == SaveStamps::Foot_Mines, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_Parity3Keys + 1 == SaveFormat_FootMines, "stamps are consecutive");
static_assert(SaveFormat_Parity3Keys == SaveStamps::Parity3_Keys, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_IssueKeys + 1 == SaveFormat_Parity3Keys, "stamps are consecutive");
static_assert(SaveFormat_BulletLaunchGround + 1 == SaveFormat_IssueKeys, "stamps are consecutive");
static_assert(SaveFormat_BulletLaunchGround == SaveStamps::Bullet_Launch_Ground, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_DepotLine + 1 == SaveFormat_BulletLaunchGround, "stamps are consecutive");
static_assert(SaveFormat_DepotLine == SaveStamps::Depot_Line, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_AIAttack + 1 == SaveFormat_DepotLine, "stamps are consecutive");
static_assert(SaveFormat_AIAttack == SaveStamps::AI_Attack, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_AIMemory + 1 == SaveFormat_AIAttack, "stamps are consecutive");
static_assert(SaveFormat_AIMemory == SaveStamps::AI_Memory, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_ScanWave + 1 == SaveFormat_AIMemory, "stamps are consecutive");
static_assert(SaveFormat_ScanWave == SaveStamps::Scan_Wave, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_VoiceSeed + 1 == SaveFormat_ScanWave, "stamps are consecutive");
static_assert(SaveFormat_VoiceSeed == SaveStamps::Voice_Seed, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_IonStormsOption + 1 == SaveFormat_VoiceSeed, "stamps are consecutive");
static_assert(SaveFormat_IonStormsOption == SaveStamps::Ion_Storms_Option, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_Wave2000 == SaveStamps::Wave_2000, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_Wave2000 + 1 == SaveFormat_IonStormsOption, "stamps are consecutive");
static_assert(SaveFormat_HTOLAirstrip == SaveStamps::HTOL_Airstrip, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_LaserFenceRise == SaveStamps::Laser_Fence_Rise, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_LeapDamageWaterHover == SaveStamps::Leap_Damage_Water_Hover, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_LeapDamageWaterHover + 1 == SaveFormat_LaserFenceRise && SaveFormat_LaserFenceRise + 1 == SaveFormat_HTOLAirstrip && SaveFormat_HTOLAirstrip + 1 == SaveFormat_Wave2000, "stamps are consecutive");
static_assert(SaveFormat_HordeScale + 1 == SaveFormat_LeapDamageWaterHover, "stamps are consecutive");
static_assert(SaveFormat_HordeScale == SaveStamps::Horde_Scale, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_CliffLeap + 1 == SaveFormat_HordeScale, "stamps are consecutive");
static_assert(SaveFormat_CliffLeap == SaveStamps::Cliff_Leap, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_HordeRoutes + 1 == SaveFormat_CliffLeap, "stamps are consecutive");
static_assert(SaveFormat_HordeRoutes == SaveStamps::Horde_Routes, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_PaveRemove + 1 == SaveFormat_HordeRoutes, "stamps are consecutive");
static_assert(SaveFormat_PaveRemove == SaveStamps::Pave_Remove, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_FriendlyFire + 1 == SaveFormat_PaveRemove, "stamps are consecutive");
static_assert(SaveFormat_FriendlyFire == SaveStamps::Friendly_Fire, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_ShrinkingZone == SaveStamps::Shrinking_Zone, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_ShrinkingZone + 1 == SaveFormat_FriendlyFire, "stamps are consecutive");
static_assert(SaveFormat_TertiaryWeapon == SaveStamps::Tertiary_Weapon, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_TertiaryWeapon + 1 == SaveFormat_ShrinkingZone, "stamps are consecutive");
static_assert(SaveFormat_UnitStances == SaveStamps::Unit_Stances, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_UnitStances + 1 == SaveFormat_TertiaryWeapon, "stamps are consecutive");
static_assert(SaveFormat_BuildQueueNumbers == SaveStamps::Build_Queue_Numbers, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_BuildQueueNumbers + 1 == SaveFormat_UnitStances, "stamps are consecutive");
static_assert(SaveFormat_WideZones == SaveStamps::Wide_Zones, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_ImmunityTristate == SaveStamps::Immunity_Tristate, "the stamp constants and savestamps.h must agree");
static_assert(SaveFormat_WideZones + 1 == SaveFormat_ImmunityTristate, "stamps are consecutive");
static_assert(SaveFormat_ImmunityTristate + 1 == SaveFormat_BuildQueueNumbers, "stamps are consecutive");
static_assert(SaveFormat_ViniferaParity1 + 1 == SaveFormat_WideZones, "stamps are consecutive");
static_assert(SaveFormat_Rulesets == SaveStamps::Run_First, "savestamps.h starts the consecutive run at the ruleset stamp");

/*
 * The stamp new saves are written with. It is the newest save format stamp and nothing else: the
 * release number is date based and has no say in it.
 */
unsigned int ExpectedGameVersion = SaveStamps::Newest;
static std::uint32_t LoadedFlood = 0;

namespace {

struct WdtStreamMeta
{
	uint32_t Version;
	int32_t Territory;
	int32_t Cycle;
	int32_t Side;
};

RunIdentity::Id ActiveRunId{};
std::atomic<uint64_t> RunIdCounter{1};

RunIdentity::Id Generate_Fresh_Run_Id(void)
{
	std::random_device rd;
	uint64_t const a = (static_cast<uint64_t>(rd()) << 32) ^ static_cast<uint64_t>(rd()) ^ static_cast<uint64_t>(GetTickCount64());
	uint64_t const b = (static_cast<uint64_t>(GetCurrentProcessId()) << 32) ^ RunIdCounter.fetch_add(1, std::memory_order_relaxed);
	return(RunIdentity::Generate_Id(a, b));
}

RunIdentity::LoadContext Current_Load_Context(GameType save_game_type, bool multiplayer_list)
{
	if (multiplayer_list || (save_game_type != GAME_NORMAL && save_game_type != GAME_SKIRMISH)) {
		return(RunIdentity::LoadContext::Multiplayer);
	}
	return(ActiveRunId.Is_Valid() ? RunIdentity::LoadContext::InGame : RunIdentity::LoadContext::MainMenu);
}

RunIdentity::Decision Evaluate_Save_Run(SaveVersionInfo const & info, bool multiplayer_list, RunIdentity::Id & parsed_id)
{
	RunIdentity::ParseState const state = RunIdentity::Classify(info.Has_Run_ID(), info.Get_Run_ID(), parsed_id);
	RunIdentity::LoadContext const ctx = Current_Load_Context(static_cast<GameType>(const_cast<SaveVersionInfo &>(info).Get_Game_Type()), multiplayer_list);
	return(RunIdentity::Evaluate_Load(ctx, ActiveRunId, state, parsed_id));
}

}

RunIdentity::Id Active_Playthrough_Run_Id(void)
{
	return(ActiveRunId);
}

bool Has_Active_Playthrough_Run(void)
{
	return(ActiveRunId.Is_Valid());
}

void Begin_New_Playthrough_Run(void)
{
	ActiveRunId = Generate_Fresh_Run_Id();
}

void Clear_Active_Playthrough_Run(void)
{
	ActiveRunId = RunIdentity::Id{};
}

bool Allow_Save_Run_Identity(SaveVersionInfo const & info, bool multiplayer_list)
{
	RunIdentity::Id parsed{};
	return(RunIdentity::Is_Allowed(Evaluate_Save_Run(info, multiplayer_list, parsed)));
}

bool Can_Load_Savefile_In_Current_Context(char const * file_name, bool multiplayer_list)
{
	SaveVersionInfo info;
	if (!Get_Savefile_Info(file_name, &info)) {
		return(false);
	}
	if (!Is_Compatible_Save_Version(info.Get_Internal_Version())) {
		return(false);
	}
	return(Allow_Save_Run_Identity(info, multiplayer_list));
}

/*
 * Pointers to the scratch cell that stands for every location outside the map are saved and
 * loaded under this identity, which no address can take. The cell has no record of its own.
 */
static constexpr uintptr_t BlubCellID = UINTPTR_MAX;

/*
 * OpenTS 0.1.0 packed stamp. 0.2.0 reads those saves by skipping members added after 0.1.0.
 */
static unsigned int const CompatibleSaveVersion_0_1_0 = SaveStamps::First_Release;

/*
 * OpenTS 0.2.0 saves, written before the ruleset and mode were recorded. They load as the
 * standard game on the Definitive rules.
 */
static unsigned int const CompatibleSaveVersion_0_2_0 = SaveStamps::Second_Release;


/// <summary>
/// Reports whether a save stamp is one this build will list and try to load.
/// </summary>
bool Is_Compatible_Save_Version(unsigned int version)
{
	return(version == ExpectedGameVersion || SaveStamps::Is_Known(version));
}

_COM_SMARTPTR_TYPEDEF(ILinkStream, __uuidof(ILinkStream));


/// <summary>
/// Loads a vector of persistent objects from the save game stream.
/// This routine reads the element count and then recreates each object through OLE. The
/// objects are not handed back -- each one reattaches itself to its own heap as it is
/// constructed, which is what refills the game's vectors.
/// </summary>
/// <param name="id">The class of every object in the vector.</param>
/// <returns>Returns with S_OK, or the failure code of the read that went wrong.</returns>
__forceinline HRESULT Load_Vector(IStream * stream, CLSID const & id)
{
	int count;
	int index;
	LPVOID obj;

	HRESULT result = stream->Read(&count, sizeof(count), NULL);
	if (FAILED(result)) {
		return(result);
	}
	for (index = 0; index < count; index++) {
		result = Load_Object(stream, IID_IUnknown, &obj, id);
		if (FAILED(result)) {
			return(result);
		}
	}
	return(S_OK);
}


/// <summary>
/// Saves a vector of persistent objects to the save game stream.
/// This routine writes the element count and then streams out each object in turn through
/// its IPersistStream interface.
/// </summary>
/// <returns>Returns with S_OK, or the failure code of the first object that refused to
/// save.</returns>
template<class T>
__forceinline HRESULT Save_Vector(IStream * stream, const DynamicVectorClass<T> &list)
{
	int count = list.Count();
	HRESULT result = stream->Write(&count, sizeof(count), NULL);
	if (SUCCEEDED(result)) {
		for (int index = 0; index < count; index++) {
			LPPERSISTSTREAM lpPS = NULL;
			result = list[index]->QueryInterface(IID_IPersistStream, (LPVOID *)&lpPS);
			if (FAILED(result)) {
				return(result);
			}
			result = OleSaveToStream(lpPS, stream);
			if (FAILED(result)) {
				return(result);
			}
			result = lpPS->Release();
			if (FAILED(result)) {
				return(result);
			}
		}
		result = S_OK;
	}
	return(result);
}
/// <summary>
/// Builds a checksum over the whole of the game object state.
/// This routine walks the scenario and every object and type heap, folding each one's own
/// contribution into a single engine. It is used to compare the state held by two
/// machines in a networked game, so that a desynchronization can be spotted.
/// </summary>
/// <returns>Returns with the checksum engine holding the accumulated state.</returns>
CRCEngine Object_CRCs(void)
{
	int i;
	CRCEngine crc;
	Scen->Compute_CRC(crc);

#define DO_OBJ_CRC(VECTOR) \
	for (i = 0; i < VECTOR.Count(); i++) { \
		VECTOR[i]->Compute_CRC(crc); \
	}

	OBJECT_HEAP_LIST(DO_OBJ_CRC)

#undef DO_OBJ_CRC

	if (PlayerPtr != NULL) {
		crc(PlayerPtr->HeapID);
	}
	crc((int)Frame);
	crc(CurrentObject.Count());
	return(crc);
}


/// <summary>
/// Writes a per-heap checksum table to the out-of-sync report: one summary line per heap, then
/// a row per live object keyed by its stable identifier. Unlike Object_CRCs this folds in no
/// per-machine state, so two peers' tables are directly comparable.
/// </summary>
void Print_Heap_CRCs(FILE * fp)
{
	int i;

	fprintf(fp, "\n----- Heap checksums -----\n");

#define HEAP_SUMMARY(VECTOR) \
	{ \
		CRCEngine heap_crc; \
		for (i = 0; i < VECTOR.Count(); i++) { \
			VECTOR[i]->Compute_CRC(heap_crc); \
		} \
		fprintf(fp, "%-28s count=%-5d crc=%08x\n", #VECTOR, VECTOR.Count(), heap_crc()); \
	}

	OBJECT_HEAP_LIST(HEAP_SUMMARY)

#undef HEAP_SUMMARY

#define HEAP_ROWS(VECTOR) \
	{ \
		CRCEngine heap_crc; \
		fprintf(fp, "\n--- %s ---\n", #VECTOR); \
		for (i = 0; i < VECTOR.Count(); i++) { \
			VECTOR[i]->Compute_CRC(heap_crc); \
			fprintf(fp, "%05d  ID:%-8d  %08x\n", i, VECTOR[i]->Fetch_ID(), heap_crc()); \
		} \
	}

	OBJECT_HEAP_LIST_INSTANCES(HEAP_ROWS)

#undef HEAP_ROWS
}

/// <summary>
/// Adds one checksum per object heap to a fingerprint. Reads the objects and nothing else, so it
/// leaves the simulation, and the scenario generator in particular, as it found them.
/// </summary>
void Add_Heap_Fingerprints(SyncFingerprint & print)
{
	int i;

#define HEAP_FINGERPRINT(VECTOR) 	{ 		CRCEngine heap_crc; 		for (i = 0; i < VECTOR.Count(); i++) { 			VECTOR[i]->Compute_CRC(heap_crc); 		} 		print.Add_Heap(#VECTOR, VECTOR.Count(), heap_crc()); 	}

	OBJECT_HEAP_LIST(HEAP_FINGERPRINT)

#undef HEAP_FINGERPRINT
}

/***********************************************************************************************
 * Put_All -- Store all save game data to the pipe.                                            *
 *                                                                                             *
 *    This is the bulk processor of the game related save game data. All the game object       *
 *    and state data is stored to the pipe specified.                                          *
 *                                                                                             *
 * INPUT:   pipe  -- Reference to the pipe that will receive the save game data.               *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   07/08/1996 JLB : Created.                                                                 *
 *=============================================================================================*/
static bool Put_All(IStream *stream, int save_net)
{
	// The markers of this machine's own orders are in no saved list, so they end before anything is written.
	for (int index = MoveFlashes.Count() - 1; index >= 0; index--) {
		delete MoveFlashes[index];
	}

	/*
	**	Save the scenario global information.
	*/
	Scen->Save(stream);
	Environment.Save(stream);
	{
		SaveStreamClass eva_stream(stream, SaveStreamClass::MODE_SAVE);
		Serialize_Eva_Registry(eva_stream);
	}
	Rule->Save(stream);

	DebugString("Saving AnimTypes\n");
	if (FAILED(Save_Vector(stream, AnimTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}

	/*
	**	Save the map.  The map must be saved first, since it saves the Theater.
	*/
	DebugString("Saving Map\n");
	if (FAILED(Map.Save(stream))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}

	DebugString("Saving Tunnels\n");
	if (FAILED(Save_Vector(stream, Tubes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}

	/*
	**	Save miscellaneous variables.
	*/
	DebugString("Saving Misc. Values\n");
	if (FAILED(Save_Misc_Values(stream))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}

	/*
	**	Save the Logic & Map layers
	*/
	DebugString("Saving Logic\n");
	if (FAILED(Logic.Save(stream))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}

	DebugString("Saving TacticalMap\n");
	if (FAILED(OleSaveToStream(TacticalMap, stream))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}

	/*
	**	Save all game objects.  This code saves every object that's stored in a
	**	TFixedIHeap class.
	*/
	DebugString("Saving HouseTypes\n");
	if (FAILED(Save_Vector(stream, HouseTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Houses\n");
	if (FAILED(Save_Vector(stream, Houses))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Units\n");
	if (FAILED(Save_Vector(stream, Units))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving UnitTypes\n");
	if (FAILED(Save_Vector(stream, UnitTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving InfantryTypes\n");
	if (FAILED(Save_Vector(stream, InfantryTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Infantry\n");
	if (FAILED(Save_Vector(stream, Infantry))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving BuildingTypes\n");
	if (FAILED(Save_Vector(stream, BuildingTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Buildings\n");
	if (FAILED(Save_Vector(stream, Buildings))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving AircraftTypes\n");
	if (FAILED(Save_Vector(stream, AircraftTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Aircraft\n");
	if (FAILED(Save_Vector(stream, Aircraft))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Anims\n");
	if (FAILED(Save_Vector(stream, Anims))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving TaskForces\n");
	if (FAILED(Save_Vector(stream, TaskForces))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving TeamTypes\n");
	if (FAILED(Save_Vector(stream, TeamTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Teams\n");
	if (FAILED(Save_Vector(stream, Teams))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving ScriptTypes\n");
	if (FAILED(Save_Vector(stream, ScriptTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Scripts\n");
	if (FAILED(Save_Vector(stream, Scripts))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving TagTypes\n");
	if (FAILED(Save_Vector(stream, TagTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Tags\n");
	if (FAILED(Save_Vector(stream, Tags))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving TriggerTypes\n");
	if (FAILED(Save_Vector(stream, TriggerTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Triggers\n");
	if (FAILED(Save_Vector(stream, Triggers))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving AITriggerTypes\n");
	if (FAILED(Save_Vector(stream, AITriggerTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}

	DebugString("Saving Actions\n");
	if (FAILED(Save_Vector(stream, Actions))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Events\n");
	if (FAILED(Save_Vector(stream, Events))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Factories\n");
	if (FAILED(Save_Vector(stream, Factories))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving VoxelAnimTypes\n");
	if (FAILED(Save_Vector(stream, VoxelAnimTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving VoxelAnims\n");
	if (FAILED(Save_Vector(stream, VoxelAnims))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Warheads\n");
	if (FAILED(Save_Vector(stream, Warheads))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Weapons\n");
	if (FAILED(Save_Vector(stream, Weapons))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving ParticleTypes\n");
	if (FAILED(Save_Vector(stream, ParticleTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Particles\n");
	if (FAILED(Save_Vector(stream, Particles))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving ParticleSystemTypes\n");
	if (FAILED(Save_Vector(stream, ParticleSystemTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving ParticleSystems\n");
	if (FAILED(Save_Vector(stream, ParticleSystems))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving BulletTypes\n");
	if (FAILED(Save_Vector(stream, BulletTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Bullets\n");
	if (FAILED(Save_Vector(stream, Bullets))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving WaypointPaths\n");
	if (FAILED(Save_Vector(stream, WaypointPaths))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving SmudgeTypes\n");
	if (FAILED(Save_Vector(stream, SmudgeTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving OverlayTypes\n");
	if (FAILED(Save_Vector(stream, OverlayTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving LightSources\n");
	if (FAILED(Save_Vector(stream, LightSources))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving BuildingLights\n");
	if (FAILED(Save_Vector(stream, BuildingLights))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Sides\n");
	if (FAILED(Save_Vector(stream, Sides))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Tiberiums\n");
	if (FAILED(Save_Vector(stream, Tiberiums))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Empulses\n");
	if (FAILED(Save_Vector(stream, EMPulseClass::EMPulses))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving SuperWeaponTypes\n");
	if (FAILED(Save_Vector(stream, SuperWeaponTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving SuperWeapons\n");
	if (FAILED(Save_Vector(stream, SuperWeapons))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving TerrianTypes\n");
	if (FAILED(Save_Vector(stream, TerrainTypes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Terrains\n");
	if (FAILED(Save_Vector(stream, Terrains))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving FoggedObjects\n");
	if (FAILED(Save_Vector(stream, FoggedObjectClass::FoggyObjects))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving AlphaShapes\n");
	if (FAILED(Save_Vector(stream, AlphaShapes))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving Waves\n");
	if (FAILED(Save_Vector(stream, Waves))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving VeinholeMonster\n");
	if (!VeinholeMonsterClass::Save_All(stream)) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	DebugString("Saving RadarEvents\n");
	if (!RadarEventClass::Save(stream)) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}

	/*
	 * A campaign takes its options from the mission. Every other kind is given them at setup, so
	 * the save is the only place a resume can find them.
	 */
	if (Session.Type != GAME_NORMAL) {
		DebugString("Writing Session.Options\n");
		if (!Session.Options.Save(stream)) {
			DebugString("\t***** FAILED!\n");
			return(false);
		}
		SaveStreamClass tour(stream, SaveStreamClass::MODE_SAVE);
		WDT_Serialize_Battle(tour);
		if (tour.Was_Error()) {
			DebugString("\t***** FAILED!\n");
			return(false);
		}
	}

	return(true);
}


/// <summary>
/// Restores all of the save game data from the stream.
/// This routine is the counterpart of Put_All. It tears down the current scenario, puts
/// back the addon, theater and rules that the game was saved under, rebuilds the display
/// surfaces to suit the saved options, and then recreates every object heap in the same
/// order they were written out.
/// </summary>
/// <returns>bool; Was the game state restored?</returns>
static bool Get_All(IStream *stream, bool save_net)
{
	Clear_Scenario();
	if (!Scen->Load(stream)) {
		DebugString("Get_All: Scenario load failed\n");
		return(false);
	}
	// The mission file lies on this machine, as the launch file demands too.
	if (!SpawnerConfigClass::Is_Local_File(Scen->ScenarioName)) {
		DebugString("Get_All: the mission file does not lie on this machine\n");
		return(false);
	}
	if (Scen->Theater < THEATER_FIRST || Scen->Theater >= THEATER_COUNT) {
		DebugString("Get_All: the theater is not one of the game's theaters\n");
		return(false);
	}
	// Another theater's tiles would let units go where they could not in the saved game.
	if (!Theater_Is_Installed(Scen->Theater)) {
		DebugString("Get_All: the files of the theater %s are not all there\n", Theaters[Scen->Theater].Name);
		WWMessageBox().Process(Theater_Missing_Text(Scen->Description, Scen->Theater).c_str(), TXT_OK);
		return(false);
	}
	// Without its campaign the save is a single mission.
	if (Scen->Campaign < CAMPAIGN_NONE || Scen->Campaign >= Campaigns.Count()) {
		Scen->Campaign = CAMPAIGN_NONE;
	}
	Disable_Addon(ADDON_ANY);
	Set_Required_Addon(Scen->RequiredAddOn);
	if (!Addon_Installed(Scen->RequiredAddOn)) {
		return(false);
	}
	Enable_Addon(Scen->RequiredAddOn);

	SideType const country_side = Scen->IsGDI ? SIDE_GDI : SIDE_NOD;
	int const side_count = std::max<int>(Sides.Count(), (int)SIDE_COUNT);
	SideType ui_side = (Session.Type == GAME_NORMAL)
		? static_cast<SideType>(SidebarSideLogic::Resolve_Effective_Side(static_cast<int>(Scen->SidebarSide), static_cast<int>(country_side), side_count))
		: country_side;
	if (!Prep_For_Side(ui_side)) {
		int const fallback = SidebarSideLogic::Fallback_On_Stage_Failure(static_cast<int>(ui_side), static_cast<int>(country_side), side_count);
		if (fallback < 0 || !Prep_For_Side(static_cast<SideType>(fallback))) {
			return(false);
		}
		Scen->SidebarSide = SIDE_NONE;
		ui_side = static_cast<SideType>(fallback);
	}

	Rect temp = VisibleRect;
	temp.X = ((Options.IsSidebarOnRight || Debug_Map) ? 0 : Hud_Side_Width());
	temp.Y = Hud_Top_Height();
	temp.Width -= Hud_Side_Width();
	temp.Height -= Hud_Top_Height() + Hud_Bottom_Height();

	Allocate_Surfaces(VisibleRect, Rect(0, 0, temp.Width, VisibleRect.Height), Rect(0, 0, temp.Width, VisibleRect.Height), Rect(0, 0, Hud_Side_Width(), VisibleRect.Height));

	Map.Set_View_Dimensions(temp);

	if (FAILED(Environment.Load(stream))) {
		return(false);
	}

	Init_Theater(Scen->Theater);

	RulesClass::Apply_Base_Art_Overlays();

	if (LoadedSaveVersion >= SaveFormat_ArmorAndEvaRegistries) {
		SaveStreamClass eva_stream(stream, SaveStreamClass::MODE_LOAD);
		Serialize_Eva_Registry(eva_stream);
		if (eva_stream.Was_Error()) {
			DebugString("Get_All: EVA registry load failed\n");
			return(false);
		}
	}
	if (!Rule->Load(stream)) {
		DebugString("Get_All: Rules load failed\n");
		return(false);
	}
	if (Scen->SpeechSide != SIDE_NONE) {
		if (!Prep_Speech_For_Side(Scen->SpeechSide)) {
			DebugString("Get_All: Prep_Speech failed\n");
			return(false);
		}
	} else {
		if (!Prep_Speech_For_Side(Scen->IsGDI ? SIDE_GDI : SIDE_NOD)) {
			DebugString("Get_All: Prep_Speech failed\n");
			return(false);
		}
	}

	if (FAILED(Load_Vector(stream, CLSID_AnimTypeClass))) {	/// AnimTypes
		DebugString("Get_All: AnimTypes load failed\n");
		return(false);
	}

	if (FAILED(Map.Load(stream))) {
		DebugString("Get_All: Map load failed\n");
		return(false);
	}

	if (FAILED(Load_Vector(stream, CLSID_TubeClass))) {	/// Tubes
		DebugString("Get_All: Tubes load failed\n");
		return(false);
	}

	if (FAILED(Load_Misc_Values(stream))) {
		DebugString("Get_All: Misc values load failed\n");
		return(false);
	}

	// After a load, older builds left the way closed where a wall fell.
	if (LoadedSaveVersion < SaveFormat_TurnsPostsPads) {
		Map.Zone_Reset();
	}
	Map.Reset_All_Subzones();
	if (FAILED(Logic.Load(stream))) {
		return(false);
	}

	if (TacticalMap != NULL) {
		delete TacticalMap;
		TacticalMap = NULL;
	}
	Tactical * old_tactical;
	if (FAILED(Load_Object(stream, IID_IUnknown, (LPVOID *)&old_tactical, CLSID_TacticalMapClass))) {
		return(false);
	}

	if (FAILED(Load_Vector(stream, CLSID_HouseTypeClass))) {	/// HouseTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_HouseClass))) {	/// Houses
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_UnitClass))) {	/// Units
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_UnitTypeClass))) {	/// UnitTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_InfantryTypeClass))) {	/// InfantryTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_InfantryClass))) {	/// Infantry
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_BuildingTypeClass))) {	/// BuildingTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_BuildingClass))) {	/// Buildings
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_AircraftTypeClass))) {	/// AircraftTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_AircraftClass))) {	/// Aircraft
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_AnimClass))) {	/// Anims
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_TaskForceClass))) {	/// TaskForces
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_TeamTypeClass))) {	/// TeamTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_TeamClass))) {	/// Teams
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_ScriptTypeClass))) {	/// ScriptTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_ScriptClass))) {	/// Scripts
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_TagTypeClass))) {	/// TagTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_TagClass))) {	/// Tags
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_TriggerTypeClass))) {	/// TriggerTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_TriggerClass))) {	/// Triggers
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_AITriggerTypeClass))) {	/// AITriggerTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_ActionClass))) {	/// Actions
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_EventClass))) {	/// Events
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_FactoryClass))) {	/// Factories
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_VoxelAnimTypeClass))) {	/// VoxelAnimTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_VoxelAnimClass))) {	/// VoxelAnims
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_WarheadTypeClass))) {	/// Warheads
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_WeaponTypeClass))) {	/// Weapons
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_ParticleTypeClass))) {	/// ParticleTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_ParticleClass))) {	/// Particles
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_ParticleSystemTypeClass))) {	/// ParticleSystemTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_ParticleSystemClass))) {	/// ParticleSystems
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_BulletTypeClass))) {	/// BulletTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_BulletClass))) {	/// Bullets
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_WaypointPath))) {	/// WaypointPaths
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_SmudgeTypeClass))) {	/// SmudgeTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_OverlayTypeClass))) {	/// OverlayTypes
		return(false);
	}
	// The cells load ahead of the lists their overlay and smudge numbers count in.
	for (int index = 0; index < Map.Array.Length(); index++) {
		CellClass * cell = Map.Array[index];
		if (cell == NULL) {
			continue;
		}
		if (cell->Overlay < OVERLAY_NONE || cell->Overlay >= OverlayTypes.Count()) {
			cell->Overlay = OVERLAY_NONE;
			cell->OverlayData = 0;
		}
		if (cell->Smudge < SMUDGE_NONE || cell->Smudge >= SmudgeTypes.Count()) {
			cell->Smudge = SMUDGE_NONE;
			cell->SmudgeData = 0;
		}
		if (cell->ITType != ISOTILE_NONE && (cell->ITType < ISOTILE_FIRST || cell->ITType >= IsometricTileTypes.Count())) {
			cell->ITType = ISOTILE_NONE;
			cell->SubTile = 0;
		}
	}
	if (FAILED(Load_Vector(stream, CLSID_LightSource))) {	/// LightSources
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_BuildingLightClass))) {	/// BuildingLights
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_SideClass))) {	/// Sides
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_TiberiumClass))) {	/// Tiberiums
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_EMPulseClass))) {	/// EMPulseClass::EMPulses
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_SuperWeaponTypeClass))) {	/// SuperWeaponTypes
		return(false);
	}
	// The buildings load ahead of the list that a silo's weapon number counts in.
	for (int index = 0; index < Buildings.Count(); index++) {
		int & weapon = Buildings[index]->LastSuperWeaponIndex;
		if (weapon < 0 || weapon >= SuperWeaponTypes.Count()) {
			weapon = -1;
		}
	}
	if (FAILED(Load_Vector(stream, CLSID_SuperWeaponClass))) {	/// SuperWeapons
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_TerrainTypeClass))) {	/// TerrainTypes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_TerrainClass))) {	/// Terrains
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_FoggedObjectClass))) {	/// FoggedObjectClass::FoggyObjects
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_AlphaShapeClass))) {	/// AlphaShapes
		return(false);
	}
	if (FAILED(Load_Vector(stream, CLSID_WaveClass))) {	/// Waves
		return(false);
	}
	if (!VeinholeMonsterClass::Load_All(stream)) {
		return(false);
	}
	if (!RadarEventClass::Load(stream)) {
		return(false);
	}

	/*
	 * 0.1.0 wrote session options only for skirmish. 0.2.0 writes them for every non-campaign
	 * game, so the load mirrors the stamp.
	 */
	bool load_session_options = false;
	if (LoadedSaveVersion >= 0x000200) {
		load_session_options = (Session.Type != GAME_NORMAL);
	} else {
		load_session_options = (Session.Type == GAME_SKIRMISH);
	}
	if (load_session_options) {
		DebugString("Reading Session.Options\n");
		if (!Session.Options.Load(stream)) {
			DebugString("\t***** FAILED!\n");
			return(false);
		}
	}

	// Whatever tour battle was running is replaced by the save's own, or by none.
	if (load_session_options && LoadedSaveVersion >= SaveFormat_TourBattle) {
		SaveStreamClass tour(stream, SaveStreamClass::MODE_LOAD);
		tour.Set_Context("WDTBattle");
		WDT_Serialize_Battle(tour);
		if (tour.Was_Error()) {
			return(false);
		}
	} else {
		WDT_Forget_Battle();
	}

	// The rest of the match reads the rules the save was played on.
	Rulesets::Activate();
	RulesClass::Apply_Match_Art_Overlays();
	for (int index = 0; index < UnitTypes.Count(); index++) {
		UnitTypes[index]->Reload_Cameo();
	}
	for (int index = 0; index < InfantryTypes.Count(); index++) {
		InfantryTypes[index]->Reload_Cameo();
	}
	for (int index = 0; index < AircraftTypes.Count(); index++) {
		AircraftTypes[index]->Reload_Cameo();
	}
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		BuildingTypes[index]->Reload_Cameo();
	}

	// The alert list flag is display only and not saved, so it comes from the rules every time.
	Super_Read_Alert_List_Flags(*RuleINI);
	Super_Read_Drop_Pod_Rules(*RuleINI);
	Rule->Read_Vehicle_Drop_Pod(*RuleINI);
	{
		CCINIClass drop_mode_ini;
		if (GameModes::Rules_Overlay(drop_mode_ini)) {
			Super_Read_Drop_Pod_Rules(drop_mode_ini);
			Rule->Read_Vehicle_Drop_Pod(drop_mode_ini);
		}
	}

	// An older save does not carry the aircraft attack rules, so it takes them from that ruleset.
	if (LoadedSaveVersion < SaveFormat_AircraftRules) {
		Rule->AircraftGiveUpFrames = std::max(0, RuleINI->Get_Int("General", "AircraftGiveUpFrames", 0));
		Rule->AircraftFireWhileMoving = RuleINI->Get_Bool("General", "AircraftFireWhileMoving", false);
	}
	if (LoadedSaveVersion < SaveFormat_TiberiumHeal) {
		for (int index = 0; index < Warheads.Count(); index++) {
			Warheads[index]->Read_Tiberium_Friendly_Heal(*RuleINI);
		}
	}
	if (LoadedSaveVersion < SaveFormat_GarrisonDamage) {
		for (int index = 0; index < Warheads.Count(); index++) {
			Warheads[index]->Read_Garrison_Damage(*RuleINI);
		}
	}
	// VisceroidChance= and TiberiumHealOnly= are not saved: every load takes them from the ruleset.
	for (int index = 0; index < Warheads.Count(); index++) {
		Warheads[index]->Read_Visceroid_Chance(*RuleINI);
		Warheads[index]->Read_Tiberium_Heal_Only(*RuleINI);
	}
	// Neither are GasVent=, RailPillar=, LivingRound=, and TrafficSignal=.
	for (int index = 0; index < TerrainTypes.Count(); index++) {
		TerrainTypes[index]->Read_Gas_Vent(*RuleINI);
		TerrainTypes[index]->Read_Rail_Pillar(*RuleINI);
		TerrainTypes[index]->Read_Living_Round(*RuleINI);
		TerrainTypes[index]->Read_Traffic_Signal(*RuleINI);
	}
	// Multi-pad dock capacity and pad offsets come from the active ruleset on every load.
	{
		CCINIClass modeini;
		bool const overlay = GameModes::Rules_Overlay(modeini);
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypeClass * type = BuildingTypes[index];
			type->Read_Multi_Dock(*RuleINI);
			// HTOL.INI supplies apron offsets. Keep older saves on their original foundation.
			if (type->IsAirstrip && ArtINI.Get_BSizeType(type->Name(), "Foundation", type->Size) == type->Size) {
				type->Read_Multi_Dock(ArtINI);
			}
			if (overlay) {
				type->Read_Multi_Dock(modeini);
			}
		}
	}

	// An older save's seeding warhead never found its Tiberium type and plants nothing, so the name is looked up again.
	if (LoadedSaveVersion < SaveFormat_SupportSounds) {
		for (int index = 0; index < Warheads.Count(); index++) {
			Warheads[index]->Read_Seed_Tiberium(*RuleINI);
		}
	}
	if (LoadedSaveVersion < SaveFormat_SpyEffects) {
		Rule->SpyEffects = RuleINI->Get_Bool("General", "SpyEffects", false);
		Rule->SpyRadarBlackout = std::max(0, RuleINI->Get_Int("General", "SpyRadarBlackout", 45 * TICKS_PER_SECOND));
		Rule->SpyPowerBlackout = std::max(0, RuleINI->Get_Int("General", "SpyPowerBlackout", 30 * TICKS_PER_SECOND));
		Rule->SpyMoneyStealPercent = std::clamp((int)(RuleINI->Get_Float("General", "SpyMoneyStealPercent", 0.5) * 100.0 + 0.5), 0, 100);
		Rule->SpyMoneyStealMax = std::max(0, RuleINI->Get_Int("General", "SpyMoneyStealMax", 5000));
	}
	if (LoadedSaveVersion < SaveFormat_TechBuilding) {
		CCINIClass modeini;
		bool const overlay = GameModes::Rules_Overlay(modeini);
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypeClass * btype = BuildingTypes[index];
			btype->IsTechBuilding = RuleINI->Get_Bool(btype->Name(), "TechBuilding", false);
			if (overlay) {
				btype->IsTechBuilding = modeini.Get_Bool(btype->Name(), "TechBuilding", btype->IsTechBuilding);
			}
		}
	}
	if (LoadedSaveVersion < SaveFormat_Indestructible) {
		CCINIClass modeini;
		bool const overlay = GameModes::Rules_Overlay(modeini);
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypeClass * btype = BuildingTypes[index];
			btype->IsIndestructible = RuleINI->Get_Bool(btype->Name(), "Indestructible", false);
			if (overlay) {
				btype->IsIndestructible = modeini.Get_Bool(btype->Name(), "Indestructible", btype->IsIndestructible);
				// The save's type predates the keys that keep units from firing at what they cannot hurt.
				if (btype->IsIndestructible) {
					btype->IsLegalTarget = modeini.Get_Bool(btype->Name(), "LegalTarget", btype->IsLegalTarget);
					btype->IsNominal = modeini.Get_Bool(btype->Name(), "Nominal", btype->IsNominal);
				}
			}
		}
	}
	if (LoadedSaveVersion < SaveFormat_ProximityMine) {
		CCINIClass modeini;
		bool const overlay = GameModes::Rules_Overlay(modeini);
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypeClass * btype = BuildingTypes[index];
			btype->IsProximityMine = false;
			btype->ProximityMineRange = CELL_LEPTON_W + CELL_LEPTON_W / 2;
			btype->ProximityMineEMPRadius = 2;
			btype->ProximityMineEMPDuration = 90;
			btype->Read_Proximity_Mine(*RuleINI);
			if (overlay) {
				btype->Read_Proximity_Mine(modeini);
			}
		}
	}
	// An older save's types still hold the Threat Rating Node unbuildable, so none is a node.
	if (LoadedSaveVersion < SaveFormat_ThreatNode) {
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypes[index]->IsThreatNode = false;
		}
	}
	// An older save keeps the Armory it was played with (enter to promote), so nothing grants veterancy.
	if (LoadedSaveVersion < SaveFormat_GrantedVeterancy) {
		Rule->GrantedVeterancyCap = 2;
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypes[index]->GrantsVeterancy = 0;
		}
	}
	{
		// Threat sensor keys are display settings read from rules; IsUpgradeSellable travels in saves from Audit_State_And_CRC on.
		CCINIClass modeini;
		bool const overlay = GameModes::Rules_Overlay(modeini);
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypeClass * btype = BuildingTypes[index];
			btype->IsThreatSensor = false;
			btype->IsThreatSensorNeedsPower = false;
			btype->IsThreatSensorSeesCloaked = false;
			btype->ThreatSensorRadius = 24;
			btype->ThreatSensorApproachRange = 0;
			bool const saved_upgrade_sellable = btype->IsUpgradeSellable;
			btype->IsUpgradeSellable = false;
			btype->Read_Threat_Sensor(*RuleINI);
			if (overlay) {
				btype->Read_Threat_Sensor(modeini);
			}
			if (LoadedSaveVersion >= SaveFormat_AuditStateAndCRC) {
				btype->IsUpgradeSellable = saved_upgrade_sellable;
			}
		}
	}
	{
		// SuperWeapon3 is rules-only (never serialized in BuildingTypeClass::Serialize); refresh from rules on load.
		CCINIClass modeini;
		bool const overlay = GameModes::Rules_Overlay(modeini);
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypeClass * btype = BuildingTypes[index];
			btype->SuperWeapon3 = SUPER_NONE;
			btype->SuperWeapon3 = RuleINI->Get_SuperWeaponType(btype->Name(), "SuperWeapon3", btype->SuperWeapon3);
			if (overlay) {
				btype->SuperWeapon3 = modeini.Get_SuperWeaponType(btype->Name(), "SuperWeapon3", btype->SuperWeapon3);
			}
		}
	}
	{
		// The movement keys only the Definitive overlay sets, the base units' names and the pace of the civilian hospital and repair bay are not saved; the ruleset the save was played on decides them.
		CCINIClass modeini;
		bool const overlay = GameModes::Rules_Overlay(modeini);
		Rule->ContinuousDestinationCheck = false;
		Rule->InstantStraightTrackStop = false;
		Rule->PreserveGlideOnFire = false;
		Rule->VehicleFireOnMove = false;
		Rule->MoveDropsTarget = false;
		Rule->PatrolGuardsOnArrival = false;
		Rule->StickyTakesOrders = false;
		Rule->DefenseIdleSweep = false;
		Rule->UpgradeQueueLimit = false;
		Rule->UpgradeSell = false;
		Rule->UpgradeSellRefund = 25;
		Rule->AircraftLookPerCell = false;
		Rule->ReverseMove = false;
		Rule->ReverseSpeed = 0.75;
		Rule->ReverseFireArc = 22.5;
		Rule->BaseUnitNameCount = 0;
		Rule->SelfHealInfantryAmount = 20;
		Rule->SelfHealInfantryFrames = 50;
		Rule->SelfHealUnitAmount = 5;
		Rule->SelfHealUnitFrames = 75;
		for (int pass = 0; pass < (overlay ? 2 : 1); pass++) {
			CCINIClass const & ini = (pass == 0) ? *RuleINI : modeini;
			Rule->ContinuousDestinationCheck = ini.Get_Bool("General", "ContinuousDestinationCheck", Rule->ContinuousDestinationCheck);
			Rule->InstantStraightTrackStop = ini.Get_Bool("General", "InstantStraightTrackStop", Rule->InstantStraightTrackStop);
			Rule->PreserveGlideOnFire = ini.Get_Bool("JumpjetControls", "PreserveGlideOnFire", Rule->PreserveGlideOnFire);
			Rule->PreserveGlideOnFire = ini.Get_Bool("General", "PreserveGlideOnFire", Rule->PreserveGlideOnFire);
			Rule->PreserveGlideOnFire = ini.Get_Bool("Hover", "PreserveGlideOnFire", Rule->PreserveGlideOnFire);
			Rule->VehicleFireOnMove = ini.Get_Bool("General", "VehicleFireOnMove", Rule->VehicleFireOnMove);
			Rule->MoveDropsTarget = ini.Get_Bool("General", "MoveDropsTarget", Rule->MoveDropsTarget);
			Rule->PatrolGuardsOnArrival = ini.Get_Bool("General", "PatrolGuardsOnArrival", Rule->PatrolGuardsOnArrival);
			Rule->StickyTakesOrders = ini.Get_Bool("General", "StickyTakesOrders", Rule->StickyTakesOrders);
			Rule->DefenseIdleSweep = ini.Get_Bool("General", "DefenseIdleSweep", Rule->DefenseIdleSweep);
			Rule->UpgradeQueueLimit = ini.Get_Bool("General", "UpgradeQueueLimit", Rule->UpgradeQueueLimit);
			Rule->UpgradeSell = ini.Get_Bool("General", "UpgradeSell", Rule->UpgradeSell);
			Rule->UpgradeSellRefund = std::clamp(ini.Get_Int("General", "UpgradeSellRefund", Rule->UpgradeSellRefund), 0, 100);
			Rule->AircraftLookPerCell = ini.Get_Bool("General", "AircraftLookPerCell", Rule->AircraftLookPerCell);
			Rule->ReverseMove = ini.Get_Bool("General", "ReverseMove", Rule->ReverseMove);
			Rule->ReverseSpeed = std::clamp(ini.Get_Float("General", "ReverseSpeed", Rule->ReverseSpeed), 0.1, 1.0);
			Rule->ReverseFireArc = std::clamp(ini.Get_Float("General", "ReverseFireArc", Rule->ReverseFireArc), 0.0, 90.0);
			Rule->Read_Base_Unit_Names(ini);
			Rule->SelfHealInfantryAmount = ini.Get_Int("General", "SelfHealInfantryAmount", Rule->SelfHealInfantryAmount);
			Rule->SelfHealInfantryFrames = ini.Get_Int("General", "SelfHealInfantryFrames", Rule->SelfHealInfantryFrames);
			Rule->SelfHealUnitAmount = ini.Get_Int("General", "SelfHealUnitAmount", Rule->SelfHealUnitAmount);
			Rule->SelfHealUnitFrames = ini.Get_Int("General", "SelfHealUnitFrames", Rule->SelfHealUnitFrames);
		}
	}
	{
		// The unit behaviour keys follow the save's ruleset too. ApproachGiveUpFrames and InfantryPhysics
		// are saved, but a save made before the original became their default carries the old value, so
		// they are re-read.
		CCINIClass modeini;
		bool const overlay = GameModes::Rules_Overlay(modeini);
		Rule->ApproachGiveUpFrames = 0;
		Rule->IsInfantryPhysics = false;
		Rule->EnableTriggerKeepsTimer = true;
		Rule->AIAntiAirSecondWeapon = true;
		Rule->ChargeThroughLowPower = true;
		Rule->VehiclesBackOut = true;
		Rule->VehiclesKeepDistance = true;
		Rule->PrerequisitesRevoke = true;
		Rule->PowerPlantToggle = true;
		Rule->StopGuardsInPlace = true;
		Rule->AvoidTiberium = true;
		Rule->TiberiumPathCost = 3.0f;
		Rule->MapCratesKept = true;
		Rule->CrateLifeScale = CrateMath::DEFAULT_LIFE_SCALE;
		Rule->HeldUnitTimeout = 60;
		Rule->GuardLeash = false;
		Rule->ApproachReplanChase = false;
		Rule->PlayerAttackKeepsTarget = false;
		Rule->HealerEscort = false;
		Rule->HoverMoveWhileTurning = false;
		Rule->JumpjetHoldsNearStructures = false;
		Rule->HealerGuardRange = 2;
		Rule->PathBlockageEarlyStart = false;
		Rule->AircraftAirToAir = false;
		Rule->StreamNeedsClearGround = false;
		Rule->SAMTracksWhileTurning = false;
		Rule->AnticipateGates = false;
		Rule->VeinsGrowOnSlopes = false;
		Rule->VeinholeSlopeReach = VeinSlope::SLOPE_REACH_UNLIMITED;
		Rule->GroupMoveFormation = false;
		Rule->NightAccuracyPenalty = 0;
		Rule->WindGasDriftScale = 0;
		Rule->RainGasWashoutPercent = 0;
		Rule->MudWheelSpeedPercent = 100;
		Rule->BlizzardOffroadSpeedPercent = 100;
		Rule->LightCountersNightPenalty = 0;
		Rule->HeavyRainSightPercent = 100;
		Rule->NightSightPercent = 100;
		Rule->BlizzardAirPenaltyPercent = 0;
		Rule->WindBallisticDrift = 0;
		Rule->IonStormAutoRTBAI = false;
		Rule->IonStormTiberiumGrowthPercent = 100;
		Rule->DryLightningTreeFire = false;
		Rule->ProneHoldDetection = 100;
		Rule->AirToAirDamage = 100;
		Rule->HarvesterUnloadTime = 0;
		Rule->HarvesterQueuePenalty = 0;
		Rule->IsHarvesterAutoSeek = false;
		Rule->DefenceResponse = 0;
		Rule->DefenceResponseHealth = 0.5;
		Rule->ArtilleryDucking = 0;
		Rule->InfantryFireOnMove = false;
		Rule->WallsBlockSight = false;
		Rule->SensorArrayReveal = false;
		Rule->SensorArrayAccuracy = 0;
		Rule->HalfCliffSight = HalfCliff::SIGHT_PERCENT_DEFAULT;
		Rule->TertiaryWeapons = false;
		for (int pass = 0; pass < (overlay ? 2 : 1); pass++) {
			CCINIClass const & ini = (pass == 0) ? *RuleINI : modeini;
			Rule->ApproachGiveUpFrames = std::max(0, ini.Get_Int("General", "ApproachGiveUpFrames", Rule->ApproachGiveUpFrames));
			Rule->IsInfantryPhysics = ini.Get_Bool("General", "InfantryPhysics", Rule->IsInfantryPhysics);
			Rule->EnableTriggerKeepsTimer = ini.Get_Bool("General", "EnableTriggerKeepsTimer", Rule->EnableTriggerKeepsTimer);
			Rule->AIAntiAirSecondWeapon = ini.Get_Bool("General", "AIAntiAirSecondWeapon", Rule->AIAntiAirSecondWeapon);
			Rule->ChargeThroughLowPower = ini.Get_Bool("General", "ChargeThroughLowPower", Rule->ChargeThroughLowPower);
			Rule->VehiclesBackOut = ini.Get_Bool("General", "VehiclesBackOut", Rule->VehiclesBackOut);
			Rule->VehiclesKeepDistance = ini.Get_Bool("General", "VehiclesKeepDistance", Rule->VehiclesKeepDistance);
			Rule->PrerequisitesRevoke = ini.Get_Bool("General", "PrerequisitesRevoke", Rule->PrerequisitesRevoke);
			Rule->PowerPlantToggle = ini.Get_Bool("General", "PowerPlantToggle", Rule->PowerPlantToggle);
			Rule->StopGuardsInPlace = ini.Get_Bool("General", "StopGuardsInPlace", Rule->StopGuardsInPlace);
			Rule->AvoidTiberium = ini.Get_Bool("General", "AvoidTiberium", Rule->AvoidTiberium);
			Rule->TiberiumPathCost = ini.Get_Float("General", "TiberiumPathCost", Rule->TiberiumPathCost);
			Rule->MapCratesKept = ini.Get_Bool("General", "MapCratesKept", Rule->MapCratesKept);
			Rule->CrateLifeScale = CrateMath::Clamp_Life_Scale(ini.Get_Float("CrateRules", "CrateLifeScale", Rule->CrateLifeScale));
			Rule->HeldUnitTimeout = std::max(0, ini.Get_Int("General", "HeldUnitTimeout", Rule->HeldUnitTimeout));
			Rule->GuardLeash = ini.Get_Bool("General", "GuardLeash", Rule->GuardLeash);
			Rule->ApproachReplanChase = ini.Get_Bool("General", "ApproachReplanChase", Rule->ApproachReplanChase);
			Rule->PlayerAttackKeepsTarget = ini.Get_Bool("General", "PlayerAttackKeepsTarget", Rule->PlayerAttackKeepsTarget);
			Rule->HealerEscort = ini.Get_Bool("General", "HealerEscort", Rule->HealerEscort);
			Rule->HoverMoveWhileTurning = ini.Get_Bool("General", "HoverMoveWhileTurning", Rule->HoverMoveWhileTurning);
			Rule->JumpjetHoldsNearStructures = ini.Get_Bool("General", "JumpjetHoldsNearStructures", Rule->JumpjetHoldsNearStructures);
			Rule->HealerGuardRange = std::clamp(ini.Get_Int("General", "HealerGuardRange", Rule->HealerGuardRange), 0, 32);
			Rule->PathBlockageEarlyStart = ini.Get_Bool("General", "PathBlockageEarlyStart", Rule->PathBlockageEarlyStart);
			Rule->AircraftAirToAir = ini.Get_Bool("General", "AircraftAirToAir", Rule->AircraftAirToAir);
			Rule->StreamNeedsClearGround = ini.Get_Bool("General", "StreamNeedsClearGround", Rule->StreamNeedsClearGround);
			Rule->SAMTracksWhileTurning = ini.Get_Bool("General", "SAMTracksWhileTurning", Rule->SAMTracksWhileTurning);
			Rule->AnticipateGates = ini.Get_Bool("General", "AnticipateGates", Rule->AnticipateGates);
			Rule->VeinsGrowOnSlopes = ini.Get_Bool("General", "VeinsGrowOnSlopes", Rule->VeinsGrowOnSlopes);
			Rule->VeinholeSlopeReach = VeinSlope::Clamp_Slope_Reach(ini.Get_Int("General", "VeinholeSlopeReach", Rule->VeinholeSlopeReach));
			Rule->GroupMoveFormation = ini.Get_Bool("General", "GroupMoveFormation", Rule->GroupMoveFormation);
			Rule->NightAccuracyPenalty = std::clamp(ini.Get_Int("General", "NightAccuracyPenalty", Rule->NightAccuracyPenalty), 0, 400);
			Rule->WindGasDriftScale = std::clamp(ini.Get_Int("General", "WindGasDriftScale", Rule->WindGasDriftScale), 0, 200);
			Rule->RainGasWashoutPercent = std::clamp(ini.Get_Int("General", "RainGasWashoutPercent", Rule->RainGasWashoutPercent), 0, 90);
			Rule->MudWheelSpeedPercent = std::clamp(ini.Get_Int("General", "MudWheelSpeedPercent", Rule->MudWheelSpeedPercent), 40, 100);
			Rule->BlizzardOffroadSpeedPercent = std::clamp(ini.Get_Int("General", "BlizzardOffroadSpeedPercent", Rule->BlizzardOffroadSpeedPercent), 40, 100);
			Rule->LightCountersNightPenalty = std::clamp(ini.Get_Int("General", "LightCountersNightPenalty", Rule->LightCountersNightPenalty), 0, 100);
			Rule->HeavyRainSightPercent = std::clamp(ini.Get_Int("General", "HeavyRainSightPercent", Rule->HeavyRainSightPercent), 50, 100);
			Rule->NightSightPercent = std::clamp(ini.Get_Int("General", "NightSightPercent", Rule->NightSightPercent), 50, 100);
			Rule->BlizzardAirPenaltyPercent = std::clamp(ini.Get_Int("General", "BlizzardAirPenaltyPercent", Rule->BlizzardAirPenaltyPercent), 0, 60);
			Rule->WindBallisticDrift = std::clamp(ini.Get_Int("General", "WindBallisticDrift", Rule->WindBallisticDrift), 0, 200);
			Rule->IonStormAutoRTBAI = ini.Get_Bool("General", "IonStormAutoRTBAI", Rule->IonStormAutoRTBAI);
			Rule->IonStormTiberiumGrowthPercent = std::clamp(ini.Get_Int("General", "IonStormTiberiumGrowthPercent", Rule->IonStormTiberiumGrowthPercent), 100, 300);
			Rule->DryLightningTreeFire = ini.Get_Bool("General", "DryLightningTreeFire", Rule->DryLightningTreeFire);
			Rule->ProneHoldDetection = std::clamp((int)(ini.Get_Float("General", "ProneHoldDetection", Rule->ProneHoldDetection / 100.0) * 100.0 + 0.5), 0, 100);
			Rule->AirToAirDamage = std::clamp(ini.Get_Int("CombatDamage", "AirToAirDamage", Rule->AirToAirDamage), 0, 200);
			Rule->HarvesterUnloadTime = std::max(0, ini.Get_Int("General", "HarvesterUnloadTime", Rule->HarvesterUnloadTime));
			Rule->HarvesterQueuePenalty = std::max(0, ini.Get_Int("General", "HarvesterQueuePenalty", Rule->HarvesterQueuePenalty));
			Rule->IsHarvesterAutoSeek = ini.Get_Bool("General", "HarvesterAutoSeek", Rule->IsHarvesterAutoSeek);
			Rule->DefenceResponse = std::clamp(ini.Get_Int("General", "DefenceResponse", Rule->DefenceResponse), 0, 32);
			Rule->DefenceResponseHealth = std::clamp(ini.Get_Float("General", "DefenceResponseHealth", Rule->DefenceResponseHealth), 0.0, 1.0);
			Rule->ArtilleryDucking = std::clamp(ini.Get_Int("General", "ArtilleryDucking", Rule->ArtilleryDucking), 0, 8);
			Rule->InfantryFireOnMove = ini.Get_Bool("General", "InfantryFireOnMove", Rule->InfantryFireOnMove);
			Rule->WallsBlockSight = ini.Get_Bool("General", "WallsBlockSight", Rule->WallsBlockSight);
			Rule->SensorArrayReveal = ini.Get_Bool("General", "SensorArrayReveal", Rule->SensorArrayReveal);
			Rule->SensorArrayAccuracy = std::clamp(ini.Get_Int("General", "SensorArrayAccuracy", Rule->SensorArrayAccuracy), 0, 100);
			Rule->HalfCliffSight = std::clamp(ini.Get_Int("General", "HalfCliffSight", Rule->HalfCliffSight), 0, 100);
			Rule->TertiaryWeapons = ini.Get_Bool("General", "TertiaryWeapons", Rule->TertiaryWeapons);
		}
		if (Session.Type == GAME_SKIRMISH && DevOptions.Enabled && !DevOptions.InfantryPhysics) {
			Rule->IsInfantryPhysics = false;
		}
		for (int index = 0; index < UnitTypes.Count(); index++) {
			UnitTypes[index]->IsSeesOverWalls = RuleINI->Get_Bool(UnitTypes[index]->Name(), "SeesOverWalls", false);
			if (overlay) {
				UnitTypes[index]->IsSeesOverWalls = modeini.Get_Bool(UnitTypes[index]->Name(), "SeesOverWalls", UnitTypes[index]->IsSeesOverWalls);
			}
		}
		for (int index = 0; index < InfantryTypes.Count(); index++) {
			InfantryTypes[index]->IsSeesOverWalls = RuleINI->Get_Bool(InfantryTypes[index]->Name(), "SeesOverWalls", false);
			if (overlay) {
				InfantryTypes[index]->IsSeesOverWalls = modeini.Get_Bool(InfantryTypes[index]->Name(), "SeesOverWalls", InfantryTypes[index]->IsSeesOverWalls);
			}
		}
	}

	// An older save holds the Civilian Array capturable in every mission (the engine refused it at the capture instead).
	if (Session.Type == GAME_NORMAL) {
		BuildingTypeClass::Reread_Mission_Capture(Scen->ScenarioName);
	}

	RulesClass::Restore_Local_Presentation(Scen->ScenarioName);

	SideType const player_side = (Session.Type == GAME_NORMAL && Scen->SidebarSide != SIDE_NONE && (int)Scen->SidebarSide >= 0 && (int)Scen->SidebarSide < Sides.Count())
		? Scen->SidebarSide
		: ((PlayerPtr != NULL && PlayerPtr->Class != NULL)
			? PlayerPtr->Class->Side
			: (Scen->IsGDI ? SIDE_GDI : SIDE_NOD));
	char const * side_name = (player_side >= 0 && player_side < Sides.Count() && Sides[player_side] != NULL)
		? static_cast<char const *>(Sides[player_side]->IniName)
		: (Scen->IsGDI ? "GDI" : "Nod");
	UIControls.Apply_Side_Colors(side_name);

	Map.Flag_To_Redraw(GS_REDRAW_ALL);
	RenderInterp::Clear();
	Objective::Clear();

	return(true);
}

/***************************************************************************
 * Save_Game -- saves a game to disk                                       *
 *                                                                         *
 * Saving the Map:                                                         *
 *     DisplayClass::Save() invokes CellClass's Write() for every cell     *
 *     that needs to be saved.  A cell needs to be saved if it contains    *
 *     any special data at all, such as a TIcon, or an Occupier.           *
 *   The cell saves its own CellTrigger pointer, converted to a TARGET.    *
 *                                                                         *
 * Saving game objects:                                                    *
 *   - Any object stored in an ArrayOf class needs to be saved.  The ArrayOf*
 *     Save() routine invokes each object's Write() routine, if that       *
 *     object's IsActive is set.                                           *
 *                                                                         *
 * Saving the layers:                                                      *
 *   The Map's Layers (Ground, Air, etc) of things that are on the map,    *
 *     and the Logic's Layer of things to process both need to be saved.   *
 *     LayerClass::Save() writes the entire layer array to disk            *
 *                                                                         *
 * Saving the houses:                                                      *
 *   Each house needs to be saved, to record its Credits, Power, etc.      *
 *                                                                         *
 * Saving miscellaneous data:                                              *
 *   There are a lot of miscellaneous variables to save, such as the       *
 *     map's dimensions, the player's house, etc.                          *
 *                                                                         *
 * INPUT:                                                                  *
 *      id      numerical ID, for the file extension                       *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      true = OK, false = error                                           *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   12/28/1994 BR : Created.                                              *
 *   02/27/1996 JLB : Uses simpler game control value save operation.      *
 *=========================================================================*/
static bool Write_Game(char const * file_name, char const * descr, IStorage * memory)
{
	WCHAR name[MAX_PATH];

	if (!memory) Commander::Auto_Backup_Stop();
	DebugString("\nSAVING GAME [%s - %s]\n", file_name, descr);

	Swizzler.Assign_ID(&BlubCell, BlubCellID);

	if (!memory && MultiByteToWideChar(0,0, Saved_Game_Name(file_name).c_str(), -1, name, sizeof(name)/sizeof(WCHAR)) == 0) {
		DebugString("\t***** The name of the save cannot be used\n");
		return(false);
	}

	/*
	**	Open a temporary file beside the target so a crash or full disk never destroys the old save.
	*/
	std::wstring const tmp_name = memory ? std::wstring() : std::wstring(name) + L".tmp";
	DebugString("Creating DocFile\n");
	IStoragePtr storage(memory);
	if (!memory && FAILED(StgCreateDocfile(tmp_name.c_str(), STGM_CREATE|STGM_SHARE_EXCLUSIVE|STGM_READWRITE, 0, &storage))) {
		DebugString("\t***** FAILED!\n");
		return(false);
	}
	auto const fail_save = [&](void) {
		storage.Release();
		if (!memory) {
			DeleteFileW(tmp_name.c_str());
		}
		return(false);
	};


	/*
	**	Save the description, scenario #, and house
	**	(scenario # & house are saved separately from the actual Scenario &
	**	PlayerPtr globals for convenience; we can quickly find out which
	**	house & scenario this save-game file is for by reading these values.
	**	Also, PlayerPtr is stored in a coded form in Save_Misc_Values(),
	**	which may or may not be a HousesType number; so, saving 'house'
	**	here ensures we can always pull out the house for this file.)
	*/
	if (!Has_Active_Playthrough_Run()) {
		Begin_New_Playthrough_Run();
	}
	Scen->RunId = ActiveRunId;
	std::string const run_hex = RunIdentity::Format(Scen->RunId);

	SaveVersionInfo info;
	info.Set_Internal_Version(ExpectedGameVersion);
	info.Set_Run_ID(run_hex.c_str());
	info.Set_Scenario_Description(descr);
	info.Set_Version(1);
	info.Set_Player_House(PlayerPtr->Class->GivenName);
	info.Set_Campaign_Number(Scen->Campaign);
	info.Set_Scenario_Number(Scen->Scenario);
	info.Set_Executable_Name("SUN.EXE");
	info.Set_Game_Type(Session.Type);
	FILETIME FileTime;
	CoFileTimeNow(&FileTime);
	info.Set_Last_Time(FileTime);
	info.Set_Start_Time(FileTime);
	info.Set_Play_Time(FileTime);

	/*
	**	Save the save-game version, for loading verification
	*/
	DebugString("Saving version information\n");
	if (FAILED(info.Save(storage))) {
		DebugString("\t***** FAILED!\n");
		return(fail_save());
	}

	DebugString("Creating content stream\n");
	IStreamPtr content;
	if (FAILED(storage->CreateStream(L"CONTENTS", STGM_CREATE|STGM_SHARE_EXCLUSIVE|STGM_READWRITE, 0, 0, &content))) {
		DebugString("\t***** FAILED!\n");
		return(fail_save());
	}

	DebugString("Linking content stream to compressor\n");
	ILinkStreamPtr link;
	if (FAILED(link.CreateInstance(CLSID_CompressStream, NULL, CLSCTX_INPROC_SERVER)) || FAILED(link->Link_Stream(content))) {
		DebugString("\t***** FAILED!\n");
		content.Release();
		return(fail_save());
	}
	IStreamPtr stream(link);

	/*
	**	Dump the save game data to the file. The data is compressed
	**	and then encrypted. The message digest is calculated in the
	**	process by using the data just as it is written to disk.
	*/
	DebugString("Calling Put_All()\n");
	bool res = Put_All(stream,0);

	DebugString("Unlinking content stream from compressor\n");
	if (FAILED(link->Unlink_Stream(NULL))) {
		DebugString("\t***** FAILED!\n");
		stream.Release();
		link.Release();
		content.Release();
		return(fail_save());
	}

	DebugString("Releasing content stream\n");
	stream.Release();
	link.Release();
	content.Release();

	if (!res) {
		return(fail_save());
	}

	/*
	**	The session seed the weather director hashes its schedule from, then the scenario's
	**	[Weather] options. Dust storms cut sight, so the schedule is simulation input and must
	**	continue unchanged after a load. It has a stream of its own: older builds read only the
	**	seed, and saves without it load as before.
	*/
	{
		IStreamPtr weather;
		int seed = Seed;
		ULONG written = 0;
		bool const ok = SUCCEEDED(storage->CreateStream(L"WEATHERSEED", STGM_CREATE|STGM_SHARE_EXCLUSIVE|STGM_READWRITE, 0, 0, &weather))
			&& SUCCEEDED(weather->Write(&seed, sizeof(seed), &written)) && written == sizeof(seed)
			&& IonStormClass::Weather_Config_Write(weather);
		weather = nullptr;
		if (!ok) {
			DebugString("	***** FAILED to write the weather seed stream\n");
			return(fail_save());
		}
	}

	/*
	**	The team beacons standing in the match (beacon.h). They are shared state every machine
	**	holds alike, and like the weather seed they have a stream of their own: older builds
	**	ignore it, and saves without it load with no beacons.
	*/
	{
		IStreamPtr beacons;
		bool const ok = SUCCEEDED(storage->CreateStream(L"BEACONS", STGM_CREATE|STGM_SHARE_EXCLUSIVE|STGM_READWRITE, 0, 0, &beacons))
			&& Beacon_Save(beacons);
		beacons = nullptr;
		if (!ok) {
			DebugString("	***** FAILED to write the beacons stream\n");
			return(fail_save());
		}
	}

	{
		IStreamPtr flares;
		bool const ok = SUCCEEDED(storage->CreateStream(L"FLARES", STGM_CREATE|STGM_SHARE_EXCLUSIVE|STGM_READWRITE, 0, 0, &flares))
			&& Flare::Save(flares);
		flares = nullptr;
		if (!ok) {
			DebugString("\t***** FAILED to write the flares stream\n");
			return(fail_save());
		}
	}

	// The computer houses' memory (aimemory.h), in a stream of its own like the beacons; read only from this stamp on.
	{
		IStreamPtr ai;
		bool const ok = SUCCEEDED(storage->CreateStream(L"AIMEMORY", STGM_CREATE|STGM_SHARE_EXCLUSIVE|STGM_READWRITE, 0, 0, &ai))
			&& AIMemory::Save(ai);
		ai = nullptr;
		if (!ok) {
			DebugString("\t***** FAILED to write the computer memory stream\n");
			return(fail_save());
		}
	}

	// The match's cheats and whether it is unrated (cheats.h), in a stream of their own like the beacons.
	{
		IStreamPtr cheats;
		bool const written = SUCCEEDED(storage->CreateStream(L"CHEATS", STGM_CREATE|STGM_SHARE_EXCLUSIVE|STGM_READWRITE, 0, 0, &cheats))
			&& Cheats::Save(cheats);
		cheats = nullptr;

		// Without the stream the file would load as a rated match, so an unrated match keeps no such save.
		if (!written) {
			DebugString("\t***** FAILED to write the cheats stream!\n");
			return(fail_save());
		}
	}

	// Mark saves made during a World Domination Tour battle so load menus can separate and badge them.
	if (Session.IsWDT) {
		IStreamPtr wdt;
		ULONG written_bytes = 0;
		WdtStreamMeta meta = {1u, -1, 0, 0};
		int territory = -1, cycle = 0, side = 0;
		WDT_Active_Battle_Meta(territory, cycle, side);
		meta.Territory = territory;
		meta.Cycle = cycle;
		meta.Side = side;
		bool const ok = SUCCEEDED(storage->CreateStream(L"WDT", STGM_CREATE|STGM_SHARE_EXCLUSIVE|STGM_READWRITE, 0, 0, &wdt))
			&& SUCCEEDED(wdt->Write(&meta, sizeof(meta), &written_bytes)) && written_bytes == sizeof(meta);
		wdt = nullptr;
		if (!ok) {
			DebugString("\t***** FAILED to write the WDT metadata stream\n");
			return(fail_save());
		}
	}

	// The save browser reads these optional numbers without loading any simulation objects.
	SaveHighlights::Record highlights;
	if (res && !memory && SaveHighlights::Capture(highlights)) {
		IStreamPtr stats;
		ULONG written = 0;
		if (FAILED(storage->CreateStream(L"HIGHLIGHTS", STGM_CREATE|STGM_SHARE_EXCLUSIVE|STGM_READWRITE, 0, 0, &stats))
			|| FAILED(stats->Write(&highlights, sizeof(highlights), &written)) || written != sizeof(highlights)) {
			DebugString("\tCould not store the save preview highlights\n");
		}
	}

	DebugString("Closing DocFile\n");
	if (FAILED(storage->Commit(0))) {
		DebugString("\t***** FAILED!\n");
		return(fail_save());
	}
	storage.Release();

	if (!memory && !MoveFileExW(tmp_name.c_str(), name, MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)) {
		DebugString("\t***** FAILED to move temporary save into place!\n");
		DeleteFileW(tmp_name.c_str());
		return(false);
	}

	DebugString("SAVING GAME [%s - %s] - Complete\n\n", file_name, descr);

	if (!memory) {
		// A picture of the battlefield for the save list. It is not part of the save, so
		// failing to write one never fails the save.
		Save_Thumbnail_Write(file_name);
		SaveManager.Autosave.Schedule(Frame);
	}

	return(true);
}


/// <summary>
/// Takes the retired GDI and Nod excavators out of a save made before 0x000232: their types can no
/// longer be built, and each one on the map leaves without a kill or a loss being recorded.
/// </summary>
/// <remarks>Their models are no longer shipped. Every client loads the same save, so the result is
/// the same for all of them.</remarks>
static void Retire_Excavators(void)
{
	bool retired = false;
	for (int index = 0; index < UnitTypes.Count(); index++) {
		UnitTypeClass * type = UnitTypes[index];
		if (stricmp(type->Name(), "GEXC") != 0 && stricmp(type->Name(), "NEXC") != 0) {
			continue;
		}
		type->Level = -1;
		retired = true;
		for (int unit_index = 0; unit_index < Units.Count(); unit_index++) {
			UnitClass * unit = Units[unit_index];
			if (unit->Class == type && unit->IsActive && !unit->IsInLimbo) {
				unit->Stun();
				unit->Delete_Me();
			}
		}
	}
	// The sidebar a save carries may still offer one.
	for (int house = 0; retired && house < Houses.Count(); house++) {
		Houses[house]->IsRecalcNeeded = true;
	}
}


/***************************************************************************
 * Load_Game -- loads a saved game                                         *
 *                                                                         *
 * This routine loads the data in the same way it was saved out.           *
 *                                                                         *
 * Loading the Map:                                                        *
 *   - DisplayClass::Load() invokes CellClass's Load() for every cell      *
 *     that was saved.                                                     *
 * - The cell loads its own CellTrigger pointer.                           *
 *                                                                         *
 * Loading game objects:                                                   *
 * - IHeap's Load() routine loads the # of objects stored, and loads       *
 *   each object.                                                          *
 * - Triggers: Add themselves to the HouseTriggers if they're associated   *
 *   with a house                                                          *
 *                                                                         *
 * Loading the layers:                                                     *
 *     LayerClass::Load() reads the entire layer array to disk             *
 *                                                                         *
 * Loading the houses:                                                     *
 *   Each house is loaded in its entirety.                                 *
 *                                                                         *
 * Loading miscellaneous data:                                             *
 *   There are a lot of miscellaneous variables to load, such as the       *
 *     map's dimensions, the player's house, etc.                          *
 *                                                                         *
 * INPUT:                                                                  *
 *      id         numerical ID, for the file extension                    *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      true = OK, false = error                                           *
 *                                                                         *
 * WARNINGS:                                                               *
 *      If this routine returns false and PlayerPtr is not NULL, the file  *
 *      was refused before the running game was touched. With PlayerPtr    *
 *      NULL that game is gone, and the match has to end.                  *
 *                                                                         *
 * HISTORY:                                                                *
 *   12/28/1994 BR : Created.                                              *
 *   1/20/97  V.Grippi Added expansion CD check                            *
 *=========================================================================*/
static bool Read_Game(char const * file_name, IStorage * memory)
{
	WCHAR name[MAX_PATH];

	if (!memory) Commander::Auto_Backup_Stop();
	DebugString("\nLOADING GAME [%s]\n", file_name);

	/*
	**	Read & discard the save-game's header info
	*/
	SaveVersionInfo info;
	if (memory ? FAILED(info.Load(memory)) : !Get_Savefile_Info(file_name, &info)) {
		return(false);
	}

	/*
	 * The load dialog screens the saves it lists, but a network save reaches this routine
	 * without passing through it, so the stamp is checked here as well.
	 */
	if (!Is_Compatible_Save_Version(info.Get_Internal_Version())) {
		return(false);
	}

	RunIdentity::Id parsed_run_id{};
	RunIdentity::Decision const run_decision = Evaluate_Save_Run(info, false, parsed_run_id);
	if (!RunIdentity::Is_Allowed(run_decision)) {
		DebugString("Load_Game: refusing %s due to playthrough run identity mismatch\n", file_name);
		return(false);
	}
	RunIdentity::Id const previous_run_id = ActiveRunId;

	LoadedSaveVersion = info.Get_Internal_Version();

	if (info.Get_Game_Type() < GAME_NORMAL || info.Get_Game_Type() > GAME_WDT) {
		return(false);
	}

	/*
	**	Open the file
	*/
	IStoragePtr storage(memory);
	if (!memory) {
		// Structured storage goes straight to Windows, so the saved game is named in full first.
		if (MultiByteToWideChar(0,0,Saved_Game_Name(file_name).c_str(), -1, name, (sizeof(name)/sizeof(WCHAR))) == 0) {
			return(false);
		}
		if (FAILED(StgOpenStorage(name, 0, STGM_SHARE_DENY_WRITE, 0, 0, &storage))) {
			return(false);
		}
	}

	IStreamPtr content;
	if (FAILED(storage->OpenStream(L"CONTENTS", 0, STGM_SHARE_EXCLUSIVE, 0, &content))) {
		return(false);
	}

	ILinkStreamPtr link;
	if (FAILED(link.CreateInstance(CLSID_CompressStream, NULL, CLSCTX_INPROC_SERVER)) || FAILED(link->Link_Stream(content))) {
		return(false);
	}
	IStreamPtr stream(link);

	// Up to here a refusal leaves the running game as it is; what follows replaces it.
	Session.Type = (GameType)info.Get_Game_Type();
	if (Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) {
		OutList.clear();
		DoList.clear();
	}
	Swizzler.Discard();

	bool res = Get_All(stream, false);

	link->Unlink_Stream(NULL);

	if (!res) {
		// Get_All clears the world before loading. Never resume a partially restored encounter.
		if (memory) PlayerPtr = nullptr;
		return(false);
	}

	/*
	**	Put back the session seed the weather schedule was drawn from and the [Weather] options
	**	(see Save_Game), before Post_Load_Game restores the weather director. A save without the
	**	seed keeps this session's; one without the options reads them from the scenario file.
	*/
	{
		IStreamPtr weather;
		IonStormClass::Weather_Config_Read(NULL);
		if (SUCCEEDED(storage->OpenStream(L"WEATHERSEED", 0, STGM_SHARE_EXCLUSIVE, 0, &weather))) {
			int seed = 0;
			ULONG got = 0;
			if (SUCCEEDED(weather->Read(&seed, sizeof(seed), &got)) && got == sizeof(seed)) {
				Seed = seed;
				IonStormClass::Weather_Config_Read(weather);
			}
		}
	}

	/*
	**	Put back the team beacons (see Save_Game). The scenario clear at the start of the load
	**	removed any that were standing, so a save without the stream has none.
	*/
	{
		IStreamPtr beacons;
		if (SUCCEEDED(storage->OpenStream(L"BEACONS", 0, STGM_SHARE_EXCLUSIVE, 0, &beacons))) {
			Beacon_Load(beacons);
		}
	}

	{
		IStreamPtr flares;
		if (SUCCEEDED(storage->OpenStream(L"FLARES", 0, STGM_SHARE_EXCLUSIVE, 0, &flares))) {
			Flare::Load(flares);
		}
	}

	Swizzle_Here_I_Am(BlubCellID, &BlubCell);
	if (!Swizzler.Resolve()) {
		DebugString("\t***** FAILED! (pointers left unresolved)\n");
		PlayerPtr = NULL;	// Tells the callers that the running game is gone.
		return(false);
	}
	if (PlayerPtr == NULL) {
		DebugString("\t***** FAILED! (the save names no player)\n");
		return(false);
	}

	int removed_layer_nulls = 0;
	for (int layer = LAYER_FIRST; layer < LAYER_COUNT; layer++) {
		removed_layer_nulls += Map.Layer[layer].Remove_Nulls();
	}
	if (removed_layer_nulls > 0) {
		SimCache::On_Layers_Invalidated();
	}

	// The computer houses' memory, once every object is in place. An older save keeps the memory empty, as Clear_Scenario
	// left it, and a campaign mission gets back what its computers have seen. A computer of an older skirmish save takes
	// the seat it would be made with now (plan stage 1: an old save loads with an empty search, which starts at the next
	// pass); the rest stay classic.
	if (LoadedSaveVersion < SaveFormat_AIMemory) {
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (house != NULL) {
				bool const computer = !house->Is_Human_Player() && !house->IsObserver && !house->Class->IsMultiplayPassive && !Horde::Is_Horde(house);
				house->AISeat = AISeat::Old_Save_Seat(AIFix::Active(), Session.Type == GAME_NORMAL, computer);
			}
		}
	}
	if (LoadedSaveVersion >= SaveFormat_AIMemory) {
		IStreamPtr ai;
		if (FAILED(storage->OpenStream(L"AIMEMORY", 0, STGM_SHARE_EXCLUSIVE, 0, &ai)) || !AIMemory::Load(ai)) {
			DebugString("\tThe computer memory stream is missing or cut short\n");
		}
	}

	// The save's cheats, once PlayerPtr is resolved; a save without the stream has none and is rated.
	{
		IStreamPtr cheats;
		storage->OpenStream(L"CHEATS", 0, STGM_SHARE_EXCLUSIVE, 0, &cheats);
		Cheats::Load(cheats);
	}

	/*
	**	Fixup any expediency data that can be inferred from the physical
	**	data loaded.
	*/
	BadlandsFlood::Restore(LoadedFlood);
	Post_Load_Game();
	if (Session.Type == GAME_NORMAL || Session.IsWDT) {
		Options.GameSpeed = Options_Own_Game_Speed();
	} else {
		Options.GameSpeed = Session.Options.GameSpeed;
	}
	if (LoadedSaveVersion < SaveFormat_PaveLevel) {
		Retire_Excavators();
	}
	Shell_Score_Match_Loaded();
	Achievements_Match_Loaded();
	WDT_Challenge_Match_Loaded();

	// The next mission of a resumed campaign is played at the pair the save carries.
	Session.CampaignDifficulty = Scen->Difficulty;
	Session.CampaignCDifficulty = Scen->CDifficulty;

	Map.Init_IO();
	Map.Activate(1);
	Map.Reposition_Sidebar();
	TiberiumClass::Init_Tiberium_Growth_System();
	TiberiumClass::Init_Tiberium_Spread_System();
	Map.Complete_Radar_Refresh();
	ScenarioActive = true;
	TacticalActive = true;
	Sync_Recorder_Arm();
	Sync_Report_Reset();
	if (!memory) SaveManager.Autosave.Schedule(Frame);
	if (!memory && !SaveManager.Quick_Load_In_Progress()) {
		SaveManager.Quick_Save_Begin_Match();
	}
	RunIdentity::Id const next_run_id = RunIdentity::Next_Run_Id(previous_run_id, run_decision, parsed_run_id, Generate_Fresh_Run_Id());
	ActiveRunId = next_run_id;
	Scen->RunId = next_run_id;
	if (GpuTerrain_World_View_Active() && GpuMesh_Available()) {
		Building3D::Preload_Scenario();
		Vehicle3D::Preload_Scenario();
		Infantry3D::Preload_Scenario();
		Creature3D::Preload_Scenario();
		Sign3D::Preload_Scenario();
		Tiberium3D::Preload_Scenario();
		TreeMesh::Preload_Scenario();
		Bridge3D::Preload_Scenario();
		LowBridge3D::Preload_Scenario();
		NarrowBridge3D::Preload_Scenario();
		Tunnel3D::Preload_Scenario();
		// Alone the map opens when its models are in, so none stands as a voxel or a sprite at first; other players are not kept waiting.
		GpuMesh_Preload_Flush((Session.Type == GAME_NORMAL || Session.Type == GAME_SKIRMISH) ? 10000 : 2500);
		PsoAhead::Finish(3000);
		HdPictures::Read_Structures();
		GpuSprite_Match_Begins();
		Tactical_Match_Begins();
		Video_Match_Begins();
	}

	if (!memory) SaveManager.Restore_Thumbnail(file_name);
	DebugString("LOADING GAME [%s] - Complete\n\n", file_name);
	return(true);
}


bool Save_Game(char const * file_name, char const * descr)
{
	return !LivePlay::Active() && Write_Game(file_name, descr, nullptr);
}


bool Load_Game(char const * file_name)
{
	return !LivePlay::Active() && Read_Game(file_name, nullptr);
}


namespace {
// One moment of a battle in the map editor (liveplay.h): an ordinary save held in memory, and beside it what such a save leaves out.
struct KeptBattle {
	IStoragePtr Storage;
	std::optional<Random2Class> Random;
	int UniqueID = 0;
	LivePlay::FieldSnapshot Fields;
	LivePlay::DetailSnapshot Details;
	std::deque<EventClass> Orders;		// Given while time was held, and not carried out yet.
};

KeptBattle KeptBattles[2];
}


bool LivePlay::Save_Bookmark(Point point)
{
	if (!Active()) return false;		// A mark can be set while the battle runs, too.
	ILockBytes * bytes = nullptr;
	if (FAILED(CreateILockBytesOnHGlobal(nullptr, TRUE, &bytes))) return false;
	IStoragePtr candidate;
	HRESULT const created = StgCreateDocfileOnILockBytes(bytes,
		STGM_CREATE | STGM_SHARE_EXCLUSIVE | STGM_READWRITE, 0, &candidate);
	bytes->Release();
	if (FAILED(created)) return false;

	// A load works some of the map out afresh where a battle only mends it around each change, or every few ticks: the
	// crossings of a flood, the regions the route search goes by, whose order decides between equal routes, the leaps from
	// cliffs, and the light of the lamps, by which shots at night are aimed. So the battle at hand goes on with the same ones
	// as the kept one.
	BadlandsFlood::Restore(BadlandsFlood::Snapshot());
	Map.Reset_All_Subzones();
	Map.Cliff_Leap_Reset();
	Map.Cliff_Leap_Link_Count();
	IonStormClass::Weather_AI(true);
	LightSourceClass::Relight_Map();

	FieldSnapshot fields;
	if (!fields.Capture()) return false;
	auto const random = Scen->RandomNumber;
	int const unique_id = Scen->UniqueID;
	bool const saved = Write_Game("Live Play", "Encounter", candidate);
	Scen->RandomNumber = random;
	if (!saved) return false;
	KeptBattle & kept = KeptBattles[int(point)];
	kept.Fields = std::move(fields);
	kept.Random = random;
	kept.UniqueID = unique_id;
	kept.Details.Capture();
	kept.Orders = OutList;
	kept.Storage = candidate;
	return true;
}


bool LivePlay::Load_Bookmark(Point point)
{
	KeptBattle const & kept = KeptBattles[int(point)];
	if (!Editing() || !kept.Storage || !kept.Random) return false;
	// As for a saved game (LoadOptionsClass::Load_File), nothing may use the battle while it is being replaced.
	bool const scenario_was_active = ScenarioActive;
	bool const tactical_was_active = TacticalActive;
	ScenarioActive = false;
	TacticalActive = false;
	if (!Read_Game("Live Play", kept.Storage)) {
		if (PlayerPtr) {	// Refused before the battle in play was cleared.
			ScenarioActive = scenario_was_active;
			TacticalActive = tactical_was_active;
		}
		return false;
	}
	// Scenario initialization and resource queues both draw numbers while rebuilding a loaded map.
	Scen->RandomNumber = *kept.Random;
	// Map and object constructors allocate temporary IDs before reading back saved IDs.
	// Keep any objects the loader actually added above the kept battle's original high water line.
	Scen->UniqueID = kept.UniqueID;
	for (int i = 0; i < Objects.Count(); ++i) {
		Scen->UniqueID = std::max(Scen->UniqueID, Objects[i]->Fetch_ID());
	}
	if (!kept.Fields.Restore()) {
		DebugString("LivePlay: restored map did not match the kept resource queues\n");
		PlayerPtr = nullptr;
		return false;
	}
	kept.Details.Restore();
	Map.Cliff_Leap_Reset();
	Map.Cliff_Leap_Link_Count();		// At once, as for the mark: a bridge can fall before anyone asks for them.
	// Orders given since then must never reach the armies brought back; those given before it stand again.
	OutList = kept.Orders;
	DoList.clear();
	return true;
}


void LivePlay::Discard_Bookmarks()
{
	for (KeptBattle & kept : KeptBattles) kept = {};
}


/***************************************************************************
 * Save_Misc_Values -- saves miscellaneous variables                       *
 *                                                                         *
 * INPUT:                                                                  *
 *      file      file to use for writing                                  *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      true = success, false = failure                                    *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   12/29/1994 BR : Created.                                              *
 *   03/12/1996 JLB : Simplified.                                          *
 *=========================================================================*/
static void Serialize_Misc_Values(SaveStreamClass & stream)
{
	stream.Serialize(GasSystem);
	stream.Serialize(PlayerPtr);
	stream.Serialize(Frame);
	stream.Serialize(CurrentObject);
	stream.Serialize(Ground);

	IonStormClass::Serialize(stream);
	std::uint32_t flood = stream.Is_Loading() ? 0u : BadlandsFlood::Snapshot();
	if (stream.Version() >= SaveFormat_BadlandsFlood) {
		stream.Serialize(flood);
	}
	if (stream.Is_Loading()) {
		LoadedFlood = flood;
	}
	if (stream.Version() >= SaveFormat_TurnsPostsPads) {
		GasVents::Serialize(stream);
	}

	stream.Serialize(LogicTags);
	stream.Serialize(MapTags);
	if (stream.Version() >= SaveFormat_SurvivorSupers) {
		stream.Serialize(CrateShares);
		stream.Serialize(CrateAnims);
		stream.Serialize(CrateData);
	} else {
		int const old_count = CRATE_ION_CANNON;
		stream.Serialize_Bytes(CrateShares, int(sizeof(CrateShares[0]) * old_count));
		stream.Serialize_Bytes(CrateAnims, int(sizeof(CrateAnims[0]) * old_count));
		stream.Serialize_Bytes(CrateData, int(sizeof(CrateData[0]) * old_count));
		// Whatever the last match left in memory differs between machines.
		for (int crate = old_count; crate < CRATE_COUNT; crate++) {
			CrateShares[crate] = 0;
			CrateAnims[crate] = ANIM_NONE;
			CrateData[crate] = 0;
		}
	}
	if (stream.Is_Loading()) {
		for (AnimType & anim : CrateAnims) {
			if (anim < ANIM_NONE || anim >= AnimTypes.Count()) {
				anim = ANIM_NONE;
			}
		}
	}
	stream.Serialize(MissionControl);
	if (stream.Version() >= 0x000200) {
		stream.Serialize(Session.ObiWan);
		stream.Serialize(Session.AIOnly);
	}

	/*
	 * Speech is reached through a pair of accessors rather than a variable of its own,
	 * so it travels through a local either way.
	 */
	int state = Get_Speech_State();
	stream.Serialize(state);
	if (stream.Is_Loading()) {
		Set_Speech_State(state != 0);
	}

	// The ring positions travel with every save, so a load continues where the save left off.
	if (stream.Version() >= 0x000200) {
		int campaign_slot = SaveManager.Autosave.Campaign_Slot();
		int skirmish_slot = SaveManager.Autosave.Skirmish_Slot();
		stream.Serialize(campaign_slot);
		stream.Serialize(skirmish_slot);
		if (stream.Is_Loading()) {
			SaveManager.Autosave.Seed_Slots(campaign_slot, skirmish_slot);
		}
	}

	GameModes::Serialize(stream);
	HouseClass::Serialize_Match_Decided_Frame(stream);

	if (stream.Version() >= SaveFormat_BuildPlans) {
		BuildPlan::Serialize(stream);
	} else if (stream.Is_Loading()) {
		BuildPlan::Clear();
	}
	if (stream.Is_Loading()) {
		PavePlan::Clear();	// A pavement drag is interface state and is not saved (paveplan.h).
		BuildLevelPlan::Clear();	// A carried building's levelling preview is interface state (buildlevelplan.h).
		WallRise::Clear();	// Sections rising when the game was saved load standing (wallrise.h).
		CollapseFX::Clear();	// Structures collapsing when the game was saved are not saved (collapsefx.h).
		InfantryPhysicsFX::Clear();	// Flung/crushed infantry ragdolls are render-only.
		PlantFall::Clear();	// So are plants drawn falling (plantfall.h).
		StructFX::Clear();	// Upgrades settling when the game was saved load in place (structfx.h).
		LeapFX::Clear();	// Cliff leaps drawn in progress (leapfx.h).
		AmphibFX::Clear();	// Amphibious shoreline transitions and splashes (amphibfx.h).
		HitSparks::Clear();	// Impact sparks in flight are not saved (hitsparks.h).
		RollerFX::Clear();	// Turning drums and their sparks are not saved (rollerfx.h).
		ShaderFX::Crate_Clear();	// Crate appear/disappear/capture visual state is render-only.
		ShaderFX::Contrail_Clear();	// Contrails are not saved.
		ShaderFX::Burrow_Clear();	// Underground soil ridges, furrows, and sensor outlines are render-only.
		GpuBirds::Clear();
		GpuCrowds::Clear();	// Render-only urban crowds are not saved.
		SpriteFx_Crate_Clear();
	}

	if (stream.Version() >= SaveFormat_CommandCounts) {
		CommandStats::Serialize(stream);
	} else if (stream.Is_Loading()) {
		CommandStats::Clear();
	}

	if (stream.Version() >= SaveFormat_Wave2000) {
		TutorialText.Serialize(stream);
		TrigSound::Serialize(stream);
	} else if (stream.Is_Loading()) {
		TutorialText.Clear_Overrides();
		TrigSound::Clear();
	}
	if (stream.Version() >= SaveFormat_RocketSpawnerAndReveal) {
		KamikazeTracker::Serialize(stream);
	} else if (stream.Is_Loading()) {
		KamikazeTracker::Clear();
	}
	if (stream.Is_Loading()) {
		TemplatedText::Clear();
	}
	Habitat::Serialize(stream);
	Wildlife::Serialize(stream);
	RailTraffic::Serialize(stream);
	SimCrowd::Serialize(stream);
	RoadTraffic::Serialize(stream);
}


int Save_Misc_Values(IStream * stream)
{
	SaveStreamClass savestream(stream, SaveStreamClass::MODE_SAVE);
	Serialize_Misc_Values(savestream);
	return(savestream.Result());
}


/***********************************************************************************************
 * Load_Misc_Values -- Loads miscellaneous variables.                                          *
 *                                                                                             *
 * INPUT:   file  -- The file to load the misc values from.                                    *
 *                                                                                             *
 * OUTPUT:  Was the misc load process successful?                                              *
 *                                                                                             *
 * WARNINGS:   none                                                                            *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   06/24/1995 BRR : Created.                                                                 *
 *   03/12/1996 JLB : Simplified.                                                              *
 *=============================================================================================*/
int Load_Misc_Values(IStream * stream)
{
	SaveStreamClass savestream(stream, SaveStreamClass::MODE_LOAD);
	savestream.Set_Context("Load_Misc_Values");
	Serialize_Misc_Values(savestream);
	return(savestream.Result());
}


/***************************************************************************
 * Get_Savefile_Info -- gets description, scenario #, house                *
 *                                                                         *
 * INPUT:                                                                  *
 *      id         numerical ID, for the file extension                    *
 *      buf      buffer to store description in                            *
 *      scenp      ptr to variable to hold scenario                        *
 *      housep   ptr to variable to hold house                             *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      true = OK, false = error (save-game file invalid)                  *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   01/12/1995 BR : Created.                                              *
 *=========================================================================*/
bool Get_Savefile_Info(char const * name, SaveVersionInfo * info)
{
	IStoragePtr storage;
	WCHAR wname[MAX_PATH];

	// Structured storage goes straight to Windows, so the saved game is named in full first.
	if (MultiByteToWideChar(0, 0, Saved_Game_Name(name).c_str(), -1, wname, sizeof(wname) / sizeof(WCHAR)) == 0) {
		return(false);
	}

	HRESULT result = StgOpenStorage(wname, NULL, STGM_READ|STGM_SHARE_DENY_WRITE, NULL, 0, &storage);
	if (FAILED(result)) {
		return(false);
	}

	result = info->Load(storage);
	if (FAILED(result)) {
		return(false);
	}

	return(true);
}


std::vector<std::string> Save_Highlights(FileEntryClass const & entry)
{
	SaveHighlights::Record record;
	if (!entry.Valid) {
		if (!SaveHighlights::Capture(record)) return {};
		return(SaveHighlights::Lines(record));
	}

	WCHAR name[MAX_PATH];
	IStoragePtr storage;
	if (!MultiByteToWideChar(CP_ACP, 0, Saved_Game_Name(entry.Filename).c_str(), -1, name, MAX_PATH)
		|| FAILED(StgOpenStorage(name, nullptr, STGM_READ|STGM_SHARE_DENY_WRITE, nullptr, 0, &storage))) {
		return {};
	}

	IStreamPtr stats;
	ULONG count = 0;
	if (SUCCEEDED(storage->OpenStream(L"HIGHLIGHTS", 0, STGM_SHARE_EXCLUSIVE, 0, &stats))
		&& SUCCEEDED(stats->Read(&record, sizeof(record), &count)) && count == sizeof(record)) {
		auto lines = SaveHighlights::Lines(record);
		if (!lines.empty()) return(lines);
	}

	// Older saves wrote the save date into all three time fields, including PlayTime.
	if (entry.IsWDT) {
		IStreamPtr wdt;
		WdtStreamMeta meta{};
		if (SUCCEEDED(storage->OpenStream(L"WDT", 0, STGM_SHARE_EXCLUSIVE, 0, &wdt))
			&& SUCCEEDED(wdt->Read(&meta, sizeof(meta), &count)) && count == sizeof(meta) && meta.Version == 1 && meta.Cycle > 0) {
			return {"Cycle " + std::to_string(meta.Cycle)};
		}
	}
	return {};
}


bool Savefile_Is_Unrated(char const * name)
{
	IStoragePtr storage;
	WCHAR wname[MAX_PATH];

	if (MultiByteToWideChar(0, 0, Saved_Game_Name(name).c_str(), -1, wname, sizeof(wname) / sizeof(WCHAR)) == 0) {
		return(false);
	}
	if (FAILED(StgOpenStorage(wname, NULL, STGM_READ|STGM_SHARE_DENY_WRITE, NULL, 0, &storage))) {
		return(false);
	}

	IStreamPtr cheats;
	if (FAILED(storage->OpenStream(L"CHEATS", 0, STGM_SHARE_EXCLUSIVE, 0, &cheats))) {
		return(false);
	}
	return(Cheats::Save_Is_Unrated(cheats));
}


bool Savefile_Is_WDT(char const * name)
{
	IStoragePtr storage;
	WCHAR wname[MAX_PATH];

	if (MultiByteToWideChar(0, 0, Saved_Game_Name(name).c_str(), -1, wname, sizeof(wname) / sizeof(WCHAR)) == 0) {
		return(false);
	}
	if (FAILED(StgOpenStorage(wname, NULL, STGM_READ|STGM_SHARE_DENY_WRITE, NULL, 0, &storage))) {
		return(false);
	}

	IStreamPtr wdt;
	return(SUCCEEDED(storage->OpenStream(L"WDT", 0, STGM_SHARE_EXCLUSIVE, 0, &wdt)));
}


/// <summary>
/// Gives each seated player the restored house carrying its name, so the connections formed
/// afterwards reach the right houses.
/// </summary>
/// <returns>bool; Do the seats and the saved houses agree?</returns>
bool Reconcile_Players(void)
{
	if (Session.Players.Count() == 0) {
		return(true);
	}

	for (int i = 0; i < Session.Players.Count(); i++) {
		HouseClass * found = NULL;

		for (int house = 0; house < Houses.Count(); house++) {
			if (Houses[house]->IsHuman && stricmp(Session.Players[i]->Name, Houses[house]->IniName) == 0) {
				found = Houses[house];
				break;
			}
		}

		if (found == NULL || found->IsObserver != Session.Players[i]->Player.IsObserver) {
			return(false);
		}

		Session.Players[i]->Player.ID = found->HeapID;
	}

	// The first seat is this machine, and PlayerPtr the house that wrote the save.
	if (Houses[Session.Players[0]->Player.ID] != PlayerPtr) {
		return(false);
	}

	for (int house = 0; house < Houses.Count(); house++) {
		HouseClass * housep = Houses[house];
		if (!housep->IsHuman) {
			continue;
		}

		bool seated = false;
		for (int i = 0; i < Session.Players.Count(); i++) {
			if (Session.Players[i]->Player.ID == housep->HeapID) {
				seated = true;
				break;
			}
		}

		// A player who did not return leaves their house fighting on under the computer. An
		// observer's house has nothing to hand over.
		if (!seated && !housep->IsObserver) {
			housep->IsHuman = false;
			housep->IsStarted = true;
			housep->IQ = Rule->MaxIQ;
			housep->AISeat = AIFix::Initial_Seat(AISeat::FORCE_NONE);
		}
	}

	return(true);
}


/***************************************************************************
 * MPlayer_Save_Message -- pops up a "saving..." message                   *
 *                                                                         *
 * INPUT:                                                                  *
 *      none.                                                              *
 *                                                                         *
 * OUTPUT:                                                                 *
 *      none.                                                              *
 *                                                                         *
 * WARNINGS:                                                               *
 *      none.                                                              *
 *                                                                         *
 * HISTORY:                                                                *
 *   10/30/1995 BRR : Created.                                             *
 *=========================================================================*/
void MPlayer_Save_Message(void)
{
	//char *txt = Text_String(
}
