/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "updater/update_service.h"

#include "dbgprint.h"
#include "gamedirs.h"
#include "globals.h"
#include "modemaps.h"
#include "opents_version.h"
#include "spawner.h"
#include "updater/update_config.h"

#include <updater/updater_core.h>

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

constexpr size_t MAX_VERIFY_AFFECTED_LIST = 20;

enum class JobKind {
	None,
	StartupCheck,
	ManualCheck,
	DownloadUpdate,
	VerifyInstall,
	DownloadRepair
};

std::filesystem::path Utf8_To_Path(std::string const & utf8)
{
	if (utf8.empty()) {
		return {};
	}
	int const needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
	if (needed <= 0) {
		return(std::filesystem::path(utf8));
	}
	std::wstring wide(static_cast<size_t>(needed), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), needed);
	return(std::filesystem::path(wide));
}

std::filesystem::path Resolve_Exe_Path(void)
{
	std::wstring buf(MAX_PATH, L'\0');
	for (;;) {
		DWORD const len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
		if (len == 0) {
			return {};
		}
		if (len < buf.size() - 1) {
			buf.resize(len);
			return(std::filesystem::path(buf));
		}
		buf.resize(buf.size() * 2);
	}
}

std::filesystem::path Resolve_Target_Dir(void)
{
	std::string const cli_dir = UpdateConfig::Global().Effective_Target_Dir();
	if (!cli_dir.empty()) {
		return(Utf8_To_Path(cli_dir));
	}
	std::filesystem::path const exe_path = Resolve_Exe_Path();
	return(exe_path.empty() ? std::filesystem::current_path() : exe_path.parent_path());
}

std::string Fallback_Current_Release_Id(void)
{
	if (!Deployment_Project_Version().empty()) {
		return(Deployment_Project_Version());
	}
	return(OPENTS_VERSION);
}

tsde::updater::VerifyOptions Build_Verify_Options(bool background_startup)
{
	tsde::updater::VerifyOptions opts;
	opts.allow_test_pubkey_hex = UpdateConfig::Global().Effective_Test_Pubkey_Hex();
	if (background_startup) {
		opts.connect_timeout_ms = 3000;
		opts.receive_timeout_ms = 5000;
		opts.max_retries = 1;
	} else {
		opts.connect_timeout_ms = 5000;
		opts.receive_timeout_ms = 15000;
		opts.max_retries = 3;
	}
	return(opts);
}

std::string Friendly_Error_Message(tsde::updater::Result const & res, char const * fallback)
{
	if (!res.message.empty()) {
		return(res.message);
	}
	switch (res.code) {
		case tsde::updater::StatusCode::NetworkError:
			return("Could not reach the update server. Check your internet connection and try again.");
		case tsde::updater::StatusCode::CryptoFailed:
			return("Update signature verification failed. The download was rejected for safety.");
		case tsde::updater::StatusCode::PolicyRejected:
			return("This update is not compatible with the current installation.");
		case tsde::updater::StatusCode::SafetyConflict:
			return("Local file conflicts prevented the update from proceeding.");
		case tsde::updater::StatusCode::ProcessRunning:
			return("Another game process is still running inside the installation folder.");
		case tsde::updater::StatusCode::InsufficientSpace:
			return("Not enough free disk space is available to stage the update.");
		case tsde::updater::StatusCode::ElevationRequired:
			return("Administrator permission is required to update this installation folder.");
		default:
			return(fallback != nullptr ? fallback : "An unexpected updater error occurred.");
	}
}

bool Channels_Compatible(std::string const & configured, std::string const & feed_channel)
{
	if (configured.empty() || feed_channel.empty()) {
		return(true);
	}
	bool const cfg_public = (configured == "public" || configured == "public-overlay");
	bool const feed_public = (feed_channel == "public" || feed_channel == "public-overlay");
	bool const cfg_full = (configured == "full" || configured == "full-offline");
	bool const feed_full = (feed_channel == "full" || feed_channel == "full-offline");
	if (cfg_public && feed_public) {
		return(true);
	}
	if (cfg_full && feed_full) {
		return(true);
	}
	return(_stricmp(configured.c_str(), feed_channel.c_str()) == 0);
}

} // namespace


struct UpdateService::Impl {
	mutable std::mutex mutex;
	std::condition_variable cv;
	std::thread worker;

	std::atomic<uint64_t> revision{0};
	std::atomic<bool> in_match{false};
	std::atomic<bool> exit_requested{false};
	tsde::updater::CancelToken cancel_token{false};

	bool initialized = false;
	bool shutting_down = false;
	bool worker_running = false;
	bool auto_modal_shown_this_session = false;

	JobKind pending_job = JobKind::None;
	JobKind last_failed_job = JobKind::None;

	UpdateSnapshot snapshot;

	// Cached verified metadata and plans (protected by mutex).
	bool has_cached_update = false;
	tsde::updater::UpdateFeed cached_feed;
	tsde::updater::PatchManifest cached_manifest;
	tsde::updater::UpdatePlan cached_update_plan;

