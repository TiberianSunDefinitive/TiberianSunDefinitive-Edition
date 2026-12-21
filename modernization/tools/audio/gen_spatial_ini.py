"""Writes SPATIAL.INI for the ambient layer from the unit table below and the measured
loudness in audio_library/renegade/trims.tsv. Re-run after changing the table.
The Volume of each profile evens out Renegade's uneven levels at playback; no file is changed.
"""
import argparse
import os
import sys

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(TOOLS_DIR))
try:
    import sunpaths  # noqa: E402
except Exception:
    sunpaths = None

DEFAULT_DEV = sunpaths.DEV if sunpaths else r"F:\SUN-DEV"
DEFAULT_DIST = sunpaths.DIST if sunpaths else r"C:\Westwood\SUN-dist"
GAME = sunpaths.GAME if sunpaths else r"C:\Westwood\SUN"
LIB = os.path.join(DEFAULT_DEV, "modernization", "audio_library", "renegade")
DEFAULT_OUT = os.path.join(DEFAULT_DIST, "_build", "spatial-261204", "SPATIAL.INI")
TARGET_DB = -22.0
WORLD_DB = -15.0

# The game's own sounds that are played from Renegade samples instead (chosen by the user from
# the "Weapons" tab of the associations sheet). Several names = one picked at random each time.
WORLD_SWAP = [
    ("120MMF", ["tank_medium_fire", "r1219_tank_light_fire"]),                 # tank and artillery cannons
    ("120MMX9", ["big_gun_fire", "r1219_mammothshot1"]),                    # heavy cannon
    ("CHAINGN1", ["minigun_fire"]),                   # vulcan cannons
    ("CHAINGN1@RaiderCannon", ["humveegun1"]),        # Nod attack buggy: Renegade's buggy uses the vehicle M60
    ("CHAINGN1@EliteRaiderCannon", ["humveegun1"]),
    ("INFGUN3", ["comfire2"]),                        # infantry rifles: one round per shot (rifle_fire is an automatic burst)
    ("GOSTGUN1", ["comfire2"]),                       # the other two [Minigun] reports
    ("SLVKGUN1", ["comfire2"]),
    ("TSGUN4", ["ceiling_turret_fire"]),              # Wolverine, drop pod
    ("CYGUN1", ["tailgun_fire"]),                     # Harpy: Renegade's aircraft tail gun
    ("CYGUN1@Vulcan3", ["gdi_apc_fire"]),             # Cyborg arm gun (Burst=3): a short vehicle machine-gun burst per report
    ("JUMPJET1", ["comfire"]),                        # jump jet infantry
    ("SILENCER", ["pistol_fire_silenced"]),           # sniper
    ("GUN18", ["wpistfire"]),                         # pistol
    ("RKETINF1", ["rocket_launcher_fire", "r1219_rocket_launcher_altfire"]),           # rocket infantry
    ("SAMSHOT1", ["sam_site_fire", "r1219_sam_fire_1"]),                  # SAMs
    ("GLNCH4", ["stationary_rocket_turret_fire"]), # RPG tower
    ("FLAMTNK1", ["tank_flame_fire"]),                # flame
    ("FLAMTNK1@ChemSpray", ["chemweapon_fire"]),      # SOUND@Weapon: that weapon alone
    ("FLAMTNK1@EliteChemSpray", ["chemweapon_fire"]),
    ("EXPNEW13", ["explodesmall1", "explodesmall2", "explodesmall6", "explodesmall9"]),
    ("EXPNEW05", ["explodesmall1", "explodesmall2", "explodesmall6", "explodesmall9"]),
    ("EXPNEW06", ["explodesmall1", "explodesmall2", "explodesmall6", "explodesmall9"]),
    ("EXPNEW07", ["explodemedium4", "explodemedium5", "explodemedium7"]),
    ("EXPNEW12", ["explodemedium4", "explodemedium5", "explodemedium7"]),
    ("EXPNEW14", ["explodemedium3lightdebris", "explodemedium4", "explodemedium7"]),
    ("EXPNEW15", ["explodemedium4", "explodemedium5", "explodemedium7"]),
    ("EXPNEW09", ["explodelarge2", "explodelarge9", "explodelarge10", "explodelarge13"]),
    ("EXPNEW10", ["explodelarge2", "explodelarge9", "explodelarge10", "explodelarge13"]),
    ("EXPNEW11", ["explodelarge2", "explodelarge7subbass", "explodelarge9", "explodelarge13"]),
    # Garrison sounds (YRPARITY.INI [AudioVisual] GarrisonEnterSound, GarrisonJoinSound, GarrisonLeaveSound):
    # SOUND@GarrisonEnter, @GarrisonJoin and @GarrisonLeave swap the stock sound for that cue only.
    ("GATEUP1@GarrisonEnter", 0.55, ["amb_slam1"]),
    ("SANDBAG1@GarrisonJoin", 0.45, ["metal_thunk_01", "metal_thunk_02"]),
    ("GATEDWN1@GarrisonLeave", 0.45, ["elev_doortech1"]),
    ("120MMF@155mm", 0.55, ["r1219_tank_light_fire"]),
    ("HEALER1@Heal", 0.60, ["healer1"]),
    ("DISC1@UCDiscLauncher", 0.60, ["CLICKY1"]),
    ("RKETINF1@DualRockets", 0.41, ["tank_stealth_fire"]),
    ("SSPLASH2@TibBomb", 0.67, ["explodetiberium"]),
    ("FIEND2@FiendShard", 0.60, ["renegade_sfx_tibautorifle_fire"]),
    ("LASTUR1@LaserFire2", 0.60, ["laser_rifle_fire_01"]),
    ("JUGGER1@Jugg90mm", 0.85, ["jugger2"]),
    # Transport load / unload / Carryall pickup & drop cues:
    ("SANDBAG1@TransportEnter", ["metal_thunk_01", "metal_thunk_02", "metal_thunk_03"]),
    ("GATEDWN1@TransportLeave", ["door_open_hydrolic", "elev_doortech1"]),
    ("GATEUP1@CarryallPickup", ["mgiantpist", "door_open_hydrolic"]),
    ("GATEDWN1@CarryallDrop", ["door_open_hydrolic", "metal_thunk_03"]),
    # Preserved live user tuning entries:
    ("120MMF@120mm", 0.55, ["r1219_tank_light_fire"]),
    ("120MMF@90mm", 0.55, ["tank_medium_fire"]),
    ("RKETINF1@BAZOOKA", 0.41, ["rocket_launcher_fire"]),
    ("RKETINF1@UCRocketLauncher", 0.41, ["rocket_launcher_fire"]),
    ("RKETINF1@UCRocketLauncherE", 0.41, ["rocket_launcher_fire"]),
]

# Rapid-fire weapons heard as one sustained loop while they keep firing: (sound, loop sample,
# most game frames between shots, level scale, optional shot sample played over the loop on each
# volley, its level scale). The scale sits under the loudness match because a loop never pauses.
WORLD_LOOP = [
    ("CHAINGN1@VulcanTower", "minigun_loop", 10, 0.7, "minigun_fire", 0.8),   # Component Tower Vulcan (Definitive ROF 6: 7-9 frames): barrel spin plus the rounds
    ("CHAINGN1@RaiderCannon", "buggygun_loop", 8, 0.7),  # Nod Attack Buggy (Definitive ROF 3: 3-5 frames); make_buggy_loop.py
    ("LASTUR1@LaserFire2", "laserchaingun_fire", 10, 0.42),  # Preserved live user Laser Tower loop
]

