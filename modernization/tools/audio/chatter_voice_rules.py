r"""Faction, role and attack-order rules for the unit voices (user guidance of 2026-11-20).

  py -I chatter_voice_rules.py          rewrite mapping.csv and CHATTER.draft.ini with the rules below
  py -I chatter_voice_rules.py --check  report what would change, write nothing

build_chatter.py calls apply() before it builds, so a rebuild always carries these rules, also after
cnc3_chatter_select.py has rewritten its own rows and profiles. Running it twice changes nothing more.

What it does, in order:
  1. Puts back the rows an earlier run retired (retired_rows.csv) and drops the rows an earlier run added
     (flag "voice-rules"), so every run starts from the same mapping.
  2. Adds rows: lines a voice set already ships, also filed under another event (ALSO), and lines from the
     Renegade catalogue that no set used yet (NEW). Every added row carries the flag "voice-rules".
  3. Replaces [Profiles] and every profile section of the draft with PROFILES: faction-locked unit lists
     (@GDI / @Nod) and voice sets that fit the unit's role.
  4. Moves the rows of every voice set that no profile, conversation or bombing run uses any more to
     retired_rows.csv, and leaves those sets out of the draft, so the build ships no orphan files.
  5. Regenerates each voice set's event lines in the draft from the mapping rows.
Design and the audit behind it: modernization/docs/unit_voices.md.
"""
import argparse
import csv
import glob
import os
import re
from collections import OrderedDict

ROOT = r"C:\Westwood\SUN"
CH = os.path.join(ROOT, r"modernization\audio_library\renegade\chatter")
MAPPING = os.path.join(CH, "mapping.csv")
DRAFT = os.path.join(CH, "CHATTER.draft.ini")
RETIRED = os.path.join(CH, "retired_rows.csv")
FLAG = "voice-rules"
WHY = "voice rules 2026-11-20: "

# Profile classes for build_chatter.py's levelling (row_class reads unit_or_pool).
VEHICLE_PROFILES = {"GDI_LightArmor", "Nod_Repair"}

