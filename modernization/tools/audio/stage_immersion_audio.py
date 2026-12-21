"""Stages immersion, destruction, impact, TW mech, infantry idle, ecology, battle,
low-power, stealth, and diegetic UI audio assets from existing local extracted pools
(Renegade SFX and TW cnc3_mech) into game-src/EXPAND98/Ambient and updates trims.tsv.
"""
import array
import math
import os
import subprocess
import sys
import tempfile
import wave

FFMPEG = r"C:\Program Files\ShareX\ffmpeg.exe"
REN_SFX = r"F:\SUN-DEV\work\Reference\Voices\Renegade\sfx"
CNC3_MECH = r"F:\SUN-DEV\modernization\audio_library\cnc3_mech"
LIB_DIR = r"F:\SUN-DEV\modernization\audio_library\renegade"
IMM_DIR = os.path.join(LIB_DIR, "immersion")
AMBIENT_OUT = r"F:\SUN-DEV\game-src\EXPAND98\Ambient"
TRIMS_PATH = os.path.join(LIB_DIR, "trims.tsv")
RATE = 22050


def ren(sub, name):
    return os.path.join(REN_SFX, sub, name)


def mech(name):
    return os.path.join(CNC3_MECH, name)


# (out_stem, source_path_or_None_for_synth, folder_tag, is_loop, crossfade_ms, target_peak_db)
ASSETS = [
    # Destruction & Collapse
    ("bldg_collapse_stone", ren("environment", "earthquake_large_01.wav"), "immersion\\destruction", False, 0, -2.0),
    ("bldg_collapse_metal", ren("impacts", "commcrash.wav"), "immersion\\destruction", False, 0, -2.0),
    ("bldg_rubble_settle", ren("weapons", "explodemedium3lightdebris.wav"), "immersion\\destruction", False, 0, -3.0),
    ("bldg_topple_creak", ren("ambient", "amb_creak1.wav"), "immersion\\destruction", False, 0, -4.0),
    ("veh_hull_buckle", ren("impacts", "metal_thunk_01.wav"), "immersion\\destruction", False, 0, -2.5),
    ("veh_turret_pop", ren("weapons", "vehexpl1.wav"), "immersion\\destruction", False, 0, -2.0),
    ("air_spiral_whine", ren("vehicles_air", "a10whistle1.wav"), "immersion\\destruction", True, 200, -4.0),
    ("air_crash_ground", ren("impacts", "x2g_aircrash.wav"), "immersion\\destruction", False, 0, -1.5),
    ("air_crash_water", ren("weapons", "explodewater1.wav"), "immersion\\destruction", False, 0, -2.0),
    ("fire_small_loop", ren("weapons", "fire.wav"), "immersion\\destruction", True, 350, -5.0),
    ("fire_wreck_loop", ren("weapons", "fire_industrial_01.wav"), "immersion\\destruction", True, 350, -4.0),
    ("elec_cookoff_a", ren("machinery", "ricoelec1.wav"), "immersion\\destruction", False, 0, -3.5),
    ("elec_cookoff_b", ren("machinery", "elecfire.wav"), "immersion\\destruction", False, 0, -3.5),
    ("tib_cookoff", ren("scifi", "x5e_tibspill.wav"), "immersion\\destruction", False, 0, -3.0),

    # Hit Impacts & Shell Brass
    ("imp_metal_1", ren("impacts", "armorimp1.wav"), "immersion\\impacts", False, 0, -3.0),
    ("imp_metal_2", ren("impacts", "armorimp2.wav"), "immersion\\impacts", False, 0, -3.0),
    ("imp_metal_3", ren("impacts", "armorimp3.wav"), "immersion\\impacts", False, 0, -3.0),
    ("imp_concrete_1", ren("impacts", "ricocon1.wav"), "immersion\\impacts", False, 0, -3.0),
    ("imp_concrete_2", ren("impacts", "ricocon2.wav"), "immersion\\impacts", False, 0, -3.0),
    ("imp_laser_sizzle_1", ren("impacts", "ricosteam1.wav"), "immersion\\impacts", False, 0, -4.0),
    ("imp_laser_sizzle_2", ren("impacts", "ricosteam2.wav"), "immersion\\impacts", False, 0, -4.0),
    ("imp_emp_crack", ren("machinery", "ricoelec2.wav"), "immersion\\impacts", False, 0, -3.0),
    ("imp_dirt_thud", ren("impacts", "ricodirt1.wav"), "immersion\\impacts", False, 0, -3.5),
    ("shell_brass_1", ren("weapons", "ammoshells1.wav"), "immersion\\impacts", False, 0, -5.0),
    ("shell_brass_2", ren("weapons", "ammoshells2.wav"), "immersion\\impacts", False, 0, -5.0),

    # Mechanical / Base / Stealth / LowPower
    ("turret_servo_light", ren("vehicles_misc", "nod_apc_turret.wav"), "immersion\\mech", False, 0, -5.0),
    ("turret_servo_heavy", ren("vehicles_misc", "tank_mammoth_turret.wav"), "immersion\\mech", False, 0, -4.5),
    ("deploy_hydraulic", ren("vehicles_misc", "air_brake_release_1b.wav"), "immersion\\mech", False, 0, -4.0),
    ("stealth_hum_loop", ren("ambient", "amb_nod_stealth.wav"), "immersion\\base", True, 350, -5.0),
    ("lowpower_hum_loop", "__SYNTH_LOWPOWER__", "immersion\\base", True, 0, -8.0),

    # Infantry Micro-Idles
    ("idle_inf_bolt", ren("weapons", "gun_click.wav"), "immersion\\idle", False, 0, -5.0),
    ("idle_inf_load", ren("weapons", "gun_load01a.wav"), "immersion\\idle", False, 0, -5.0),
    ("idle_inf_radio", ren("power_comm", "radior1.wav"), "immersion\\idle", False, 0, -5.0),
    ("idle_inf_medic", ren("power_comm", "amb_medibeep1.wav"), "immersion\\idle", False, 0, -5.0),
    ("idle_inf_mutant", ren("ambient", "amb_mutant1.wav"), "immersion\\idle", False, 0, -5.0),
    ("idle_inf_static", ren("electronic_comm", "monitor_static1.wav"), "immersion\\idle", False, 0, -6.0),
    ("idle_inf_servo", ren("vehicles_misc", "gdi_apc_hatch.wav"), "immersion\\idle", False, 0, -5.0),

    # Atmosphere / Ecology / Distant Battle
    ("atmo_dustdevil_loop", ren("environment", "wnddes2.wav"), "immersion\\atmo", True, 350, -4.0),
    ("atmo_acid_sizzle_loop", ren("weapons", "furnace_fire.wav"), "immersion\\atmo", True, 350, -5.0),
    ("atmo_sleet_loop", ren("environment", "envir-rain_drippy.wav"), "immersion\\atmo", True, 350, -5.0),
    ("atmo_ion_charge_loop", ren("power_comm", "high_voltage_hum_01.wav"), "immersion\\atmo", True, 350, -5.5),
    ("atmo_dry_thunder_1", ren("environment", "thunder01.wav"), "immersion\\atmo", False, 0, -2.5),
    ("atmo_dry_thunder_2", ren("environment", "re_thunder.wav"), "immersion\\atmo", False, 0, -2.5),
    ("env_dawn_birds_loop", ren("environment", "bird_jungle_01.wav"), "immersion\\ecology", True, 350, -6.0),
    ("env_ruins_creak_1", ren("ambient", "amb_creak2.wav"), "immersion\\ecology", False, 0, -5.0),
    ("env_ruins_creak_2", ren("ambient", "ambwdcreak.wav"), "immersion\\ecology", False, 0, -5.0),
    ("battle_distant_loop", ren("ambient", "ambbtl1.wav"), "immersion\\ecology", True, 350, -5.0),

    # Diegetic UI Cues
    ("ui_holo_hum_loop", ren("ambient", "interface_loop.wav"), "immersion\\ui", True, 350, -10.0),
    ("ui_holo_sweep", ren("ui", "gsweep.wav"), "immersion\\ui", False, 0, -4.0),
    ("ui_tab", ren("ui", "interface_mainmove.wav"), "immersion\\ui", False, 0, -4.0),
    ("ui_queue_add", ren("ui", "evablip01.wav"), "immersion\\ui", False, 0, -4.0),
    ("ui_queue_cancel", ren("ui", "correction.wav"), "immersion\\ui", False, 0, -4.0),
    ("ui_zoom_tick", ren("ui", "interface_movezoom.wav"), "immersion\\ui", False, 0, -5.0),
    ("ui_radar_scan", ren("power_comm", "mradar1.wav"), "immersion\\ui", False, 0, -5.0),
    ("ui_beacon", ren("power_comm", "ion_beacon_set.wav"), "immersion\\ui", False, 0, -3.5),
    ("ui_alert", ren("ui", "interface_alert1.wav"), "immersion\\ui", False, 0, -3.0),
    ("ui_chat_team", ren("ui", "team_message.wav"), "immersion\\ui", False, 0, -4.0),
    ("ui_chat_priv", ren("ui", "private_message.wav"), "immersion\\ui", False, 0, -4.0),
    ("ui_chat_sys", ren("ui", "sysmsg.wav"), "immersion\\ui", False, 0, -4.5),
]

