---
key: EngineerDamage
summary: Fraction of a structure's maximum strength dealt per engineer attack under Multi-Engineer.
see_also: ["system:capture", "EngineerCaptureLevel"]
when_omitted:
  kind: value
  value: "0.3333333"
---

When Multi-Engineer is active outside campaign games and the target structure's health ratio exceeds [`EngineerCaptureLevel`](/keys/engineercapturelevel/) (and is not indestructible), `EngineerMulti::Damage_Amount` deals `floor(MaxStrength * EngineerDamage)` forced `C4Warhead` damage, capped so the structure's remaining strength stays at or above half of `EngineerCaptureLevel * MaxStrength`. Defaults to `1/3` (`EngineerMulti::DEFAULT_DAMAGE`).

When `FIRESTRM.INI` supplies its unused `(EngineerCaptureLevel=1.0, EngineerDamage=0.0)` pair, `EngineerMulti::Normalize_Firestorm_Defaults` restores the pre-Firestorm values.