# type: (loop sample, start sample, stop sample, pitch, priority)
UNITS = {
    "4TNK": ("tank_mammoth_idle", "tank_mammoth_start", "tank_mammoth_stop", 1.00, 70),
    "TTNK": ("tank_medium_idle", "tank_medium_start", "tank_medium_stop", 1.00, 60),
    "STNK": ("tank_stealth_idle", "tank_stealth_start", "tank_stealth_stop", 1.00, 55),
    "FLMTNK": ("tank_flame_idle", "tank_flame_start", "tank_flame_stop", 1.00, 60),
    "ART2": ("tank_light_loop_1", "tank_light_start", "tank_light_stop", 1.00, 55),
    "SONIC": ("medtankloop1", "tank_medium_start", "tank_medium_stop", 0.85, 60),
    "MOBILEMP": ("tank_light_loop_1", "tank_light_start", "tank_light_stop", 0.95, 55),
    "CMOBILEMP": ("tank_light_loop_1", "tank_light_start", "tank_light_stop", 0.95, 55),
    "APC": ("gdi_apc_idle", "gdi_apc_start", "gdi_apc_stop", 1.00, 55),
    "SAPC": ("nod_apc_idle", "nod_apc_start", "nod_apc_stop", 1.00, 55),
    "SUBTANK": ("tank_flame_idle", "tank_flame_start", "tank_flame_stop", 0.95, 55),
    "BGGY": ("nod_buggy_idle", "nod_buggy_start", "nod_buggy_stop", 1.00, 50),
    "BIKE": ("recon_bike_idle", "recon_bike_start", "recon_bike_stop", 1.00, 50),
    "HARV": ("harvester_idle_01", "harvester_start", "harvester_stop", 1.00, 60),
    "HORV": ("harvester_idle_01", "harvester_start", "harvester_stop", 1.00, 60),
    "WEED": ("harvester_idle_01", "harvester_start", "harvester_stop", 0.85, 60),
    "MCV": ("truck_idle", "truck_start", "truck_stop", 0.75, 65),
    "NMCV": ("truck_idle", "truck_start", "truck_stop", 0.75, 65),
    "MOBWARG": ("truck_idle", "truck_start", "truck_stop", 0.75, 65),
    "MOBWARN": ("truck_idle", "truck_start", "truck_stop", 0.75, 65),
    "GEXC": ("truck_idle", "truck_start", "truck_stop", 0.90, 55),
    "NEXC": ("truck_idle", "truck_start", "truck_stop", 0.90, 55),
    "LPST": ("truck_idle", "truck_start", "truck_stop", 1.00, 50),
    "NLPST": ("truck_idle", "truck_start", "truck_stop", 1.00, 50),
    "SGEN": ("truck_idle", "truck_start", "truck_stop", 1.00, 50),
    "ICBM": ("truck_idle", "truck_start", "truck_stop", 0.95, 50),
    "TRUCKA": ("truck_idle", "truck_start", "truck_stop", 1.00, 45),
    "TRUCKB": ("truck_idle", "truck_start", "truck_stop", 0.95, 45),
    "REPAIR": ("humveeloop1", "humveestart1", "humveestop1", 1.00, 50),
    "CAR": ("humveeloop1", "jeepstart1", "", 1.10, 40),
    "PICK": ("humveeloop1", "jeepstart1", "", 1.05, 40),
    "WINI": ("humveeloop1", "jeepstart1", "", 0.95, 40),
    "BUS": ("humveeloop1", "jeepstart1", "", 0.90, 40),
    # hover and drones (no ground layer)
    "HVR": ("hover_loop", "hover_start", "hover_stop", 1.00, 55),
    "LIMPET": ("hover_loop", "", "", 1.40, 35),
    "GHUNTER": ("hover_loop", "", "", 1.40, 45),
    "NHUNTER": ("hover_loop", "", "", 1.40, 45),
    # aircraft
    "ORCA": ("orca_loop", "orca_start", "orca_stop", 1.00, 60),
    "ORCAB": ("orca_loop", "orca_start", "orca_stop", 0.85, 62),
    "FIREHAWK": ("aircraft_jet_a10_loop_1", "aircraft_jet_a10_start", "aircraft_jet_a10_stop", 1.10, 62),
    "ORCATRAN": ("orca_loop", "orca_start", "orca_stop", 0.75, 62),
    "TRNSPORT": ("heli_chinook_loop_1", "heli_chinook_start", "heli_chinook_stop", 1.00, 65),
    "DSHP": ("c130_loop", "c130_start", "c130_stop", 1.00, 68),
    "APACHE": ("apache_loop", "apache_start_01", "apache_engine_stop_1", 1.00, 60),
    "SCRIN": ("aircraft_jet_a10_loop_1", "aircraft_jet_a10_start", "aircraft_jet_a10_stop", 1.00, 62),
    "DPOD": ("aircraft_jet_a10_loop_1", "", "", 1.35, 50),
    # support power aircraft (plan-support-powers.md): the loops of the craft they are drawn as
    "ORCASTRK": ("orca_loop", "orca_start", "orca_stop", 1.00, 60),
    "BSHESTRK": ("aircraft_jet_a10_loop_1", "aircraft_jet_a10_start", "aircraft_jet_a10_stop", 1.00, 62),
    "BSHESEED": ("apache_loop", "apache_start_01", "apache_engine_stop_1", 1.00, 60),
}

# Kind of each type that is not a plain tracked vehicle: W wheeled, H rotorcraft, J jet, "" none.
KIND = {"HVR": "", "LIMPET": "", "GHUNTER": "", "NHUNTER": "", "ORCA": "H", "ORCAB": "H", "FIREHAWK": "J", "ORCATRAN": "H",
        "TRNSPORT": "H", "APACHE": "H", "DSHP": "J", "SCRIN": "J", "DPOD": "J",
        "ORCASTRK": "H", "BSHESTRK": "J", "BSHESEED": "H"}
# Engine samples used only by aircraft: wider pitch and level swing with speed, longer reach, so a
# hovering craft is low and slow and one at full speed is high and loud.
AIR_LOOPS = {"orca_loop", "heli_chinook_loop_1", "c130_loop", "apache_loop", "aircraft_jet_a10_loop_1"}

# Types that burrow: the profile heard (by their own side) while they are underground.
UNDER = {"SAPC": "Rumble", "SUBTANK": "Rumble"}

# Walkers: type -> (step profile, pitch, level, accent profile)
WALKERS = {
    "SMECH": ("Step_TW_Avatar", 1.25, 0.85, "Accent_TW_AvatarGear"),
    "MMCH": ("Step_TW_Jugg", 0.90, 1.00, "Accent_TW_JuggServo"),
    "JUGG": ("Step_TW_Jugg", 0.78, 1.15, "Accent_TW_JuggServo"),
    "HMEC": ("Step_TW_Tripod", 0.72, 1.30, "Accent_Hydraulic"),
    "DEFENDER": ("Step_TW_Tripod", 0.72, 1.30, "Accent_Hydraulic"),
    "REAPER": ("Step_TW_Tripod", 0.95, 0.90, "Accent_TW_AvatarGear"),
}

# Keys every environment bed shares (a second to fade in or out, steady pitch, no Doppler); env() lets a
# profile's own keys replace them.
ENV_KEYS = ["VolumeMin=1.0", "PitchJitter=0.02", "Falloff=320", "Doppler=0", "FadeIn=1000", "FadeOut=1200"]


def env(*keys):
    own = {k.split("=")[0] for k in keys}
    return list(keys) + [k for k in ENV_KEYS if k.split("=")[0] not in own]