# Verified TW mech clips from modernization/audio_library/cnc3_mech/
for group, prefix, count_max in [
    ("tw_avatar_step", "tw_avatar_step", "f"),
    ("tw_avatar_gear", "tw_avatar_gear", "d"),
    ("tw_avatar_idle", "tw_avatar_idle", "d"),
    ("tw_juggernaut_step", "tw_juggernaut_step", "f"),
    ("tw_juggernaut_servo", "tw_juggernaut_servo", "d"),
    ("tw_mammoth_idle", "tw_mammoth_idle", "d"),
    ("tw_tripod_step", "tw_tripod_step", "f"),
]:
    for ch in "abcdefghijklmnop":
        if ch > count_max:
            break
        fname = f"{prefix}_{ch}.wav"
        fpath = mech(fname)
        if os.path.isfile(fpath):
            ASSETS.append((f"{prefix}_{ch}", fpath, "immersion\\mech_tw", False, 0, -2.5))


def decode_to_mono_s16(src_path, tmp_path):
    cmd = [
        FFMPEG, "-y", "-hide_banner", "-loglevel", "error",
        "-i", src_path,
        "-ac", "1", "-ar", str(RATE), "-sample_fmt", "s16",
        "-f", "wav", tmp_path
    ]
    subprocess.run(cmd, check=True)
    with wave.open(tmp_path, "rb") as w:
        raw = w.readframes(w.getnframes())
    samples = array.array("h")
    samples.frombytes(raw)
    return list(samples)