C_ATTACK = "Attack"
# --------------------------------------------------------------------------------------------- profiles
# units: rules IDs, with the owner side where the type is shared. A faction's voices only speak for that
# faction. A type only one faction owns (Owner= in rules.ini) is locked by the type itself: a Nod type is
# listed without a side and carries Nod voices only; a GDI type is listed as TYPE@GDI. Do NOT write TYPE@Nod
# for a Nod-only type: rules.ini gives the Nod house "Side=GDI" (stock Tiberian Sun), HouseTypeClass::Read_INI
# applies it after Do_Sides, and UnitChatter reads the owner's side from that field, so a Nod player's house
# counts as GDI, TYPE@Nod never matches and the unit would fall back to its original voice. TYPE@GDI is safe
# because a Nod house also reads as GDI. Types both sides build (E1, ENGINEER, HARV, TRNSPORT) have one
# profile per side; the @Nod ones start to match only when the Nod house really reads as Nod (see
# docs/unit_voices.md, Check). Forgotten and civilian voices are not faction voices and stay unlocked.
# sets: (voice set, weight). Roles: infantry voices on infantry; engineer voices only on engineers and the
# repair vehicle; on vehicles, crew voices and the _Veh driver copies of soldier voices (driver lines only,
# no wounds or on-foot lines), with the crew that matches the weight class weighted highest; pilots on aircraft.
# events: the reaction allow-list (command answers are never filtered); "from:<profile>" copies the list
# the draft's profile of that name had before this tool first ran (kept in EVENTS below).
EVENTS = {
    "inf_gdi_rifle": "Select,SelectAlert,SelectCombat,Produced,Move,GroupMove,Attack,Escort,Garrison,EnemySpotted,UnderFire,NeedBackup,FriendlyFire,AllyDown,Kill,KillVehicle,KillStructure,Idle,IdleAlert,AlertOver,CombatOver",
    "inf_gdi_disc": "Select,SelectAlert,SelectCombat,Move,Attack,Escort,EnemySpotted,UnderFire,FriendlyFire,Kill,KillVehicle,KillStructure,Idle,IdleAlert,AlertOver,CombatOver,Produced,NeedBackup,Garrison",
    "inf_gdi_jj": "Select,SelectAlert,SelectCombat,Produced,Move,Attack,Escort,Garrison,EnemySpotted,UnderFire,NeedBackup,FriendlyFire,AllyDown,Kill,KillVehicle,KillStructure,Idle,IdleAlert,AlertOver,CombatOver",
    "inf_gdi_eng": "Select,SelectAlert,SelectCombat,Move,Escort,Capture,EnemySpotted,UnderFire,Idle,IdleAlert,AlertOver,CombatOver,Produced,NeedBackup,Garrison",
    "inf_nod_rifle": "Select,SelectAlert,Produced,Move,GroupMove,Attack,GroupAttack,EnemySpotted,Fighting,UnderFire,NeedBackup,FriendlyFire,Kill,KillVehicle,KillStructure,KillStreak,KillStealth,Promoted,Idle,IdleAlert,AlertOver,Garrison",
    "inf_nod_rocket": "Select,Produced,Move,GroupMove,Attack,GroupAttack,EnemySpotted,Fighting,UnderFire,NeedBackup,FriendlyFire,Kill,KillStructure,KillStreak,KillStealth,Promoted,Idle,IdleAlert,AlertOver,SelectCombat,Garrison",
    "inf_nod_chem": "Select,Move,GroupMove,Attack,GroupAttack,EnemySpotted,Fighting,UnderFire,NeedBackup,FriendlyFire,Kill,KillVehicle,KillStructure,KillStreak,KillStealth,KillChem,Promoted,Idle,IdleAlert,AlertOver",
    "inf_nod_eng": "Move,EnemySpotted,UnderFire,NeedBackup,FriendlyFire,Promoted,Idle,IdleAlert,AlertOver,CombatOver,Select,Attack,Capture,Garrison",
    "inf_nod_cadre": "Attack,Fighting,UnderFire,FriendlyFire,Kill,KillVehicle,KillStructure,KillStreak,KillStealth,Idle,CombatOver,Select,SelectCombat,Produced,Move,Garrison,NeedBackup",
    "forgotten": "Select,SelectAlert,SelectCombat,Move,GroupMove,Attack,EnemySpotted,UnderFire,NeedBackup,FriendlyFire,AllyDown,Kill,KillVehicle,KillStructure,Idle,IdleAlert,AlertOver,CombatOver",
    "civ_a": "Select,SelectAlert,SelectCombat,Move,Attack,EnemySpotted,UnderFire,NeedBackup,FriendlyFire,KillVehicle,Idle,IdleAlert,AlertOver,CombatOver,Panic",
    "civ_b": "Select,SelectAlert,SelectCombat,Move,Attack,EnemySpotted,UnderFire,NeedBackup,FriendlyFire,KillVehicle,KillStructure,Idle,IdleAlert,AlertOver,CombatOver,Panic",
    "civ_c": "Select,SelectAlert,SelectCombat,Move,Attack,EnemySpotted,UnderFire,NeedBackup,FriendlyFire,KillVehicle,Idle,IdleAlert,CombatOver,Panic",
    "civ_tech": "Select,SelectAlert,UnderFire,NeedBackup,FriendlyFire,IdleAlert,CombatOver,Panic",
    "veh_gdi": "Select,SelectAlert,SelectCombat,Produced,Move,Attack,EnemySpotted,UnderFire,NeedBackup,Kill,KillVehicle,KillStructure,IdleDamaged",
    "veh_gdi_support": "Select,SelectAlert,SelectCombat,Produced,Move,EnemySpotted,UnderFire,NeedBackup,Kill,IdleDamaged",
    "veh_nod": "Select,Produced,Move,Attack,EnemySpotted,UnderFire,NeedBackup,Kill,KillVehicle,KillStructure,KillStreak,KillStealth,Crush,Promoted,SelectCombat",
    "veh_nod_flame": "Select,Produced,Move,Attack,EnemySpotted,UnderFire,NeedBackup,Kill,KillVehicle,KillStructure,KillStreak,KillStealth,KillBurn,Crush,Promoted,SelectCombat",
    "veh_nod_support": "Select,Produced,Move,EnemySpotted,UnderFire,NeedBackup,Crush,Attack,SelectCombat",
    "air": "Select,SelectCombat,Produced,Move,Attack,NeedBackup,Kill",
}