	bool has_cached_repair = false;
	tsde::updater::PatchManifest cached_repair_manifest;
	tsde::updater::UpdatePlan cached_repair_plan;

	void Bump_Revision_Locked(void)
	{
		uint64_t const next = revision.fetch_add(1, std::memory_order_acq_rel) + 1;
		snapshot.revision = next;
	}

	void Recompute_Visibility_Locked(void)
	{
		bool const match_now = in_match.load(std::memory_order_acquire);
		snapshot.in_match = match_now;
		snapshot.exit_requested = exit_requested.load(std::memory_order_acquire);
		snapshot.auto_check_enabled = UpdateConfig::Global().Effective_Auto_Check();

		std::string const dismissed = UpdateConfig::Global().Effective_Dismissed_Version();
		snapshot.is_dismissed = snapshot.has_update
			&& !snapshot.latest_release_id.empty()
			&& !dismissed.empty()
			&& _stricmp(dismissed.c_str(), snapshot.latest_release_id.c_str()) == 0;

		snapshot.show_menu_badge = snapshot.has_update && !match_now;
		snapshot.should_auto_show_modal = snapshot.has_update
			&& !snapshot.is_dismissed
			&& !auto_modal_shown_this_session
			&& !match_now
			&& snapshot.in_main_menu
			&& !snapshot.Is_Busy();
	}

	void Ensure_Worker_Locked(void)
	{
		if (worker_running || shutting_down) {
			return;
		}
		worker_running = true;
		worker = std::thread([this]() { Worker_Loop(); });
	}

	void Enqueue_Job(JobKind kind, UpdatePhase immediate_phase, char const * immediate_stage, bool is_repair, bool manual)
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (shutting_down) {
			return;
		}
		Ensure_Worker_Locked();
		cancel_token.store(true, std::memory_order_release);
		pending_job = kind;

