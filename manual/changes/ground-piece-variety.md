---
title: Mix generated pieces in with the stock sand transition tiles
category: feature
release: 26.12.2
targets:
- type: key
  id: BlendGround
  effect: changed
---

With Blend ground tiles on, about a third of the cells that hold a stock sand transition tile draw a piece generated from the same masks as the new ground sets instead of the hand-painted one, so the border of a sand patch repeats less. Which cells do is fixed by map position. The map keeps its stock tiles: only the picture changes, and the classic view and Blend ground tiles off draw as before.

`LATGEN.INI` lists the stock sets treated this way (a family with `Stock=`) and the share of cells (`Share=`, percent).
