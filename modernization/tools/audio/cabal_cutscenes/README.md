# CABAL voice tools (cutscene cues, separation, fine-tune, A/B page)

> Folder roles (one setting, `modernization/paths.json`, read by `paths.ps1` and `tools/sunpaths.py`): `<GAME>` is the installed game (`C:\Westwood\SUN`); `<DEV>` holds `OpenTS-src`, `modernization` and `_worktrees` (today `C:\Westwood\SUN`, after the cleanup `C:\Westwood\SUN-dev`); `<WORK>` holds `Reference` and generation material (today `C:\Westwood\SUN`, after the cleanup `C:\Westwood\SUN-work`); `<DIST>` holds packages, backups and archives (`C:\Westwood\SUN-dist`). Read each placeholder as the folder that file names.


These scripts cut CABAL's lines from the cutscenes, separate them from the music, build the `cabal_full_v3` fine-tune and the
listening page. The findings are in `modernization/docs/_triage/cabal-cutscene-voice.md`.

## Where the downloaded models live

All Hugging Face models the voice tools use are kept inside the project, in

```
<WORK>\Reference\voice_models
```

not in the user's own cache (`%USERPROFILE%\.cache\huggingface`). Clearing that user cache no longer removes them. This is
done with the `HF_HOME` environment variable:

- every `cc_*.py` script here, and `voicegen/common.py`, `voicegen/pass2_asr.py` and `voicegen/gen_takes.py`, set
  `HF_HOME` to that folder at the top, before any model library is imported;
- `run_cabal_v3.bat` and `Reference\OmniVoice\start_voice_studio.bat` set it too (`set HF_HOME=...`);
- the voicegen scripts that open a Whisper snapshot by path (`pass2_asr.py`, `pass2_pauses.py`, `select_takes.py`,
  `build_final.py`, `verify_final.py`, `pass2_verify2.py`, `review\audiocheck.py`, `review\gapcheck.py`) now look under
  `Reference\voice_models\hub`.

The scripts also set `HF_HUB_DISABLE_TELEMETRY=1`. If a model is missing from the folder, the Hugging Face libraries download
it into that folder on first use; set `HF_HUB_OFFLINE=1` to forbid that.

What is in it (downloaded 20 November 2026 from huggingface.co, plain anonymous downloads):

| Repository | Used for | Size |
|---|---|---|
| `Systran/faster-whisper-small.en` | transcript checks (`cc_extract`, `cc_separate`, `pass2_asr`) | 486 MB |
| `k2-fsa/OmniVoice` | base weights for the fine-tune (`init_from_checkpoint`) and its text tokenizer | 3,267 MB |
| `eustlb/higgs-audio-v2-tokenizer` | audio tokenizer: tokenising the training set, and generation from checkpoints that have no `audio_tokenizer` folder | 806 MB |

`Qwen/Qwen3-0.6B` is named as `llm_name_or_path` in the training config, but with `init_from_checkpoint` set it is never
loaded, so it was not downloaded. The whole v3 pipeline ran with `HF_HUB_OFFLINE=1` without it.

The Demucs separator weights are separate: `Reference\separator_models\hdemucs\hdemucs_high_trained.pt` (from download.pytorch.org).

Other audio tools outside this folder and `voicegen` (`build_chatter.py`, `captions\asr_second_pass.py`, `cnc3_catalogue.py`,
`process_renegade_always.py`) still use the user cache and were not changed.

## Running

Use the OmniVoice venv, with `-I`:

```
<WORK>\Reference\OmniVoice\.venv\Scripts\python.exe -I cc_extract.py
<WORK>\Reference\OmniVoice\.venv\Scripts\python.exe -I cc_separate.py [--asr-only]
<DEV>\modernization\tools\audio\cabal_cutscenes\run_cabal_v3.bat
```

`run_cabal_v3.bat` runs `cc_v3_prepare.py`, tokenises, trains `exp\cabal_full_v3`, then `cc_v3_gen.py` (which runs
`cc_variants.py` and rebuilds `audio_library\cabal_cutscenes\ab_test\index.html`). Close OmniVoice Studio first.

## Raw CABAL lines (`cc_raw.py`)

The user chose the fine-tune's raw output over any finishing chain. `cc_raw.py` makes, scores, picks and installs those
lines. The account is in `modernization/docs/_triage/done/f22-cabal-raw.md`; the output is in
`modernization/audio_library/cabal_raw_v3` (chosen files, `manifest.csv`, `manifest.json`, `index.html`).

```
python -I cc_raw.py gen --ck 75 --variant p            # raw takes, seeds 11 23 37 53 71 89 (close OmniVoice Studio first)
python -I cc_raw.py gen --ck 75 --variant f --ids A,B  # fallbacks: f speed 1.1, h speed 1.2, g pass 2's comma text; --ck 150 or 250
python -I cc_raw.py score [--shard 0/4]                # deliver, transcribe and measure every take (resumable)
python -I cc_raw.py pick                               # choose a take per line, write the files and the manifest
python -I cc_raw.py verify                             # transcribe the written files again; a take heard differently is marked fragile
python -I cc_raw.py measure                            # comb, spectrum, loudness of the chosen set against the originals
python -I cc_raw.py page                               # index.html (shared player, clips embedded)
python -I cc_raw.py install                            # back up Speech/CABAL files, replace them, update Speech/lines.csv
python -I cc_raw.py verify-installed
```

`python` is `<WORK>\Reference\OmniVoice\.venv\Scripts\python.exe`. Run `pick` and `verify` in turn until
`verify` reports no failure. The script sets `HF_HUB_OFFLINE=1`, so it cannot download anything.

Warning: `voicegen\pass2_build.py --voice CABAL` and `pass2_assemble.py` write the finished pass 2 lines and their
`lines.csv` rows again. Do not run them for CABAL unless the raw lines are meant to be replaced.