PROFILES = [
    # ---- GDI infantry
    dict(name="GDI_Rifleman", units="E1@GDI", events="inf_gdi_rifle", idle=True,
         sets=[("GDI_Officer", 2), ("GDI_Elite", 2), ("TW_GDI_Rifleman", 1)],  # the user's pick, 2026-11-20
         note="GDI light infantry: the three GDI machine-gun voices and the Tiberium Wars rifleman"),
    dict(name="GDI_DiscThrower", units="E2@GDI", events="inf_gdi_disc", idle=True,
         sets=[("GDI_Grenadier", 1), ("GDI_EliteGrenadier", 1), ("TW_GDI_Grenadier", 2), ("TW_GDI_MissileSoldier", 1)],
         note="GDI disc thrower: the grenadier voices (thrown explosives)"),
    dict(name="GDI_JumpJet", units="JUMPJET@GDI", events="inf_gdi_jj", idle=True,
         sets=[("GDI_RocketOfficer", 1), ("GDI_RocketElite", 1), ("GDI_RocketSoldier", 1), ("TW_GDI_JumpTrooper", 2)],
         note="GDI jump jet infantry: the GDI rocket-class voices (rocket wording removed) and the zone trooper"),
    dict(name="GDI_Engineer_Unit", units="ENGINEER@GDI", events="inf_gdi_eng", idle=True,
         sets=[("GDI_Engineer", 1), ("GDI_EliteEngineer", 1), ("TW_GDI_Engineer", 2)],
         note="GDI engineer: the GDI engineer voices"),
    # ---- Nod infantry
    dict(name="Nod_Rifleman", units="E1@Nod", events="inf_nod_rifle", idle=True,
         sets=[("Nod_Soldier", 2), ("Nod_Elite", 1)],  # the user's pick, 2026-11-20
         note="Nod light infantry: the Nod machine-gun voices, the Nod stealth soldier (a rifleman's bark set) and the fanatic"),
    dict(name="Nod_RocketInfantry", units="E3", events="inf_nod_rocket", idle=True,
         sets=[("Nod_RocketSoldier", 1), ("Nod_RocketOfficer", 1), ("Nod_RocketElite", 1), ("TW_Nod_RocketSoldier", 1)],
         note="Nod rocket infantry: the Nod rocket voices"),
    dict(name="Nod_ChemTrooper", units="WEEDGUY", events="inf_nod_chem", idle=True,
         sets=[("Nod_ChemWarrior", 2), ("Nod_Flamer", 1)],
         note="Chem spray infantry: the Chem Warrior, and the flamethrower voice with flame wording removed (both spray weapons)"),
    dict(name="Nod_Engineer_Unit", units="ENGINEER@Nod", events="inf_nod_eng", idle=True,
         sets=[("Nod_Engineer", 1), ("TW_Nod_Saboteur", 2)],
         note="Nod engineer: the Nod engineer and the saboteur (capture specialist)"),
    dict(name="Nod_EliteCadre", units="ELCAD", events="inf_nod_cadre", idle=True,
         sets=[("Nod_BlackHand", 1), ("Nod_BlackHandRocket", 1), ("Nod_BlackHandFlamer", 1), ("TW_Nod_BlackHand", 2)],
         note="Elite Cadre (campaign): the Black Hand voices"),
    # ---- not faction voices
    dict(name="Forgotten", units="MUTANT,MUTANT3", events="forgotten", idle=True,
         sets=[("Forgotten_Militia1", 1), ("Forgotten_Militia2", 1)],
         note="Forgotten (male mutants): Renegade's village militia; not a GDI or Nod voice, so not locked to a side"),
    dict(name="Civ_A", units="CIV1,CIV4", events="civ_a", idle=True, sets=[("Civ_Townsman", 1), ("Civ_Partisan1", 1)],
         note="Civilians drawn as CIV1 (CIV4 is the armed Firestorm copy): a townsman and a partisan"),
    dict(name="Civ_B", units="CIV2,CIV5", events="civ_b", idle=True, sets=[("Civ_Worker", 1), ("Civ_Partisan2", 1)],
         note="Civilians drawn as CIV2 (CIV5 armed copy): a worker and a partisan"),
    dict(name="Civ_C", units="CIV3,CIV6", events="civ_c", idle=True, sets=[("Civ_Conscript", 1), ("Civ_Partisan3", 1)],
         note="Civilians drawn as CIV3 (CIV6 armed copy): a deep-voiced conscript and a partisan"),
    dict(name="Civ_Tech", units="CTECH", events="civ_tech", idle=True, sets=[("Civ_Scientist", 1)],
         note="Technician: the male lab scientist"),
    # ---- GDI vehicles: crew voices only, by weight class
    dict(name="GDI_Armor", units="MMCH@GDI,HVR@GDI,SONIC@GDI", events="veh_gdi", idle=False,
         sets=[("TW_GDI_TankCrew", 2), ("TW_GDI_Pitbull", 1), ("GDI_Elite_Veh", 1), ("GDI_EliteGrenadier_Veh", 1)],
         note="Titan, Hover MLRS, Disruptor: the battle-tank crew, the light-vehicle crew and two GDI soldiers as drivers (driver lines only)"),
    dict(name="GDI_LightArmor", units="SMECH@GDI", events="veh_gdi", idle=False,
         sets=[("TW_GDI_Pitbull", 2), ("TW_GDI_TankCrew", 1), ("GDI_Elite_Veh", 1), ("GDI_EliteGrenadier_Veh", 1)],
         note="Wolverine (light, one pilot): the light-vehicle crew first, then the battle-tank crew and the two GDI soldier drivers"),
    dict(name="GDI_Juggernaut", units="JUGG@GDI", events="veh_gdi", idle=False, sets=[("TW_GDI_Juggernaut", 3)],
         note="Juggernaut: the Tiberium Wars Juggernaut crew only (the user's own pick in the sound tool)"),
    dict(name="GDI_Mammoth", units="HMEC@GDI,4TNK@GDI", events="veh_gdi", idle=False,
         sets=[("TW_GDI_Mammoth", 3), ("TW_GDI_TankCrew", 1), ("GDI_Elite_Veh", 1), ("GDI_EliteGrenadier_Veh", 1)],
         note="Mammoth Mk. II and Mammoth tank (heavy): the Mammoth crew, the battle-tank crew and the two GDI soldier drivers"),
    dict(name="GDI_MCV", units="MCV@GDI", events="veh_gdi_support", idle=False, sets=[("TW_GDI_MCV", 3), ("TW_GDI_Rig", 1)],
         note="GDI MCV: the MCV driver, and the base-rig driver"),
    dict(name="GDI_Harvester", units="HARV@GDI", events="veh_gdi_support", idle=False, sets=[("TW_GDI_Harvester", 3)],
         note="GDI harvester: the harvester crew"),
    dict(name="GDI_APC", units="APC@GDI", events="veh_gdi_support", idle=False, sets=[("TW_GDI_APC", 3), ("TW_GDI_TankCrew", 1)],
         note="Amphibious APC: the APC crew, and the battle-tank crew"),
    dict(name="GDI_Support", units="MOBWARG@GDI,GEXC@GDI", events="veh_gdi_support", idle=False, sets=[("TW_GDI_Rig", 3)],
         note="Mobile war factory and GDI excavator: the base-rig driver"),
    dict(name="GDI_Science", units="LPST@GDI,MOBILEMP@GDI,CMOBILEMP@GDI", events="veh_gdi_support", idle=False,
         sets=[("TW_GDI_Rig", 2), ("GDI_Scientist", 1)],
         note="Sensor array and EMP vehicles: the base-rig driver, and the scientist's 'bad driver' line the user picked"),
    dict(name="GDI_Orca", units="ORCA@GDI", events="air", idle=False, sets=[("TW_GDI_Orca", 1)],
         note="Orca fighter: the Orca pilot"),
    dict(name="GDI_OrcaBomber", units="ORCAB@GDI", events="air", idle=False, sets=[("TW_GDI_Orca", 1), ("TW_GDI_Firehawk", 1)],
         note="Orca bomber: the Orca pilot and the strike-fighter pilot"),
    dict(name="GDI_Transport", units="ORCATRAN@GDI,TRNSPORT@GDI", events="air", idle=False, sets=[("TW_GDI_Transport", 1)],
         note="Orca transport and the GDI carryall: the transport pilot"),
    # ---- Nod vehicles: crew voices only
    dict(name="Nod_Armor", units="TTNK", events="veh_nod", idle=False, sets=[("Nod_Crew", 2), ("Nod_RocketSoldier_Veh", 1), ("Nod_RocketOfficer_Veh", 1), ("TW_Nod_TankCrew", 3)],
         note="Tick tank: the Nod tank crewman, the battle-tank crew and two Nod soldiers as drivers (driver lines only)"),
    dict(name="Nod_Buggy", units="BGGY", events="veh_nod", idle=False, sets=[("Nod_Crew", 2), ("Nod_RocketSoldier_Veh", 1), ("Nod_RocketOfficer_Veh", 1), ("TW_Nod_BuggyDriver", 3)],
         note="Attack buggy: the buggy driver, the Nod crewman and the two Nod soldier drivers"),
    dict(name="Nod_Bike", units="BIKE", events="veh_nod", idle=False, sets=[("Nod_Crew", 2), ("Nod_RocketSoldier_Veh", 1), ("Nod_RocketOfficer_Veh", 1), ("TW_Nod_BikeRider", 3)],
         note="Attack cycle: the bike rider, the Nod crewman and the two Nod soldier drivers"),
    dict(name="Nod_StealthTank", units="STNK", events="veh_nod", idle=False, sets=[("Nod_Crew", 2), ("Nod_RocketSoldier_Veh", 1), ("Nod_RocketOfficer_Veh", 1), ("TW_Nod_StealthTank", 3)],
         note="Stealth tank: the stealth-tank crew, the Nod crewman and the two Nod soldier drivers"),
    dict(name="Nod_Artillery", units="ART2", events="veh_nod", idle=False, sets=[("Nod_Crew", 2), ("Nod_RocketSoldier_Veh", 1), ("Nod_RocketOfficer_Veh", 1), ("TW_Nod_ArtilleryCrew", 3)],
         note="Nod artillery: the artillery crew (beam wording removed), the Nod tank and artillery crewman and the two Nod soldier drivers"),
    dict(name="Nod_FlameTank", units="SUBTANK", events="veh_nod_flame", idle=False, sets=[("Nod_Crew", 1), ("Nod_Flamer_Veh", 1), ("TW_Nod_FlameTank", 3)],
         note="Devil's Tongue: the flame-tank crew, the Nod crewman and the Nod flamethrower as driver (his flame lines fit a flame tank)"),
    dict(name="Nod_WeedEater", units="WEED", events="veh_nod_support", idle=False, sets=[("Nod_Crew", 1), ("Nod_ChemWarrior_Veh", 1), ("TW_Nod_TankCrew", 1)],
         note="Weed Eater: the Nod crewman, the Chem Warrior as driver ('such handling', the user's pick) and the Nod battle-tank crew"),
    dict(name="Nod_Support", units="SAPC,NLPST,SGEN", events="veh_nod_support", idle=False,
         sets=[("Nod_Crew", 2), ("TW_Nod_ArtilleryCrew", 1)],
         note="Subterranean APC, sensor array, stealth generator: the Nod crewman and the systems-minded artillery crew"),
    dict(name="Nod_Repair", units="REPAIR", events="veh_nod_support", idle=False, sets=[("Nod_Crew", 2)],
         note="Mobile repair vehicle: the Nod crewman, and the Nod engineer (the one vehicle whose job is an engineer's)"),
    dict(name="Nod_MCV", units="NMCV", events="veh_nod_support", idle=False, sets=[("Nod_Crew", 2), ("TW_Nod_MCV", 3)],
         note="Nod MCV: the MCV driver and the Nod crewman"),
    dict(name="Nod_Harvester", units="HARV@Nod", events="veh_nod_support", idle=False, sets=[("Nod_Crew", 2), ("TW_Nod_Harvester", 3)],
         note="Nod harvester: the harvester crew and the Nod crewman"),
    dict(name="Nod_Expansion", units="MOBWARN,NEXC", events="veh_nod_support", idle=False,
         sets=[("Nod_Crew", 2), ("TW_Nod_Emissary", 3)],
         note="Fist of Nod and Nod excavator: the emissary (base expansion) and the Nod crewman"),
    dict(name="Nod_Harpy", units="APACHE", events="air", idle=False, sets=[("TW_Nod_Harpy", 1)], note="Harpy: the Venom pilot"),
    dict(name="Nod_Banshee", units="SCRIN", events="air", idle=False, sets=[("TW_Nod_Banshee", 1)], note="Banshee: the Vertigo pilot"),
    dict(name="Nod_Transport", units="TRNSPORT@Nod", events="air", idle=False, sets=[("TW_Nod_Carryall", 1)],
         note="Carryall owned by Nod (captured or map-placed): the Nod carryall pilot"),
]

