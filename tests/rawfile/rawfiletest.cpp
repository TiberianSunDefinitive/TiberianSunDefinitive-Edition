/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// RawFileClass filename ownership (Set_Name copy semantics against temporary caller buffers) and basic I/O.

#include "always.h"
#include "rawfile.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <windows.h>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}	// namespace

int main(void)
{
	char temp_dir[MAX_PATH] = {};
	DWORD len = GetTempPathA(sizeof(temp_dir), temp_dir);
	Check(len > 0 && len < sizeof(temp_dir), "GetTempPathA returns a usable scratch folder");

	std::string const sub_dir = std::string(temp_dir) + "opents_rawfile_test_" + std::to_string(GetCurrentProcessId());
	CreateDirectoryA(sub_dir.c_str(), NULL);
	std::string const expected = sub_dir + "\\Saved Games\\MAPGEN01.MAP";
	std::string const saved_dir = sub_dir + "\\Saved Games";
	CreateDirectoryA(saved_dir.c_str(), NULL);

	// 1. Stack buffer mutated immediately after RawFileClass(char const *) construction.
	char stack_buf[MAX_PATH] = {};
	std::snprintf(stack_buf, sizeof(stack_buf), "%s", expected.c_str());
	RawFileClass stack_owned(stack_buf);
	std::memset(stack_buf, 'X', sizeof(stack_buf) - 1);
	Check(stack_owned.File_Name() != NULL && std::strcmp(stack_owned.File_Name(), expected.c_str()) == 0,
		"RawFileClass copies caller filename instead of aliasing stack buffer");

	// 2. Temporary heap std::string::c_str() destroyed before File_Name() / Open().
	RawFileClass * heap_owned = nullptr;
	{
		std::string ephemeral = expected;
		heap_owned = new RawFileClass(ephemeral.c_str());
		std::fill(ephemeral.begin(), ephemeral.end(), 'Z');
	}
	Check(heap_owned->File_Name() != NULL && std::strcmp(heap_owned->File_Name(), expected.c_str()) == 0,
		"RawFileClass owns filename after caller temporary std::string is freed");

	// 3. Real Create / Write / Close / Is_Available / Size / Read / Delete round-trip.
	char const payload[] = "[Basic]\r\nName=TestRMG\r\n";
	int const payload_len = (int)(sizeof(payload) - 1);
	bool const opened_w = heap_owned->Open(RawFileClass::WRITE) != 0;
	Check(opened_w && heap_owned->Is_Open(), "RawFileClass opens write handle using owned path");
	int const wrote = heap_owned->Write(payload, payload_len);
	heap_owned->Close();
	Check(wrote == payload_len && heap_owned->Is_Available(), "RawFileClass writes payload and reports available");

	bool const opened_r = heap_owned->Open(RawFileClass::READ) != 0;
	Check(opened_r && heap_owned->Size() == payload_len, "RawFileClass reopens for read with exact byte size");
	char read_buf[64] = {};
	int const read_bytes = heap_owned->Read(read_buf, payload_len);
	heap_owned->Close();
	Check(read_bytes == payload_len && std::memcmp(read_buf, payload, (size_t)payload_len) == 0,
		"RawFileClass reads back exact RMG map bytes");
	Check(heap_owned->Delete() != 0 && !heap_owned->Is_Available(), "RawFileClass deletes test file cleanly");

	// 4. Null pointer and Set_Name reassignment safety.
	RawFileClass null_file((char const *)NULL);
	Check(null_file.File_Name() == NULL, "RawFileClass(NULL) safely leaves File_Name NULL");
	null_file.Set_Name(expected.c_str());
	Check(null_file.File_Name() != NULL && std::strcmp(null_file.File_Name(), expected.c_str()) == 0,
		"Set_Name assigns filename cleanly after NULL construction");

	delete heap_owned;
	RemoveDirectoryA(saved_dir.c_str());
	RemoveDirectoryA(sub_dir.c_str());

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
