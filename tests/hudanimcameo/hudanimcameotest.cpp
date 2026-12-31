/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "hudanimcameo.h"
#include "zstdfile.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::vector<uint8_t> Make_Synthetic_Dds(uint32_t width, uint32_t height, bool bc7, bool dx10, bool with_tsac,
	uint16_t cols = 6, uint16_t rows = 6, uint16_t frames = 36, uint16_t fps = 24, uint32_t flags = 0)
{
	size_t const hdr_bytes = dx10 ? 148u : 128u;
	size_t const block_bytes = bc7 ? 16u : 8u;
	size_t const payload = (static_cast<size_t>(width) / 4u) * (static_cast<size_t>(height) / 4u) * block_bytes;
	std::vector<uint8_t> buf(hdr_bytes + payload, 0u);

	HudAnimCameo::Write_U32(buf.data() + 0, HudAnimCameo::DDS_MAGIC);
	HudAnimCameo::Write_U32(buf.data() + 4, HudAnimCameo::DDS_HEADER_SIZE);
	HudAnimCameo::Write_U32(buf.data() + 12, height);
	HudAnimCameo::Write_U32(buf.data() + 16, width);
	if (with_tsac) {
		HudAnimCameo::Write_U32(buf.data() + 32, HudAnimCameo::TSAC_MAGIC);
		HudAnimCameo::Write_U32(buf.data() + 36, (static_cast<uint32_t>(cols) << 16) | rows);
		HudAnimCameo::Write_U32(buf.data() + 40, (static_cast<uint32_t>(frames) << 16) | fps);
		HudAnimCameo::Write_U32(buf.data() + 44, flags);
	}
	HudAnimCameo::Write_U32(buf.data() + 76, HudAnimCameo::DDS_PF_SIZE);
	HudAnimCameo::Write_U32(buf.data() + 80, HudAnimCameo::DDS_PF_FOURCC);
	HudAnimCameo::Write_U32(buf.data() + 84, dx10 ? HudAnimCameo::FOURCC_DX10 : HudAnimCameo::FOURCC_DXT1);
	if (dx10) {
		HudAnimCameo::Write_U32(buf.data() + 128, bc7 ? HudAnimCameo::DXGI_FMT_BC7_UNORM : HudAnimCameo::DXGI_FMT_BC1_UNORM);
		HudAnimCameo::Write_U32(buf.data() + 132, 3u);	// TEXTURE2D
		HudAnimCameo::Write_U32(buf.data() + 140, 1u);	// arraySize
	}
	return(buf);
}

std::string Read_Source(char const * rel)
{
	std::ifstream f(std::string(SOURCE_ROOT) + "/" + rel, std::ios::binary);
	std::ostringstream ss;
	ss << f.rdbuf();
	return(ss.str());
}

}	// namespace

