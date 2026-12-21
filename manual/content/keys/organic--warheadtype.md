---
key: Organic
scope: warheadtype
label: Warhead organic target classification
summary: Overrides whether a warhead treats targets as organic instead of deriving the flag from a zero steel armor modifier.
when_omitted:
  kind: computed
  note: "Derived from whether the warhead's steel armor modifier equals 0%."
---

Set in a warhead section of `RULES.INI`. Explicitly setting `Organic=yes` or `Organic=no` takes precedence over the steel armor modifier check.

```ini title="rules.ini"
[CustomBioWH]
Organic=yes
Verses=100%,100%,100%,25%,0%
```
