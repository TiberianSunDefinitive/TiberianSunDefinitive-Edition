r"""Filename-independent acoustic voice profiling, blind clustering, and audit for C&C Renegade.

Reads (strictly read-only):
  - C:\Westwood\SUN-dev\work\Reference\Voices\Renegade\transcripts.json (9,145 voice clips)
  - C:\Westwood\SUN-dev\work\Reference\Voices\Renegade\sfx\voice_barks\*.wav (24 bark clips)
  - C:\Westwood\SUN-dev\modernization\tools\audio\process_renegade_always.py (SPEAKER_MAP)
  - C:\Westwood\SUN-dev\modernization\audio_library\renegade\chatter\mapping.csv
  - C:\Westwood\SUN-dev\modernization\audio_library\renegade\renegade_1219\manifest.json
  - C:\Westwood\SUN-dev\game-src\EXPAND99\CHATTER.INI

Writes ONLY under:
  - C:\Westwood\SUN-dev\modernization\audio_library\renegade\acoustic_profiles\

Run with the OmniVoice venv:
  C:\Westwood\SUN-dev\work\Reference\OmniVoice\.venv\Scripts\python.exe -I renegade_acoustic_profile.py
  C:\Westwood\SUN-dev\work\Reference\OmniVoice\.venv\Scripts\python.exe -I renegade_acoustic_profile.py --from-cache
"""
from __future__ import annotations

import os

os.environ["HF_HOME"] = r"C:\Westwood\SUN-dev\work\_scratch\hf_speaker_cache"
os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"

import argparse
import ast
import collections
import concurrent.futures
import csv
import datetime
import html as html_mod
import json
import math
import re
import struct
import sys
import time
import warnings

import numpy as np
import soundfile as sf
import torch
from scipy.signal import butter, resample_poly, sosfiltfilt
from sklearn.cluster import AgglomerativeClustering
from sklearn.metrics import roc_auc_score, roc_curve

warnings.filterwarnings("ignore")

# --------------------------------------------------------------------------- paths
RENEGADE_ROOT = r"C:\Westwood\SUN-dev\work\Reference\Voices\Renegade"
TRANSCRIPTS_JSON = os.path.join(RENEGADE_ROOT, "transcripts.json")
VOICE_BARKS_DIR = os.path.join(RENEGADE_ROOT, "sfx", "voice_barks")
OLD_PROFILES_JSON = os.path.join(RENEGADE_ROOT, "voice_profiles.json")

MOD_AUDIO = r"C:\Westwood\SUN-dev\modernization\tools\audio"
PROCESS_ALWAYS_PY = os.path.join(MOD_AUDIO, "process_renegade_always.py")
MAPPING_CSV = r"C:\Westwood\SUN-dev\modernization\audio_library\renegade\chatter\mapping.csv"
MANIFEST_1219_JSON = r"C:\Westwood\SUN-dev\modernization\audio_library\renegade\renegade_1219\manifest.json"
CHATTER_INI = r"C:\Westwood\SUN-dev\game-src\EXPAND99\CHATTER.INI"

OUT_DIR = r"C:\Westwood\SUN-dev\modernization\audio_library\renegade\acoustic_profiles"
EMBEDDINGS_NPZ = os.path.join(OUT_DIR, "embeddings.npz")

PRIMARY_MODEL = "microsoft/wavlm-base-plus-sv"
FALLBACK_MODEL = "microsoft/unispeech-sat-base-plus-sv"

CALIBRATION_CODES = ["GBMG", "GCIM", "GCLS", "NCXK", "NCXS", "NCXP", "GCBB", "EVAG"]

# --------------------------------------------------------------------------- IMA ADPCM fallback decoder
IMA_INDEX = (-1, -1, -1, -1, 2, 4, 6, 8, -1, -1, -1, -1, 2, 4, 6, 8)
IMA_STEP = (
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
    73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449,
    494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272,
    2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493,
    10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
)


