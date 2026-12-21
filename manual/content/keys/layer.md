---
key: Layer
summary: "Display layer override for unattached animations."
see_also: ["Surface", "ZAdjust"]
when_omitted:
  kind: inherited
  note: "Uses Surface=yes for ground layer or air layer otherwise."
---

Accepts `underground`, `surface`, `ground`, `air`, or `top` (case-insensitive, surrounding ASCII whitespace trimmed) on an animation type in `ART.INI`. Unrecognized values leave the prior layer setting intact.

Applies only to unattached animations; attached animations stay in the ground layer and restore the configured override on detach. Initial flight level applies only when the effective unattached layer is `air` or `top`.
