---
title: Light tower pools stay smooth across rough ground without a base glow
category: fix
release: 26.11.27
targets:
- type: system
  id: gpu-world-view
  effect: changed
---

In the GPU world view, light tower pools blended cone projection smoothly into view-plane sampling across shallow terrain height steps so uneven ground no longer cuts straight edges through the beam pool, and tower marker animations (`GASPOT_A`) no longer throw a ground patch from the tower base.
