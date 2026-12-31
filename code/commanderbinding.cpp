/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "commanderbinding.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <dpapi.h>

#include <array>
#include <cstring>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")

namespace Commander {

namespace {

constexpr std::string_view HEX = "0123456789abcdef";


bool Nonzero_Id(std::string_view id)
{
	return(id.size() == 32 && id.find_first_not_of(HEX) == id.npos && id.find_first_not_of('0') != id.npos);
}


std::string Make_Token(void)
{
	std::array<UCHAR, 16> bytes;
	if (BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) {
		return(std::string());
	}
	std::string token;
	for (auto byte : bytes) {
		token.push_back(HEX[byte >> 4]);
		token.push_back(HEX[byte & 15]);
	}
	return(token);
}

}


struct Binding::Handles
{
	HANDLE Profile = INVALID_HANDLE_VALUE;
	HANDLE Lock = INVALID_HANDLE_VALUE;

	~Handles(void)
	{
		if (Lock != INVALID_HANDLE_VALUE) CloseHandle(Lock);
		if (Profile != INVALID_HANDLE_VALUE) CloseHandle(Profile);
	}
};


Binding::Binding(void) : Files(std::make_unique<Handles>())
{
}


Binding::~Binding(void) = default;


bool Binding::Open_Folder(std::string const & directory, std::string const & name)
{
	if (Files->Profile != INVALID_HANDLE_VALUE || directory.empty() || name.empty()) return(false);
	std::string const profile = directory + name;
	Files->Profile = CreateFileA(profile.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
		nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
	BY_HANDLE_FILE_INFORMATION info{};
	if (Files->Profile == INVALID_HANDLE_VALUE || !GetFileInformationByHandle(Files->Profile, &info)
		|| !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return(false);

	Folder = directory;
	Path = directory + "OnlineCommander.dat";
	// Recreating a deleted profile under the same name must not inherit its cloud record.
	std::string normalized = name;
	CharLowerBuffA(normalized.data(), static_cast<DWORD>(normalized.size()));
	Owner = "OpenTS1 " + std::to_string(info.dwVolumeSerialNumber) + " " + std::to_string(info.nFileIndexHigh)
		+ " " + std::to_string(info.nFileIndexLow) + " " + normalized + "\n";
	return(true);
}


Binding::State Binding::Inspect(std::string const & directory, std::string const & name)
{
	Binding record;
	if (!record.Open_Folder(directory, name)) return(State::Other);
	return(record.Read(true));
}


bool Binding::Open(std::string const & directory, std::string const & name)
{
	if (!Open_Folder(directory, name)) return(false);
	Files->Lock = CreateFileA((Path + ".lock").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
		FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
	return(Files->Lock != INVALID_HANDLE_VALUE);
}


// True when the binding file belongs to no profile here, as after a reinstall of Windows or a deleted profile.
bool Binding::Abandoned(std::string const & directory)
{
	WIN32_FIND_DATAA find;
	HANDLE const handle = FindFirstFileA((directory + "*").c_str(), &find);
	if (handle == INVALID_HANDLE_VALUE) return(false);
	bool used = false;
	do {
		std::string const name = find.cFileName;
		if (!(find.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || name == "." || name == "..") continue;
		used = Inspect(directory, name) == State::Linked;
	} while (!used && FindNextFileA(handle, &find));
	bool const complete = used || GetLastError() == ERROR_NO_MORE_FILES;
	FindClose(handle);
	return(complete && !used);
}


bool Binding::Check(std::string_view identity, bool take_over)
{
	if (Files->Lock == INVALID_HANDLE_VALUE || !Nonzero_Id(identity)) return(false);
	Owner += identity;
	return(Read(false) != State::Other || (take_over && Abandoned(Folder)));
}


bool Binding::Adopt(std::string_view token)
{
	if (!Nonzero_Id(token)) return(false);
	Key = token;
	Stored = false;
	return(true);
}


Binding::State Binding::Read(bool preview)
{
	HANDLE file = CreateFileA(Path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) return(GetLastError() == ERROR_FILE_NOT_FOUND ? State::Local : State::Other);

	std::array<BYTE, 4096> bytes;
	DATA_BLOB blob{0, bytes.data()};
	bool const read = ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &blob.cbData, nullptr) != FALSE;
	CloseHandle(file);
	DATA_BLOB plain{};
	if (!read || !blob.cbData || blob.cbData >= bytes.size()
		|| !CryptUnprotectData(&blob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &plain)) return(State::Other);
	std::string_view const contents(reinterpret_cast<char const *>(plain.pbData), plain.cbData);
	size_t const offset = Owner.size() + (preview ? 32 : 0);
	bool const match = contents.starts_with(Owner) && contents.size() == offset + 32
		&& (!preview || Nonzero_Id(contents.substr(Owner.size(), 32))) && Nonzero_Id(contents.substr(offset));
	if (match && !preview) {
		Key = contents.substr(offset);
		Stored = true;
	}
	SecureZeroMemory(plain.pbData, plain.cbData);
	LocalFree(plain.pbData);
	return(match ? State::Linked : State::Other);
}


bool Binding::Reserve(void)
{
	if (Files->Lock == INVALID_HANDLE_VALUE) return(false);
	if (Stored) return(true);
	auto const token = Key.empty() ? Make_Token() : Key;
	if (!Nonzero_Id(token)) return(false);

	std::string contents = Owner + token;
	DATA_BLOB plain{static_cast<DWORD>(contents.size()), reinterpret_cast<BYTE *>(contents.data())};
	DATA_BLOB blob{};
	if (!CryptProtectData(&plain, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &blob)) return(false);
	std::string const temp = Path + "." + token + ".tmp";
	HANDLE file = CreateFileA(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
	DWORD wrote = 0;
	bool const saved = file != INVALID_HANDLE_VALUE && WriteFile(file, blob.pbData, blob.cbData, &wrote, nullptr)
		&& wrote == blob.cbData && FlushFileBuffers(file);
	LocalFree(blob.pbData);
	if (file == INVALID_HANDLE_VALUE) return(false);
	CloseHandle(file);
	// An abandoned or outdated binding can be in the way here; it is set aside, not destroyed.
	if (saved) MoveFileExA(Path.c_str(), (Path + ".old").c_str(), MOVEFILE_REPLACE_EXISTING);
	if (!saved || !MoveFileExA(temp.c_str(), Path.c_str(), MOVEFILE_WRITE_THROUGH)) {
		DeleteFileA(temp.c_str());
		return(false);
	}
	Key = token;
	Stored = true;
	return(true);
}

}
