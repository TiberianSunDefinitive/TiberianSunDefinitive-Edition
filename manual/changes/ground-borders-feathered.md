---
title: Draw soft, irregular borders between kinds of ground
category: fix
release: 26.11.24
targets:
- type: key
  id: BlendGround
  effect: changed
---

Blend ground tiles no longer replaces the transition tiles of grass, sand, rough ground and the Firestorm crystal and blue mold ground with their plain tile. That replacement stamped whole cells of grass or rough ground where the map holds a piece that is mostly dirt, which gave straight diamond edges, stair-steps, dark rough blotches and hard corners where three kinds of ground meet.

With the option on, the game now works out where each kind of ground lies from the painted tiles, smooths that over about one cell, and redraws the borders from it. A border of sand or rough ground no longer follows the cell grid: a stair of half-cell steps becomes one line through the middle of its steps, bent by a slow pattern fixed to the map and broken into an irregular, blotchy fringe a few pixels deep. Sand lying directly against rough ground, or any two of these grounds side by side, gets the same kind of border as either has against dirt, and where three or four meet each takes its share of the corner.

Every patch keeps about its area, including strips too thin to survive the smoothing. Grass, crystal and blue mold ground keep their painted fronds, notches and holes: their outline is smoothed only where it already runs close to the painted one. A patch of these three under about two cells is drawn exactly as painted, and one up to about four cells keeps part of its painted picture. Sand and rough ground are always redrawn, so a lone tile of either is a soft blob and not a diamond. Inside a patch the classic art is drawn untouched.

The darker or lighter rim the transition tiles are painted with is measured from them and laid along the new border in blotches that come and go, not as an even band. Sand, rough ground and dirt are drawn slightly toward each other's tone at their borders only. Rough ground has a slow variation in brightness and warmth several cells wide, at most six percent, which now grows from nothing at the edge of a patch, so it has no outline of its own.

A slope, cliff, shore, road or pavement cell is never redrawn. Where its art is not sand, grass or another of the blended grounds, the patch beside it draws back from it as if it were dirt, so a patch does not end in a straight cell edge at a cliff foot, and its border there is bent and broken up like any other. A cell whose art looks like one of the blended grounds, such as a sandy shore or a slope of rough earth, is treated that way by sand and rough ground when it is not their own: sand beside a row of rough slopes draws back from all of them alike and its edge is one line. The ground the cell looks like runs up to it, as every ground does beside water and the map's edge.

Patches are the size the map's tiles give them, which is smaller than the stamped patches of the earlier blend. Plain dirt also has a faint variation in brightness a few cells wide, at most four percent. In the snow theatre rock and grey ground, whose transition tiles are painted as wide soft fades, keep their painted picture. Where rough snow lies beside rock or open grey ground it now runs up to the painted rock: it no longer stops short of a strip of plain snow on its own side, and inside the rock's cells it takes the part of each pixel the rock is not painted on. Grey transition tiles are road tiles and stay as painted. With the option off the classic picture is drawn. It changes only what is drawn: maps, saves and the simulation are untouched.

With Blend ground tiles or Ground variation on, grass and tree movement in the wind depend on game time alone, so two identical benchmark runs draw identical ground. With both off they move as before.
