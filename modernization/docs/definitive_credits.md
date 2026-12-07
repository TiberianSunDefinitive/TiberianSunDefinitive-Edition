# Definitive Edition credits and licence audit

Audit of what the Definitive build contains or was made with, who made it, and the terms. Every row was read
from a file in this install; the evidence column names it. Where the files do not settle author or licence the
row says "unverified" and is repeated in section 8. Nothing here is legal advice. The in-game roll
(`code/shellcredits.cpp`, table `DEFINITIVE_LINES`, third tab of the Credits screen) is built from this file.

Audit date 2026-11-15. Sources: `OpenTS-src` (LICENSE.md, ACKNOWLEDGEMENTS.md, THIRD_PARTY_NOTICES.md, thirdparty/,
code/, manual/changes/, git history), `modernization/tools`, `modernization/docs`, the game folders under
`C:\Westwood\SUN`, `Claude Context\TibSun Definitive\areas\tiberian-sun-modernization.md`.

## 1. GPL: the engine and the Electronic Arts source releases

Licence of the whole engine tree: GNU GPL v3 or later with Electronic Arts' Section 7 additional terms
(`OpenTS-src/LICENSE.md`, first paragraph and the "ADDITIONAL TERMS per GNU GPL Section 7" section at the end).
The notice must travel with every conveyed copy ("Any propagation or conveyance of this program must include this
copyright notice and these terms"). No Electronic Arts trademark may be used to claim affiliation; modified
versions must be marked as such. Redistribution permitted, with source, under those terms.

| Entry | What / where | Author or rights holder | Licence and evidence | Notice required | Redistribution |
|---|---|---|---|---|---|
| OpenTS engine | `OpenTS-src/code`, built into Game.exe | ZivDero and tomsons26 (project co-leads, ACKNOWLEDGEMENTS.md); commits by ZivDero (218, plus 5 under the author name Kirill Andriiashin with the same author address), Belonit (13), Jakub Vesely (10; his author address is the tinix0 GitHub account, the handle credited in change records), Krisztiaan (4), Gunnar Beutner (1), JusticarProgramming (1), 11EJDE11 (1), Kerbiter (1); tomsons26 also as co-author of one commit (`git log --format='%an %ae'`, commit trailers) | GPL-3.0-or-later, `SPDX-License-Identifier` in over 1100 file headers; LICENSE.md | Yes: LICENSE.md text and Section 7 terms | Yes, with source |
| Electronic Arts source releases | Files whose header says "Copyright 2025 Electronic Arts Inc." and "Contains material derived from Electronic Arts source code" (for example `code/vqa.cpp`, `code/vqalib/*`, `code/blowfish.cpp`) | Electronic Arts Inc., originally Westwood Studios | GPL v3 with Section 7 terms. ACKNOWLEDGEMENTS.md names the releases: Remastered Collection, Red Alert, Tiberian Dawn, Renegade, Generals and Zero Hour (github.com/electronicarts) | Yes, EA copyright notice in each header, kept unchanged | Yes, with source |
| EA release preparation | The EA open-source releases for the Remastered Collection and The Ultimate Collection | CCHyper (ACKNOWLEDGEMENTS.md) | Credit only; the code is EA's | No | n/a |
| LZO compression | `code/lzo1x*.cpp`, `lzo1x.h`, `lzoconf.h`, `lzo_conf.h` | Markus Franz Xaver Johannes Oberhumer, 1996 | GNU Library General Public License v2 or later, quoted in the file headers (`lzo1x.h` lines 33-50). Carried inside the EA source | Yes, header kept | Yes, as part of the GPL work |
| Blowfish | `code/blowfish.cpp`, `blowfish.h` | EA/Westwood implementation; the algorithm's designer (Bruce Schneier) is not named in the files | `blowfish.h` line 47: the algorithm "is in the public domain" | No | Yes |
| HMI sound library headers | `code/soscomp.h`; `code/sos.h`, `sosdata.h`, `sosdefs.h`, `sosfnct.h`, `sosres.h` | HMI, Inc., 1994 (`soscomp.h`: "Copyright (c) 1994, HMI, Inc."); Human Machine Interfaces, 1993-1994 (the five `sos*.h` files: "Copyright(c) 1993,1994 Human Machine Interfaces") | EA released them inside its GPL source release. Whether EA held the right to relicense HMI's code, and any separate HMI terms, are not stated in the tree (unverified) | Headers kept | As part of the EA release; HMI terms unverified |
| Base64 | `code/base64.cpp` | Adapted from RFC 1421 text by the EA code | Comment only | No | Yes |
| ts-patches and Vinifera fixes | Fixes ported to OpenTS (manual/changes `credit:` fields) | CnCNet ts-patches contributors; Vinifera contributors; individually credited in change records: Rampastring, dkeeton (also written "Daniel Keeton Jr"), AlexB, Iran, hifi, JoyfulShush, Shush, tinix0, hacklex, FunkyFr3sh, EJ, CCHyper, Krisztiaan, Belonit | The licences of ts-patches and Vinifera are not stated anywhere in this tree. OpenTS carries the ported behaviour under its own GPL | Credit kept in change records | Unverified for the upstream licences |
| OpenTS logo / icon | Logo by Kerbiter, icon by tomsons26 (ACKNOWLEDGEMENTS.md) | Named | No separate licence stated; they sit in the GPL repository | Credit | Unverified (no separate art licence file) |

## 2. Permissive libraries compiled into Game.exe

Source: `OpenTS-src/THIRD_PARTY_NOTICES.md` (it lists exactly these) and `thirdparty/`. Source checkout keeps
licence texts under `thirdparty/`; the release workflow (`.github/workflows/engine-release.yml`) zips
`LICENSE.md THIRD_PARTY_NOTICES.md OpenTS_THIRD_PARTY_LICENSES` with Game.exe. `bimg_decode` and `bimg_encode`
are excluded from the build (`thirdparty/CMakeLists.txt`). Binary redistribution of all of these requires
reproducing the copyright notice and licence text.

| Entry | Where | Author or holder | Licence, evidence | Notice required | Redistribution |
|---|---|---|---|---|---|
| bgfx | `thirdparty/bgfx.cmake/bgfx` | Branimir Karadzic, 2010-2026 | BSD 2-Clause, `bgfx/LICENSE` | Yes, in binary form | Yes |
| bx | `thirdparty/bgfx.cmake/bx` | Branimir Karadzic, 2010-2026 | BSD 2-Clause, `bx/LICENSE` | Yes | Yes |
| bimg | `thirdparty/bgfx.cmake/bimg` | Branimir Karadzic, 2010-2026 | BSD 2-Clause, `bimg/LICENSE` | Yes | Yes |
| tinystl | `bx/include/tinystl` | Matthew Endsley, 2012-2018 | BSD 2-Clause, `tinystl/LICENSE` | Yes | Yes |
| DirectX-Headers | `bgfx/3rdparty/directx-headers` | Microsoft Corporation | MIT, `LICENSE` | Yes | Yes |
| astc-encoder | `bimg/3rdparty/astc-encoder` | Arm Limited (per THIRD_PARTY_NOTICES) | Apache-2.0, `LICENSE.txt` | Yes, licence text and notices | Yes |
| OpenGL Registry headers | `bgfx/3rdparty/khronos` | The Khronos Group Inc., 2013-2020 / 2013-2025 | MIT-style grant, `thirdparty/licenses/khronos-opengl.txt` | Yes | Yes |
| Vulkan Headers | `bgfx/3rdparty/khronos/vulkan-local` | The Khronos Group Inc., 2015-2026 | Apache-2.0, `thirdparty/licenses/khronos-vulkan-notice.txt` | Yes | Yes |
| miniaudio v0.11.26 (with dr_wav) | `thirdparty/miniaudio/miniaudio.h`, compiled by `code/miniaudio_impl.c` | David Reid (mackron), 2026 | Public domain (Unlicense) or MIT No Attribution, at the user's choice; `thirdparty/licenses/miniaudio.txt` | No | Yes |
| bgfx.cmake build files | `thirdparty/bgfx.cmake` | bgfx.cmake authors | CC0 1.0, `bgfx.cmake/LICENSE` | No | Yes |
| RenderDoc in-application API header | `bgfx/3rdparty/renderdoc/renderdoc_app.h`, included by `bgfx/src/debug_renderdoc.cpp`, which is linked (`Game.map` lists `bgfx:debug_renderdoc.obj`) | Baldur Karlsson, 2019-2022 | MIT, in the header itself | Yes | Yes. Missing from THIRD_PARTY_NOTICES.md and from the `OpenTS_THIRD_PARTY_LICENSES` list in `.github/workflows/engine-build.yml` |

Checked and not in Game.exe: miniz (compiled into `bimg.lib` by `cmake/bimg/3rdparty/miniz.cmake`, but no `mz_`, `tinfl` or
`tdefl` symbol in `Game.map`); bx's `3rdparty/ini/ini.h` (no `ini_` symbol in `Game.map`). `dr_wav` is linked inside miniaudio
under the `ma_dr_wav` prefix. `Game.exe` does not link `discord_partner_sdk.lib` or `discord_partner_sdk.dll`; Discord Social SDK calls run in the companion `Discord\discord-bridge.exe` process below.

### Shipped beside Game.exe: Discord Social Bridge (`Discord\` folder)

Optional Discord Social SDK integration (`code/discordsocial.cpp`) communicates over UTF-8 JSON-lines stdio pipes with `Discord\discord-bridge.exe` (source in `modernization/tools/discord_bridge/`). The in-game roll (`DEFINITIVE_LINES`, section "Discord Social Bridge") credits this companion component.

| Entry | Where | Author or holder | Licence, evidence | Notice required | Redistribution |
|---|---|---|---|---|---|
| `discord-bridge.exe` | `modernization/tools/discord_bridge/discord_bridge.cpp`, `CMakeLists.txt` | Project build (`SPDX-License-Identifier: MIT`) | MIT | Yes | Yes |
| Discord Social SDK v1.10.19337 (`discord_partner_sdk.dll`) | `work/thirdparty/discord_social_sdk/bin/release/discord_partner_sdk.dll` | Discord Inc. | Proprietary SDK licence / Discord Developer Terms | Yes, proprietary runtime notice and third-party disclosures | Subject to Discord SDK terms |
| SDK third-party open-source dependencies (`License-Notices.txt`) | `Discord\License-Notices.txt` (copied from `work/thirdparty/discord_social_sdk/License-Notices.txt`) | Respective authors (`function2`, `jsoncpp`, `libuv`, `llhttp`, `minimp3`, `uWebSockets`, `WebRTC`, `Websocketpp`) | Boost-1.0, MIT, CC0-1.0, Apache-2.0, BSD-3-Clause (+ WebRTC patent grant) | Yes (`Discord\License-Notices.txt` ships alongside DLL) | Yes, notices included |

### Shipped beside Game.exe: the Piper chat voice (optional `Piper\` folder)

Chat text-to-speech (`code/chatspeech.cpp`, `accessibility.md` "Chat speech") runs `Piper\piper.exe` as a separate
64-bit process when the folder exists; Game.exe links none of it. The folder was copied to `C:\Westwood\SUN\Piper`
on 2026-11-16 from the staged copy at `modernization\downloads\piper-2023.11.14-2\stage\Piper`, with every licence
text below in `Piper\licences\` and the download sources and SHA-256 sums in `Piper\SOURCES.txt`. The in-game roll
(`DEFINITIVE_LINES`, section "Chat Speech Engine") lists these components, and its Electronic Arts section lists the
cutscene and announcer captions as transcribed from the original recordings.

| Entry | Where | Author or holder | Licence, evidence | Notice required | Redistribution |
|---|---|---|---|---|---|
| Piper 2023.11.14-2 (`piper.exe`) | `github.com/rhasspy/piper/releases/tag/2023.11.14-2`, `piper_windows_amd64.zip`, unmodified (repository archived 2025-10-06; development moved to `github.com/OHF-Voice/piper1-gpl`, GPL-3.0, which publishes no Windows program) | Michael Hansen, 2022 | MIT, `LICENSE.md` at the release tag | Yes | Yes |
| piper-phonemize (`piper_phonemize.dll`) | Same zip | Michael Hansen, 2023 | MIT, `github.com/rhasspy/piper-phonemize` `LICENSE.md` | Yes | Yes |
| eSpeak NG, rhasspy fork (`espeak-ng.dll`, `espeak-ng-data\`) | Same zip | eSpeak NG authors | GPL-3.0-or-later, `github.com/rhasspy/espeak-ng` `COPYING` | Yes, licence text and source offer (`SOURCES.txt` names the source repository) | Yes, with source |
| ONNX Runtime 1.14.1 (`onnxruntime.dll`, `onnxruntime_providers_shared.dll`) | Same zip | Microsoft Corporation | MIT, `LICENSE` and `ThirdPartyNotices.txt` at tag v1.14.1 | Yes | Yes |
| libtashkeel model (`libtashkeel_model.ort`, Arabic only, unused by the English voice) | Same zip | Musharraf, 2023 | MIT, `github.com/mush42/libtashkeel` `LICENSE` | Yes | Yes |
| Voice `en_US-ljspeech-medium` (`voices\*.onnx`, `.onnx.json`) | `huggingface.co/rhasspy/piper-voices`, `en/en_US/ljspeech/medium` | Model trained by Bryce Beattie (model card); repository by Michael Hansen | Repository MIT (model card front matter); training data LJ Speech Dataset, public domain (model card) | Yes (MIT) | Yes |
| Voice `en_US-norman-medium` (`voices\*.onnx`, `.onnx.json`) | `huggingface.co/rhasspy/piper-voices`, `en/en_US/norman/medium` (SHA-256 of the `.onnx` `b9739443...cb71`, equal to the published LFS hash) | Model trained by Bryce Beattie (model card); repository by Michael Hansen | Repository MIT (model card front matter); training data recordings from LibriVox.org, public domain, trained from scratch (model card) | Yes (MIT) | Yes |

Not bundled because of their data licences or origin: the `lessac` voices (Blizzard 2013 licence) and voices fine-tuned from them
(`libritts_r`, `alan`), `ryan` (CC BY-NC-SA 4.0) and `hfc_*` (CC BY-NC-SA 4.0). The Windows voices the game also offers
belong to Windows and are not shipped.

Also present in the install but not part of the Definitive build: the CnCNet distribution files (`cncnet5.exe`,
`ts-spawn.exe`, `CnCNet5\`, `ddraw.dll` with `cnc-ddraw.ini` from github.com/CnCNet/cnc-ddraw, `wsock32.dll`, `BLOWFISH.DLL`,
`TSComponents.exe`, `tsconfig*.exe`) and `Extras\` (FinalSun and others) from the earlier game install. Game.exe does not load
`ddraw.dll` (no DirectDraw import in `code/`) and links `ws2_32.lib`, not `wsock32` (`code/CMakeLists.txt` line 396).

## 3. Proprietary Electronic Arts assets used with the owner's games

These are EA's copyrighted material, not licensed under any open licence and not covered by the GPL. No licence
file in this tree grants redistribution of them, and the roll says so rather than claiming they are used with the
player's own copies (the Renegade, Tiberium Wars, Red Alert 2 and Remastered material is not part of a Tiberian Sun purchase). Whether the
user holds copies of Renegade and Red Alert 2 Yuri's Revenge is taken from the context file (decisions of
2026-11-13, 2026-11-14), not from a licence.

| Entry | Where | Rights holder | Evidence of origin | Notice | Redistribution |
|---|---|---|---|---|---|
| Tiberian Sun and Firestorm data | `*.MIX`, `*.SHP`, `RULES.INI`, `FIRESTRM.INI`, maps, original movies | Electronic Arts / Westwood Studios | Original install; `Documentation\EA_CnCTiberianSunEULA.doc` | EA owns the game | No |
| Renegade ambient and effect sounds | `Ambient\` (614 WAV; added 2026-11-19: `comfire2`, `gdi_apc_fire`, `tailgun_fire` as gun reports, `ricoflsh1-3` and `mutant_death01-04` for the veinhole monster), `New Sounds (Renegade)\` (VEH folder, 25 WAV) | Electronic Arts / Westwood Studios (Command & Conquer: Renegade) | `modernization/tools/audio/pull_ambient.py` reads `C:\Westwood\Renegade\Data\always.dat` and copies byte for byte; context file 2026-11-13 | EA owns them | No |
| Renegade unit voice lines (extended unit voices and idle chatter) | `Chatter\` (2,395 WAV in 43 voice-set folders; 227 of them are vehicle copies of an infantry line), `CHATTER.INI` | Electronic Arts / Westwood Studios (Command & Conquer: Renegade voice recordings) | `modernization/tools/audio/build_chatter.py` reads the catalogue `Reference\Voices\Renegade\voice\` (read only) and writes trimmed, levelled, mono 16-bit 22050 Hz copies; one source file per line, listed in `modernization/audio_library/renegade/chatter/source_files_used.txt` (2,194 paths); includes the user's 25 picks from `New Sounds (Renegade)\Backup` and `\VEH`. Processing: trim, loudness levelling to the original TS responses, gentle low-pass on 1,241 files; the words are unchanged | EA owns them; credited in the roll under "Electronic Arts Assets" | No |
| Tiberium Wars unit voice lines (extended unit voices) | `Chatter\TW_*` (982 WAV in 32 voice-set folders, 44 MB), listed in `CHATTER.INI` beside the Renegade sets | Electronic Arts (Command & Conquer 3: Tiberium Wars unit voice recordings) | Read from the owner's install `C:\Program Files\EA Games\Command Conquer 3 Tiberium Wars`, read only: `EnglishAudio\1.0\EnglishAudio.big` (all 982 shipped lines; patch 1.7 replaces none of them). `modernization/tools/audio/cnc3_extract.py` decoded them into the catalogue `Reference\Voices\CNC3\voice\` (source archives and SHA-256 in `Reference\Voices\CNC3\source_files_used.txt`); `build_chatter.py` writes trimmed, levelled, mono 16-bit 22050 Hz copies, one source file per line, listed in `modernization/audio_library/renegade/chatter/source_files_used_cnc3.txt` (982 paths). Processing: trim, loudness levelling to the original TS responses, and one 900 Hz high-pass (these lines carry their own radio effect, so the Renegade band-pass and added hiss are not applied); the words are unchanged. Squad lines, unit names Tiberian Sun lacks, announcer and campaign speech were left out | EA owns them; the roll names the game under "Electronic Arts Assets" | No |
| Soundtrack | `Music\` (134 WAV, 21 MP3); `THEME01.INI` header: "Frank Klepacki Remastered Soundtrack" | Composer credit in the files: Frank Klepacki (THEME01.INI header, which the project wrote itself; the context file, 2026-11-13 to 15, has the user asking for file names matched to "the Frank Klepacki C&C Renegade track list"). Per-track composer credits are not recorded. Rights holder: Electronic Arts. WAV names with prefixes TDR_, TDB_, RAR_, RAB_ suggest the Remastered Collection soundtracks; that reading comes from the names only | Names and THEME01.INI; how the files were obtained is not recorded | EA owns them | No |
| Multiplayer taunts | `Taunts\` (22 WAV, `TAUNTS.INI`) | Electronic Arts (original game EVA and CABAL voice lines) | `modernization/mk_taunts.py` copies from `Reference\Voices\EVA` and `\CABAL`, entries named `VOX_GDI_TAUNT_nn`, `VOX_NOD_TAUNT_nn`. That the Reference folders are original-game extracts is inferred from those names | EA owns them | No |
| Cutscenes, lossless | `cutscenes\lossless\*.mkv`, `cutscenes\vqa` | Electronic Arts / Westwood Studios | `modernization/tools/extract_vqa_lossless.py` extracts the VQAs from the game MIX files to FFV1 and FLAC | EA owns them | No |
| Red Alert 2 / Yuri's Revenge rule values | `YRPARITY.INI` | Electronic Arts (rules concepts) | File header "RA2: Yuri's Revenge Parity"; the numbers adapt that game's rules | None | n/a |
| Derived data from EA sprites | `MatMaps\*.MATP` (normal, ambient-occlusion, specular, emissive maps). The only `.TC32` files in the install are the E1 ones, which come from the generated reference sheet (section 5), not from EA art | Derived from EA art | `MatMaps\bake_report.json`; `tools/matbake/matbake.py` runs `tools/graphics/infer_normals.py` and `infer_light_maps.py` on the SHP frames (image processing with numpy and Pillow; no machine-learning model named) | EA owns the source art | No |
| Campaign map-select geometry | `Shell\CAMPAIGNMAP.TXT` | Which side held which ground is read from the original TS map-selection movies; the shapes are drawn from Natural Earth 1:10m land and provinces (`tools/territories`) | Header: "Original Tiberian Sun map-selection screens as lat/lon data ... extract_mapsel.py"; Natural Earth public domain per `make_earth_vectors.py` | EA owns the source of the held-ground data; Natural Earth is public domain | Natural Earth yes; EA source No |
| Upscaled movies | `cutscenes\_Upscale\*_starlight.mp4` (used by the main menu, `docs/audit_gui_hud_ux.md`) | Electronic Arts (content); the upscaler's output terms are Topaz Labs' | `cutscenes\_Upscale\TSD_Upscales\project.tvai`: app "Topaz Video AI", version 7.1.5. File names carry "starlight" (a Topaz model name; not stated in the project file) | EA owns the content | No; Topaz output terms unverified |
| Orbital station image | `Shell\GDSS_PHILADELPHIA.PNG` (1000 x 559 still of the G.D.S.S. Philadelphia station), shown in the Orbital Drop bay panel by `code/hud.cpp` `Bay_Picture` | Electronic Arts (Command & Conquer 3: Tiberium Wars) | Supplied by the user, who asked for it as the bay picture (2026-11-16); copied byte for byte from his attachment, resampled only by the engine at draw time. Which CnC3 scene it was taken from is not recorded | EA owns it; credited in the roll under "Electronic Arts Assets" | No |

The roll (`code/shellcredits.cpp`, "Electronic Arts Assets") names both voice sources in one line: `{LINE_PAIR, "Added unit voices and idle chatter", "Command & Conquer: Renegade and Tiberium Wars"}`.
The per-file lists stay in `source_files_used.txt` (Renegade) and `source_files_used_cnc3.txt` (Tiberium Wars); the roll needs only the one line.

## 4. Community projects, research, rules and data

| Entry | Where | Author | Licence and evidence | Notice | Redistribution |
|---|---|---|---|---|---|
| CnCNet client compatibility | `code/shellcncnet.*`: IRC chat and game list, v2 tunnel servers, spawner start, framed as the CnCNet client frames them (file header comment) | CnCNet (cncnet.org); upstream OpenTS "CnCNet support (#84)" by Kirill Andriiashin | The code is GPL. The protocol belongs to CnCNet | Credit | Yes |
| CnCNet Veteran Balance Patch | `CNCNET.INI` | `Author=` line: "Humble/Skylegend/Xme/NME/Mola/Carnage/Cambria/Trooper/Black/Etc./Etc." (the list is open-ended; the roll adds "and others"); source CnCNet client `INI\Game Options\Veteran Balance Patch.ini` v2.50; site github.com/HumbleTS/Balance-Veteran-Patch | No licence stated | Credit | Unverified |
| C&C Mod Haven, CnCNet communities | ACKNOWLEDGEMENTS.md | Communities | Credit only | n/a | n/a |
| Cybergooch Tiberian Sun Image Archive | Consulted for cameo art (`docs/_triage/cameo-upgrade-path.md`). Images from it (and David Potter renders hosted there) are downloaded in `modernization/graphics/_cameo_study/archive`, and a 60-image 4x study set sits in `_cameo_study/out_4x` | Eric Gooch (Cybergooch); the site notice reads "ALL IMAGES ©2016/2018 ERIC GOOCH" and names Westwood Studios/EA copyright | The site grants no open licence. Nothing in `code/` loads PNG cameos, so no file in the build is shown to come from it | If shown, Gooch and EA notices | Reference only; must not ship without permission. Whether the planned 4x cameos will use it is unverified |
| C&C wiki images | `modernization/graphics/_cameo_study/wiki` (concept art and renders) | Various; hosting site terms not recorded | Study material, not in the build | n/a | Reference only |
| Earth map land and borders | `Shell\EARTHMAP.PNG`, `Shell\EARTHVEC.BIN`, `code/worldmap.h` | Natural Earth (public domain per `make_earth_vectors.py` and `worldmap.h` line 1); `EARTHMAP.PNG` also uses the global-land-mask package, 1 km GLOBE-derived (`make_earth_map.py`) | Natural Earth: public domain (stated in two files). global-land-mask / GLOBE licence: not in this tree | Courtesy credit | Natural Earth yes; global-land-mask/GLOBE unverified |
| Cloud noise | `code/cloudnoise.h`, from `modernization/assets/cloud_noise.png` via `perf2tmp/mkcloud.py` | Origin of the PNG not recorded | Unverified | none known | Unverified |

## 5. Fonts and art with their own licences

Fonts, read from each file's name table with `python -I` (name ids 0, 9, 13, 14) and the OFL files beside them.

| Entry | Where | Author | Licence | Notice | Redistribution |
|---|---|---|---|---|---|
| Michroma Regular v1.100 | `Fonts\Michroma-Regular.ttf`, loaded by `code/shelldraw.cpp` | Vernon Adams (designer, name id 9); "Copyright 2011 The Michroma Project Authors (github.com/googlefonts/Michroma-font)" | SIL Open Font License 1.1 (name id 13; `Michroma-OFL.txt`) | Yes, copyright and licence with the font | Yes; font may not be sold on its own |
| IBM Plex Mono Medium and SemiBold v2.3 | `Fonts\IBMPlexMono-*.ttf` | Mike Abbink, Paul van der Laan, Pieter van Rosmalen (name id 9); "Copyright 2017 IBM Corp. All rights reserved." Reserved Font Name "Plex" | SIL OFL 1.1 (name id 13; `IBMPlexMono-OFL.txt`) | Yes | Yes; modified versions may not use the Reserved Font Name |

Art whose origin is only partly recorded:

| Entry | Where | Evidence | Status |
|---|---|---|---|
| GDI, Nod, EVA, CABAL emblems and title art | `Shell\GDI.PNG`, `NOD.PNG`, `EVA.PNG`, `CABAL.PNG`, `*_BLACK.PNG`, `TSDEF.PNG`, `TSLOGO.PNG` | Each file carries an embedded C2PA record that says "Claude provided this file at the request of a user and may have created or modified the file contents." That records a file hand-off, not who drew it. Beside them, `Graphics\TIBSUNDEF.jpg` and two `Gemini_Generated_Image_*.jpg` files carry Google C2PA records marked `trainedAlgorithmicMedia` and SynthID (generated by Google's image model). The same folder holds `watermarked_img_4763536362321719852.webp` and `e1_all_frames_guides.zip` with no provenance record. The GDI and Nod emblems depict Electronic Arts' Command & Conquer trademarks | Unverified: author, tool and terms |
| True-colour GDI and Nod light infantry | `E1.TC32`, `E1GDI.*`, `E1NOD.*`; `modernization/assets/gdi_light_infantry/integrated/build_shp.py` | The script's section heading reads "Gemini sheet extraction": frames were cut from a sprite sheet image the user supplied, and the sheet is named a Gemini sheet. The user's own note (context file) calls it a reference sheet the user sent | Unverified: terms of the generated sheet; the original E1 SHP is EA's |
| Forgotten faction logo decal | `modernization/tools/techflag/forgotten_logo.png` | Context file 2026-11-14: logo "he sent" | Unverified: the logo's artist and terms |
| Other new art (garrison flag, barricades, Tiberium flora, hover effect, cameos) | `modernization/assets`, `tools/tibflora`, `tools/garflag`, `tools/garbarr` | Built with the project's scripts from EA sprites; no outside art named (for example `tools/batch11/make_assets.py`: "recolours of existing Westwood assets (no invented art)"; `tools/batch17/make_nod_grey.py` likewise for `NMCV`, `NTDPSA`, `NADPSA`). The loose `*ICON.SHP` cameos and `WEEDGUY.SHP` in the install root are copies or recolours of game files | Generated by the project's scripts from EA sprites; EA owns the source sprites |
| HD sidebar cameos | `Cameos\*.PNG` beside Game.exe, installed by `modernization/tools/graphics/cameo_render/install_hd_cameo.py` and listed in `Cameos\manifest.json`; pilot files in `modernization/graphics/_cameo_study/hd` | Generated with Google's image model (Gemini) from the original cameo art and the Tiberian Sun Image Archive renders (Eric Gooch, cybergooch.com) as references; see `docs/_triage/cameo-upgrade-path.md` section 1.3 on the archive's terms | Unverified: Google's output terms; the references are EA's art and Eric Gooch's renders, which carry no redistribution licence |

## 6. AI assistance and tools

| Entry | Role | Evidence | Terms |
|---|---|---|---|
| Claude (Anthropic) | Wrote and reviewed code, tools, documents and plans | Context file; Claude C2PA marks in `Shell\*.PNG`; the project's work notes | Anthropic's terms apply; they were not reviewed for this audit |
| Gemini (Google) / Antigravity | Wrote plans (`_Gemini Plans\*.md`: achievements, World Domination Tour, RA2 scaling), the first `YRPARITY.INI` draft and other files in `modernization\Gemini Work\`, the DX12 stage 0-1 work referred to in `docs/dx12_gpu_plan.md` (lines 753-772), and generated images (`Graphics\Gemini_Generated_Image_*`, the E1 sheet) | File names, C2PA records, plan headings | Google's terms apply; not reviewed; unverified for the images |
| Topaz Video AI 7.1.5 | Upscaled the menu movies | `project.tvai` | Commercial product; output terms unverified |
| Python tools: numpy, Pillow, SciPy, shapely, pyshp, librosa, soundfile, torch, ctranslate2 | Offline tools only; nothing of them ships in Game.exe | Imports in `modernization/tools` | Not redistributed; no notice needed |
| Speech transcription (faster-whisper `WhisperModel` on ctranslate2, in `tools/audio/process_renegade_always.py`) | Made transcripts of extracted voice files; the transcripts are reference data, not shipped | Script line 34 | n/a |
| Unsloth | A folder `unsloth-tmp` exists but is empty and nothing in docs or tools names a shipped output | `ls unsloth-tmp` is empty | Not credited |
| OmniVoice (k2-fsa) | Zero-shot text-to-speech with voice cloning, installed under `Reference\OmniVoice`. Generated the additional EVA and CABAL announcer lines in `Speech\EVA` and `Speech\CABAL` (66 EVA, 67 CABAL files; the game has a trigger for all but `VOX_CRATE_INVULN` in each voice), made at the user's request with checkpoints fine-tuned on the original announcer recordings | `Reference\OmniVoice\README.md`; `LICENSE` is Apache-2.0 (code; model weights' terms not checked). `Speech\README.md` and `Speech\lines.csv` record the tool, checkpoint and settings of every line. The game plays them through the loose speech files (`docs/announcer_lines.md`). `Reference\Voices\NEW` holds the user's six earlier clips; level-matched copies of three of them (CABAL "Structure garrisoned", CABAL "Structure abandoned", EVA "King of the hill") and of the user's EVA "Structure garrisoned" are played as `VOX_STRUCTURE_GARRISONED`, `VOX_STRUCTURE_ABANDONED` and `VOX_KOTH_KING_OF_THE_HILL` | Credited on the roll under "AI Assistance and Tools": the lines are synthetic voices generated for this edition and are not performances by the original cast. They imitate EA's EVA and CABAL voice performances; shipping them beyond the user's own build remains the user's decision |
| FFmpeg | Used by `extract_vqa_lossless.py` and `pull_ambient.py` (ShareX copy, `C:\Program Files\ShareX\ffmpeg.exe`) to encode files; not part of the build | Scripts | Not redistributed |

## 7. The people

| Who | Role | Source |
|---|---|---|
| ZivDero, tomsons26 | OpenTS co-leads | ACKNOWLEDGEMENTS.md |
| Kerbiter, Belonit, Jakub Vesely (tinix0), Krisztiaan, Gunnar Beutner, JusticarProgramming, 11EJDE11 | OpenTS contributors | git log (author names and addresses; the five "Kirill Andriiashin" commits share ZivDero's address and are counted under ZivDero) |
| CCHyper | EA open-source releases | ACKNOWLEDGEMENTS.md |
| Westwood Studios, Electronic Arts | The original game | LICENSE.md, EULA |

## 8. Unverified: author or licence not established from the files

Returned to the user. Each needs an answer or a removal.

1. Origin and terms of `Shell\GDI.PNG`, `NOD.PNG`, `EVA.PNG`, `CABAL.PNG`, `*_BLACK.PNG`, `TSDEF.PNG`, `TSLOGO.PNG`.
2. Terms of the Gemini-generated E1 infantry sheet behind `E1.TC32` and its GDI and Nod variants.
3. Origin and terms of the Forgotten logo decal.
4. How the soundtrack files in `Music\` were obtained, and which tracks are Remastered Collection versus Renegade versus other.
5. Whether the user owns the Renegade, Tiberium Wars and Red Alert 2 copies the assets were taken from (the roll states only that they are EA's, for use with the user's own copies).
6. Origin of `cloud_noise.png`.
7. Licence of global-land-mask and GLOBE data behind `EARTHMAP.PNG`.
8. Licence of the CnCNet Veteran Balance Patch behind `CNCNET.INI`.
9. Licences of ts-patches and Vinifera, the upstream of ported fixes.
10. Whether any cameo art comes from the Cybergooch archive.
11. Topaz Video AI output terms for the `_starlight` movies.
12. Whether the Kerbiter logo and tomsons26 icon have a separate licence.
13. Terms of the HMI sound library headers (`sos*.h`, `soscomp.h`) beyond EA's GPL release of them.
14. Per-track composer credits for `Music\` (THEME01.INI's "Frank Klepacki" header was written by the project).
15. Whether the OmniVoice announcer lines in `Speech\` may ship beyond the user's own build (the game plays them; the roll credits them as synthetic). Copies of four of the user's own clips are among them (see the OmniVoice row).
16. Origin of `Graphics\watermarked_img_4763536362321719852.webp` and `e1_all_frames_guides.zip`.

## 9. Licence texts in packages

- Source checkout: `OpenTS-src/LICENSE.md` (GPL v3 plus Section 7), `thirdparty/licenses/*.txt`, and each library's own
  LICENSE under `thirdparty/bgfx.cmake/`.
- Release zip: built by `.github/workflows/engine-release.yml` with `LICENSE.md`, `THIRD_PARTY_NOTICES.md` and
  `OpenTS_THIRD_PARTY_LICENSES/`. That folder is assembled by the workflow and does not exist in this working tree.
- Missing in the install at `C:\Westwood\SUN`: no LICENSE.md, THIRD_PARTY_NOTICES.md or licence folder sits beside
  the deployed Game.exe, so a Definitive build packaged from this folder would lack the required notices.
  `Fonts\` does carry the two OFL texts. The OFL texts for the fonts and the full licence texts for bgfx, bx, bimg,
  tinystl, DirectX-Headers, astc-encoder and the Khronos headers must be added to any package, and the RenderDoc header's
  MIT notice, which the workflow's licence list leaves out.
- The in-game roll reproduces short notices and refers to the bundled texts for the long ones.

## Change log: author entries removed (2026-11-29)

The project has no author. The in-game Definitive Edition roll no longer carries a project author line or art credit lines for the faction emblems and title art, the light infantry true-colour art and the Forgotten logo. All licence notices, the engine, Electronic Arts and third-party credits are unchanged, and the "The Definitive Edition" heading stays with its two licence notes. The note under "Art and Inspiration" now reads only "The faction emblems depict Electronic Arts trademarks." Done on branch `credits-1249`. This file also no longer names the project as an author, and no longer claims the code or art as original work of the project.
