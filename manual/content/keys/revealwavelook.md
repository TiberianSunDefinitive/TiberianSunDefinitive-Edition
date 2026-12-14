---
key: RevealWaveLook
summary: "How the front of a radar scan's reveal wave is drawn."
see_also: ["system:superweapons"]
when_omitted:
  kind: value
  value: "Field"
---

`Ring` draws one thin ring at the front. `Field`, and any value other than `Ring`, draws a wider front line with a band of fainter lines behind it. The front is drawn in the player's colour for the player who fired the scan, that player's allies and observers. It changes only the picture: which cells open, and when, does not depend on it.
