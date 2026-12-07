"""Generates the spoken Firestorm selection-screen briefings (briefings.py) with the project's local OmniVoice checkpoints.
Inference only, offline (HF_HUB_OFFLINE), nothing is played: files are checked by transcription, pronunciation acoustics, and file properties.

Each briefing is made sentence by sentence:
  EVA   exp/eva_full_v2 checkpoint 200, reference clip ann (or ann_cabal for CABAL sentences, built locally in work/_scratch/fsmap_voice/refs),
        pass 2's EVA settings, delivered raw at -20.9 LUFS.
  CABAL exp/cabal_full_v3 checkpoint 75, reference clip ann2, pass 2's CABAL settings, delivered raw at -13.6 LUFS (cc_raw.py).
Per sentence: seeds in turn at speeds 1.0, 1.05, 1.1 until a take passes Whisper ASR (padded & unpadded), /kəˈbɑːl/ acoustic check
against original Westwood EVA 00-N454 (when CABAL appears), is not cut off, and has no silence over 0.5 s.
Sentences are joined with 0.40 s of silence and written as mono 16-bit 22050 Hz PCM WAV to game-src/EXPAND98/Speech/<EVA|CABAL>/FSMAP_<side><nn>.wav.

Run with the OmniVoice venv and -I:
  python fsmap_voice.py [--ids FSGDI02,FSNOD03] [--overwrite] [--dry]
Writes takes, temp refs, and report.json under C:/Westwood/SUN-dev/work/_scratch/fsmap_voice.
"""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV, WORK as _SUN_WORK
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN-dev")
    _SUN_WORK = _sun_os.environ.get("SUN_WORK_DIR", "C:/Westwood/SUN-dev/work")

import argparse, difflib, importlib.util, json, os, re, sys
DEV = _SUN_DEV.replace("/", "\\")
WORK = _SUN_WORK.replace("/", "\\")
os.environ["HF_HOME"] = os.path.join(WORK, "Reference", "voice_models")
os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"
os.environ["HF_HUB_OFFLINE"] = "1"
os.environ["TRANSFORMERS_OFFLINE"] = "1"
os.environ["HF_DATASETS_OFFLINE"] = "1"

import librosa, numpy as np, soundfile as sf
from scipy.signal import resample_poly

TOOLS = os.path.join(DEV, "modernization", "tools")
VG = os.path.join(TOOLS, "audio", "voicegen")
CC = os.path.join(TOOLS, "audio", "cabal_cutscenes")
OMNI = os.path.join(WORK, "Reference", "OmniVoice")
VOICES = os.path.join(WORK, "Reference", "Voices")
SPEECH = os.path.join(DEV, "game-src", "EXPAND98", "Speech")
OUT = os.path.join(WORK, "_scratch", "fsmap_voice")
REFS_DIR = os.path.join(OUT, "refs")
EXP = os.path.join(OMNI, "exp")

for _p in (OMNI, VG, CC):
    if _p not in sys.path:
        sys.path.insert(0, _p)

import cc_raw, pass2_asr, pass2_gen
pass2_gen.REF_DIR = REFS_DIR
from dsp import longest_silence
from measure import lufs

spec = importlib.util.spec_from_file_location("briefings", os.path.join(TOOLS, "fsmaps", "briefings.py"))
B = importlib.util.module_from_spec(spec)
spec.loader.exec_module(B)

TARGET = {"EVA": -20.9, "CABAL": cc_raw.TARGET_LUFS}
CEIL_DB = cc_raw.CEIL_DB
SEEDS = (11, 23, 37, 53, 71, 89, 101, 113)
SPEEDS = (1.0, 1.05, 1.1)
GAP_S = 0.40

# Strict /kəˈbɑːl/-consistent Whisper token allowlist (never allow cabo/cattle/cavill/cable/cobble/camel/kabul/etc.)
CABAL_ALLOW = {"cabal", "kabal", "kuhbahl", "cahbahl", "kubahl", "kaball", "cabaal"}
CABAL_ALLOW_POSS = {w + "s" for w in CABAL_ALLOW}
EVA_CABAL_REF_IDS = ("00-I022", "00-I134", "00-I082", "00-N454", "00-N448")
REF_00_N454_SEG = (0.86, 1.28)  # Verified energy/centroid span of "Cabal" in 00-N454 ("Destroy all Cabal forces.")


