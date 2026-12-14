---
title: Skirmish replays restore full match setup and commanders send text chatter
category: feature
release: 26.12.15
targets:
- type: system
  id: ai-team-production
  effect: changed
- type: key
  id: AIChatter
  effect: added
---

Skirmish recordings now append a versioned `REC2` metadata block carrying the build identifier, session type, `GameOptionsType` settings, player and computer seat lists (side, difficulty, style, start position, colour, and commander choice), and pre-match commander profile expectations. Playback restores that exact setup without reading or writing `COMMANDERS.INI`, refuses recordings from a mismatched build with a clear error message, and still accepts legacy recordings without the `REC2` tag.

Computer commanders on new skirmish seats now send occasional text-only in-game chatter and taunts (`[Commander Name]: <line>`) in their house colour, tailored to GDI or Nod, AI style, situational events (including profile-aware openings when cross-match memory is active), and guarded by per-house cooldowns, a global spacing gap, a per-house cap, and a non-repeating history buffer. The `"AI text chatter"` toggle under Gameplay options (`[Options] AIChatter=yes`) turns it on or off per profile, with zero voice-over audio and zero effect on simulation state; classic seats and campaign missions emit none.

The Stage 9B second-base expansion gate also adds `[AI] AISecondBaseMinFrame=12000`, anchors expansion structures on `ExpandCenter`, and sets `AIFirstWaveBalanced` to `11000`.