		snapshot.phase = immediate_phase;
		snapshot.stage_label = immediate_stage != nullptr ? immediate_stage : "";
		snapshot.error_message.clear();
		snapshot.current_file.clear();
		snapshot.bytes_done = 0;
		snapshot.bytes_total = 0;
		snapshot.files_done = 0;
		snapshot.files_total = 0;
		snapshot.is_repair_operation = is_repair;
		snapshot.check_was_manual = manual;
		snapshot.can_cancel = manual;
		snapshot.can_retry = false;
		Recompute_Visibility_Locked();
		Bump_Revision_Locked();
		cv.notify_one();
	}

	void Restore_Rest_Phase_Locked(void)
	{
		snapshot.can_cancel = false;
		snapshot.can_retry = false;
		snapshot.error_message.clear();
		snapshot.current_file.clear();
		snapshot.stage_label.clear();
		snapshot.bytes_done = 0;
		snapshot.bytes_total = 0;
		snapshot.files_done = 0;
		snapshot.files_total = 0;
		if (snapshot.has_update) {
			snapshot.phase = UpdatePhase::UpdateAvailable;
		} else if (snapshot.update_checked) {
			snapshot.phase = UpdatePhase::UpToDate;
		} else {
			snapshot.phase = UpdatePhase::Idle;
		}
		Recompute_Visibility_Locked();
		Bump_Revision_Locked();
	}

	void Worker_Loop(void)
	{
		for (;;) {
			JobKind job = JobKind::None;
			{
				std::unique_lock<std::mutex> lock(mutex);
				cv.wait(lock, [this]() {
					return(shutting_down || pending_job != JobKind::None);
				});
				if (shutting_down) {
					break;
				}
				job = pending_job;
				pending_job = JobKind::None;
				cancel_token.store(false, std::memory_order_release);
			}

			switch (job) {
				case JobKind::StartupCheck:
					Run_Check(false);
					break;
				case JobKind::ManualCheck:
					Run_Check(true);
					break;
				case JobKind::DownloadUpdate:
					Run_Stage_Download(false);
					break;
				case JobKind::VerifyInstall:
					Run_Verify_Install();
					break;
				case JobKind::DownloadRepair:
					Run_Stage_Download(true);
					break;
				case JobKind::None:
					break;
			}
		}
	}

	void Set_Error(JobKind failed_job, std::string const & message, bool retryable)
	{
		std::lock_guard<std::mutex> lock(mutex);
		last_failed_job = failed_job;
		snapshot.phase = UpdatePhase::Error;
		snapshot.error_message = message;
		snapshot.stage_label = "Update failed";
		snapshot.can_cancel = false;
		snapshot.can_retry = retryable;
		Recompute_Visibility_Locked();
		Bump_Revision_Locked();
	}

	bool Check_Cancelled_Or_Aborted(void)
	{
		if (cancel_token.load(std::memory_order_acquire)) {
			std::lock_guard<std::mutex> lock(mutex);
			if (pending_job == JobKind::None && !shutting_down) {
				Restore_Rest_Phase_Locked();
			}
			return(true);
		}
		return(false);
	}

	void Run_Check(bool manual)
	{
		std::string const feed_url = UpdateConfig::Global().Effective_Feed_Url();
		std::string const configured_channel = UpdateConfig::Global().Effective_Channel();
		std::filesystem::path const target_dir = Resolve_Target_Dir();
		tsde::updater::VerifyOptions const opts = Build_Verify_Options(!manual);

		auto handle_failure = [&](tsde::updater::Result const & res, char const * fallback) {
			if (res.code == tsde::updater::StatusCode::Cancelled || cancel_token.load(std::memory_order_acquire)) {
				Check_Cancelled_Or_Aborted();
				return;
			}
			DebugString("[Updater] %s check failed (%d): %s\n",
				manual ? "Manual" : "Background",
				static_cast<int>(res.code),
				res.message.c_str());
			if (manual) {
				Set_Error(JobKind::ManualCheck, Friendly_Error_Message(res, fallback), true);
			} else {
				std::lock_guard<std::mutex> lock(mutex);
				if (pending_job == JobKind::None) {
					Restore_Rest_Phase_Locked();
				}
			}
		};

		if (feed_url.empty()) {
			handle_failure(
				tsde::updater::Result::Error(tsde::updater::StatusCode::InvalidArgs, "No update feed URL is configured."),
				"No update feed URL is configured.");
			return;
		}

		{
			std::lock_guard<std::mutex> lock(mutex);
			snapshot.phase = UpdatePhase::Checking;
			snapshot.stage_label = "Checking for updates...";
			snapshot.can_cancel = manual;
			Recompute_Visibility_Locked();
			Bump_Revision_Locked();
		}

		tsde::updater::UpdateFeed feed;
		tsde::updater::Result res = tsde::updater::FetchAndVerifyFeed(feed_url, opts, feed, &cancel_token);
		if (!res.ok()) {
			handle_failure(res, "Could not reach the update server.");
			return;
		}
		if (Check_Cancelled_Or_Aborted()) {
			return;
		}

		if (!Channels_Compatible(configured_channel, feed.channel)) {
			DebugString("[Updater] Feed channel '%s' does not match configured channel '%s'.\n",
				feed.channel.c_str(), configured_channel.c_str());
			std::lock_guard<std::mutex> lock(mutex);
			snapshot.update_checked = true;
			snapshot.has_update = false;
			snapshot.phase = UpdatePhase::UpToDate;
			snapshot.stage_label = "Up to date";
			snapshot.can_cancel = false;
			Recompute_Visibility_Locked();
			Bump_Revision_Locked();
			return;
		}

		// Offline-only release notice without a downloadable manifest.
		if (feed.offline_only && feed.manifest_url.empty()) {
			tsde::updater::InstallState state;
			tsde::updater::DetectInstallState(target_dir, nullptr, state);
			std::string const current_id = !state.release_id.empty() ? state.release_id : Fallback_Current_Release_Id();
			bool const newer = tsde::updater::CompareReleaseId(current_id, feed.release_id) < 0;

			std::lock_guard<std::mutex> lock(mutex);
			snapshot.update_checked = true;
			snapshot.current_release_id = current_id;
			snapshot.latest_release_id = feed.release_id;
			snapshot.engine_version = feed.engine_version;
			snapshot.channel = feed.channel;
			snapshot.summary = feed.summary;
			snapshot.patch_notes = feed.patch_notes;
			snapshot.is_offline_only = true;
			snapshot.offline_notice = !feed.offline_notice.empty()
				? feed.offline_notice
				: "This release requires the offline full update package.";
			snapshot.has_update = newer;
			snapshot.files_to_update = 0;
			snapshot.files_to_delete = 0;
			snapshot.unchanged_files = 0;
			snapshot.download_bytes = 0;
			snapshot.raw_bytes = 0;
			snapshot.can_cancel = false;
			snapshot.phase = newer ? UpdatePhase::UpdateAvailable : UpdatePhase::UpToDate;
			snapshot.stage_label = newer ? "Update available" : "Up to date";
			has_cached_update = false;
			cached_feed = feed;
			Recompute_Visibility_Locked();
			Bump_Revision_Locked();
			return;
		}

		tsde::updater::PatchManifest manifest;
		res = tsde::updater::FetchAndVerifyManifest(feed, opts, manifest, &cancel_token);
		if (!res.ok()) {
			handle_failure(res, "Failed to verify the signed update manifest.");
			return;
		}
		if (Check_Cancelled_Or_Aborted()) {
			return;
		}

		{
			std::lock_guard<std::mutex> lock(mutex);
			snapshot.phase = UpdatePhase::Scanning;
			snapshot.stage_label = "Scanning installed files...";
			snapshot.files_done = 0;
			snapshot.files_total = manifest.files.size();
			Recompute_Visibility_Locked();
			Bump_Revision_Locked();
		}

		tsde::updater::InstallState state;
		tsde::updater::DetectInstallState(target_dir, &manifest, state);
		std::string const current_id = !state.release_id.empty() ? state.release_id : Fallback_Current_Release_Id();

		// Never offer a downgrade when the installed release is already newer than the feed.
		if (!feed.release_id.empty() && tsde::updater::CompareReleaseId(current_id, feed.release_id) > 0) {
			std::lock_guard<std::mutex> lock(mutex);
			snapshot.update_checked = true;
			snapshot.current_release_id = current_id;
			snapshot.latest_release_id = feed.release_id;
			snapshot.has_update = false;
			snapshot.phase = UpdatePhase::UpToDate;
			snapshot.stage_label = "Up to date";
			snapshot.can_cancel = false;
			Recompute_Visibility_Locked();
			Bump_Revision_Locked();
			return;
		}

		auto scan_progress = [this](tsde::updater::ProgressInfo const & p) {
			std::lock_guard<std::mutex> lock(mutex);
			snapshot.files_done = p.files_done;
			snapshot.files_total = p.files_total;
			snapshot.bytes_done = p.bytes_done;
			snapshot.bytes_total = p.bytes_total;
			snapshot.current_file = p.current_file;
			Bump_Revision_Locked();
		};

		tsde::updater::UpdatePlan plan;
		res = tsde::updater::BuildUpdatePlan(
			target_dir, manifest, false, false, state, plan, scan_progress, &cancel_token);
		if (!res.ok()) {
			// Policy rejection when already on the same or newer version is up-to-date, not an error.
			if (res.code == tsde::updater::StatusCode::PolicyRejected
				&& !manifest.release_id.empty()
				&& tsde::updater::CompareReleaseId(current_id, manifest.release_id) >= 0) {
				std::lock_guard<std::mutex> lock(mutex);
				snapshot.update_checked = true;
				snapshot.current_release_id = current_id;
				snapshot.latest_release_id = manifest.release_id;
				snapshot.has_update = false;
				snapshot.phase = UpdatePhase::UpToDate;
				snapshot.stage_label = "Up to date";
				snapshot.can_cancel = false;
				Recompute_Visibility_Locked();
				Bump_Revision_Locked();
				return;
			}
			handle_failure(res, "Could not calculate the incremental update plan.");
			return;
		}
		if (Check_Cancelled_Or_Aborted()) {
			return;
		}

		bool const has_changes = !plan.up_to_date
			&& (plan.files_to_download > 0 || plan.files_to_delete > 0);
		bool const is_newer_release = !manifest.release_id.empty()
			&& tsde::updater::CompareReleaseId(current_id, manifest.release_id) < 0;
		bool const update_available = has_changes || (is_newer_release && feed.offline_only);

		std::lock_guard<std::mutex> lock(mutex);
		snapshot.update_checked = true;
		snapshot.current_release_id = current_id;
		snapshot.latest_release_id = !feed.release_id.empty() ? feed.release_id : manifest.release_id;
		snapshot.engine_version = !feed.engine_version.empty() ? feed.engine_version : manifest.engine_version;
		snapshot.channel = !feed.channel.empty() ? feed.channel : manifest.channel;
		snapshot.summary = feed.summary;
		snapshot.patch_notes = feed.patch_notes;
		snapshot.is_offline_only = feed.offline_only;
		snapshot.offline_notice = feed.offline_notice;
		if (snapshot.is_offline_only && snapshot.offline_notice.empty()) {
			snapshot.offline_notice = "This release requires the offline full update package.";
		}

		snapshot.files_to_update = plan.files_to_download;
		snapshot.files_to_delete = plan.files_to_delete;
		snapshot.unchanged_files = plan.files_unchanged;
		snapshot.download_bytes = plan.total_download_bytes;
		snapshot.raw_bytes = plan.total_raw_bytes;
		snapshot.has_update = update_available;
		snapshot.can_cancel = false;
		snapshot.can_retry = false;
		snapshot.error_message.clear();
		snapshot.current_file.clear();

		if (update_available) {
			cached_feed = std::move(feed);
			cached_manifest = std::move(manifest);
			cached_update_plan = std::move(plan);
			has_cached_update = true;
			snapshot.phase = UpdatePhase::UpdateAvailable;
			snapshot.stage_label = "Update available";
			DebugString("[Updater] Update %s available: %llu files, %s download.\n",
				snapshot.latest_release_id.c_str(),
				static_cast<unsigned long long>(snapshot.files_to_update),
				UpdateConfig::Format_Byte_Size(snapshot.download_bytes).c_str());
		} else {
			has_cached_update = false;
			snapshot.phase = UpdatePhase::UpToDate;
			snapshot.stage_label = "Up to date";
			DebugString("[Updater] Installation is up to date (%s).\n", current_id.c_str());
		}

		Recompute_Visibility_Locked();
		Bump_Revision_Locked();
	}

	void Run_Verify_Install(void)
	{
		std::filesystem::path const target_dir = Resolve_Target_Dir();
		std::string const feed_url = UpdateConfig::Global().Effective_Feed_Url();
		tsde::updater::VerifyOptions const opts = Build_Verify_Options(false);

		{
			std::lock_guard<std::mutex> lock(mutex);
			snapshot.phase = UpdatePhase::Verifying;
			snapshot.is_repair_operation = true;
			snapshot.stage_label = "Checking for updates...";
			snapshot.verify_corrupted_count = 0;
			snapshot.verify_missing_count = 0;
			snapshot.verify_checked_count = 0;
			snapshot.verify_total_count = 0;
			snapshot.repair_file_count = 0;
			snapshot.repair_download_bytes = 0;
			snapshot.verify_affected_files.clear();
			snapshot.can_cancel = true;
			Recompute_Visibility_Locked();
			Bump_Revision_Locked();
		}

		tsde::updater::PatchManifest manifest;
		bool have_manifest = false;
		bool has_fallback_manifest = false;
		{
			std::lock_guard<std::mutex> lock(mutex);
			has_fallback_manifest = has_cached_update;
		}

		if (!feed_url.empty()) {
			tsde::updater::UpdateFeed feed;
			tsde::updater::Result feed_res = tsde::updater::FetchAndVerifyFeed(feed_url, opts, feed, &cancel_token);
			if (feed_res.code == tsde::updater::StatusCode::Cancelled || Check_Cancelled_Or_Aborted()) {
				Check_Cancelled_Or_Aborted();
				return;
			}
			if (feed_res.ok() && !feed.manifest_url.empty()) {
				tsde::updater::Result man_res = tsde::updater::FetchAndVerifyManifest(feed, opts, manifest, &cancel_token);
				if (man_res.code == tsde::updater::StatusCode::Cancelled || Check_Cancelled_Or_Aborted()) {
					Check_Cancelled_Or_Aborted();
					return;
				}
				if (man_res.ok()) {
					have_manifest = true;
				} else if (!has_fallback_manifest) {
					Set_Error(JobKind::VerifyInstall, Friendly_Error_Message(man_res, "Failed to verify manifest."), true);
					return;
				}
			} else if (!has_fallback_manifest) {
				Set_Error(JobKind::VerifyInstall, Friendly_Error_Message(feed_res, "Could not fetch signed manifest for verification."), true);
				return;
			}
		}

		if (!have_manifest) {
			std::lock_guard<std::mutex> lock(mutex);
			if (has_cached_update) {
				manifest = cached_manifest;
				have_manifest = true;
			}
		}
		if (!have_manifest) {
			Set_Error(JobKind::VerifyInstall, "No signed manifest is available to verify installed files.", true);
			return;
		}
		if (Check_Cancelled_Or_Aborted()) {
			return;
		}

		{
			std::lock_guard<std::mutex> lock(mutex);
			snapshot.phase = UpdatePhase::Verifying;
			snapshot.stage_label = "Scanning installed files...";
			snapshot.files_done = 0;
			snapshot.files_total = manifest.files.size();
			snapshot.verify_total_count = manifest.files.size();
			Bump_Revision_Locked();
		}

		tsde::updater::InstallState state;
		tsde::updater::DetectInstallState(target_dir, &manifest, state);

		auto scan_progress = [this](tsde::updater::ProgressInfo const & p) {
			std::lock_guard<std::mutex> lock(mutex);
			snapshot.files_done = p.files_done;
			snapshot.files_total = p.files_total;
			snapshot.verify_checked_count = p.files_done;
			snapshot.verify_total_count = p.files_total;
			snapshot.bytes_done = p.bytes_done;
			snapshot.bytes_total = p.bytes_total;
			snapshot.current_file = p.current_file;
			Bump_Revision_Locked();
		};

		tsde::updater::UpdatePlan repair_plan;
		tsde::updater::Result const res = tsde::updater::BuildUpdatePlan(
			target_dir, manifest, true, true, state, repair_plan, scan_progress, &cancel_token);
		if (res.code == tsde::updater::StatusCode::Cancelled || Check_Cancelled_Or_Aborted()) {
			Check_Cancelled_Or_Aborted();
			return;
		}
		if (!res.ok()) {
			Set_Error(JobKind::VerifyInstall, Friendly_Error_Message(res, "Verification scan failed."), true);
			return;
		}

		std::vector<std::string> affected;
		affected.reserve(MAX_VERIFY_AFFECTED_LIST);
		for (tsde::updater::PlanAction const & act : repair_plan.actions) {
			if (act.kind == tsde::updater::PlanAction::Kind::DownloadAndReplace
				|| act.kind == tsde::updater::PlanAction::Kind::DownloadAndAdd) {
				if (affected.size() < MAX_VERIFY_AFFECTED_LIST) {
					affected.push_back(act.path);
				}
			}
		}

		bool const needs_repair = repair_plan.files_to_download > 0
			|| repair_plan.files_corrupted > 0
			|| repair_plan.files_missing > 0;

		std::lock_guard<std::mutex> lock(mutex);
		snapshot.verify_corrupted_count = repair_plan.files_corrupted;
		snapshot.verify_missing_count = repair_plan.files_missing;
		snapshot.verify_checked_count = manifest.files.size();
		snapshot.verify_total_count = manifest.files.size();
		snapshot.repair_file_count = repair_plan.files_to_download;
		snapshot.repair_download_bytes = repair_plan.total_download_bytes;
		snapshot.verify_affected_files = std::move(affected);
		snapshot.can_cancel = false;
		snapshot.can_retry = false;
		snapshot.current_file.clear();

		if (needs_repair) {
			cached_repair_manifest = std::move(manifest);
			cached_repair_plan = std::move(repair_plan);
			has_cached_repair = true;
			snapshot.phase = UpdatePhase::VerifyNeedsRepair;
			snapshot.stage_label = "Repair available";
		} else {
			has_cached_repair = false;
			snapshot.phase = UpdatePhase::VerifyClean;
			snapshot.stage_label = "All game files verified.";
		}

		Recompute_Visibility_Locked();
		Bump_Revision_Locked();
	}

	void Run_Stage_Download(bool is_repair)
	{
		if (in_match.load(std::memory_order_acquire)) {
			Set_Error(
				is_repair ? JobKind::DownloadRepair : JobKind::DownloadUpdate,
				"Cannot download or apply updates during an active match.",
				false);
			return;
		}

		tsde::updater::PatchManifest manifest;
		tsde::updater::UpdatePlan plan;
		std::string prereq_error;
		bool prereq_retryable = true;
		{
			std::lock_guard<std::mutex> lock(mutex);
			if (is_repair) {
				if (!has_cached_repair) {
					prereq_error = "Run Verify & Repair before starting a repair download.";
				} else {
					manifest = cached_repair_manifest;
					plan = cached_repair_plan;
				}
			} else {
				if (snapshot.is_offline_only) {
					prereq_error = snapshot.offline_notice.empty()
						? "This release requires the offline full update package."
						: snapshot.offline_notice;
					prereq_retryable = false;
				} else if (!has_cached_update) {
					prereq_error = "Check for updates before starting a download.";
				} else {
					manifest = cached_manifest;
					plan = cached_update_plan;
				}
			}
		}

		if (!prereq_error.empty()) {
			Set_Error(
				is_repair ? JobKind::DownloadRepair : JobKind::DownloadUpdate,
				prereq_error,
				prereq_retryable);
			return;
		}

		{
			std::lock_guard<std::mutex> lock(mutex);
			snapshot.phase = UpdatePhase::Downloading;
			snapshot.is_repair_operation = is_repair;
			snapshot.stage_label = is_repair ? "Downloading repair files..." : "Downloading update...";
			snapshot.bytes_done = 0;
			snapshot.bytes_total = plan.total_download_bytes;
			snapshot.files_done = 0;
			snapshot.files_total = plan.files_to_download;
			snapshot.can_cancel = true;
			snapshot.can_retry = false;
			snapshot.error_message.clear();
			Recompute_Visibility_Locked();
			Bump_Revision_Locked();
		}

		std::filesystem::path const target_dir = Resolve_Target_Dir();
		tsde::updater::VerifyOptions const opts = Build_Verify_Options(false);

		auto stage_progress = [this, is_repair](tsde::updater::ProgressInfo const & p) {
			std::lock_guard<std::mutex> lock(mutex);
			if (p.stage == tsde::updater::Stage::Verifying) {
				snapshot.phase = UpdatePhase::VerifyingStaged;
				snapshot.stage_label = "Verifying files...";
			} else {
				snapshot.phase = UpdatePhase::Downloading;
				snapshot.stage_label = is_repair ? "Downloading repair files..." : "Downloading update...";
			}
			snapshot.bytes_done = p.bytes_done;
			if (p.bytes_total > 0) {
				snapshot.bytes_total = p.bytes_total;
			}
			snapshot.files_done = p.files_done;
			if (p.files_total > 0) {
				snapshot.files_total = p.files_total;
			}
			snapshot.current_file = p.current_file;
			Bump_Revision_Locked();
		};

		tsde::updater::Result const res = tsde::updater::StageUpdatePlan(
			target_dir, manifest, plan, opts, stage_progress, &cancel_token);
		if (res.code == tsde::updater::StatusCode::Cancelled || Check_Cancelled_Or_Aborted()) {
			Check_Cancelled_Or_Aborted();
			return;
		}
		if (!res.ok()) {
			Set_Error(
				is_repair ? JobKind::DownloadRepair : JobKind::DownloadUpdate,
				Friendly_Error_Message(res, "Failed to download and verify update files."),
				true);
			return;
		}

		std::lock_guard<std::mutex> lock(mutex);
		snapshot.phase = UpdatePhase::ReadyToRestart;
		snapshot.stage_label = "Restarting to install...";
		snapshot.bytes_done = snapshot.bytes_total;
		snapshot.files_done = snapshot.files_total;
		snapshot.current_file.clear();
		snapshot.can_cancel = false;
		snapshot.can_retry = false;
		snapshot.error_message.clear();
		Recompute_Visibility_Locked();
		Bump_Revision_Locked();
	}
};


