# The original tour data (90 territories)

Kept on 2026-12-15, when the world tour (lane wdtworld-3300) was merged for release 26.12.17:

- `WDTRULES_90.INI`: `game-src/EXPAND99/WDTRULES.INI` as it stood for release 26.12.16 (23,139 bytes). The baseline of
  `prove_wdtrules.py`.
- `WDTMAP_V2_90.TXT`: the game folder's `Shell/WDTMAP_V2.TXT` of release 26.12.16 (822,341 bytes). `theatre_lib.py`
  reads the three original theatres from it; `build_world_map.py` copies it whole as the first part of the new file.

Do not replace these with the 360-territory files: the tools would then take the whole world for "the original three".