def synth_lowpower_loop():
    # Seamless 4.0-second 60/120/180 Hz brownout transformer hum with zero seam dip.
    n = RATE * 4
    rng = 0x51A71C01
    lp = 0.0
    out = [0.0] * n
    two_pi = 2.0 * math.pi
    for i in range(n):
        rng = (rng * 1664525 + 1013904223) & 0xFFFFFFFF
        white = ((rng >> 16) / 32767.5) - 1.0
        lp = lp * 0.90 + white * 0.10
        t = i / RATE
        # Exact integer cycles in 4 s (60*4=240, 120*4=480, 180*4=720, 0.5*4=2) -> phase-continuous loop!
        wobble = 0.88 + 0.12 * math.sin(two_pi * 0.5 * t)
        hum = (
            math.sin(two_pi * 60.0 * t) * 0.58
            + math.sin(two_pi * 120.0 * t) * 0.28
            + math.sin(two_pi * 180.0 * t) * 0.14
        ) * wobble
        out[i] = hum * 0.42 + lp * 0.18
    return [int(max(-32767, min(32767, x * 32767.0))) for x in out]


def make_seamless_loop(samples, crossfade_ms):
    xf = int(RATE * crossfade_ms / 1000.0)
    if xf <= 16 or len(samples) < xf * 3:
        return samples
    body = samples[:-xf]
    tail = samples[-xf:]
    out = list(body)
    for i in range(xf):
        t = i / float(xf)
        # Equal-power crossfade keeps perceived loudness flat across loop wrap.
        g_head = math.sin(t * math.pi * 0.5)
        g_tail = math.cos(t * math.pi * 0.5)
        v = out[i] * g_head + tail[i] * g_tail
        out[i] = int(max(-32767, min(32767, round(v))))
    return out