# --------------------------------------------------------------------------------------------- added rows
# ALSO: (voice set, from event[.condition], to event[.condition], [words]). A line the set already ships,
# filed under one more event. "Expand deployment to attack orders": engagement barks (Renegade "decx",
# filed as Fighting), the Tiberium Wars SelectBattle shouts (filed as SelectCombat), battle cries filed
# under deployment (Produced, Tiberium Wars "Create") and one imperative filed as EnemySpotted now also
# answer attack orders. Only words that read as an answer to "attack that" are listed.
ALSO = [
    # Renegade engagement barks -> Attack
    ("Nod_ChemWarrior", "Fighting", C_ATTACK, ["Hold still!", "Take your vitamins", "Die!", "Take that!", "Take a deep breath now", "Prepare to die!"]),
    ("Nod_ChemWarrior", "EnemySpotted", C_ATTACK, ["Fire!"]),
    ("Nod_Flamer", "Fighting", C_ATTACK, ["Hold still!", "Die!", "Take that!"]),
    ("Nod_BlackHandFlamer", "Fighting", C_ATTACK, ["Maggot", "Die!", "Fool", "Infidel!", "You're dead!", "I've got your number."]),
    ("Nod_BlackHandFlamer", "Fighting.VsGDI", "Attack.VsGDI", ["You're gonna bleed, GDI!"]),
    ("Nod_Elite", "Fighting", C_ATTACK, ["Scum!", "Die!", "Take that!", "Infidel!", "Let me hear you cry", "Beg for mercy, scum.", "Give yourself up dog!"]),
    ("Nod_Officer", "Fighting", C_ATTACK, ["Scum!", "Die!", "Take that!", "Infidel!", "Beg for your life dog!", "Bodybag this dog."]),
    ("Nod_Soldier", "Fighting", C_ATTACK, ["Scum!", "Die!", "Take that!", "Infidel!"]),
    ("Nod_RocketElite", "Fighting", C_ATTACK, ["Hold still!", "Die!", "Take that!", "Catch this!"]),
    ("Nod_RocketOfficer", "Fighting", C_ATTACK, ["Hold still!", "Die!", "Take that!", "Catch this!"]),
    ("Nod_RocketSoldier", "Fighting", C_ATTACK, ["Scum!", "Die!", "Take that!", "Infidel!", "Catch this!"]),
    # Tiberium Wars SelectBattle shouts -> Attack
    ("TW_GDI_Rifleman", "SelectCombat", C_ATTACK, ["Don't let up!", "Let them have it!", "Keep the fire on em boys!", "Keep the heat on them!"]),
    ("TW_GDI_Grenadier", "SelectCombat", C_ATTACK, ["Take them out!", "Give it your all!", "Here! Catch!"]),
    ("TW_GDI_MissileSoldier", "SelectCombat", C_ATTACK, ["Keep them in your sights!", "Track your targets."]),
    ("TW_GDI_JumpTrooper", "SelectCombat", C_ATTACK, ["Have some of this!", "Take that!"]),
    ("TW_GDI_Juggernaut", "SelectCombat", C_ATTACK, ["Load up another one!", "Hold them down!", "Lay waste!"]),
    ("TW_GDI_TankCrew", "SelectCombat", C_ATTACK, ["Targeting enemy."]),
    ("TW_GDI_Harvester", "SelectCombat", C_ATTACK, ["Keep them away!"]),
    ("TW_GDI_APC", "SelectCombat", C_ATTACK, ["Hit em! Hit em!", "Stay on em!", "Let's make this quick!"]),
    ("TW_GDI_Orca", "SelectCombat", C_ATTACK, ["Enemy engaged!"]),
    ("TW_Nod_BlackHand", "SelectCombat", C_ATTACK, ["Let none escape!", "Exterminate the weak!", "Spare no one."]),
    ("TW_Nod_RocketSoldier", "SelectCombat", C_ATTACK, ["Keep giving it to them!", "Don't let them in close!"]),
    ("TW_Nod_BikeRider", "SelectCombat", C_ATTACK, ["Hit em and run!", "No one's gonna save you now!"]),
    ("TW_Nod_BuggyDriver", "SelectCombat", C_ATTACK, ["Keep firing!", "Wipe em out!", "No mercy!", "Stay on him!", "Do it quick!"]),
    ("TW_Nod_TankCrew", "SelectCombat", C_ATTACK, ["We have them!"]),
    ("TW_Nod_StealthTank", "SelectCombat", C_ATTACK, ["Finish him, hurry!", "Let's make this quick.", "In and out."]),
    ("TW_Nod_ArtilleryCrew", "SelectCombat", C_ATTACK, ["Tracking for termination.", "Targets in line."]),
    ("TW_Nod_FlameTank", "SelectCombat", C_ATTACK, ["Burn! Burn!", "Embrace your destiny.", "Feel the power of the heat!"]),
    ("TW_Nod_Harvester", "SelectCombat", C_ATTACK, ["Shoot'em, shoot'em!", "Get them away from here!", "Protect the Harvest!"]),
    ("TW_Nod_Harpy", "SelectCombat", C_ATTACK, ["Keep on them!", "Don't lose them."]),
    # battle cries filed under deployment (Produced / Tiberium Wars Create) -> Attack
    ("TW_GDI_Grenadier", "Produced", C_ATTACK, ["Somebody call for some blasting?"]),
    ("TW_Nod_BuggyDriver", "Produced", C_ATTACK, ["Let's go on a raid!"]),
    ("TW_Nod_FlameTank", "Produced", C_ATTACK, ["The flames will rise."]),
    ("TW_Nod_Fanatic", "Produced", C_ATTACK, ["Our lives for Kane!"]),
    ("TW_Nod_RocketSoldier", "Produced", C_ATTACK, ["We've got the rockets!"]),
]

