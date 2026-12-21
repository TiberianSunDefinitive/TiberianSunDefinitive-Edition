---
key: IronCurtainPriorityTarget
scope: aircrafttype
summary: "Automatically triggers a house's ready Iron Curtain before unforced damage drops this object to `ConditionYellow` or below."
when_omitted:
  kind: value
  value: "no"
---

When set to `yes`, incoming positive unforced damage that would reduce health to `ConditionYellow` or below activates the owning house's Iron Curtain if the house has completed recharge, full power, and an active listed building from `IronCurtains`. The hit is blocked and the house's recharge restarts. Applies to human and computer houses alike.
