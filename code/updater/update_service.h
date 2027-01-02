/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Pure C++20 thread-safe interface between the engine's updater subsystem and the
// native in-game UI. Intentionally exposes no Windows or updater_core headers.

enum class UpdatePhase {
	Idle,
	Checking,
	Scanning,
	UpToDate,
	UpdateAvailable,
	Verifying,
	VerifyClean,
	VerifyNeedsRepair,
	Downloading,
	VerifyingStaged,
	ReadyToRestart,
	Restarting,
	Error
};

struct UpdateSnapshot {
	uint64_t revision = 0;
	UpdatePhase phase = UpdatePhase::Idle;

	// Settings and lifecycle guards.
	bool auto_check_enabled = true;
	bool in_match = false;
	bool in_main_menu = true;
	bool update_checked = false;
	bool check_was_manual = false;
	bool is_repair_operation = false;
	bool can_cancel = false;
	bool can_retry = false;
	bool exit_requested = false;

	// Update availability and UI presentation flags.
	bool has_update = false;
	bool is_dismissed = false;
	bool show_menu_badge = false;
	bool should_auto_show_modal = false;
	bool is_offline_only = false;

	// Verified release metadata.
	std::string current_release_id;
	std::string latest_release_id;
	std::string engine_version;
	std::string channel;
	std::string summary;
	std::string patch_notes;
	std::string offline_notice;

	// Exact incremental delta computed against the live install directory.
	uint64_t files_to_update = 0;
	uint64_t files_to_delete = 0;
	uint64_t unchanged_files = 0;
	uint64_t download_bytes = 0;
	uint64_t raw_bytes = 0;

	// Live operation progress.
	uint64_t bytes_done = 0;
	uint64_t bytes_total = 0;
	uint64_t files_done = 0;
	uint64_t files_total = 0;
	std::string current_file;
	std::string stage_label;
	std::string error_message;

	// Verify & Repair results.
	uint64_t verify_corrupted_count = 0;
	uint64_t verify_missing_count = 0;
	uint64_t verify_checked_count = 0;
	uint64_t verify_total_count = 0;
	uint64_t repair_file_count = 0;
	uint64_t repair_download_bytes = 0;
	std::vector<std::string> verify_affected_files;

	bool Is_Busy(void) const
	{
		switch (phase) {
			case UpdatePhase::Checking:
			case UpdatePhase::Scanning:
			case UpdatePhase::Verifying:
			case UpdatePhase::Downloading:
			case UpdatePhase::VerifyingStaged:
			case UpdatePhase::Restarting:
				return(true);
			default:
				return(false);
		}
	}
};

class UpdateService {
	public:
		static UpdateService & Instance(void);

		// Engine lifecycle hooks.
		void Initialize(void);
		void Start_Background_Startup_Check(void);
		void Shutdown(void);

		// Authoritative engine state and match-safety guards.
		void Set_Match_Active(bool active);
		bool Is_Match_Active(void) const;
		void Set_In_Main_Menu(bool on_main_menu);
		bool Is_Exit_Requested(void) const;

		// Thread-safe polling API for UI views.
		uint64_t Revision(void) const;
		UpdateSnapshot Snapshot(void) const;

		// UI-triggered actions.
		void Check_For_Updates(void);
		void Start_Update_Download(void);
		// Spawns TSDE-Updater.exe for the staged payload and sets exit_requested on success.
		// Returns false and moves to UpdatePhase::Error (without exiting) if launch fails or a match is active.
		bool Launch_Staged_Update_And_Exit(void);
		void Start_Verify_And_Repair(void);
		void Start_Repair_Download(void);
		void Retry_Last_Action(void);
		void Cancel(void);
		void Remind_Me_Later(void);
		void Mark_Auto_Modal_Shown(void);
		void Clear_Transient_State(void);
		void Set_Auto_Check_Enabled(bool enabled);

		// Pure formatting helpers.
		static std::string Format_Byte_Size(uint64_t bytes);
		static std::string Format_Download_Summary(uint64_t download_bytes, uint64_t file_count);

	private:
		UpdateService(void);
		~UpdateService(void);
		UpdateService(UpdateService const &) = delete;
		UpdateService & operator = (UpdateService const &) = delete;

		struct Impl;
		Impl * Pimpl;
};
