# Terrain upscale pilot: sources of everything installed (2026-11-27)

Approved by the owner on the plan `docs/_triage/plan-terrain-upscale-local.md` (installs and downloads under this folder only).
Free disk before the downloads: about 1.4 TB on C: (limit was 60 GB). No account, token, API key or login was used; the
downloads sent nothing about the project or the owner. Nothing outside `tools/upscale` was installed: no PATH, registry,
system Python or driver change. ComfyUI runs from its own embedded Python (`python_embeded`, torch 2.14.1+cu130), headless,
bound to 127.0.0.1:8188 only (`--listen 127.0.0.1`), and is stopped when work ends. `.gitignore` here keeps `comfy/` and
`_downloads/` out of git.

The first download session was interrupted by a server restart and its log was lost. After the restart every file was
re-verified: its SHA-256 matches the value the publisher lists (Hugging Face LFS oid or GitHub release digest, queried
on 2026-11-27) and its size matches. URLs below are the publishers' canonical locations for those exact files.

| What | URL | Size (bytes) | SHA-256 | Licence |
|---|---|---|---|---|
| ComfyUI portable 0.46.0 (Windows, NVIDIA) | https://github.com/Comfy-Org/ComfyUI/releases/download/v0.46.0/ComfyUI_windows_portable_nvidia.7z | 2,085,169,944 | 6a5255c7ec01fdc54bdbd8e4507073cf6acda2fbeea74ae1829a50681af5fac6 | GPL-3.0 |
| ComfyUI_UltimateSDUpscale node, commit a5547db9e1d07d3318bb21e9e9c474f4c1e9c8df (git clone with submodule) | https://github.com/ssitu/ComfyUI_UltimateSDUpscale | source | commit id | GPL-3.0 |
| SDXL base 1.0 checkpoint | https://huggingface.co/stabilityai/stable-diffusion-xl-base-1.0/resolve/main/sd_xl_base_1.0.safetensors | 6,938,078,334 | 31e35c80fc4829d14f90153f4c74cd59c90b779f6afe05a74cd6120b893f7e5b | CreativeML Open RAIL++-M (use-restricted; read it before any sale) |
| xinsir tile ControlNet for SDXL (file `diffusion_pytorch_model.safetensors`, renamed `controlnet_tile_sdxl_xinsir.safetensors`) | https://huggingface.co/xinsir/controlnet-tile-sdxl-1.0/resolve/main/diffusion_pytorch_model.safetensors | 2,502,139,104 | 9f23ba7be22bf8796c12565e00ea4b287acac982cdf384d368a8b18b6990e011 | Apache-2.0 |
| FLUX.2 klein 4B transformer | https://huggingface.co/black-forest-labs/FLUX.2-klein-4B/resolve/main/flux-2-klein-4b.safetensors (same hash in Comfy-Org/Flux-2-Klein-4B split_files) | 7,751,105,712 | ec3d4e733a771f61c052fb4856c48b336c55eaf2c65487c2a1faeb9bbda7a343 | Apache-2.0 |
| Qwen3 4B text encoder for klein | https://huggingface.co/Comfy-Org/Flux-2-Klein-4B/resolve/main/split_files/text_encoders/qwen_3_4b.safetensors | 8,044,982,048 | 6c671498573ac2f7a5501502ccce8d2b08ea6ca2f661c458e708f36b36edfc5a | Apache-2.0 (repo licence tag) |
| FLUX.2 VAE | https://huggingface.co/Comfy-Org/Flux-2-Klein-4B/resolve/main/split_files/vae/flux2-vae.safetensors | 336,211,292 | 868fe7b343cc8f3a19dbcfcafbc3d5f888802be3f89bd81b65b3621a066ce8f3 | Apache-2.0 (repo licence tag) |

Already present from earlier sessions (see README.md): realesrgan-ncnn-vulkan v0.2.5.0 and the Remacri, UltraSharp and
HFA2k ncnn models in `models/` (Remacri and UltraSharp are CC-BY-NC-SA-4.0, decision D2 of the plan).
The game-texture (RGT, dither) and xbrz+dd models of the plan were not downloaded: both are optional Stage 1 variants and
the pilot's question was tiling, not the deterministic model.

Skipped: nothing needed a login. FLUX.2 dev, klein 9B, SUPIR, FLUX.1 tile ControlNets stay out (plan section 3).

Files written by this pilot (own code): `pilot/*.py`, `pilot/workflows/*.json`, `comfy/.../custom_nodes/circular_patch.py`
(master copy `pilot/circular_patch.py`).

## Round 2 downloads (wave-1203 section D, Operator)
Official Hugging Face files, no login or token, nothing sent about the project; each file's size and SHA-256 were checked against the publisher's
LFS oid (scripts `pilot/round2/r1_download.py`, `r2_download.py`; logs beside them). Free disk stayed far above 60 GB (about 900 GB).
Host path prefix https://huggingface.co/ .

