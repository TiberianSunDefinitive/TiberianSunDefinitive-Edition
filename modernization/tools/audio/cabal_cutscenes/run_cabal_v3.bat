@echo off
rem Folders: SUN_DEV_DIR and SUN_WORK_DIR (modernization\paths.json names them; today both are C:\Westwood\SUN).
if not defined SUN_DEV_DIR set SUN_DEV_DIR=C:\Westwood\SUN
if not defined SUN_WORK_DIR set SUN_WORK_DIR=C:\Westwood\SUN
rem cabal_full_v3: tokenise the v3 list, fine-tune exactly like cabal_full_v2, generate the five test lines, refresh the A/B page.
rem Needs the Hugging Face models the v2 run used (k2-fsa/OmniVoice, eustlb/higgs-audio-v2-tokenizer; Systran/faster-whisper-small.en
rem for the transcript check). They are kept in the project, in %SUN_WORK_DIR%\Reference\voice_models (HF_HOME below),
rem not in the user's Hugging Face cache; anything missing there downloads into that folder on first use. See README.md.
rem Close OmniVoice Studio first. About 4 minutes of training on the RTX 4090 (v2 log), plus tokenising and generation.
setlocal
set HF_HOME=%SUN_WORK_DIR%\Reference\voice_models
set HF_HUB_DISABLE_TELEMETRY=1
set OMNI=%SUN_WORK_DIR%\Reference\OmniVoice
set PY=%OMNI%\.venv\Scripts\python.exe
set CC=%SUN_DEV_DIR%\modernization\tools\audio\cabal_cutscenes
cd /d %OMNI% || exit /b 1
set PYTHONPATH=%OMNI%

"%PY%" -I %CC%\cc_v3_prepare.py || exit /b 1
rem extract_audio_tokens writes data.lst two levels above the shard pattern, so the shards go in tokens/%%S/shards and the
rem manifest lands at tokens/%%S/data.lst, where configs/data_cabal_v3.json looks for it.
for %%S in (train dev) do (
  "%PY%" -m omnivoice.scripts.extract_audio_tokens --input_jsonl data/cabal_v3/%%S.jsonl ^
    --tar_output_pattern data/cabal_v3/tokens/%%S/shards/shard_%%06d.tar --jsonl_output_pattern data/cabal_v3/tokens/%%S/shards/shard_%%06d.jsonl ^
    --nj_per_gpu 1 --loader_workers 0 || exit /b 1
)
"%PY%" -I %CC%\cc_v3_prepare.py --fix-manifests || exit /b 1
"%OMNI%\.venv\Scripts\accelerate.exe" launch --num_processes 1 --num_machines 1 --dynamo_backend no ^
  -m omnivoice.cli.train --train_config configs/train_cabal_full_v3.json --data_config configs/data_cabal_v3.json ^
  --output_dir exp/cabal_full_v3 || exit /b 1
"%PY%" -I %CC%\cc_v3_gen.py || exit /b 1
echo Done. Open %SUN_DEV_DIR%\modernization\audio_library\cabal_cutscenes\ab_test\index.html
