---
title: Tell both sides of a spy's theft
category: feature
release: 26.12.17
targets:
- type: system
  id: capture
  effect: changed
---

With `[General] SpyEffects=yes`, a spy that steals credits from a refinery or silo now also puts a message on screen: the victim reads "Credits stolen." and the spy's owner "Enemy credits stolen." Before, both only heard it. EVA and CABAL speak the same words in place of "Warning: funds stolen." and "Enemy funds acquired." The amount taken is unchanged.
