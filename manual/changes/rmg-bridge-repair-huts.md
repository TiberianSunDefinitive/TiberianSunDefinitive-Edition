---
title: Generated maps place bridge repair huts only beside destroyable bridges they serve
category: fix
release: 26.12.15
targets:
- type: system
  id: map-generation
  effect: changed
---

Rural settlements on generated maps no longer place bridge repair huts (`CABHUT`) among their civilian buildings, and urban and compound building pools exclude any structure carrying [`BridgeRepairHut=yes`](/keys/bridgerepairhut/). Bridge passes place a repair hut only on level clear bank ground within the five-by-five repair window of a single intact, destroyable low-bridge span, and nearby structure placement no longer clears low-bridge abutment overlays. Maps generated from some existing seeds differ, and cached previews from older generator revisions are rebuilt.