# NEW: (voice set, speaker code, words, [events]). Renegade catalogue lines with verdict "use" that no set
# shipped. Looked up in the candidates_*.csv by speaker and words (the words are the catalogue's).
NEW = [
    # Nod tank and artillery crewman: the crew voice of every Nod vehicle now, so it needs more than 2-3 answers
    ("Nod_Crew", "NCTK", "Scum!", ["Attack"]),
    ("Nod_Crew", "NCTK", "Die!", ["Attack"]),
    ("Nod_Crew", "NCTK", "Take that!", ["Attack"]),
    ("Nod_Crew", "NCTK", "Infidel!", ["Attack"]),
    ("Nod_Crew", "NCTK", "Ah Ha!", ["Attack"]),
    ("Nod_Crew", "NCTK", "Sensors are active", ["Select"]),
    ("Nod_Crew", "NCTK", "Nothing to report", ["Select"]),
    # Nod stealth soldier, now a Nod rifleman voice: his bark set had 1 move and 3 attack lines
    ("Nod_Stealth", "NSSS", "Take them out!", ["Attack"]),
    ("Nod_Stealth", "NSSS", "Target Acquired", ["Attack"]),
    ("Nod_Stealth", "NSSS", "Attack, Brothers!", ["Attack"]),
    ("Nod_Stealth", "NSSS", "Open Fire", ["Attack"]),
    ("Nod_Stealth", "NSSS", "Maggot", ["Attack", "Fighting"]),
    ("Nod_Stealth", "NSSS", "Die!", ["Attack", "Fighting"]),
    ("Nod_Stealth", "NSSS", "Take that!", ["Attack", "Fighting"]),
    ("Nod_Stealth", "NSSS", "Infidel!", ["Attack", "Fighting"]),
    ("Nod_Stealth", "NSSS", "Move Brother", ["Move", "GroupMove"]),
    ("Nod_Stealth", "NSSS", "Move it", ["Move", "GroupMove"]),
    ("Nod_Stealth", "NSSS", "Gotcha", ["Kill"]),
    ("Nod_Stealth", "NSSS", "All too easy", ["Kill"]),
    ("Nod_Stealth", "NSSS", "Perfect shot", ["Kill"]),
    ("Nod_Stealth", "NSSS", "Die, Infidel", ["Kill"]),
    ("Nod_Stealth", "NSSS", "Target eliminated, brothers.", ["Kill"]),
    # single attack shouts
    ("Nod_Elite", "NEMG", "Rush him!", ["Attack", "GroupAttack"]),
    ("Nod_BlackHandFlamer", "NBFT", "Run Coward!", ["Attack"]),
    ("Forgotten_Militia2", "GCM2", "Nod must be defeated!", ["Attack.VsNod"]),
]

