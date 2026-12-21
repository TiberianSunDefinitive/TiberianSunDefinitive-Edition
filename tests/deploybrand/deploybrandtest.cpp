/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and source-contract coverage for #488 (deployment window title and version).

#include "deploybrand.h"

#include <cstdio>
#include <fstream>
#include <iterator>
#include <string>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::string Read_File(char const * relative_path)
{
	std::string const full = std::string(OPENTS_SOURCE_DIR) + "/" + relative_path;
	std::ifstream file(full, std::ios::binary);
	if (!file) {
		return {};
	}
	return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

void Test_Sanitize_Field(void)
{
	Check(DeployBrand::Sanitize_Field(nullptr, 96).empty(), "null input returns empty");
	Check(DeployBrand::Sanitize_Field("", 96).empty(), "empty input returns empty");
	Check(DeployBrand::Sanitize_Field("   \t\r\n  ", 96).empty(), "whitespace-only input returns empty");
	Check(DeployBrand::Sanitize_Field("  My Mod\t\r\nEdition\x7F  ", 96) == "My Mod   Edition",
		"control characters become spaces and outer whitespace is trimmed");

	std::string const long_name(120, 'A');
	Check(DeployBrand::Sanitize_Field(long_name.c_str(), DeployBrand::MAX_NAME_LEN).size() == DeployBrand::MAX_NAME_LEN,
		"project name truncates at MAX_NAME_LEN");
	std::string const long_ver(80, '9');
	Check(DeployBrand::Sanitize_Field(long_ver.c_str(), DeployBrand::MAX_VERSION_LEN).size() == DeployBrand::MAX_VERSION_LEN,
		"project version truncates at MAX_VERSION_LEN");
	std::string const trailing_after_cut = std::string(46, '1') + "   22";
	Check(DeployBrand::Sanitize_Field(trailing_after_cut.c_str(), DeployBrand::MAX_VERSION_LEN) == std::string(46, '1'),
		"trailing spaces left by truncation are trimmed");
	Check(DeployBrand::Sanitize_Field("abc", 0).empty(), "zero max_len returns empty");
}

void Test_Formatting(void)
{
	Check(DeployBrand::Format_Window_Title("", "") == "Tiberian Sun", "empty name and version use default title");
	Check(DeployBrand::Format_Window_Title("", "2.0") == "Tiberian Sun", "empty name with version still uses default title");
	Check(DeployBrand::Format_Window_Title("Dawn Mod", "") == "Dawn Mod", "name without version returns name");
	Check(DeployBrand::Format_Window_Title("Dawn Mod", "2.0") == "Dawn Mod 2.0", "name and version join with space");

	Check(DeployBrand::Format_Diagnostic_Label("", "").empty(), "empty diagnostic label when both omitted");
	Check(DeployBrand::Format_Diagnostic_Label("", "2.0") == "2.0", "version-only diagnostic label");
	Check(DeployBrand::Format_Diagnostic_Label("Dawn Mod", "") == "Dawn Mod", "name-only diagnostic label");
	Check(DeployBrand::Format_Diagnostic_Label("Dawn Mod", "2.0") == "Dawn Mod (2.0)", "name and version diagnostic label");
}

void Test_Source_Contracts(void)
{
	std::string const gd = Read_File("code/gamedirs.cpp");
	Check(gd.find("\"Deployment\", \"ProjectName\"") != std::string::npos
		&& gd.find("\"Deployment\", \"ProjectVersion\"") != std::string::npos
		&& gd.find("DeployBrand::Sanitize_Field") != std::string::npos
		&& gd.find("Deployment_Window_Title(void)") != std::string::npos,
		"gamedirs.cpp reads, sanitizes, and exposes OPENTS.INI [Deployment] fields");

	std::string const ws = Read_File("code/winstub.cpp");
	std::size_t const first = ws.find("window_title.c_str()");
	std::size_t const second = (first == std::string::npos) ? std::string::npos : ws.find("window_title.c_str()", first + 1);
	Check(ws.find("wndclass.lpszClassName = WINDOW_NAME;") != std::string::npos
		&& ws.find("Deployment_Window_Title()") != std::string::npos
		&& first != std::string::npos && second != std::string::npos,
		"winstub.cpp keeps lpszClassName and applies Deployment_Window_Title to both windows");
}

}

int main(void)
{
	Test_Sanitize_Field();
	Test_Formatting();
	Test_Source_Contracts();
	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
