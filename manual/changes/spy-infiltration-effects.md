---
title: Give spy infiltration RA2-style effects
category: feature
release: 0.2.0
targets:
- type: system
  id: capture
  effect: changed
- type: format
  id: save-games
  effect: changed
---

With `[General] SpyEffects=yes`, an `Agent=yes` soldier such as the Chameleon Spy that infiltrates an enemy structure also blacks out the owner's radar for `SpyRadarBlackout` frames at a radar, cuts the owner's power output to zero for `SpyPowerBlackout` frames at a power plant, and takes `SpyMoneyStealPercent` of the owner's money, at most `SpyMoneyStealMax` credits, at a refinery or silo. The spy's allies share its intelligence, and a selected spied structure lists its production progress, the owner's money, its super weapon's charge time and any running blackout. There is no technology theft. The code default is `no`; the Definitive rules turn it on (675 and 450 frames, 50%, 5000 credits). The Classic and CnCNet rulesets are unchanged. Saves carry the rule values and each house's blackout end frames; older saves take the values from the ruleset they were played on.
