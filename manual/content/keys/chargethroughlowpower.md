---
key: ChargeThroughLowPower
summary: Lets a charging defense keep charging and firing while its house is short of power.
see_also: ["system:power", Charges]
when_omitted:
  kind: value
  value: "yes"
---

Under the Definitive rules, a structure whose primary weapon has [`Charges=yes`](/keys/charges/) charges while it has a target and is switched on, whatever its house's power. A structure that is [`Powered=yes`](/keys/powered/) and draws power is still out of service during a shortage and cannot fire, but it keeps a charge it already holds and can fire it once power returns. In the stock rules this keeps the `AAOB` and `CROB` obelisks firing. `no` requires full power to charge, as the original game does.

The original rules always require full power and ignore this key. Every machine in a network game reads the value from the same rules.
