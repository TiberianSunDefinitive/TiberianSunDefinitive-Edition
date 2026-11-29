---
title: Size waves by the body of water and make rivers flow
category: feature
release: 26.11.19
targets:
- type: system
  id: ion-storms
  effect: changed
---

In the GPU world view the map's water is now read once, when the map loads, and its look follows what each stretch of water is. Streams, rivers, ponds, lakes and open sea sit on one scale from narrow to wide: small water shows short low ripples, in a storm too, a lake gets modest waves and open sea keeps the full effect (calm open water looks as before). Narrow river-like water now has a current. It runs toward a waterfall and quickens into its lip, away from the foot of a fall, or into the larger water it opens onto; a river with none of those drifts gently along its length in a fixed direction, and a ring-shaped moat or an unclear channel stays still. Ripples and foam streaks drift with the current and the wind never turns it back. Lakes and open sea have no current. It changes only what is drawn.
