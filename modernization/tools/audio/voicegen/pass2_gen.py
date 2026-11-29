"""Pass 2 generation engine: inference only, with the user's fine-tuned OmniVoice checkpoints (never trains, never creates a voice model).
Use with the OmniVoice venv:  C:\\Westwood\\SUN\\Reference\\OmniVoice\\.venv\\Scripts\\python.exe -I <script>

Engine(voice).gen(text, seed=..., speed=..., ...) returns the model's raw 24 kHz float32 output with the library's own silence removal, fade and
padding switched OFF (postprocess_output=False, pad_duration=0, fade_duration=0) so that pauses and word tails are exactly what the model made;
pass2_dsp.py then trims and cleans it.
Reference clips ("refs"): the user's stitched clips exp/studio_refs/*_super.wav, or a clip stitched here from original announcer lines
(reference selection only; the checkpoints are untouched)."""
import csv, json, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np, soundfile as sf
from scipy.signal import resample_poly
from common import PRESETS, OMNI, VOICES, WORK, super_ref_text

REF_DIR = os.path.join(WORK, "refs")

def transcripts():
    rows = list(csv.DictReader(open(os.path.join(VOICES, "all_transcripts.csv"), encoding="utf-8-sig")))
    return {(r["folder"], r["id"]): r for r in rows}

def build_ref(voice, name, ids, gap=0.25):
    """Stitch original announcer lines (by id, e.g. '01-N008') into a reference clip; returns (wav path, text)."""
    os.makedirs(REF_DIR, exist_ok=True)
    T = transcripts(); parts = []; texts = []
    for i in ids:
        r = T[(voice, i)]; y, sr = sf.read(os.path.join(VOICES, voice, r["file"]), dtype="float32"); y = y if y.ndim == 1 else y.mean(1)
        parts.append(resample_poly(y, 24000, sr).astype(np.float32)); parts.append(np.zeros(int(gap * 24000), np.float32)); texts.append(r["text"].strip())
    wav = np.concatenate(parts[:-1]); path = os.path.join(REF_DIR, f"{voice}_{name}.wav")
    sf.write(path, wav, 24000, subtype="PCM_16"); text = " ".join(texts)
    json.dump(dict(ids=ids, text=text, dur=len(wav) / 24000), open(path[:-4] + ".json", "w"))
    return path, text

REFS = {  # per voice: name -> list of original ids to stitch (None = the user's studio_refs clip)
    "EVA": {"super": None,
            "ann": ["00-I022", "00-I134", "00-I082", "00-I090", "00-I068", "00-I150", "00-I154"],
            "ann2": ["00-I022", "00-I134", "00-I082", "00-I068"],
            "ann3": ["00-I022", "00-I134", "00-I082", "00-I090", "00-I068", "00-I150", "00-I154", "00-I064", "00-I056"]},
    "CABAL": {"super": None,
              "calm": ["01-N008", "01-N330", "01-N010", "01-N134"],
              "ann": ["00-I022", "00-I134", "00-I082", "00-I090", "00-I068", "00-I150", "00-I056", "00-I064"],
              "ann2": ["00-I022", "00-I134", "00-I082", "00-I068"],
              "ann3": ["00-I022", "00-I134", "00-I082", "00-I090", "00-I068", "00-I150", "00-I056", "00-I064", "00-I008"]},
}

class Engine:
    def __init__(self, voice, ref="super", checkpoint=None, quiet=True):
        import torch
        from omnivoice import OmniVoice
        self.torch = torch; self.voice = voice; self.P = PRESETS[voice]
        ck = checkpoint or self.P["base"]
        self.model = OmniVoice.from_pretrained(ck, device_map="cuda", dtype=torch.bfloat16); self.model.eval()
        self.checkpoint = ck; self.prompts = {}; self.set_ref(ref)

    def set_ref(self, ref):
        if ref not in self.prompts:
            if ref == "super" or REFS[self.voice].get(ref) is None:
                path = os.path.join(OMNI, "exp", "studio_refs", self.P["ref"]); text = super_ref_text(self.voice)
            else:
                path, text = build_ref(self.voice, ref, REFS[self.voice][ref])
            with self.torch.inference_mode():
                self.prompts[ref] = self.model.create_voice_clone_prompt(ref_audio=path, ref_text=text, preprocess_prompt=True)
        self.ref = ref

    def gen(self, text, seed=1, speed=1.0, duration=None, steps=64, guidance=2.0, t_shift=0.1, pos_temp=5.0, class_temp=0.0,
            denoise=None, post=False, layer_penalty=5.0, ref=None):
        from omnivoice import OmniVoiceGenerationConfig
        torch = self.torch
        if ref: self.set_ref(ref)
        cfg = OmniVoiceGenerationConfig(num_step=steps, guidance_scale=guidance, t_shift=t_shift, position_temperature=pos_temp,
                                        class_temperature=class_temp, layer_penalty_factor=layer_penalty,
                                        denoise=self.P["denoise"] if denoise is None else denoise,
                                        postprocess_output=post, pad_duration=0.1 if post else 0.0, fade_duration=0.1 if post else 0.0)
        torch.manual_seed(seed); torch.cuda.manual_seed_all(seed)
        with torch.inference_mode():
            out = self.model.generate(text=text, language="English", speed=None if duration else speed, duration=duration,
                                      generation_config=cfg, voice_clone_prompt=self.prompts[self.ref])[0]
        y = out.squeeze().detach().cpu().float().numpy() if torch.is_tensor(out) else np.asarray(out, dtype=np.float32).squeeze()
        return y
