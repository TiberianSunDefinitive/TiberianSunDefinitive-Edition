---
key: Landmine
summary: "Whether the structure acts as a mine triggered by hostile ground vehicles."
when_omitted:
  kind: value
  value: "no"
---

The mine goes off when a hostile ground vehicle comes within [`LandmineRange`](/keys/landminerange/) and takes [`LandmineDamage`](/keys/landminedamage/) off each hostile vehicle in that range. Soldiers, aircraft, structures and friendly vehicles neither set it off nor are hurt, and everything on the ground can pass over it. The mine arms immediately when placed. Its owner, allies and observers can see it. Enemies cannot. A soldier type lays it when its [`MineType`](/keys/minetype/) names it.

## M548 Minelayer

Under Definitive rules, deploy the M548 (`MNLY`) on level, open ground to lay an `ATMINE` in its cell. The cell must allow construction and be clear of bridges and tunnels. A commandeered M548 cannot lay mines.

The M548 carries eight mines in its [`Ammo`](/keys/ammo/) supply. Each successful placement spends one. The anti-tank mine deals 250 damage to each hostile ground vehicle within 0.75 cells.

A [service depot](/keys/manualreload/) refills the M548. A stationary 6x6 Supply Truck (`TRUK`) adds one mine every 30 game frames to each friendly or allied minelayer within three cells, including [soldiers](/keys/mines/). A truck on a bridge can only supply minelayers on a bridge, and one on the ground can only supply those on the ground. An immobilized truck stops supplying mines.
