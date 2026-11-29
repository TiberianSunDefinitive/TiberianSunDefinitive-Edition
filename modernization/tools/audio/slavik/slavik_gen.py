"""Candidate Slavik voice for the Firestorm Nod mission 6 map-screen briefing (owner, 2026-11-27: "voiceless then, or trained on Slavik").
Zero-shot voice cloning, inference only, offline (HF_HUB_OFFLINE), nothing trained and nothing played:
  model      the stock k2-fsa/OmniVoice base model from the project's Hugging Face cache (the EVA/CABAL fine-tunes are not used)
  reference  the game's own Slavik: cutscene FSNODM01 (read-only), Demucs vocals, 90.20 to 98.62 s (slavik_ref.py), mono, 24 kHz
  delivery   raw, as the other briefings (fsmap_voice.deliver = cc_raw.deliver: trim, soxr VHQ 22050 Hz, one gain, no EQ/comp/limiter), -20.9 LUFS
Each sentence of the FSNOD06 briefing is generated until Whisper small.en hears it exactly; sentences are joined with 0.40 s gaps.
Output is STAGED, not installed: modernization/audio/_staged/slavik/FSMAP_NOD06_slavik.wav plus slavik_report.json.
Run with the OmniVoice venv and -I."""
import importlib.util, json, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location("fsmap_voice", os.path.join(HERE, "..", "..", "fsmaps", "fsmap_voice.py"))
F = importlib.util.module_from_spec(spec); spec.loader.exec_module(F)
import numpy as np, soundfile as sf, librosa
from scipy.signal import resample_poly
import torch, pass2_asr
from dsp import longest_silence
from omnivoice import OmniVoice, OmniVoiceGenerationConfig
SUN = F.SUN; W = os.path.join(SUN, "modernization", "audio", "_work", "slavik"); ST = os.path.join(SUN, "modernization", "audio", "_staged", "slavik")
os.makedirs(ST, exist_ok=True)
REF_A, REF_B = 90.20, 98.62
REF_TEXT = "There are those who have forgotten the code of the Brotherhood, and they gain in numbers fracturing the heart of Nod. The men you killed today are just a handful."
TEXT = [t for l, s, t in F.B.BRIEFINGS if l == "FSNOD06"][0]

v, sr = sf.read(os.path.join(W, "FSNODM01_vocals.wav"), dtype="float32")
ref = v[int((REF_A - 0.05) * sr):int((REF_B + 0.05) * sr)]
ref24 = resample_poly(ref, 24000, sr).astype(np.float32); ref24 = ref24 / max(1e-6, float(np.abs(ref24).max())) * 0.8
refp = os.path.join(W, "slavik_ref_24k.wav"); sf.write(refp, ref24, 24000, subtype="PCM_16")
heard_ref = pass2_asr.transcribe(ref24, 24000); print("reference heard:", heard_ref, flush=True)

model = OmniVoice.from_pretrained("k2-fsa/OmniVoice", device_map="cuda", dtype=torch.bfloat16); model.eval()
with torch.inference_mode():
    prompt = model.create_voice_clone_prompt(ref_audio=refp, ref_text=REF_TEXT, preprocess_prompt=True)
S = json.load(open(os.path.join(HERE, "..", "voicegen", "pass2_settings.json")))["CABAL"]

def gen(text, seed, speed):
    cfg = OmniVoiceGenerationConfig(num_step=S["steps"], guidance_scale=S["guidance"], t_shift=S["t_shift"], position_temperature=S["pos_temp"],
                                    class_temperature=S["class_temp"], layer_penalty_factor=5.0, denoise=False, postprocess_output=False, pad_duration=0.0, fade_duration=0.0)
    torch.manual_seed(seed); torch.cuda.manual_seed_all(seed)
    with torch.inference_mode():
        out = model.generate(text=text, language="English", speed=speed, generation_config=cfg, voice_clone_prompt=prompt)[0]
    return out.squeeze().detach().cpu().float().numpy() if torch.is_tensor(out) else np.asarray(out, dtype=np.float32).squeeze()

parts, meta, log = [], [], []
for s in F.sentences(TEXT):
    best = None
    for speed in F.SPEEDS:
        for seed in F.SEEDS:
            y, info = F.deliver(gen(s, seed, speed), s, "EVA"); y = np.clip(y, -1, 1)
            heard = pass2_asr.transcribe(y.astype(np.float32), 22050); exact = F.same_words(heard, s); sil = float(longest_silence(y, 22050))
            ok = exact and not info["truncated"] and sil <= 0.5
            log.append(dict(text=s, seed=seed, speed=speed, heard=heard, exact=exact, truncated=bool(info["truncated"]), silence=round(sil, 2), ok=ok))
            if ok: best = (y, dict(seed=seed, speed=speed, seconds=round(len(y) / 22050, 2))); break
            if exact and best is None: best = (y, dict(seed=seed, speed=speed, seconds=round(len(y) / 22050, 2), note="exact but a check failed"))
        if best and "note" not in best[1]: break
    if best is None: print("FAILED", s); sys.exit(1)
    parts.append(best[0]); meta.append(best[1]); print("ok", best[1], flush=True)
gap = np.zeros(int(F.GAP_S * 22050)); joined = []
for i, p in enumerate(parts):
    joined.append(p)
    if i + 1 < len(parts): joined.append(gap)
y = np.concatenate(joined); pk = float(np.abs(y).max())
if pk > 0.944: y *= 0.944 / pk
dest = os.path.join(ST, "FSMAP_NOD06_slavik.wav"); sf.write(dest, y.astype(np.float32), 22050, subtype="PCM_16")

# objective similarity to the reference (nothing is played): median F0 and mean-MFCC distance, reference vs candidate vs the EVA briefing voice
def feats(x, sr_):
    f0, vf, _ = librosa.pyin(x, fmin=60, fmax=300, sr=sr_); f0 = f0[vf & ~np.isnan(f0)]
    return (float(np.median(f0)) if len(f0) else None), librosa.feature.mfcc(y=x, sr=sr_, n_mfcc=20)[1:].mean(1)
fr, mr = feats(ref, sr); fc, mc = feats(y.astype(np.float32), 22050)
eva, _ = sf.read(os.path.join(SUN, "Speech", "EVA", "FSMAP_NOD07.wav"), dtype="float32"); fe, me = feats(eva, 22050)
rep = dict(reference=dict(source="cutscene FSNODM01 vocals (Demucs), %.2f to %.2f s" % (REF_A, REF_B), text=REF_TEXT, heard=heard_ref, median_f0=fr),
           candidate=dict(file=dest, seconds=round(len(y) / 22050, 2), median_f0=fc, sentences=meta), mfcc_dist_candidate_to_reference=float(np.linalg.norm(mc - mr)),
           mfcc_dist_eva_briefing_to_reference=float(np.linalg.norm(me - mr)), eva_median_f0=fe, text=TEXT, takes=log)
json.dump(rep, open(os.path.join(ST, "slavik_report.json"), "w"), indent=1); print(json.dumps({k: rep[k] for k in rep if k != "takes"}, indent=1))