NEW_WHY = {
    "Attack": "acknowledges an attack order; an engagement bark from the speaker's own set",
    "GroupAttack": "squad order for a group of 3+ ordered to attack",
    "Fighting": "shouted while firing",
    "Select": "said when selected while calm; a crew status report",
    "Move": "acknowledges a move order", "GroupMove": "squad order, said for a group of 3+ ordered to move",
    "Kill": "said after the unit kills an enemy",
}


# --------------------------------------------------------------------------------------------- helpers
def read_csv(path):
    if not os.path.exists(path):
        return None, []
    with open(path, encoding="utf-8-sig", newline="") as fh:
        rd = csv.DictReader(fh)
        return rd.fieldnames, list(rd)


def write_csv(path, fields, rows):
    with open(path, "w", encoding="utf-8", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=fields)
        w.writeheader()
        w.writerows(rows)


def split_ev(key):
    ev, _, cond = key.partition(".")
    return ev, cond


def is_conv(r):
    return r["unit_or_pool"].startswith("Conv_")


def base_of(r):
    return os.path.splitext(os.path.basename(r["output_file"]))[0]


def parse_sections(text):
    """Ordered list of [name, lines]; a name can repeat (the draft names two profiles like voice sets)."""
    head, secs = [], []
    for ln in text.splitlines():
        m = re.match(r"^\[(.+?)\]\s*$", ln)
        if m:
            secs.append([m.group(1), []])
        elif secs:
            secs[-1][1].append(ln)
        else:
            head.append(ln)
    return head, secs


