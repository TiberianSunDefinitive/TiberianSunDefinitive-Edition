---
title: Computer defenders are not sent against attackers they cannot hurt
category: fix
release: 26.12.14
targets:
- type: system
  id: ai-team-execution
  effect: changed
---

When a computer player answers an attack on its base, it now sends only units whose weapon does at least half its damage against the attacker's armour, so buggies are no longer sent against Titans. If nothing it has free can hurt the attacker, it holds its units at its defensive structures and builds units that are good against the attacker, as it already did after a lost answer. Campaign missions play as before.