int main(void)
{
	// 1. Valid DX10 BC7 960x720 (6x6 of 160x120) with TSAC metadata.
	{
		auto dds = Make_Synthetic_Dds(960, 720, true, true, true, 6, 6, 36, 24, 0);
		HudAnimCameo::DdsMeta m;
		bool const ok = HudAnimCameo::Parse_Dds(dds.data(), dds.size(), m);
		Check(ok && m.Format == HudAnimCameo::DdsFormat::BC7
			&& m.Width == 960 && m.Height == 720
			&& m.Cols == 6 && m.Rows == 6 && m.FrameCount == 36 && m.Fps == 24
			&& m.PayloadOffset == 148u && m.PayloadSize == 691200u,
			"parses DX10 BC7 960x720 animated cameo DDS with TSAC metadata");
	}

	// 2. Valid legacy DXT1 BC1 without TSAC falls back cleanly to 6x6 36f @ 24fps.
	{
		auto dds = Make_Synthetic_Dds(768, 576, false, false, false);
		HudAnimCameo::DdsMeta m;
		bool const ok = HudAnimCameo::Parse_Dds(dds.data(), dds.size(), m);
		Check(ok && m.Format == HudAnimCameo::DdsFormat::BC1
			&& m.Cols == 6 && m.Rows == 6 && m.FrameCount == 36 && m.Fps == 24
			&& m.PayloadOffset == 128u && m.PayloadSize == 221184u,
			"parses legacy DXT1 BC1 DDS and defaults grid to 6x6 36f @ 24fps");
	}

	// 3. Rejects truncated payload, bad magic, non-mod-4 dimensions, and bogus grid.
	{
		auto trunc = Make_Synthetic_Dds(960, 720, true, true, true);
		trunc.pop_back();
		HudAnimCameo::DdsMeta m;
		Check(!HudAnimCameo::Parse_Dds(trunc.data(), trunc.size(), m), "rejects truncated BC7 DDS payload");

		auto bad_magic = Make_Synthetic_Dds(960, 720, true, true, true);
		bad_magic[0] = 'X';
		Check(!HudAnimCameo::Parse_Dds(bad_magic.data(), bad_magic.size(), m), "rejects non-DDS magic");

		auto bad_dim = Make_Synthetic_Dds(962, 720, true, true, true);
		Check(!HudAnimCameo::Parse_Dds(bad_dim.data(), bad_dim.size(), m), "rejects non-multiple-of-4 atlas width");

		auto bad_grid = Make_Synthetic_Dds(960, 720, true, true, true, 6, 6, 40, 24);
		Check(!HudAnimCameo::Parse_Dds(bad_grid.data(), bad_grid.size(), m), "rejects frameCount exceeding cols*rows");

		auto bad_fps = Make_Synthetic_Dds(960, 720, true, true, true, 6, 6, 36, 0);
		Check(!HudAnimCameo::Parse_Dds(bad_fps.data(), bad_fps.size(), m), "rejects zero fps");
	}

	// 4. Frame index looping & ping-pong determinism.
	{
		Check(HudAnimCameo::Frame_Index(0, 36, 24, false) == 0, "loop frame at t=0 is 0");
		Check(HudAnimCameo::Frame_Index(500, 36, 24, false) == 12, "loop frame at t=500ms @ 24fps is 12");
		Check(HudAnimCameo::Frame_Index(1500, 36, 24, false) == 0, "loop wraps cleanly at 1500ms");
		Check(HudAnimCameo::Frame_Index(1000, 4, 4, true) == 2, "ping-pong reverses smoothly after peak");
	}

	// 5. Frame UV half-texel bleed guard stays strictly inside each tile.
	{
		float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
		HudAnimCameo::Frame_Uv(7, 6, 6, 960, 720, u0, v0, u1, v1);	// col=1, row=1
		float const tile_u0 = 1.0f / 6.0f;
		float const tile_u1 = 2.0f / 6.0f;
		float const tile_v0 = 1.0f / 6.0f;
		float const tile_v1 = 2.0f / 6.0f;
		Check(u0 > tile_u0 && u1 < tile_u1 && v0 > tile_v0 && v1 < tile_v1,
			"Frame_Uv insets by half a texel so linear filtering never bleeds tiles");
		Check(HudAnimCameo::Sheet_Filename_Rel("E1ICON") == "Cameos\\E1ICON_ANIM.DDS",
			"Sheet_Filename_Rel builds Cameos\\<STEM>_ANIM.DDS");
	}

	// 6. Wiring contract across gpushell, bgfxbackend, and hud.
	{
		std::string const gs = Read_Source("code/gpushell.cpp");
		std::string const bg = Read_Source("code/bgfxbackend.cpp");
		std::string const hud = Read_Source("code/hud.cpp");
		Check(gs.find("GpuShell_Upload_Cameo_Dds") != std::string::npos
			&& gs.find("bgfx::TextureFormat::BC7") != std::string::npos
			&& gs.find("GpuShell_Submit_Hud_Cameos") != std::string::npos,
			"gpushell.cpp implements BC7/BC1 DDS cameo pool and submit pass");
		Check(bg.find("GpuShell_Submit_Hud_Cameos(VIEW_WORLD_UI") != std::string::npos
			&& bg.find("GpuShell_Submit_Hud_Cameos(VIEW_ZOOM_UI") != std::string::npos,
			"bgfxbackend.cpp submits animated HUD cameos in both normal and zoom views");
		Check(hud.find("Ensure_Anim_Cameo_Loaded") != std::string::npos
			&& hud.find("GpuShell_Set_Hud_Cameo_Slot") != std::string::npos
			&& hud.find("GpuShell_Set_Hud_Cameos_Visible") != std::string::npos,
			"hud.cpp wires animated DDS cameos across cards, queue, and selection well");
		Check(gs.find("ZstdFile::Is_Zstd_Frame") != std::string::npos
			&& gs.find("ZstdFile::Decompress_Frame") != std::string::npos,
			"gpushell.cpp transparently decompresses Zstd-wrapped animated cameo DDS");
	}

	// 7. Zstd-wrapped animated cameo DDS round-trip and rejection of corrupt frames.
	{
		auto dds = Make_Synthetic_Dds(960, 720, true, true, true, 6, 6, 36, 24, 0);
		std::vector<uint8_t> compressed;
		Check(ZstdFile::Compress(dds.data(), dds.size(), compressed, 6)
			&& ZstdFile::Is_Zstd_Frame(compressed.data(), compressed.size()),
			"Zstd compresses synthetic BC7 animated cameo DDS with standard frame magic");
		std::vector<uint8_t> unpacked;
		HudAnimCameo::DdsMeta m;
		Check(ZstdFile::Decompress_Frame(compressed.data(), compressed.size(), unpacked, 16u * 1024u * 1024u)
			&& unpacked == dds
			&& HudAnimCameo::Parse_Dds(unpacked.data(), unpacked.size(), m)
			&& m.Format == HudAnimCameo::DdsFormat::BC7 && m.Width == 960 && m.Height == 720,
			"Zstd-wrapped animated cameo DDS decompresses and parses identically");
		compressed.pop_back();
		Check(!ZstdFile::Decompress_Frame(compressed.data(), compressed.size(), unpacked, 16u * 1024u * 1024u),
			"rejects truncated Zstd-wrapped animated cameo DDS");
	}

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
