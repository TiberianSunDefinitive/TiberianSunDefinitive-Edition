<p align="center">
  <img src="code/resources/app-icon/tsdef-logo.png" alt="Tiberian Sun Definitive Edition" width="800">
</p>

<p align="center">
  <a href="docs/OPENTS-ISSUES.md">OpenTS issue tracker</a> ·
  <a href="https://github.com/TiberianSunDefinitive/TiberianSunDefinitive-Edition/blob/main/modernization/docs/changes_from_opents.md">Changes from OpenTS</a> ·
  <a href="https://github.com/TiberianSunDefinitive/TiberianSunDefinitive-Edition/blob/main/NOTICE.md">Modified-version notice</a> ·
  <a href="docs/BUILDING.md">Building</a> ·
  <a href="manual/README.md">Manual</a>
</p>

# Tiberian Sun Definitive Edition

Tiberian Sun Definitive Edition is a modified 64-bit Windows fork of
[OpenTS](https://github.com/OpenTS-Developers/OpenTS) at version `26.12.18`,
targeting *Command & Conquer: Tiberian Sun* and *Firestorm*. It keeps the full
OpenTS history alongside its own renderer, HUD, gameplay rulesets, game modes,
audio, and modding extensions.

Tiberian Sun Definitive Edition is:

- a standalone 64-bit Windows engine built on OpenTS;
- a playable release (`26.12.18`) covering campaigns, skirmish, World
  Domination Tour, LAN play, and CnCNet lobby integration; and
- a modding platform with expanded INI configuration, registries, scripting
  variables, and automated tests.

Tiberian Sun Definitive Edition is not:

- an official Electronic Arts release or endorsement;
- the upstream OpenTS program; or
- a distribution of original Westwood or Electronic Arts game assets.

An existing copy of *Command & Conquer: Tiberian Sun* and *Firestorm* is
required to play.

## Highlights (`26.12.18`)

- **Rulesets and modes:** Three selectable rulesets (`Definitive` default,
  `Classic`, and `CnCNet`), 13 game modes (including Reinforcements, King of
  the Hill, Megawealth, Siege, Unholy Alliance, Land Rush, Horde Defence, Disc
  Arena, and Sole Survivor), and a local World Domination Tour spanning 12
  theatres and 360 territories.
- **GPU renderer and interface:** [bgfx](https://github.com/bkaradzic/bgfx)
  32-bit GPU battlefield supporting native 4K and ultrawide resolutions,
  per-pixel lighting and vehicle headlights, weather and wind (rain, snow, dust
  storms, ion storms, and a day/night cycle), bridge collapse physics, soft
  shroud and fog, smooth 1x–4x zoom, and a vector shell with redesigned GDI,
  Nod, and 16-house Observer HUDs (`F11` toggles the Classic 1999 visual mode).
- **Gameplay, AI, audio, and accessibility:** Garrisonable civilian structures,
  attack-move, hold-ground, and reverse orders, vehicle fire-on-move, Shift and
  Ctrl batch production queues, fair-vision computer players across 6 styles,
  player profiles and achievements, beacons and taunts, in-game CnCNet and LAN
  lobbies, spatial audio, and an Accessibility page (captions, chat read-aloud,
  cursor and health-bar scaling, reduced flashes, and screen shake).
- **OpenTS and Vinifera parity:** Tracked across all 281 issues from the
  2026-12-16 OpenTS snapshot in [docs/OPENTS-ISSUES.md](docs/OPENTS-ISSUES.md)
  (`262 Implemented`, `4 Already Handled / N/A`,
  `15 Out of Scope / Upstream-Only`), alongside `2,158` extracted INI keys,
  `500` signed integer trigger variables, `32,766` waypoints, replaceable EVA,
  armor, and cursor registries, and INI `$Include`/`$Inherit`.

## Repository layout

| Path | Contents |
| --- | --- |
| `code/` and `tests/` | Standalone C++20 engine sources and `489` CTest checks. |
| `manual/` | Source-extracted INI, scripting, command, and format manual ([manual/README.md](manual/README.md)). |
| `docs/` | Build instructions, architecture direction, style guide, and the [OpenTS issue tracker](docs/OPENTS-ISSUES.md). |
| [`modernization/`](https://github.com/TiberianSunDefinitive/TiberianSunDefinitive-Edition/blob/main/modernization/README.md) | Engine modernization library, shader build helper, Discord Social SDK bridge, and project documentation including [Changes from OpenTS](https://github.com/TiberianSunDefinitive/TiberianSunDefinitive-Edition/blob/main/modernization/docs/changes_from_opents.md) and the [upstream port log](https://github.com/TiberianSunDefinitive/TiberianSunDefinitive-Edition/blob/main/modernization/docs/upstream-port-log.md). |
| [`game/`](https://github.com/TiberianSunDefinitive/TiberianSunDefinitive-Edition/blob/main/game/README.md) | Text and small data sources (`EXPAND99` INI files, `Captions/en` VTT/CSV captions, and `Shell` text data). No original game assets are included. |

## Installing

1. Install *Tiberian Sun* and *Firestorm* from Command & Conquer The Ultimate
   Collection on Steam or the EA App.
2. Extract the public Definitive package (or the built `Game.exe` and
   `Language.dll`) into the Tiberian Sun game directory.
3. Run `Game.exe`.

The public package supplies the engine and project files without original
Westwood or Electronic Arts archives, movies, or music. 64-bit Windows is
supported.

## Building and testing

Tiberian Sun Definitive Edition builds as a 64-bit Windows target with Visual
Studio 2022 and CMake. [Building OpenTS](docs/BUILDING.md) documents the
requirements, configure and build commands, and outputs; [Style](docs/STYLE.md)
documents source conventions; [manual/README.md](manual/README.md) documents
manual extraction and validation.

## Upstream OpenTS and origins

[OpenTS](https://github.com/OpenTS-Developers/OpenTS) is a community-led,
open-source reconstruction of *Command & Conquer: Tiberian Sun* that rebuilds
the engine as a standalone program targeting Tiberian Sun 2.03 Firestorm.
OpenTS gives equal weight to maintaining a playable engine and providing a
capable platform for modding and engine development.

- Upstream Discord: <https://opents.net/discord>
- Upstream bug reports and proposals:
  [OpenTS GitHub issues](https://github.com/OpenTS-Developers/OpenTS/issues)
- Upstream releases:
  [OpenTS releases](https://github.com/OpenTS-Developers/OpenTS/releases)
- Upstream nightlies:
  [Engine nightly](https://github.com/OpenTS-Developers/OpenTS/actions/workflows/engine-nightly.yml)
  (also via
  [nightly.link](https://nightly.link/OpenTS-Developers/OpenTS/workflows/engine-nightly/main),
  unvalidated snapshots expiring after 90 days)
- Upstream manual:
  [OpenTS manual](https://opents-developers.github.io/OpenTS/)

### State and plans

Upstream OpenTS organizes its roadmap around three development milestones:

1. CnCNet and CnCNet client support, including porting the parts of
   [ts-patches](https://github.com/CnCNet/ts-patches) this requires.
2. Feature parity with
   [Vinifera](https://github.com/Vinifera-Developers/Vinifera) and the rest
   of ts-patches.
3. Extending Tiberian Sun with new features, striving toward feature parity
   with Red Alert 2 and Yuri's Revenge, and growing engine capabilities that
   match or exceed the popular Yuri's Revenge engine extensions.

Alongside those goals, the engine moves incrementally toward an
entity-component architecture as described in
[Project direction](docs/DIRECTION.md). Contribution guidelines for the base
engine live in [CONTRIBUTING.md](CONTRIBUTING.md).

OpenTS continues the community reconstruction preserved in the
[TibSun archive](https://github.com/OpenTS-Developers/TibSun), built from
Electronic Arts' published source for related Command & Conquer games and
completed through reverse engineering against the original executable.
[History](docs/HISTORY.md) records the reconstruction's lineage and methods.

## License and acknowledgements

Tiberian Sun Definitive Edition is licensed under the GNU General Public
License, version 3 or later. Material derived from Electronic Arts source
remains subject to the additional GPL Section 7 terms in
[LICENSE.md](LICENSE.md). See
[NOTICE.md](https://github.com/TiberianSunDefinitive/TiberianSunDefinitive-Edition/blob/main/NOTICE.md)
for the modified-version notice.
[Third-party notices](THIRD_PARTY_NOTICES.md) identify bundled dependencies
and their licenses, and [ACKNOWLEDGEMENTS.md](ACKNOWLEDGEMENTS.md) thanks the
people, projects, and communities whose work made OpenTS and its derivatives
possible.
