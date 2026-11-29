r"""Select Tiberium Wars (C&C 3) unit voices for the Tiberian Sun chatter and write them into the chatter data.

  py -I cnc3_chatter_select.py

Reads (read only): Reference/Voices/CNC3/transcripts.csv and voice_index.csv (the catalogue made by cnc3_extract.py).
Writes, in audio_library/renegade/chatter/:
  mapping.csv              adds the column source_catalogue (Renegade or CNC3) and the Tiberium Wars rows
  CHATTER.draft.ini        TW_ voice sets, the new and changed profiles
  audition_chatter.html    the new rows, a second folder picker for the CNC3 catalogue
  source_files_selected_cnc3.txt  every Tiberium Wars file the selection uses, with its archive (the build writes the shipped list)
  cnc3_left_out.csv        every Tiberium Wars line of a used voice that was left out, with the reason
Running it again replaces its own output (rows with source_catalogue=CNC3, TW_ sections, the profiles below).
Design and reasons: modernization/docs/_triage/plan-unit-chatter.md, section "Tiberium Wars voices".
"""
import csv
import json
import os
import re
from collections import OrderedDict, defaultdict

ROOT = r"C:\Westwood\SUN"
CNC3 = os.path.join(ROOT, r"Reference\Voices\CNC3")
CH = os.path.join(ROOT, r"modernization\audio_library\renegade\chatter")
MAPPING = os.path.join(CH, "mapping.csv")
DRAFT = os.path.join(CH, "CHATTER.draft.ini")
AUDITION = os.path.join(CH, "audition_chatter.html")
SOURCES = os.path.join(CH, "source_files_selected_cnc3.txt")
LEFTOUT = os.path.join(CH, "cnc3_left_out.csv")

# Tiberium Wars event -> CHATTER.INI event. Events not listed have no Tiberian Sun order or event.
EVENT_MAP = {
    "Select": "Select", "SelectBattle": "SelectCombat", "Move": "Move", "MoveAttack": "Attack", "Attack": "Attack",
    "Retreat": "NeedBackup", "Suppress": "UnderFire", "Suppressed": "UnderFire", "Create": "Produced",
    "Garrison": "Garrison", "Capture": "Capture", "CaptureBuilding": "Capture", "Repair": "Capture",
    "Harvest": "Move", "Refinery": "Move", "MoveRefinery": "Move", "AttackBuilding": "Attack",
    "AttackBuildingClear": "Attack", "BombardAttack": "Attack", "MoveJumpJet": "Move",
}
NO_HOME = {
    "Die": "death cry: the engine has no death event (the original death sounds play)",
    "Crash": "crash cry: no event", "Falling": "falling cry: no event", "EffortDelayedLoop": "effort grunt: no event",
    "CaptureHusk": "Tiberian Sun has no husks", "DigIn": "no dig-in order", "MineDrop": "no mine order",
    "AttackMortar": "special weapon order (kept only where the words are plain attack calls)",
    "AttackEMP": "the buggy has no EMP in Tiberian Sun", "AttackC4": "commando order", "SatchelCharge": "commando order",
    "BoobyTrap": "no booby-trap order", "AttackSpottedTarget": "beam-cannon relay order",
    "ChargeDefenses": "beam-cannon overcharge order", "TakeTechnology": "Avatar upgrade order",
    "SignatureGenerator": "Venom ability", "SpotTarget": "spotting order", "CallAirstrike": "airstrike call",
    "LaunchSensorPod": "sensor pod order", "Scan": "scan order", "Elevate": "Firehawk altitude order",
    "MoveAirfield": "return-to-airfield order", "MoveHelopad": "return-to-pad order", "MoveBase": "return-to-base order",
    "MoveMedical": "medevac order", "Pickup": "pickup order", "PickupCancelled": "cancelled pickup",
    "Dropoff": "drop-off order", "Inbound": "pickup order", "InboundCancelled": "cancelled pickup",
    "MoveGlider": "glider order", "DropPods": "drop-pod order", "AirstrikeInbound": "airstrike call",
    "CreateEnemies": "commando entrance line", "CreatePlayer": "commando entrance line",
}
WHY = {
    "Select": "said when selected while calm; the words report readiness or quiet",
    "SelectCombat": "said when selected while it is fighting",
    "Produced": "said once when the new unit leaves the factory or barracks on screen",
    "Move": "acknowledges a move order", "GroupMove": "squad order, said by the unit that answers for a group of 3+ ordered to move",
    "Attack": "acknowledges an attack order", "Garrison": "acknowledges an order to occupy a building",
    "Capture": "acknowledges an engineer order to capture or repair a structure",
    "UnderFire": "said when an enemy hit lands after a quiet spell", "NeedBackup": "said when hit while below half strength",
    "Kill": "said after the unit kills an enemy", "BombingRun": "said when a bombing run starts",
}
INTERJECTION = re.compile(r"^(oh|ah|ha|huh|whoa|wow|ugh|gah|hmm|ow)[!.]?$", re.I)
SEX = "listen: sex not settled by measurement (shouts near 300 Hz, calm lines 140-200 Hz read male)"
# Editor's pitch check (EDITOR_REVIEW_CNC3.md): over the whole voice these five sit above every other voice used (the bike and
# Pitbull clearly); single-line trackers disagree on these radio-filtered lines, so a listen decides.
SEX_P = "listen: probably female (whole-voice pitch sits with the female voices; single-line pitch is unreliable)"
SEX_F = SEX_P
ED = "editor: "

