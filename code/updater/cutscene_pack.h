/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

// Optional CnCNet-style external cutscene pack downloader.
// Reuses updater_core's WinHTTP, SHA-256, Ed25519, and .tspd streaming extractor.

namespace CutscenePack {

enum class Phase {
	Idle,
	FetchingManifest,
	Downloading,
	Swapping,
	Completed,
	Cancelled,
	Error
};

struct Progress {
	Phase phase = Phase::Idle;
	uint64_t bytes_done = 0;
	uint64_t bytes_total = 0;
	uint32_t files_done = 0;
	uint32_t files_total = 0;
	std::string current_file;
	std::string stage_label;
};

struct Request {
	std::string manifest_url;   // HTTPS URL (or loopback HTTP / local path for tests). Never hardcoded.
	std::string dest_dir;       // Target folder (e.g. %LOCALAPPDATA%\TiberianSunDefinitive\Cutscenes).
	std::string sig_url;        // Optional detached Ed25519 signature URL/path.
	std::string pubkey_hex;     // Optional Ed25519 pubkey ("<64hex>" or "<key_id>:<64hex>").
	uint32_t connect_timeout_ms = 5000;
	uint32_t receive_timeout_ms = 30000;
	uint32_t max_retries = 3;
	std::function<void(void)> on_before_swap;
	std::function<void(void)> on_swap_rollback;
	std::function<void(void)> on_after_swap;
};

struct Result {
	bool ok = false;
	bool cancelled = false;
	uint32_t files_installed = 0;
	uint64_t bytes_installed = 0;
	std::string error_message;
};

using ProgressFn = std::function<void(Progress const &)>;

// Synchronous downloader/verifier/atomic-swapper (unit-testable without engine globals).
Result Install_Pack(
	Request const & req,
	ProgressFn const & on_progress = nullptr,
	std::atomic<bool> const * cancel = nullptr);

struct Snapshot {
	uint64_t revision = 0;
	Phase phase = Phase::Idle;
	uint64_t bytes_done = 0;
	uint64_t bytes_total = 0;
	uint32_t files_done = 0;
	uint32_t files_total = 0;
	std::string current_file;
	std::string stage_label;
	std::string error_message;
	std::string installed_dir;

	bool Is_Busy(void) const
	{
		return(phase == Phase::FetchingManifest
			|| phase == Phase::Downloading
			|| phase == Phase::Swapping);
	}
};

// Thread-safe singleton service wired to CutscenePath for the in-game UI.
class Service {
	public:
		static Service & Instance(void);

		uint64_t Revision(void) const;
		Snapshot Get_Snapshot(void) const;
		bool Start_Download(std::string const & dest_dir_override = {});
		void Cancel(void);
		void Clear_Status(void);
		void Shutdown(void);

	private:
		Service(void);
		~Service(void);
		Service(Service const &) = delete;
		Service & operator = (Service const &) = delete;

		struct Impl;
		Impl * Pimpl;
};

} // namespace CutscenePack
