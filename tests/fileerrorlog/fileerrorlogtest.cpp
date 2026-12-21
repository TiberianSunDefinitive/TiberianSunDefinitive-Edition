/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit and RawFileClass tests for diagnostic file error logging (#498).

#include "fileerrorlog.h"
#include "dbgprint.h"
#include "rawfile.h"

#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {

int Failures = 0;
std::vector<std::string> CapturedLogs;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

class CapturingRawFile final : public RawFileClass
{
	public:
		using RawFileClass::RawFileClass;

		int ErrorCount = 0;
		int LastError = 0;
		std::string LastFilename;

		void Error(int error, int canretry, char const * filename) override
		{
			ErrorCount++;
			LastError = error;
			LastFilename = filename != nullptr ? filename : "";
			RawFileClass::Error(error, canretry, filename);
		}
};

}

void __cdecl DebugString(char const * string, ...)
{
	char buffer[1024];
	va_list args;
	va_start(args, string);
	std::vsnprintf(buffer, sizeof(buffer), string, args);
	va_end(args);
	CapturedLogs.emplace_back(buffer);
}

char const * Last_Error_Text(unsigned long error)
{
	if (error == ERROR_FILE_NOT_FOUND) {
		return "File not found.\r\n";
	}
	if (error == ERROR_ACCESS_DENIED) {
		return "Access is denied.\r\n";
	}
	if (error == ERROR_INVALID_PARAMETER) {
		return "The parameter is incorrect.\r\n";
	}
	if (error == 13) {
		return "The data is invalid.\r\n";
	}
	if (error == 12) {
		return "The access code is invalid.\r\n";
	}
	if (error == 22) {
		return "The device does not recognize the command.\r\n";
	}
	return "";
}

