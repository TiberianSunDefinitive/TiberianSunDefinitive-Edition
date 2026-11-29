---
title: Menu background videos cycle through cutscene segments, and the EVA and CABAL logos speak
category: feature
release: 0.2.0
targets:
- type: system
  id: v2-shell
  effect: changed
---

The video behind the main menu's pages changed:
- **Skirmish** plays muted stretches of 8 to 15 seconds from random places in the MP4 cutscenes under `cutscenes\_Upscale`, subfolders included, always another file than the one before. Decoding uses Windows Media Foundation on a thread of its own, so it needs the system's H.264 decoder. Where the folder is missing or nothing plays, the page keeps showing `KILLMECH.VQA`.
- **Campaign** cuts between stretches from the middle (35% to 65%) of the campaigns' intro and first briefing movies. A side's own entry only shows its side's movies.
- **Options** loops its video without a black frame or a pause at the end.
- The feeds cut hard from one stretch to the next, like changing channels, after 4 to 9 seconds, with a brief burst of analog noise (120 to 200 ms, with a few torn bands) over the cut instead of a fade. `[Options] MenuNoise=no` in `SUN.INI` leaves a plain cut.
- MP4 stretches play at the file's own speed up to the cut. They used to play at decode speed (a fast-forward) once five seconds into a stretch.
- Black or flat pictures are not shown: a place to start an MP4 stretch is looked at first and another one is taken, up to eight times, if it is black; a stretch that turns black for ten frames in a row is cut short.

The EVA and CABAL logo at the top of every v2 screen can be clicked, as a hidden easter egg: it gives no sign under the pointer and plays a random line of that side's voice (CABAL for Nod, EVA otherwise) while its bars move. Clicking again plays the next line at once.

The videos now fill the whole feed: the picture is scaled to cover it and the overflow of the longer side is cropped evenly, so there are no black bars and no stretching. A fine scanline overlay (a dark line every 3 pixels at a 2160 pixel high screen, scaled with the screen, with a faint vertical swell of brightness) hides how small the source movies are. It is switched by `[Options] MenuScanlines` in `SUN.INI`, on unless said otherwise. The same overlay and switch now cover the picture of the in-mission "INCOMING TRANSMISSION" window; the window frame, title and buttons are left clean.

A second picture sometimes showed in a corner of the campaign and loading-screen feeds. Movies were drawn into a fixed 640 by 400 area of a shared surface that was never cleared, so a movie smaller than that left the rest of the area as the movie before it had left it. Movies are now drawn at their own size on a cleared surface.

- **World Domination Tour** (main menu page) cuts between stretches of `GDI_FLAG_starlight.mp4` and `GENWIN01_starlight.mp4` from `cutscenes\_Upscale`, with the same noise burst on each cut, black-frame rule, cover scaling and scanlines as the Skirmish feed. If neither file exists the page shows the world map as before.
- **Campaign** (main menu tile and campaign page) rotates through all four campaign openers (Tiberian Sun GDI, Tiberian Sun Nod, Firestorm GDI, Firestorm Nod), the movie shown longest ago first, instead of only the pair for the current rules. Once you move onto a campaign entry, the feed shows that campaign's opener. The openers play from their original movies, muted, with the same cut, noise and scanlines, and no captions.
