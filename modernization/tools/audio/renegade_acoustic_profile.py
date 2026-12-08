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
CLUSTERS_JSON = os.path.join(OUT_DIR, "voice_clusters.json")
PURITY_JSON = os.path.join(OUT_DIR, "code_purity_and_shared_actors.json")
CLIPS_CSV = os.path.join(OUT_DIR, "clip_acoustic_profiles.csv")
UNRES_CSV = os.path.join(OUT_DIR, "unidentified_resolutions.csv")
REPORT_MD = os.path.join(OUT_DIR, "CHARACTERS_ACOUSTIC.md")
AUDITION_HTML = os.path.join(OUT_DIR, "audition_acoustic.html")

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
    r"u+h+g+|d+a+h+|g+a+|a+a+a+k+|e+r+|u+r+m+|w+u+p?|o+w+c+h+|h+u+|"
    r"h+m+|m+m+|p+f+f+|s+h+|b+r+r+|o+w+|o+o+f+|y+e+o+w+|a+a+r+g+h+|"
    r"h+[aeo]h*(?:\s+h+[aeo]h*)*|h+u+h+|w+h+o+a+|b+l+o+o+p+|g+o+n+g+)$"
)
ACTION_LABEL_RE = re.compile(
    r"^(?:scream|yell|holler|wail|agonize|choke|gasp|groan|grunt|moan|sigh|cough|pant|laugh|sob|cry)(?:\s*\d+)?[.!]*$",
    re.I,
)
WHISPER_HALLUC_RE = re.compile(r"^(?:thanks?|thank\s+you)\s+for\s+watching[.!]*$", re.I)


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
    if cut_hz < 5200.0 or (low_db < -28.0 and cut_hz < 6800.0) or (low_db < -32.0 and hiss_db < -25.0):
        return "narrow_megaphone"
    if low_db < -15.0 or (noise_floor_db > -30.0 and hiss_db > -20.0):
        return "radio_static"
    if cut_hz < 7600.0 or noise_floor_db > -38.0:
        return "light_filtered"
    return "clean_studio"


