/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <map>
#include <string>
#include <utility>

namespace FileErrorLog
{
	enum class ErrorDomain
	{
		Posix,
		Win32,
	};

	/// <summary>
	/// Marks file-error reports on the current thread as Win32 GetLastError() codes within this scope.
	/// </summary>
	struct ScopedWin32Domain
	{
		ErrorDomain Previous;

		ScopedWin32Domain(void) noexcept;
		~ScopedWin32Domain(void) noexcept;
		ScopedWin32Domain(ScopedWin32Domain const &) = delete;
		ScopedWin32Domain & operator=(ScopedWin32Domain const &) = delete;
	};

	bool Is_Enabled(bool is_debug_build, bool debug_console, bool debug_flag) noexcept;
	void Set_Diagnostic_Flags(bool debug_console, bool debug_flag) noexcept;
	char const * Posix_Error_Name(int error) noexcept;
	std::string Resolve_Error_Name(int error, ErrorDomain domain);
	std::string Sanitize_Error_Name(char const * raw);
	std::string Format_Line(int error, char const * error_name, char const * filename);

	/// <summary>
	/// Bounds repeated file-error log lines per (error, filename) pair and across the run.
	/// </summary>
	struct Limiter
	{
		static constexpr int MAX_PER_KEY = 4;
		static constexpr int MAX_TOTAL = 256;

		enum class Verdict { Emit, Suppress, EmitCapNotice };

		Verdict Record(int error, char const * filename);
		void Reset(void);

		std::map<std::pair<int, std::string>, int> Counts;
		int Total = 0;
		bool CapNoticeEmitted = false;
	};

	/// <summary>
	/// Writes a bounded diagnostic line for a file error when diagnostic logging is active.
	/// Never exits, asserts, or modifies errno/GetLastError semantics for callers.
	/// </summary>
	void Log(int error, char const * filename);
}
