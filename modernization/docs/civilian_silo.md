# Civilian Silo (`CASILO`, `CASILOS`, `CASILOW`, `CASILON`)

## Concept and Role

The Civilian Silo brings the 1997 Westwood Tiberian Sun concept illustration (`R. JAM '97`) into the Definitive ruleset (`YRPARITY.INI`) as a neutral, engineer-capturable tech structure across Temperate, Pacific Northwest, and Snow maps:

- **Geometry and Base Styling**: Six radial faceted glass storage pods half-filled with green Riparius Tiberium and a bright yellow-green meniscus surround a stepped central ribbed core beneath a 12-segment circular roof disc, connected by a teardrop roof manifold and overhead transfer pipe to an 18-slot flared circular intake hopper on a weathered concrete slab (`3x2` / `2x3` cells at `5.8 m/cell`).
- **Four Orientations, One Tech Role**:
  - `906=CASILO` (`Image=CASILOE`, `2x3`, matching the exact camera angle of the `R. JAM '97` illustration)
  - `907=CASILOS` (`Image=CASILOS`, `3x2`)
  - `908=CASILOW` (`Image=CASILOW`, `2x3`)
  - `909=CASILON` (`Image=CASILON`, `3x2`)
  All four types share `RMGTech::Role_Of` key `6` (`Setting::Tiberium`), so random map generation treats them as a single tech-structure role placed beside a Tiberium field clear of civilian buildings (falling back to `Setting::Standalone` on maps without Tiberium) without diluting other tech roles.

## Gameplay Rules

- **Capacity and Pre-Stored Cache**: `Storage=120` (`$3,000` Riparius capacity, twice a stock `GASILO`), `PipScale=Tiberium`, `MaxPips=6` (one green pip per radial glass pod). When placed for a neutral or civilian house by `MapGeneratorClass::Generate_Tech_Structures` or `BuildingClass::Read_INI`, `RMGTech::Initial_Tech_Silo_Bails` pre-stocks `Storage / 2` (`60` bails = `$1,500`, 3 of 6 green pips) before `Unlimbo` so `House->Tiberium` stays in exact sync and `Load_Game` never re-seeds spent storage.
- **Engineer Capture**: Capturing the structure (`Capturable=yes`, `NeedsEngineer=yes`, `TechBuilding=yes`, `Unsellable=yes`, `Power=0`, `BaseNormal=no`) transfers its remaining stored bails and `120`-bail storage capacity directly to the capturing house via `TechnoClass::Captured` (`Tracking_Active_Remove` / `Tracking_Active_Add`), and raises the tech flagpole at the right foundation corner in the owner's house color.
- **Destruction**: `Explodes=yes` (`Strength=600`, `Armor=concrete`). Destroying a Civilian Silo while bails remain inside triggers `BuildingClass::Explode`, scattering the remaining Riparius Tiberium onto surrounding cells (`1..3` cells) and dealing stored-Tiberium collateral blast damage.

## Art, Rendering, and Material Pipeline

Built with the reusable Blender 3.6 Cycles kit in `modernization/tools/concepts_material/`:

- `cmcommon.py`, `scene.py`, `pieces/casilo.py`, `render.py`, `pack.py`, `proof.py`
- Uses the `v2/civil` painted texture sheets (`concrete.png`, `hull_dark.png`, `hull_light.png`, `tank_white.png`, `greenhouse_rust0..3.png`, `greenhouse_runs.png`) projected in local object space (`rest` / `lnor` attributes) so weathering rotates cleanly with the 3D model across `E`, `S`, `W`, and `N` under the fixed 30-degree orthographic camera and sun.
- Renders three passes at `8x` (`1920x1344`, 128 Cycles samples) reduced to `4x` (`960x672`, `CRISP = 0.42`): diffuse/transmissive beauty (`body`), zero-diffuse-bounce dark glass-transmitted Tiberium emission (`glow`, packed with `panes=False` so stored Tiberium glows green-chartreuse at night), and model-cast ground shadow (`shade`).
- Theater files:
  - Temperate and Pacific Northwest (`NewTheater=yes`, `TerrainPalette=yes`, `ISOTEM.PAL`): `CTSILO{E,S,W,N}.SHP` in `game-src/PCACHE` + `HD/Sprites/CTSILO{E,S,W,N}.TC32`.
  - Snow (`ISOSNO.PAL`, procedural upward snow cover and wind-swept ledge drifts): `CASILO{E,S,W,N}.SHP` in `game-src/PCACHE` + `HD/Sprites/CASILO{E,S,W,N}.TC32`.
  - Normal/AO/specular/emissive material maps baked into `MatMaps/STRUCTX.MATP` via `modernization/tools/matbake/bake_structure_extras.py`.