# Named profiles the ambience code asks for directly: name -> (sample, loop, level scale, keys)
NAMED = {
    "Rumble": ("exterior_rumble_01", True, 0.9, ["Cutoff=500", "VolumeMin=0.6", "Range=500", "Falloff=220", "Doppler=0", "Priority=50", "FadeIn=600", "FadeOut=800"]),
    "Surface_Break": ("earthquake_large_01", False, 0.9, ["EchoMs=250", "EchoLevel=0.3", "VolumeMin=1.0", "Range=600", "Falloff=260", "Doppler=0", "Priority=55", "FadeIn=0", "FadeOut=200"]),
    "Harvester_Dock": ("harvester_refinery_attach_01", False, 0.8, ["VolumeMin=1.0", "Range=400", "Falloff=200", "Doppler=0", "Priority=45", "FadeIn=0", "FadeOut=150"]),
    "Work_Harvest": ("harvester_tiberium_scratch_01", True, 0.7, ["VolumeMin=1.0", "Range=400", "Falloff=200", "Doppler=0", "Priority=40", "FadeIn=300", "FadeOut=400"]),
    "Column_Tank": ("ambtank", True, 0.8, ["Bass=3", "Spread=0.6", "VolumeMin=0.5", "PitchMin=0.95", "PitchMax=1.05", "Range=700", "Falloff=280", "Doppler=0", "Priority=45", "FadeIn=800", "FadeOut=1000"]),
    "Column_Heli": ("ambheli1", True, 0.8, ["Spread=0.6", "VolumeMin=0.7", "Range=700", "Falloff=280", "Doppler=0", "Priority=45", "FadeIn=800", "FadeOut=1000"]),
    "Jet_Pack": ("flamethrower_pilot", True, 0.7, ["VolumeMin=1.0", "PitchJitter=0.05", "Range=350", "Falloff=170", "Doppler=0", "Priority=35", "FadeIn=200", "FadeOut=300"]),
    "Jet_Burst": ("fire_steam_01", False, 0.7, ["VolumeMin=1.0", "PitchJitter=0.05", "Range=350", "Falloff=170", "Doppler=0", "Priority=36", "FadeIn=0", "FadeOut=150"]),
    "Accent_Brake": ("air_brake_release_1b", False, 0.8, ["VolumeMin=1.0", "PitchJitter=0.05", "Range=300", "Falloff=150", "Doppler=0", "Priority=30", "FadeIn=0", "FadeOut=100"]),
    "Accent_Hydraulic": ("door_open_hydrolic", False, 0.8, ["VolumeMin=1.0", "PitchJitter=0.05", "Range=300", "Falloff=150", "Doppler=0", "Priority=30", "FadeIn=0", "FadeOut=100"]),
    "Accent_Servo": ("nod_apc_turret", False, 0.8, ["Slice=260", "VolumeMin=1.0", "PitchJitter=0.06", "Range=300", "Falloff=140", "Doppler=0", "Priority=30", "FadeIn=20", "FadeOut=80"]),
    "Accent_Piston": ("mgiantpist", False, 0.8, ["Slice=380", "VolumeMin=1.0", "PitchMin=0.88", "PitchMax=0.96", "PitchJitter=0.04", "Range=330", "Falloff=155", "Doppler=0", "Priority=31", "FadeIn=20", "FadeOut=90"]),
    # cyborg drive: a slice of a turret servo motor or a hydraulic ram on every stride
    "Step_CyborgDrive": (["nod_apc_turret", "gdi_apc_turret", "door_open_hydrolic"], False, 0.75, ["Slice=240", "HighPass=90", "VolumeMin=1.0", "PitchMin=1.05", "PitchMax=1.05", "PitchJitter=0.07", "Range=300", "Falloff=150", "Doppler=0", "Priority=31", "FadeIn=15", "FadeOut=70"]),
    "Step_CyborgHeavyDrive": (["mgiantpist", "door_open_hydrolic"], False, 0.8, ["Slice=320", "Bass=2", "VolumeMin=1.0", "PitchMin=0.92", "PitchMax=0.92", "PitchJitter=0.05", "Range=330", "Falloff=155", "Doppler=0", "Priority=32", "FadeIn=20", "FadeOut=90"]),
    # veinhole monster: idle loop on the ambient layer; hurt, death and cry at the Effects volume
    "Veinhole_Idle": ("alien_loop", True, 0.45, ["Bass=3", "Cutoff=1800", "VolumeMin=1.0", "PitchMin=0.6", "PitchMax=0.6", "PitchJitter=0.02", "Range=350", "Falloff=180", "Doppler=0", "Priority=26", "FadeIn=1500", "FadeOut=1500"]),
    "Veinhole_Hurt": (["ricoflsh1", "ricoflsh2", "ricoflsh3"], False, 0.55, ["Effect=yes", "Bass=2", "VolumeMin=1.0", "PitchMin=0.6", "PitchMax=0.6", "PitchJitter=0.08", "Range=500", "Falloff=220", "Doppler=0", "Priority=40", "FadeIn=0", "FadeOut=120"]),
    "Veinhole_Die": ("explodetiberium", False, 0.8, ["Effect=yes", "Bass=3", "VolumeMin=1.0", "PitchMin=0.8", "PitchMax=0.8", "PitchJitter=0.03", "Range=800", "Falloff=300", "Doppler=0", "Priority=55", "FadeIn=0", "FadeOut=300"]),
    "Veinhole_Cry": (["mutant_death01", "mutant_death02", "mutant_death03", "mutant_death04"], False, 0.6, ["Effect=yes", "Bass=3", "Cutoff=3000", "EchoMs=200", "EchoLevel=0.3", "VolumeMin=1.0", "PitchMin=0.5", "PitchMax=0.5", "PitchJitter=0.04", "Range=800", "Falloff=300", "Doppler=0", "Priority=54", "FadeIn=0", "FadeOut=300"]),
    "Idle_Cyborg": ("rmtncomp1", False, 0.35, ["Slice=650", "Cutoff=3500", "VolumeMin=1.0", "PitchJitter=0.04", "Range=260", "Falloff=120", "Doppler=0", "Priority=22", "FadeIn=120", "FadeOut=220"]),
    "Idle_CyborgHeavy": (["mgiantpist", "rmtncomp2"], False, 0.32, ["Slice=650", "Cutoff=2800", "VolumeMin=1.0", "PitchMin=0.88", "PitchMax=0.94", "PitchJitter=0.03", "Range=280", "Falloff=130", "Doppler=0", "Priority=24", "FadeIn=120", "FadeOut=220"]),
    # weather and map events (phase 5); beds sit at the middle of the view and are not dulled by the weather
    "Rain_Bed": (["rain1", "rain2", "rain3", "rain4", "rain5", "rain6"], True, 0.6, ["VolumeMin=0.3", "PitchJitter=0", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=30", "FadeIn=2000", "FadeOut=2500", "Flat=yes", "NoMuffle=yes"]),
    "Wind_Bed": ("wind01", True, 0.7, ["VolumeMin=0.2", "PitchJitter=0", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=32", "FadeIn=2000", "FadeOut=2500", "Flat=yes", "NoMuffle=yes"]),
    "Blizzard_Bed": ("wind01", True, 0.7, ["VolumeMin=0.2", "PitchMin=1.15", "PitchMax=1.25", "PitchJitter=0", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=32", "FadeIn=2000", "FadeOut=2500", "Flat=yes", "NoMuffle=yes"]),
    "Ion_Bed": ("wndrumble1", True, 0.6, ["VolumeMin=1.0", "PitchJitter=0", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=32", "FadeIn=2500", "FadeOut=3000", "Flat=yes", "NoMuffle=yes"]),
    "Ion_Crackle": (["raveshaw_electricity_1", "raveshaw_electricity_2", "monitor_static1", "monitor_static2", "monitor_static3"], False, 0.5, ["VolumeMin=1.0", "PitchJitter=0.08", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=38", "FadeIn=0", "FadeOut=200", "Flat=yes", "NoMuffle=yes"]),
    "Thunder_Roll": (["thunder01", "thunder02", "thunder03", "thunder04", "thunder05", "thunder06"], False, 0.6, ["Cutoff=5000", "EchoMs=450", "EchoLevel=0.3", "VolumeMin=1.0", "PitchJitter=0.06", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=40", "FadeIn=0", "FadeOut=400", "Flat=yes", "NoMuffle=yes"]),
    # base activity (phase 6)
    "Base_Turret": ("sam_site_turn", True, 0.7, ["VolumeMin=1.0", "Range=400", "Doppler=0", "Priority=42", "FadeIn=120", "FadeOut=250"]),
    "Base_Factory": ("machine_compressor_looped", True, 0.6, ["VolumeMin=1.0", "Range=400", "Doppler=0", "Priority=38", "FadeIn=800", "FadeOut=1000"]),
    "Base_Damage": (["elec_damageloop1", "elec_damageloop2", "elec_damageloop3a", "elec_damageloop4"], True, 0.5, ["HighPass=200", "VolumeMin=1.0", "Range=400", "Doppler=0", "Priority=34", "FadeIn=400", "FadeOut=600"]),
    "Base_Power": ("pplant_fan", True, 0.5, ["VolumeMin=1.0", "Range=350", "Doppler=0", "Priority=30", "FadeIn=1000", "FadeOut=1200"]),
    "Base_Refinery": ("refinery_caliper_move_01", True, 0.6, ["VolumeMin=1.0", "Range=400", "Doppler=0", "Priority=40", "FadeIn=300", "FadeOut=500"]),
    "Base_PowerDown": ("amb_powerdown", False, 0.7, ["VolumeMin=1.0", "Range=4000", "Doppler=0", "Priority=50", "FadeIn=0", "FadeOut=300", "Flat=yes", "NoMuffle=yes"]),
    "Collapse": ("x5a_bcollapse", False, 0.9, ["Bass=3", "EchoMs=300", "EchoLevel=0.3", "VolumeMin=1.0", "Range=800", "Falloff=320", "Doppler=0", "Priority=58", "FadeIn=0", "FadeOut=300"]),
    # environment (b52): beds placed where the terrain is; *_loop files are seamless loops made by make_env_loops.py
    "Env_Shore": (["amb_waterby1", "amb_waterby2_loop"], True, 1.0, env("HighPass=120", "Spread=0.5", "Range=700", "Priority=24")),
    "Env_River": (["wriver1", "wriververb1"], True, 1.3, env("HighPass=100", "Spread=0.4", "Range=700", "Priority=26")),
    "Env_Sea": ("amb_water_st_loop", True, 0.9, env("Cutoff=3000", "Spread=0.7", "PitchMin=0.9", "PitchMax=0.9", "Range=800", "Priority=20")),
    "Env_Surf": ("ocean_heavy_surf_02", True, 0.9, env("Cutoff=4000", "Spread=0.7", "Range=900", "Priority=20")),
    "Env_Fall": (["waterfall_large_01_loop", "waterf2"], True, 1.4, env("Bass=2", "Spread=0.4", "Range=1100", "Priority=30")),
    "Env_Tiberium": ("ambtiberium2_loop", True, 1.0, env("VolumeMin=0.6", "PitchMin=1.06", "PitchMax=0.94", "Spread=0.5", "Range=600", "Priority=24")),
    "Env_TiberiumBlue": ("ambtiberiumchamber", True, 1.0, env("VolumeMin=0.6", "PitchMin=1.0", "PitchMax=0.88", "Spread=0.5", "Range=600", "Priority=24")),
    "Env_Vein": (["slow_thick_bubble_01_loop", "slow_thick_bubble_02_loop", "moderate_thin_bubble_01"], True, 0.8, env("Bass=2", "Spread=0.4", "Range=550", "Priority=22")),
    "Env_Veinhole": ("ambliquidtiberium_loop", True, 0.9, env("Bass=4", "Cutoff=2500", "PitchMin=0.75", "PitchMax=0.75", "Range=750", "Priority=28")),
    "Env_Flora": ("ambtiberiumgas", True, 0.9, env("Spread=0.3", "Range=500", "Priority=20")),
    "Env_Mold": ("amb_steam_loop", True, 0.7, env("HighPass=300", "Cutoff=6000", "Spread=0.5", "Range=450", "Priority=18")),
    "Env_Flies": ("amb_flies1_loop", True, 0.8, env("Spread=0.3", "Range=400", "Priority=16")),
    "Env_TibRad": ("tib_geiger_loop", True, 0.90, env("HighPass=120", "VolumeMin=0.70", "PitchMin=1.04", "PitchMax=0.96", "Spread=0.4", "Range=480", "Falloff=220", "Priority=28")),
    "Env_ChemRad": ("amb_nod_chem_loop", True, 0.80, env("HighPass=100", "Spread=0.4", "Range=460", "Falloff=210", "Priority=26")),
    "Env_Swamp": (["ambliquidtiberium_loop", "slow_thick_bubble_01_loop"], True, 0.72, env("Bass=2", "Cutoff=3200", "Spread=0.5", "Range=520", "Priority=22")),
    "Env_Cave": (["re_drips_loop", "amb_cave_loop"], True, 0.80, env("EchoMs=320", "EchoLevel=0.35", "Spread=0.5", "Range=600", "Priority=25")),
    "Env_TreesDay": ("amb_trees_day_loop", True, 0.68, env("HighPass=180", "Spread=0.6", "Range=520", "Priority=16")),
    "Env_TreesNight": ("amb_crickets_loop", True, 0.65, env("HighPass=300", "Cutoff=7000", "Spread=0.6", "Range=520", "Priority=16")),
    "Env_Ice": ("wndcold_loop", True, 0.55, env("HighPass=120", "Cutoff=5000", "Spread=0.7", "Range=650", "Priority=14")),
    "Env_Sand": ("wnddes_loop", True, 0.55, env("HighPass=120", "Cutoff=4500", "Spread=0.7", "Range=650", "Priority=14")),
    "Env_Gulls": ("ambgull_loop", True, 0.58, env("HighPass=250", "Spread=0.6", "Range=550", "Priority=17")),
    # TW mechs
    "Step_TW_Avatar": (["tw_avatar_step_a", "tw_avatar_step_b", "tw_avatar_step_c", "tw_avatar_step_d", "tw_avatar_step_e", "tw_avatar_step_f"], False, 0.95, ["Bass=3", "EchoMs=140", "EchoLevel=0.22", "VolumeMin=1.0", "PitchJitter=0.06", "Range=360", "Falloff=175", "Doppler=0", "Priority=34", "FadeIn=0", "FadeOut=90"]),
    "Step_TW_Jugg": (["tw_juggernaut_step_a", "tw_juggernaut_step_b", "tw_juggernaut_step_c", "tw_juggernaut_step_d", "tw_juggernaut_step_e", "tw_juggernaut_step_f"], False, 1.0, ["Bass=4", "EchoMs=160", "EchoLevel=0.25", "VolumeMin=1.0", "PitchJitter=0.05", "Range=400", "Falloff=190", "Doppler=0", "Priority=36", "FadeIn=0", "FadeOut=100"]),
    "Step_TW_Tripod": (["tw_tripod_step_a", "tw_tripod_step_b", "tw_tripod_step_c", "tw_tripod_step_d", "tw_tripod_step_e", "tw_tripod_step_f"], False, 1.0, ["Bass=4", "EchoMs=180", "EchoLevel=0.25", "VolumeMin=1.0", "PitchJitter=0.05", "Range=440", "Falloff=210", "Doppler=0", "Priority=38", "FadeIn=0", "FadeOut=110"]),
    "Accent_TW_AvatarGear": (["tw_avatar_gear_a", "tw_avatar_gear_b", "tw_avatar_gear_c", "tw_avatar_gear_d"], False, 0.72, ["HighPass=90", "VolumeMin=1.0", "PitchJitter=0.05", "Range=320", "Falloff=155", "Doppler=0", "Priority=30", "FadeIn=0", "FadeOut=90"]),
    "Accent_TW_JuggServo": (["tw_juggernaut_servo_a", "tw_juggernaut_servo_b", "tw_juggernaut_servo_c", "tw_juggernaut_servo_d"], False, 0.75, ["HighPass=80", "VolumeMin=1.0", "PitchJitter=0.05", "Range=340", "Falloff=165", "Doppler=0", "Priority=31", "FadeIn=0", "FadeOut=90"]),
    "Idle_TW_Avatar": (["tw_avatar_idle_a", "tw_avatar_idle_b", "tw_avatar_idle_c", "tw_avatar_idle_d"], False, 0.50, ["Bass=2", "Cutoff=4200", "VolumeMin=1.0", "PitchJitter=0.04", "Range=320", "Falloff=155", "Doppler=0", "Priority=28", "FadeIn=30", "FadeOut=140"]),
    "Idle_TW_Mammoth": (["tw_mammoth_idle_a", "tw_mammoth_idle_b", "tw_mammoth_idle_c", "tw_mammoth_idle_d"], False, 0.50, ["Bass=3", "Cutoff=3600", "VolumeMin=1.0", "PitchJitter=0.04", "Range=350", "Falloff=170", "Doppler=0", "Priority=28", "FadeIn=30", "FadeOut=140"]),
    # destruction, impacts, fires, cook-offs
    "Collapse_Stone": ("bldg_collapse_stone", False, 1.0, ["Effect=yes", "Bass=4", "EchoMs=320", "EchoLevel=0.35", "VolumeMin=1.0", "PitchJitter=0.05", "Range=1100", "Falloff=420", "Doppler=0", "Priority=62", "FadeIn=0", "FadeOut=320"]),
    "Collapse_Metal": ("bldg_collapse_metal", False, 0.95, ["Effect=yes", "Bass=3", "EchoMs=280", "EchoLevel=0.30", "VolumeMin=1.0", "PitchJitter=0.05", "Range=1050", "Falloff=400", "Doppler=0", "Priority=61", "FadeIn=0", "FadeOut=300"]),
    "Rubble_Settle": ("bldg_rubble_settle", False, 0.65, ["Effect=yes", "Cutoff=6000", "VolumeMin=1.0", "PitchJitter=0.08", "Range=850", "Falloff=340", "Doppler=0", "Priority=48", "FadeIn=20", "FadeOut=240"]),
    "Topple_Creak": ("bldg_topple_creak", False, 0.72, ["Effect=yes", "HighPass=120", "VolumeMin=1.0", "PitchJitter=0.06", "Range=800", "Falloff=320", "Doppler=0", "Priority=52", "FadeIn=20", "FadeOut=220"]),
    "Veh_HullBuckle": ("veh_hull_buckle", False, 0.80, ["Effect=yes", "Bass=3", "VolumeMin=1.0", "PitchJitter=0.08", "Range=750", "Falloff=300", "Doppler=0", "Priority=54", "FadeIn=0", "FadeOut=180"]),
    "Veh_TurretPop": ("veh_turret_pop", False, 0.88, ["Effect=yes", "Bass=3", "EchoMs=220", "EchoLevel=0.28", "VolumeMin=1.0", "PitchJitter=0.06", "Range=900", "Falloff=360", "Doppler=0", "Priority=56", "FadeIn=0", "FadeOut=220"]),
    "Air_SpiralWhine": ("air_spiral_whine", True, 0.78, ["Effect=yes", "VolumeMin=1.0", "PitchMin=0.90", "PitchMax=1.28", "PitchJitter=0.05", "Range=1100", "Falloff=380", "Doppler=0.04", "Priority=58", "FadeIn=80", "FadeOut=160"]),
    "Air_CrashGround": ("air_crash_ground", False, 1.0, ["Effect=yes", "Bass=4", "EchoMs=320", "EchoLevel=0.35", "VolumeMin=1.0", "PitchJitter=0.05", "Range=1200", "Falloff=440", "Doppler=0", "Priority=64", "FadeIn=0", "FadeOut=320"]),
    "Air_CrashWater": ("air_crash_water", False, 0.95, ["Effect=yes", "Bass=3", "EchoMs=260", "EchoLevel=0.28", "VolumeMin=1.0", "PitchJitter=0.06", "Range=1050", "Falloff=400", "Doppler=0", "Priority=60", "FadeIn=0", "FadeOut=280"]),
    "Fire_Small": ("fire_small_loop", True, 0.45, ["HighPass=180", "Cutoff=7000", "VolumeMin=1.0", "PitchJitter=0.04", "Range=420", "Falloff=180", "Doppler=0", "Priority=28", "FadeIn=500", "FadeOut=800"]),
    "Fire_Wreck": ("fire_wreck_loop", True, 0.58, ["Bass=2", "Cutoff=6500", "VolumeMin=1.0", "PitchJitter=0.04", "Range=520", "Falloff=220", "Doppler=0", "Priority=32", "FadeIn=400", "FadeOut=900"]),
    "Cookoff_Elec": (["elec_cookoff_a", "elec_cookoff_b"], False, 0.65, ["Effect=yes", "HighPass=160", "VolumeMin=1.0", "PitchJitter=0.08", "Range=700", "Falloff=280", "Doppler=0", "Priority=46", "FadeIn=0", "FadeOut=150"]),
    "Cookoff_Tib": ("tib_cookoff", False, 0.72, ["Effect=yes", "Bass=2", "VolumeMin=1.0", "PitchJitter=0.06", "Range=750", "Falloff=300", "Doppler=0", "Priority=48", "FadeIn=0", "FadeOut=200"]),
    "Imp_Metal": (["imp_metal_1", "imp_metal_2", "imp_metal_3"], False, 0.55, ["Effect=yes", "VolumeMin=1.0", "PitchJitter=0.08", "Range=650", "Falloff=260", "Doppler=0", "Priority=44", "FadeIn=0", "FadeOut=90", "Limit=4"]),
    "Imp_Concrete": (["imp_concrete_1", "imp_concrete_2"], False, 0.52, ["Effect=yes", "VolumeMin=1.0", "PitchJitter=0.08", "Range=600", "Falloff=240", "Doppler=0", "Priority=42", "FadeIn=0", "FadeOut=90", "Limit=4"]),
    "Imp_Laser": (["imp_laser_sizzle_1", "imp_laser_sizzle_2"], False, 0.48, ["Effect=yes", "HighPass=240", "VolumeMin=1.0", "PitchJitter=0.07", "Range=600", "Falloff=240", "Doppler=0", "Priority=43", "FadeIn=0", "FadeOut=100", "Limit=4"]),
    "Imp_Emp": ("imp_emp_crack", False, 0.62, ["Effect=yes", "HighPass=160", "VolumeMin=1.0", "PitchJitter=0.06", "Range=720", "Falloff=290", "Doppler=0", "Priority=48", "FadeIn=0", "FadeOut=130", "Limit=3"]),
    "Imp_Dirt": ("imp_dirt_thud", False, 0.48, ["Effect=yes", "Cutoff=4500", "VolumeMin=1.0", "PitchJitter=0.08", "Range=550", "Falloff=220", "Doppler=0", "Priority=40", "FadeIn=0", "FadeOut=80", "Limit=4"]),
    "Shell_Brass": (["shell_brass_1", "shell_brass_2"], False, 0.28, ["Effect=yes", "HighPass=1100", "VolumeMin=1.0", "PitchJitter=0.10", "Range=340", "Falloff=140", "Doppler=0", "Priority=28", "FadeIn=0", "FadeOut=60", "Limit=3"]),
    # mechanical, base, stealth, low-power
    "Turret_ServoLight": ("turret_servo_light", False, 0.38, ["Slice=280", "HighPass=120", "VolumeMin=1.0", "PitchJitter=0.06", "Range=400", "Falloff=175", "Doppler=0", "Priority=32", "FadeIn=15", "FadeOut=90"]),
    "Turret_ServoHeavy": ("turret_servo_heavy", False, 0.44, ["Slice=360", "HighPass=80", "VolumeMin=1.0", "PitchJitter=0.05", "Range=460", "Falloff=200", "Doppler=0", "Priority=34", "FadeIn=20", "FadeOut=110"]),
    "Deploy_Hydraulic": ("deploy_hydraulic", False, 0.58, ["Effect=yes", "VolumeMin=1.0", "PitchJitter=0.05", "Range=600", "Falloff=240", "Doppler=0", "Priority=44", "FadeIn=0", "FadeOut=120"]),
    "Base_StealthHum": ("stealth_hum_loop", True, 0.42, ["HighPass=100", "Cutoff=5000", "Spread=0.4", "VolumeMin=1.0", "PitchJitter=0.02", "Range=460", "Falloff=200", "Doppler=0", "Priority=32", "FadeIn=500", "FadeOut=700"]),
    "Base_LowPower": ("lowpower_hum_loop", True, 0.38, ["Cutoff=2200", "VolumeMin=1.0", "PitchJitter=0", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=36", "FadeIn=600", "FadeOut=800", "Flat=yes", "NoMuffle=yes"]),
    # atmosphere, ecology & distant battle
    "Weather_DustDevil": ("atmo_dustdevil_loop", True, 0.65, ["Cutoff=3800", "Spread=0.35", "VolumeMin=0.4", "PitchJitter=0.03", "Range=900", "Falloff=320", "Doppler=0.02", "Priority=38", "FadeIn=600", "FadeOut=800", "NoMuffle=yes"]),
    "Weather_AcidSizzle": ("atmo_acid_sizzle_loop", True, 0.40, ["HighPass=600", "Cutoff=7000", "VolumeMin=0.4", "PitchJitter=0", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=28", "FadeIn=1500", "FadeOut=1800", "Flat=yes", "NoMuffle=yes"]),
    "Weather_Sleet": ("atmo_sleet_loop", True, 0.46, ["HighPass=300", "VolumeMin=0.4", "PitchJitter=0", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=30", "FadeIn=1500", "FadeOut=2000", "Flat=yes", "NoMuffle=yes"]),
    "Weather_IonCharge": ("atmo_ion_charge_loop", True, 0.36, ["HighPass=120", "Cutoff=4200", "VolumeMin=0.5", "PitchJitter=0", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=30", "FadeIn=1500", "FadeOut=2000", "Flat=yes", "NoMuffle=yes"]),
    "Weather_DryThunder": (["atmo_dry_thunder_1", "atmo_dry_thunder_2"], False, 0.50, ["Cutoff=3600", "EchoMs=450", "EchoLevel=0.32", "VolumeMin=1.0", "PitchJitter=0.06", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=36", "FadeIn=0", "FadeOut=400", "Flat=yes", "NoMuffle=yes"]),
    "Env_DawnBirds": ("env_dawn_birds_loop", True, 0.44, env("HighPass=320", "Spread=0.6", "Range=620", "Priority=17")),
    "Env_RuinsCreak": (["env_ruins_creak_1", "env_ruins_creak_2"], False, 0.42, ["HighPass=140", "Cutoff=4800", "VolumeMin=1.0", "PitchJitter=0.08", "Range=480", "Falloff=220", "Doppler=0", "Priority=20", "FadeIn=30", "FadeOut=180"]),
    "Battle_Distant": ("battle_distant_loop", True, 0.42, ["Cutoff=1400", "Spread=0.65", "VolumeMin=0.25", "PitchJitter=0", "Range=4000", "Falloff=4000", "Doppler=0", "Priority=26", "FadeIn=1200", "FadeOut=1800", "Flat=yes", "NoMuffle=yes"]),
    # infantry micro-idles
    "Idle_Inf_Bolt": (["idle_inf_bolt", "idle_inf_load"], False, 0.34, ["HighPass=250", "VolumeMin=1.0", "PitchJitter=0.06", "Range=260", "Falloff=120", "Doppler=0", "Priority=20", "FadeIn=0", "FadeOut=80"]),
    "Idle_Inf_Radio": ("idle_inf_radio", False, 0.34, ["HighPass=300", "Cutoff=4200", "VolumeMin=1.0", "PitchJitter=0.05", "Range=260", "Falloff=120", "Doppler=0", "Priority=20", "FadeIn=0", "FadeOut=80"]),
    "Idle_Inf_Medic": ("idle_inf_medic", False, 0.34, ["HighPass=250", "VolumeMin=1.0", "PitchJitter=0.04", "Range=260", "Falloff=120", "Doppler=0", "Priority=20", "FadeIn=0", "FadeOut=80"]),
    "Idle_Inf_Mutant": ("idle_inf_mutant", False, 0.32, ["Cutoff=3600", "VolumeMin=1.0", "PitchJitter=0.07", "Range=260", "Falloff=120", "Doppler=0", "Priority=20", "FadeIn=20", "FadeOut=120"]),
    "Idle_Inf_Static": ("idle_inf_static", False, 0.28, ["HighPass=320", "Cutoff=4200", "VolumeMin=1.0", "PitchJitter=0.05", "Range=260", "Falloff=120", "Doppler=0", "Priority=20", "FadeIn=0", "FadeOut=80"]),
    "Idle_Inf_Servo": ("idle_inf_servo", False, 0.32, ["HighPass=180", "VolumeMin=1.0", "PitchJitter=0.05", "Range=260", "Falloff=120", "Doppler=0", "Priority=20", "FadeIn=0", "FadeOut=80"]),
}

# Surfaces with no single-step recording in Renegade: a step is cut at playback from the
# continuous surface sound (kind -> surface -> (sample, slice ms)).
SLICED = {
    "Step": {"Sand": ("sandtread", 240)},
    "Crawl": {"Sand": ("sandtread", 900)},
}


# Tone of particular engine samples: weight for the heavy ones, thinner for the light ones.
ENGINE_TONE = {
    "tank_mammoth_idle": ["Bass=4", "Cutoff=9000"],
    "truck_idle": ["Bass=2"],
    "harvester_idle_01": ["Bass=2"],
    "c130_loop": ["Bass=3"],
    "nod_buggy_idle": ["HighPass=100"],
    "recon_bike_idle": ["HighPass=100"],
    "humveeloop1": ["HighPass=100"],
    "hover_loop": ["HighPass=80"],
}

WHEELED = {"BGGY", "BIKE", "HARV", "HORV", "WEED", "LPST", "NLPST", "SGEN", "ICBM", "TRUCKA", "TRUCKB",
           "REPAIR", "CAR", "PICK", "WINI", "BUS"}

# Surface names must match ambience.cpp. Each kind lists the sample family used on that surface;
# where Renegade has none, the nearest one stands in.
SURFACES = ["Grass", "Dirt", "Mud", "Concrete", "Stone", "Metal", "Wood", "Snow", "Ice", "Water", "Tiberium", "Sand", "Vein"]
STEP = {"Grass": "stpgrw", "Dirt": "stpdrtw", "Mud": "stpmudw", "Concrete": "stpccw", "Stone": "stpsto",
        "Metal": "stpmtlw", "Wood": "stpwdw", "Snow": "stpsnoww", "Ice": "stpic", "Water": "stpwaw",
        "Tiberium": "stptib", "Sand": "stpdrtw", "Vein": "stpmudw"}
CRAWL = {"Grass": "crwlgrs", "Dirt": "crwldrt", "Mud": "crwlmud", "Concrete": "crwlcc", "Stone": "crwlcc",
         "Metal": "crwlmtl", "Wood": "crwlwd", "Snow": "crwlsnow", "Ice": "crwlice", "Water": "crwlmud",
         "Tiberium": "crwltib", "Sand": "crwldrt", "Vein": "crwlmud"}
TROOP = {"Grass": "amb_trooprun", "Dirt": "amb_trooprun", "Mud": "amb_trooprun",
         "Concrete": "amb_trooprunconc_verb", "Stone": "amb_trooprunston_verb", "Metal": "amb_trooprunmetl_verb",
         "Wood": "amb_trooprunwood_verb", "Snow": "amb_trooprunsnow_verb", "Ice": "amb_trooprunsnow_verb",
         "Water": "amb_trooprun", "Tiberium": "amb_trooprun", "Sand": "amb_trooprun", "Vein": "amb_trooprun"}
TREAD = {"Grass": "grasstread", "Dirt": "dirttread", "Mud": "mudtread", "Concrete": "concretetread",
         "Stone": "concretetread", "Metal": "metaltread", "Wood": "woodtread", "Snow": "icetread",
         "Ice": "icetread", "Water": "watertread", "Tiberium": "tiberiumtread", "Sand": "sandtread", "Vein": "mudtread"}
ROLL = {"Grass": "grassroll", "Dirt": "dirtroll", "Mud": "mudroll", "Concrete": "dirtroll", "Stone": "rokroll1",
        "Metal": "metalroll", "Wood": "woodroll", "Snow": "snowroll", "Ice": "iceroll", "Water": "waterroll",
        "Tiberium": "tiberiumroll", "Sand": "sandroll", "Vein": "mudroll"}

# Infantry whose steps or micro-idles differ: type -> (fixed step profile or "", pitch, level, accent, idle)
INFANTRY = {
    "E1": ("", 1.0, 1.0, "", "Idle_Inf_Bolt"),
    "E2": ("", 1.0, 1.0, "", "Idle_Inf_Bolt"),
    "E3": ("", 1.0, 1.0, "", "Idle_Inf_Bolt"),
    "SHOK": ("", 1.0, 1.0, "", "Idle_Inf_Static"),
    "MEDIC": ("", 1.0, 1.0, "", "Idle_Inf_Medic"),
    "ENGINEER": ("", 1.0, 1.0, "", "Idle_Inf_Radio"),
    "SPY": ("", 1.0, 0.9, "", "Idle_Inf_Radio"),
    "GHOST": ("", 1.0, 0.9, "", "Idle_Inf_Bolt"),
    "JUMPJET": ("", 1.0, 1.0, "", "Idle_Inf_Servo"),
    "SNIPER": ("", 1.0, 0.95, "", "Idle_Inf_Bolt"),
    "RMBO": ("", 1.0, 1.0, "", "Idle_Inf_Bolt"),
    "TRATOS": ("", 1.0, 0.9, "", "Idle_Inf_Mutant"),
    "UMAGON": ("", 1.0, 0.95, "", "Idle_Inf_Mutant"),
    "MUTANT": ("", 1.0, 1.0, "", "Idle_Inf_Mutant"),
    "MWMN": ("", 1.0, 1.0, "", "Idle_Inf_Mutant"),
    "HIJACKER": ("", 1.0, 0.95, "", "Idle_Inf_Radio"),
    "MHIJACKER": ("", 1.0, 0.95, "", "Idle_Inf_Mutant"),
    "CHAMSPY": ("", 1.0, 0.85, "", "Idle_Inf_Static"),
    "FLAMER": ("", 1.0, 1.0, "", "Idle_Inf_Servo"),
    "TIBTROOP": ("", 1.0, 1.0, "", "Idle_Inf_Static"),
    "CYBORG": ("Step_CyborgDrive", 0.90, 1.0, "Step_Cyborg", "Idle_Cyborg"),
    "HUEY": ("Step_CyborgDrive", 0.90, 1.0, "Step_Cyborg", "Idle_Cyborg"),
    "CYC2": ("Step_CyborgHeavyDrive", 0.78, 1.15, "Step_Heavy", "Idle_CyborgHeavy"),
    "DOGGIE": ("", 1.30, 0.8),
    "CIV1": ("", 1.0, 0.7), "CIV2": ("", 1.0, 0.7), "CIV3": ("", 1.0, 0.7),
    "CIV4": ("", 1.0, 0.7), "CIV5": ("", 1.0, 0.7), "CIV6": ("", 1.0, 0.7), "CTECH": ("", 1.0, 0.7, "", "Idle_Inf_Radio"),
}
FIXED_STEPS = {"Step_Cyborg": "stpmthw", "Step_Heavy": "metal_thunk_0"}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", default=DEFAULT_OUT, help="Destination SPATIAL.INI path (default: staged under dist/_build)")
    parser.add_argument("--lib-dir", default=LIB, help="Renegade audio_library directory containing trims.tsv")
    parser.add_argument("--game-dir", default=GAME, help="Game directory (for reference only)")
    args = parser.parse_args(argv)

    lib_dir = os.path.abspath(args.lib_dir)
    out_path = os.path.abspath(args.out)

    mean = {}
    with open(os.path.join(lib_dir, "trims.tsv"), encoding="ascii") as f:
        next(f)
        for line in f:
            p = line.rstrip("\n").split("\t")
            mean[p[0]] = float(p[2])

    def vol(sample, scale):
        g = 10 ** ((TARGET_DB - mean[sample]) / 20.0)
        return max(0.05, min(1.5, g)) * scale

    loops, shots, missing = {}, {}, []
    for loop, start, stop, pitch, prio in UNITS.values():
        for s in (loop, start, stop):
            if s and s not in mean:
                missing.append(s)
        if loop in mean:
            loops[loop] = max(prio, loops.get(loop, 0))
        for s in (start, stop):
            if s and s in mean:
                shots[s] = True
    if missing:
        print("MISSING SAMPLES:", sorted(set(missing)))

    out = []
    w = out.append
    w("; SPATIAL.INI -- profiles for the world (spatial) audio system and the ambient layer.")
    w("; Generated by modernization\\tools\\audio\\gen_spatial_ini.py; edit the table there, or tune here.")
    w(";")
    w("; A profile is a recipe for one world sound: which sample, whether it loops, how loud, how its")
    w("; pitch and volume follow the emitter's intensity (a vehicle's speed, 0..1), and how far away")
    w("; it can be heard. Samples are looked for in the Ambient folder first, then the mixfiles and")
    w("; the game folder. Volume already includes each sample's loudness trim.")
    w("")
    w("[Settings]")
    w("; Name of a profile to hear on its own, circling the view. Leave empty for none.")
    w("TestProfile=")
    w("")
    w("[Listener]")
    w("; Where the player hears from: the middle of the game window, above the ground. Distances are")
    w("; in half-widths of the view (0 = middle, 1 = left or right edge).")
    w("Below=0.25           ; how far below the middle the listener sits (0 = middle, 1 = bottom edge)")
    w("Height=0.35          ; how far above the ground; raise it to make everything sound farther off")
    w("RollOff=0.6          ; distance at which a sound is down to half level; lower = steeper fall-off")
    w("NearCut=12000        ; treble limit (Hz) of a sound right under the listener")
    w("FarCut=2000          ; treble limit of a sound at FarDist or beyond")
    w("FarDist=1.8")
    w("PanWidth=0.85        ; how far to one side a sound at the edge of the view is placed (0 = none, 1 = hard)")
    w("Budget=1.2           ; ceiling on the summed level of everything playing; lower = quieter when busy")
    w("")
    w("[World]")
    w("; The game's own positional sound effects (weapons, explosions, cloaking, gates, creatures...).")
    w("; They are played through this engine so that they come from where they are in the game window.")
    w("; They answer to the Effects volume only, never to the ambient level.")
    w("Divert=yes           ; no = play them the old way, at full level anywhere on screen")
    w("Level=1.15           ; overall trim (was 1.3; lowered so the added tail does not make fights louder)")
    w("NearCut=7000         ; treble limit (Hz) of an effect at the middle of the view; closes toward FarCut with distance")
    w("Spread=0.2           ; how far an effect is spread over both ears instead of placed as a point (0..1)")
    w("Reverb=0.2           ; level of the shared outdoor tail (echoes at 41 and 97 ms) mixed back in; 0 = none")
    w("Budget=3.0           ; ceiling on their combined loudness in a big fight (power sum; held level above it)")
    w("Range=1850           ; pixels past the view edge at which an effect is out of earshot")
    w("SameSound=6          ; most copies of one effect in their first 200 ms; the oldest, quietest makes way")
    w("")
    w("[WorldSounds]")
    w("; NAME=Level,Limit   for effects that need taming. Names are from the game's sound list.")
    w("CLOAK5=0.35,2        ; cloaking and uncloaking")
    w("GATEUP1=0.4,2        ; gate rising")
    w("GATEDWN1=0.4,2       ; gate lowering")
    w("")
    w("[WorldSwap]")
    w("; NAME=Level,sample,sample...   plays Renegade samples (from the Ambient folder) in place of")
    w("; one of the game's own sounds; one is picked at random each time. Delete a line to get the")
    w("; original sound back. SOUND@Weapon swaps a shared sound for that one weapon only.")
    for item in WORLD_SWAP:
        if len(item) == 3:
            ts, fixed_level, raw_names = item
            # Explicit level entries include EXPAND98 samples outside trims.tsv and stock AUD names like CLICKY1.
            print("swap %-9s explicit level %.2f  %s" % (ts, fixed_level, ",".join(raw_names)))
            w("%s=%.2f,%s" % (ts, fixed_level, ",".join(raw_names)))
            continue
        ts, names = item
        names = [n for n in names if n in mean]
        if not names:
            print("WorldSwap: no samples for", ts)
            continue
        avg = sum(mean[n] for n in names) / len(names)
        level = max(0.25, min(1.25, 10 ** ((WORLD_DB - avg) / 20.0)))
        print("swap %-9s mean %6.1f dB -> level %.2f  %s" % (ts, avg, level, ",".join(names)))
        w("%s=%.2f,%s" % (ts, level, ",".join(names)))
    w("")
    w("[WorldLoop]")
    w("; NAME=Level,loop sample,Frames   for rapid-fire weapons: from the second shot that follows within")
    w("; Frames game frames, one loop plays at the gun; it fades out when no shot came for Frames frames.")
    w("; A slower gun (Classic Vulcan, 26) keeps its per-shot report. SOUND@Weapon for one weapon only.")
    w("; Optional ,shot sample,ShotLevel: that sample plays once at the gun on each volley, over the loop.")
    w("; Delete a line for per-shot reports.")
    for ts, sample, hold, scale, *shot in WORLD_LOOP:
        if sample in mean:
            level = max(0.25, min(1.25, 10 ** ((WORLD_DB - mean[sample]) / 20.0))) * scale
        elif ts == "LASTUR1@LaserFire2":
            level = scale
        else:
            print("WorldLoop: no sample for", ts)
            continue
        line = "%s=%.2f,%s,%d" % (ts, level, sample, hold)
        if shot and shot[0] in mean:
            line += ",%s,%.2f" % (shot[0], max(0.25, min(1.25, 10 ** ((WORLD_DB - mean[shot[0]]) / 20.0))) * shot[1])
        w(line)
    w("")
    w("[Ambience]")
    w("; The ambient layer (audio options: Ambient sounds). All of these can be tuned freely.")
    w("VehicleVoices=6      ; most engine loops heard at once")
    w("MergeCells=5         ; same-sounding units this close share one voice")
    w("ScreenMargin=500     ; pixels past the view edge beyond which nothing is started")
    w("GroupStep=0.2        ; level gained per doubling of a group's size")
    w("GroupMax=1.6         ; ceiling for a group's level")
    w("EnemyLevel=0.8       ; level of visible units that are not yours or an ally's")
    w("OneShotGap=400       ; milliseconds between start/stop sounds")
    w("StepVoices=4         ; most infantry groups heard stepping at once (0 turns steps off)")
    w("StepMergeCells=3     ; infantry this close share their steps")
    w("StepMargin=150       ; steps are only played this close to the view (pixels)")
    w("CrowdSize=6          ; a group this large is heard as a troop loop")
    w("CrawlGap=1100        ; milliseconds between crawl sounds of one group")
    w("GroundLevel=1.0      ; trim for the tread/roll layer under vehicles")
    w("AirVoices=4          ; most aircraft engine loops heard at once (0 turns aircraft off)")
    w("WalkerVoices=3       ; most walker groups heard stepping at once")
    w("JetVoices=2          ; most jumpjet groups heard at once")
    w("ColumnSize=5         ; tracked vehicles together that add the column loop")
    w("FlightSize=4         ; rotorcraft together that add the flight loop")
    w("ColumnLevel=0.8      ; trim for the column and flight loops")
    w("AccentLevel=0.4      ; level of a walker's accent against its step")
    w("IdleVoices=2         ; most infantry idle sounds started in one scan (0 turns them off)")
    w("IdleMergeCells=4     ; standing infantry this close take turns at their idle sound")
    w("IdleMargin=100       ; idle sounds are only played this close to the view (pixels)")
    w("IdleAfterMs=8000     ; standing still this long before the first idle sound")
    w("IdleMinGapMs=12000   ; shortest wait between one unit's idle sounds")
    w("IdleMaxGapMs=40000   ; longest wait between one unit's idle sounds")
    w("IdleGlobalGapMs=2500 ; shortest wait between any two infantry idle sounds")
    w("IdleLevel=0.35       ; trim for infantry idle sounds")
    w("WeatherLevel=1.0     ; trim for the rain, wind and ion storm beds and the thunder")
    w("MuffleMax=0.8        ; how dull the thick of a dust storm or blizzard makes everything (0 = not at all)")
    w("CollapseGap=1500     ; milliseconds between bridge and cliff collapse sounds")
    w("BaseVoices=3         ; most buildings heard at once (0 turns base sounds off)")
    w("; Environment: water, waterfalls, Tiberium, contaminated ground, and biome terrain (uncovered cells only).")
    w("; Per family (Water, Fall, Tiberium, Contaminated, Biome): Env<Family>Voices = most sources heard at once")
    w("; (0 turns the family off), Env<Family>Level = trim, Env<Family>Half = cells for half of full level.")
    w("EnvWaterVoices=2")
    w("EnvFallVoices=1")
    w("EnvTiberiumVoices=2")
    w("EnvContaminatedVoices=1")
    w("EnvBiomeVoices=2")
    w("EnvWaterLevel=1.0")
    w("EnvFallLevel=1.0")
    w("EnvTiberiumLevel=1.0")
    w("EnvContaminatedLevel=1.0")
    w("EnvBiomeLevel=0.7")
    w("EnvWaterHalf=40")
    w("EnvFallHalf=4")
    w("EnvTiberiumHalf=24")
    w("EnvContaminatedHalf=12  ; a vein cell counts 1, a blossom tree or flora 3, the veinhole 6")
    w("EnvBiomeHalf=24         ; a tree counts 3, ice and desert sand cells count 1")
    w("EnvBlockCells=8      ; cells along each side of a block of the coarse grid")
    w("EnvMergeBlocks=2     ; blocks of one kind this close (either axis) merge into one source")
    w("EnvRefreshBlocks=32  ; blocks near the view counted again per update (10 a second), longest uncounted first")
    w("EnvChannelCells=6    ; water this narrow between banks, and long, is a river")
    w("EnvEnter=0.06        ; how strong (as heard) a source must be to start")
    w("EnvExit=0.03         ; a playing source keeps its voice down to this")
    w("EnvHold=1.3          ; a playing source counts this much more against a new one")
    w("EnvFadeMs=1000       ; time to fade fully in or out")
    w("EnvGlideMs=1000      ; time for a voice to move most of the way to a new source")
    w("EnvSurfCells=40      ; shore cells in one source that make it a long coast, adding the surf")
    w("EnvSurfLevel=0.5     ; level of the surf against the shore")
    w("EnvFliesCells=30     ; vein cells in one source that add a few flies")
    w("EnvFliesLevel=0.35   ; level of the flies against the veins")
    w("EnvIonBoost=1.25     ; Tiberium is this much louder during an ion storm")
    w("EnvTibRadLevel=0.85  ; zoomed-in radioactive Geiger and crystal scintillation layer over Tiberium")
    w("EnvChemRadLevel=0.75 ; zoomed-in toxic chemical radiation layer over swamp goop and mold")
    w("EnvGullsLevel=0.50   ; zoomed-in daytime coastal seagulls over long shores")
    w("EnvFlora=FONA        ; terrain type name prefixes heard as Tiberium flora (besides blossom trees)")
    w("")
    # Preserved live user vehicle overrides:
    USER_OVERRIDES = {
        "BUS": ("User_Eng_BUS", ["Sample=humveeloop1,truck_idle", "Volume=0.193", "VolumeMin=0.45", "PitchMin=0.92", "PitchMax=1.22", "PitchJitter=0.03", "Range=700", "Falloff=260", "Priority=50", "FadeIn=350", "FadeOut=600", "HighPass=100"]),
        "TRNSPORT": ("User_Eng_TRNSPORT", ["Sample=orca_loop", "Volume=0.170", "VolumeMin=0.35", "PitchMin=0.85", "PitchMax=1.30", "PitchJitter=0.03", "Range=900", "Falloff=320", "Priority=65", "FadeIn=350", "FadeOut=600"]),
        "FIREHAWK": ("User_Eng_FIREHAWK", ["Sample=aircraft_jet_a10_loop_1", "Volume=0.288", "VolumeMin=0.35", "PitchMin=0.85", "PitchMax=1.30", "PitchJitter=0.03", "Range=900", "Falloff=320", "Priority=62", "FadeIn=350", "FadeOut=600"]),
    }

    w("[Units]")
    w("; TYPE=LoopProfile,StartProfile,StopProfile,Pitch")
    for name, (loop, start, stop, pitch, prio) in UNITS.items():
        if loop not in mean:
            continue
        kind = KIND[name] if name in KIND else ("W" if name in WHEELED else "T")
        eng_prof = USER_OVERRIDES[name][0] if name in USER_OVERRIDES else ("Eng_" + loop)
        w("%s=%s,%s,%s,%.2f,%s,%s" % (name, eng_prof, ("Shot_" + start) if start in mean else "",
                                      ("Shot_" + stop) if stop in mean else "", pitch, kind,
                                      UNDER.get(name, "")))
    w("")
    w("[Walkers]")
    w("; TYPE=StepProfile,Pitch,Level,AccentProfile   (heard by their footfalls, not an engine)")
    for name, (step, pitch, level, accent) in WALKERS.items():
        w("%s=%s,%.2f,%.2f,%s" % (name, step, pitch, level, accent))
    w("")
    w("[Infantry]")
    w("; TYPE=FixedStepProfile,Pitch,Level,AccentProfile,IdleProfile   (no profile: steps follow the ground; 'none' silences the type)")
    for name, (fixed, pitch, level, *extra) in INFANTRY.items():
        w("%s=%s,%.2f,%.2f%s" % (name, fixed, pitch, level, "," + ",".join(extra) if extra else ""))

    import re

    def family(prefix):
        rx = re.compile("^" + re.escape(prefix) + r"\d*$")
        return sorted(n for n in mean if rx.match(n))

    def avg_vol(names, scale):
        return sum(vol(n, 1.0) for n in names) / len(names) * scale

    # (profile name, samples, loop, volume, extra keys)
    surface_profiles = []
    for kind, table in SLICED.items():
        for surf, (sample, ms) in table.items():
            if sample in mean:
                surface_profiles.append((kind + "_" + surf, [sample], False, vol(sample, 0.9),
                                         ["VolumeMin=1.0", "PitchJitter=0.08", "Range=300", "Falloff=150", "Doppler=0",
                                          "Priority=30", "FadeIn=%d" % (12 if ms < 500 else 80),
                                          "FadeOut=%d" % (70 if ms < 500 else 200), "Slice=%d" % ms]))
    for name, (sample, loop, scale, keys) in NAMED.items():
        samples = sample if isinstance(sample, list) else [sample]
        if all(s in mean for s in samples):
            surface_profiles.append((name, samples, loop, avg_vol(samples, scale), keys))
        else:
            print("MISSING SAMPLE for", name, ":", sample)
    sliced_names = {k + "_" + s for k, t in SLICED.items() for s in t}
    for surf in SURFACES:
        steps = [] if ("Step_" + surf) in sliced_names else family(STEP[surf])
        layer = 0.6 if surf == "Vein" else 1.0  # the vein squelch plays over the step of the ground beneath
        if steps:
            surface_profiles.append(("Step_" + surf, steps, False, avg_vol(steps, 0.9 * layer),
                                     ["HighPass=180", "VolumeMin=1.0", "PitchJitter=0.07", "Range=300", "Falloff=150", "Doppler=0",
                                      "Priority=30", "FadeIn=0", "FadeOut=80"]))
        crawls = [] if ("Crawl_" + surf) in sliced_names else family(CRAWL[surf])
        if crawls:
            surface_profiles.append(("Crawl_" + surf, crawls, False, avg_vol(crawls, 0.8 * layer),
                                     ["HighPass=150", "VolumeMin=1.0", "PitchJitter=0.05", "Range=300", "Falloff=150", "Doppler=0",
                                      "Priority=28", "FadeIn=0", "FadeOut=120"]))
        if TROOP[surf] in mean:
            surface_profiles.append(("Troop_" + surf, [TROOP[surf]], True, vol(TROOP[surf], 0.8),
                                     ["HighPass=150", "Spread=0.6", "VolumeMin=1.0", "PitchJitter=0.03", "Range=400", "Falloff=200", "Doppler=0",
                                      "Priority=35", "FadeIn=500", "FadeOut=700"]))
        for kind, table in (("Tread", TREAD), ("Roll", ROLL)):
            if table[surf] in mean:
                surface_profiles.append((kind + "_" + surf, [table[surf]], True, vol(table[surf], 0.7),
                                         ["HighPass=90", "VolumeMin=0.0", "PitchMin=0.90", "PitchMax=1.15", "PitchJitter=0.03",
                                          "Range=600", "Falloff=240", "Doppler=0", "Priority=40", "FadeIn=300",
                                          "FadeOut=400"]))
    for prof, prefix in FIXED_STEPS.items():
        names = family(prefix)
        if names:
            surface_profiles.append((prof, names, False, avg_vol(names, 0.9),
                                     (["Bass=3", "EchoMs=140", "EchoLevel=0.22"] if prof == "Step_Heavy" else ["Bass=2", "HighPass=60"]) + ["VolumeMin=1.0", "PitchJitter=0.06", "Range=300", "Falloff=150", "Doppler=0",
                                      "Priority=32", "FadeIn=0", "FadeOut=80"]))
    w("")
    w("[Profiles]")
    n = 1
    for s in loops:
        w("%d=Eng_%s" % (n, s)); n += 1
    for s in shots:
        w("%d=Shot_%s" % (n, s)); n += 1
    for prof, names, loop, volume, keys in surface_profiles:
        w("%d=%s" % (n, prof)); n += 1
    for uname, _ in USER_OVERRIDES.values():
        w("%d=%s" % (n, uname)); n += 1
    w("")
    w("; Keys (all optional; defaults shown):")
    w(";   Sample=<profile name>   Loop=yes        Volume=1.0     VolumeMin=0.4")
    w(";   PitchMin=1.0            PitchMax=1.0    PitchJitter=0.02")
    w(";   Range=1850              Falloff=520     (screen pixels beyond the view edge)")
    w(";   Doppler=0.02            Priority=50     FadeIn=150     FadeOut=250 (milliseconds)")
    for s, prio in loops.items():
        w("")
        w("[Eng_%s]" % s)
        w("Sample=%s" % s)
        w("Volume=%.3f" % vol(s, 1.0))
        air = s in AIR_LOOPS
        w("VolumeMin=%s" % ("0.35" if air else "0.45"))
        w("PitchMin=%s" % ("0.85" if air else "0.92"))
        w("PitchMax=%s" % ("1.30" if air else "1.22"))
        w("PitchJitter=0.03")
        w("Range=%d" % (900 if air else 700))
        w("Falloff=%d" % (320 if air else 260))
        w("Priority=%d" % prio)
        w("FadeIn=350")
        w("FadeOut=600")
        for key in ENGINE_TONE.get(s, []):
            w(key)
    for s in shots:
        w("")
        w("[Shot_%s]" % s)
        w("Sample=%s" % s)
        w("Loop=no")
        w("Volume=%.3f" % vol(s, 0.8))
        w("VolumeMin=1.0")
        w("PitchJitter=0.04")
        w("Range=500")
        w("Falloff=220")
        w("Doppler=0")
        w("Priority=45")
        w("FadeIn=0")
        w("FadeOut=150")
    for prof, names, loop, volume, keys in surface_profiles:
        w("")
        w("[%s]" % prof)
        w("Sample=%s" % ",".join(names))
        w("Loop=%s" % ("yes" if loop else "no"))
        w("Volume=%.3f" % volume)
        for k in keys:
            w(k)
    for uname, ukeys in USER_OVERRIDES.values():
        w("")
        w("[%s]" % uname)
        for k in ukeys:
            w(k)
    longest = max(len(l) for l in out)
    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "w", encoding="ascii", newline="\r\n") as f:
        f.write("\n".join(out) + "\n")
    print("wrote:", out_path)
    print("profiles:", len(loops) + len(shots) + len(surface_profiles) + len(USER_OVERRIDES), "units:", len(UNITS),
          "infantry overrides:", len(INFANTRY), "longest line:", longest)


if __name__ == "__main__":
    main()
