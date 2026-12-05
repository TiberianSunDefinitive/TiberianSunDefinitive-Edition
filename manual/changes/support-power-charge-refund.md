---
title: Give the charge back when a paid support power fails
category: fix
release: 26.12.2
targets:
- type: system
  id: superweapons
  effect: changed
---

A support power call that fails after it was paid for now gives back its charge as well as its credits, in the same share. A raid or seeding craft that leaves the map without firing takes its share of the recharge time off the wait, so a raid none of whose craft fired is ready again; a transport that leaves with passengers aboard gives back their share; a call of which nothing could be sent at all (no craft created, no transport placed) leaves the power ready, and a one-time power is kept. The message says "credits and charge refunded". A power that has finished charging again in the meantime keeps its charge; a unit that is shot down still gives nothing back. Every machine in a network game refunds alike.
