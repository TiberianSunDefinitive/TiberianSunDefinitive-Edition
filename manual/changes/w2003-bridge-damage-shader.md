---
title: Cumulative bridge segment stress/scorch, material damage shaders, spall trickle, and CABHUT repair reset
category: feature
release: 26.12.9
targets:
  - type: key
    id: DamageDetail
    effect: changed
  - type: system
    id: gpu-world-view
    effect: changed
  - type: system
    id: destruction-and-debris
    effect: changed
---

Adds persistent render-only cumulative damage across concrete, steel rail, and wooden low bridges (`damagelook.h`, `damagefx.cpp`, `combat.cpp`, `fs_gpusprite.sc`, `fs_cfx.sc`):

- **Cumulative segment stress, scorch, and neighbor spread**: `BridgeAccumTable` tracks per-segment stress and blast scorch per canonical span (`Resolve_Bridge_Segment`), attenuates incoming hits by warhead armor modifiers (`Warhead_Bridge_Weights`), spreads damage into `+-1`/`+-2` longitudinal spans and bridge heads/middle piers (`BRIDGE_NEIGHBOR_STRESS_1/2`), and boosts stress/scorch on cells bordering destroyed gaps (`Gap_Edge_Boost`).
- **Concrete, steel, and wood damage shaders**: updates `fs_gpusprite.sc` and `fs_cfx.sc` (`Pack_Bridge_Cue`, `Bridge_Material`) with concrete spalling/exposed rebar (`BRIDGE_STYLE_HIGH`), warped steel girders, rivets, and heat-rust blistering (`BRIDGE_STYLE_RAIL`), and split plank grain and char (`BRIDGE_STYLE_LOW`).
- **Underside spall trickle and `CABHUT` repair reset**: heavily stressed suspended spans (`Stress > 0.45`) periodically shed falling spall, wood splinters, or hot rail embers below deck with water impact ripples (`Draw_Bridge_Trickle`), and rebuilding a span via `CABHUT` (`DamageFX::Bridge_Built`, `Reset_Bridge_Span_State`) clears accumulated stress, scorch, and trickle across the span.