# One entry per Tiberium Wars voice used. Keys of drop/events/also/words/flag are the asset name after the speaker
# code, lower case (GURifle_VoiSelecta -> voiselecta).
VOICES = [
    dict(set="TW_GDI_Rifleman", unit="GDI_RifleSoldier", side="GDI", note="GDI rifleman, radio", setflag=SEX_P,
         drop={"voicreatea": "speaks as a squad", "voicreateb": "names the Tiberium Wars unit", "voigarrisc": "speaks as a squad",
               "voimovec": "names the Tiberium Wars unit", "voimovee": "names the squad", "voimovattg": "words unclear",
               "voiretreac": "an order to hold fire, not a cry for help", "voiretread": "words unclear",
               "voiselecta": "names the squad", "voiselecte": "speaks as a squad",
               "voiselbata": ED + "a squad leader ordering his soldiers; a Tiberian Sun rifleman is one man",
               "voiselbate": ED + "a formation order to the speaker's own squad",
               "voiattackg": ED + "'we'll hold the line' answers an attack order with a holding one"},
         events={"voimovatth": "GroupMove"}),
    dict(set="TW_GDI_Grenadier", unit="GDI_GrenadierSoldier", side="GDI", note="GDI grenadier, thrown explosives",
         drop={"voiattbuia": "about enemies inside a building (Tiberium Wars garrisons)", "voiattbuib": "about enemies inside a building",
               "voiattbuid": "about enemies inside a building", "voiattbuie": "about enemies inside a building",
               "voicreateb": "speaks as a squad", "voigarrisb": "words unclear", "voiselecta": "names the squad",
               "voiattackc": ED + "orders the squad to pull their pins",
               "voimovatta": ED + "asks the squad about their pins",
               "voiselectc": ED + "asks the squad whether their grenades are ready",
               "voiselectd": ED + "asks the squad about their throwing arms",
               "voiselecte": ED + "a squad leader addressing his men, as the answer to every other selection"},
         words={"voiattackb": "Heave!"}),
    dict(set="TW_GDI_MissileSoldier", unit="GDI_MissileSoldier", side="GDI", note="GDI missile-squad leader; launcher wording removed",
         drop={"voiattackb": "sights wording fits a launcher", "voiattackf": "orders the squad's marksmen",
               "voicreatea": "speaks as a squad", "voicreateb": "speaks as a squad", "voigarrisb": "names the squad",
               "voimoved": "names the squad", "voimovee": "names the squad", "voimoveg": "addresses the squad",
               "voiselectc": "names the squad", "voiselectd": "names the squad", "voiselecte": "addresses the squad",
               "voiselectf": "names the squad", "voiselectg": "launcher wording"}),
    dict(set="TW_GDI_JumpTrooper", unit="GDI_ZoneTrooper", side="GDI", note="GDI zone trooper, deep, jump-pack infantry",
         drop={"voicreatea": "names the Tiberium Wars unit", "voicreateb": "names the Tiberium Wars unit",
               "voiselectd": "names the squad", "voimoved": "names the Tiberium Wars unit", "voimovatta": "drop-pod line"}),
    dict(set="TW_GDI_Engineer", unit="GDI_Engineer", side="GDI", note="GDI engineer, clean",
         drop={"voicreateb": "a capture line, odd when leaving the barracks", "voigarrisb": "words do not fit ('hide him')",
               **{k: ED + "a repair line: the engine plays Capture for every engineer entering a building, mostly enemy ones it captures"
                  for k in ("voirepaira", "voirepairb", "voirepairc", "voirepaird", "voirepaire")}},
         also={"voicapturc": ["Attack"], "voicapturd": ["Attack"], "voicapturf": ["Attack"]},
         flag={"voicreatea": "names the unit (engineer in both games)", "voicreatec": "names the unit (engineer in both games)"}),
    dict(set="TW_GDI_Juggernaut", unit="GDI_Juggernaught", side="GDI", note="GDI Juggernaut crew, walker artillery",
         drop={"voiselbatf": "'Pwned!' is out of tone",
               "voiselectg": ED + "'I'm the Juggernaut!' is a film-quote joke that wears thin on every other selection",
               "voiselbate": ED + "'Oh snap!' is out of tone, like 'Pwned!'"},
         flag={"voicreateb": "names the unit (Juggernaut in both games)", "voiselectc": "names the unit (Juggernaut in both games)"}),
    dict(set="TW_GDI_Mammoth", unit="GDI_MammothTank", side="GDI", note="GDI Mammoth crew, deep",
         drop={k: ED + "'Mammoth tank': the unit it speaks for is the Mammoth Mk. II walker (the 4TNK tank has TechLevel=-1)"
               for k in ("voicreatea", "voicreatec", "voicreateb", "voiselecta")},
         flag={"voimovef": "names the unit (Mammoth)"}),
    dict(set="TW_GDI_TankCrew", unit="GDI_PredatorTank", side="GDI", note="GDI battle-tank crew; Predator name removed",
         drop={"voicreatea": "names the Tiberium Wars unit", "voimoved": "names the Tiberium Wars unit",
               "voicreateb": "names the Tiberium Wars unit", "voiselecta": "names the Tiberium Wars unit",
               "voiselectf": "names the Tiberium Wars unit", "voiselectb": "names the division", "voimovee": "addresses the division"}),
    dict(set="TW_GDI_Pitbull", unit="GDI_Pitbull", side="GDI", note="GDI light-vehicle crew, excitable", setflag=SEX_P,
         drop={"voicreatea": "names the Tiberium Wars unit", "voicreateb": "names the Tiberium Wars unit",
               "voiselectd": "names the Tiberium Wars unit", "voiattmorc": "words unclear"},
         events={"voiattmora": "Attack", "voiattmorb": "Attack", "voiattmord": "Attack"},
         words={"voimovatti": "Quick, hurry up!"}),
    dict(set="TW_GDI_Harvester", unit="GDI_Harvester", side="GDI", note="GDI harvester crew",
         drop={"voicreatea": "'tip zone' unclear",
               **{k: ED + "states a harvest or refinery destination; the engine silences harvest and dock orders, so it would answer "
                  "plain move orders" for k in ("voispeci1b", "voimovrefa", "voimovrefb", "voimovrefd", "voimovrefe", "voimovreff")}},
         also={"voiselbate": ["Kill"]}),
    dict(set="TW_GDI_MCV", unit="GDI_MCV", side="GDI", note="GDI MCV driver, deep, radio",
         also={"voimoved": ["Attack"], "voimovei": ["Attack"]},
         flag={"voiselectd": "names the unit (MCV in both games)"}),
    dict(set="TW_GDI_APC", unit="GDI_GuardianAPC", side="GDI", note="GDI APC crew, clean",
         drop={"voiselecte": "a medic's line", "voiselectf": "cargo line (the APC carries troops)"},
         events={"voimovattc": "Move"}, words={"voiselectd": "APC standing by."},
         flag={"voicreateb": "names the unit (APC in both games)", "voicreatea": "names the unit (APC in both games)",
               "voiselectd": "names the unit (APC in both games)"}),
    dict(set="TW_GDI_Rig", unit="GDI_Rig", side="GDI", note="GDI battle-base rig driver",
         drop={"voicreateb": "names the Tiberium Wars unit", "voicreatea": "names the Tiberium Wars unit",
               "voiselecte": "names the Tiberium Wars unit", "voiselectf": "base defences (these vehicles carry none)",
               "voiselecta": ED + "names the Tiberium Wars battle base"},
         also={"voimovea": ["Attack"], "voimovee": ["Attack"]},
         words={"voimoveb": "Rollin'."}),
    dict(set="TW_GDI_Orca", unit="GDI_Orca", side="GDI", note="GDI Orca pilot; rocket wording removed (the set also serves the Orca bomber)",
         drop={"voiattacke": ED + "rockets: the set also answers for the Orca bomber, which drops bombs",
               "voiselbatd": ED + "rockets: the set also answers for the Orca bomber, which drops bombs"},
         events={"voispeci3a": "BombingRun", "voispeci3b": "BombingRun", "voispeci3c": "BombingRun"},
         also={"voiselbatf": ["Kill"]},
         flag={k: "names the unit (Orca in both games)" for k in
               ("voicreateb", "voicreatec", "voimovei", "voimovel", "voicreatea", "voiselecta", "voiselectd", "voiselectg", "voiselecth")}),
    dict(set="TW_GDI_Firehawk", unit="GDI_Firehawk", side="GDI", note="GDI strike-fighter pilot; Firehawk name and firebombs removed",
         drop={"voiattbuia": "firebombs", "voiattbuib": "firebombs", "voicreateb": "names the Tiberium Wars unit",
               "voimoveb": "names the Tiberium Wars unit", "voicreatea": "names the Tiberium Wars unit",
               "voiselecta": "names the Tiberium Wars unit"},
         also={"voiattbuid": ["BombingRun"]}),
    dict(set="TW_GDI_Transport", unit="GDI_Ox", side="GDI", note="GDI transport pilot",
         drop={"voicreatea": "names the Tiberium Wars callsign (Hawks)", "voiselectg": "names the Tiberium Wars callsign (Hawks)"},
         events={"voipickupa": "Move", "voipickupb": "Move"}, also={"voimovee": ["Attack"], "voimovef": ["Attack"]}),
    dict(set="TW_Nod_BlackHand", unit="NOD_BlackHand", side="Nod", note="Black Hand, radio (the Confessor shares these recordings)",
         drop={"voiattacke": "flame wording (the Elite Cadre carries no flamethrower)",
               "voiattbuid": ED + "about enemies inside a building; Attack answers every target (dropped from the grenadier for the same reason)",
               "voiattbuie": ED + "about enemies inside a building; Attack answers every target (dropped from the grenadier for the same reason)"},
         words={"voiselbatc": "Exterminate the weak!"},
         flag={k: "names the Black Hand (Nod's elite in both games)" for k in ("voiattbuic", "voicreatea", "voicreateb", "voiselectc")}),
    dict(set="TW_Nod_RocketSoldier", unit="NOD_RocketMilitant", side="Nod", note="Nod rocket militant, light radio", setflag=SEX_P),
    dict(set="TW_Nod_Fanatic", unit="NOD_Fanatic", side="Nod", note="Nod zealot, strong static",
         drop={"voiattackj": "'We will not be forgotten' reads as the Forgotten faction"}),
    dict(set="TW_Nod_Saboteur", unit="NOD_Saboteur", side="Nod", note="Nod saboteur, deep, quiet, strong static",
         drop={"voicaptue": "words unclear", "voicreatea": "2.9 s, over the 2.6 s response limit",
               "voicaptug": ED + "a 2.5 s laugh; long laughs were cut from the Renegade voices for grating",
               "voispeci1b": ED + "a repair line: the engine plays Capture for every engineer entering a building, mostly enemy ones it captures",
               "voispeci1c": ED + "a repair line: the engine plays Capture for every engineer entering a building, mostly enemy ones it captures",
               "voiselecti": ED + "near repeat of 'I can help.' in the same Select list"},
         events={"voispeci2a": "Capture", "voispeci2b": "Capture", "voispeci2c": "Attack", "voispeci2d": "Attack"},
         also={"voicaptuc": ["Attack"]}),
    dict(set="TW_Nod_BikeRider", unit="NOD_AttackBike", side="Nod", note="Nod attack-bike rider", setflag=SEX_F),
    dict(set="TW_Nod_BuggyDriver", unit="NOD_RaiderBuggy", side="Nod", note="Nod buggy driver", setflag=SEX_P,
         drop={"voicreatea": "names the Tiberium Wars unit",
               "voimovattd": ED + "an oath ('Damn!'), not an answer to an attack order"},
         words={"voiattackc": "Mow them down!"}),
    dict(set="TW_Nod_TankCrew", unit="NOD_ScorpionTank", side="Nod", note="Nod battle-tank crew; Scorpion name removed",
         drop={"voicreatea": "names the Tiberium Wars unit", "voicreateb": "names the Tiberium Wars unit",
               "voiselecta": "names the Tiberium Wars unit", "voiselbatb": "names the Tiberium Wars unit",
               "voiselectc": "names the division"}),
    dict(set="TW_Nod_StealthTank", unit="NOD_StealthTank", side="Nod", note="Nod stealth-tank crew, deep",
         flag={k: "names the unit (stealth tank in both games)" for k in ("voicreatea", "voiselectb", "voiselecta")}),
    dict(set="TW_Nod_ArtilleryCrew", unit="NOD_BeamCannon", side="Nod", note="Nod beam-cannon crew; beam and lens wording removed",
         drop={"voiattackb": "beam wording", "voiattackd": "beam wording", "voiattacke": "beam wording", "voimoved": "lens wording",
               "voimovef": "names the Tiberium Wars unit", "voimovattc": "beam wording", "voiselecta": "optics wording",
               "voiselectb": "names the Tiberium Wars unit", "voiselectc": "beam wording", "voiselbate": "beam wording",
               "voicreatea": "names the Tiberium Wars unit",
               "voiselectd": ED + "beam wording ('high intensity')"}),
    dict(set="TW_Nod_FlameTank", unit="NOD_FlameTank", side="Nod", note="Nod flame-tank crew, fire worship, strong static",
         flag={"voiselectg": "names the unit (a flame tank in both games)"}),
    dict(set="TW_Nod_Harvester", unit="NOD_Harvester", side="Nod", note="Nod harvester crew, Tiberium devotion, strong static",
         drop={k: ED + "states a refinery destination; the engine silences dock orders, so it would answer plain move orders"
               for k in ("voimovrefb", "voimovrefc")},
         flag={"voiretreac": "names the unit (harvester in both games)"}),
    dict(set="TW_Nod_MCV", unit="NOD_MCV", side="Nod", note="Nod MCV driver, very deep, strong static",
         drop={"voicreateb": "3.1 s, over the 2.6 s response limit", "voiselectc": "2.8 s, over the 2.6 s response limit"},
         also={"voimovef": ["Attack"], "voimovec": ["Attack"]},
         flag={"voicreatea": "2.6 s, at the response limit", "voiselecta": "names the unit (MCV in both games)"}),
    dict(set="TW_Nod_Emissary", unit="NOD_Emissary", side="Nod", note="Nod emissary, base-expansion preacher, deep, strong static",
         drop={"voicreatea": "names the Tiberium Wars unit",
               "voiretreac": ED + "a pacifist's refusal, from the crew of a war factory or excavator; grates"},
         also={"voimoveg": ["Attack"], "voimovei": ["Attack"]},
         words={"voimovee": "Our fate lies ahead."}),
    dict(set="TW_Nod_Harpy", unit="NOD_Venom", side="Nod", note="Nod Venom pilot",
         drop={"voicreatea": "names the Tiberium Wars unit", "voiselecta": "names the Tiberium Wars unit"}),
    dict(set="TW_Nod_Banshee", unit="NOD_VertigoBomber", side="Nod", note="Nod Vertigo pilot; bombing lines are Nod bombing-run lines",
         drop={"voicreatea": "names the Tiberium Wars unit", "voicreateb": "names the Tiberium Wars unit",
               "voiselecta": "names the Tiberium Wars unit", "voiselectc": "stealth wording (the Banshee has none)",
               "voiretreac": "aborting a bombing run"},
         events={"voimovattc": "BombingRun", "voimovattd": "BombingRun", "voimovattf": "BombingRun"}),
    dict(set="TW_Nod_Carryall", unit="NOD_Carryall", side="Nod", note="Nod carryall pilot",
         events={"voipickupa": "Move", "voipickupc": "Move"}, also={"voimovee": ["Attack"], "voimoveg": ["Attack"]},
         words={"voicreatea": "Carryall ready for transport.", "voipickupc": "Carryall en route.", "voiselecta": "Carryall.",
                "voiselectc": "Carryall ready to go."},
         flag={k: "names the unit (carryall in both games)" for k in ("voicreatea", "voipickupc", "voiselecta", "voiselectc")}),
]

