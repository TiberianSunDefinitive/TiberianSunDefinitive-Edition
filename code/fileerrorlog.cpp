/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "fileerrorlog.h"

#include "dbgprint.h"

#include <atomic>
#include <cerrno>
#include <cstring>
#include <mutex>

namespace FileErrorLog
{
namespace
{
	std::mutex _LimiterMutex;
	Limiter _RunLimiter;
	std::atomic<bool> _DebugConsole{false};
	std::atomic<bool> _DebugFlag{false};
	thread_local ErrorDomain _CurrentDomain = ErrorDomain::Posix;

	std::string Normalize_Filename(char const * filename)
	{
		return (filename != nullptr && filename[0] != '\0') ? std::string(filename) : std::string("(unknown)");
	}
}

ScopedWin32Domain::ScopedWin32Domain(void) noexcept :
	Previous(_CurrentDomain)
{
	_CurrentDomain = ErrorDomain::Win32;
}

ScopedWin32Domain::~ScopedWin32Domain(void) noexcept
{
	_CurrentDomain = Previous;
}

bool Is_Enabled(bool is_debug_build, bool debug_console, bool debug_flag) noexcept
{
	return is_debug_build || debug_console || debug_flag;
}

void Set_Diagnostic_Flags(bool debug_console, bool debug_flag) noexcept
{
	_DebugConsole.store(debug_console, std::memory_order_relaxed);
	_DebugFlag.store(debug_flag, std::memory_order_relaxed);
}

char const * Posix_Error_Name(int error) noexcept
{
	switch (error) {
		case ENOENT: return "ENOENT";
		case EIO: return "EIO";
		case EBADF: return "EBADF";
		case ENOMEM: return "ENOMEM";
		case EACCES: return "EACCES";
		case EINVAL: return "EINVAL";
		default: break;
	}
	char const * text = std::strerror(error);
	return (text != nullptr && text[0] != '\0') ? text : "Unknown error";
}

std::string Sanitize_Error_Name(char const * raw)
{
	if (raw == nullptr) {
		return "Unknown error";
	}
	std::string name(raw);
	while (!name.empty() && (name.back() == '\r' || name.back() == '\n' || name.back() == ' ' || name.back() == '\t')) {
		name.pop_back();
	}
	return name.empty() ? std::string("Unknown error") : name;
}

std::string Resolve_Error_Name(int error, ErrorDomain domain)
{
	if (domain == ErrorDomain::Win32) {
		char const * raw_win32 = Last_Error_Text(static_cast<unsigned long>(error));
		if (raw_win32 != nullptr && raw_win32[0] != '\0') {
			return Sanitize_Error_Name(raw_win32);
		}
	}
	return Sanitize_Error_Name(Posix_Error_Name(error));
}

std::string Format_Line(int error, char const * error_name, char const * filename)
{
	std::string const clean_name = Sanitize_Error_Name(error_name);
	std::string const clean_file = Normalize_Filename(filename);
	return "File error " + std::to_string(error) + " (" + clean_name + "): " + clean_file;
}

Limiter::Verdict Limiter::Record(int error, char const * filename)
{
	if (Total >= MAX_TOTAL) {
		if (!CapNoticeEmitted) {
			CapNoticeEmitted = true;
			return Verdict::EmitCapNotice;
		}
		return Verdict::Suppress;
	}

	std::pair<int, std::string> const key(error, Normalize_Filename(filename));
	int & seen = Counts[key];
	if (seen >= MAX_PER_KEY) {
		return Verdict::Suppress;
	}
	seen++;
	Total++;
	return Verdict::Emit;
}

void Limiter::Reset(void)
{
	Counts.clear();
	Total = 0;
	CapNoticeEmitted = false;
}

void Log(int error, char const * filename)
{
#ifdef _DEBUG
	constexpr bool is_debug_build = true;
#else
	constexpr bool is_debug_build = false;
#endif
	if (!Is_Enabled(is_debug_build, _DebugConsole.load(std::memory_order_relaxed), _DebugFlag.load(std::memory_order_relaxed))) {
		return;
	}

	// Guard against recursive logging if writing to the debug log itself triggers a file error.
	static thread_local bool in_log = false;
	if (in_log) {
		return;
	}

	struct ScopeGuard
	{
		bool & Flag;
		~ScopeGuard(void) { Flag = false; }
	};
	in_log = true;
	ScopeGuard const guard{in_log};

	Limiter::Verdict verdict = Limiter::Verdict::Suppress;
	{
		std::lock_guard<std::mutex> lock(_LimiterMutex);
		verdict = _RunLimiter.Record(error, filename);
	}

	if (verdict == Limiter::Verdict::Suppress) {
		return;
	}
	if (verdict == Limiter::Verdict::EmitCapNotice) {
		DebugString("File error log limit (%d entries) reached; suppressing further file errors.\n", Limiter::MAX_TOTAL);
		return;
	}

	std::string const resolved = Resolve_Error_Name(error, _CurrentDomain);
	std::string const line = Format_Line(error, resolved.c_str(), filename);
	DebugString("%s\n", line.c_str());
}

}