def normalize_and_measure(samples, target_peak_db):
    if not samples:
        return samples, -60.0, -60.0, 0.0
    peak = max(abs(x) for x in samples)
    if peak < 1:
        return samples, -60.0, -60.0, len(samples) / float(RATE)
    target_peak = 32767.0 * (10.0 ** (target_peak_db / 20.0))
    scale = target_peak / float(peak)
    # Avoid boosting quiet hums ridiculously above +18 dB.
    scale = min(scale, 8.0)
    out = [int(max(-32767, min(32767, round(x * scale)))) for x in samples]
    new_peak = max(abs(x) for x in out) / 32767.0
    rms = math.sqrt(sum((x / 32767.0) ** 2 for x in out) / len(out))
    peak_db = 20.0 * math.log10(max(new_peak, 1e-5))
    mean_db = 20.0 * math.log10(max(rms, 1e-5))
    secs = len(out) / float(RATE)
    return out, mean_db, peak_db, secs


def write_wav(path, samples):
    arr = array.array("h", samples)
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(arr.tobytes())


def main():
    os.makedirs(IMM_DIR, exist_ok=True)
    os.makedirs(AMBIENT_OUT, exist_ok=True)

    # Read existing trims.tsv preserving non-overwritten rows.
    header = "name\tfolder\tmean_db\tpeak_db\tseconds\tgain"
    rows = {}
    order = []
    if os.path.isfile(TRIMS_PATH):
        with open(TRIMS_PATH, "r", encoding="ascii") as f:
            header = f.readline().rstrip("\r\n")
            for line in f:
                s = line.rstrip("\r\n")
                if not s:
                    continue
                k = s.split("\t")[0]
                if k not in rows:
                    order.append(k)
                rows[k] = s

    staged = 0
    missing = []
    with tempfile.TemporaryDirectory() as td:
        for stem, src, folder, is_loop, xfade_ms, peak_db in ASSETS:
            if src == "__SYNTH_LOWPOWER__":
                samples = synth_lowpower_loop()
            else:
                if not os.path.isfile(src):
                    missing.append((stem, src))
                    continue
                tmp_wav = os.path.join(td, "tmp.wav")
                samples = decode_to_mono_s16(src, tmp_wav)
                if is_loop and xfade_ms > 0:
                    samples = make_seamless_loop(samples, xfade_ms)
            samples, mean_db, actual_peak_db, secs = normalize_and_measure(samples, peak_db)
            out_imm = os.path.join(IMM_DIR, stem + ".wav")
            out_amb = os.path.join(AMBIENT_OUT, stem + ".wav")
            write_wav(out_imm, samples)
            write_wav(out_amb, samples)
            gain = max(0.05, min(1.5, 10.0 ** ((-22.0 - mean_db) / 20.0)))
            row = f"{stem}\t{folder}\t{mean_db:.1f}\t{actual_peak_db:.1f}\t{secs:.2f}\t{gain:.3f}"
            if stem not in rows:
                order.append(stem)
            rows[stem] = row
            staged += 1

    if missing:
        print("MISSING SOURCES:", len(missing))
        for stem, src in missing:
            print(f"  {stem}: {src}")
        sys.exit(1)

    with open(TRIMS_PATH, "w", encoding="ascii", newline="\n") as f:
        f.write(header + "\n")
        for k in order:
            f.write(rows[k] + "\n")

    print(f"Staged {staged} assets into {AMBIENT_OUT} and {IMM_DIR}; trims.tsv now has {len(order)} entries.")


if __name__ == "__main__":
    main()