# Profiles: (name, units, voice sets with weights, Events, Idle, comment). Renegade sets of a split profile are kept.
GA = "GDI_TankCrew:2,GDI_EliteGrenadier_Veh:1,GDI_Elite_Veh:1,GDI_EliteEngineer_Veh:1"
GS = "GDI_TankCrew:1,GDI_EliteEngineer_Veh:1"
NA = "Nod_Crew:2,Nod_RocketSoldier_Veh:1,Nod_RocketOfficer_Veh:1"
NS = "Nod_Crew:2,Nod_Engineer_Veh:1"
EV_GA = "Select,SelectAlert,SelectCombat,Produced,Move,Attack,EnemySpotted,UnderFire,NeedBackup,Kill,KillVehicle,KillStructure,IdleDamaged"
EV_GS = "Select,SelectAlert,SelectCombat,Produced,Move,EnemySpotted,UnderFire,NeedBackup,Kill,IdleDamaged"
EV_NA = "Select,Produced,Move,Attack,EnemySpotted,UnderFire,NeedBackup,Kill,KillVehicle,KillStructure,KillStreak,KillStealth,Crush,Promoted"
EV_NS = "Select,Produced,Move,EnemySpotted,UnderFire,NeedBackup,Crush"
EV_AIR = "Select,SelectCombat,Produced,Move,Attack,NeedBackup,Kill"
# Changes to existing profiles: units (None = unchanged), sets added, events added.
CHANGED = OrderedDict([
    # Editor: the two probably female infantry voices sit at weight 1 until heard, as Nod_Elite does.
    ("GDI_Rifleman", (None, "TW_GDI_Rifleman:1", "")),
    ("GDI_DiscThrower", (None, "TW_GDI_Grenadier:2,TW_GDI_MissileSoldier:1", "Produced,NeedBackup,Garrison")),
    ("GDI_JumpJet", (None, "TW_GDI_JumpTrooper:2", "")),
    ("GDI_Engineer", (None, "TW_GDI_Engineer:2", "Produced,NeedBackup,Garrison")),
    ("Nod_Rifleman", (None, "TW_Nod_Fanatic:1", "Garrison")),
    ("Nod_RocketInfantry", (None, "TW_Nod_RocketSoldier:1", "SelectCombat,Garrison")),
    ("Nod_Engineer", (None, "TW_Nod_Saboteur:2", "Select,Attack,Capture,Garrison")),
    ("Nod_EliteCadre", (None, "TW_Nod_BlackHand:2", "Select,SelectCombat,Produced,Move,Garrison,NeedBackup")),
    ("GDI_Armor", ("MMCH,SMECH,HVR,SONIC", "TW_GDI_TankCrew:2,TW_GDI_Pitbull:1", "")),
    ("GDI_Support", ("MOBWARG,GEXC", "TW_GDI_Rig:3", "NeedBackup")),
    ("Nod_Armor", ("TTNK", "TW_Nod_TankCrew:3", "SelectCombat")),
    ("Nod_FlameTank", (None, "TW_Nod_FlameTank:3", "SelectCombat")),
    ("Nod_Support", ("SAPC,REPAIR,NLPST,SGEN", "", "")),
    # Editor: no Tiberium Wars voice for the Weed Eater; the Nod harvester crew's lines are about Tiberium, and it gathers veins.
    ("Nod_WeedEater", (None, "", "")),
])
NEW = [
    ("GDI_Juggernaut", "JUGG", GA + ",TW_GDI_Juggernaut:3", EV_GA, "GDI Juggernaut: the Tiberium Wars Juggernaut crew, plus the GDI_Armor Renegade voices"),
    ("GDI_Mammoth", "HMEC,4TNK", GA + ",TW_GDI_Mammoth:3", EV_GA, "GDI Mammoth Mk. II and Mammoth tank: the Tiberium Wars Mammoth crew, plus the GDI_Armor Renegade voices"),
    ("GDI_MCV", "MCV", GS + ",TW_GDI_MCV:3", EV_GS, "GDI MCV: the Tiberium Wars MCV driver, plus the GDI_Support Renegade voices"),
    ("GDI_Harvester", "HARV@GDI", GS + ",TW_GDI_Harvester:3", EV_GS, "GDI harvester: the Tiberium Wars harvester crew, plus the GDI_Support Renegade voices"),
    ("GDI_APC", "APC", GS + ",TW_GDI_APC:3", EV_GS, "GDI APC: the Tiberium Wars APC crew, plus the GDI_Support Renegade voices"),
    ("GDI_Orca", "ORCA", "TW_GDI_Orca:1", EV_AIR, "Orca fighter: the Tiberium Wars Orca pilot"),
    ("GDI_OrcaBomber", "ORCAB", "TW_GDI_Orca:1,TW_GDI_Firehawk:1", EV_AIR, "Orca bomber: the Orca pilot and the strike-fighter pilot"),
    ("GDI_Transport", "ORCATRAN,TRNSPORT@GDI", "TW_GDI_Transport:1", EV_AIR, "Orca transport and GDI carryall: the Tiberium Wars transport pilot"),
    ("Nod_Buggy", "BGGY", NA + ",TW_Nod_BuggyDriver:3", EV_NA + ",SelectCombat", "Attack buggy: the Tiberium Wars buggy driver, plus the Nod_Armor Renegade voices"),
    ("Nod_Bike", "BIKE", NA + ",TW_Nod_BikeRider:3", EV_NA + ",SelectCombat", "Attack cycle: the Tiberium Wars bike rider, plus the Nod_Armor Renegade voices"),
    ("Nod_StealthTank", "STNK", NA + ",TW_Nod_StealthTank:3", EV_NA + ",SelectCombat", "Stealth tank: the Tiberium Wars stealth-tank crew, plus the Nod_Armor Renegade voices"),
    ("Nod_Artillery", "ART2", NA + ",TW_Nod_ArtilleryCrew:3", EV_NA + ",SelectCombat", "Nod artillery: the Tiberium Wars beam-cannon crew (beam wording removed), plus the Nod_Armor Renegade voices"),
    ("Nod_MCV", "NMCV", NS + ",TW_Nod_MCV:3", EV_NS + ",Attack", "Nod MCV: the Tiberium Wars MCV driver, plus the Nod_Support Renegade voices"),
    ("Nod_Harvester", "HARV@Nod", NS + ",TW_Nod_Harvester:3", EV_NS + ",Attack,SelectCombat", "Nod harvester: the Tiberium Wars harvester crew, plus the Nod_Support Renegade voices"),
    ("Nod_Expansion", "MOBWARN,NEXC", NS + ",TW_Nod_Emissary:3", EV_NS + ",Attack", "Fist of Nod and Nod excavator: the Tiberium Wars emissary (base expansion), plus the Nod_Support Renegade voices"),
    ("Nod_Harpy", "APACHE", "TW_Nod_Harpy:1", EV_AIR, "Harpy: the Tiberium Wars Venom pilot"),
    ("Nod_Banshee", "SCRIN", "TW_Nod_Banshee:1", EV_AIR, "Banshee: the Tiberium Wars Vertigo pilot"),
    ("Nod_Transport", "TRNSPORT@Nod", "TW_Nod_Carryall:1", EV_AIR, "Carryall owned by Nod (captured or map-placed): the Tiberium Wars carryall pilot"),
]
# Events an earlier run of this tool added to a profile that no longer takes a Tiberium Wars voice.
EVENTS_REMOVED = {"Nod_WeedEater": ("Attack", "SelectCombat")}
REMAINING_RULES = {"GDI_Armor": "MMCH SMECH HVR SONIC", "GDI_Support": "MOBWARG GEXC", "Nod_Armor": "TTNK",
                   "Nod_Support": "SAPC REPAIR NLPST SGEN"}


