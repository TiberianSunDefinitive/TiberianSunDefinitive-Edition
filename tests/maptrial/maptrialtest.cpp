/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The marker of a map whose preparation never finished.

#include "maptrial.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <system_error>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}


int main()
{
	namespace fs = std::filesystem;

	std::error_code error;
	fs::path const folder = fs::temp_directory_path() / "opents_maptrial_test";
	fs::remove_all(folder, error);
	fs::create_directories(folder, error);
	std::string const marker = (folder / "MAP.MAP_100_v1.pvw.try").string();

	Check(!MapTrial::Is_Blocked(marker.c_str()), "a map with no marker is not blocked");

	// A finished load leaves nothing behind, however often it happens.
	for (int i = 0; i < 3; i++) {
		MapTrial::Begin(marker.c_str());
		MapTrial::End(marker.c_str());
	}
	Check(!fs::exists(marker) && !MapTrial::Is_Blocked(marker.c_str()), "finished loads leave no marker");

	MapTrial::Begin(marker.c_str());
	Check(fs::exists(marker) && fs::file_size(marker, error) == 1, "a started load leaves one byte");
	Check(!MapTrial::Is_Blocked(marker.c_str()), "one unfinished load does not block");

	MapTrial::Begin(marker.c_str());
	Check(MapTrial::Is_Blocked(marker.c_str()), "two unfinished loads block");

	MapTrial::End(marker.c_str());
	Check(!fs::exists(marker) && !MapTrial::Is_Blocked(marker.c_str()), "a finished load clears the count");

	// Without a folder to write in there is no marker and no block.
	std::string const nowhere = (folder / "missing" / "MAP.try").string();
	MapTrial::Begin(nowhere.c_str());
	MapTrial::Begin(nowhere.c_str());
	Check(!fs::exists(nowhere) && !MapTrial::Is_Blocked(nowhere.c_str()), "an unwritable place never blocks");

	MapTrial::Begin("");
	MapTrial::Begin("");
	Check(!MapTrial::Is_Blocked(""), "an empty path never blocks");
	MapTrial::End("");

	fs::remove_all(folder, error);

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