def _tok(s):
    s = s.lower().replace("...", " ").replace("-", " ")
    s = re.sub(r"[^a-z0-9' ]+", " ", s)
    s = re.sub(r"\bdoctor\b", "dr", s)
    s = re.sub(r"\blifeforms\b", "life forms", s)
    s = re.sub(r"\bairstrike\b", "air strike", s)
    s = re.sub(r"\bfirestorm\b", "fire storm", s)
    return s.replace("'", "").split()


def same_words(heard, text):
    """Exact word match accepting only /kəˈbɑːl/-consistent transcriptions of CABAL / CABAL's."""
    if cc_raw.norm(text) == cc_raw.norm(heard):
        return True
    a, b = _tok(text), _tok(heard)
    for tag, i1, i2, j1, j2 in difflib.SequenceMatcher(None, a, b, autojunk=False).get_opcodes():
        if tag == "equal":
            continue
        if i2 - i1 != 1 or a[i1] not in ("cabal", "cabals"):
            return False
        want_poss = a[i1] == "cabals"
        allow = CABAL_ALLOW_POSS if want_poss else CABAL_ALLOW
        got = b[j1:j2]
        if len(got) == 1 and got[0] in allow:
            continue
        if len(got) == 2 and got == (["kuh", "bahls"] if want_poss else ["kuh", "bahl"]):
            continue
        return False
    return True


def tts_normalize(text):
    """Pre-split TTS normalization ONLY (display text in briefings.py / MAPSEL01.INI / lines.csv stays untouched)."""
    t = re.sub(r"\bDr\.\s+", "Doctor ", text)
    t = re.sub(r"\bBOTH\b", "both", t)
    t = t.replace("GOOD LUCK!", "Good luck.")
    t = t.replace("set-up", "set up")
    t = t.replace("I...we", "I, we,")
    return t


def sentences(text):
    return [s.strip() for s in re.split(r"(?<=[.!?])\s+", text) if s.strip()]


def eva_cabal_variants(sent):
    """Ordered TTS text variants for EVA sentences mentioning CABAL (/kəˈbɑːl/)."""
    def sub_name(s, base):
        # Coarticulation/LM breaks for "Take Cabal" and ", and Cabal knows"
        out = re.sub(r"\bCABAL's\b", base + "'s", s)
        out = re.sub(r"\bCABAL\b", base, out)
        out = out.replace(f"Take {base} ", f"Take: {base} ")
        out = out.replace(f", and {base} knows", f", and: {base} knows")
        return out
    return [(base, sub_name(sent, base)) for base in ("Cabal", "Kabal", "Kabaal", "Cabahl", "Kaball")]


def deliver(raw24, text, voice):
    old = cc_raw.TARGET_LUFS
    cc_raw.TARGET_LUFS = TARGET[voice]
    try:
        return cc_raw.deliver(raw24, text)
    finally:
        cc_raw.TARGET_LUFS = old


def _tight_word_seg(y, sr, t0, t1):
    seg = y[max(0, int(t0 * sr)):min(len(y), int(t1 * sr))]
    if len(seg) < 1024:
        return seg
    hop = int(0.005 * sr)
    rms = librosa.feature.rms(y=seg, frame_length=int(0.015 * sr), hop_length=hop)[0]
    if len(rms) < 4:
        return seg
    db = 20 * np.log10(rms + 1e-9)
    act = db > db.max() - 20
    pk_i = int(np.argmax(db))
    l = pk_i
    gap = 0
    for i in range(pk_i, -1, -1):
        if act[i]:
            l = i; gap = 0
        else:
            gap += 1
            if gap > 8:
                break
    r = pk_i
    gap = 0
    for i in range(pk_i, len(act)):
        if act[i]:
            r = i; gap = 0
        else:
            gap += 1
            if gap > 8:
                break
    a = max(0, (l - 1) * hop)
    b = min(len(seg), (r + 2) * hop)
    return seg[a:b] if (b - a) >= 1024 else seg


