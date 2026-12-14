---
title: Computer players adapt to what beats them during a match
category: feature
release: 26.12.15
targets:
- type: system
  id: ai-team-production
  effect: changed
---

In skirmish and network matches, a computer player now adapts during the match to what it has seen of you, and forgets it again when you change what you do. Losing units to aircraft, infantry, vehicles or defences makes it pick more of the teams that answer that kind (more anti-air after losses to aircraft, for example), at most half as often or twice as often as before; the teams it picks less often are the ones that answer it worst and give up as much as the others gain, so how often it attacks or builds defence teams does not change. When its base is attacked from one side again and again, its idle defenders wait toward that side, and once what came that way was worth more than a tower it builds a tower toward it (two at most). When two of its waves died after crossing the same bridge or tunnel, the next wave takes another crossing if one is not much longer, or else leaves a little later. Within your base its waves aim at the spot it has seen least guarded. After two attacks on its base, a wave due to leave around the time the next attack is expected stays home until that time has passed. Losses to units that cloak, such as the Stealth Tank, once worth more than a Mobile Sensor Array, make it build one and set it up in the middle of its base (it needs a radar, and keeps one at a time). Everything it learned fades after a few waves or attacks on it without such losses, and each match starts afresh. The level sets how fast it learns: Easy at a quarter of the speed, Medium at half, Hard at full speed. The score screen names its first two adaptations, such as "Adapted: more anti-air after 6 losses to aircraft". Campaign missions play as before.
