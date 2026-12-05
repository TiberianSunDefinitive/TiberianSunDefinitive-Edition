---
key: HoverInPlace
scope: aircrafttype
label: Hover in place after a move
when_omitted:
  kind: value
  value: "no"
  note: The aircraft lands where a move order ends, or flies home to its pad when it is idle in the air.
---

With `yes`, an armed aircraft stops in the air where a move order ends and guards from that spot: it attacks what comes in range and then holds its height again. Once its ammunition is spent it flies home to rearm as before. A move to a pad or repair bay still lands it there, and an unarmed aircraft, a reinforcement or support craft and an aircraft steered by a computer team keep their usual behaviour. No stock aircraft sets it.
