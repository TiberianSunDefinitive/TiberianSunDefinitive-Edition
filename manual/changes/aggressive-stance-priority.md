---
title: Aggressive units pick vehicles and defenses before infantry
category: balance
release: 26.11.12
targets:
- type: command
  id: AggressiveStance
  effect: changed
---

A unit on the aggressive stance now ranks what it sees. It attacks vehicles, aircraft and armed structures first, then infantry, then structures that cannot shoot back; within each group it keeps its usual choice by threat and distance. A target its weapon cannot hurt comes last. It scans its whole sight range before choosing instead of taking the first thing found nearby. Other stances and the computer players are unchanged.
