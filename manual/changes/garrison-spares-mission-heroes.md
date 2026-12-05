---
title: Mission heroes leave a garrison alive
category: fix
release: 26.12.1
targets: []
---

In campaign missions, a mission-critical soldier inside a garrisoned building no longer dies with
it. Mission-critical means a soldier on the player's side whose death a mission trigger watches,
such as Umagon, or any soldier of a second house the mission gives the player, such as the
mutants. When the building is destroyed, even by a scripted destruction, when an enemy assaulter
breaches it, or when it falls to red health, these soldiers are put out, in the nearest free cell
if the cells next to the building are blocked. A hit on the building that would kill one of them
inside leaves it on its last point and puts it out. Other occupants are treated as before.
