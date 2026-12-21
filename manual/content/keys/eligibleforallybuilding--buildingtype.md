---
key: EligibleForAllyBuilding
scope: buildingtype
label: Ally build proximity override
summary: Tri-state override controlling whether mutual allies can place buildings adjacent to this structure when Build Off Ally is enabled.
see_also: ["BaseNormal"]
when_omitted:
  kind: computed
  note: "Allows mutual allies to build off ConstructionYard=yes and BaseNormal=yes structures."
---

Read from the building type's `RULES.INI` section. Applies only when `BuildOffAlly=yes` in a non-campaign match between mutually allied houses and the structure is not occupiable. `yes` permits adjacent allied placement, `no` denies it, and omitting the key allows construction yards marked `BaseNormal=yes`.

```ini title="rules.ini"
[GAPOWR]
EligibleForAllyBuilding=yes
```
