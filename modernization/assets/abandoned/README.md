# Abandoned assets: working folder

This folder holds files from the shipped Tiberian Sun 2.03 + Firestorm archives that the finished game never reaches. It also holds their previews and the index used to find them. The merged catalogue is [`modernization/docs/abandoned_assets.md`](../../docs/abandoned_assets.md).

**Nothing in this folder is installed.** No file here was copied into the game root, `Cameos`, `Maps` or any other folder the game reads, and no game INI was edited. The game does not load anything from this folder. Using an item means copying it out deliberately and adding the rules or art keys that the catalogue names.

## Layout

| Path | Content |
|---|---|
| `_index/` | Index of every archive entry (`mix_index.json`), the candidate list, name sources, type reachability and counts. Its `README.md` explains the method and its limits. |
| `_extracted/` | Loose files pulled out while the index was built and checked (sample INIs, a few test extractions, the unknown 32-byte `B09D6AE4.bin`). |
| `vehicles/` | Leftover voxels (VXL/HVA), one folder per item, with 8-facing previews and `info.json`. |
| `infantry/` | The armed-CIV2 sprite `F4F38B70`, unit voice lines and frame sheets. `_ref/` holds the palettes used for the previews. |
| `structures/` | Buildings, overlays, tiles, animations and interface sprites, with frame sheets. `_extract_log.txt` lists each file with its container. |
| `audio/` | AUD files with decoded WAVs, waveform previews and `manifest.json`. |
| `vehicles_sheet.png` | One facing of every vehicle voxel on one sheet, labelled with name and status. |

Each lane folder has a `CATALOGUE.md` with the evidence for every item, and an `items.json` for tools. A file name with `__` in it shows its container, for example `ECACHE01.MIX__F4F38B70.SHP`.

## Tools

The scripts are in `modernization/tools/mix`. Each only reads the game archives and writes only to this folder.

- `build_abandoned_index.py`: rebuilds `_index/`.
- `extract_abandoned.py`: extracts one file by container and name or id, and checks it against the index SHA-1.
- `vehicles_abandoned.py`, `infantry_abandoned_sheets.py`, `structures_lane.py`, `extract_abandoned_audio.py`: the lane extractors and preview builders.
- `vehicles_contact_sheet.py`: rebuilds `vehicles_sheet.png`.

Run them with `py -I <script>`.
