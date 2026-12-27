---
key: NodAdvancedPower
summary: The BuildingType every computer house except one named "GDI" inserts to cover a power shortfall once it can build it.
see_also: ["system:ai-base-building"]
when_omitted:
  kind: value
  value: none
---

The prerequisite test runs against the buildings the house owns at that moment, and failing it falls back to [`NodRegularPower`](/keys/nodregularpower/). Neither the house's tech level nor its [`Owner`](/keys/owner/) bit is consulted, so a type the house could never build itself is still inserted once its prerequisites stand.

With no type named here, `NodRegularPower` answers every shortfall.