UpdateService::UpdateService(void) : Pimpl(new Impl())
{
}


UpdateService::~UpdateService(void)
{
	Shutdown();
	delete Pimpl;
	Pimpl = nullptr;
}


UpdateService & UpdateService::Instance(void)
{
	static UpdateService instance;
	return(instance);
}


void UpdateService::Initialize(void)
{
	if (ModeMaps::Is_Worker()) {
		return;
	}
	UpdateConfig::Sync_Deployment_From_GameDirs();

	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	if (Pimpl->initialized) {
		Pimpl->Recompute_Visibility_Locked();
		Pimpl->Bump_Revision_Locked();
		return;
	}
	Pimpl->initialized = true;
	Pimpl->snapshot.current_release_id = Fallback_Current_Release_Id();
	Pimpl->Recompute_Visibility_Locked();
	Pimpl->Bump_Revision_Locked();
}


void UpdateService::Start_Background_Startup_Check(void)
{
	if (ModeMaps::Is_Worker() || Spawner_Is_Requested() || Spawner_Background()) {
		return;
	}
	Initialize();
	if (!UpdateConfig::Global().Effective_Auto_Check()) {
		DebugString("[Updater] Startup update check disabled by configuration or CLI.\n");
		return;
	}
	Pimpl->Enqueue_Job(JobKind::StartupCheck, UpdatePhase::Checking, "Checking for updates...", false, false);
}


