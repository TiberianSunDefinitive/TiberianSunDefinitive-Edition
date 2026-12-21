---
key: AllowedSmudges
scope: tile-controls
summary: "Allowlist of smudge type INI names permitted on morphable cells of this tile set."
when_omitted:
  kind: computed
  note: "No smudge restriction is applied beyond Morphable=yes and placement checks."
---

Comma-separated smudge type INI names matched case-insensitively on every cell under the smudge footprint. An empty list imposes no extra restriction.
