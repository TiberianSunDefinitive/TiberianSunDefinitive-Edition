---
title: Engineers capture allied neutral tech structures and campaign rules honor map flags
category: fix
release: 26.12.4
targets:
- type: system
  id: capture
  effect: changed
- type: system
  id: ion-storms
  effect: changed
- type: key
  id: MCVDeploy
  effect: changed
---

Engineers can now capture capturable tech structures and campaign objective buildings owned by allied neutral or passive houses instead of only repairing them, preventing soft-locks such as ejecting a garrisoned Train Station in GDI mission 3B. Campaign ion storms now hold Definitive air strikes and dropship support powers while the storm is active. Scenario `TechLevel=-1` bans on `LPST` and `MCV` now carry over to Nod's split `NLPST` and `NMCV` types, and campaign missions honor `[SpecialFlags] MCVDeploy=yes` to permit construction yard redeployment where enabled.
