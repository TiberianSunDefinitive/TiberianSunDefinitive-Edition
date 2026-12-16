# World Domination Tour theatre tables

The tour's world is cut into twelve theatres of 30 territories (`world.json`). North America, Europe and East Asia
are the original content and are never rebuilt. The other nine are built from Natural Earth admin-1 provinces, the way
East Asia was, from one hand-written table each: `theatres/<Token>.py`. This file says how to write one.

Tools (all in `modernization/tools/wdt/`; run with `py -X utf8 -I <script>` and the environment variable
`TERRITORY_PYLIB=F:/SUN-DEV/work/pylib-territories`):

| Tool | What it does |
|---|---|
| `theatre_atoms.py <Token> [--csv [file]] [--country ADM0]` | lists the theatre's provinces: the selector to write, free land in km2, centre, how much an original theatre already covers |
| `theatre_check.py <Token>` | checks the table (errors and warnings, one line per territory) and draws `F:/SUN-DEV/work/_scratch/wdtworld-3300/check/<Token>.png`; a few seconds. With `--map <WDTMAP_V2.TXT>` it measures and draws the built outlines instead |
| `build_world_map.py` | builds the map file (`WDTMAP_V2.TXT`) for all tables: snapping, straightened borders (part I) |
| `gen_wdtrules.py` | writes `WDTRULES.INI` from the tables and the built map file (part I) |
| `prove_wdtrules.py` | proves that a generated `WDTRULES.INI` keeps the 90 original sections (apart from the new keys) byte for byte |

The work loop: `theatre_atoms.py`, write the table, `theatre_check.py`, look at the picture, repeat until there are no
errors and the picture reads well.

## The file

One assignment, `THEATRE = { ... }`, whose right-hand side is a plain Python literal: dicts, lists, tuples, strings,
numbers, `None`, `True`/`False`. Comments are welcome. No imports, no function calls (`dict(...)` is a call: use
`{...}`), no arithmetic, no variables.

| Key | Value |
|---|---|
| `'token'` | the theatre's token, as in `world.json` and the file name |
| `'axis'` | `(a, b)`: the start sides split the 30 reticles by `a * lon + b * (-lat)`, the 15 smallest are GDI ground. `(0, 1)` = GDI north, Nod south (as North America); `(-1, 0)` = GDI east (as East Asia); `(0.5, 1)` as Europe. For a theatre across the antimeridian (Arctic, Russia, Oceania; `theatre_atoms.py` says so) longitudes count on past 180 |
| `'capitals'` | `(GDI index, Nod index)`; they become Capital Siege |
| `'profiles'` | `{'RULE_STRIKE_FORCE_NO_MCV': (4 indices), 'RULE_ION_BLACKOUT': (4), 'RULE_MUTATED_HAZARD': (3), 'RULE_LOWTECH_RECON': (7)}`; every index not listed and not a capital is Border Skirmish (10) |
| `'islands'` | indices reached by sea: each is linked to its nearest territory, and to its up to three nearest within `sea_km` |
| `'links'` | optional: extra sea links `((a, b), ...)` |
| `'sea_km'` | optional, default 400: the sea-link distance, and how far apart the pieces of one territory may lie |
| `'territories'` | a list of exactly 30 rows in slot order: `(name, biome, [selectors])` or `(name, biome, [selectors], {keys})` |
| `'notes'` | optional free text, ignored by the tools |

### Selectors

| Form | Takes |
|---|---|
| `('CAN', 'Yukon')` | every province of Canada named Yukon, exactly as `theatre_atoms.py` prints it (accents included) |
| `('PHL', 'PHL-1234')` | one province by its adm1 code; needed where a name occurs twice in a country (`theatre_atoms.py` then prints the code) |
| `('KEN', '*')` | what of Kenya in this theatre no selector of this table names, by name or code |
| `('CAN', 'Nunavut', {'lat': (None, 70.0)})` | the part of Nunavut south of 70 N |
| `('RUS', 'Sakha (Yakutia)', {'lon': (125.0, None), 'lat': (62.0, None)})` | the part east of 125 E and north of 62 N |
| `('RUS', 'Chukchi Autonomous Okrug', {'lon': (175.0, -170.0)})` | lo greater than hi: the band from 175 E across 180 to 170 W |
| `('CHN', 'Xizang', 92.5, None)` | East Asia's form: a longitude range |

- Degrees, south and west negative, `None` for an open end. Two cuts at the same number meet exactly, so
  `{'lat': (None, 70.0)}` and `{'lat': (70.0, None)}` split a province without gap or overlap.
- Only provinces of this theatre's domain (`world.json`) can be named; the check says where a province belongs if not.
- What an original theatre (North America, Europe, East Asia) already covers is taken off every province by itself:
  name the whole province. A province that is 100% covered takes nothing.
- A province named by an explicit selector is left out of `'*'` even where the explicit selector cuts it: cut the
  rest explicitly too, or the check reports it as unclaimed.
- Cut along a real divide where one exists (a parallel or meridian that a border or a range follows), as the brief
  asks; cut lines are straight in the result.

### Biome and optional keys