def profiles_of_set():
    out = defaultdict(list)
    for name, (units, sets, ev) in CHANGED.items():
        for t in filter(None, sets.split(",")):
            out[t.split(":")[0]].append(name)
    for name, units, sets, ev, why in NEW:
        for t in sets.split(","):
            if t.startswith("TW_"):
                out[t.split(":")[0]].append(name)
    return out


def units_of_profile(name, draft_units):
    for n, units, sets, ev, why in NEW:
        if n == name:
            return units
    u = CHANGED.get(name, (None,))[0]
    return u if u else draft_units[name]


def select():
    rows = list(csv.DictReader(open(os.path.join(CNC3, "transcripts.csv"), encoding="utf-8")))
    index = {r["rel_path"]: r for r in csv.DictReader(open(os.path.join(CNC3, "voice_index.csv"), encoding="utf-8"))}
    used, left = [], []
    for v in VOICES:
        mine = [r for r in rows if r["side"] + "_" + r["unit"] == v["unit"]]
        if not mine:
            raise SystemExit("no lines for " + v["unit"])
        for r in mine:
            key = r["asset_name"].split("_", 1)[1].lower()
            ev = v.get("events", {}).get(key) or EVENT_MAP.get(r["event"])
            reason = v.get("drop", {}).get(key)
            if reason is None and ev is None:
                reason = NO_HOME.get(r["event"], "no Tiberian Sun order or event")
            if reason is None and r["event"] in ("Suppress", "Suppressed") and INTERJECTION.match(r["words"].strip()):
                reason = "a grunt with no words"
            if reason:
                left.append((v["set"], r["asset_name"], r["event"], r["words"], reason))
                continue
            words = v.get("words", {}).get(key, r["words"])
            flags = [f for f in (v.get("setflag"), v.get("flag", {}).get(key)) if f]
            if r["referenced"] != "yes":
                flags.append("unreferenced in Tiberium Wars")
            for e in [ev] + v.get("also", {}).get(key, []):
                used.append(dict(v=v, r=r, event=e, words=words, flags="; ".join(flags), idx=index[r["rel_path"]]))
    return used, left