void UpdateService::Shutdown(void)
{
	if (Pimpl == nullptr) {
		return;
	}
	{
		std::lock_guard<std::mutex> lock(Pimpl->mutex);
		Pimpl->shutting_down = true;
		Pimpl->pending_job = JobKind::None;
		Pimpl->cancel_token.store(true, std::memory_order_release);
	}
	Pimpl->cv.notify_all();
	if (Pimpl->worker.joinable()) {
		Pimpl->worker.join();
	}
	{
		std::lock_guard<std::mutex> lock(Pimpl->mutex);
		Pimpl->worker_running = false;
	}
}


void UpdateService::Set_Match_Active(bool active)
{
	Pimpl->in_match.store(active, std::memory_order_release);
	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	if (active) {
		Pimpl->cancel_token.store(true, std::memory_order_release);
		Pimpl->pending_job = JobKind::None;
	}
	Pimpl->Recompute_Visibility_Locked();
	Pimpl->Bump_Revision_Locked();
}


bool UpdateService::Is_Match_Active(void) const
{
	return(Pimpl->in_match.load(std::memory_order_acquire) || ScenarioActive || TacticalActive);
}


void UpdateService::Set_In_Main_Menu(bool on_main_menu)
{
	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	if (Pimpl->snapshot.in_main_menu == on_main_menu) {
		return;
	}
	Pimpl->snapshot.in_main_menu = on_main_menu;
	Pimpl->Recompute_Visibility_Locked();
	Pimpl->Bump_Revision_Locked();
}


