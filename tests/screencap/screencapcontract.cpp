/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "imagefile.h"

#include <windows.h>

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

}	// namespace

int main(void)
{
	Check(Image_Format_Screenshot_Name(0) == "SCRN0000.png", "screenshot 0 uses SCRN0000.png");
	Check(Image_Format_Screenshot_Name(42) == "SCRN0042.png", "screenshot 42 uses SCRN0042.png");
	Check(Image_Format_Screenshot_Message(true, "Screenshot saved: %s", "Screenshot capture failed.", "SCRN0000.png")
		== "Screenshot saved: SCRN0000.png",
		"success HUD message contains only relative filename");
	Check(Image_Format_Screenshot_Message(false, "Screenshot saved: %s", "Screenshot capture failed.", "SCRN0000.png")
		== "Screenshot capture failed.",
		"failure HUD message uses localized failure string");

	std::error_code ec;
	std::filesystem::path const dir = std::filesystem::temp_directory_path(ec) / "opents_screencap_test";
	std::filesystem::remove_all(dir, ec);
	std::filesystem::create_directories(dir, ec);

	int const w = 8;
	int const h = 6;
	int const stride = (w * 3 + 3) & ~3;
	std::vector<std::uint8_t> bgr(static_cast<std::size_t>(stride) * h, 0);
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			std::size_t const off = static_cast<std::size_t>(y) * stride + static_cast<std::size_t>(x) * 3;
			bgr[off + 0] = static_cast<std::uint8_t>(x * 20);
			bgr[off + 1] = static_cast<std::uint8_t>(y * 30);
			bgr[off + 2] = 0xC0u;
		}
	}

	std::filesystem::path const ok_path = dir / "SCRN0000.png";
	std::string const ok_str = ok_path.string();
	bool const wrote = Image_Write_Png(ok_str.c_str(), w, h, bgr.data(), stride);
	std::vector<std::uint32_t> decoded;
	int rw = 0, rh = 0;
	bool const read_ok = wrote && Image_Read(ok_str.c_str(), decoded, rw, rh);
	Check(wrote && read_ok && rw == w && rh == h
		&& decoded[0] == 0xFFC00000u && decoded[static_cast<std::size_t>(5) * w + 7] == 0xFFC0968Cu,
		"Image_Write_Png round-trips lossless BGR pixels via WIC");

	std::filesystem::path const partial_path = dir / "PARTIAL.png";
	std::string const partial_str = partial_path.string();
	bool const rejected = !Image_Write_Png(partial_str.c_str(), w, h, bgr.data(), 4);
	Check(rejected && !std::filesystem::exists(partial_path, ec),
		"Image_Write_Png rejects invalid stride without leaving partial file");

	std::filesystem::path const missing_dir_path = dir / "missing_subdir" / "FAIL.png";
	Check(!Image_Write_Png(missing_dir_path.string().c_str(), w, h, bgr.data(), stride)
		&& !std::filesystem::exists(missing_dir_path, ec),
		"Image_Write_Png fails cleanly when target directory does not exist");

	std::filesystem::remove_all(dir, ec);

	std::string const imagefile = Read_Text("code/imagefile.cpp");
	std::string const init = Read_Text("code/init.cpp");
	std::string const backend = Read_Text("code/bgfxbackend.cpp");
	std::string const lang_h = Read_Text("code/language/language.h");
	Check(imagefile.find("if (opened && !ok) DeleteFileA(path);") != std::string::npos,
		"imagefile.cpp deletes partial file on encode failure after closing stream");
	Check(init.find("User_File_Write_Name") != std::string::npos
		&& init.find("Screenshots\\\\") != std::string::npos
		&& init.find("ScreenCapture_Request_Png") != std::string::npos,
		"init.cpp saves Screenshots\\SCRN%04d.png via User_File_Write_Name");
	Check(backend.find("_stricmp(filepath + length - 4, \".PNG\") == 0") != std::string::npos
		&& backend.find("(_ShotFull || png) ? 1 : 2") != std::string::npos
		&& backend.find("Image_Write_Png") != std::string::npos,
		"bgfxbackend.cpp writes full-resolution .PNG screenshots via Image_Write_Png");
	Check(lang_h.find("TXT_SCREENSHOT_SAVED") != std::string::npos
		&& lang_h.find("TXT_SCREENSHOT_FAILED") != std::string::npos,
		"language.h defines localized screenshot status strings");

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	return(0);
}