def mapping_rows(used, draft_units):
    pos = profiles_of_set()
    out = []
    for u in used:
        v, r = u["v"], u["r"]
        for prof in pos[v["set"]]:
            units = units_of_profile(prof, draft_units).replace(",", " ")
            why = "%s; Tiberium Wars %s %s" % (WHY[u["event"]], r["unit"], r["event"])
            out.append(OrderedDict([
                ("unit_or_pool", prof), ("rules_ids", units), ("event", u["event"]), ("condition", ""), ("voice_set", v["set"]),
                ("speaker_code", r["asset_name"].split("_")[0]), ("source_rel_path", r["rel_path"]),
                ("output_file", "Chatter/%s/%s.wav" % (v["set"], r["asset_name"])), ("words", u["words"]),
                ("duration_s", r["duration_s"]), ("why", why), ("flags", u["flags"]), ("source_catalogue", "CNC3")]))
    return out


# ------------------------------------------------------------------------------------------------- INI
# Sections are kept as a list: a voice set and a profile may share a name (GDI_Engineer, Nod_Engineer); the build renames
# the profile. Voice sets sit before [Profiles], profiles after it.
def parse_ini(text):
    head, secs, cur = [], [], None
    for ln in text.splitlines():
        m = re.match(r"^\[(.+?)\]\s*$", ln)
        if m:
            cur = [m.group(1), []]; secs.append(cur)
        elif cur is None:
            head.append(ln)
        else:
            cur[1].append(ln)
    return head, secs


