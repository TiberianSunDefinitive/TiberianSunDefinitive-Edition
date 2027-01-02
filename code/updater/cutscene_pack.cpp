/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "updater/cutscene_pack.h"

#include <updater/updater_core.h>

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <string>
#include <string_view>

namespace CutscenePack {

namespace {

std::wstring Utf8_To_Wide(std::string_view text)
{
	if (text.empty()) {
		return {};
	}
	int const needed = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
	if (needed > 0) {
		std::wstring wide(static_cast<size_t>(needed), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), needed);
		return(wide);
	}
	int const acp = MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
	if (acp <= 0) {
		return {};
	}
	std::wstring wide(static_cast<size_t>(acp), L'\0');
	MultiByteToWideChar(CP_ACP, 0, text.data(), static_cast<int>(text.size()), wide.data(), acp);
	return(wide);
}

bool Starts_With_Ignore_Case(std::string_view text, std::string_view prefix)
{
	if (text.size() < prefix.size()) {
		return(false);
	}
	return(_strnicmp(text.data(), prefix.data(), prefix.size()) == 0);
}

bool Is_Loopback_Http(std::string_view url)
{
	if (!Starts_With_Ignore_Case(url, "http://")) {
		return(false);
	}
	std::string_view rest = url.substr(7);
	size_t const end = rest.find_first_of("/?#");
	std::string_view authority = (end == std::string_view::npos) ? rest : rest.substr(0, end);
	if (authority.empty()) {
		return(false);
	}
	if (authority.front() == '[') {
		size_t const close = authority.find(']');
		return(close != std::string_view::npos && authority.substr(0, close + 1) == "[::1]");
	}
	size_t const colon = authority.find(':');
	std::string_view host = (colon == std::string_view::npos) ? authority : authority.substr(0, colon);
	return(host.size() == 9 && (_strnicmp(host.data(), "127.0.0.1", 9) == 0 || _strnicmp(host.data(), "localhost", 9) == 0));
}

bool Is_Local_Path_Or_File_Url(std::string_view url)
{
	if (Starts_With_Ignore_Case(url, "file://")) {
		return(true);
	}
	if (url.find("://") != std::string_view::npos) {
		return(false);
	}
	return(true);
}

bool Is_Valid_Sha256_Hex(std::string_view hex)
{
	if (hex.size() != 64) {
		return(false);
	}
	for (unsigned char ch : hex) {
		if (std::isxdigit(ch) == 0) {
			return(false);
		}
	}
	return(true);
}

bool Equal_Hex_Ignore_Case(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) {
		return(false);
	}
	return(_strnicmp(a.data(), b.data(), a.size()) == 0);
}

void Emit(ProgressFn const & cb, Progress const & p)
{
	if (cb) {
		cb(p);
	}
}

void Remove_Dir_Quiet(std::filesystem::path const & p)
{
	std::error_code ec;
	if (std::filesystem::exists(p, ec)) {
		std::filesystem::remove_all(p, ec);
	}
}

struct SwapGuard {
	std::function<void(void)> after;
	bool active = false;
	~SwapGuard(void)
	{
		if (active && after) {
			after();
		}
	}
};

} // namespace