def _word_feats(seg, sr):
    mfcc = librosa.feature.mfcc(y=seg, sr=sr, n_mfcc=13, n_fft=512, hop_length=128)
    mel = librosa.power_to_db(librosa.feature.melspectrogram(y=seg, sr=sr, n_mels=40, fmin=80, fmax=8000, n_fft=512, hop_length=128) + 1e-9)
    def pool(M, bins=16):
        idx = np.linspace(0, M.shape[1], bins + 1, dtype=int)
        return np.stack([M[:, max(0, idx[i]):max(idx[i] + 1, idx[i + 1])].mean(1) for i in range(bins)], axis=1)
    rms = librosa.feature.rms(y=seg, frame_length=512, hop_length=110)[0]
    db = 20 * np.log10(rms + 1e-9)
    half = max(1, len(db) // 2)
    pk1, pk2 = float(db[:half].max()), float(db[half:].max())
    S = np.abs(librosa.stft(seg, n_fft=1024, hop_length=110)) ** 2
    freqs = librosa.fft_frequencies(sr=sr, n_fft=1024)
    m2 = np.zeros(len(db), dtype=bool)
    m2[half:] = db[half:] > pk2 - 6
    sp2 = S[:, m2].mean(1) if m2.any() else S[:, half:].mean(1)
    open_db = float(10 * np.log10((sp2[(freqs >= 600) & (freqs <= 1050)].sum() + 1e-12) /
                                  (sp2[(freqs >= 220) & (freqs <= 500)].sum() + 1e-12)))
    bf_db = float(10 * np.log10((sp2[(freqs >= 950) & (freqs <= 1450)].sum() + 1e-12) /
                                (sp2[(freqs >= 1550) & (freqs <= 2600)].sum() + 1e-12)))
    er_db = float(10 * np.log10((np.mean(seg[len(seg) // 2:] ** 2) + 1e-12) /
                                (np.mean(seg[:len(seg) // 2] ** 2) + 1e-12)))
    return pool(mfcc), pool(mel), bf_db, open_db, pk2 - pk1, er_db, len(seg) / sr


def _cos_sim(A, B):
    a = A.flatten() - A.mean()
    b = B.flatten() - B.mean()
    return float(np.dot(a, b) / ((np.linalg.norm(a) * np.linalg.norm(b)) + 1e-12))


def load_cabal_ref_feats():
    T = pass2_gen.transcripts()
    y454, sr = sf.read(os.path.join(VOICES, "EVA", T[("EVA", "00-N454")]["file"]), dtype="float32")
    if y454.ndim > 1:
        y454 = y454.mean(1)
    seg = y454[int(REF_00_N454_SEG[0] * sr):int(REF_00_N454_SEG[1] * sr)]
    mfcc, mel, bf, op, dpk, er, dur = _word_feats(seg, sr)
    return dict(mfcc=mfcc, mel=mel, bf=bf, open=op, dpk=dpk, er=er, dur=dur)


def verify_cabal_pronunciation(y, sr, ref_feats, segs=None):
    """Check every CABAL occurrence in y against 00-N454 /kəˈbɑːl/ acoustics and word duration."""
    yf = np.asarray(y, np.float32)
    if segs is None:
        if pass2_asr._WM is None:
            pass2_asr.transcribe(np.zeros(16000, np.float32), 16000)
        y16 = resample_poly(yf, 16000, sr).astype(np.float32) if sr != 16000 else yf
        segs, _ = pass2_asr._WM.transcribe(
            np.concatenate([np.zeros(3200, np.float32), y16, np.zeros(3200, np.float32)]),
            language="en", beam_size=5, vad_filter=False, temperature=0.0, word_timestamps=True,
        )
        segs = list(segs)
    matches = []
    for s in segs:
        for w in (s.words or []):
            toks = _tok(w.word)
            if len(toks) == 1 and toks[0] in (CABAL_ALLOW | CABAL_ALLOW_POSS):
                t0 = max(0.0, w.start - 0.2)
                t1 = min(len(yf) / sr, w.end - 0.2)
                seg = _tight_word_seg(yf, sr, t0, t1)
                if len(seg) < 1024:
                    return False, [dict(word=w.word.strip(), reason="too_short")]
                m, ml, bf, op, dpk, er, dur = _word_feats(seg, sr)
                mfcc_c = _cos_sim(m, ref_feats["mfcc"])
                mel_c = _cos_sim(ml, ref_feats["mel"])
                ok = (0.22 <= dur <= 0.80 and mfcc_c >= 0.940 and mel_c >= 0.760
                      and bf >= 12.0 and op >= 1.5 and dpk >= -2.5)
                matches.append(dict(
                    word=w.word.strip(), dur=round(dur, 3), mfcc_cos=round(mfcc_c, 3),
                    mel_cos=round(mel_c, 3), bf_db=round(bf, 1), open_db=round(op, 1),
                    dpk_db=round(dpk, 1), er_db=round(er, 1), ok=bool(ok),
                ))
    if not matches:
        return False, [dict(reason="no_cabal_word_aligned")]
    return all(m["ok"] for m in matches), matches


def build_eva_ann_cabal():
    os.makedirs(REFS_DIR, exist_ok=True)
    path = os.path.join(REFS_DIR, "EVA_ann_cabal.wav")
    jpath = path[:-4] + ".json"
    T = pass2_gen.transcripts()
    parts, texts = [], []
    for i in EVA_CABAL_REF_IDS:
        r = T[("EVA", i)]
        y, sr = sf.read(os.path.join(VOICES, "EVA", r["file"]), dtype="float32")
        if y.ndim > 1:
            y = y.mean(1)
        parts.append(resample_poly(y, 24000, sr).astype(np.float32))
        parts.append(np.zeros(int(0.25 * 24000), np.float32))
        texts.append(r["text"].strip())
    wav = np.concatenate(parts[:-1])
    text = " ".join(texts)
    sf.write(path, wav, 24000, subtype="PCM_16")
    with open(jpath, "w", encoding="utf-8") as f:
        json.dump(dict(ids=list(EVA_CABAL_REF_IDS), text=text, dur=round(len(wav) / 24000, 3)), f, indent=1)
    return path, text


def make_engine(voice):
    os.makedirs(REFS_DIR, exist_ok=True)
    if voice == "EVA":
        E = pass2_gen.Engine("EVA", ref="ann", checkpoint=os.path.join(EXP, "eva_full_v2", "checkpoint-200"))
        ref_path, ref_text = build_eva_ann_cabal()
        with E.torch.inference_mode():
            E.prompts["ann_cabal"] = E.model.create_voice_clone_prompt(
                ref_audio=ref_path, ref_text=ref_text, preprocess_prompt=True
            )
        return E, "ann"
    E = pass2_gen.Engine("CABAL", ref="ann2", checkpoint=os.path.join(EXP, "cabal_full_v3", "checkpoint-75"))
    return E, "ann2"


def _transcribe_with_words(yf, sr):
    if pass2_asr._WM is None:
        pass2_asr.transcribe(np.zeros(16000, np.float32), 16000)
    y16 = resample_poly(yf, 16000, sr).astype(np.float32) if sr != 16000 else yf
    segs, _ = pass2_asr._WM.transcribe(
        np.concatenate([np.zeros(3200, np.float32), y16, np.zeros(3200, np.float32)]),
        language="en", beam_size=5, vad_filter=False, temperature=0.0, word_timestamps=True,
    )
    segs = list(segs)
    return " ".join(s.text for s in segs).strip(), segs


def one_sentence(E, base_ref, voice, S, canonical_sent, log, ref_feats):
    has_cabal = voice == "EVA" and bool(re.search(r"\bCABAL(?:'s)?\b", canonical_sent))
    if has_cabal:
        variants = eva_cabal_variants(canonical_sent)
        use_ref = "ann_cabal"
    else:
        variants = [("plain", canonical_sent)]
        use_ref = base_ref

    for spelling, tts_sent in variants:
        for speed in SPEEDS:
            best = None
            for seed in SEEDS:
                raw = E.gen(
                    tts_sent, seed=seed, speed=speed, steps=S["steps"], guidance=S["guidance"],
                    t_shift=S["t_shift"], pos_temp=S["pos_temp"], class_temp=S["class_temp"],
                    denoise=S["denoise"], ref=use_ref,
                )
                y, info = deliver(raw, tts_sent, voice)
                y = np.clip(y, -1, 1)
                yf = y.astype(np.float32)
                if has_cabal:
                    heard, segs = _transcribe_with_words(yf, 22050)
                else:
                    heard, segs = pass2_asr.transcribe(yf, 22050), None
                exact = same_words(heard, canonical_sent)
                sil = longest_silence(yf, 22050)
                pron_ok, pron_info = verify_cabal_pronunciation(yf, 22050, ref_feats, segs=segs) if (has_cabal and exact) else (True, [])
                pre_ok = exact and not info["truncated"] and sil <= 0.5 and pron_ok
                heard_u = pass2_asr.transcribe_unpadded(yf, 22050) if pre_ok else ""
                exact_u = same_words(heard_u, canonical_sent) if pre_ok else False
                ok = pre_ok and exact_u
                entry = dict(
                    text=canonical_sent, tts_text=tts_sent, ref=use_ref, spelling=spelling,
                    seed=seed, speed=speed, heard=heard, heard_unpadded=heard_u,
                    exact=exact, exact_unpadded=exact_u, truncated=bool(info["truncated"]),
                    silence=round(sil, 2), pron_ok=pron_ok, cabal_acoustic=pron_info, ok=ok,
                )
                log.append(entry)
                if ok:
                    return y, dict(
                        seed=seed, speed=speed, ref=use_ref, spelling=spelling,
                        seconds=round(len(y) / 22050, 2), heard=heard, heard_unpadded=heard_u,
                        cabal_acoustic=pron_info,
                    )
                if pre_ok and best is None:
                    best = (y, dict(
                        seed=seed, speed=speed, ref=use_ref, spelling=spelling,
                        seconds=round(len(y) / 22050, 2), heard=heard, heard_unpadded=heard_u,
                        cabal_acoustic=pron_info, note="padded exact (unpadded differed)",
                    ))
            if best is not None:
                return best
    return None, None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ids", default="")
    ap.add_argument("--overwrite", action="store_true")
    ap.add_argument("--dry", action="store_true")
    a = ap.parse_args()
    want = set(a.ids.split(",")) if a.ids else None
    todo = [(l, s, t) for l, s, t in B.BRIEFINGS if s and (not want or l in want)]
    for l, s, t in todo:
        nt = tts_normalize(t)
        print(l, s, len(sentences(nt)), "sentences")
    if a.dry:
        return
    os.makedirs(OUT, exist_ok=True)
    report_path = os.path.join(OUT, "report.json")
    report = json.load(open(report_path, encoding="utf-8")) if os.path.isfile(report_path) else {}
    ref_feats = load_cabal_ref_feats()
    settings = json.load(open(os.path.join(VG, "pass2_settings.json"), encoding="utf-8"))

    for voice in ("EVA", "CABAL"):
        mine = [x for x in todo if x[1] == voice]
        if not mine:
            continue
        S = settings[voice]
        E, base_ref = make_engine(voice)
        for label, _, text in mine:
            dest = os.path.join(DEV, "game-src", "EXPAND98", B.wav_path(label, voice))
            if os.path.isfile(dest) and not a.overwrite:
                print("exists, kept", dest)
                continue
            parts, meta, log = [], [], []
            nt = tts_normalize(text)
            for s in sentences(nt):
                y, m = one_sentence(E, base_ref, voice, S, s, log, ref_feats)
                if y is None:
                    print("FAILED", label, s, flush=True)
                    parts = None
                    break
                parts.append(y)
                meta.append(m)
                print(label, "ok", {k: m[k] for k in ("seed", "speed", "ref", "spelling", "seconds")}, flush=True)
            report[label] = dict(voice=voice, text=text, tts_text=nt, sentences=meta, takes=log)
            if parts is None:
                continue
            gap = np.zeros(int(GAP_S * 22050))
            joined = []
            for i, p in enumerate(parts):
                joined.append(p)
                if i + 1 < len(parts):
                    joined.append(gap)
            y = np.concatenate(joined)
            peak = float(np.abs(y).max())
            ceil_lin = 10 ** (CEIL_DB / 20)
            if peak > ceil_lin:
                y = y * (ceil_lin / peak)
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            sf.write(dest, y.astype(np.float32), 22050, subtype="PCM_16")
            q, _ = sf.read(dest, dtype="float32")
            report[label]["file"] = dest
            report[label]["duration_s"] = round(len(q) / 22050, 2)
            report[label]["lufs"] = round(float(lufs(q.astype(np.float64), 22050)), 2)
            report[label]["peak_db"] = round(float(20 * np.log10(np.abs(q).max() + 1e-12)), 2)
            report[label]["clipped"] = int((np.abs(q) >= 0.9999).sum())
            with open(report_path, "w", encoding="utf-8") as f:
                json.dump(report, f, indent=1)
        del E
        import torch, gc
        gc.collect()
        torch.cuda.empty_cache()

    with open(report_path, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=1)
    print("wrote", report_path)


if __name__ == "__main__":
    main()