def write_ini(head, secs):
    out = list(head)
    for name, body in secs:
        body = list(body)
        while body and not body[-1].strip():
            body.pop()
        out.append("[%s]" % name); out.extend(body); out.append("")
    return "\n".join(out).rstrip() + "\n"


def index_of(secs, name, profile=False):
    start = next(i for i, s in enumerate(secs) if s[0] == "Profiles") if profile else 0
    for i in range(start, len(secs)):
        if secs[i][0] == name:
            return i
    raise KeyError(name)


def body_of(secs, name, profile=False):
    return secs[index_of(secs, name, profile)][1]


def set_key(lines, key, value):
    for i, ln in enumerate(lines):
        if ln.startswith(key + "="):
            lines[i] = key + "=" + value
            return
    lines.append(key + "=" + value)


def get_key(lines, key):
    for ln in lines:
        if ln.startswith(key + "="):
            return ln.split("=", 1)[1]
    return ""


def list_entries(lines):
    return [l.split("=", 1)[1].strip() for l in lines if re.match(r"^\d+=", l)]


def patch_ini(used):
    head, secs = parse_ini(open(DRAFT, encoding="utf-8").read())
    new_names = {n for n, *_ in NEW}
    prof_at = index_of(secs, "Profiles")
    # drop this tool's earlier output: TW_ voice sets, and the new profiles (after [Profiles] only)
    secs = [s for i, s in enumerate(secs) if not (s[0].startswith("TW_") or (i > prof_at and s[0] in new_names))]
    vs = body_of(secs, "VoiceSets")
    vs[:] = [l for l in vs if not re.match(r"^\d+=TW_", l)]
    pl = body_of(secs, "Profiles")
    pl[:] = [l for l in pl if not (re.match(r"^\d+=", l) and l.split("=", 1)[1].strip() in new_names)]
    # voice sets
    sets = OrderedDict()
    for u in used:
        v = u["v"]
        s = sets.setdefault(v["set"], dict(v=v, ev=OrderedDict(), speakers=OrderedDict()))
        s["ev"].setdefault(u["event"], OrderedDict())[u["r"]["asset_name"]] = 1
        s["speakers"][u["r"]["asset_name"].split("_")[0]] = 1
    pos = profiles_of_set()
    names = list_entries(vs) + list(sets)
    vs[:] = ["%d=%s" % (i, n) for i, n in enumerate(names, 1)] + [""]
    at = index_of(secs, "Profiles")
    for name, s in sets.items():
        v = s["v"]
        body = ["; Tiberium Wars %s (%s): %s; serves %s" % (v["unit"], ",".join(s["speakers"]), v["note"], ", ".join(pos[name])),
                "Speaker=" + ",".join(s["speakers"]), "Side=" + v["side"], "Level=1.0"]
        for ev, files in s["ev"].items():
            body.append("%s=%s" % (ev, ",".join(files)))
        secs.insert(at, [name, body]); at += 1
    # changed profiles
    for name, (units, add, evadd) in CHANGED.items():
        body = body_of(secs, name, profile=True)
        if units:
            set_key(body, "Units", units)
        cur = [t for t in get_key(body, "VoiceSets").split(",") if t and not t.startswith("TW_")]
        set_key(body, "VoiceSets", ",".join(cur + [t for t in add.split(",") if t]))
        evs = [e for e in get_key(body, "Events").split(",") if e and e not in EVENTS_REMOVED.get(name, ())]
        for e in filter(None, evadd.split(",")):
            if e not in evs:
                evs.append(e)
        if evs:
            set_key(body, "Events", ",".join(evs))
        if body and body[0].startswith(";") and "Tiberium Wars" not in body[0] and add:
            body[0] += "; Tiberium Wars voices added"
        elif body and body[0].endswith("; Tiberium Wars voices added") and not add:
            body[0] = body[0][:-len("; Tiberium Wars voices added")]
    # new profiles
    plist = list_entries(pl)
    at = index_of(secs, "Conversations")
    for name, units, setlist, ev, why in NEW:
        plist.append(name)
        secs.insert(at, [name, ["; " + why, "Units=" + units, "VoiceSets=" + setlist, "Events=" + ev, "Idle=no"]]); at += 1
    pl[:] = ["%d=%s" % (i, n) for i, n in enumerate(plist, 1)] + [""]
    open(DRAFT, "w", encoding="utf-8", newline="\n").write(write_ini(head, secs))
    return sets


