---
title: Vehicles queue beside a busy service depot
category: feature
release: 26.11.8
targets:
- type: system
  id: repair
  effect: changed
---

Under the Definitive rules, vehicles sent to a service depot that is busy no longer crowd the cell next to its pad.
Each takes its own waiting cell near the depot, kept clear of the pad and the ring of cells round the depot, and the
vehicle nearest the depot (the lower ID on a tie) takes the pad when it is free. A repaired vehicle drives out as before
and the next goes in. No shift-click is needed for a group or for vehicles ordered one after another. A vehicle given
any other order leaves the line. Vehicles that cannot drive to the depot's movement zone keep the old behavior.
This changes the simulation under the Definitive rules and needs no new save stamp.
