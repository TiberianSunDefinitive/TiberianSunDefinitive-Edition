---
format_id: ui-ini
title: UI.INI
summary: Sets how order lines, the sighting laser, the selection band, native text labels, pip offsets, loading screens and per-side native colors are drawn.
kind: file
source_files:
  - code/uicontrol.cpp
  - code/init.cpp
filenames:
  - UI.INI
key_scopes:
  - file: ui.ini
    section:
      kind: literal
      name: Ingame
  - file: ui.ini
    section:
      kind: literal
      name: Pips
related:
  - type: system
    id: action-lines
  - type: format
    id: opents-ini
  - type: using
    id: configuration-files
---

The file is optional and every key has a default, so a file names only what it changes. It holds `[Ingame]`, `[Pips]`, `[LoadingScreens]` and optional per-side override sections named after a rules side such as `[GDI]` or `[Nod]`.

```ini title="UI.INI"
[Ingame]
AlwaysShowActionLines=yes
MovementLineDashed=yes
MovementLineColor=0,255,0
NavComQueueLineThick=yes
```

A colour is three values from 0 to 255 for red, green and blue, separated by commas; a value that is not three numbers keeps the default. [Action lines](/systems/action-lines/) explains what each line is and when it is drawn.

## Selection band

The optional selection-band keys change only how the drag-selection rectangle looks; they do not change which objects a drag selects.

- `BandBoxColor=` sets the border RGB colour. When omitted or invalid, the band keeps palette colour 15.
- `BandBoxThick=` draws a doubled border when set to `yes` (default `no`).
- `BandBoxDropShadow=` draws a one-pixel offset shadow behind the border when set to `yes` (default `no`).
- `BandBoxDropShadowColor=` sets the shadow RGB colour (default `0,0,0`).
- `BandBoxTintTransparency=` sets the translucent interior fill opacity from `0` to `100` (default `0`, off).
- `BandBoxTintColors=` sets dark and light tint RGB colours as `(r,g,b),(r,g,b)` (default `(0,0,0),(255,255,255)`). The fill blends between them from the scenario's current ambient light level (`0` to `100`).

## Text labels

The optional text-label keys affect only native message-list lines and the native edit line; chat routing, visibility and RmlUi overlays stay unchanged.

- `TextLabelOutline=` controls the text outline on native message and edit labels (default `yes`).
- `TextLabelBackgroundTransparency=` sets the translucent box fill opacity from `0` to `100` (default `0`, keeping the palette-index background color).

## Pip offsets

The optional `[Pips]` section sets screen-space pixel offsets (`x,y`) for control-group numbers, special pips and veterancy insignia per object kind (`Unit`, `Infantry`, `Building`, `Aircraft`):

- `<Kind>GroupNumberOffset=` sets the control-group label offset from `bottomleft` when no pips are shown (default `-4,-4`).
- `<Kind>WithPipGroupNumberOffset=` sets the control-group label offset from `bottomleft` when pips or mines are shown (default `-4,-8`).
- `<Kind>SpecialPipOffset=` sets the special pip offset from the object's pip origin (default `0,-8`).
- `<Kind>VeterancyPipOffset=` sets the veterancy insignia offset from `center` (default `5,2` for infantry, `10,6` for units, buildings and aircraft).

When HD unit indicators draw a control-group label, `(3,5)` is added to the active group-number offset.

## Loading screens

The optional `[LoadingScreens]` section maps numeric or unique entry names to candidate `.PCX` layouts:

```ini title="UI.INI"
[LoadingScreens]
0=0,LOAD400C,640,400
1=0,LOAD600C,800,600,546,239,711,233
2=Mutants,MUTLOAD,1024,768,600,400,800,400
```

Each entry holds either 4 or 8 comma-separated fields: `<house>,<image>,<width>,<height>` or `<house>,<image>,<width>,<height>,<sp_x>,<sp_y>,<mp_x>,<mp_y>`.

- `<house>` is a non-negative house index or a case-insensitive house INI name.
- `<image>` names a `.PCX` file (the `.PCX` extension is appended if omitted). Relative paths containing `/`, `\`, `:` or `..` are rejected.
- `<width>` and `<height>` must be positive integers; entries larger than the screen are skipped.
- Optional single-player and multiplayer text coordinates apply when both coordinates for that mode are positive; zero or negative coordinates fall back to built-in coordinates for that mode.
- The selector chooses the largest fitting available layout by area (breaking ties by width, then height, then non-synchronized random choice among equal layouts).
- Precedence is `CustomLoadScreen` from `spawn.ini`, then campaign map `[LoadingScreens]` (non-random `GAME_NORMAL` only), then `UI.INI` `[LoadingScreens]`, then built-in fallback art (`LOAD400`/`LOAD480`/`LOAD600` with letter pairs for houses 0 and 1, or `A`+`2*house` when present for higher houses).

## Per-side colors

Base colors for native-drawn interface elements live in `[Ingame]` and may be overridden per side in a section named after that side (case-insensitive, excluding `[Ingame]`, `[Pips]` and `[LoadingScreens]`):

- `UIColor=` names a `ColorScheme` for native credit, tab and radar-table header text. When omitted, each draw site keeps its built-in scheme.
- `ToolTipColor=` names a `ColorScheme` for native tooltip text (default `Green`).
- `ToolTipBorderColor=` sets the native tooltip border RGB color (default `0,255,0`).
- `ToolTipBackgroundColor=` sets the native tooltip fill RGB color (default `5,6,7`; pure black maps to a non-zero pixel to preserve interface masking against shroud).

Each side resolves fresh from `[Ingame]` base values plus that side's valid overrides, so omitted fields never carry over from an earlier side. Invalid or missing color schemes fall back from side override to base value to the built-in default. Returning to menus clears active side overrides, and cached scheme pointers are cleared before `ColorSchemes` is freed.

## When the file is read

The file is read once at start-up, after the game archives are registered, and again each time a side's archives are mounted, which happens as a scenario loads. Every read first returns each value to its default, so a value the file no longer names goes back to the default rather than lingering from an earlier read, and a copy inside a side's archive takes effect for that side.

The file is opened through the game's file layer, so it may be loose in any folder the game searches or inside an archive, and a loose copy is used ahead of an archived one. [OPENTS.INI](/formats/opents-ini/#the-order-files-are-searched-for-in) lists the folders and the order they are searched in.
