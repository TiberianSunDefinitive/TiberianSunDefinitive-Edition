---
title: Add campaign IntroMovie support and dual-side menu intro sequence
category: feature
release: 26.12.18
targets:
- type: key
  id: IntroMovie
  effect: added
---

Campaign sections in `BATTLE.INI` accept optional `IntroMovie=` for the first briefed mission regardless of `CD`, keeping the `INTR0.VQA`/`INTR1.VQA`/`INTRO.VQA` fallback for `CD` values `0` and `1`. The main menu intro plays both distinct available side intros before `SIZZLE1.VQA`.
