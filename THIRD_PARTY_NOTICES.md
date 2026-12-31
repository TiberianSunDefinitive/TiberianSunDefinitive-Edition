# Third-party notices

OpenTS binaries include software from the following projects. Each project
remains under its own license and copyright notices.

| Project                                                            | Use                                       | License      |
| ------------------------------------------------------------------ | ----------------------------------------- | ------------ |
| [bgfx](https://github.com/bkaradzic/bgfx)                          | Rendering                                 | BSD 2-Clause |
| [bx](https://github.com/bkaradzic/bx)                              | Foundation library used by bgfx           | BSD 2-Clause |
| [bimg](https://github.com/bkaradzic/bimg)                          | Image and texture processing used by bgfx | BSD 2-Clause |
| [DirectX-Headers](https://github.com/microsoft/DirectX-Headers)    | Direct3D API headers used by bgfx         | MIT          |
| [tinystl](https://github.com/mendsley/tinystl)                     | Containers used internally by bgfx        | BSD 2-Clause |
| [astc-encoder](https://github.com/ARM-software/astc-encoder)       | ASTC texture processing used by bimg      | Apache-2.0   |
| [OpenGL Registry](https://github.com/KhronosGroup/OpenGL-Registry) | OpenGL API headers used by bgfx           | MIT          |
| [Vulkan Headers](https://github.com/KhronosGroup/Vulkan-Headers)   | Vulkan API headers used by bgfx           | Apache-2.0   |
| [LZO](https://www.oberhumer.com/opensource/lzo/)                   | LZO1X compression for maps, saves, and network blocks | GPL-2.0-or-later |
| [FidelityFX CAS](https://github.com/GPUOpen-Effects/FidelityFX-CAS) | Sharpening of the zoomed battlefield (shader written after the published filter) | MIT |
| [xBR shaders (Hyllian)](https://github.com/libretro/slang-shaders/tree/master/edge-smoothing/xbr) | Experimental xBR-lv2 zoom filters | MIT |
| [xBRZ freescale](https://github.com/libretro/slang-shaders/tree/master/edge-smoothing/xbrz) | Experimental xBRZ zoom filter | GPL-3.0 and MIT |
| [hqx shaders](https://github.com/libretro/slang-shaders/tree/master/edge-smoothing/hqx) | Experimental HQ2x and HQ4x zoom filters and their look-up tables | LGPL-2.1-or-later |
| [4x-ClearRealityV1 & SPAN](https://github.com/hongyuanyu/SPAN) | GPU cutscene upscaling model weights and architecture | Apache-2.0 |
| [miniupnpc](https://github.com/miniupnp/miniupnp) | UPnP IGD port mapping response parsers for Private Play | BSD-3-Clause |
| [Monocypher](https://monocypher.org/) | Authenticated encryption for LAN rooms, Private Play, and Epic relays | BSD-2-Clause or CC0-1.0 |
| [libsecp256k1](https://github.com/bitcoin-core/secp256k1) | BIP-340 Schnorr signing for Private Play Nostr invitations | MIT |
| [Zstandard](https://github.com/facebook/zstd) | Lossless compression for 3D models, HD sprites, ground sheets, and animated cameos | BSD-3-Clause |
| [stb_vorbis](https://github.com/nothings/stb) | OGG Vorbis audio decoding via miniaudio | Public Domain or MIT |

The source checkout keeps the license texts under `thirdparty/`. Binary
packages reproduce the license texts for the components used by OpenTS under
`OpenTS_THIRD_PARTY_LICENSES/`.

## Projects credited for ported fixes and protocol support

The licence texts are in `thirdparty/licenses/`. This list gives only the
component, its origin and its licence name.

| Component | Origin | Licence | Text |
| --------- | ------ | ------- | ---- |
| ts-patches | https://github.com/CnCNet/ts-patches | GPL-3.0 | `thirdparty/licenses/ts-patches.txt` |
| Vinifera | https://github.com/Vinifera-Developers/Vinifera | GPL-3.0 (source headers: GPL-3.0-or-later) | `thirdparty/licenses/vinifera.txt` |
| CnCNet client (protocol reference) | https://github.com/CnCNet/xna-cncnet-client | GPL-3.0 | same GNU GPL version 3 text as above |
