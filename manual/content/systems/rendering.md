---
title: Object colours and flags
summary: "Settles which paint colour a neutral object takes and when a structure flies a tech flag."
category: rendering-presentation
keys: []
related:
  - type: system
    id: capture
---

Only unarmed civilians take a paint colour of their own in place of the neutral house colour: infantry with `Civilian=yes`, unarmed vehicles with `Commandeerable=yes`, and train cars. Mutants, armed units and any other soldier or vehicle that belongs to a neutral or special house keep the house colour. The colour is chosen from the object's ID, so it does not use the synchronised random numbers and does not change a save.

A capturable tech structure flies its holder's flag. The flag stands on the ground at a corner of the structure's foundation. When the structure's `Owner=` names only neutral or civilian houses, such as the Abandoned War Factory, it still flies the flag; ordinary civilian buildings, bridge repair huts, military structures and types a faction builds show none. A captured Tech Hospital, Tech Mech Bay, Mutant Hovel or Civilian Array also takes its owner's colour on the roof outline, the way a garrisoned building does. A structure no player holds keeps its neutral flag and its own colours. A neutral or special house that holds a garrison in an ordinary building flies no roof flag. The decision is read from the rules each time and is not remembered across games.