def decode_wav_fallback(path: str) -> tuple[np.ndarray, int]:
    """In-memory PCM / IMA-ADPCM WAV fallback reader returning float32 mono [-1, 1] and sample rate."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 12 or data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError(f"Not a RIFF/WAVE file: {path}")
    p = 12
    fmt = None
    payload = None
    while p + 8 <= len(data):
        cid = data[p:p + 4]
        size = struct.unpack_from("<I", data, p + 4)[0]
        body = data[p + 8:p + 8 + size]
        if cid == b"fmt ":
            fmt = struct.unpack_from("<HHIIHH", body, 0)
        elif cid == b"data":
            payload = body
            break
        p += 8 + size + (size & 1)
    if not fmt or payload is None:
        raise ValueError(f"Missing fmt/data chunk: {path}")
    tag, chans, rate, _, balign, bits = fmt
    if tag == 1:
        if bits == 16:
            arr = np.frombuffer(payload, dtype="<i2").astype(np.float32) / 32768.0
        elif bits == 8:
            arr = (np.frombuffer(payload, dtype=np.uint8).astype(np.float32) - 128.0) / 128.0
        else:
            raise ValueError(f"Unsupported PCM bit depth {bits}: {path}")
        if chans > 1:
            arr = arr[: (len(arr) // chans) * chans].reshape(-1, chans).mean(axis=1)
        return arr, int(rate)
    if tag != 0x11:
        raise ValueError(f"Unsupported WAV format tag {tag}: {path}")
    samples_ch = [[] for _ in range(chans)]
    for b0 in range(0, len(payload) - 4 * chans + 1, balign):
        block = payload[b0:b0 + balign]
        states = []
        for c in range(chans):
            smp, ix = struct.unpack_from("<hB", block, 4 * c)
            states.append([smp, min(88, ix)])
            samples_ch[c].append(smp)
        body = block[4 * chans:]
        chunks = len(body) // (4 * chans)
        for k in range(chunks):
            for c in range(chans):
                part = body[(k * chans + c) * 4:(k * chans + c) * 4 + 4]
                st = states[c]
                for byte in part:
                    for nib in (byte & 15, byte >> 4):
                        step = IMA_STEP[st[1]]
                        diff = step >> 3
                        if nib & 4:
                            diff += step
                        if nib & 2:
                            diff += step >> 1
                        if nib & 1:
                            diff += step >> 2
                        smp = st[0] - diff if (nib & 8) else st[0] + diff
                        st[0] = max(-32768, min(32767, smp))
                        st[1] = max(0, min(88, st[1] + IMA_INDEX[nib]))
                        samples_ch[c].append(st[0])
    arr = np.mean(np.array(samples_ch, dtype=np.float32), axis=0) / 32768.0
    return arr, int(rate)


def read_wav_mono(path: str) -> tuple[np.ndarray, int]:
    try:
        y, sr = sf.read(path, dtype="float32")
        if y.ndim > 1:
            y = y.mean(axis=1)
    except Exception:
        y, sr = decode_wav_fallback(path)
    y = np.asarray(y, dtype=np.float32)
    if len(y) > 0:
        y = y - float(np.mean(y))
    return y, int(sr)


# --------------------------------------------------------------------------- acoustic measurements (0 filename dependence)
HPS_N = 1024
HPS_HOP = 160
HPS_NFFT = 8192
HPS_DF = 16000.0 / HPS_NFFT
HPS_LO = int(65.0 / HPS_DF)
HPS_HI = int(420.0 / HPS_DF)
HPS_WIN = np.hanning(HPS_N).astype(np.float32)[:, None]
HPS_BINS = np.arange(HPS_LO, HPS_HI, dtype=np.int32)
HPS_FREQS = HPS_BINS.astype(np.float32) * HPS_DF

BAND_SOS = butter(4, [350.0, 3200.0], btype="bandpass", fs=16000.0, output="sos")

STAGE_TAG_RE = re.compile(r"(<[^>]*>|\[[^\]]*\]|\([^)]*\))")
NONVERBAL_WORD_RE = re.compile(
    r"^(?:a+h+|u+h+|o+h+|e+h+|g+a+h+|w+a+h+|y+a+h+|a+r+g+h+|u+g+h+|o+o+h+|e+e+k+|"
    r"h+m+|m+m+|p+f+f+|s+h+|b+r+r+|o+w+|o+o+f+|y+e+o+w+|a+a+r+g+h+|"
    r"h+[aeo]h*(?:\s+h+[aeo]h*)*|h+u+h+|w+h+o+a+|b+l+o+o+p+|g+o+n+g+)$"
)


def compute_spectral_features(y: np.ndarray, sr: int) -> dict[str, float]:
    """Compute STFT band power ratios & 99.5% rolloff cut_hz at native sample rate."""
    n_fft = 2048
    hop = 512
    if len(y) < n_fft:
        yp = np.pad(y, (0, n_fft - len(y)))
    else:
        yp = y
    n_frames = 1 + (len(yp) - n_fft) // hop
    win = np.hanning(n_fft).astype(np.float32)[:, None]
    frames = np.lib.stride_tricks.as_strided(
        yp,
        shape=(n_fft, n_frames),
        strides=(yp.strides[0], yp.strides[0] * hop),
    ) * win
    S = np.abs(np.fft.rfft(frames, n=n_fft, axis=0)) ** 2
    e = S.sum(axis=0)
    emax = float(e.max()) if len(e) else 0.0
    if emax <= 0.0:
        return dict(low_db=-60.0, mid_db=-60.0, hiss_db=-60.0, cut_hz=0.0)
    keep = e > emax * 0.02
    if int(keep.sum()) < 2:
        keep[:] = True
    p = S[:, keep].mean(axis=1)
    fq = np.fft.rfftfreq(n_fft, 1.0 / sr)
    core = float(p[(fq >= 450.0) & (fq < 2400.0)].sum())
    low = float(p[fq < 200.0].sum())
    mid = float(p[(fq >= 2400.0) & (fq < 6400.0)].sum())
    hiss = float(p[(fq >= 6400.0) & (fq < 10000.0)].sum())
    psum = float(p.sum()) + 1e-12
    cs = np.cumsum(p) / psum
    cut_hz = float(fq[min(len(fq) - 1, int(np.searchsorted(cs, 0.995)))])
    return {
        "low_db": round(10.0 * math.log10(low / (core + 1e-12) + 1e-12), 2),
        "mid_db": round(10.0 * math.log10(mid / (core + 1e-12) + 1e-12), 2),
        "hiss_db": round(10.0 * math.log10(hiss / (core + 1e-12) + 1e-12), 2),
        "cut_hz": round(cut_hz, 1),
    }


def classify_channel(low_db: float, mid_db: float, hiss_db: float, cut_hz: float, noise_floor_db: float) -> str:
    """Classify channel/radio processing strictly from spectral measurements."""
    if hiss_db > -21.0 or (hiss_db > -25.0 and noise_floor_db > -44.0):
        return "radio_static"
    if cut_hz < 4600.0 or (low_db < -24.0 and cut_hz < 6400.0) or (mid_db < -20.0 and low_db < -18.0):
        return "narrow_megaphone"
    if hiss_db > -31.0 or low_db < -16.0 or cut_hz < 7600.0:
        return "light_filtered"
    return "clean_studio"


def compute_hps_pitch(y16: np.ndarray) -> tuple[float, float, float, int]:
    """5-harmonic product spectrum F0 estimator (65-420 Hz) ported from cnc3_characters.py."""
    if len(y16) < 160:
        return 0.0, 0.0, 0.0, 0
    pad_n = HPS_N // 2
    yp = np.pad(y16, (pad_n, pad_n))
    if len(yp) < HPS_N:
        yp = np.pad(yp, (0, HPS_N - len(yp)))
    n_frames = 1 + (len(yp) - HPS_N) // HPS_HOP
    fr = np.lib.stride_tricks.as_strided(
        yp,
        shape=(HPS_N, n_frames),
        strides=(yp.strides[0], yp.strides[0] * HPS_HOP),
    ) * HPS_WIN
    e = np.sqrt(np.mean(fr ** 2, axis=0))
    emax = float(e.max()) if len(e) else 0.0
    if emax < 1e-5:
        return 0.0, 0.0, 0.0, 0
    keep = np.where((e >= emax * 0.2) & (e > 1e-4))[0]
    if len(keep) == 0:
        return 0.0, 0.0, 0.0, 0
    X = np.abs(np.fft.rfft(fr[:, keep], n=HPS_NFFT, axis=0))
    sp = np.log(X + 1e-6)
    h = np.zeros((len(HPS_BINS), len(keep)), dtype=np.float32)
    for k in range(1, 6):
        h += sp[HPS_BINS * k, :]
    idx = np.argmax(h, axis=0)
    peaks = h[idx, np.arange(len(keep))]
    med = np.median(h, axis=0)
    sd = np.std(h, axis=0) + 1e-9
    snr = (peaks - med) / sd
    voiced = HPS_FREQS[idx[snr > 2.5]]
    n_voiced = int(len(voiced))
    if n_voiced == 0:
        return 0.0, 0.0, 0.0, 0
    return (
        round(float(np.median(voiced)), 2),
        round(float(np.percentile(voiced, 25)), 2),
        round(float(np.percentile(voiced, 75)), 2),
        n_voiced,
    )


def compute_active_bounds(y16: np.ndarray) -> tuple[np.ndarray, float, float, float]:
    """Return active trimmed 16 kHz segment (min 0.25s), active_dur_s, active_rms_db, noise_floor_db."""
    win = 400
    hop = 160
    if len(y16) < win:
        yp = np.pad(y16, (0, win - len(y16)))
    else:
        yp = y16
    n_frames = 1 + (len(yp) - win) // hop
    fr = np.lib.stride_tricks.as_strided(
        yp,
        shape=(win, n_frames),
        strides=(yp.strides[0], yp.strides[0] * hop),
    )
    frame_rms = np.sqrt(np.mean(fr ** 2, axis=0))
    if len(frame_rms) == 0 or float(frame_rms.max()) <= 1e-7:
        seg = np.zeros(6400, dtype=np.float32)
        return seg, 0.0, -90.0, -90.0
    nz = frame_rms[frame_rms > 0]
    noise_floor = float(np.percentile(nz, 10)) if len(nz) else 1e-6
    noise_floor_db = round(20.0 * math.log10(max(noise_floor, 1e-6)), 2)
    thresh = max(float(frame_rms.max()) * 0.08, 10.0 ** (-45.0 / 20.0))
    act_mask = frame_rms > thresh
    if not np.any(act_mask):
        act_mask[int(np.argmax(frame_rms))] = True
    # Active span between first and last active frame (handles brief inter-word consonant stops)
    idx_act = np.where(act_mask)[0]
    first_f, last_f = int(idx_act[0]), int(idx_act[-1])
    active_dur_s = round(min(len(y16) / 16000.0, ((last_f - first_f) * hop + win) / 16000.0), 3)

    # Extract raw active samples for RMS measurement
    s_raw = max(0, first_f * hop)
    e_raw = min(len(y16), last_f * hop + win)
    raw_seg = y16[s_raw:e_raw] if e_raw > s_raw else y16
    active_rms = float(np.sqrt(np.mean(raw_seg ** 2)) + 1e-12)
    active_rms_db = round(20.0 * math.log10(active_rms), 2)

    # Trim with +-50 ms margin and zero-pad to >= 0.40s (6400 samples, min required by WavLM TDNN dilation=3 kernel=7)
    s_pad = max(0, s_raw - 800)
    e_pad = min(len(y16), e_raw + 800)
    seg = y16[s_pad:e_pad].astype(np.float32)
    if len(seg) < 6400:
        seg = np.pad(seg, (0, 6400 - len(seg)))
    return seg, active_dur_s, active_rms_db, noise_floor_db


def classify_utterance(text: str, active_dur_s: float, voiced_frames: int) -> str:
    """Tag utterance into speech / short_bark / nonverbal_effort."""
    cleaned = STAGE_TAG_RE.sub(" ", text or "").strip()
    alpha_tokens = re.findall(r"[A-Za-z]+(?:'[A-Za-z]+)?", cleaned)
    joined = " ".join(t.lower() for t in alpha_tokens)
    is_nonverbal_text = (len(alpha_tokens) == 0) or bool(NONVERBAL_WORD_RE.match(joined))
    if is_nonverbal_text or active_dur_s < 0.25 or voiced_frames < 3:
        return "nonverbal_effort"
    if active_dur_s >= 0.50 and voiced_frames >= 5:
        return "speech"
    return "short_bark"


def make_band_wave(seg: np.ndarray, pre_emph: float = 0.50) -> np.ndarray:
    """350-3200 Hz 4th-order Butterworth bandpass + mild pre-emphasis + RMS norm."""
    yb = sosfiltfilt(BAND_SOS, seg).astype(np.float32)
    if len(yb) > 1:
        yb = np.concatenate([yb[:1], yb[1:] - pre_emph * yb[:-1]]).astype(np.float32)
    rms = float(np.sqrt(np.mean(yb ** 2)) + 1e-8)
    return (yb / rms * 0.1).astype(np.float32)


def make_full_wave(seg: np.ndarray) -> np.ndarray:
    rms = float(np.sqrt(np.mean(seg ** 2)) + 1e-8)
    return (seg / rms * 0.1).astype(np.float32)


def process_one_clip(item: dict) -> tuple[dict, np.ndarray, np.ndarray]:
    full_path = item["full_path"]
    y, sr = read_wav_mono(full_path)
    dur_s = round(float(len(y) / max(sr, 1)), 3)
    spec = compute_spectral_features(y, sr)
    g = math.gcd(16000, sr)
    y16 = resample_poly(y, 16000 // g, sr // g).astype(np.float32) if sr != 16000 else y
    seg, active_dur_s, active_rms_db, noise_floor_db = compute_active_bounds(y16)
    f0_med, f0_p25, f0_p75, voiced_frames = compute_hps_pitch(y16)
    ch_type = classify_channel(spec["low_db"], spec["mid_db"], spec["hiss_db"], spec["cut_hz"], noise_floor_db)
    utt_cat = classify_utterance(item["text"], active_dur_s, voiced_frames)
    rec = {
        "index": item["index"],
        "rel_path": item["rel_path"],
        "original_file": item["original_file"],
        "speaker_code": item["speaker_code"],
        "character": item["character"],
        "text": item["text"],
        "transcript_source": item["transcript_source"],
        "match_method": item["match_method"],
        "matched_speaker_code": item["matched_speaker_code"],
        "source_bucket": item["source_bucket"],
        "sample_rate": sr,
        "duration_s": dur_s,
        "active_dur_s": active_dur_s,
        "active_rms_db": active_rms_db,
        "noise_floor_db": noise_floor_db,
        "f0_med_hz": f0_med,
        "f0_p25_hz": f0_p25,
        "f0_p75_hz": f0_p75,
        "voiced_frames": voiced_frames,
        "low_db": spec["low_db"],
        "mid_db": spec["mid_db"],
        "hiss_db": spec["hiss_db"],
        "cut_hz": spec["cut_hz"],
        "channel_type": ch_type,
        "utterance_type": utt_cat,
    }
    return rec, make_full_wave(seg), make_band_wave(seg)


# --------------------------------------------------------------------------- corpus loading
def load_speaker_map() -> dict[str, str]:
    txt = open(PROCESS_ALWAYS_PY, encoding="utf-8").read()
    m = re.search(r"SPEAKER_MAP = (\{.*?\n\})", txt, re.S)
    smap = ast.literal_eval(m.group(1))
    smap.update({
        "SYDN": "Sydney",
        "RAVE": "Raveshaw",
        "LCKE": "General Locke",
        "00-N": "Announcer / EVA (00-N)",
        "GCBL": "Speaker_GCBL",
        "AI_BARKS": "Generic Soldier AI Barks",
    })
    return smap


def load_corpus() -> list[dict]:
    with open(TRANSCRIPTS_JSON, encoding="utf-8") as f:
        t_rows = json.load(f)
    items = []
    seen_rel = set()
    for r in t_rows:
        rel = r["rel_path"].replace("\\", "/")
        seen_rel.add(rel.lower())
        code = r.get("speaker_code") or "UNLABELED"
        mm = r.get("match_method") or ""
        if code.startswith("MX0_"):
            bucket = "MX0"
        elif code == "DSGN":
            bucket = "DSGN"
        elif code == "UNLABELED":
            bucket = "UNLABELED"
        elif code == "AI_BARKS":
            bucket = "AI_BARKS"
        else:
            bucket = "NAMED"
        items.append({
            "index": len(items),
            "rel_path": rel,
            "full_path": os.path.join(RENEGADE_ROOT, rel.replace("/", os.sep)),
            "original_file": r.get("original_file") or os.path.basename(rel),
            "speaker_code": code,
            "character": r.get("character") or code,
            "text": r.get("text") or "",
            "transcript_source": r.get("transcript_source") or "none",
            "match_method": mm,
            "matched_speaker_code": r.get("matched_speaker_code") or "",
            "source_bucket": bucket,
        })

    if os.path.isdir(VOICE_BARKS_DIR):
        for fn in sorted(os.listdir(VOICE_BARKS_DIR)):
            if not fn.lower().endswith(".wav"):
                continue
            rel = f"sfx/voice_barks/{fn}"
            if rel.lower() in seen_rel:
                continue
            seen_rel.add(rel.lower())
            items.append({
                "index": len(items),
                "rel_path": rel,
                "full_path": os.path.join(VOICE_BARKS_DIR, fn),
                "original_file": fn,
                "speaker_code": "SFX_VOICE_BARKS",
                "character": "SFX Voice Barks",
                "text": "",
                "transcript_source": "none",
                "match_method": "",
                "matched_speaker_code": "",
                "source_bucket": "sfx_voice_barks",
            })
    return items


# --------------------------------------------------------------------------- GPU X-vector extraction
def load_speaker_model():
    from transformers import AutoFeatureExtractor, WavLMForXVector, UniSpeechSatForXVector

    device = "cuda" if torch.cuda.is_available() else "cpu"
    for model_id, cls in ((PRIMARY_MODEL, WavLMForXVector), (FALLBACK_MODEL, UniSpeechSatForXVector)):
        try:
            print(f"Loading speaker model {model_id} onto {device}...", flush=True)
            fe = AutoFeatureExtractor.from_pretrained(model_id)
            model = cls.from_pretrained(model_id).to(device).eval()
            return model_id, fe, model, device
        except Exception as exc:
            print(f"ERROR loading {model_id}: {type(exc).__name__}: {exc}", file=sys.stderr, flush=True)
            if model_id == FALLBACK_MODEL:
                raise RuntimeError(f"Both primary and fallback speaker models failed to load: {exc}") from exc
    raise RuntimeError("No speaker model loaded")


@torch.inference_mode()
def run_xvector_pass(
    waves: list[np.ndarray],
    fe,
    model,
    device: str,
    label: str,
    max_ratio: float = 1.015,
    max_pad_samples: int = 240,
    max_bs: int = 32,
) -> np.ndarray:
    """Length-bucketed GPU X-vector pass minimizing padding to preserve GroupNorm fidelity."""
    n = len(waves)
    dim = int(getattr(model.config, "xvector_output_dim", 512))
    out = np.zeros((n, dim), dtype=np.float32)
    order = sorted(range(n), key=lambda i: len(waves[i]))
    i = 0
    batches = 0
    t0 = time.time()
    while i < n:
        j = i + 1
        min_l = len(waves[order[i]])
        max_allowed = max(int(min_l * max_ratio), min_l + max_pad_samples)
        while j < n and (j - i) < max_bs and len(waves[order[j]]) <= max_allowed:
            j += 1
        idxs = order[i:j]
        batch = [waves[k] for k in idxs]
        if len(batch) == 1:
            inp = torch.from_numpy(batch[0]).unsqueeze(0).to(device)
            emb = model(inp).embeddings
        else:
            inp = fe(batch, sampling_rate=16000, padding=True, return_attention_mask=True, return_tensors="pt")
            inp = {k: v.to(device) for k, v in inp.items()}
            emb = model(**inp).embeddings
        emb = torch.nn.functional.normalize(emb.float(), dim=-1).cpu().numpy()
        for bi, idx in enumerate(idxs):
            out[idx] = emb[bi]
        batches += 1
        i = j
        if batches % 150 == 0 or i == n:
            print(f"  [{label}] {i}/{n} clips ({batches} batches, {time.time() - t0:.1f}s)", flush=True)
    return out


def extract_and_cache(items: list[dict]) -> dict:
    os.makedirs(OUT_DIR, exist_ok=True)
    t0 = time.time()
    print(f"Extracting spectral, pitch, and active-segment features for {len(items)} clips...", flush=True)
    records = [None] * len(items)
    waves_full = [None] * len(items)
    waves_band = [None] * len(items)
    with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
        for idx, (rec, wf, wb) in enumerate(pool.map(process_one_clip, items)):
            records[idx] = rec
            waves_full[idx] = wf
            waves_band[idx] = wb
            if (idx + 1) % 1500 == 0 or idx + 1 == len(items):
                print(f"  Audio features: {idx + 1}/{len(items)} ({time.time() - t0:.1f}s)", flush=True)

    model_id, fe, model, device = load_speaker_model()
    emb_full = run_xvector_pass(waves_full, fe, model, device, "emb_full")
    emb_band = run_xvector_pass(waves_band, fe, model, device, "emb_band")
    emb = 0.60 * emb_band + 0.40 * emb_full
    norms = np.linalg.norm(emb, axis=1, keepdims=True)
    emb = (emb / np.maximum(norms, 1e-8)).astype(np.float32)

    meta_json = json.dumps(records, ensure_ascii=False)
    np.savez_compressed(
        EMBEDDINGS_NPZ,
        emb_full=emb_full.astype(np.float32),
        emb_band=emb_band.astype(np.float32),
        emb=emb.astype(np.float32),
        model_id=np.array([model_id]),
        meta_json=np.array([meta_json]),
    )
    print(f"Saved embeddings cache to {EMBEDDINGS_NPZ} ({time.time() - t0:.1f}s total)", flush=True)
    return load_cache()


def load_cache() -> dict:
    z = np.load(EMBEDDINGS_NPZ, allow_pickle=False)
    records = json.loads(str(z["meta_json"][0]))
    return {
        "emb_full": z["emb_full"].astype(np.float32),
        "emb_band": z["emb_band"].astype(np.float32),
        "emb": z["emb"].astype(np.float32),
        "model_id": str(z["model_id"][0]),
        "records": records,
    }


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--from-cache", action="store_true", help="Reuse cached embeddings.npz")
    ap.add_argument("--extract-only", action="store_true", help="Only extract and save embeddings.npz")
    args = ap.parse_args()

    if args.from_cache and os.path.isfile(EMBEDDINGS_NPZ):
        data = load_cache()
        print(f"Loaded cache: {len(data['records'])} clips ({data['model_id']})")
    else:
        items = load_corpus()
        print(f"Loaded corpus: {len(items)} items")
        data = extract_and_cache(items)

    recs = data["records"]
    print("Utterance counts:", collections.Counter(r["utterance_type"] for r in recs))
    print("Channel counts:", collections.Counter(r["channel_type"] for r in recs))
    if args.extract_only:
        return


if __name__ == "__main__":
    main()
