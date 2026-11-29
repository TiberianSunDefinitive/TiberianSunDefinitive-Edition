# Publish a release to the private GitHub repository

One command makes ONE new commit on the staging repository (`C:/Westwood/SUN-dist/_github-staging`, remote `origin` =
`TiberianSunDefinitive/26.11.25`) and, with `-Push`, pushes it:

```powershell
powershell -ExecutionPolicy Bypass -File C:/Westwood/SUN-dev/modernization/tools/publish/sync_published.ps1 `
    -Engine <engine commit or branch> -Subject "Release 26.11.26" -Push
```

Leave out `-Push` to look at the commit first (`git -C C:/Westwood/SUN-dist/_github-staging show --stat`), then push
it by hand with `git -C C:/Westwood/SUN-dist/_github-staging push origin main` (plain push, never forced).

## What the tree of the commit is

- The engine tree at `-Engine` in `C:/Westwood/SUN-dev/OpenTS-src`, with its own blobs (no end-of-line conversion;
  the bgfx submodule pointer stays a pointer). Merge the release into the engine branch first.
- The project files chosen by `select_files.py` (rule below).
- The files of `overlay/`: `NOTICE.md`, the two licence texts, the README of `modernization/` and `game/`, the
  `.gitignore` of `modernization/`, and the "Projects credited" section appended to `THIRD_PARTY_NOTICES.md`.

Rule of `select_files.py` (derived from the first publication; the rule reproduces its 777 project files, plus
this folder):

- `modernization/`: the seven top-level scripts and `paths.json`; the folders `include ini package shaders src tests
  bench docs tools`, and `assets/abandoned` (documents only). Text and source kinds only (`.py .txt .md .ps1 .cpp
  .json .hpp .inc .ini .bat .html .csv .hlsl .tsv .patch .awk .c .h .vtt`), no file over 50 MB, `docs/` documents
  only (no sub-folders), `tools/upscale` top-level files only.
- Never, at any depth: `__pycache__ node_modules results snapshots _out raw staged work _cache _work _from_game
  _history _downloads ComfyUI Piper models venv build out dist`, `*.log *.bak *.orig _tmp_* *.pyc`, `SUN.INI*`,
  `commitmsg.txt`, `tools/mix/ini/*`, `tools/crashcatch.py`, `tools/hangwatch.py`.
- `game/`: `EXPAND99/*.INI` (from `game-src`), `Captions/en/*.vtt` and the index, `Shell/*.txt`, `Cameos/*.json`, and
  `CNCNET.INI SNIPER.INI MUSCHAIR.INI TACITUS.INI` of the game folder.
- `exclude.txt`: files left out because an earlier scan hit them (a personal path, a stock file name).

If a file of the previous commit is no longer found by the rule (its source was moved or deleted), the script lists
it; it stays in the tree only with `-CarryMissing`.

## The denial scan

`denial_scan.py` runs on the finished tree before anything is committed. A hit (listed by class and file, never
by the text found) stops the script with exit code 2 and no commit. Classes: the owner's name forms, the old
project name, the Windows profile and machine names, the player handle and profile name, Discord ids (the
application id in `code/discordrpc.h` is allowed by the owner's decision), user paths, tokens and keys, binary
and stock file kinds, forbidden file names. The owner's name forms are read at run time from
`docs/_triage/authorless-survey.md` (and the other files named in the script); they are not written into any
file. Not repeated: the SHA-256 comparison with the stock archives of the first publication.
To clear a hit, fix the file at its source or add its path to `exclude.txt`, then run again.

## Files

`sync_published.ps1` (the command), `select_files.py` (the rule), `exclude.txt`, `denial_scan.py`, `overlay/`.
Python is run as `py -I`. The commit identity is `Tiberian Sun Definitive Edition <noreply@localhost>`; the subject is
one line of at most 72 characters and the commit has no body and no attribution.
