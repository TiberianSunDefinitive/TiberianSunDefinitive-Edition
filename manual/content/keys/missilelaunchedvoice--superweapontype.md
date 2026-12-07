---
key: MissileLaunchedVoice
scope: superweapontype
label: "Missile launched voice"
see_also: ["system:superweapons", "RechargeVoice", "ChargingVoice"]
when_omitted:
  kind: value
  value: "00-I150"
---

```ini title="rules.ini"
[NukeSpecial]
MissileLaunchedVoice=00-I150
```

Speech entry name or filename stem (resolved via `Vox_From_Name` against the base and extended speech tables) spoken to alert players when an enemy superweapon missile silo launches a missile (`VOX_MISSILE_LAUNCH_DETECTED`, stem `00-I150`, by default). Setting `none` or an unrecognized name stores `VOX_NONE` and silences the launch warning.
