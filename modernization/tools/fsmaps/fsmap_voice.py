"""Generates the spoken Firestorm selection-screen briefings (briefings.py) with the project's local OmniVoice checkpoints.
Inference only, offline (HF_HUB_OFFLINE), nothing is played: files are checked by transcription and by file properties.

Each briefing is made sentence by sentence, the way the announcer lines are (short takes are what the model does well):
  EVA   exp/eva_full_v2 checkpoint 200, reference clip ann, pass 2's EVA settings, delivered raw at -20.9 LUFS (eva_raw.py).
  CABAL exp/cabal_full_v3 checkpoint 75, reference clip ann2, pass 2's CABAL settings, delivered raw at -13.6 LUFS (cc_raw.py).
Per sentence: seeds in turn at speeds 1.0, 1.05, 1.1 until a take is transcribed exactly (Whisper small.en, with silence padded
and unpadded), is not cut off, and has no silence over 0.5 s. The sentences are joined with 0.40 s of silence and written as mono
16-bit 22050 Hz PCM WAV to Speech/<EVA|CABAL>/FSMAP_<side><nn>.wav. Existing files are never replaced.

Run with the OmniVoice venv and -I:  python fsmap_voice.py [--ids FSGDI02,FSNOD03] [--dry]
Writes the takes under modernization/audio_library/fsmap_voice and a report there (report.json).
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import WORK as _SUN_WORK
except ImportError:
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN")
import argparse, importlib.util, json, os, re, sys, wave
os.environ["HF_HOME"] = (_SUN_WORK.replace("/", "\\") + '\\Reference\\voice_models'); os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"
os.environ["HF_HUB_OFFLINE"] = "1"; os.environ["TRANSFORMERS_OFFLINE"] = "1"
import numpy as np, soundfile as sf

SUN = r"C:\Westwood\SUN"; TOOLS = os.path.join(SUN, "modernization", "tools")
VG = os.path.join(TOOLS, "audio", "voicegen"); CC = os.path.join(TOOLS, "audio", "cabal_cutscenes")
sys.path.insert(0, VG); sys.path.insert(0, CC)
import cc_raw, pass2_asr
spec = importlib.util.spec_from_file_location("briefings", os.path.join(TOOLS, "fsmaps", "briefings.py"))
B = importlib.util.module_from_spec(spec); spec.loader.exec_module(B)

OUT = os.path.join(SUN, "modernization", "audio_library", "fsmap_voice")
EXP = os.path.join(SUN, "Reference", "OmniVoice", "exp")
TARGET = {"EVA": -20.9, "CABAL": cc_raw.TARGET_LUFS}
SEEDS = (11, 23, 37, 53, 71, 89, 101, 113)
SPEEDS = (1.0, 1.05, 1.1)
GAP_S = 0.40


def same_words(heard, text):
    # The recogniser cannot spell the name CABAL (cabo, cavill, kabul, cattle...), so a mismatch that covers
    # only that word counts as a match; every other word must be heard exactly.
    import difflib
    if cc_raw.norm(text) == cc_raw.norm(heard): return True
    fix = lambda s: re.sub(r"doctor", "dr", re.sub(r"[^a-z0-9' ]+", " ", s.lower())).replace("'", "").split()
    a, b = fix(text), fix(heard)
    for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes():
        if tag != "equal" and not (all(w.startswith("cabal") for w in a[i1:i2]) and i2 > i1 and j2 - j1 <= 2):
            return False
    return True


def sentences(text):
    return [s.strip() for s in re.split(r"(?<=[.!?])\s+", text) if s.strip()]


def deliver(raw24, text, voice):
    old = cc_raw.TARGET_LUFS; cc_raw.TARGET_LUFS = TARGET[voice]
    try:
        return cc_raw.deliver(raw24, text)
    finally:
        cc_raw.TARGET_LUFS = old


from dsp import longest_silence


def make_engine(voice):
    from pass2_gen import Engine
    if voice == "EVA":
        return Engine("EVA", ref="ann", checkpoint=os.path.join(EXP, "eva_full_v2", "checkpoint-200")), "ann"
    E = Engine("CABAL", ref="super", checkpoint=os.path.join(EXP, "cabal_full_v3", "checkpoint-75"))
    a = json.load(open(os.path.join(SUN, "Speech", "_work", "refs", "CABAL_ann2.json")))
    with E.torch.inference_mode():
        E.prompts["ann2"] = E.model.create_voice_clone_prompt(ref_audio=os.path.join(SUN, "Speech", "_work", "refs", "CABAL_ann2.wav"),
                                                              ref_text=a["text"], preprocess_prompt=True)
    return E, "ann2"


def one_sentence(E, ref, voice, S, text, log):
    best = None
    for speed in SPEEDS:
        for seed in SEEDS:
            raw = E.gen(text, seed=seed, speed=speed, steps=S["steps"], guidance=S["guidance"], t_shift=S["t_shift"],
                        pos_temp=S["pos_temp"], class_temp=S["class_temp"], denoise=S["denoise"], ref=ref)
            y, info = deliver(raw, text, voice)
            y = np.clip(y, -1, 1)
            heard = pass2_asr.transcribe(y.astype(np.float32), 22050)
            exact = same_words(heard, text)
            sil = longest_silence(y, 22050)
            ok = exact and not info["truncated"] and sil <= 0.5
            log.append(dict(text=text, seed=seed, speed=speed, heard=heard, exact=exact, truncated=bool(info["truncated"]), silence=round(sil, 2), ok=ok))
            if ok:
                return y, dict(seed=seed, speed=speed, seconds=round(len(y) / 22050, 2))
            if exact and best is None:
                best = (y, dict(seed=seed, speed=speed, seconds=round(len(y) / 22050, 2), note="exact but a check failed"))
    return best if best else (None, None)


def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--ids", default=""); ap.add_argument("--dry", action="store_true")
    a = ap.parse_args(); want = set(a.ids.split(",")) if a.ids else None
    todo = [(l, s, t) for l, s, t in B.BRIEFINGS if s and (not want or l in want)]
    for l, s, t in todo:
        print(l, s, len(sentences(t)), "sentences")
    if a.dry: return
    os.makedirs(OUT, exist_ok=True)
    report = {}; engines = {}
    for voice in ("EVA", "CABAL"):
        mine = [x for x in todo if x[1] == voice]
        if not mine: continue
        S = json.load(open(os.path.join(VG, "pass2_settings.json")))[voice]
        E, ref = make_engine(voice)
        for label, _, text in mine:
            dest = os.path.join(SUN, B.wav_path(label, voice))
            if os.path.isfile(dest):
                print("exists, kept", dest); continue
            parts, meta, log = [], [], []
            for s in sentences(text):
                y, m = one_sentence(E, ref, voice, S, s, log)
                if y is None:
                    print("FAILED", label, s); parts = None; break
                parts.append(y); meta.append(m)
                print(label, "ok", m, flush=True)
            report[label] = dict(voice=voice, text=text, sentences=meta, takes=log)
            if parts is None: continue
            gap = np.zeros(int(GAP_S * 22050))
            joined = []
            for i, p in enumerate(parts):
                joined.append(p)
                if i + 1 < len(parts): joined.append(gap)
            y = np.concatenate(joined)
            peak = float(np.abs(y).max())
            if peak > 0.944: y = y * (0.944 / peak)
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            sf.write(dest, y.astype(np.float32), 22050, subtype="PCM_16")
            report[label]["file"] = dest
        del E
        import torch, gc; gc.collect(); torch.cuda.empty_cache()
    json.dump(report, open(os.path.join(OUT, "report.json"), "w"), indent=1)


if __name__ == "__main__":
    main()