bool UpdateService::Is_Exit_Requested(void) const
{
	return(Pimpl->exit_requested.load(std::memory_order_acquire));
}


uint64_t UpdateService::Revision(void) const
{
	return(Pimpl->revision.load(std::memory_order_acquire));
}


UpdateSnapshot UpdateService::Snapshot(void) const
{
	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	return(Pimpl->snapshot);
}


void UpdateService::Check_For_Updates(void)
{
	Initialize();
	if (Is_Match_Active()) {
		return;
	}
	Pimpl->Enqueue_Job(JobKind::ManualCheck, UpdatePhase::Checking, "Checking for updates...", false, true);
}


void UpdateService::Start_Update_Download(void)
{
	Initialize();
	if (Is_Match_Active()) {
		Pimpl->Set_Error(JobKind::DownloadUpdate, "Updates cannot be started during an active match.", false);
		return;
	}
	Pimpl->Enqueue_Job(JobKind::DownloadUpdate, UpdatePhase::Downloading, "Downloading update...", false, true);
}


bool UpdateService::Launch_Staged_Update_And_Exit(void)
{
	if (Is_Match_Active()) {
		Pimpl->Set_Error(JobKind::DownloadUpdate, "Cannot restart to install while a match is active.", false);
		return(false);
	}
	if (Pimpl->exit_requested.load(std::memory_order_acquire)) {
		return(true);
	}

	{
		std::lock_guard<std::mutex> lock(Pimpl->mutex);
		if (Pimpl->snapshot.phase != UpdatePhase::ReadyToRestart) {
			return(false);
		}
	}

	std::filesystem::path const target_dir = Resolve_Target_Dir();
	std::filesystem::path const exe_path = Resolve_Exe_Path();
	uint32_t const pid = static_cast<uint32_t>(GetCurrentProcessId());
	std::vector<std::string> const relaunch_args = UpdateConfig::Global().relaunch_args;
	tsde::updater::VerifyOptions const verify_opts = Build_Verify_Options(false);

	tsde::updater::Result const res = tsde::updater::LaunchUpdaterForStagedApply(
		target_dir, pid, exe_path, relaunch_args, verify_opts, false);
	if (!res.ok()) {
		DebugString("[Updater] Failed to launch TSDE-Updater.exe (%d): %s\n",
			static_cast<int>(res.code), res.message.c_str());
		Pimpl->Set_Error(
			JobKind::None,
			Friendly_Error_Message(res, "Could not launch TSDE-Updater.exe to install the update."),
			false);
		return(false);
	}

	{
		std::lock_guard<std::mutex> lock(Pimpl->mutex);
		Pimpl->exit_requested.store(true, std::memory_order_release);
		Pimpl->snapshot.phase = UpdatePhase::Restarting;
		Pimpl->snapshot.stage_label = "Restarting to install...";
		Pimpl->snapshot.can_cancel = false;
		Pimpl->snapshot.can_retry = false;
		Pimpl->Recompute_Visibility_Locked();
		Pimpl->Bump_Revision_Locked();
	}
	DebugString("[Updater] Launched TSDE-Updater.exe for staged apply; exiting cleanly.\n");
	return(true);
}


