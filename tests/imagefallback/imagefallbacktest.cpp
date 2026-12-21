#include "imagefallback.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int g_failures = 0;

void Check(bool condition, char const * message)
{
	if (!condition) {
		std::fprintf(stderr, "FAIL: %s\n", message);
		++g_failures;
	}
}

std::string Read_File(char const * rel_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + rel_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		std::fprintf(stderr, "FAIL: could not open %s\n", full.c_str());
		++g_failures;
		return(std::string());
	}
	std::ostringstream ss;
	ss << file.rdbuf();
	return(ss.str());
}

void Test_Caller_Classification(void)
{
	Check(ImageFallback::Classify_Caller(ImageFallback::CallerKind::TitleScreen).AllowPngReplacement, "TitleScreen allows PNG");
	Check(ImageFallback::Classify_Caller(ImageFallback::CallerKind::ScoreScreen).AllowPngReplacement, "ScoreScreen allows PNG");
	Check(ImageFallback::Classify_Caller(ImageFallback::CallerKind::MapPreview).AllowPngReplacement, "MapPreview allows PNG");
	Check(ImageFallback::Classify_Caller(ImageFallback::CallerKind::MenuAnim).AllowPngReplacement, "MenuAnim allows PNG");
	Check(ImageFallback::Classify_Caller(ImageFallback::CallerKind::SurfaceCache16).AllowPngReplacement, "SurfaceCache16 allows PNG");

	auto const idx_cache = ImageFallback::Classify_Caller(ImageFallback::CallerKind::SurfaceCacheIndexed);
	auto const camp_click = ImageFallback::Classify_Caller(ImageFallback::CallerKind::CampaignClickMap);
	auto const wdt_click = ImageFallback::Classify_Caller(ImageFallback::CallerKind::WdtClickMap);
	auto const wdt_mask = ImageFallback::Classify_Caller(ImageFallback::CallerKind::WdtTerritoryMask);
	Check(!idx_cache.AllowPngReplacement && idx_cache.Contract == ImageFallback::DataContract::PaletteOutputRequired, "SurfaceCacheIndexed stays PCX for palette output");
	Check(!camp_click.AllowPngReplacement && camp_click.Contract == ImageFallback::DataContract::IndexedSemanticData, "CampaignClickMap stays PCX");
	Check(!wdt_click.AllowPngReplacement && wdt_click.Contract == ImageFallback::DataContract::IndexedSemanticData, "WdtClickMap stays PCX");
	Check(!wdt_mask.AllowPngReplacement && wdt_mask.Contract == ImageFallback::DataContract::IndexedSemanticData, "WdtTerritoryMask stays PCX");
}

void Test_Name_Signature_Bounds_And_Fallback(void)
{
	Check(ImageFallback::Derive_Png_Name("TITLE.PCX") == "TITLE.png", "uppercase .PCX converts to .png");
	Check(ImageFallback::Derive_Png_Name("maps/preview.pcx") == "maps/preview.png", "path .pcx converts to .png");
	Check(ImageFallback::Derive_Png_Name("menu.shp").empty(), "non-PCX extension yields empty PNG path");
	Check(ImageFallback::Derive_Png_Name("a").empty(), "short name yields empty PNG path");

	unsigned char const good_sig[8] = {0x89u, 'P', 'N', 'G', 0x0Du, 0x0Au, 0x1Au, 0x0Au};
	unsigned char const bad_sig[8] = {'B', 'M', 0, 0, 0, 0, 0, 0};
	Check(ImageFallback::Has_Png_Signature(good_sig, sizeof(good_sig)), "valid PNG signature accepted");
	Check(!ImageFallback::Has_Png_Signature(bad_sig, sizeof(bad_sig)), "non-PNG signature rejected");
	Check(!ImageFallback::Has_Png_Signature(good_sig, 4u), "short buffer rejected");
	Check(ImageFallback::Dimensions_Valid(640, 480), "valid dimensions accepted");
	Check(!ImageFallback::Dimensions_Valid(0, 480) && !ImageFallback::Dimensions_Valid(9000, 100), "out-of-bounds dimensions rejected");
	Check(ImageFallback::Byte_Size_Valid(1024u) && !ImageFallback::Byte_Size_Valid(4u) && !ImageFallback::Byte_Size_Valid(ImageFallback::MAX_PNG_BYTES + 1u), "byte-size bounds enforced");

	int png_calls = 0;
	int pcx_calls = 0;
	int const hit_png = ImageFallback::Resolve_Image(
		ImageFallback::CallerKind::TitleScreen,
		"TITLE.PCX",
		[&](std::string_view) { ++png_calls; return(1); },
		[&](std::string_view) { ++pcx_calls; return(2); });
	Check(hit_png == 1 && png_calls == 1 && pcx_calls == 0, "visual-only caller prefers valid PNG");

	png_calls = 0;
	pcx_calls = 0;
	int const fallback_pcx = ImageFallback::Resolve_Image(
		ImageFallback::CallerKind::MapPreview,
		"MAP.PCX",
		[&](std::string_view) { ++png_calls; return(0); },
		[&](std::string_view) { ++pcx_calls; return(2); });
	Check(fallback_pcx == 2 && png_calls == 1 && pcx_calls == 1, "missing or corrupt PNG falls back to PCX");

	// Indexed click map & palette-required caller never invoke PNG even if a sibling PNG exists.
	png_calls = 0;
	pcx_calls = 0;
	int const click_res = ImageFallback::Resolve_Image(
		ImageFallback::CallerKind::CampaignClickMap,
		"CLICK.PCX",
		[&](std::string_view) { ++png_calls; return(99); },
		[&](std::string_view) { ++pcx_calls; return(42); });
	Check(click_res == 42 && png_calls == 0 && pcx_calls == 1, "click map bypasses PNG sibling completely");
}

void Test_Source_Contracts(void)
{
	std::string const winstub = Read_File("code/winstub.cpp");
	std::string const preview = Read_File("code/preview.cpp");
	std::string const mapsel = Read_File("code/mapsel.cpp");
	std::string const wdtsel = Read_File("code/wdtsel.cpp");
	std::string const pngsurf = Read_File("code/pngsurface.cpp");

	Check(winstub.find("ImageFallback::CallerKind::TitleScreen") != std::string::npos, "winstub.cpp routes TitleScreen through ImageFallback");
	Check(preview.find("ImageFallback::CallerKind::MapPreview") != std::string::npos, "preview.cpp routes MapPreview through ImageFallback");
	Check(pngsurf.find("Has_Png_Signature") != std::string::npos && pngsurf.find("Dimensions_Valid") != std::string::npos, "pngsurface.cpp enforces signature and bounds");
	Check(mapsel.find("Read_PNG_Surface") == std::string::npos && mapsel.find("ImageFallback") == std::string::npos, "mapsel.cpp click map stays PCX-only");
	Check(wdtsel.find("Read_PNG_Surface") == std::string::npos && wdtsel.find("ImageFallback") == std::string::npos, "wdtsel.cpp click map stays PCX-only");
}

}

int main(void)
{
	Test_Caller_Classification();
	Test_Name_Signature_Bounds_And_Fallback();
	Test_Source_Contracts();
	if (g_failures > 0) {
		std::fprintf(stderr, "ImageFallbackTest FAILED (%d failures)\n", g_failures);
		return(EXIT_FAILURE);
	}
	std::printf("ImageFallbackTest PASSED\n");
	return(EXIT_SUCCESS);
}
