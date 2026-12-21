---
key: AllowedTiberiums
scope: tile-controls
summary: "Allowlist of Tiberium type INI names permitted to germinate on cells of this tile set."
when_omitted:
  kind: computed
  note: "No Tiberium type restriction is applied beyond AllowTiberium=yes."
---

Comma-separated Tiberium INI names matched case-insensitively. When non-empty, untyped germination checks are rejected and only listed Tiberium types may germinate on this tile set.