void UpdateService::Start_Verify_And_Repair(void)
{
	Initialize();
	if (Is_Match_Active()) {
		return;
	}
	Pimpl->Enqueue_Job(JobKind::VerifyInstall, UpdatePhase::Verifying, "Checking for updates...", true, true);
}


void UpdateService::Start_Repair_Download(void)
{
	Initialize();
	if (Is_Match_Active()) {
		Pimpl->Set_Error(JobKind::DownloadRepair, "Repairs cannot be started during an active match.", false);
		return;
	}
	Pimpl->Enqueue_Job(JobKind::DownloadRepair, UpdatePhase::Downloading, "Downloading repair files...", true, true);
}


void UpdateService::Retry_Last_Action(void)
{
	JobKind retry_job = JobKind::ManualCheck;
	{
		std::lock_guard<std::mutex> lock(Pimpl->mutex);
		if (Pimpl->last_failed_job != JobKind::None) {
			retry_job = Pimpl->last_failed_job;
		}
	}
	switch (retry_job) {
		case JobKind::DownloadUpdate:
			Start_Update_Download();
			break;
		case JobKind::VerifyInstall:
			Start_Verify_And_Repair();
			break;
		case JobKind::DownloadRepair:
			Start_Repair_Download();
			break;
		case JobKind::StartupCheck:
		case JobKind::ManualCheck:
		case JobKind::None:
			Check_For_Updates();
			break;
	}
}


