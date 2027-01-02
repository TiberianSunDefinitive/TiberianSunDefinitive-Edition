/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "updater/cutscene_pack.h"

#include "cutscenepath.h"
#include "dbgprint.h"
#include "modemaps.h"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace CutscenePack {

struct Service::Impl {
	mutable std::mutex mutex;
	std::thread worker;
	std::atomic<uint64_t> revision{0};
	std::atomic<bool> cancel_flag{false};
	bool worker_running = false;
	Snapshot snap;

	void Bump_Locked(void)
	{
		snap.revision = revision.fetch_add(1, std::memory_order_acq_rel) + 1;
	}

	void Join_Finished_Worker_Locked(void)
	{
		if (worker_running && !snap.Is_Busy() && worker.joinable()) {
			worker.join();
			worker_running = false;
		}
	}
};


Service::Service(void) : Pimpl(new Impl())
{
}


Service::~Service(void)
{
	Shutdown();
	delete Pimpl;
	Pimpl = nullptr;
}


Service & Service::Instance(void)
{
	static Service instance;
	return(instance);
}


uint64_t Service::Revision(void) const
{
	return(Pimpl->revision.load(std::memory_order_acquire));
}


Snapshot Service::Get_Snapshot(void) const
{
	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	return(Pimpl->snap);
}


bool Service::Start_Download(std::string const & dest_dir_override)
{
	if (ModeMaps::Is_Worker()) {
		return(false);
	}

	std::string const url = CutscenePath::Effective_Pack_Url(CutscenePath::Global());
	if (url.empty()) {
		std::lock_guard<std::mutex> lock(Pimpl->mutex);
		Pimpl->snap.phase = Phase::Error;
		Pimpl->snap.error_message = "No [Movies] PackURL configured.";
		Pimpl->snap.stage_label = "Pack URL missing";
		Pimpl->Bump_Locked();
		return(false);
	}

	std::string dest = CutscenePath::Normalize_Path(dest_dir_override);
	if (dest.empty()) {
		dest = CutscenePath::Default_Pack_Install_Dir();
	}
	if (dest.empty()) {
		std::lock_guard<std::mutex> lock(Pimpl->mutex);
		Pimpl->snap.phase = Phase::Error;
		Pimpl->snap.error_message = "Could not resolve %LOCALAPPDATA% cutscene folder.";
		Pimpl->snap.stage_label = "Download failed";
		Pimpl->Bump_Locked();
		return(false);
	}

	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	Pimpl->Join_Finished_Worker_Locked();
	if (Pimpl->snap.Is_Busy()) {
		return(false);
	}

	Pimpl->cancel_flag.store(false, std::memory_order_release);
	Pimpl->snap = Snapshot{};
	Pimpl->snap.phase = Phase::FetchingManifest;
	Pimpl->snap.stage_label = "Starting download...";
	Pimpl->snap.installed_dir = dest;
	Pimpl->Bump_Locked();
	Pimpl->worker_running = true;

	Pimpl->worker = std::thread([this, url, dest]() {
		Request req;
		req.manifest_url = url;
		req.dest_dir = dest;
		req.on_before_swap = []() {
			CutscenePath::Unmount_External_Movies();
		};
		req.on_swap_rollback = []() {
			CutscenePath::Reload_External_Movies();
		};
		req.on_after_swap = [dest]() {
			CutscenePath::Set_External_Path_And_Reload(dest);
		};

		Result const res = Install_Pack(
			req,
			[this](Progress const & p) {
				std::lock_guard<std::mutex> lock(Pimpl->mutex);
				Pimpl->snap.phase = p.phase;
				Pimpl->snap.bytes_done = p.bytes_done;
				Pimpl->snap.bytes_total = p.bytes_total;
				Pimpl->snap.files_done = p.files_done;
				Pimpl->snap.files_total = p.files_total;
				Pimpl->snap.current_file = p.current_file;
				Pimpl->snap.stage_label = p.stage_label;
				Pimpl->Bump_Locked();
			},
			&Pimpl->cancel_flag);

		std::lock_guard<std::mutex> lock(Pimpl->mutex);
		if (res.ok) {
			Pimpl->snap.phase = Phase::Completed;
			Pimpl->snap.installed_dir = dest;
			Pimpl->snap.stage_label = "Cutscene pack installed.";
			Pimpl->snap.error_message.clear();
			DebugString("[CutscenePack] Installed %u files (%llu bytes) to %s\n",
				res.files_installed,
				static_cast<unsigned long long>(res.bytes_installed),
				dest.c_str());
		} else if (res.cancelled) {
			Pimpl->snap.phase = Phase::Cancelled;
			Pimpl->snap.stage_label = "Download cancelled.";
			Pimpl->snap.error_message.clear();
			DebugString("[CutscenePack] Download cancelled.\n");
		} else {
			Pimpl->snap.phase = Phase::Error;
			Pimpl->snap.stage_label = "Download failed";
			Pimpl->snap.error_message = res.error_message;
			DebugString("[CutscenePack] Download failed: %s\n", res.error_message.c_str());
		}
		Pimpl->Bump_Locked();
	});

	return(true);
}


void Service::Cancel(void)
{
	Pimpl->cancel_flag.store(true, std::memory_order_release);
}


void Service::Clear_Status(void)
{
	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	if (Pimpl->snap.Is_Busy()) {
		return;
	}
	Pimpl->Join_Finished_Worker_Locked();
	Pimpl->snap.phase = Phase::Idle;
	Pimpl->snap.error_message.clear();
	Pimpl->snap.stage_label.clear();
	Pimpl->Bump_Locked();
}


void Service::Shutdown(void)
{
	if (Pimpl == nullptr) {
		return;
	}
	Pimpl->cancel_flag.store(true, std::memory_order_release);
	if (Pimpl->worker.joinable()) {
		Pimpl->worker.join();
	}
	std::lock_guard<std::mutex> lock(Pimpl->mutex);
	Pimpl->worker_running = false;
}

} // namespace CutscenePack