| What | URL path | Size (bytes) | SHA-256 | Licence |
|---|---|---|---|---|
| FLUX.2 klein base 4B (bf16) | Comfy-Org/Flux-2-Klein-4B/resolve/main/split_files/diffusion_models/flux-2-klein-base-4b.safetensors | 7,751,105,712 | 9c5fed22b76baea749d88fc2abe3ad53245e7b21a0d353a762665eea00043b92 | Apache-2.0 |
| Qwen-Image-Edit 2511 fp8mixed | Comfy-Org/Qwen-Image-Edit_ComfyUI/resolve/main/split_files/diffusion_models/qwen_image_edit_2511_fp8mixed.safetensors | 20,533,762,817 | c9fdc158e46d3b61ef75f21ae866ca2fe808bf4a53643120d1c1e87c19280a4e | Apache-2.0 |
| Qwen2.5-VL 7B text encoder fp8 | Comfy-Org/Qwen-Image_ComfyUI/resolve/main/split_files/text_encoders/qwen_2.5_vl_7b_fp8_scaled.safetensors | 9,384,670,680 | cb5636d852a0ea6a9075ab1bef496c0db7aef13c02350571e388aea959c5c0b4 | Apache-2.0 |
| Qwen-Image VAE | Comfy-Org/Qwen-Image_ComfyUI/resolve/main/split_files/vae/qwen_image_vae.safetensors | 253,806,246 | a70580f0213e67967ee9c95f05bb400e8fb08307e017a924bf3441223e023d1f | Apache-2.0 |
| Qwen-Image-Edit 2511 Lightning 4-step LoRA | lightx2v/Qwen-Image-Edit-2511-Lightning/resolve/main/Qwen-Image-Edit-2511-Lightning-4steps-V1.0-bf16.safetensors | 849,608,296 | 22226e8d05d354bb356627d428809f5afd7819399b077238a2b70a82883a904f | Apache-2.0 |
| xinsir ControlNet Union ProMax SDXL | xinsir/controlnet-union-sdxl-1.0/resolve/main/diffusion_pytorch_model_promax.safetensors | 2,513,342,408 | 9fae2e50cb431bfcbe05822b59ec2228df545ef27f711dea8949e9f4ed9f7cdc | Apache-2.0 |
| IP-Adapter Plus SDXL ViT-H | h94/IP-Adapter/resolve/main/sdxl_models/ip-adapter-plus_sdxl_vit-h.safetensors | 847,517,512 | 3f5062b8400c94b7159665b21ba5c62acdcd7682262743d7f2aefedef00e6581 | Apache-2.0 |
| CLIP ViT-H image encoder | h94/IP-Adapter/resolve/main/models/image_encoder/model.safetensors | 2,528,373,448 | 6ca9667da1ca9e0b0f75e46bb030f7e011f44f86cbfb8d5a36590fcd7507b030 | MIT/Apache (repo tag Apache-2.0) |
| RealVisXL V5.0 fp16 (no longer used after the critic's verdict) | SG161222/RealVisXL_V5.0/resolve/main/RealVisXL_V5.0_fp16.safetensors | 6,938,065,488 | 6a35a7855770ae9820a3c931d4964c3817b6d9e3c6f9c4dabb5b3a94e5643b80 | Open RAIL++ |
| Z-Image Turbo bf16 (repo card licence apache-2.0, not gated, checked via the HF API) | Comfy-Org/Z-Image-Turbo/resolve/main/split_files/diffusion_models/z_image_turbo_bf16.safetensors | 12,309,866,400 | 2407613050b809ffdff18a4ac99af83ea6b95443ecebdf80e064a79c825574a6 | Apache-2.0 |
| Z-Image VAE (saved as z_image_ae.safetensors) | Comfy-Org/Z-Image-Turbo/resolve/main/split_files/vae/ae.safetensors | 335,304,388 | afc8e28272cd15db3919bacdb6918ce9c1ed22e96cb12c4d5ed0fba823529e38 | Apache-2.0 |
| Z-Image-Turbo Fun ControlNet Union 2.1 (2602, 8 steps) (card licence apache-2.0) | alibaba-pai/Z-Image-Turbo-Fun-Controlnet-Union-2.1/resolve/main/Z-Image-Turbo-Fun-Controlnet-Union-2.1-2602-8steps.safetensors | 6,712,485,600 | d1251cc7bc3486bc61d25c3be498ef394c31c85ddf4ee9137d2e933411f4a689 | Apache-2.0 |

Z-Image reuses the installed `qwen_3_4b.safetensors` text encoder (same SHA-256 as the Comfy-Org/Z-Image-Turbo copy). The ComfyUI_IPAdapter_plus node
(official GitHub, cubiq) was installed for the IP-Adapter arm in round 2. Z-Image fits 24 GB (6B bf16, 12.3 GB).

## Frame-interpolation pilot (2026-11-27, plan `docs/_triage/plan-sprite-frames.md`, Stage 1)
Everything lives in `interp/` (own code `fp_*.py`; `.gitignore` keeps venv, weights and clones out of git). No account, key or login; nothing about the project sent. Free disk stayed above 1.1 TB. Licences were read from the repositories' LICENSE files and README pages before use. Run on CPU only (the GPU was at 100 percent from another job; CPU was fast enough: whole pilot under 15 minutes).

| What | Official source | Licence read | Notes |
|---|---|---|---|
| Practical-RIFE code, commit bbfd2ea90910789a860ea3e2b32a240cd577b75e | https://github.com/hzwer/Practical-RIFE (git clone --depth 1) | MIT (LICENSE file; README: weights "under the same MIT license") | `interp/Practical-RIFE` |
| RIFE model 4.25 weights, `rife425.zip`, 22,919,050 bytes, SHA-256 e63d481b7ae5d4a4e6ad7ac5b410ff78f3bf7be3b51b2e38ca8152747abde5b4 | Google Drive link published in the README (file id 1ZKjcbmt1hypiFprJPIKW0Tt0lr_2i7bg), fetched with gdown, no login | MIT per README | `interp/weights/rife/train_log` |
| FILM code, commit 69f8708f08e62c2edf46a27616a4bfcf083e2076 (reference only) | https://github.com/google-research/frame-interpolation | Apache-2.0 (LICENSE file) | `interp/film_repo`, repo archived Oct 2025 |
| FILM saved model (TF Hub `google/film/1`), `film.tar.gz`, 128,259,939 bytes, SHA-256 f1d044762913d2dba32a927c12b8b03384c04efe9bc9dd4cf6cbc13f98c3ded2 | https://tfhub.dev/google/film/1 (redirects to Kaggle Models, the repo README links the TF Hub release) | Repo is Apache-2.0 with no separate weight terms. The repo's own Google Drive folder returned 404; the Kaggle page did not render a licence line to me, so the weights' licence rests on the repo statement. Owner may veto. | `interp/weights/film` |
| Python venv `interp/venv`: opencv-python-headless 5.1.0.95, tensorflow-cpu 2.21.0, keras 3.15.1, numpy 2.5.5, gdown 6.5.2, pillow | PyPI (official) | Apache-2.0 / MIT / BSD | RIFE runs in the existing ComfyUI embedded python (torch 2.14.1), CPU. Not installed: GIMM-VFI, Wan, any generative model. |

## Round 7 downloads (SeedVR2 + 4x-SGI) (2026-11-29)
Official Hugging Face / OpenModelDB weights, no login or API key; exact byte sizes and SHA-256 digests verified after download.

| What | URL | Size (bytes) | SHA-256 | Licence |
|---|---|---|---|---|
| Comfy-Org/SeedVR2 (ByteDance SeedVR2 7B Sharp FP8 e4m3fn) (`seedvr2_7b_sharp_fp8_e4m3fn.safetensors`) | https://huggingface.co/Comfy-Org/SeedVR2/resolve/main/diffusion_models/seedvr2_7b_sharp_fp8_e4m3fn.safetensors | 8,240,979,248 | 7602c5f70868d28e7730035e4e9d745b05d661c8f0a7eb758e63f9c8603596ef | Apache-2.0 |
| Comfy-Org/SeedVR2 (ByteDance SeedVR2 3B FP8 e4m3fn) (`seedvr2_3b_fp8_e4m3fn.safetensors`) | https://huggingface.co/Comfy-Org/SeedVR2/resolve/main/diffusion_models/seedvr2_3b_fp8_e4m3fn.safetensors | 3,392,794,232 | a0226eaa2c3e6f47ae5ce83225120f16479da890ced1a3bc32b1a14619787914 | Apache-2.0 |
| Comfy-Org/SeedVR2 (SeedVR2 EMA VAE fp16) (`seedvr2_ema_vae_fp16.safetensors`) | https://huggingface.co/Comfy-Org/SeedVR2/resolve/main/vae/seedvr2_ema_vae_fp16.safetensors | 501,324,814 | 20678548f420d98d26f11442d3528f8b8c94e57ee046ef93dbb7633da8612ca1 | Apache-2.0 |
| OpenModelDB 4x-SGI by ChrisNonyminus (Google Drive direct) (`4x-SGI.pth`) | https://drive.usercontent.google.com/download?id=1kNSz5f2_krdlsJ700DwH78OEPYkkcjW5&export=download&confirm=t | 66,961,958 | d6745bf5e30f5387b605a44eaa72b5e26585d145f516a9b377788b9c633eec58 | GPL-3.0-only |
