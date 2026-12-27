---
title: List a packet map without a description under its section name
category: fix
release: 26.12.20
targets:
- type: key
  id: Description
  scope: map-packets
  effect: changed
---

A map in a `.PKT` list whose section has no `Description=` is listed under the name of the section instead of a blank line.