def compute_hps_pitch(y16: np.ndarray) -> tuple[float, float, float, int, float]:
    """5-harmonic product spectrum F0 estimator (65-420 Hz) + odd-harmonic octave-doubling guard."""
    if len(y16) < 160:
        return 0.0, 0.0, 0.0, 0, 0.0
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
        return 0.0, 0.0, 0.0, 0, 0.0
    keep = np.where((e >= emax * 0.2) & (e > 1e-4))[0]
    if len(keep) == 0:
        return 0.0, 0.0, 0.0, 0, 0.0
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
    sel = np.where(snr > 2.5)[0]
    n_voiced = int(len(sel))
    if n_voiced == 0:
        return 0.0, 0.0, 0.0, 0, 0.0
    bins_v = HPS_BINS[idx[sel]]
    raw_freqs = HPS_FREQS[idx[sel]]
    guarded_freqs = raw_freqs.copy()
    max_spec_bin = sp.shape[0] - 1
    for vi, fi in enumerate(sel):
        b = int(bins_v[vi])
        if raw_freqs[vi] >= 180.0 and (b // 2) >= HPS_LO:
            bh = b // 2
            odd_b = np.array([3 * bh, 5 * bh, 7 * bh])
            even_b = np.array([2 * bh, 4 * bh, 6 * bh])
            val_b = np.array([int(2.5 * bh), int(3.5 * bh), int(4.5 * bh), int(5.5 * bh), int(6.5 * bh)])
            odd_b = odd_b[odd_b <= max_spec_bin]
            even_b = even_b[even_b <= max_spec_bin]
            val_b = val_b[val_b <= max_spec_bin]
            if len(odd_b) >= 2 and len(val_b) >= 2:
                odd_e = float(np.mean(sp[odd_b, fi]))
                even_e = float(np.mean(sp[even_b, fi]))
                val_e = float(np.mean(sp[val_b, fi]))
                if (odd_e - val_e) > 0.55 and (odd_e - val_e) > 0.55 * max(even_e - val_e, 0.1):
                    guarded_freqs[vi] = bh * HPS_DF
    return (
        round(float(np.median(raw_freqs)), 2),
        round(float(np.percentile(raw_freqs, 25)), 2),
        round(float(np.percentile(raw_freqs, 75)), 2),
        n_voiced,
        round(float(np.median(guarded_freqs)), 2),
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
    if ACTION_LABEL_RE.match(cleaned) or WHISPER_HALLUC_RE.match(cleaned):
        is_nonverbal_text = True
    else:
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
    f0_med, f0_p25, f0_p75, voiced_frames, f0_guard = compute_hps_pitch(y16)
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
        "f0_guard_hz": f0_guard,
        "f0_p25_hz": f0_p25,
        "f0_p75_hz": f0_p75,
        "voiced_frames": voiced_frames,
        "low_db": spec["low_db"],
        "mid_db": spec["mid_db"],
        "hiss_db": spec["hiss_db"],
        "cut_hz": spec["cut_hz"],
        "channel_type": ch_type,
        "utterance_type": utt_cat,
        "_tag_version": 3,
    }
    return rec, make_full_wave(seg), make_band_wave(seg)


def fit_pca_whiten(emb: np.ndarray, speech_mask: np.ndarray, k: int = 256, reg: float = 0.02) -> tuple[np.ndarray, dict]:
    """Fit unsupervised PCA whitening strictly on active speech clips (0 filename dependence)."""
    fit_idx = np.where(speech_mask)[0]
    Xf = emb[fit_idx].astype(np.float64)
    mu = Xf.mean(axis=0, keepdims=True)
    Xc = Xf - mu
    cov = (Xc.T @ Xc) / max(len(Xf), 1)
    vals, vecs = np.linalg.eigh(cov)
    order = np.argsort(vals)[::-1][:k]
    vals = np.maximum(vals[order], 0.0)
    vecs = vecs[:, order]
    scale = 1.0 / np.sqrt(vals + reg)
    W = (emb.astype(np.float64) - mu) @ (vecs * scale)
    W /= np.maximum(np.linalg.norm(W, axis=1, keepdims=True), 1e-8)
    explained = float(vals.sum() / np.maximum(np.trace(cov), 1e-12))
    return W.astype(np.float32), {"k": k, "reg": reg, "n_fit": int(len(fit_idx)), "explained_var": round(explained, 4)}


def pitch_penalty_matrix(f0_a: np.ndarray, f0_b: np.ndarray, slack_oct: float = 0.45, weight: float = 0.35) -> np.ndarray:
    """Soft quadratic log-F0 penalty beyond slack_oct octaves when both F0s > 0."""
    va = f0_a > 0
    vb = f0_b > 0
    la = np.zeros_like(f0_a, dtype=np.float32)
    lb = np.zeros_like(f0_b, dtype=np.float32)
    la[va] = np.log2(f0_a[va])
    lb[vb] = np.log2(f0_b[vb])
    od = np.abs(la[:, None] - lb[None, :]) * (va[:, None] & vb[None, :])
    return weight * (np.maximum(0.0, od - slack_oct) ** 2)


def pitch_penalty_vec(f0_val: float, f0_targets: np.ndarray, slack_oct: float = 0.45, weight: float = 0.50) -> np.ndarray:
    pen = np.zeros(len(f0_targets), dtype=np.float32)
    if f0_val <= 0:
        return pen
    vt = f0_targets > 0
    if np.any(vt):
        od = np.abs(np.log2(f0_val / f0_targets[vt]))
        pen[vt] = weight * (np.maximum(0.0, od - slack_oct) ** 2)
    return pen


def describe_voice(f0_med: float, f0_p25: float, f0_p75: float, low_db: float, mid_db: float, channel: str) -> str:
    if f0_med <= 0:
        reg = "unvoiced/noisy"
    elif f0_med < 95:
        reg = "ultra-low bass / processed mutant"
    elif f0_med < 125:
        reg = "deep bass-baritone male"
    elif f0_med < 155:
        reg = "mid-low baritone male"
    elif f0_med < 185:
        reg = "tenor / high male or low alto"
    elif f0_med < 225:
        reg = "alto / female or strained radio"
    elif f0_med < 275:
        reg = "high female / sharp shout"
    else:
        reg = "soprano / heavy high-pass combat"
    iqr = f0_p75 - f0_p25 if (f0_p75 > 0 and f0_p25 > 0) else 0.0
    expr = "monotone" if iqr < 18 else ("moderate inflection" if iqr < 45 else "highly expressive")
    tone = "dark/bassy" if low_db > -10 and mid_db < -12 else ("bright/cutting" if mid_db > -6 else "balanced")
    return f"{reg}, {expr}, {tone}, {channel}"


# --------------------------------------------------------------------------- chatter cross-reference
def load_chatter_index(recs: list[dict]) -> dict:
    """Parse mapping.csv, renegade_1219/manifest.json, and EXPAND99/CHATTER.INI."""
    mapped_rel: dict[str, set[str]] = collections.defaultdict(set)
    mapped_stem: dict[str, set[str]] = collections.defaultdict(set)
    set_stems: dict[str, set[str]] = collections.defaultdict(set)

    if os.path.isfile(MAPPING_CSV):
        with open(MAPPING_CSV, encoding="utf-8", newline="") as f:
            for row in csv.DictReader(f):
                rel = (row.get("source_rel_path") or "").replace("\\", "/").strip().lower()
                vs = (row.get("voice_set") or "").strip()
                if rel and vs:
                    mapped_rel[rel].add(vs)
                    stem = os.path.splitext(os.path.basename(rel))[0].removesuffix("_snd")
                    mapped_stem[stem].add(vs)

    if os.path.isfile(MANIFEST_1219_JSON):
        with open(MANIFEST_1219_JSON, encoding="utf-8") as f:
            mf = json.load(f)
        for row in mf.get("voice", []):
            rel = (row.get("source") or "").replace("\\", "/").strip().lower()
            vs = (row.get("set") or "").strip()
            name = (row.get("name") or "").strip().lower().removesuffix("_snd")
            if rel and vs:
                mapped_rel[rel].add(vs)
            if name and vs:
                mapped_stem[name].add(vs)

    ini_voice_sets: list[str] = []
    if os.path.isfile(CHATTER_INI):
        sec = None
        in_vs = False
        vs_set = set()
        with open(CHATTER_INI, encoding="utf-8", errors="replace") as f:
            for raw in f:
                ln = raw.strip()
                if not ln or ln.startswith(";"):
                    continue
                if ln.startswith("[") and ln.endswith("]"):
                    sec = ln[1:-1].strip()
                    in_vs = (sec.lower() == "voicesets")
                    continue
                if "=" not in ln or not sec:
                    continue
                k, v = [p.strip() for p in ln.split("=", 1)]
                if in_vs:
                    ini_voice_sets.append(v)
                    vs_set.add(v)
                elif sec in vs_set and k.lower() not in ("speaker", "side", "level", "voice", "variant"):
                    for token in v.split(","):
                        st = token.strip().lower().removesuffix(".wav").removesuffix("_snd")
                        if st:
                            mapped_stem[st].add(sec)
                            set_stems[sec].add(st)

    clip_sets: list[list[str]] = []
    for r in recs:
        rel_l = r["rel_path"].lower()
        stem_l = os.path.splitext(r["original_file"].lower())[0].removesuffix("_snd")
        s = set(mapped_rel.get(rel_l, ())) | set(mapped_stem.get(stem_l, ()))
        clip_sets.append(sorted(s))

    return {
        "ini_voice_sets": ini_voice_sets,
        "clip_sets": clip_sets,
        "n_mapped_clips": sum(1 for s in clip_sets if s),
    }


def load_old_profiles() -> dict[str, dict]:
    if not os.path.isfile(OLD_PROFILES_JSON):
        return {}
    with open(OLD_PROFILES_JSON, encoding="utf-8") as f:
        rows = json.load(f)
    return {r["speaker_code"]: r for r in rows if "speaker_code" in r}


# --------------------------------------------------------------------------- Analysis A: Empirical Calibration
def _eval_calibration_subset(recs: list[dict], X: np.ndarray, codes: set[str], clean_pure: bool) -> dict:
    sel, labs = [], []
    for i, r in enumerate(recs):
        if r["utterance_type"] != "speech" or r["match_method"] == "acoustic_match":
            continue
        c = r["speaker_code"]
        if c not in codes:
            continue
        if clean_pure and c == "GBMG" and r["original_file"].startswith("m00rado_"):
            continue
        sel.append(i)
        labs.append(c)
    sel = np.array(sel, dtype=np.int32)
    labs = np.array(labs)
    Xs = X[sel]
    S = Xs @ Xs.T
    tri = np.triu_indices(len(sel), k=1)
    y_pair = (labs[tri[0]] == labs[tri[1]]).astype(np.int32)
    s_pair = S[tri]
    auc_pair = float(roc_auc_score(y_pair, s_pair))
    fpr_p, tpr_p, thr_p = roc_curve(y_pair, s_pair)
    fnr_p = 1.0 - tpr_p
    ee_p = int(np.argmin(np.abs(fpr_p - fnr_p)))

    cents = {c: Xs[labs == c].sum(axis=0) for c in sorted(set(labs))}
    ckeys = sorted(cents)
    cmat = np.stack([cents[c] / np.maximum(np.linalg.norm(cents[c]), 1e-8) for c in ckeys])
    s_same, s_diff = [], []
    per_actor = {}
    for ck_idx, ck in enumerate(ckeys):
        c_pos = np.where(labs == ck)[0]
        same_vals, diff_vals = [], []
        for pos in c_pos:
            v = cents[ck] - Xs[pos]
            v /= np.maximum(np.linalg.norm(v), 1e-8)
            sv = float(Xs[pos] @ v)
            s_same.append(sv)
            same_vals.append(sv)
            for j, ok in enumerate(ckeys):
                if j != ck_idx:
                    dv = float(Xs[pos] @ cmat[j])
                    s_diff.append(dv)
                    diff_vals.append(dv)
        per_actor[ck] = {
            "clips": int(len(c_pos)),
            "intra_centroid_mean": round(float(np.mean(same_vals)), 4),
            "intra_centroid_p10": round(float(np.percentile(same_vals, 10)), 4),
            "max_inter_centroid_mean": round(float(np.mean(diff_vals)), 4),
        }

    yc = np.array([1] * len(s_same) + [0] * len(s_diff), dtype=np.int32)
    sc = np.array(s_same + s_diff, dtype=np.float32)
    auc_cent = float(roc_auc_score(yc, sc))
    fpr_c, tpr_c, thr_c = roc_curve(yc, sc)
    fnr_c = 1.0 - tpr_c
    ee_c = int(np.argmin(np.abs(fpr_c - fnr_c)))
    prec_bal = tpr_c / np.maximum(tpr_c + fpr_c, 1e-9)

    def _at_prec(target: float) -> dict:
        hits = np.where((prec_bal >= target) & (tpr_c >= 0.05))[0]
        idx = int(hits[-1]) if len(hits) else int(ee_c)
        return {
            "threshold": round(float(thr_c[idx]), 4),
            "tpr": round(float(tpr_c[idx]), 4),
            "fpr": round(float(fpr_c[idx]), 4),
            "balanced_precision": round(float(prec_bal[idx]), 4),
        }

    cross_channel = {}
    for ck in sorted(codes):
        c_cl = [i for i in sel if recs[i]["speaker_code"] == ck and recs[i]["channel_type"] == "clean_studio"]
        c_rd = [i for i in sel if recs[i]["speaker_code"] == ck and recs[i]["channel_type"] in ("radio_static", "narrow_megaphone")]
        if len(c_cl) >= 3 and len(c_rd) >= 3:
            vcl = X[c_cl].mean(axis=0); vcl /= np.maximum(np.linalg.norm(vcl), 1e-8)
            vrd = X[c_rd].mean(axis=0); vrd /= np.maximum(np.linalg.norm(vrd), 1e-8)
            cross_channel[ck] = {
                "clean_count": int(len(c_cl)),
                "radio_meg_count": int(len(c_rd)),
                "centroid_cos": round(float(vcl @ vrd), 4),
                "radio_to_clean_clip_median": round(float(np.median(X[c_rd] @ vcl)), 4),
            }

    return {
        "n_clips": int(len(sel)),
        "codes": sorted(ckeys),
        "pairwise": {
            "intra_mean": round(float(np.mean(s_pair[y_pair == 1])), 4),
            "intra_median": round(float(np.median(s_pair[y_pair == 1])), 4),
            "inter_mean": round(float(np.mean(s_pair[y_pair == 0])), 4),
            "inter_median": round(float(np.median(s_pair[y_pair == 0])), 4),
            "roc_auc": round(auc_pair, 4),
            "eer": round(float((fpr_p[ee_p] + fnr_p[ee_p]) / 2.0), 4),
            "eer_threshold": round(float(thr_p[ee_p]), 4),
        },
        "clip_vs_centroid": {
            "intra_mean": round(float(np.mean(s_same)), 4),
            "intra_median": round(float(np.median(s_same)), 4),
            "inter_mean": round(float(np.mean(s_diff)), 4),
            "inter_median": round(float(np.median(s_diff)), 4),
            "roc_auc": round(auc_cent, 4),
            "eer": round(float((fpr_c[ee_c] + fnr_c[ee_c]) / 2.0), 4),
            "eer_threshold": round(float(thr_c[ee_c]), 4),
            "prec_95": _at_prec(0.95),
            "prec_98": _at_prec(0.98),
            "prec_985": _at_prec(0.985),
            "prec_99": _at_prec(0.99),
        },
        "per_actor": per_actor,
        "cross_channel": cross_channel,
    }


def run_calibration(recs: list[dict], Ew: np.ndarray, emb_raw: np.ndarray) -> dict:
    pure6 = {"GBMG", "GCIM", "GCLS", "NCXK", "GCBB", "EVAG"}
    all8 = set(CALIBRATION_CODES)
    cal = {
        "whitened_pure6": _eval_calibration_subset(recs, Ew, pure6, clean_pure=True),
        "whitened_all8": _eval_calibration_subset(recs, Ew, all8, clean_pure=False),
        "raw_pure6": _eval_calibration_subset(recs, emb_raw, pure6, clean_pure=True),
        "raw_all8": _eval_calibration_subset(recs, emb_raw, all8, clean_pure=False),
        "impure_calibration_notes": [
            "NCXS: 19 of 21 native speech clips (m01ncxs_dsgn*) match male Nod voice NCXK (~0.97 raw cos, ~139 Hz); only 2 l06b_*_sak* lines are female Sakura.",
            "NCXP: mixed folder containing Sydney Mobius (m06dsgn_dsgn228a1ncxp_snd.wav, 220.7 Hz), mutated Bio-Petrova (l11b_01/02_pet*, ~76-90 Hz), and human Petrova.",
            "GBMG: contains 30 mission radio lines (m00rado_dsgn0050..0079i1gbmg_snd.wav) acoustically separate from Wally Wingert Havoc (cos = -0.208 in centered space).",
        ],
    }
    w6 = cal["whitened_pure6"]["clip_vs_centroid"]
    t_high = float(w6["prec_98"]["threshold"])
    t_med = float(w6["prec_95"]["threshold"])
    cal["recommended_thresholds"] = {
        "space": "PCA-whitened (k=256, reg=0.02)",
        "high_confidence": t_high,
        "medium_confidence": t_med,
        "eer_threshold": w6["eer_threshold"],
        "prec_99_threshold": w6["prec_99"]["threshold"],
    }
    return cal


# --------------------------------------------------------------------------- Analysis B: Blind AVS_* Clustering
def run_blind_clustering(
    recs: list[dict],
    Ew: np.ndarray,
    emb_raw: np.ndarray,
    t_med: float,
    t_high: float,
) -> dict:
    """Pure acoustic unsupervised speaker clustering (ZERO filename input)."""
    from scipy.sparse.csgraph import connected_components

    sp_idx = np.array([i for i, r in enumerate(recs) if r["utterance_type"] == "speech"], dtype=np.int32)
    X = Ew[sp_idx]
    S = X @ X.T
    np.fill_diagonal(S, 1.0)
    f0_sp = np.array([max(recs[i]["f0_guard_hz"], 0.0) for i in sp_idx], dtype=np.float32)

    D_pen = np.clip(1.0 - S, 0.0, 2.0) + pitch_penalty_matrix(f0_sp, f0_sp, slack_oct=0.45, weight=0.35)
    lbl1 = AgglomerativeClustering(n_clusters=None, metric="precomputed", linkage="average", distance_threshold=0.50).fit_predict(D_pen)
    cnt1 = collections.Counter(lbl1)
    cores = sorted([c for c, n in cnt1.items() if n >= 5])

    def _stats(lbl_arr: np.ndarray, cids: list[int]) -> tuple[np.ndarray, np.ndarray]:
        C = np.stack([X[lbl_arr == c].mean(axis=0) for c in cids])
        C /= np.maximum(np.linalg.norm(C, axis=1, keepdims=True), 1e-8)
        fc = np.array(
            [float(np.median(f0_sp[(lbl_arr == c) & (f0_sp > 0)])) if np.any((lbl_arr == c) & (f0_sp > 0)) else 0.0 for c in cids],
            dtype=np.float32,
        )
        return C, fc

    C1, fc1 = _stats(lbl1, cores)
    Dc = np.clip(1.0 - (C1 @ C1.T), 0.0, 2.0) + pitch_penalty_matrix(fc1, fc1, slack_oct=0.45, weight=0.50)
    lbl2 = AgglomerativeClustering(n_clusters=None, metric="precomputed", linkage="complete", distance_threshold=1.0 - 0.72).fit_predict(Dc)
    cmap = {cores[i]: int(lbl2[i]) for i in range(len(cores))}
    out = np.array([cmap.get(int(c), -1) for c in lbl1], dtype=np.int32)

    m_cores = sorted([c for c in set(out) if c >= 0])
    C2, fc2 = _stats(out, m_cores)
    nxt = (max(m_cores) + 1) if m_cores else 0
    for sc_id, n in cnt1.items():
        if 2 <= n < 5:
            m = (lbl1 == sc_id)
            sv = X[m].mean(axis=0)
            sv /= np.maximum(np.linalg.norm(sv), 1e-8)
            fv_vals = f0_sp[m][f0_sp[m] > 0]
            sf0 = float(np.median(fv_vals)) if len(fv_vals) else 0.0
            sims = (C2 @ sv) - pitch_penalty_vec(sf0, fc2, slack_oct=0.45, weight=0.50)
            bi = int(np.argmax(sims))
            if sims[bi] >= 0.62:
                out[m] = m_cores[bi]
            elif n >= 3:
                out[m] = nxt
                nxt += 1

    topk_sets = [set(row.tolist()) for row in np.argsort(-S, axis=1)[:, 1:11]]
    for _ in range(3):
        vc = sorted([c for c, n in collections.Counter(out).items() if c >= 0 and n >= 3])
        M, mf0 = _stats(out, vc)
        Ms_pen = (M @ M.T) - pitch_penalty_matrix(mf0, mf0, slack_oct=0.45, weight=0.50)
        adj = np.zeros((len(vc), len(vc)), dtype=np.int32)
        pos_map = {i: np.where(out == vc[i])[0] for i in range(len(vc))}
        set_map = {i: set(pos_map[i].tolist()) for i in range(len(vc))}
        for i in range(len(vc)):
            for j in range(i + 1, len(vc)):
                if Ms_pen[i, j] >= 0.70:
                    hij = float(np.mean([not topk_sets[x].isdisjoint(set_map[j]) for x in pos_map[i]]))
                    hji = float(np.mean([not topk_sets[x].isdisjoint(set_map[i]) for x in pos_map[j]]))
                    if (Ms_pen[i, j] >= 0.70 and max(hij, hji) >= 0.50) or (Ms_pen[i, j] >= 0.75 and min(hij, hji) >= 0.25):
                        adj[i, j] = adj[j, i] = 1
        n_comp, comp = connected_components(adj, directed=False)
        if n_comp == len(vc):
            break
        o2n = {vc[i]: int(comp[i]) for i in range(len(vc))}
        out = np.array([o2n.get(int(c), -1) for c in out], dtype=np.int32)

    vc = sorted([c for c, n in collections.Counter(out).items() if c >= 0 and n >= 3])
    M, mf0 = _stats(out, vc)
    assign_thr = max(t_med, 0.42)
    recovered_outliers = 0
    for i in range(len(out)):
        if out[i] == -1:
            sims = (M @ X[i]) - pitch_penalty_vec(float(f0_sp[i]), mf0, slack_oct=0.45, weight=0.50)
            bi = int(np.argmax(sims))
            if sims[bi] >= assign_thr:
                out[i] = vc[bi]
                recovered_outliers += 1

    sp_counts = collections.Counter(out)
    ordered_cids = [c for c, n in sp_counts.most_common() if c >= 0 and n >= 3]
    cid_to_avs = {cid: f"AVS_{rank:03d}" for rank, cid in enumerate(ordered_cids, 1)}
    avs_ids = [cid_to_avs[c] for c in ordered_cids]

    C_w = np.stack([X[out == c].mean(axis=0) for c in ordered_cids])
    C_w /= np.maximum(np.linalg.norm(C_w, axis=1, keepdims=True), 1e-8)
    C_raw = np.stack([emb_raw[sp_idx][out == c].mean(axis=0) for c in ordered_cids])
    C_raw /= np.maximum(np.linalg.norm(C_raw, axis=1, keepdims=True), 1e-8)
    C_f0 = np.array(
        [float(np.median(f0_sp[(out == c) & (f0_sp > 0)])) if np.any((out == c) & (f0_sp > 0)) else 0.0 for c in ordered_cids],
        dtype=np.float32,
    )

    sp_global_to_cid = {int(sp_idx[i]): int(out[i]) for i in range(len(sp_idx))}
    all_sims_w = Ew @ C_w.T
    all_sims_raw = emb_raw @ C_raw.T
    clip_assignments = []
    for g_idx, r in enumerate(recs):
        row_w = all_sims_w[g_idx].copy()
        pen = pitch_penalty_vec(float(r["f0_guard_hz"]), C_f0, slack_oct=0.45, weight=0.35)
        pen_scores = row_w - pen
        best_rank = int(np.argmax(pen_scores))
        nearest_avs = avs_ids[best_rank]
        nearest_sim_w = float(row_w[best_rank])
        nearest_sim_pen = float(pen_scores[best_rank])
        nearest_sim_raw = float(all_sims_raw[g_idx, best_rank])

        if g_idx in sp_global_to_cid and sp_global_to_cid[g_idx] in cid_to_avs:
            assigned_avs = cid_to_avs[sp_global_to_cid[g_idx]]
            own_idx = avs_ids.index(assigned_avs)
            own_sim_w = float(all_sims_w[g_idx, own_idx])
            own_sim_raw = float(all_sims_raw[g_idx, own_idx])
            conf = "high_confidence" if own_sim_w >= t_high else ("medium_confidence" if own_sim_w >= t_med else "cluster_member")
            clip_assignments.append({
                "avs_cluster": assigned_avs,
                "nearest_avs_id": assigned_avs,
                "nearest_avs_sim_w": round(own_sim_w, 4),
                "nearest_avs_sim_raw": round(own_sim_raw, 4),
                "avs_confidence": conf,
            })
        else:
            if nearest_sim_pen >= t_high:
                assigned = nearest_avs
                conf = "high_confidence"
            elif nearest_sim_pen >= t_med:
                assigned = nearest_avs
                conf = "medium_confidence"
            else:
                assigned = "UNASSIGNED"
                conf = "unassigned_outlier" if r["utterance_type"] == "speech" else "unassigned_nonverbal_or_short"
            clip_assignments.append({
                "avs_cluster": assigned,
                "nearest_avs_id": nearest_avs,
                "nearest_avs_sim_w": round(nearest_sim_w, 4),
                "nearest_avs_sim_raw": round(nearest_sim_raw, 4),
                "avs_confidence": conf,
            })

    clusters_summary = []
    for k_idx, avs in enumerate(avs_ids):
        cid = ordered_cids[k_idx]
        core_global = [int(sp_idx[i]) for i in np.where(out == cid)[0]]
        all_member_global = [i for i, ca in enumerate(clip_assignments) if ca["avs_cluster"] == avs]
        f0g_vals = [recs[i]["f0_guard_hz"] for i in core_global if recs[i]["f0_guard_hz"] > 0]
        f0r_vals = [recs[i]["f0_med_hz"] for i in core_global if recs[i]["f0_med_hz"] > 0]
        f0_m = float(np.median(f0g_vals)) if f0g_vals else 0.0
        f0_p25 = float(np.percentile(f0g_vals, 25)) if f0g_vals else 0.0
        f0_p75 = float(np.percentile(f0g_vals, 75)) if f0g_vals else 0.0
        f0_raw_m = float(np.median(f0r_vals)) if f0r_vals else 0.0
        low_m = float(np.median([recs[i]["low_db"] for i in core_global]))
        mid_m = float(np.median([recs[i]["mid_db"] for i in core_global]))
        ch_ct = collections.Counter(recs[i]["channel_type"] for i in all_member_global)
        dom_ch = ch_ct.most_common(1)[0][0]
        utt_ct = collections.Counter(recs[i]["utterance_type"] for i in all_member_global)

        scored_core = sorted(
            [(float(Ew[i] @ C_w[k_idx]), i) for i in core_global if (recs[i]["text"] or "").strip()],
            reverse=True,
        )
        samples = []
        seen_txt = set()
        for _, gi in scored_core:
            t_clean = recs[gi]["text"].strip()
            if t_clean.lower() not in seen_txt:
                seen_txt.add(t_clean.lower())
                samples.append({
                    "rel_path": recs[gi]["rel_path"],
                    "speaker_code": recs[gi]["speaker_code"],
                    "text": t_clean,
                })
            if len(samples) >= 4:
                break

        code_ct = collections.Counter(recs[i]["speaker_code"] for i in core_global)
        dom_code, dom_n = code_ct.most_common(1)[0]
        clusters_summary.append({
            "avs_id": avs,
            "speech_count": int(len(core_global)),
            "short_bark_count": int(utt_ct.get("short_bark", 0)),
            "nonverbal_matched_count": int(utt_ct.get("nonverbal_effort", 0)),
            "total_count": int(len(all_member_global)),
            "total_duration_s": round(sum(recs[i]["duration_s"] for i in all_member_global), 2),
            "active_duration_s": round(sum(recs[i]["active_dur_s"] for i in all_member_global), 2),
            "f0_guard_med_hz": round(f0_m, 1),
            "f0_guard_p25_hz": round(f0_p25, 1),
            "f0_guard_p75_hz": round(f0_p75, 1),
            "f0_raw_med_hz": round(f0_raw_m, 1),
            "register_tone": describe_voice(f0_m, f0_p25, f0_p75, low_m, mid_m, dom_ch),
            "channel_breakdown": dict(ch_ct),
            "dominant_code": dom_code,
            "dominant_code_purity": round(dom_n / max(len(core_global), 1), 3),
            "westwood_code_breakdown": dict(code_ct.most_common()),
            "sample_transcripts": samples,
        })

    return {
        "n_clusters": len(avs_ids),
        "recovered_speech_outliers": recovered_outliers,
        "unassigned_speech_outliers": int(sp_counts.get(-1, 0)),
        "avs_ids": avs_ids,
        "centroids_w": C_w,
        "centroids_raw": C_raw,
        "centroids_f0": C_f0,
        "clip_assignments": clip_assignments,
        "clusters_summary": clusters_summary,
    }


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

    # PyTorch 2.8+cu128 cuDNN selects a 10-16GB workspace for WavLM's grouped pos_conv_embed (groups=16, k=128) when bs>1.
    # Disabling cuDNN uses native CUDA Conv1d kernels with ~10x lower VRAM and identical outputs (<2.5e-4 diff).
    torch.backends.cudnn.enabled = False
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
    max_ratio: float = 1.02,
    max_pad_samples: int = 240,
    max_bs: int = 32,
    max_batch_samples: int = 640000,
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
        bs_cap = max(1, min(max_bs, max_batch_samples // max(min_l, 1)))
        while j < n and (j - i) < bs_cap and len(waves[order[j]]) <= max_allowed:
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
        if batches % 100 == 0 and device == "cuda":
            torch.cuda.empty_cache()
        if batches % 100 == 0 or i == n:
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
    emb_full = z["emb_full"].astype(np.float32)
    emb_band = z["emb_band"].astype(np.float32)
    emb = z["emb"].astype(np.float32)
    model_id = str(z["model_id"][0])

    need_guard = any("f0_guard_hz" not in r for r in records)
    need_retag = need_guard or (records and records[0].get("_tag_version") != 3)
    if need_guard:
        cand = [i for i, r in enumerate(records) if r["f0_med_hz"] >= 180.0]
        print(f"Updating f0_guard_hz in cache for {len(cand)} clips (f0 >= 180 Hz)...", flush=True)
        for r in records:
            r["f0_guard_hz"] = r["f0_med_hz"]

        def _guard_one(idx: int) -> tuple[int, float]:
            fp = os.path.join(RENEGADE_ROOT, records[idx]["rel_path"].replace("/", os.sep))
            y, sr = read_wav_mono(fp)
            g = math.gcd(16000, sr)
            y16 = resample_poly(y, 16000 // g, sr // g).astype(np.float32) if sr != 16000 else y
            _, _, _, _, grd = compute_hps_pitch(y16)
            return idx, grd

        with concurrent.futures.ThreadPoolExecutor(max_workers=12) as pool:
            for idx, grd in pool.map(_guard_one, cand):
                records[idx]["f0_guard_hz"] = grd

    if need_retag:
        for r in records:
            r["channel_type"] = classify_channel(
                r["low_db"], r["mid_db"], r["hiss_db"], r["cut_hz"], r["noise_floor_db"]
            )
            r["utterance_type"] = classify_utterance(r["text"], r["active_dur_s"], r["voiced_frames"])
            r["_tag_version"] = 3
        np.savez_compressed(
            EMBEDDINGS_NPZ,
            emb_full=emb_full,
            emb_band=emb_band,
            emb=emb,
            model_id=np.array([model_id]),
            meta_json=np.array([json.dumps(records, ensure_ascii=False)]),
        )
        print(f"Updated cache metadata in {EMBEDDINGS_NPZ}", flush=True)

    return {
        "emb_full": emb_full,
        "emb_band": emb_band,
        "emb": emb,
        "model_id": model_id,
        "records": records,
    }


# --------------------------------------------------------------------------- Analysis C: Code Purity, Shared Actors & Unidentified Resolutions
AI_BARKS_RE = re.compile(r"^\d{6}_[a-z]\.wav$", re.I)
PLOT_LEAK_RE = re.compile(
    r"\b(?:havoc|nick\s+parker|parker|sakura|mobius|ignatio|kane|petrova|logan|sheppard|locke|"
    r"raveshaw|mendoza|sydney|maus|patch|deadeye|gunner|hotwire|carlos|samantha|evans|"
    r"eagle\s*base|a-?10|chinook|black\s*dawn|tib(?:erium)?\s*renegade|nukes?\s*in\s*orbit|"
    r"freighter|submarine|museum|hand\s+of\s+nod|temple\s+of\s+nod)\b",
    re.I,
)


def _norm_cent(X: np.ndarray, idxs: list[int]) -> np.ndarray:
    v = X[idxs].mean(axis=0)
    return (v / np.maximum(np.linalg.norm(v), 1e-8)).astype(np.float32)


def run_code_audit_and_resolution(
    recs: list[dict],
    Ew: np.ndarray,
    emb_raw: np.ndarray,
    old_profiles: dict[str, dict],
    speaker_map: dict[str, str],
    clusters_info: dict,
    chatter_info: dict,
    cal: dict,
) -> dict:
    """Audit Westwood code purity, shared actors across codes/Chatter, and resolve unidentified buckets."""
    from scipy.sparse.csgraph import connected_components

    t_med = float(cal["recommended_thresholds"]["medium_confidence"])
    t_high = float(cal["recommended_thresholds"]["high_confidence"])
    assigns = clusters_info["clip_assignments"]
    avs_ids = clusters_info["avs_ids"]
    C_avs_w = clusters_info["centroids_w"]
    C_avs_raw = clusters_info["centroids_raw"]
    avs_meta = {c["avs_id"]: c for c in clusters_info["clusters_summary"]}

    # Index clips by speaker_code (both full and native != acoustic_match)
    by_code_all: dict[str, list[int]] = collections.defaultdict(list)
    by_code_native_sp: dict[str, list[int]] = collections.defaultdict(list)
    by_code_am: dict[str, list[int]] = collections.defaultdict(list)
    for i, r in enumerate(recs):
        sc = r["speaker_code"]
        by_code_all[sc].append(i)
        if r["match_method"] == "acoustic_match":
            by_code_am[sc].append(i)
        elif r["utterance_type"] == "speech":
            by_code_native_sp[sc].append(i)

    # 1) Full Speaker Code Summary (including old YIN F0 comparison & purity audit)
    code_summaries = []
    code_purity = []
    reliable_targets: dict[str, list[int]] = {}

    for sc in sorted(by_code_all):
        all_idx = by_code_all[sc]
        nat_sp = by_code_native_sp.get(sc, [])
        am_idx = by_code_am.get(sc, [])
        sp_all = [i for i in all_idx if recs[i]["utterance_type"] == "speech"]
        stat_idx = nat_sp if nat_sp else (sp_all if sp_all else all_idx)

        f0g_vals = [recs[i]["f0_guard_hz"] for i in stat_idx if recs[i]["f0_guard_hz"] > 0]
        f0r_vals = [recs[i]["f0_med_hz"] for i in stat_idx if recs[i]["f0_med_hz"] > 0]
        f0g_med = round(float(np.median(f0g_vals)), 1) if f0g_vals else 0.0
        f0g_p25 = round(float(np.percentile(f0g_vals, 25)), 1) if f0g_vals else 0.0
        f0g_p75 = round(float(np.percentile(f0g_vals, 75)), 1) if f0g_vals else 0.0
        f0r_med = round(float(np.median(f0r_vals)), 1) if f0r_vals else 0.0

        old_p = old_profiles.get(sc)
        old_yin = round(float(old_p["f0_median_hz"]), 1) if old_p and old_p.get("f0_median_hz") else None
        octave_note = ""
        if old_yin and f0g_med > 0:
            ratio = old_yin / f0g_med
            if ratio >= 1.55 or ratio <= 0.65:
                octave_note = f"octave_shift ({old_yin:.1f} -> {f0g_med:.1f} Hz, {ratio:.2f}x)"
            elif abs(old_yin - f0g_med) >= 25.0:
                octave_note = f"large_delta ({old_yin:.1f} -> {f0g_med:.1f} Hz)"

        ch_ct = collections.Counter(recs[i]["channel_type"] for i in all_idx)
        utt_ct = collections.Counter(recs[i]["utterance_type"] for i in all_idx)
        avs_ct_nat = collections.Counter(assigns[i]["avs_cluster"] for i in nat_sp)
        avs_ct_all = collections.Counter(assigns[i]["avs_cluster"] for i in sp_all)

        # Purity analysis on native speech clips (>= 3 clips)
        purity_status = "too_few_native_speech"
        purity_ratio = 1.0
        split_details = []
        primary_avs = avs_ct_nat.most_common(1)[0][0] if avs_ct_nat else "UNASSIGNED"
        primary_slice = [i for i in nat_sp if assigns[i]["avs_cluster"] == primary_avs]

        if len(nat_sp) >= 3:
            dom_avs_name, dom_cnt = avs_ct_nat.most_common(1)[0]
            assigned_nat = [i for i in nat_sp if assigns[i]["avs_cluster"] != "UNASSIGNED"]
            purity_ratio = round(dom_cnt / max(len(nat_sp), 1), 3)
            if primary_avs != "UNASSIGNED" and len(primary_slice) >= 2:
                c_prim = _norm_cent(Ew, primary_slice)
                c_prim_f0_vals = [recs[i]["f0_guard_hz"] for i in primary_slice if recs[i]["f0_guard_hz"] > 0]
                c_prim_f0 = float(np.median(c_prim_f0_vals)) if c_prim_f0_vals else 0.0
                for avs_sub, cnt_sub in avs_ct_nat.most_common():
                    if cnt_sub < 3:
                        continue
                    sub_idx = [i for i in nat_sp if assigns[i]["avs_cluster"] == avs_sub]
                    c_sub = _norm_cent(Ew, sub_idx)
                    sub_f0_vals = [recs[i]["f0_guard_hz"] for i in sub_idx if recs[i]["f0_guard_hz"] > 0]
                    sub_f0 = float(np.median(sub_f0_vals)) if sub_f0_vals else 0.0
                    cos_to_prim = float(c_prim @ c_sub) if avs_sub != primary_avs else 1.0
                    split_details.append({
                        "avs_cluster": avs_sub,
                        "count": int(cnt_sub),
                        "fraction": round(cnt_sub / len(nat_sp), 3),
                        "cos_w_to_primary": round(cos_to_prim, 4),
                        "f0_guard_med_hz": round(sub_f0, 1),
                    })
                low_sim_secondary = [
                    d for d in split_details[1:]
                    if d["cos_w_to_primary"] < 0.55 and (d["count"] >= 5 or d["fraction"] >= 0.12)
                ]
                if len(split_details) >= 2 and low_sim_secondary:
                    purity_status = "impure_multi_actor"
                elif len(split_details) >= 2 and purity_ratio < 0.72:
                    purity_status = "split_same_or_similar"
                else:
                    purity_status = "coherent_single_actor"
            else:
                purity_status = "scattered_unassigned"

        # Legacy acoustic_match accuracy check inside this folder
        am_ok = 0
        am_mismatch = 0
        if am_idx and len(primary_slice) >= 2:
            c_prim = _norm_cent(Ew, primary_slice)
            for ai in am_idx:
                if float(Ew[ai] @ c_prim) >= t_med:
                    am_ok += 1
                else:
                    am_mismatch += 1

        bucket = recs[all_idx[0]]["source_bucket"]
        char_name = speaker_map.get(sc, recs[all_idx[0]]["character"])
        entry = {
            "speaker_code": sc,
            "character": char_name,
            "source_bucket": bucket,
            "total_clips": int(len(all_idx)),
            "native_speech_clips": int(len(nat_sp)),
            "legacy_acoustic_match_clips": int(len(am_idx)),
            "utterance_breakdown": dict(utt_ct),
            "channel_breakdown": dict(ch_ct),
            "f0_guard_med_hz": f0g_med,
            "f0_guard_p25_hz": f0g_p25,
            "f0_guard_p75_hz": f0g_p75,
            "f0_raw_hps_med_hz": f0r_med,
            "old_yin_f0_hz": old_yin,
            "octave_or_f0_change": octave_note,
            "primary_avs_native": primary_avs,
            "primary_avs_purity": purity_ratio,
            "purity_status": purity_status,
            "native_avs_splits": split_details,
            "legacy_am_agree": int(am_ok),
            "legacy_am_mismatch": int(am_mismatch),
            "top_avs_all": avs_ct_all.most_common(4),
        }
        code_summaries.append(entry)
        if len(nat_sp) >= 3:
            code_purity.append(entry)

        # Reliable named reference centroid construction (excl generic catchalls & mislabeled NCXS)
        if bucket == "NAMED" and sc not in ("UNLABELED", "DSGN", "00-N", "NCXS"):
            if sc == "GBMG":
                clean_gbmg = [i for i in nat_sp if not recs[i]["original_file"].startswith("m00rado_")]
                if len(clean_gbmg) >= 3:
                    reliable_targets[sc] = clean_gbmg
            elif purity_status in ("coherent_single_actor", "split_same_or_similar") and len(nat_sp) >= 3:
                reliable_targets[sc] = nat_sp
            elif len(primary_slice) >= 4 and primary_avs != "UNASSIGNED":
                reliable_targets[sc] = primary_slice

    # 2) Shared Actors Across Named Codes (and against Chatter VoiceSets)
    named_codes = sorted([
        e["speaker_code"] for e in code_summaries
        if e["source_bucket"] == "NAMED" and e["native_speech_clips"] >= 3
        and e["speaker_code"] not in ("00-N", "NCXS", "NCXP")
    ])
    nc_vec_w = []
    nc_vec_r = []
    nc_f0 = []
    nc_sets = []
    # Also compute clip->clip 10-NN affinity among native speech clips of named_codes
    named_sp_idx = []
    named_sp_owner = {}
    for ci, sc in enumerate(named_codes):
        idxs = reliable_targets.get(sc, by_code_native_sp[sc])
        nc_vec_w.append(_norm_cent(Ew, idxs))
        nc_vec_r.append(_norm_cent(emb_raw, idxs))
        fv = [recs[i]["f0_guard_hz"] for i in idxs if recs[i]["f0_guard_hz"] > 0]
        nc_f0.append(float(np.median(fv)) if fv else 0.0)
        s_set = set(idxs)
        nc_sets.append(s_set)
        for gi in idxs:
            named_sp_idx.append(gi)
            named_sp_owner[gi] = ci

    nc_W = np.stack(nc_vec_w) if nc_vec_w else np.zeros((0, Ew.shape[1]), dtype=np.float32)
    nc_R = np.stack(nc_vec_r) if nc_vec_r else np.zeros((0, emb_raw.shape[1]), dtype=np.float32)

    # Compute 10-NN among all speech clips for named-code cross-affinity
    sp_all_idx = np.array([i for i, r in enumerate(recs) if r["utterance_type"] == "speech"], dtype=np.int32)
    sp_g2l = {int(g): l for l, g in enumerate(sp_all_idx)}
    S_sp = Ew[sp_all_idx] @ Ew[sp_all_idx].T
    np.fill_diagonal(S_sp, -1.0)
    topk_sp = np.argsort(-S_sp, axis=1)[:, :10]

    shared_pairs = []
    adj_codes = np.zeros((len(named_codes), len(named_codes)), dtype=np.int32)
    summary_by_code = {e["speaker_code"]: e for e in code_summaries}

    for i in range(len(named_codes)):
        for j in range(i + 1, len(named_codes)):
            cw = float(nc_W[i] @ nc_W[j])
            cr = float(nc_R[i] @ nc_R[j])
            fa, fb = nc_f0[i], nc_f0[j]
            oct_diff = abs(math.log2(fa / fb)) if (fa > 0 and fb > 0) else 0.0
            if cw >= 0.62 and oct_diff <= 0.45:
                loc_a = [sp_g2l[g] for g in nc_sets[i] if g in sp_g2l]
                loc_b = [sp_g2l[g] for g in nc_sets[j] if g in sp_g2l]
                set_la, set_lb = set(loc_a), set(loc_b)
                hab = float(np.mean([any(nb in set_lb for nb in topk_sp[x]) for x in loc_a])) if loc_a else 0.0
                hba = float(np.mean([any(nb in set_la for nb in topk_sp[x]) for x in loc_b])) if loc_b else 0.0
                nn_max = max(hab, hba)
                nn_min = min(hab, hba)
                same_avs = (
                    summary_by_code[named_codes[i]]["primary_avs_native"]
                    == summary_by_code[named_codes[j]]["primary_avs_native"]
                    and summary_by_code[named_codes[i]]["primary_avs_native"] != "UNASSIGNED"
                )
                is_strong = (cw >= 0.72 and nn_max >= 0.25 and oct_diff <= 0.40) or (cw >= 0.80 and oct_diff <= 0.40) or same_avs
                if is_strong or cw >= 0.68:
                    if is_strong:
                        adj_codes[i, j] = adj_codes[j, i] = 1
                    shared_pairs.append({
                        "code_a": named_codes[i],
                        "char_a": summary_by_code[named_codes[i]]["character"],
                        "code_b": named_codes[j],
                        "char_b": summary_by_code[named_codes[j]]["character"],
                        "centroid_cos_w": round(cw, 4),
                        "centroid_cos_raw": round(cr, 4),
                        "f0_a_hz": round(fa, 1),
                        "f0_b_hz": round(fb, 1),
                        "f0_oct_diff": round(oct_diff, 3),
                        "nn_affinity_max": round(nn_max, 3),
                        "nn_affinity_min": round(nn_min, 3),
                        "shared_primary_avs": bool(same_avs),
                        "primary_avs_a": summary_by_code[named_codes[i]]["primary_avs_native"],
                        "primary_avs_b": summary_by_code[named_codes[j]]["primary_avs_native"],
                        "strong_shared_actor": bool(is_strong),
                    })
    shared_pairs.sort(key=lambda d: (-int(d["strong_shared_actor"]), -d["centroid_cos_w"]))

    n_grp, grp_lbls = connected_components(adj_codes, directed=False)
    shared_groups = []
    for gid in range(n_grp):
        members = [named_codes[i] for i in range(len(named_codes)) if grp_lbls[i] == gid]
        if len(members) >= 2:
            f0s = [summary_by_code[m]["f0_guard_med_hz"] for m in members if summary_by_code[m]["f0_guard_med_hz"] > 0]
            shared_groups.append({
                "group_id": f"ACTOR_GRP_{len(shared_groups) + 1:02d}",
                "codes": members,
                "characters": [summary_by_code[m]["character"] for m in members],
                "f0_range_hz": [round(min(f0s), 1), round(max(f0s), 1)] if f0s else [0.0, 0.0],
                "total_native_speech_clips": sum(summary_by_code[m]["native_speech_clips"] for m in members),
            })

    # 3) Build CHATTER.INI VoiceSet centroids
    vs_clips: dict[str, list[int]] = collections.defaultdict(list)
    for i, sets_i in enumerate(chatter_info["clip_sets"]):
        if recs[i]["utterance_type"] == "speech":
            for vs in sets_i:
                vs_clips[vs].append(i)
    vs_names = sorted([vs for vs, idxs in vs_clips.items() if len(idxs) >= 2])
    vs_W = np.stack([_norm_cent(Ew, vs_clips[vs]) for vs in vs_names]) if vs_names else np.zeros((0, Ew.shape[1]), dtype=np.float32)
    vs_F0 = np.array([
        float(np.median([recs[i]["f0_guard_hz"] for i in vs_clips[vs] if recs[i]["f0_guard_hz"] > 0]))
        if any(recs[i]["f0_guard_hz"] > 0 for i in vs_clips[vs]) else 0.0
        for vs in vs_names
    ], dtype=np.float32)

    # Also build Reliable Named Target matrix for unidentified clip matching
    rt_codes = sorted(reliable_targets)
    rt_W = np.stack([_norm_cent(Ew, reliable_targets[c]) for c in rt_codes])
    rt_R = np.stack([_norm_cent(emb_raw, reliable_targets[c]) for c in rt_codes])
    rt_F0 = np.array([
        float(np.median([recs[i]["f0_guard_hz"] for i in reliable_targets[c] if recs[i]["f0_guard_hz"] > 0]))
        if any(recs[i]["f0_guard_hz"] > 0 for i in reliable_targets[c]) else 0.0
        for c in rt_codes
    ], dtype=np.float32)

    # 4) Resolve Unidentified / Mission / Bark / Legacy-AM Clips
    unresolved_rows = []
    bucket_res_counts = collections.defaultdict(collections.Counter)
    recoverable_examples = []
    recoverable_count = 0
    already_in_chatter_unres = 0

    for i, r in enumerate(recs):
        b = r["source_bucket"]
        is_legacy_am = (r["match_method"] == "acoustic_match")
        if b not in ("MX0", "DSGN", "UNLABELED", "sfx_voice_barks") and not is_legacy_am:
            continue

        if is_legacy_am and AI_BARKS_RE.match(r["original_file"]):
            scope = "AI_BARKS_legacy_match"
        elif is_legacy_am:
            scope = "UNLABELED_legacy_match"
        else:
            scope = b

        a_info = assigns[i]
        nearest_avs = a_info["nearest_avs_id"]
        avs_sim_w = float(a_info["nearest_avs_sim_w"])
        avs_sim_raw = float(a_info["nearest_avs_sim_raw"])
        avs_info = avs_meta[nearest_avs]
        avs_dom_code = avs_info["dominant_code"]
        avs_dom_pur = float(avs_info["dominant_code_purity"])
        avs_top_codes = ", ".join(f"{k}:{v}" for k, v in list(avs_info["westwood_code_breakdown"].items())[:3])

        # Nearest reliable named code
        sims_rt = (rt_W @ Ew[i]) - pitch_penalty_vec(float(r["f0_guard_hz"]), rt_F0, slack_oct=0.45, weight=0.35)
        order_rt = np.argsort(-sims_rt)
        n_idx = int(order_rt[0])
        r_idx = int(order_rt[1]) if len(order_rt) > 1 else n_idx
        nearest_code = rt_codes[n_idx]
        nearest_code_sim_w = float(rt_W[n_idx] @ Ew[i])
        nearest_code_sim_pen = float(sims_rt[n_idx])
        nearest_code_sim_raw = float(rt_R[n_idx] @ emb_raw[i])
        runner_code = rt_codes[r_idx]
        runner_sim_w = float(rt_W[r_idx] @ Ew[i])

        # Nearest CHATTER.INI VoiceSet
        if len(vs_names):
            sims_vs = (vs_W @ Ew[i]) - pitch_penalty_vec(float(r["f0_guard_hz"]), vs_F0, slack_oct=0.45, weight=0.35)
            vs_bi = int(np.argmax(sims_vs))
            nearest_vs = vs_names[vs_bi]
            nearest_vs_sim_w = float(vs_W[vs_bi] @ Ew[i])
        else:
            nearest_vs = ""
            nearest_vs_sim_w = 0.0

        # Resolution decision logic
        best_match_sim = max(nearest_code_sim_pen, avs_sim_w if (avs_dom_pur >= 0.40 and avs_dom_code not in ("UNLABELED", "DSGN")) else 0.0)
        untranscribed_note = ""
        if r["utterance_type"] != "speech":
            status = "nonverbal_or_short"
            if not (r["text"] or "").strip() and r["active_dur_s"] >= 0.50 and r["voiced_frames"] >= 5 and max(nearest_code_sim_pen, avs_sim_w) >= t_med:
                untranscribed_note = "untranscribed_high_sim_speech_candidate"
        elif best_match_sim >= t_high:
            status = "high_confidence"
        elif best_match_sim >= t_med:
            status = "medium_confidence"
        elif a_info["avs_cluster"] != "UNASSIGNED" and (avs_dom_code.startswith("MX0_") or avs_dom_pur < 0.35 or avs_dom_code in ("DSGN", "UNLABELED")):
            status = "distinct_new_voice"
        elif a_info["avs_cluster"] != "UNASSIGNED" and avs_sim_w >= t_med:
            status = "medium_confidence"
        else:
            status = "low_confidence_outlier"

        in_chatter = bool(chatter_info["clip_sets"][i])
        txt_clean = (r["text"] or "").strip()
        plot_clean = bool(txt_clean) and not PLOT_LEAK_RE.search(txt_clean)
        dur_ok = 0.35 <= r["duration_s"] <= 3.80
        usable_chatter = (
            r["utterance_type"] == "speech"
            and not in_chatter
            and plot_clean
            and dur_ok
            and status in ("high_confidence", "medium_confidence", "distinct_new_voice")
        )
        if in_chatter:
            already_in_chatter_unres += 1
        if usable_chatter:
            recoverable_count += 1
            if max(nearest_code_sim_w, avs_sim_w) >= t_med:
                recoverable_examples.append({
                    "scope": scope,
                    "original_file": r["original_file"],
                    "old_speaker_code": r["speaker_code"],
                    "text": txt_clean,
                    "nearest_avs": nearest_avs,
                    "avs_sim_w": round(avs_sim_w, 3),
                    "nearest_code": nearest_code,
                    "nearest_code_sim_w": round(nearest_code_sim_w, 3),
                    "nearest_chatter_set": nearest_vs,
                    "status": status,
                })

        bucket_res_counts[scope][status] += 1
        unresolved_rows.append({
            "index": r["index"],
            "rel_path": r["rel_path"],
            "original_file": r["original_file"],
            "resolution_scope": scope,
            "old_speaker_code": r["speaker_code"],
            "match_method": r["match_method"],
            "utterance_type": r["utterance_type"],
            "channel_type": r["channel_type"],
            "duration_s": r["duration_s"],
            "f0_guard_hz": r["f0_guard_hz"],
            "resolution_status": status,
            "note": untranscribed_note,
            "assigned_avs": a_info["avs_cluster"],
            "nearest_avs_id": nearest_avs,
            "nearest_avs_sim_w": round(avs_sim_w, 4),
            "nearest_avs_sim_raw": round(avs_sim_raw, 4),
            "avs_top_codes": avs_top_codes,
            "nearest_named_code": nearest_code,
            "nearest_named_sim_w": round(nearest_code_sim_w, 4),
            "nearest_named_sim_raw": round(nearest_code_sim_raw, 4),
            "runner_up_code": runner_code,
            "runner_up_sim_w": round(runner_sim_w, 4),
            "nearest_chatter_set": nearest_vs,
            "nearest_chatter_sim_w": round(nearest_vs_sim_w, 4),
            "already_in_chatter": in_chatter,
            "chatter_plot_clean": plot_clean,
            "usable_new_chatter_candidate": usable_chatter,
            "text": txt_clean,
        })

    # Select balanced top recoverable examples across scopes
    recoverable_examples.sort(key=lambda d: -max(d["nearest_code_sim_w"], d["avs_sim_w"]))
    balanced_ex = []
    scope_seen = collections.Counter()
    for ex in recoverable_examples:
        if scope_seen[ex["scope"]] < 8:
            balanced_ex.append(ex)
            scope_seen[ex["scope"]] += 1
        if len(balanced_ex) >= 28:
            break
    recoverable_examples = balanced_ex

    # Summarize legacy acoustic_match agreement per original bucket/type
    am_rows = [u for u in unresolved_rows if u["resolution_scope"] in ("AI_BARKS_legacy_match", "UNLABELED_legacy_match")]
    am_summary = {
        "total_legacy_acoustic_match": len(am_rows),
        "ai_barks_numeric_count": sum(1 for u in am_rows if u["resolution_scope"] == "AI_BARKS_legacy_match"),
        "other_unlabeled_count": sum(1 for u in am_rows if u["resolution_scope"] == "UNLABELED_legacy_match"),
        "ai_barks_status": dict(bucket_res_counts["AI_BARKS_legacy_match"]),
        "other_legacy_status": dict(bucket_res_counts["UNLABELED_legacy_match"]),
        "changed_code_vs_legacy_speech": sum(
            1 for u in am_rows if u["utterance_type"] == "speech" and u["nearest_named_code"] != u["old_speaker_code"]
        ),
        "same_code_vs_legacy_speech": sum(
            1 for u in am_rows if u["utterance_type"] == "speech" and u["nearest_named_code"] == u["old_speaker_code"]
        ),
    }

    return {
        "code_summaries": code_summaries,
        "code_purity": code_purity,
        "shared_actor_pairs": shared_pairs,
        "shared_actor_groups": shared_groups,
        "unresolved_rows": unresolved_rows,
        "bucket_res_counts": {k: dict(v) for k, v in bucket_res_counts.items()},
        "legacy_acoustic_match_audit": am_summary,
        "recoverable_chatter_count": recoverable_count,
        "already_in_chatter_unresolved": already_in_chatter_unres,
        "recoverable_examples": recoverable_examples,
        "rt_codes": rt_codes,
        "rt_W": rt_W,
        "rt_F0": rt_F0,
        "vs_names": vs_names,
        "vs_W": vs_W,
        "vs_F0": vs_F0,
    }


# --------------------------------------------------------------------------- Output Writers
def write_outputs(
    recs: list[dict],
    Ew: np.ndarray,
    emb_raw: np.ndarray,
    whiten_meta: dict,
    cal: dict,
    clusters_info: dict,
    audit_info: dict,
    chatter_info: dict,
    model_id: str,
):
    os.makedirs(OUT_DIR, exist_ok=True)
    assigns = clusters_info["clip_assignments"]
    rt_codes = audit_info["rt_codes"]
    rt_W = audit_info["rt_W"]
    rt_F0 = audit_info["rt_F0"]
    vs_names = audit_info["vs_names"]
    vs_W = audit_info["vs_W"]
    vs_F0 = audit_info["vs_F0"]
    t_med = float(cal["recommended_thresholds"]["medium_confidence"])
    t_high = float(cal["recommended_thresholds"]["high_confidence"])

    # 1. voice_clusters.json
    clusters_payload = {
        "generated_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "model_id": model_id,
        "pca_whitening": whiten_meta,
        "calibration_summary": cal,
        "clustering_summary": {
            "total_clips": len(recs),
            "speech_clips": sum(1 for r in recs if r["utterance_type"] == "speech"),
            "short_bark_clips": sum(1 for r in recs if r["utterance_type"] == "short_bark"),
            "nonverbal_effort_clips": sum(1 for r in recs if r["utterance_type"] == "nonverbal_effort"),
            "n_avs_clusters": clusters_info["n_clusters"],
            "recovered_speech_outliers": clusters_info["recovered_speech_outliers"],
            "unassigned_speech_outliers": clusters_info["unassigned_speech_outliers"],
            "high_conf_threshold_w": t_high,
            "medium_conf_threshold_w": t_med,
        },
        "clusters": clusters_info["clusters_summary"],
    }
    with open(CLUSTERS_JSON, "w", encoding="utf-8") as f:
        json.dump(clusters_payload, f, indent=2, ensure_ascii=False)

    # 2. code_purity_and_shared_actors.json
    purity_payload = {
        "generated_at": datetime.datetime.now(datetime.timezone.utc).isoformat(),
        "calibration_thresholds": cal["recommended_thresholds"],
        "shared_actor_groups": audit_info["shared_actor_groups"],
        "shared_actor_pairs": audit_info["shared_actor_pairs"],
        "impure_multi_actor_codes": [e for e in audit_info["code_purity"] if e["purity_status"] == "impure_multi_actor"],
        "split_same_or_similar_codes": [e for e in audit_info["code_purity"] if e["purity_status"] == "split_same_or_similar"],
        "legacy_acoustic_match_audit": audit_info["legacy_acoustic_match_audit"],
        "resolution_bucket_summary": audit_info["bucket_res_counts"],
        "recoverable_chatter_count": audit_info["recoverable_chatter_count"],
        "already_in_chatter_unresolved": audit_info["already_in_chatter_unresolved"],
        "westwood_code_acoustic_table": audit_info["code_summaries"],
    }
    with open(PURITY_JSON, "w", encoding="utf-8") as f:
        json.dump(purity_payload, f, indent=2, ensure_ascii=False)

    # 3. clip_acoustic_profiles.csv (all 9,169 clips, compute nearest named code & chatter set per clip)
    clip_fieldnames = [
        "index", "rel_path", "original_file", "speaker_code", "character", "source_bucket",
        "match_method", "matched_speaker_code", "transcript_source", "utterance_type", "channel_type",
        "sample_rate", "duration_s", "active_dur_s", "active_rms_db", "noise_floor_db",
        "f0_med_hz", "f0_guard_hz", "f0_p25_hz", "f0_p75_hz", "voiced_frames",
        "low_db", "mid_db", "hiss_db", "cut_hz",
        "avs_cluster", "nearest_avs_id", "nearest_avs_sim_w", "nearest_avs_sim_raw", "avs_confidence",
        "nearest_named_code", "nearest_named_sim_w", "nearest_chatter_set", "nearest_chatter_sim_w",
        "in_chatter", "chatter_sets", "text",
    ]
    unres_by_idx = {u["index"]: u for u in audit_info["unresolved_rows"]}
    all_rt_sims = Ew @ rt_W.T
    all_vs_sims = Ew @ vs_W.T if len(vs_names) else None

    html_rows = []
    with open(CLIPS_CSV, "w", encoding="utf-8", newline="") as f:
        w = csv.DictWriter(f, fieldnames=clip_fieldnames)
        w.writeheader()
        for gi, r in enumerate(recs):
            ca = assigns[gi]
            pen_rt = pitch_penalty_vec(float(r["f0_guard_hz"]), rt_F0, slack_oct=0.45, weight=0.35)
            bi_rt = int(np.argmax(all_rt_sims[gi] - pen_rt))
            n_code = rt_codes[bi_rt]
            n_sim_w = round(float(all_rt_sims[gi, bi_rt]), 4)

            if all_vs_sims is not None and len(vs_names):
                pen_vs = pitch_penalty_vec(float(r["f0_guard_hz"]), vs_F0, slack_oct=0.45, weight=0.35)
                bi_vs = int(np.argmax(all_vs_sims[gi] - pen_vs))
                n_vs = vs_names[bi_vs]
                n_vs_sim = round(float(all_vs_sims[gi, bi_vs]), 4)
            else:
                n_vs, n_vs_sim = "", 0.0

            csets = chatter_info["clip_sets"][gi]
            row = {
                "index": r["index"],
                "rel_path": r["rel_path"],
                "original_file": r["original_file"],
                "speaker_code": r["speaker_code"],
                "character": r["character"],
                "source_bucket": r["source_bucket"],
                "match_method": r["match_method"],
                "matched_speaker_code": r["matched_speaker_code"],
                "transcript_source": r["transcript_source"],
                "utterance_type": r["utterance_type"],
                "channel_type": r["channel_type"],
                "sample_rate": r["sample_rate"],
                "duration_s": r["duration_s"],
                "active_dur_s": r["active_dur_s"],
                "active_rms_db": r["active_rms_db"],
                "noise_floor_db": r["noise_floor_db"],
                "f0_med_hz": r["f0_med_hz"],
                "f0_guard_hz": r["f0_guard_hz"],
                "f0_p25_hz": r["f0_p25_hz"],
                "f0_p75_hz": r["f0_p75_hz"],
                "voiced_frames": r["voiced_frames"],
                "low_db": r["low_db"],
                "mid_db": r["mid_db"],
                "hiss_db": r["hiss_db"],
                "cut_hz": r["cut_hz"],
                "avs_cluster": ca["avs_cluster"],
                "nearest_avs_id": ca["nearest_avs_id"],
                "nearest_avs_sim_w": ca["nearest_avs_sim_w"],
                "nearest_avs_sim_raw": ca["nearest_avs_sim_raw"],
                "avs_confidence": ca["avs_confidence"],
                "nearest_named_code": n_code,
                "nearest_named_sim_w": n_sim_w,
                "nearest_chatter_set": n_vs,
                "nearest_chatter_sim_w": n_vs_sim,
                "in_chatter": bool(csets),
                "chatter_sets": ";".join(csets),
                "text": (r["text"] or "").strip(),
            }
            w.writerow(row)

            u_row = unres_by_idx.get(r["index"])
            scope = u_row["resolution_scope"] if u_row else r["source_bucket"]
            res_st = u_row["resolution_status"] if u_row else ca["avs_confidence"]
            html_rows.append([
                r["rel_path"],
                r["speaker_code"],
                scope,
                ca["avs_cluster"],
                ca["nearest_avs_id"],
                round(ca["nearest_avs_sim_w"], 3),
                n_code,
                round(n_sim_w, 3),
                n_vs,
                res_st,
                r["channel_type"],
                r["utterance_type"],
                round(float(r["f0_guard_hz"]), 1),
                round(float(r["duration_s"]), 2),
                (r["text"] or "").strip(),
                1 if csets else 0,
            ])

    # 4. unidentified_resolutions.csv
    unres_rows = audit_info["unresolved_rows"]
    if unres_rows:
        with open(UNRES_CSV, "w", encoding="utf-8", newline="") as f:
            w = csv.DictWriter(f, fieldnames=list(unres_rows[0].keys()))
            w.writeheader()
            w.writerows(unres_rows)

    # 5. CHARACTERS_ACOUSTIC.md
    write_markdown_report(recs, cal, clusters_info, audit_info, chatter_info)

    # 6. audition_acoustic.html
    write_audition_html(html_rows, clusters_info, audit_info, cal)


def write_markdown_report(
    recs: list[dict],
    cal: dict,
    clusters_info: dict,
    audit_info: dict,
    chatter_info: dict,
):
    utt_ct = collections.Counter(r["utterance_type"] for r in recs)
    ch_ct = collections.Counter(r["channel_type"] for r in recs)
    w6 = cal["whitened_pure6"]
    w8 = cal["whitened_all8"]
    r6 = cal["raw_pure6"]
    r8 = cal["raw_all8"]
    rec_thr = cal["recommended_thresholds"]

    lines = []
    a = lines.append
    a("# C&C Renegade — Filename-Independent Acoustic Voice Profile Report")
    a("")
    a(f"- **Corpus:** {len(recs):,} audio clips (`9,145` from `transcripts.json` + `24` from `sfx/voice_barks`)")
    a(f"- **Embedding Model:** `{PRIMARY_MODEL}` (`emb_full` 16 kHz RMS-norm + `emb_band` 350-3200 Hz equalized, `emb = L2_norm(0.60*emb_band + 0.40*emb_full)`), unsupervised PCA-whitened (`k=256, reg=0.02` fit strictly on `speech` clips)")
    a(f"- **Utterance Categories:** `speech`: **{utt_ct['speech']:,}** | `short_bark`: **{utt_ct['short_bark']:,}** | `nonverbal_effort`: **{utt_ct['nonverbal_effort']:,}**")
    a(f"- **Channel Breakdown:** `radio_static`: **{ch_ct['radio_static']:,}** | `narrow_megaphone`: **{ch_ct['narrow_megaphone']:,}** | `clean_studio`: **{ch_ct['clean_studio']:,}** | `light_filtered`: **{ch_ct['light_filtered']:,}**")
    a(f"- **Blind `AVS_*` Speaker Clusters (`>=3` speech clips):** **{clusters_info['n_clusters']}** clusters (`{clusters_info['unassigned_speech_outliers']}` unassigned speech outliers after recovering `{clusters_info['recovered_speech_outliers']}` outliers above threshold)")
    a(f"- **Calibrated Whitened Clip-vs-Centroid Thresholds (`Pure6`):** `high_confidence >= {rec_thr['high_confidence']:.3f}` (~98% prec, {w6['clip_vs_centroid']['prec_98']['tpr']*100:.1f}% TPR, {w6['clip_vs_centroid']['prec_98']['fpr']*100:.2f}% FPR) | `medium_confidence >= {rec_thr['medium_confidence']:.3f}` (~95% prec, {w6['clip_vs_centroid']['prec_95']['tpr']*100:.1f}% TPR) | EER = **{w6['clip_vs_centroid']['eer']*100:.2f}%** at `{rec_thr['eer_threshold']:.3f}`")
    a(f"- **Existing TS `CHATTER.INI` Coverage:** `{chatter_info['n_mapped_clips']:,}` Renegade clips already mapped across `{len(chatter_info['ini_voice_sets'])}` VoiceSets; **{audit_info['recoverable_chatter_count']:,}** newly recoverable plot-clean speech lines identified in unresolved/mission buckets.")
    a("")

    a("## 1. Empirical Calibration Benchmark (`Analysis A`)")
    a("")
    a("Evaluated post-hoc across both all 8 requested `CALIBRATION_CODES` and the **Verified 6 Pure Actors** (`GBMG` excl. 30 `m00rado_` radio files, `GCIM`, `GCLS`, `NCXK`, `GCBB`, `EVAG`; `1,503` clips, excluding `acoustic_match`).")
    a("")
    a("| Space & Benchmark | Clips | Pairwise Intra / Inter | Pairwise AUC | Pairwise EER | Centroid Intra / Inter | Centroid AUC | Centroid EER | High Thr (98% Prec) | Med Thr (95% Prec) |")
    a("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for lbl, b in [
        ("Whitened (`k=256, r=0.02`) Pure-6", w6),
        ("Whitened (`k=256, r=0.02`) All-8", w8),
        ("Raw `emb` Pure-6", r6),
        ("Raw `emb` All-8", r8),
    ]:
        pw, cv = b["pairwise"], b["clip_vs_centroid"]
        a(
            f"| {lbl} | {b['n_clips']} | {pw['intra_mean']:.3f} / {pw['inter_mean']:.3f} | "
            f"**{pw['roc_auc']:.4f}** | {pw['eer']*100:.2f}% (`{pw['eer_threshold']:.3f}`) | "
            f"{cv['intra_mean']:.3f} / {cv['inter_mean']:.3f} | **{cv['roc_auc']:.4f}** | "
            f"**{cv['eer']*100:.2f}%** (`{cv['eer_threshold']:.3f}`) | "
            f"`{cv['prec_98']['threshold']:.3f}` ({cv['prec_98']['tpr']*100:.1f}% TPR) | "
            f"`{cv['prec_95']['threshold']:.3f}` ({cv['prec_95']['tpr']*100:.1f}% TPR) |"
        )
    a("")
    a("**Impure Calibration Folder Discoveries (Explaining All-8 vs Pure-6):**")
    for note in cal["impure_calibration_notes"]:
        a(f"- {note}")
    a("")
    a("**Cross-Channel Resilience (`clean_studio` vs `radio_static` + `narrow_megaphone`, Same Actor, Whitened Space):**")
    a("")
    a("| Actor | Clean Studio Clips | Radio / Megaphone Clips | Clean-vs-Radio Centroid Cos | Radio Clip -> Clean Centroid Median |")
    a("|---|---:|---:|---:|---:|")
    for ck, cc in sorted(w6["cross_channel"].items()):
        a(f"| `{ck}` | {cc['clean_count']} | {cc['radio_meg_count']} | **{cc['centroid_cos']:.4f}** | `{cc['radio_to_clean_clip_median']:.4f}` |")
    a("")

    a("## 2. Blind Unsupervised Voice Clusters (`AVS_*`, Top 40 by Speech Count)")
    a("")
    a("| Cluster | Speech | Barks+NV | Total | Dur (s) | F0 Guard (P25-P75 Hz) | Raw HPS F0 | Acoustic Profile & Register | Top Post-Hoc Westwood Codes |")
    a("|---|---:|---:|---:|---:|---:|---:|---|---|")
    for c in clusters_info["clusters_summary"][:40]:
        codes_str = ", ".join(f"`{k}` ({v})" for k, v in list(c["westwood_code_breakdown"].items())[:4])
        a(
            f"| **{c['avs_id']}** | {c['speech_count']} | {c['short_bark_count']+c['nonverbal_matched_count']} | {c['total_count']} | "
            f"{c['total_duration_s']:.0f}s | **{c['f0_guard_med_hz']:.1f}** ({c['f0_guard_p25_hz']:.0f}-{c['f0_guard_p75_hz']:.0f}) | "
            f"{c['f0_raw_med_hz']:.1f} | {c['register_tone']} | {codes_str} |"
        )
    a("")

    a("## 3. Notable Octave-Error & YIN vs HPS Pitch Corrections")
    a("")
    a("5-harmonic HPS (`f0_raw_hps_med_hz`) eliminates YIN subharmonic/double jumps on deep/mutant/female studio voices, while our odd-harmonic high-pass guard (`f0_guard_med_hz`) prevents `2x` fundamental doubling on 600 Hz high-passed radio chatter (`low_db < -15 dB`).")
    a("")
    a("| Code | Character | Native Speech | Old YIN F0 (Hz) | Raw HPS F0 (Hz) | Guarded HPS F0 (Hz) | Change Summary |")
    a("|---|---|---:|---:|---:|---:|---|")
    shifted = [e for e in audit_info["code_summaries"] if e["octave_or_f0_change"]]
    shifted.sort(key=lambda e: -e["native_speech_clips"])
    for e in shifted[:35]:
        a(
            f"| `{e['speaker_code']}` | {e['character']} | {e['native_speech_clips']} | "
            f"{e['old_yin_f0_hz']:.1f} | {e['f0_raw_hps_med_hz']:.1f} | **{e['f0_guard_med_hz']:.1f}** | {e['octave_or_f0_change']} |"
        )
    a("")

    a("## 4. Full Westwood Code Acoustic Profiles & Purity Audit")
    a("")
    a("| Code | Character | Bucket | Total (Nat / AM) | Guard F0 (Hz) | Primary `AVS` (Purity) | Status |")
    a("|---|---|---|---:|---:|---|---|")
    for e in sorted(audit_info["code_summaries"], key=lambda x: -x["total_clips"]):
        nat_am = f"{e['total_clips']} ({e['native_speech_clips']} / {e['legacy_acoustic_match_clips']})"
        a(
            f"| `{e['speaker_code']}` | {e['character']} | {e['source_bucket']} | {nat_am} | "
            f"{e['f0_guard_med_hz']:.1f} | `{e['primary_avs_native']}` ({e['primary_avs_purity']*100:.0f}%) | {e['purity_status']} |"
        )
    a("")

    a("## 5. Impure / Multi-Actor Codes (`code_purity_and_shared_actors.json`)")
    a("")
    impure = [e for e in audit_info["code_purity"] if e["purity_status"] == "impure_multi_actor"]
    a(f"Identified **{len(impure)}** Westwood folder codes whose native (`!= acoustic_match`) `speech` clips split into `>=2` distinct acoustic sub-clusters (`secondary >=5 clips or >=12%` with `cos_w < 0.55` to primary):")
    a("")
    for e in sorted(impure, key=lambda x: x["primary_avs_purity"]):
        splits = "; ".join(
            f"`{d['avs_cluster']}` n={d['count']} ({d['fraction']*100:.0f}%, f0={d['f0_guard_med_hz']}Hz, cos={d['cos_w_to_primary']:.2f})"
            for d in e["native_avs_splits"][:4]
        )
        a(f"- **`{e['speaker_code']}` ({e['character']}, nat_sp={e['native_speech_clips']}):** {splits}")
    a("")

    a("## 6. Shared Actors Across Distinct Westwood Codes")
    a("")
    a(f"Connected shared-actor groups (`{len(audit_info['shared_actor_groups'])}` multi-code groups) and highest-affinity cross-code pairs:")
    a("")
    for g in audit_info["shared_actor_groups"]:
        a(f"- **{g['group_id']}:** {', '.join(f'`{c}`' for c in g['codes'])} (F0 {g['f0_range_hz'][0]}-{g['f0_range_hz'][1]} Hz, {g['total_native_speech_clips']} native speech clips)")
    a("")
    a("| Code A | Code B | Centroid Cos (W) | Centroid Cos (Raw) | F0 A / B (Hz) | kNN Max | Shared Primary AVS |")
    a("|---|---|---:|---:|---|---:|---|")
    for p in audit_info["shared_actor_pairs"][:35]:
        a(
            f"| `{p['code_a']}` ({p['char_a']}) | `{p['code_b']}` ({p['char_b']}) | **{p['centroid_cos_w']:.3f}** | "
            f"{p['centroid_cos_raw']:.3f} | {p['f0_a_hz']:.1f} / {p['f0_b_hz']:.1f} | {p['nn_affinity_max']:.2f} | "
            f"{p['shared_primary_avs']} (`{p['primary_avs_a']}` / `{p['primary_avs_b']}`) |"
        )
    a("")

    a("## 7. Unidentified, Mission (`MX0_*`), `DSGN`, `AI_BARKS`, `UNLABELED` & `sfx/voice_barks` Resolution")
    a("")
    a("| Resolution Scope | Total | high_confidence | medium_confidence | distinct_new_voice | low_confidence_outlier | nonverbal_or_short |")
    a("|---|---:|---:|---:|---:|---:|---:|")
    for scope, ct in sorted(audit_info["bucket_res_counts"].items()):
        tot = sum(ct.values())
        a(
            f"| `{scope}` | {tot} | {ct.get('high_confidence', 0)} | {ct.get('medium_confidence', 0)} | "
            f"{ct.get('distinct_new_voice', 0)} | {ct.get('low_confidence_outlier', 0)} | {ct.get('nonverbal_or_short', 0)} |"
        )
    a("")
    am = audit_info["legacy_acoustic_match_audit"]
    a(f"- **Legacy `match_method == \"acoustic_match\"` Re-Audit:** `{am['total_legacy_acoustic_match']}` total (`{am['ai_barks_numeric_count']}` numeric `AI_BARKS` `^\\d{{6}}_[a-z]\\.wav$` + `{am['other_unlabeled_count']}` other unlabeled/SFX). Among usable speech in that set, `{am['changed_code_vs_legacy_speech']}` match a different named centroid than their greedy MFCC assignment, vs `{am['same_code_vs_legacy_speech']}` unchanged.")
    a(f"- **Tiberian Sun `CHATTER.INI` Recoverability:** `{audit_info['already_in_chatter_unresolved']}` unresolved-bucket clips are already mapped; **{audit_info['recoverable_chatter_count']:,}** additional plot-clean, length-appropriate speech lines could expand existing unit voicesets.")
    a("")
    if audit_info["recoverable_examples"]:
        a("**Sample Newly Recoverable Lines (Not Yet in `CHATTER.INI`, Plot-Clean):**")
        a("")
        a("| Scope | File | Status | Nearest AVS (Sim W) | Nearest Named Code (Sim W) | Nearest Chatter Set | Transcript |")
        a("|---|---|---|---:|---:|---|---|")
        for ex in audit_info["recoverable_examples"][:25]:
            txt = ex["text"].replace("|", "/")
            a(
                f"| `{ex['scope']}` | `{ex['original_file']}` | {ex['status']} | "
                f"`{ex['nearest_avs']}` ({ex['avs_sim_w']:.3f}) | `{ex['nearest_code']}` ({ex['nearest_code_sim_w']:.3f}) | "
                f"`{ex['nearest_chatter_set']}` | {txt} |"
            )
    a("")

    with open(REPORT_MD, "w", encoding="utf-8") as f:
        f.write("\n".join(lines))


def write_audition_html(html_rows: list[list], clusters_info: dict, audit_info: dict, cal: dict):
    """Build standalone dark audition UI with file:/// links + inline JS PCM/IMA-ADPCM decoder."""
    avs_meta = {
        c["avs_id"]: {
            "n": c["total_count"],
            "sp": c["speech_count"],
            "f0": c["f0_guard_med_hz"],
            "reg": c["register_tone"],
            "dom": c["dominant_code"],
            "codes": ", ".join(f"{k}:{v}" for k, v in list(c["westwood_code_breakdown"].items())[:4]),
        }
        for c in clusters_info["clusters_summary"]
    }
    payload_json = json.dumps({"rows": html_rows, "avs": avs_meta}, separators=(",", ":"), ensure_ascii=False).replace("</", "<\\/")
    base_file_url = "file:///" + RENEGADE_ROOT.replace("\\", "/") + "/"
    rec_thr = cal["recommended_thresholds"]

    html_doc = f"""<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<title>Renegade Acoustic Voice Profiles Audition</title>
<style>
  :root {{ --bg:#0d1117; --panel:#161b22; --line:#293241; --ink:#e6edf3; --muted:#8b949e; --acc:#58a6ff; --ok:#3fb950; --warn:#d29922; --bad:#f85149; }}
  * {{ box-sizing:border-box; }}
  body {{ margin:0; padding:16px 20px; background:var(--bg); color:var(--ink); font:13px/1.45 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif; }}
  h1 {{ margin:0 0 6px; font-size:18px; color:#fff; }}
  .sub {{ color:var(--muted); margin-bottom:12px; font-size:12px; }}
  .bar {{ display:flex; flex-wrap:wrap; gap:8px; align-items:center; background:var(--panel); border:1px solid var(--line); border-radius:8px; padding:10px 12px; margin-bottom:10px; }}
  .bar label {{ display:flex; flex-direction:column; font-size:11px; color:var(--muted); gap:3px; }}
  select, input[type=text] {{ background:#0b0f14; color:var(--ink); border:1px solid var(--line); border-radius:6px; padding:5px 8px; font-size:12px; min-width:125px; }}
  input[type=text] {{ min-width:210px; }}
  button {{ background:#1f6feb; color:#fff; border:none; border-radius:6px; padding:6px 11px; font-size:12px; cursor:pointer; }}
  button.sec {{ background:#21262d; border:1px solid var(--line); color:var(--ink); }}
  button:hover {{ filter:brightness(1.15); }}
  #status {{ font-size:12px; color:var(--warn); margin-left:6px; }}
  #status.ok {{ color:var(--ok); }}
  .meta-card {{ background:var(--panel); border:1px solid var(--line); border-radius:8px; padding:8px 12px; margin-bottom:10px; font-size:12px; display:none; }}
  .pager {{ display:flex; justify-content:space-between; align-items:center; margin:8px 0; font-size:12px; color:var(--muted); }}
  table {{ width:100%; border-collapse:collapse; background:var(--panel); border:1px solid var(--line); }}
  th, td {{ padding:6px 8px; border-bottom:1px solid var(--line); text-align:left; vertical-align:top; font-size:12px; }}
  th {{ position:sticky; top:0; background:#11161d; color:var(--muted); font-weight:600; z-index:2; }}
  tr:hover {{ background:#1b222c; }}
  tr.playing {{ background:#132a22 !important; }}
  .pill {{ display:inline-block; padding:1px 6px; border-radius:10px; font-size:11px; border:1px solid var(--line); }}
  .p-high {{ color:#3fb950; border-color:#238636; }}
  .p-med {{ color:#d29922; border-color:#9e6a03; }}
  .p-new {{ color:#a371f7; border-color:#6e40c9; }}
  .p-low {{ color:#8b949e; }}
  a.wav {{ color:var(--acc); text-decoration:none; font-size:11px; }}
  a.wav:hover {{ text-decoration:underline; }}
  .mono {{ font-family:ui-monospace,Consolas,monospace; font-size:11px; }}
</style>
</head>
<body>
<h1>C&amp;C Renegade — Filename-Independent Acoustic Voice Profiles ({len(html_rows):,} clips)</h1>
<div class="sub">
  Blind clusters: <b>{clusters_info['n_clusters']}</b> AVS_* &middot;
  Whitened thresholds: high &ge; <code>{rec_thr['high_confidence']:.3f}</code>, med &ge; <code>{rec_thr['medium_confidence']:.3f}</code> &middot;
  For in-browser IMA-ADPCM decoding from <code>file://</code>, select <code>C:\\Westwood\\SUN-dev\\work\\Reference\\Voices\\Renegade</code> once (or serve via HTTP, or click <i>Open WAV</i>).
</div>

<div class="bar">
  <button id="pickbtn">Load Renegade Voice Folder (WebAudio ADPCM)</button>
  <input id="dir" type="file" webkitdirectory multiple style="display:none">
  <button id="stopbtn" class="sec">Stop (Esc)</button>
  <span id="status">Select Renegade folder for direct WebAudio ADPCM play, or click Open WAV links.</span>
</div>

<div class="bar">
  <label>Blind Cluster (AVS_*)<select id="f-avs"><option value="">All Clusters</option></select></label>
  <label>Old Speaker Code<select id="f-sc"><option value="">All Codes</option></select></label>
  <label>Bucket / Scope<select id="f-bucket"><option value="">All Buckets</option></select></label>
  <label>Utterance<select id="f-utt">
    <option value="">All</option><option value="speech">speech</option>
    <option value="short_bark">short_bark</option><option value="nonverbal_effort">nonverbal_effort</option>
  </select></label>
  <label>Channel<select id="f-ch">
    <option value="">All</option><option value="clean_studio">clean_studio</option>
    <option value="light_filtered">light_filtered</option><option value="radio_static">radio_static</option>
    <option value="narrow_megaphone">narrow_megaphone</option>
  </select></label>
  <label>Confidence / Resolution<select id="f-conf"><option value="">All</option></select></label>
  <label>Search Transcript / File / Nearest<input id="f-q" type="text" placeholder="type text, code, or filename..."></label>
</div>

<div id="avs-card" class="meta-card"></div>

<div class="pager">
  <span id="count-lbl"></span>
  <div><button id="prevbtn" class="sec">&laquo; Prev</button> <span id="page-lbl"></span> <button id="nextbtn" class="sec">Next &raquo;</button></div>
</div>

<table>
  <thead>
    <tr>
      <th>Play</th><th>AVS Cluster</th><th>Old Code</th><th>Bucket</th><th>Nearest Code / Chatter</th>
      <th>Status / Conf</th><th>F0 (Hz)</th><th>Channel / Utt</th><th>File</th><th>Transcript</th>
    </tr>
  </thead>
  <tbody id="tbody"></tbody>
</table>

<script>
const BASE_URL = {json.dumps(base_file_url)};
const DATA = {payload_json};
const $ = s => document.querySelector(s);
const fileMap = new Map();
let ctx = null, curSrc = null, curRow = null, page = 0;
const PAGE_SIZE = 150;

const IMA_IDX = [-1,-1,-1,-1,2,4,6,8,-1,-1,-1,-1,2,4,6,8];
const IMA_STEP = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767];

function decodeWav(buf) {{
  const v = new DataView(buf);
  let p = 12, fmt = null, data = null;
  while (p + 8 <= v.byteLength) {{
    const id = String.fromCharCode(v.getUint8(p), v.getUint8(p+1), v.getUint8(p+2), v.getUint8(p+3));
    const n = v.getUint32(p+4, true);
    if (id === "fmt ") fmt = {{tag:v.getUint16(p+8,true), ch:v.getUint16(p+10,true), sr:v.getUint32(p+12,true), align:v.getUint16(p+20,true), bits:v.getUint16(p+22,true)}};
    if (id === "data") data = [p+8, Math.min(n, v.byteLength - p - 8)];
    p += 8 + n + (n & 1);
  }}
  if (!fmt || !data) throw new Error("Invalid WAV");
  const out = [];
  if (fmt.tag === 1) {{
    const bps = fmt.bits / 8;
    const step = bps * fmt.ch;
    for (let i = data[0]; i + step <= data[0] + data[1]; i += step) {{
      let acc = 0;
      for (let c = 0; c < fmt.ch; c++) {{
        acc += (fmt.bits === 16) ? (v.getInt16(i + c*2, true) / 32768) : ((v.getUint8(i + c) - 128) / 128);
      }}
      out.push(acc / fmt.ch);
    }}
  }} else if (fmt.tag === 0x11) {{
    const ch = fmt.ch, align = fmt.align || (256 * ch);
    for (let b = data[0]; b + 4 * ch <= data[0] + data[1]; b += align) {{
      const end = Math.min(b + align, data[0] + data[1]);
      const st = [];
      const chOut = Array.from({{length: ch}}, () => []);
      for (let c = 0; c < ch; c++) {{
        const pred = v.getInt16(b + c*4, true);
        const si = Math.min(88, v.getUint8(b + c*4 + 2));
        st.push([pred, si]);
        chOut[c].push(pred);
      }}
      const bodyStart = b + 4 * ch;
      const numWords = Math.floor((end - bodyStart) / (4 * ch));
      for (let k = 0; k < numWords; k++) {{
        for (let c = 0; c < ch; c++) {{
          const off = bodyStart + (k * ch + c) * 4;
          for (let j = 0; j < 4; j++) {{
            const byte = v.getUint8(off + j);
            for (const nib of [byte & 15, byte >> 4]) {{
              const step = IMA_STEP[st[c][1]];
              let diff = step >> 3;
              if (nib & 4) diff += step;
              if (nib & 2) diff += step >> 1;
              if (nib & 1) diff += step >> 2;
              st[c][0] = Math.max(-32768, Math.min(32767, (nib & 8) ? (st[c][0] - diff) : (st[c][0] + diff)));
              st[c][1] = Math.max(0, Math.min(88, st[c][1] + IMA_IDX[nib]));
              chOut[c].push(st[c][0]);
            }}
          }}
        }}
      }}
      const nLen = chOut[0].length;
      for (let s = 0; s < nLen; s++) {{
        let sum = 0;
        for (let c = 0; c < ch; c++) sum += chOut[c][s];
        out.push(sum / (ch * 32768));
      }}
    }}
  }} else throw new Error("Unsupported WAV format tag " + fmt.tag);
  return {{sr: fmt.sr, samples: Float32Array.from(out)}};
}}

function stopPlay() {{
  if (curSrc) {{ try {{ curSrc.onended = null; curSrc.stop(); }} catch(e) {{}} curSrc = null; }}
  if (curRow) {{ curRow.classList.remove("playing"); curRow = null; }}
}}

async function playClip(rel, tr) {{
  stopPlay();
  if (!ctx) ctx = new (window.AudioContext || window.webkitAudioContext)();
  if (ctx.state === "suspended") await ctx.resume();
  let buf = null;
  const localF = fileMap.get(rel.toLowerCase());
  try {{
    if (localF) {{
      buf = await localF.arrayBuffer();
    }} else if (location.protocol.startsWith("http")) {{
      const resp = await fetch("/" + rel.split("/").map(encodeURIComponent).join("/"));
      if (resp.ok) buf = await resp.arrayBuffer();
    }}
    if (!buf) {{
      $("#status").textContent = "Click 'Load Renegade Voice Folder' first for in-browser IMA-ADPCM playback (or click Open WAV).";
      $("#status").className = "";
      return;
    }}
    const dec = decodeWav(buf);
    const ab = ctx.createBuffer(1, dec.samples.length, dec.sr);
    ab.copyToChannel(dec.samples, 0);
    const src = ctx.createBufferSource();
    src.buffer = ab;
    src.connect(ctx.destination);
    curSrc = src; curRow = tr;
    tr.classList.add("playing");
    src.onended = () => {{ if (curSrc === src) {{ tr.classList.remove("playing"); curSrc = null; curRow = null; }} }};
    src.start();
  }} catch (e) {{
    $("#status").textContent = "Playback failed for " + rel + ": " + e.message;
    $("#status").className = "";
  }}
}}

function esc(s) {{ return String(s).replace(/[&<>"]/g, c => ({{"&":"&amp;","<":"&lt;",">":"&gt;",'"':"&quot;"}}[c])); }}
function fileHref(rel) {{ return BASE_URL + rel.split("/").map(encodeURIComponent).join("/"); }}
function badgeClass(st) {{
  if (st.includes("high")) return "pill p-high";
  if (st.includes("med")) return "pill p-med";
  if (st.includes("distinct")) return "pill p-new";
  return "pill p-low";
}}

function populateFilters() {{
  const avsList = Object.keys(DATA.avs);
  const scSet = new Set(), bSet = new Set(), cSet = new Set();
  for (const r of DATA.rows) {{ scSet.add(r[1]); bSet.add(r[2]); cSet.add(r[9]); }}
  for (const a of avsList) {{
    const m = DATA.avs[a];
    const o = document.createElement("option");
    o.value = a; o.textContent = `${{a}} (n=${{m.n}}, ${{m.f0}}Hz, ${{m.dom}})`;
    $("#f-avs").appendChild(o);
  }}
  const ou = document.createElement("option"); ou.value = "UNASSIGNED"; ou.textContent = "UNASSIGNED"; $("#f-avs").appendChild(ou);
  for (const s of [...scSet].sort()) {{ const o = document.createElement("option"); o.value = s; o.textContent = s; $("#f-sc").appendChild(o); }}
  for (const b of [...bSet].sort()) {{ const o = document.createElement("option"); o.value = b; o.textContent = b; $("#f-bucket").appendChild(o); }}
  for (const c of [...cSet].sort()) {{ const o = document.createElement("option"); o.value = c; o.textContent = c; $("#f-conf").appendChild(o); }}
}}

let filtered = [];
function applyFilter(resetPage = true) {{
  const avs = $("#f-avs").value, sc = $("#f-sc").value, bk = $("#f-bucket").value;
  const utt = $("#f-utt").value, ch = $("#f-ch").value, conf = $("#f-conf").value;
  const q = $("#f-q").value.trim().toLowerCase();
  if (avs && DATA.avs[avs]) {{
    const m = DATA.avs[avs];
    $("#avs-card").style.display = "block";
    $("#avs-card").innerHTML = `<b>${{avs}}</b> &middot; ${{m.sp}} speech (${{m.n}} total) &middot; F0: <b>${{m.f0}} Hz</b> &middot; ${{esc(m.reg)}} &middot; Westwood codes: <code>${{esc(m.codes)}}</code>`;
  }} else {{
    $("#avs-card").style.display = "none";
  }}
  filtered = DATA.rows.filter(r => {{
    if (avs && r[3] !== avs) return false;
    if (sc && r[1] !== sc) return false;
    if (bk && r[2] !== bk) return false;
    if (utt && r[11] !== utt) return false;
    if (ch && r[10] !== ch) return false;
    if (conf && r[9] !== conf) return false;
    if (q) {{
      const hay = (r[0] + " " + r[1] + " " + r[4] + " " + r[6] + " " + r[8] + " " + r[14]).toLowerCase();
      if (!hay.includes(q)) return false;
    }}
    return true;
  }});
  if (resetPage) page = 0;
  renderTable();
}}

function renderTable() {{
  const total = filtered.length;
  const maxPage = Math.max(0, Math.ceil(total / PAGE_SIZE) - 1);
  page = Math.max(0, Math.min(page, maxPage));
  const slice = filtered.slice(page * PAGE_SIZE, (page + 1) * PAGE_SIZE);
  $("#count-lbl").textContent = `Showing ${{slice.length}} of ${{total.toLocaleString()}} matching clips (total {len(html_rows):,})`;
  $("#page-lbl").textContent = `Page ${{page + 1}} / ${{maxPage + 1}}`;
  const tb = $("#tbody");
  tb.innerHTML = "";
  for (const r of slice) {{
    const tr = document.createElement("tr");
    tr.innerHTML = `
      <td><button class="sec playbtn">&#9654;</button> <a class="wav" href="${{fileHref(r[0])}}" target="_blank">Open WAV</a></td>
      <td class="mono"><b>${{esc(r[3])}}</b><br><span style="color:var(--muted)">near ${{esc(r[4])}} (${{r[5]}})</span></td>
      <td class="mono">${{esc(r[1])}}</td>
      <td class="mono">${{esc(r[2])}}${{r[15] ? "<br><span style='color:var(--ok)'>in CHATTER</span>" : ""}}</td>
      <td class="mono"><b>${{esc(r[6])}}</b> (${{r[7]}})<br><span style="color:var(--muted)">${{esc(r[8])}}</span></td>
      <td><span class="${{badgeClass(r[9])}}">${{esc(r[9])}}</span></td>
      <td class="mono">${{r[12]}} Hz<br><span style="color:var(--muted)">${{r[13]}}s</span></td>
      <td class="mono">${{esc(r[10])}}<br>${{esc(r[11])}}</td>
      <td class="mono">${{esc(r[0].split("/").pop())}}</td>
      <td>${{esc(r[14])}}</td>`;
    tr.querySelector(".playbtn").onclick = () => playClip(r[0], tr);
    tb.appendChild(tr);
  }}
}}

$("#pickbtn").onclick = () => $("#dir").click();
$("#dir").onchange = e => {{
  fileMap.clear();
  for (const f of e.target.files) {{
    const p = (f.webkitRelativePath || f.name).replace(/\\\\/g, "/");
    const i1 = p.indexOf("/");
    const rel = (i1 >= 0 ? p.slice(i1 + 1) : p).toLowerCase();
    fileMap.set(rel, f);
    if (rel.startsWith("renegade/")) fileMap.set(rel.slice(9), f);
  }}
  let hits = 0;
  for (const r of DATA.rows) if (fileMap.has(r[0].toLowerCase())) hits++;
  $("#status").textContent = `Loaded ${{hits.toLocaleString()}} / ${{DATA.rows.length.toLocaleString()}} audio files into WebAudio player.`;
  $("#status").className = hits > 0 ? "ok" : "";
}};
$("#stopbtn").onclick = stopPlay;
document.addEventListener("keydown", e => {{ if (e.key === "Escape") stopPlay(); }});
["#f-avs","#f-sc","#f-bucket","#f-utt","#f-ch","#f-conf"].forEach(s => $(s).onchange = () => applyFilter(true));
$("#f-q").oninput = () => applyFilter(true);
$("#prevbtn").onclick = () => {{ page--; renderTable(); }};
$("#nextbtn").onclick = () => {{ page++; renderTable(); }};
populateFilters();
applyFilter(true);
</script>
</body>
</html>"""

    with open(AUDITION_HTML, "w", encoding="utf-8") as f:
        f.write(html_doc)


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

    speech_mask = np.array([r["utterance_type"] == "speech" for r in recs], dtype=bool)
    Ew, whiten_meta = fit_pca_whiten(data["emb"], speech_mask, k=256, reg=0.02)
    print(f"PCA whitened Ew: shape={Ew.shape}, explained_var={whiten_meta['explained_var']}")

    cal = run_calibration(recs, Ew, data["emb"])
    t_high = float(cal["recommended_thresholds"]["high_confidence"])
    t_med = float(cal["recommended_thresholds"]["medium_confidence"])
    print(f"Calibration Pure-6 Whitened: cent_AUC={cal['whitened_pure6']['clip_vs_centroid']['roc_auc']}, "
          f"EER={cal['whitened_pure6']['clip_vs_centroid']['eer']*100:.2f}%, thr_high={t_high}, thr_med={t_med}")

    clusters_info = run_blind_clustering(recs, Ew, data["emb"], t_med, t_high)
    print(f"Blind clustering: {clusters_info['n_clusters']} AVS_* clusters, "
          f"recovered_outliers={clusters_info['recovered_speech_outliers']}, "
          f"unassigned_speech={clusters_info['unassigned_speech_outliers']}")

    chatter_info = load_chatter_index(recs)
    old_profiles = load_old_profiles()
    speaker_map = load_speaker_map()
    audit_info = run_code_audit_and_resolution(
        recs, Ew, data["emb"], old_profiles, speaker_map, clusters_info, chatter_info, cal
    )
    print(f"Code audit: {len(audit_info['shared_actor_groups'])} shared-actor groups, "
          f"{sum(1 for e in audit_info['code_purity'] if e['purity_status'] == 'impure_multi_actor')} impure codes, "
          f"{len(audit_info['unresolved_rows'])} unresolved/re-audited clips, "
          f"{audit_info['recoverable_chatter_count']} newly recoverable chatter lines")

    write_outputs(recs, Ew, data["emb"], whiten_meta, cal, clusters_info, audit_info, chatter_info, data["model_id"])
    print(f"Wrote outputs under {OUT_DIR}")


if __name__ == "__main__":
    main()