void UpdateService::Cancel(void)
{
	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	Pimpl->pending_job = JobKind::None;
	Pimpl->cancel_token.store(true, std::memory_order_release);
	if (Pimpl->snapshot.Is_Busy() && Pimpl->snapshot.phase != UpdatePhase::Restarting) {
		Pimpl->Restore_Rest_Phase_Locked();
	}
}


void UpdateService::Remind_Me_Later(void)
{
	std::string version_to_dismiss;
	{
		std::lock_guard<std::mutex> lock(Pimpl->mutex);
		version_to_dismiss = Pimpl->snapshot.latest_release_id;
		Pimpl->auto_modal_shown_this_session = true;
		if (!version_to_dismiss.empty()) {
			UpdateConfig::Global().user_dismissed_version =
				UpdateConfig::Sanitize_Release_Id(version_to_dismiss.c_str());
		}
		Pimpl->Recompute_Visibility_Locked();
		Pimpl->Bump_Revision_Locked();
	}
	if (!version_to_dismiss.empty()) {
		UpdateConfig::Persist_User_Settings_Now();
	}
}


void UpdateService::Mark_Auto_Modal_Shown(void)
{
	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	if (Pimpl->auto_modal_shown_this_session) {
		return;
	}
	Pimpl->auto_modal_shown_this_session = true;
	Pimpl->Recompute_Visibility_Locked();
	Pimpl->Bump_Revision_Locked();
}


void UpdateService::Clear_Transient_State(void)
{
	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	if (Pimpl->snapshot.Is_Busy()) {
		return;
	}
	Pimpl->Restore_Rest_Phase_Locked();
}


void UpdateService::Set_Auto_Check_Enabled(bool enabled)
{
	{
		std::lock_guard<std::mutex> lock(Pimpl->mutex);
		UpdateConfig::Global().has_user_auto_check = true;
		UpdateConfig::Global().user_auto_check = enabled;
		Pimpl->Recompute_Visibility_Locked();
		Pimpl->Bump_Revision_Locked();
	}
	UpdateConfig::Persist_User_Settings_Now();
}


std::string UpdateService::Format_Byte_Size(uint64_t bytes)
{
	return(UpdateConfig::Format_Byte_Size(bytes));
}


std::string UpdateService::Format_Download_Summary(uint64_t download_bytes, uint64_t file_count)
{
	return(UpdateConfig::Format_Download_Summary(download_bytes, file_count));
}