def draft_units():
    head, secs = parse_ini(open(DRAFT, encoding="utf-8").read())
    return {name: get_key(body, "Units") for name, body in secs if get_key(body, "Units")}


# ------------------------------------------------------------------------------------------------- audition page
def patch_audition(tw_rows, sets):
    text = open(AUDITION, encoding="utf-8").read()
    i = text.index("const DATA = ") + len("const DATA = ")
    j = text.index(";\nconst REL = ", i)
    data = json.loads(text[i:j])
    data["rows"] = [r for r in data["rows"] if not (len(r) > 10 and r[10] == "CNC3")]
    for r in data["rows"]:
        if r[0] in REMAINING_RULES:
            r[1] = REMAINING_RULES[r[0]]
    for m in tw_rows:
        data["rows"].append([m["unit_or_pool"], m["rules_ids"], m["event"], m["condition"], m["voice_set"], m["source_rel_path"],
                             m["words"], m["duration_s"], m["why"], m["flags"], "CNC3"])
    head, secs = parse_ini(open(DRAFT, encoding="utf-8").read())
    plist = list_entries(body_of(secs, "Profiles"))
    profs = []
    for p in plist:
        b = body_of(secs, p, profile=True)
        why = b[0][1:].strip() if b and b[0].startswith(";") else ""
        sw = OrderedDict()
        for t in get_key(b, "VoiceSets").split(","):
            if t:
                k, _, w = t.partition(":")
                sw[k] = int(w or 1)
        profs.append([p, get_key(b, "Units").split(","), sw, why])
    data["profiles"] = profs
    for name, s in sets.items():
        v = s["v"]
        data["vs"][name] = [",".join(s["speakers"]), v["side"], "Tiberium Wars " + v["unit"] + ": " + v["note"]]
    for p in profs:
        for k in p[2]:
            data["vs"].setdefault(k, [k, "", ""])
    text = text[:i] + json.dumps(data, separators=(",", ":")) + text[j:]
    if "const REL3" not in text:
        text = text.replace('const PREL = "../../../../Chatter/";',
                            'const PREL = "../../../../Chatter/";\nconst REL3 = "../../../../Reference/Voices/CNC3/";', 1)
        text = text.replace(
            '<span id="status">',
            '<label><button id="pickbtn3" type="button">Choose the Tiberium Wars folder</button><input id="dir3" type="file" webkitdirectory directory multiple hidden></label>\n  <span id="status">', 1)
        text = text.replace("Voice sets ending in <code>_Veh</code> are the vehicle copies of infantry voices.</p>",
                            "Voice sets ending in <code>_Veh</code> are the vehicle copies of infantry voices. Voice sets starting with <code>TW_</code> are Command &amp; Conquer 3: Tiberium Wars unit voices (plain PCM WAVs): choose <code>C:\\Westwood\\SUN\\Reference\\Voices\\CNC3</code> with the second button to play their source files; their rows say which Tiberium Wars unit and event each line comes from.</p>", 1)
        text = text.replace("const files = new Map();", "const files = new Map();\nconst files3 = new Map();", 1)
        text = text.replace("function href(p){return REL + p.split", "function href(p,cat){return (cat===\"CNC3\"?REL3:REL) + p.split", 1)
        text = text.replace("async function play(path,row,then){\n  const f=files.get(path);",
                            "async function play(path,row,then,cat){\n  const f=(cat===\"CNC3\"?files3:files).get(path);", 1)
        text = text.replace('$("#status").textContent="Choose the Renegade folder first (or use the file link).";',
                            '$("#status").textContent=(cat==="CNC3"?"Choose the Tiberium Wars folder first":"Choose the Renegade folder first")+" (or use the file link).";', 1)
        text = text.replace("play(it[0],it[1],()=>setTimeout(next,gap));};next();}\n\n$(\"#pickbtn\")",
                            "play(it[0],it[1],()=>setTimeout(next,gap),it[2]);};next();}\n\n$(\"#pickbtn\")", 1)
        text = text.replace('$("#stop").onclick=stop;',
                            '$("#pickbtn3").onclick=()=>$("#dir3").click();\n'
                            '$("#dir3").onchange=e=>{files3.clear();for(const f of e.target.files){const parts=(f.webkitRelativePath||f.name).split("/");files3.set(parts.slice(1).join("/"),f);}\n'
                            '  const need=new Set(DATA.rows.filter(r=>r[10]==="CNC3").map(r=>r[5]));let have=0;need.forEach(p=>{if(files3.has(p))have++;});\n'
                            '  $("#status").textContent=have+" of "+need.size+" Tiberium Wars files found in the chosen folder."+(have<need.size?" Pick the folder that holds voice/ (Reference\\\\Voices\\\\CNC3).":"");\n'
                            '  $("#status").className=have?"ok":"";};\n'
                            '$("#stop").onclick=stop;', 1)
        text = text.replace("const need=new Set(DATA.rows.map(r=>r[5]));", "const need=new Set(DATA.rows.filter(r=>r[10]!==\"CNC3\").map(r=>r[5]));", 1)
        text = text.replace("(r[6]+\" \"+r[4]+\" \"+r[1]+\" \"+r[0]).toLowerCase()", "(r[6]+\" \"+r[4]+\" \"+r[1]+\" \"+r[0]+\" \"+r[8]).toLowerCase()", 1)
        text = text.replace("<a class='c' href='\"+href(r[5])+\"' title='\"+esc(r[5])+\"'>source</a>",
                            "<a class='c' href='\"+href(r[5],r[10])+\"' title='\"+esc(r[5])+\"'>source</a>", 1)
        text = text.replace("tr.querySelector(\"button.p\").onclick=()=>play(r[5],tr);tr.querySelector(\"button.pp\").onclick=()=>pplay(key,tr);items.push([r[5],tr]);",
                            "tr.querySelector(\"button.p\").onclick=()=>play(r[5],tr,null,r[10]);tr.querySelector(\"button.pp\").onclick=()=>pplay(key,tr);items.push([r[5],tr,r[10]]);", 1)
        text = text.replace("title='Play the Renegade source file'", "title='Play the source file'", 1)
        for needle in ("const REL3", "files3.set", "href(r[5],r[10])", "play(r[5],tr,null,r[10])", "it[2]);};next();}"):
            if needle not in text:
                raise SystemExit("audition page patch failed at " + needle)
    open(AUDITION, "w", encoding="utf-8", newline="\r\n").write(text)  # the page has CRLF line ends


