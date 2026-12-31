/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include <windows.h>

#include <iostream>
#include <string>
#include <string_view>

namespace {

bool Write(std::string_view bytes)
{
	DWORD written = 0;
	return(WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr)
		&& written == bytes.size());
}

}


int main(int argc, char ** argv)
{
	char mode[32]{};
	if (!GetEnvironmentVariableA("OPENTS_PROFILE_PIPE_CASE", mode, sizeof(mode))) return(1);
	std::string_view const test = mode;
	if (test == "config") {
		Write("ERROR CONFIG\n");
		return(1);
	}
	if (test == "args") return(!Write(std::string(argc > 1 ? argv[1] : "none") + "\n"));
	if (test == "stall") {
		Write(std::to_string(GetCurrentProcessId()) + "\n");
		Sleep(20000);
		return(0);
	}
	if (test == "empty") return(!Write("\n"));
	if (test == "crlf") return(!Write("Hello\r\n"));
	if (test == "binary") return(!Write("x\x80\n"));
	if (test == "control") return(!Write("x\t\n"));
	if (test == "short") return(!Write("ERROR CONFIG"));
	if (test == "overflow") return(!Write(std::string(32777, 'a') + "\n"));
	if (test == "flood") return(!Write("1\n2\n3\n4\n5\n"));
	if (test != "echo") return(1);

	if (!Write("RE")) return(1);
	Sleep(10);
	if (!Write("ADY\nNEXT\n")) return(1);
	std::string line;
	while (std::getline(std::cin, line)) {
		if (!Write(line + "\n")) return(1);
	}
	return(0);
}
