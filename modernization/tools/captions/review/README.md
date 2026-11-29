# Caption review tool

A local browser page for checking and editing the cutscene captions in `Captions\en` against the movies.

## Start

Double-click `modernization\tools\captions\_from_game\Review captions.bat`, or run

```
py -I caption_review.py [--port 8765] [--prepare] [--no-browser] [--captions-root DIR]
```

The server listens on 127.0.0.1 only, from port 8765 (or the next free one), and opens the default browser.
Close its window or press Ctrl+C to stop it. It needs Python 3 (standard library only) and the Topaz Video
`ffmpeg.exe`/`ffprobe.exe` in `C:\Program Files\Topaz Labs LLC\Topaz Video`.

* `--prepare` makes every playable copy and waveform up front, then exits.
* `--captions-root DIR` works on another folder laid out like `Captions` (`en\`, `REVIEW.md`); used for testing.
* `--movie-root`, `--proxy-dir` move the source and proxy folders.
* A **Sound assignment** link under the title opens the sound assignment tool (`Assign sounds.bat`). It follows that tool to a later
  port through `modernization\tools\_running\sound-assign.url`, which each tool writes while it runs (default runs only) and removes on exit.

## Files

| Path | What |
| --- | --- |
| `cutscenes\lossless\<folder>\<NAME>.mkv` | Source movies (FFV1 + FLAC, which browsers cannot play). |
| `cutscenes\_review_proxy\<NAME>.mp4` | H.264 + AAC copy made by `h264_nvenc` (falls back to `h264_mf`) the first time a movie is opened. |
| `cutscenes\_review_proxy\<NAME>.peaks.json` | Audio peaks, 100 a second, for the waveform. |
| `cutscenes\_review_proxy\durations.json` | Movie lengths from `ffprobe`, cached by file size and time. |
| `Captions\en\<NAME>.vtt` | The captions. Saving rewrites the file in the house format: UTF-8, `\n` line ends, `WEBVTT` header, `hh:mm:ss.mmm`, `<v Speaker>` tags. A file that was not edited is written back byte for byte. |
| `modernization\tools\captions\_from_game\_history\<NAME>.<yyyymmdd-hhmmss>.vtt` | Copy of a caption file taken before its first overwrite in each run of the server. |
| `modernization\tools\captions\_from_game\review_status.json` | The "resolved" ticks and notes for `REVIEW.md` entries, keyed `NAME\|time\|n`. `REVIEW.md` itself is never written. Full-review check marks sit under the key `_cues`: `{NAME: {"hh:mm:ss.mmm\|n": {checked, speaker, text, updated}}}`, where `n` counts cues with the same start. A mark counts only while the cue has the same speaker and text. |
| `Captions\speaker_proposals.json` | Read only. Speaker corrections from another tool: a list (or `{"proposals": [...]}`) of `{movie, start, cue_index, current, proposed, reason, confidence}`. `start` may be `hh:mm:ss.mmm` or a number in seconds (or ms). A proposal is tied to the cue starting within 80 ms, else to `cue_index` (0-based, then 1-based) when that cue has the current or proposed speaker. Empty `proposed` means no speaker. Missing file: no proposals. |

Movie names follow the caption files: `INTRO` is `INTR0` in `MOVIES01` and `INTR1` in `MOVIES02`; a movie in several
folders is listed once under the first. A movie without a caption file gets one on its first save; saving with no
cues writes a file holding only `WEBVTT` and deletes nothing.

## Page

Left: movie list with a filter box and "Full review" / "Open review" / "Captioned" / "All". In "Full review" (the
default) each captioned movie shows cues checked of total and the open speaker proposals; in the other modes each row
shows the cue count and the open review entries.

Right, "Check" tab (the full review): every cue in order with a Play button (plays the cue and stops at its end), its
start time (click to jump), a speaker dropdown (known names from Captions/README.md, every name in `en\*.vtt` and in the
proposals, "(no speaker)", "Other name..." for free text), the text, and a "checked" box. A proposal shows under its cue
with reason, confidence and a "Use" button; it is applied only by that click (or `Y`), and written only on save.
Proposals that match no cue are listed at the top. Check marks are sent to the server at once (`PUT /api/checks/<NAME>`
with every cue's start, speaker, text and checked flag); speaker and text edits wait for Save. Keys: `Enter` next cue
and play, `P` replay, `A` accept (check, next, play; `Alt+A` in a text box), `C` toggle checked, `Y` use proposal, `U`
next unchecked.

Centre: the video with the current cue drawn bottom centre as the game draws it (speaker names
optional), the waveform with cue blocks (drag an edge to retime), speed 0.5 to 1.5, loop the selected cue, and the
edit buttons. Right, "Cues" and "Review list" tabs: the cue table (start, end, speaker with the README names offered, two-line text, check flags)
and the REVIEW.md entries for the movie with jump-to-time, a resolved tick and a note.

Press `?` in the page for the keys. Checks flag a line over 42 characters, more than two lines, reading speed over
17 (yellow) or 30 (red) characters a second, a cue under 0.6 s or over 8.7 s, overlap or wrong order, an end past the
movie, and a speaker name over 24 characters (the game cuts it). They never block saving. Save refuses only what the
engine would drop or misread: an end not after the start, no text, a blank line or `-->` in the text, `<` or `>` in a
speaker name.

The server checks every movie name against the list of known movies, writes only inside `<captions root>\en`,
`_history` and `review_status.json`, and answers only requests whose `Host` (and `Origin`, when sent) is 127.0.0.1 or
localhost.
