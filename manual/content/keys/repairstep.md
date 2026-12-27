---
key: RepairStep
summary: The strength one repair step restores to a structure, vehicle or aircraft.
see_also: ["system:repair"]
when_omitted:
  kind: value
  value: "5"
---

Every path that repairs something other than an infantry adds this many strength points per step: the wrench on a structure, and a service depot working on a vehicle or an aircraft. Infantry use [`IRepairStep`](/keys/irepairstep/) instead. It is also what a vehicle regains from each [Tiberium healing](/systems/repair/#self-healing) tick.

The same value sits inside the credit price of a step, as the number of steps a full repair is divided into. Raising it therefore makes each step larger, rarer in count and dearer, leaving the credits spent on a full repair roughly where they were; [the cost of one step](/systems/repair/#the-cost-of-one-step) works the arithmetic through.

A value larger than the `Strength` of the object being repaired restores it in one step, at [`RepairPercent`](/keys/repairpercent/) of its raw cost.

:::caution[A value of zero charges a structure without mending it]
With `0` the wrench restores nothing and every step is still charged. A service depot restores one strength point per step instead.
:::