Biome: `'Temperate'`, `'Desert'`, `'Tundra'` or `'Taiga'` (no jungle; Mutated comes from the Mutated Hazard profile,
but give the land's biome anyway).

Optional keys of a row (the generator fills what you leave out; name one only where the land or its story asks):

| Key | Value |
|---|---|
| `'coast'` | `True`/`False`: more water on the battlefield. Default: computed (a territory on the sea is coast) |
| `'reticle'` | `(lat, lon)`: where the reticle sits. Default: a point inside the territory's largest piece |
| `'Style'` | the opposing computers' playing style: `Balanced`, `Rusher`, `Turtle`, `Guerrilla`, `Steamroller`, `Urbanist` |
| `'CommanderGDI'` | the GDI commander a Nod player meets here: `Col. Traynor`, `Cdr. Mercer`, `Maj. Novak`, `Col. Sundiata`, `Lt. Col. Reyes`, `Cdr. Halvorsen` |
| `'CommanderNod'` | the Nod commander a GDI player meets here: `Brother Malachi`, `Sister Vesper`, `Brother Drakov`, `Cdr. Gideon`, `Sub-Cdr. Kael`, `Gen. Moros` |
| `'Challenge'` | `'Type'` or `'Type,number'` from the pool at the top of `gen_wdtrules.py` (`Blitz`, `IronWall`, `FewLosses`, `KillCount`, `Exchange`, `GroundWar`, `NoDefences`, `Frugal`, `Tycoon`, `Elite`; part H's pool of 2026-12-14); without a number the profile's number is used; it must fit the territory's profile (the check says) |

The generator's own rules for these keys are in `gen_wdtrules.py` (`assign_extras`).

### What the check holds you to

Errors: 30 territories; every selector resolves; no province claimed twice (or by another theatre's table); no more
than 2,000 km2 of the theatre's land claimed by nobody; a territory's pieces reach each other within `sea_km` (pieces
under 100 km2 are dropped by the build and do not count); each territory at least 5,000 km2; at most 12 neighbours; one
neighbour graph; each capital on its own side of the axis split and not next to the other side's ground at the start;
the profile mix 4 / 4 / 3 / 7 (+ 2 capitals + 10 Border Skirmish); names plain ASCII, at most 20 characters, none of
`[ ] ; = ,`, unique in the whole tour (the 90 existing names included); valid biomes and keys.

Warnings: a territory under a quarter or over four times the theatre's mean; a side whose 15 start territories are not
connected; a capital next to the front at the start; a challenge its profile cannot meet.

The neighbours of the check are those of the rule file: outlines within 30 km, plus the sea links. Start sides: the
axis splits 15/15, and the front of four (two from each side, not the capitals) is the border territories nearest the
split. The check works on the provinces as they are; the build moves borders a little (straightening), so a
territory sitting exactly on the split may change sides: keep the capitals deep and the axis clear.

## Worked example

Three of Oceania's 30 rows and the theatre keys, for illustration only (not a proposal for the real table):

```python
# Oceania: Australia, New Zealand, New Guinea's east, Melanesia, Polynesia, Micronesia, Hawaii.
THEATRE = {
    'token': 'Oceania',
    'axis': (-1.0, 0.0),        # GDI east (the Pacific islands), Nod west (the Australian interior)
    'capitals': (12, 0),        # (GDI: Aotearoa North, Nod: Pilbara)
    'profiles': {
        'RULE_STRIKE_FORCE_NO_MCV': (3, 8, 20, 25),
        'RULE_ION_BLACKOUT': (5, 14, 22, 27),
        'RULE_MUTATED_HAZARD': (1, 2, 6),
        'RULE_LOWTECH_RECON': (17, 18, 19, 23, 24, 28, 29),
    },
    'islands': (12, 13, 17, 18, 19, 23, 24, 28, 29),
    'links': ((29, 28),),       # Hawaii to the Line Islands
    'sea_km': 1200,             # Polynesia's islands are far apart
    'territories': [
        ('Pilbara', 'Desert', [('AUS', 'Western Australia', {'lat': (-26.0, None)})]),
        ('Great Sandy Desert', 'Desert', [('AUS', 'Northern Territory', {'lat': (-20.0, None)})]),
        # ...
        ('Aotearoa North', 'Temperate', [('NZL', 'Northland'), ('NZL', 'Auckland'), ('NZL', 'Waikato')],
         {'Challenge': 'IronWall'}),
        # ...
        ('Hawaii', 'Temperate', [('USA', 'Hawaii')], {'coast': True}),
    ],
}
```

Reading it: territory 0 is Western Australia north of 26 S; the rest of Western Australia must go to another row (a
row with `('AUS', 'Western Australia', {'lat': (None, -26.0)})`, since `('AUS', '*')` would not take a province that
is named explicitly). Aotearoa North is three whole New Zealand regions and the GDI capital, with its challenge fixed.
Hawaii is reached by sea; with `sea_km` 1200 the check accepts the island chain as one territory.

## Outputs and formats (for the engine and part I)

The line format of the map file, the rule keys and the values they take are in the "Contract" section of
`modernization/docs/_triage/progress-wdtworld-3300-data.md`.
