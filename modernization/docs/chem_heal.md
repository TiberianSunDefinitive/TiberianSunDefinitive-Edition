# Chem spray heals Tiberium lifeforms

User request (batch 4): "Chemspray spray heals tiberium friendly units. Range should match flame tank."

## Rules

| Key | Section | Engine default | Definitive (YRPARITY.INI) |
|---|---|---|---|
| `TiberiumFriendlyHeal=` | warhead | `0` (off) | `[Chemical] TiberiumFriendlyHeal=100%` |
| `Range=` | weapon | — | `[ChemSpray] 4.25` (was 3), `[EliteChemSpray] 4.25` (was 3.5) |

The YRPARITY.INI `[Chemical]` block also restates `Verses=150%,60%,100%,25%,5%` (the firestrm.ini values). It has to:
the overlay is read as an INI of its own, and `WarheadTypeClass::Read_INI` sets every armor to 100% for a section that
has no `Verses` key. Keep the two lines in step if the warhead's `Verses` ever change.

`TiberiumFriendlyHeal` accepts a percentage (`100%`) or a fraction (`1.0`); negative values read as 0. 4.25 is the
`Range` of `[FireballLauncher]`, the flame weapon of the Flame Tank (`FLMTNK`) and the Devil's Tongue (`SUBTANK`). The
Classic and CnCNet rulesets never read YRPARITY.INI, so the warhead keeps its normal damage and the old ranges there.
Warhead types are rebuilt for every match (`RulesClass::Process`), so a Definitive match does not leave the value
behind for the next one.

The only weapons using the `Chemical` warhead are `ChemSpray` and `EliteChemSpray`, both on the Chem Spray Infantry
(`WEEDGUY`).

## Who counts as Tiberium-friendly

`TechnoClass::Is_Tiberium_Friendly`: the type has `TiberiumHeal=yes`, or the object is infantry whose type has
`TiberiumProof=yes`, or the object has the veteran ability `TIBERIUM_HEAL` or `TIBERIUM_PROOF`. No list is hard-coded.
With the current rules that is: Mutant, Mutant Soldier, Mutant Sergeant, Umagon, Ghost Stalker, Tratos, Oxanna, Mutant
Hijacker, Cyborg, Cyborg Commando, Cyborg Reaper, Huey, Elite Cadre, Chem Spray Infantry, Tiberian Fiend, Baby and
Adult Visceroid, Tiberium Floater and Core Defender. Nod's cyborgs are on the list because the stock rules mark them
TiberiumProof and TiberiumHeal, so chem troopers heal them too.

## Behaviour

- Damage: in `TechnoClass::Take_Damage`, an unforced positive hit from a warhead with `TiberiumFriendlyHeal > 0` on a
  living Tiberium-friendly object becomes a heal of `Modify_Damage(damage, armor, distance) * TiberiumFriendlyHeal`.
  Armor `Verses`, splash falloff, `MinDamage`/`MaxDamage` and the prone multiplier (applied earlier by
  `InfantryClass::Take_Damage`) all count; house armor bias and veteran armor do not. The heal goes through the normal
  negative-damage path, capped at full strength. Everything else in the spray takes damage as before, friendly
  infantry included. The heal does not touch house anger (a negative amount would let an enemy spray a computer
  house's anger at it away).
- Owner does not matter: an enemy mutant or cyborg caught in the spray is healed as well. That is the trade-off.
- Manual order: with a chem trooper selected, the cursor over a hurt allied Tiberium-friendly object shows the heal
  cursor; the click is an ordinary attack order (the existing event). Once the target is at full health the trooper
  stops firing (`InfantryClass::Can_Fire`) and lets the target go (`InfantryClass::Firing_AI`), so it returns to guard
  and can pick the next one. An explicit attack order on an enemy of that kind still fires (and heals it).
- Guard and area guard: target scans (`Evaluate_Cell`, `Evaluate_Object`) accept hurt allied Tiberium-friendly objects
  as targets and reject enemy ones, so guarding troopers heal friends and leave enemy mutants and cyborgs alone.
- No retaliation against a Tiberium-friendly attacker (`Is_Allowed_To_Retaliate`).
- Computer players keep a Tiberium-friendly ally as a target (`TechnoClass::AI` normally drops allied targets; both
  of its checks ask about the target as it is at that moment, since the mission run in between can change it).

The heal cursor, the stop at full health and the release of a healed target are infantry code. A vehicle given such a
warhead would heal on guard but has none of the three.

The healer test (`TechnoClass::Is_Tiberium_Healer`) looks only at the current primary weapon (elite swaps included).

## Saves and sync

`WarheadTypeClass::TiberiumFriendlyHeal` is in the warhead CRC and is saved from format `0x00020D`
(`SaveFormat_TiberiumHeal` in saveload.cpp). Saves older than that read it from the ruleset the save was played on
after the load (`Get_All`). Every decision reads only synced state: rules, object strength, ownership, alliances.

Built, not run.
