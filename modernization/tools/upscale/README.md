# Local upscaler (pp22-test, 2026-11-21)

For generated HD art only. Never run it on the original 1999 game art.

## What is here

| Path | What |
|---|---|
| `_downloads/realesrgan-ncnn-vulkan-20220424-windows.zip` | The download, untouched. Treat as untrusted. Nothing runs from this folder. |
| `bin/realesrgan-ncnn-vulkan.exe` | The upscaler, extracted from the zip |
| `bin/vcomp140.dll` | OpenMP runtime from the zip (Microsoft-signed, signature valid) |
| `bin/models/realesrgan-x4plus.*` | General model, 4x |
| `bin/models/realesrgan-x4plus-anime.*` | Anime model, 4x |
| `bin/README_windows.md` | The project's own usage note |

The other files in the zip (sample images, a demo video, the animevideov3 models, the debug DLL) were not extracted.

## Source

- Project: Real-ESRGAN by xinntao, https://github.com/xinntao/Real-ESRGAN
- Release: v0.2.5.0 (portable ncnn-vulkan build dated 2022-04-24), the newest release with a Windows build. The
  newer v0.3.0 tag (2022-09-20) has no binary assets.
- URL: https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-windows.zip
- Size: 45 474 481 bytes. GitHub lists the same size for the asset.
- Downloaded 2026-11-21 with a plain curl, no extra headers.

## SHA-256

| File | SHA-256 |
|---|---|
| `realesrgan-ncnn-vulkan-20220424-windows.zip` | `abc02804e17982a3be33675e4d471e91ea374e65b70167abc09e31acb412802d` |
| `bin/realesrgan-ncnn-vulkan.exe` | `07e49f7cbb4ede01ae4dd4c399d3a7e5846e3d2085c3128eff881e55cb7b1a0c` |
| `bin/vcomp140.dll` | `8f72ef2e483465444b2059fc6744d6cb22cd8d8a27f6fa56befd2a42dcd0f78b` |
| `bin/models/realesrgan-x4plus.bin` | `713ee713b0353afaa27976f0563a64a5043bd70b9bd8936c2e26e25ebcdbcddf` |
| `bin/models/realesrgan-x4plus.param` | `35330ececcea33b6c397a72548e788d5d53becee4734c50b7fada36e89f10a86` |
| `bin/models/realesrgan-x4plus-anime.bin` | `fe01c269cfd10cdef8e018ab66ebe750cf79c7af4d1f9c16c737e1295229bacc` |
| `bin/models/realesrgan-x4plus-anime.param` | `2b8fb6e0ae4d2d85704ca08c119a2f5ea40add4f2ecd512eb7f4cd44b6127ed4` |

The exe is not code-signed. The project never signed its builds. It was checked only by its origin and hash.

## Use

GPU path works: Vulkan on the RTX 4090. About 3 s per building at 2x input.

```
C:/Westwood/SUN/modernization/tools/upscale/bin/realesrgan-ncnn-vulkan.exe -i in.png -o out.png -n realesrgan-x4plus -s 4 -f png
```

The model takes RGB. Give it alpha separately (see `graphics/hd_pilot/_jobs/upscale_2x4x.py`: bleed the edge colour
under transparent pixels, upscale RGB with the model, alpha with Lanczos, then Lanczos down to the target scale).

The non-AI baseline (Lanczos) is plain Pillow in that same script. Nothing was installed system-wide, no pip package
was added, and nothing went into the game folder.

To remove: delete this folder.

## Added in qq22-test (2026-11-21): CG-oriented models

All run with the same vetted `bin/realesrgan-ncnn-vulkan.exe`, pointing `-m` at the new `models/` folder:

```
C:/Westwood/SUN/modernization/tools/upscale/bin/realesrgan-ncnn-vulkan.exe -m ../models -n remacri-4x -i in.png -o out.png -s 4 -f png
```

`models/` holds only param/bin pairs. Downloads stay untouched, each in its own folder under `_downloads/`.

