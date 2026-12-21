---
key: TransformRequiresFullCharge
scope: unittype
summary: "Requires a full Mobile EMP charge gauge before a `TransformsInto` vehicle can transform."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, both the deploy cursor and deploy execution refuse transformation until `Charge >= MaxCharge` or while immobilized.