def list_values(lines):
    return [l.split("=", 1)[1].strip() for l in lines if re.match(r"^\d+=", l)]


def candidates():
    rows = []
    for f in sorted(glob.glob(os.path.join(CH, "candidates_*.csv"))):
        rows += read_csv(f)[1]
    return rows


# --------------------------------------------------------------------------------------------- apply
def apply(write=True, log=print):
    fields, rows = read_csv(MAPPING)
    rfields, retired = read_csv(RETIRED)
    if "flags" not in fields:
        raise SystemExit("mapping.csv has no flags column")
    n_restored = len(retired)
    rows = [r for r in rows + retired if FLAG not in r.get("flags", "").split("; ")]
    added = []

    # ALSO rows
    by_set = {}
    for r in rows:
        if not is_conv(r):
            by_set.setdefault(r["voice_set"], []).append(r)
    for vs, frm, to, words in ALSO:
        fev, fcond = split_ev(frm)
        tev, tcond = split_ev(to)
        have = {(base_of(r), r["event"], r["condition"]) for r in by_set.get(vs, [])}
        for w in words:
            src = [r for r in by_set.get(vs, []) if r["event"] == fev and r["condition"] == fcond and r["words"] == w]
            if not src:
                raise SystemExit("ALSO: %s %s has no line '%s'" % (vs, frm, w))
            r0 = src[0]
            if (base_of(r0), tev, tcond) in have:
                continue
            n = dict(r0)
            n.update(event=tev, condition=tcond, flags=FLAG,
                     why=WHY + "attack orders draw on the speaker's %s line too (%s)" % (frm, NEW_WHY.get(tev, tev)))
            added.append(n)
            have.add((base_of(r0), tev, tcond))

    # NEW rows
    cand = candidates()
    used_src = {r["source_rel_path"] for r in rows}
    for vs, spk, words, events in NEW:
        hits = [c for c in cand if c["speaker_code"] == spk and c["text"] == words and c["verdict"] == "use"]
        hits = [c for c in hits if "cut-off" not in c.get("quality_flags", "")] or hits
        if not hits:
            raise SystemExit("NEW: no catalogue line %s '%s'" % (spk, words))
        c = hits[0]
        if c["rel_path"] in used_src:
            continue
        ref = by_set[vs][0]
        out = "Chatter/%s/%s.wav" % (vs, re.sub(r"_snd$", "", os.path.splitext(os.path.basename(c["rel_path"]))[0]))
        for key in events:
            ev, cond = split_ev(key)
            added.append(OrderedDict(
                unit_or_pool=ref["unit_or_pool"], rules_ids=ref["rules_ids"], event=ev, condition=cond, voice_set=vs,
                speaker_code=spk, source_rel_path=c["rel_path"], output_file=out, words=words, duration_s=c["duration_s"],
                why=WHY + NEW_WHY.get(ev, ev) + "; catalogue: %s" % c["event_meaning"][:80], flags=FLAG,
                source_catalogue="Renegade"))
    rows += added

    # which voice sets stay
    text = open(DRAFT, encoding="utf-8").read()
    head, secs = parse_sections(text)
    names = [s[0] for s in secs]
    set_list = list_values(secs[names.index("VoiceSets")][1])
    conv_list = list_values(secs[names.index("Conversations")][1])
    keep = set()
    for p in PROFILES:
        keep |= {s for s, w in p["sets"]}
    for r in rows:
        if is_conv(r) or r["event"] == "BombingRun":
            keep.add(r["voice_set"])
    missing = sorted({s for p in PROFILES for s, w in p["sets"]} - set(set_list))
    if missing:
        raise SystemExit("PROFILES name voice sets the draft lacks: %s" % ", ".join(missing))
    retired = [r for r in rows if r["voice_set"] not in keep]
    rows = [r for r in rows if r["voice_set"] in keep]
    retired_sets = sorted({r["voice_set"] for r in retired})

    # draft: voice set lines from the rows
    lines_of = OrderedDict()
    for r in rows:
        if is_conv(r):
            continue
        key = r["event"] + ("." + r["condition"] if r["condition"] else "")
        lst = lines_of.setdefault(r["voice_set"], OrderedDict()).setdefault(key, [])
        b = base_of(r)
        if b not in lst:
            lst.append(b)
    first_seen = {}
    out = list(head)
    emitted_sets = set()
    emitted_profiles = False
    for i, (name, body) in enumerate(secs):
        if name == "VoiceSets":
            out.append("[VoiceSets]")
            # retired sets stay listed with a header-only section, so a later PROFILES edit can bring them back;
            # build_chatter.filter_ini drops a set without lines from CHATTER.INI
            out += ["%d=%s" % (n, s) for n, s in enumerate(set_list, 1)]
            out.append("")
        elif name in set_list and name not in emitted_sets and name not in first_seen:
            first_seen[name] = i
            emitted_sets.add(name)
            hdr = [l for l in body if (l.startswith(";") and not l.startswith("; retired by chatter_voice_rules"))
                   or re.match(r"^(Speaker|Side|Level)=", l)]
            out.append("[%s]" % name)
            out += hdr
            if name not in keep:
                out.append("; retired by chatter_voice_rules.py: no profile uses this set; its rows are in retired_rows.csv")
            elif name in lines_of:
                out += ["%s=%s" % (k, ",".join(v)) for k, v in lines_of[name].items()]
            else:
                out += [l for l in body if l.strip() and l not in hdr]
            out.append("")
        elif name == "Profiles":
            emitted_profiles = True
            out.append("[Profiles]")
            out += ["%d=%s" % (n, p["name"]) for n, p in enumerate(PROFILES, 1)]
            out.append("")
            for p in PROFILES:
                out.append("[%s]" % p["name"])
                out.append("; " + p["note"])
                out.append("Units=" + p["units"])
                out.append("VoiceSets=" + ",".join("%s:%d" % sw for sw in p["sets"]))
                out.append("Events=" + EVENTS[p["events"]])
                out.append("Idle=" + ("yes" if p["idle"] else "no"))
                out.append("")
        elif name == "Conversations" or name in conv_list or name in ("General", "Reactions", "Idle"):
            out.append("[%s]" % name)
            out += body
            if out[-1].strip():
                out.append("")
        # anything else is an old profile section, replaced above
    if not emitted_profiles:
        raise SystemExit("draft has no [Profiles] section")
    new_text = "\n".join(out).rstrip() + "\n"

    report = OrderedDict(restored_rows=n_restored, added_rows=len(added),
                         added_files=len({r["output_file"] for r in added if r["source_rel_path"] not in used_src}),
                         retired_rows=len(retired), retired_sets=retired_sets, profiles=len(PROFILES))
    log("voice rules: %s" % dict(report))
    if write:
        write_csv(MAPPING, fields, rows)
        write_csv(RETIRED, fields, retired)
        with open(DRAFT, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(new_text)
    return report


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="report only, write nothing")
    a = ap.parse_args()
    apply(write=not a.check)


if __name__ == "__main__":
    main()