| Path | What |
|---|---|
| `models/realesr-animevideov3-x2.*`, `-x4.*` | Shipped in the same Real-ESRGAN zip (not extracted in pp22). Extracted now from `_downloads/realesrgan-ncnn-vulkan-20220424-windows.zip`. Same .bin for x2 and x4. Licence: BSD-3-Clause (Real-ESRGAN). |
| `_downloads/upscayl-high-fidelity-4x/`, `models/high-fidelity-4x.*` | Upscayl "High Fidelity" = 4x-HFA2k by Helaman. Licence CC-BY-4.0 (attribution). |
| `_downloads/upscayl-ultrasharp-4x/`, `models/ultrasharp-4x.*` | Upscayl "Ultrasharp" = 4x-UltraSharp by Kim2091. Licence CC-BY-NC-SA-4.0 (non-commercial, share-alike). Upscayl labels it "Non-Commercial". |
| `_downloads/upscayl-remacri-4x/`, `models/remacri-4x.*` | Upscayl "Remacri" = 4x-Remacri by Foolhardy. Licence CC-BY-NC-SA-4.0. Upscayl labels it "Non-Commercial". |
| `_downloads/upscayl-digital-art-4x/` | Upscayl "Digital Art". Byte-identical to `realesrgan-x4plus-anime` (same SHA-256). Not copied to `models/`. |

Also checked: Upscayl "upscayl-standard-4x" is byte-identical to `realesrgan-x4plus`. Not kept.

Source: the Upscayl project, https://github.com/upscayl/upscayl (app licence AGPL-3.0; the model files carry the
licences of their authors as above, from the project README credits and OpenModelDB records). Release tag
v2.15.1 (commit 5100d8df6a15068c6fd3607d010046c5c9a5ac2b), the first tag that holds high-fidelity-4x. URLs:
`https://raw.githubusercontent.com/upscayl/upscayl/v2.15.1/resources/models/<name>.<param|bin>`.
Downloaded 2026-11-21 with plain curl, no extra headers. The git blob SHA-1 of each file matches the GitHub
API listing of `resources/models` on `main`. The .param files are plain ncnn text (header 7767517).

| File | SHA-256 |
|---|---|
| `high-fidelity-4x.bin` | `8a135402b4f39286121b76abb47601a6b7b7e8d4f3e999a5aaa45ed277824fb4` |
| `high-fidelity-4x.param` | `4576ed5c2fc5fa250d3c3d585ef02248f26abdfc1867088078f501fe71e5d61e` |
| `ultrasharp-4x.bin` | `fb3e279d40d4cddb44db4e684d59e68d0aa39852c8cc14dc3f23ccc7e6eee9c1` |
| `ultrasharp-4x.param` | `0136ca83686809a8f17f7111f11b951e8db93610e24b7f4137c9ffe4dbc4a806` |
| `remacri-4x.bin` | `a43be595c0d743314c30b50fe7ef188be0c61cc55c46ce81adb79ba4b3c3fb7a` |
| `remacri-4x.param` | `859ecba5b3592ecf3e76c93bed65e9f627b5236dd696aae5a84ecf8c93ab65ce` |
| `digital-art-4x.bin` (download only) | `fe01c269cfd10cdef8e018ab66ebe750cf79c7af4d1f9c16c737e1295229bacc` |
| `digital-art-4x.param` (download only) | `2b8fb6e0ae4d2d85704ca08c119a2f5ea40add4f2ecd512eb7f4cd44b6127ed4` |
| `realesr-animevideov3-x2.bin` / `-x4.bin` | `548a36f9c3f4ab8da56cd3b13badf23968bee207b396dad14d04b830e5f2ab2d` |
| `realesr-animevideov3-x2.param` | `b88ff4f00ebf019a7fdac17fdd45a7fd3665d37509efc5baf2e4da2e24420a04` |
| `realesr-animevideov3-x4.param` | `850a248e7c14c27e5bd8cf7265113a9441036a7db63963bb8aa5169d788a435e` |

Remacri and UltraSharp are non-commercial and share-alike. Check that before using their output in anything
that is sold or relicensed.

## Starting ComfyUI: never open the owner's browser

Owner, 2026-11-27: ComfyUI must not open in their Chrome. Always start it with `--disable-auto-launch`
(and `--listen 127.0.0.1`). Agents drive it through the API (`pilot/comfy_api.py`), not the web page. If a
person or agent needs to look at the ComfyUI page, open http://127.0.0.1:8188 in the built-in preview
browser of the coding tool, never by launching the system browser. As a backstop the portable install's
`ComfyUI/comfy/cli_args.py` was changed so `--windows-standalone-build` no longer turns auto-launch on
(original kept as `cli_args.py.pre-noautolaunch.bak`); a ComfyUI update will undo that, so keep the flag.