# ------------------------------------------------------------------------------------------------- main
def main():
    units_before = draft_units()
    used, left = select()
    # mapping.csv: existing rows keep their order; the new column is Renegade for them
    old = list(csv.DictReader(open(MAPPING, encoding="utf-8-sig")))
    fields = [f for f in old[0].keys() if f != "source_catalogue"] + ["source_catalogue"]
    keep = []
    for r in old:
        if r.get("source_catalogue") == "CNC3":
            continue
        r["source_catalogue"] = r.get("source_catalogue") or "Renegade"
        if r["unit_or_pool"] in REMAINING_RULES:
            r["rules_ids"] = REMAINING_RULES[r["unit_or_pool"]]
        keep.append(r)
    base_units = {k: v for k, v in units_before.items()}
    for name, (units, add, ev) in CHANGED.items():
        if name in base_units and units:
            base_units[name] = units
    tw = mapping_rows(used, base_units)
    with open(MAPPING, "w", newline="", encoding="utf-8") as fh:
        w = csv.DictWriter(fh, fieldnames=fields, lineterminator="\n")
        w.writeheader()
        for r in keep + tw:
            w.writerow({k: r.get(k, "") for k in fields})
    sets = patch_ini(used)
    patch_audition(tw, sets)
    # credits list and the left-out list
    files = OrderedDict()
    for u in used:
        files[u["r"]["rel_path"]] = u["idx"]
    with open(SOURCES, "w", encoding="utf-8") as fh:
        fh.write("# Command & Conquer 3: Tiberium Wars files used by the unit chatter mapping (c) Electronic Arts, used non-commercially.\n")
        fh.write("# Columns: catalogue WAV (relative to C:\\Westwood\\SUN\\Reference\\Voices\\CNC3) | game audio asset | archive under the install | stream file in the archive\n")
        for p, ix in sorted(files.items()):
            fh.write("%s | AudioFile:%s | %s | %s\n" % (p, ix["asset_name"], ix["archive"], ix["cdata"]))
    with open(LEFTOUT, "w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh, lineterminator="\n")
        w.writerow(["voice_set", "asset_name", "tw_event", "words", "reason"])
        w.writerows(left)
    # summary
    from collections import Counter
    print("mapping rows added:", len(tw), " distinct lines:", len(files), " left out:", len(left))
    print("rows by event:", dict(Counter(r["event"] for r in tw).most_common()))
    uniq = {(u["v"]["set"], u["r"]["asset_name"], u["event"]) for u in used}
    print("set lines by event:", dict(Counter(e for s, a, e in uniq).most_common()))
    for name, s in sets.items():
        print("  %-24s %s" % (name, {e: len(f) for e, f in s["ev"].items()}))


if __name__ == "__main__":
    main()