Result Install_Pack(
	Request const & req,
	ProgressFn const & on_progress,
	std::atomic<bool> const * cancel)
{
	Result out;
	if (req.manifest_url.empty()) {
		out.error_message = "No cutscene pack URL is configured.";
		return(out);
	}
	if (req.dest_dir.empty()) {
		out.error_message = "No cutscene destination folder is configured.";
		return(out);
	}
	if (!Starts_With_Ignore_Case(req.manifest_url, "https://")
		&& !Is_Loopback_Http(req.manifest_url)
		&& !Is_Local_Path_Or_File_Url(req.manifest_url)) {
		out.error_message = "Cutscene pack URL must use HTTPS.";
		return(out);
	}
	if (cancel != nullptr && cancel->load(std::memory_order_acquire)) {
		out.cancelled = true;
		out.error_message = "Download cancelled.";
		return(out);
	}

	tsde::updater::VerifyOptions opts;
	opts.allow_test_pubkey_hex = req.pubkey_hex;
	opts.connect_timeout_ms = req.connect_timeout_ms;
	opts.receive_timeout_ms = req.receive_timeout_ms;
	opts.max_retries = req.max_retries;

	Emit(on_progress, {Phase::FetchingManifest, 0, 0, 0, 0, "", "Fetching cutscene manifest..."});

	std::string manifest_json;
	tsde::updater::Result res = tsde::updater::DownloadUrlBytes(
		req.manifest_url, opts, manifest_json, cancel, 16ULL * 1024 * 1024);
	if (res.code == tsde::updater::StatusCode::Cancelled || (cancel != nullptr && cancel->load(std::memory_order_acquire))) {
		out.cancelled = true;
		out.error_message = "Download cancelled.";
		return(out);
	}
	if (!res.ok()) {
		out.error_message = res.message.empty() ? "Could not download cutscene pack manifest." : res.message;
		return(out);
	}

	tsde::updater::PatchManifest manifest;
	res = tsde::updater::ParsePatchManifestJson(manifest_json, manifest);
	if (!res.ok()) {
		out.error_message = res.message.empty() ? "Invalid cutscene pack manifest." : res.message;
		return(out);
	}
	manifest.base_url_or_dir = tsde::updater::ParentOfUrlOrPath(req.manifest_url);

	if (manifest.packs.empty() || manifest.files.empty()) {
		out.error_message = "Cutscene pack manifest lists no downloadable files.";
		return(out);
	}

	// Verify detached Ed25519 signature when a pubkey or explicit sig_url is configured.
	if (!req.pubkey_hex.empty() || !req.sig_url.empty()) {
		std::string const sig_url = !req.sig_url.empty()
			? req.sig_url
			: (req.manifest_url + ".sig");
		std::string sig_json;
		res = tsde::updater::DownloadUrlBytes(sig_url, opts, sig_json, cancel, 1024ULL * 1024);
		if (res.code == tsde::updater::StatusCode::Cancelled || (cancel != nullptr && cancel->load(std::memory_order_acquire))) {
			out.cancelled = true;
			out.error_message = "Download cancelled.";
			return(out);
		}
		if (!res.ok()) {
			out.error_message = "Could not download cutscene pack signature.";
			return(out);
		}
		res = tsde::updater::VerifyBytesDetached(
			"patch-manifest",
			manifest.key_id,
			manifest_json.data(),
			manifest_json.size(),
			sig_json,
			opts);
		if (!res.ok()) {
			out.error_message = res.message.empty() ? "Cutscene pack signature verification failed." : res.message;
			return(out);
		}
	}

	// Validate every declared path and checksum before touching disk.
	uint64_t bytes_total = 0;
	for (tsde::updater::ManifestEntry const & entry : manifest.files) {
		std::string reason;
		if (!tsde::updater::IsValidRelativePatchPath(entry.path, &reason)) {
			out.error_message = "Rejected unsafe path in cutscene manifest: " + entry.path;
			return(out);
		}
		if (tsde::updater::IsProtectedUserDataPath(entry.path)) {
			out.error_message = "Rejected protected path in cutscene manifest: " + entry.path;
			return(out);
		}
		if (!Is_Valid_Sha256_Hex(entry.sha256)) {
			out.error_message = "Missing or invalid SHA-256 in cutscene manifest for: " + entry.path;
			return(out);
		}
		uint64_t const entry_bytes = (entry.compressed_size > 0) ? entry.compressed_size : entry.raw_size;
		bytes_total += entry_bytes;
	}

	std::filesystem::path const dest_path(Utf8_To_Wide(req.dest_dir));
	std::filesystem::path const parent_path = dest_path.parent_path();
	std::filesystem::path const staging_path = std::filesystem::path(dest_path.wstring() + L".staging");
	std::filesystem::path const backup_path = std::filesystem::path(dest_path.wstring() + L".bak");

	std::error_code ec;
	if (!parent_path.empty()) {
		std::filesystem::create_directories(parent_path, ec);
		if (ec) {
			out.error_message = "Could not create cutscene parent folder.";
			return(out);
		}
	}

	Remove_Dir_Quiet(staging_path);
	std::filesystem::create_directories(staging_path, ec);
	if (ec) {
		out.error_message = "Could not create cutscene staging folder.";
		return(out);
	}

	uint64_t bytes_done = 0;
	uint32_t files_done = 0;
	uint32_t const files_total = static_cast<uint32_t>(manifest.files.size());
	uint64_t raw_total = 0;

	Emit(on_progress, {Phase::Downloading, 0, bytes_total, 0, files_total, "", "Downloading cutscene pack..."});

	for (tsde::updater::ManifestEntry const & entry : manifest.files) {
		if (cancel != nullptr && cancel->load(std::memory_order_acquire)) {
			Remove_Dir_Quiet(staging_path);
			out.cancelled = true;
			out.error_message = "Download cancelled.";
			return(out);
		}

		std::filesystem::path const rel_wide(Utf8_To_Wide(entry.path));
		std::filesystem::path const live_file = dest_path / rel_wide;
		std::filesystem::path const staged_file = staging_path / rel_wide;
		std::filesystem::create_directories(staged_file.parent_path(), ec);
		if (ec) {
			Remove_Dir_Quiet(staging_path);
			out.error_message = "Could not create staging subfolder for " + entry.path;
			return(out);
		}

		uint64_t const entry_bytes = (entry.compressed_size > 0) ? entry.compressed_size : entry.raw_size;

		// Reuse existing verified files without re-downloading.
		bool reused = false;
		if (std::filesystem::is_regular_file(live_file, ec)) {
			std::string live_hex;
			if (tsde::updater::ComputeFileSha256(live_file, live_hex).ok()
				&& Equal_Hex_Ignore_Case(live_hex, entry.sha256)) {
				if (CreateHardLinkW(staged_file.c_str(), live_file.c_str(), nullptr)) {
					reused = true;
				} else {
					std::filesystem::copy_file(live_file, staged_file, std::filesystem::copy_options::overwrite_existing, ec);
					if (!ec) {
						reused = true;
					}
					ec.clear();
				}
			}
		}

		if (reused) {
			bytes_done += entry_bytes;
			raw_total += entry.raw_size;
			++files_done;
			Emit(on_progress, {Phase::Downloading, bytes_done, bytes_total, files_done, files_total, entry.path, "Verified existing " + entry.path});
			continue;
		}

		uint64_t entry_done = 0;
		res = tsde::updater::ExtractPackEntryToFile(
			manifest,
			entry,
			staged_file,
			opts,
			[&](uint64_t delta) {
				entry_done += delta;
				bytes_done += delta;
				if (entry_done == entry_bytes || (entry_done % (256ULL * 1024)) < delta) {
					Emit(on_progress, {Phase::Downloading, bytes_done, bytes_total, files_done, files_total, entry.path, "Downloading " + entry.path});
				}
			},
			cancel);
		if (res.code == tsde::updater::StatusCode::Cancelled || (cancel != nullptr && cancel->load(std::memory_order_acquire))) {
			Remove_Dir_Quiet(staging_path);
			out.cancelled = true;
			out.error_message = "Download cancelled.";
			return(out);
		}
		if (!res.ok()) {
			Remove_Dir_Quiet(staging_path);
			out.error_message = "Verification failed for " + entry.path + ": " + res.message;
			return(out);
		}
		raw_total += entry.raw_size;
		++files_done;
		Emit(on_progress, {Phase::Downloading, bytes_done, bytes_total, files_done, files_total, entry.path, "Verified " + entry.path});
	}

	// Atomic staging swap.
	Emit(on_progress, {Phase::Swapping, bytes_total, bytes_total, files_total, files_total, "", "Activating cutscene pack..."});

	SwapGuard guard;
	guard.after = req.on_swap_rollback;
	if (req.on_before_swap) {
		req.on_before_swap();
		guard.active = true;
	}

	Remove_Dir_Quiet(backup_path);
	bool const had_dest = std::filesystem::exists(dest_path, ec);
	if (had_dest) {
		if (!MoveFileExW(dest_path.c_str(), backup_path.c_str(), 0)) {
			DWORD const err = GetLastError();
			Remove_Dir_Quiet(staging_path);
			out.error_message = "Could not replace existing cutscene folder (error " + std::to_string(err) + ").";
			return(out);
		}
	}

	if (!MoveFileExW(staging_path.c_str(), dest_path.c_str(), 0)) {
		DWORD const err = GetLastError();
		if (had_dest) {
			MoveFileExW(backup_path.c_str(), dest_path.c_str(), 0);
		}
		Remove_Dir_Quiet(staging_path);
		out.error_message = "Could not move staged cutscene pack into place (error " + std::to_string(err) + ").";
		return(out);
	}

	Remove_Dir_Quiet(backup_path);

	if (guard.active) {
		guard.active = false;
		if (req.on_after_swap) {
			req.on_after_swap();
		}
	} else if (req.on_after_swap) {
		req.on_after_swap();
	}

	out.ok = true;
	out.files_installed = files_total;
	out.bytes_installed = raw_total;
	Emit(on_progress, {Phase::Completed, bytes_total, bytes_total, files_total, files_total, "", "Cutscene pack installed."});
	return(out);
}

} // namespace CutscenePack
