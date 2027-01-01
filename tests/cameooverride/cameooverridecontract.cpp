/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "hud.h"
#include "imagefile.h"

#include <cstdint>
#include <cstdio>
#include <filesystem>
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

std::string Read_Text(char const * rel_path)
{
	std::string full = std::string(SOURCE_ROOT) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

bool RoundTrip_Memory_Png(std::filesystem::path const & path, int w, int h)
{
	int const stride = w * 3;
	std::vector<std::uint8_t> bgr(static_cast<std::size_t>(stride) * h, 0x7Fu);
	if (!Image_Write_Png(path.string().c_str(), w, h, bgr.data(), stride)) {
		return(false);
	}
	std::ifstream in(path, std::ios::binary | std::ios::ate);
	if (!in) {
		return(false);
	}
	std::size_t const len = static_cast<std::size_t>(in.tellg());
	in.seekg(0);
	std::vector<std::uint8_t> raw(len);
	if (!in.read(reinterpret_cast<char *>(raw.data()), static_cast<std::streamsize>(len))) {
		return(false);
	}
	std::vector<std::uint32_t> pixels;
	int dw = 0, dh = 0;
	return(Image_Read_Memory(raw.data(), raw.size(), pixels, dw, dh)
		&& dw == w && dh == h && Hud_Cameo_Dimensions_Valid(dw, dh));
}

}	// namespace

int main(void)
{
	Check(Hud_Normalize_Cameo_Stem("Cameos\\myunit.png") == "MYUNIT", "normalizes loose Cameos PNG path to uppercase stem");
	Check(Hud_Normalize_Cameo_Stem("a/b/modicon.shp") == "MODICON", "normalizes any SHP path (even non-*ICON) to uppercase stem");
	Check(Hud_Normalize_Cameo_Stem("custom_cameo.pcx") == "CUSTOM_CAMEO", "normalizes PCX path to uppercase stem");
	Check(Hud_Normalize_Cameo_Stem("yr_stem") == "YR_STEM", "preserves bare INI stem uppercase");

	Check(HUD_CAMEO_BUDGET_BYTES == 96u * 1024u * 1024u, "HD cameo cache budget increased to 96 MB");
	Check(Hud_Cameo_Dimensions_Valid(16, 16), "accepts 16x16 minimum dimensions");
	Check(Hud_Cameo_Dimensions_Valid(1024, 768), "accepts native 1024x768 HD cameo");
	Check(Hud_Cameo_Dimensions_Valid(1200, 896), "accepts non-multiple-of-64 high-res 1200x896 cameo");
	Check(Hud_Cameo_Dimensions_Valid(513, 513), "accepts arbitrary aspect ratios above 512");
	Check(Hud_Cameo_Dimensions_Valid(2048, 2048), "accepts up to 2048x2048 native cameo");
	Check(!Hud_Cameo_Dimensions_Valid(15, 64) && !Hud_Cameo_Dimensions_Valid(64, 15), "rejects dimensions below 16");
	Check(!Hud_Cameo_Dimensions_Valid(2049, 768) && !Hud_Cameo_Dimensions_Valid(768, 2049), "rejects dimensions above 2048");

	std::error_code ec;
	std::filesystem::path const dir = std::filesystem::temp_directory_path(ec) / "opents_cameooverride_test";
	std::filesystem::remove_all(dir, ec);
	std::filesystem::create_directories(dir, ec);
	Check(RoundTrip_Memory_Png(dir / "hd_1024.png", 1024, 768), "in-memory PNG decode supports 1024x768 cameo");
	Check(RoundTrip_Memory_Png(dir / "hd_1200.png", 1200, 896), "in-memory PNG decode supports 1200x896 cameo");
	Check(RoundTrip_Memory_Png(dir / "hd_2048.png", 2048, 2048), "in-memory PNG decode supports 2048x2048 cameo");
	std::filesystem::remove_all(dir, ec);

	std::string const hud = Read_Text("code/hud.cpp");
	Check(hud.find("_CameosByName") != std::string::npos
		&& hud.find("std::unordered_map<std::string, HudCameoStruct> _CameosByName") != std::string::npos,
		"hud.cpp adds string-keyed _CameosByName cache");
	Check(hud.find("width > 512 || (width % 64) != 0 || height * 4 != width * 3") == std::string::npos,
		"hud.cpp removes 512 / mod-64 / 4:3 HD cameo restriction");
	Check(hud.find("Decode_Bitmap_For_Stem") != std::string::npos
		&& hud.find("Image_Read_Memory") != std::string::npos
		&& hud.find("Load_Pcx_Cameo_Pixels") != std::string::npos,
		"hud.cpp probes Cameos\\<STEM>.PNG -> CCFileClass PNG -> CCFileClass PCX -> ShapeSet");
	Check(hud.find("Cameo_Stem_For_Player") != std::string::npos
		&& hud.find("Cameo_Stem_For_House") != std::string::npos
		&& hud.find("Sidebar_Image_For_House") != std::string::npos,
		"hud.cpp passes configured CameoFilename / SidebarImage stems for SHP-less cameos");
	Check(hud.find("Fetch_Cameo(card.Stem, card.Cameo)") != std::string::npos
		&& hud.find("Fetch_Cameo(item.Stem, item.Cameo)") != std::string::npos
		&& hud.find("Fetch_Cameo(entry.Stem, entry.Cameo)") != std::string::npos,
		"hud.cpp passes explicit stems across cards, queue, and superweapon panels");

	std::string const types = Read_Text("code/techtype.cpp");
	size_t const reload = types.find("void TechnoTypeClass::Reload_Cameo(");
	size_t const chosen = types.find("CameoData = Retrieve_Cameo(fname)", reload);
	size_t const fallback = types.find("MFCD::Retrieve(\"XXICON.SHP\")", chosen);
	Check(fallback != std::string::npos && types.find("if (CameoData == NULL)", chosen) < fallback
		&& fallback < types.find("void TechnoTypeClass::Post_Load(", reload),
		"loading a save keeps the configured cameo and falls back only if it is missing");

	std::string const supr = Read_Text("code/suprtype.cpp");
	std::string const sidebar = Read_Text("code/sidebar.cpp");
	Check(supr.find("NodSidebarImage") != std::string::npos
		&& supr.find("Sidebar_Image_For_House") != std::string::npos
		&& sidebar.find("Cameo_For_House") != std::string::npos,
		"superweapons support NodSidebarImage per-side cameo override");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