int main(void)
{
	Check(!FileErrorLog::Is_Enabled(false, false, false), "disabled in release without diagnostic flags");
	Check(FileErrorLog::Is_Enabled(false, true, false), "enabled in release with Debug_Console");
	Check(FileErrorLog::Is_Enabled(false, false, true), "enabled in release with Debug_Flag");
	Check(FileErrorLog::Is_Enabled(true, false, false), "enabled in debug builds");

	Check(FileErrorLog::Sanitize_Error_Name("File not found.\r\n  ") == "File not found.", "strips trailing CR/LF and whitespace");
	Check(FileErrorLog::Sanitize_Error_Name(nullptr) == "Unknown error", "null error name falls back");
	Check(FileErrorLog::Sanitize_Error_Name("\r\n") == "Unknown error", "empty error name falls back");
	Check(FileErrorLog::Format_Line(2, "File not found.\r\n", "MISSING.INI") == "File error 2 (File not found.): MISSING.INI", "formats code, name, and filename");
	Check(FileErrorLog::Format_Line(5, "Access is denied.", nullptr) == "File error 5 (Access is denied.): (unknown)", "null filename formats as (unknown)");

	Check(FileErrorLog::Resolve_Error_Name(ENOENT, FileErrorLog::ErrorDomain::Posix) == "ENOENT", "POSIX ENOENT uses symbolic name");
	Check(FileErrorLog::Resolve_Error_Name(EIO, FileErrorLog::ErrorDomain::Posix) == "EIO", "POSIX EIO uses symbolic name");
	Check(FileErrorLog::Resolve_Error_Name(EBADF, FileErrorLog::ErrorDomain::Posix) == "EBADF", "POSIX EBADF uses symbolic name");
	Check(FileErrorLog::Resolve_Error_Name(ENOMEM, FileErrorLog::ErrorDomain::Posix) == "ENOMEM", "POSIX ENOMEM avoids Win32 mislabel");
	Check(FileErrorLog::Resolve_Error_Name(EACCES, FileErrorLog::ErrorDomain::Posix) == "EACCES", "POSIX EACCES avoids Win32 mislabel");
	Check(FileErrorLog::Resolve_Error_Name(EINVAL, FileErrorLog::ErrorDomain::Posix) == "EINVAL", "POSIX EINVAL avoids Win32 mislabel");
	Check(FileErrorLog::Resolve_Error_Name(ERROR_FILE_NOT_FOUND, FileErrorLog::ErrorDomain::Win32) == "File not found.", "Win32 domain uses Last_Error_Text");
	Check(FileErrorLog::Resolve_Error_Name(ERROR_ACCESS_DENIED, FileErrorLog::ErrorDomain::Win32) == "Access is denied.", "Win32 access denied uses Last_Error_Text");

	FileErrorLog::Limiter limiter;
	bool first_four_emit = true;
	for (int i = 0; i < FileErrorLog::Limiter::MAX_PER_KEY; i++) {
		first_four_emit = first_four_emit && limiter.Record(2, "A.MIX") == FileErrorLog::Limiter::Verdict::Emit;
	}
	Check(first_four_emit, "limiter emits up to MAX_PER_KEY for the same error and file");
	Check(limiter.Record(2, "A.MIX") == FileErrorLog::Limiter::Verdict::Suppress, "limiter suppresses past MAX_PER_KEY");
	Check(limiter.Record(2, "B.MIX") == FileErrorLog::Limiter::Verdict::Emit, "limiter still emits a different filename");

	limiter.Reset();
	bool cap_ok = true;
	for (int i = 0; i < FileErrorLog::Limiter::MAX_TOTAL; i++) {
		std::string name = "F" + std::to_string(i) + ".MIX";
		cap_ok = cap_ok && limiter.Record(2, name.c_str()) == FileErrorLog::Limiter::Verdict::Emit;
	}
	Check(cap_ok, "limiter emits MAX_TOTAL unique errors");
	Check(limiter.Record(2, "OVER.MIX") == FileErrorLog::Limiter::Verdict::EmitCapNotice, "limiter emits one cap notice at limit");
	Check(limiter.Record(2, "OVER2.MIX") == FileErrorLog::Limiter::Verdict::Suppress, "limiter suppresses after cap notice");

	// Exercise RawFileClass::Open on a missing temp file and Read on a write-only temp file.
	FileErrorLog::Set_Diagnostic_Flags(true, false);
	CapturedLogs.clear();
	std::filesystem::path const temp_dir = std::filesystem::temp_directory_path() / "opents_fileerrorlog_test";
	std::filesystem::create_directories(temp_dir);
	std::filesystem::path const missing_path = temp_dir / "definitely_missing_498.bin";
	std::filesystem::remove(missing_path);

	CapturingRawFile missing(missing_path.string().c_str());
	bool const opened_missing = missing.Open(FileClass::READ) != 0;
	Check(!opened_missing && missing.ErrorCount == 1 && missing.LastError != 0, "missing Open returns false and reports Error once");
	Check(!CapturedLogs.empty() && CapturedLogs.back().find("definitely_missing_498.bin") != std::string::npos, "missing Open logs filename");

	std::filesystem::path const write_only_path = temp_dir / "write_only_498.bin";
	CapturedLogs.clear();
	CapturingRawFile write_only(write_only_path.string().c_str());
	bool const opened_write = write_only.Open(FileClass::WRITE) != 0;
	Check(opened_write, "temp write-only file opens");
	char buf[16] = {};
	int const got = write_only.Read(buf, sizeof(buf));
	write_only.Close();
	std::filesystem::remove(write_only_path);
	std::filesystem::remove(temp_dir);
	Check(got == 0 && write_only.ErrorCount == 1 && write_only.LastError != 0, "Read on write-only file returns 0 and reports Error once without looping");
	Check(!CapturedLogs.empty() && CapturedLogs.back().find("write_only_498.bin") != std::string::npos, "failed Read logs filename");

	CapturedLogs.clear();
	SetLastError(ERROR_FILE_NOT_FOUND);
	CapturingRawFile invalid_rights("invalid_rights_498.bin");
	bool const opened_invalid = invalid_rights.Open(0) != 0;
	Check(!opened_invalid && invalid_rights.ErrorCount == 1 && invalid_rights.LastError == ERROR_INVALID_PARAMETER, "invalid rights reports ERROR_INVALID_PARAMETER instead of stale error");
	Check(!CapturedLogs.empty() && CapturedLogs.back().find("The parameter is incorrect.") != std::string::npos, "invalid rights logs Win32 parameter error");

	return Failures == 0 ? 0 : 1;
}
