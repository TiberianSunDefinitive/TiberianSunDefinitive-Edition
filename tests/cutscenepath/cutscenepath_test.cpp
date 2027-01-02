/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Standalone tests for CutscenePath and CutscenePack (no engine globals or game assets).

#include "cutscenepath.h"
#include "updater/cutscene_pack.h"

#include <updater/updater_core.h>

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

int Failures = 0;

void Check(bool ok, char const * msg)
{
	std::printf("%-64s %s\n", msg, ok ? "ok" : "FAILED");
	if (!ok) {
		++Failures;
	}
}

void Write_Bytes(std::filesystem::path const & path, std::string const & data)
{
	std::filesystem::create_directories(path.parent_path());
	std::ofstream out(path, std::ios::binary | std::ios::trunc);
	out.write(data.data(), static_cast<std::streamsize>(data.size()));
}

std::string Read_Bytes(std::filesystem::path const & path)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) {
		return {};
	}
	return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::vector<uint8_t> Hex_To_Bytes(std::string const & hex)
{
	std::vector<uint8_t> out;
	out.reserve(hex.size() / 2);
	auto nibble = [](char c) -> uint8_t {
		if (c >= '0' && c <= '9') return static_cast<uint8_t>(c - '0');
		if (c >= 'a' && c <= 'f') return static_cast<uint8_t>(10 + (c - 'a'));
		if (c >= 'A' && c <= 'F') return static_cast<uint8_t>(10 + (c - 'A'));
		return 0;
	};
	for (size_t i = 0; i + 1 < hex.size(); i += 2) {
		out.push_back(static_cast<uint8_t>((nibble(hex[i]) << 4) | nibble(hex[i + 1])));
	}
	return out;
}

template <typename T>
void Append_Le(std::string & buf, T val)
{
	buf.append(reinterpret_cast<char const *>(&val), sizeof(T));
}

struct PackFileSpec {
	std::string rel_path;
	std::string content;
};

// Builds a minimal valid TSPD0001 pack (stored entries) plus matching cutscenes.manifest.json.
bool Build_Synthetic_Tspd_Pack(
	std::filesystem::path const & out_dir,
	std::vector<PackFileSpec> const & files,
	std::string const & key_id,
	std::string const & override_path_in_manifest,
	bool corrupt_payload,
	std::filesystem::path & out_manifest_path,
	std::string & out_manifest_json)
{
	std::filesystem::create_directories(out_dir);
	std::string pack_name = "cutscenes-part-000.tspd";
	std::filesystem::path const pack_path = out_dir / pack_name;

	std::string pack_bytes(64, '\0');
	struct EntryMeta {
		std::string rel_path;
		std::string sha256;
		uint64_t offset = 0;
		uint64_t size = 0;
	};
	std::vector<EntryMeta> metas;

	for (PackFileSpec const & f : files) {
		EntryMeta m;
		m.rel_path = f.rel_path;
		m.sha256 = tsde::updater::ComputeBytesSha256(f.content.data(), f.content.size());
		m.offset = pack_bytes.size();
		m.size = f.content.size();
		std::string payload = f.content;
		if (corrupt_payload && !payload.empty()) {
			payload[0] = static_cast<char>(payload[0] ^ 0xFF);
		}
		pack_bytes.append(payload);
		metas.push_back(std::move(m));
	}

	uint64_t const index_offset = pack_bytes.size();
	std::string toc;
	for (EntryMeta const & m : metas) {
		Append_Le<uint64_t>(toc, m.offset);
		Append_Le<uint64_t>(toc, m.size);
		Append_Le<uint64_t>(toc, m.size);
		Append_Le<uint32_t>(toc, tsde::updater::kEntryFlagStored);
		Append_Le<uint32_t>(toc, static_cast<uint32_t>(m.rel_path.size()));
		std::vector<uint8_t> sha = Hex_To_Bytes(m.sha256);
		toc.append(reinterpret_cast<char const *>(sha.data()), sha.size());
		toc.append(m.rel_path);
	}
	std::string const toc_sha_hex = tsde::updater::ComputeBytesSha256(toc.data(), toc.size());
	std::vector<uint8_t> const toc_sha = Hex_To_Bytes(toc_sha_hex);
	toc.append(reinterpret_cast<char const *>(toc_sha.data()), toc_sha.size());

	uint64_t const index_size = toc.size();
	pack_bytes.append(toc);

	// Fill 64-byte TSPD0001 header.
	std::string hdr;
	hdr.append("TSPD0001", 8);
	Append_Le<uint32_t>(hdr, 1); // version
	Append_Le<uint32_t>(hdr, 0); // pack_index
	Append_Le<uint32_t>(hdr, static_cast<uint32_t>(metas.size()));
	Append_Le<uint32_t>(hdr, 0); // flags
	Append_Le<uint64_t>(hdr, index_offset);
	Append_Le<uint64_t>(hdr, index_size);
	hdr.resize(64, '\0');
	std::memcpy(pack_bytes.data(), hdr.data(), 64);

	Write_Bytes(pack_path, pack_bytes);
	std::string const pack_sha = tsde::updater::ComputeBytesSha256(pack_bytes.data(), pack_bytes.size());

	out_manifest_json = "{\n";
	out_manifest_json += "  \"schema\": 1,\n";
	out_manifest_json += "  \"release_id\": \"26.12.22\",\n";
	out_manifest_json += "  \"engine_version\": \"26.12.22\",\n";
	out_manifest_json += "  \"channel\": \"full-offline\",\n";
	out_manifest_json += "  \"manifest_kind\": \"full_inventory\",\n";
	out_manifest_json += "  \"key_id\": \"" + key_id + "\",\n";
	out_manifest_json += "  \"packs\": [\n";
	out_manifest_json += "    {\"pack_index\": 0, \"filename\": \"" + pack_name + "\", \"url\": \"" + pack_name + "\", \"size\": "
		+ std::to_string(pack_bytes.size()) + ", \"sha256\": \"" + pack_sha + "\"}\n";
	out_manifest_json += "  ],\n";
	out_manifest_json += "  \"files\": [\n";
	for (size_t i = 0; i < metas.size(); ++i) {
		EntryMeta const & m = metas[i];
		std::string const p = (!override_path_in_manifest.empty() && i == 0) ? override_path_in_manifest : m.rel_path;
		out_manifest_json += "    {\"path\": \"" + p + "\", \"sha256\": \"" + m.sha256 + "\", \"raw_size\": "
			+ std::to_string(m.size) + ", \"pack_index\": 0, \"offset\": " + std::to_string(m.offset)
			+ ", \"compressed_size\": " + std::to_string(m.size) + ", \"flags\": 1}";
		out_manifest_json += (i + 1 < metas.size()) ? ",\n" : "\n";
	}
	out_manifest_json += "  ]\n}\n";

	out_manifest_path = out_dir / "cutscenes.manifest.json";
	Write_Bytes(out_manifest_path, out_manifest_json);
	return true;
}

void Test_Path_And_Url_Helpers(void)
{
	using namespace CutscenePath;

	Check(Normalize_Path("  \"C:/Games//TS/Movies/\"  ") == "C:\\Games\\TS\\Movies", "normalize strips quotes, slashes, trailing sep");
	Check(Normalize_Path("D:\\") == "D:\\", "normalize keeps drive root backslash");
	Check(Normalize_Path("D:") == "D:\\", "normalize appends backslash to bare drive");
	Check(Normalize_Path("\\\\server\\share\\dir\\") == "\\\\server\\share\\dir", "normalize preserves UNC prefix");
	Check(Normalize_Path("   ").empty(), "normalize returns empty for whitespace");

	Check(Format_Status_Label(MovieStatus::Local, "") == "Local", "status label Local");
	Check(Format_Status_Label(MovieStatus::External, "D:\\Movies") == "External: D:\\Movies", "status label External");
	Check(Format_Status_Label(MovieStatus::NotInstalled, "") == "Not Installed", "status label Not Installed");
	Check(Shorten_Path_For_Display("C:\\Very\\Long\\Folder\\Structure\\Cutscenes\\Movies", 24).size() <= 24, "shorten path respects max length");

	Check(Is_Allowed_Pack_Url("https://example.org/cutscenes.manifest.json"), "allows HTTPS pack URL");
	Check(Is_Allowed_Pack_Url("http://127.0.0.1:8080/cutscenes.manifest.json"), "allows loopback IPv4 HTTP");
	Check(Is_Allowed_Pack_Url("http://localhost:9000/cutscenes.manifest.json"), "allows localhost HTTP");
	Check(Is_Allowed_Pack_Url("http://[::1]:9000/cutscenes.manifest.json"), "allows loopback IPv6 HTTP");
	Check(!Is_Allowed_Pack_Url("http://example.org/cutscenes.manifest.json"), "rejects remote plain HTTP");
	Check(!Is_Allowed_Pack_Url("ftp://example.org/pack.tspd"), "rejects ftp scheme");
	Check(!Is_Allowed_Pack_Url(""), "rejects empty pack URL");
}

void Test_Cli_Parsing(void)
{
	using namespace CutscenePath;

	MoviesConfig cfg;
	char const * argv[] = {
		"Game.exe",
		"-MOVIEDIR", "D:/Games/TS Movies/",
		"-MOVIEPACKURL=https://example.org/cutscenes.manifest.json"
	};
	int argc = 4;
	for (int i = 1; i < argc; ++i) {
		Try_Parse_Cli_Arg(cfg, i, argc, argv);
	}
	Check(cfg.cli_movie_dir == "D:\\Games\\TS Movies", "CLI parses split -MOVIEDIR");
	Check(Effective_Pack_Url(cfg) == "https://example.org/cutscenes.manifest.json", "CLI parses -MOVIEPACKURL=");

	char const * argv2[] = {"Game.exe", "-moviedir=\"E:\\Cut\\\""};
	int i2 = 1;
	Check(Try_Parse_Cli_Arg(cfg, i2, 2, argv2), "CLI matches lowercase -moviedir=");
	Check(cfg.cli_movie_dir == "E:\\Cut", "CLI strips quotes and trailing slash");
}

void Test_Precedence_And_Detection(std::filesystem::path const & root)
{
	using namespace CutscenePath;

	auto const local_dir = root / "local";
	auto const cli_dir = root / "cli_ext";
	auto const ini_dir = root / "ini_ext";
	auto const deploy_dir = root / "deploy_ext";
	auto const auto_partial = root / "auto_partial";
	auto const auto_mix = root / "auto_mix";
	auto const empty_dir = root / "empty";

	std::filesystem::create_directories(local_dir);
	std::filesystem::create_directories(empty_dir);
	Write_Bytes(cli_dir / "MOVIES01.MIX", "m1");
	Write_Bytes(ini_dir / "MOVIES02.MIX", "m2");
	Write_Bytes(deploy_dir / "MIX" / "MOVIES03.MIX", "m3");
	Write_Bytes(auto_partial / "cutscenes" / "Rerender" / "INTRO.mp4", "mp4");
	Write_Bytes(auto_mix / "MOVIES01.MIX", "m1");
	Write_Bytes(auto_mix / "cutscenes" / "_Upscale" / "GDI_FLAG_starlight.mp4", "up");

	DetectionResult det = Inspect_Directory(auto_mix.string());
	Check(det.has_mix && det.has_upscale && !det.has_rerender, "Inspect_Directory detects MIX and _Upscale");

	std::vector<std::string> const cands = {auto_partial.string(), auto_mix.string()};
	Check(Auto_Detect_Directory(cands) == Normalize_Path(auto_mix.string()), "Auto_Detect prefers directory with MOVIES*.MIX");

	// All explicit set -> CLI wins.
	MoviesConfig cfg;
	cfg.cli_movie_dir = cli_dir.string();
	cfg.external_path = ini_dir.string();
	cfg.deployment_movies_dir = deploy_dir.string();
	Resolution r = Resolve(cfg, {local_dir.string()}, cands);
	Check(r.status == MovieStatus::External && r.source == PathSource::Cli && r.external_dir == Normalize_Path(cli_dir.string()),
		"precedence: CLI overrides SUN.INI and OPENTS.INI");

	// CLI cleared -> SUN.INI wins.
	cfg.cli_movie_dir.clear();
	r = Resolve(cfg, {local_dir.string()}, cands);
	Check(r.status == MovieStatus::External && r.source == PathSource::UserIni && r.external_dir == Normalize_Path(ini_dir.string()),
		"precedence: SUN.INI overrides OPENTS.INI");

	// SUN.INI cleared -> OPENTS.INI wins (and detects MIX subfolder).
	cfg.external_path.clear();
	r = Resolve(cfg, {local_dir.string()}, cands);
	Check(r.status == MovieStatus::External && r.source == PathSource::DeploymentIni && r.external_assets.has_mix,
		"precedence: OPENTS.INI overrides auto-detect");

	// All explicit cleared, no local -> auto-detect runs.
	cfg.deployment_movies_dir.clear();
	r = Resolve(cfg, {local_dir.string()}, cands);
	Check(r.status == MovieStatus::External && r.source == PathSource::AutoDetect && r.external_dir == Normalize_Path(auto_mix.string()),
		"auto-detect runs when no local MOVIES*.MIX");

	// Auto-detect disabled -> NotInstalled.
	cfg.auto_detect = false;
	r = Resolve(cfg, {local_dir.string()}, cands);
	Check(r.status == MovieStatus::NotInstalled && r.status_label == "Not Installed",
		"auto-detect disabled reports Not Installed");

	// Local MOVIES*.MIX present -> Local and auto-detect skipped even when enabled.
	cfg.auto_detect = true;
	Write_Bytes(local_dir / "MOVIES01.MIX", "local");
	r = Resolve(cfg, {local_dir.string()}, cands);
	Check(r.status == MovieStatus::Local && r.source == PathSource::None && r.status_label == "Local",
		"local MOVIES*.MIX resolves Local without auto-detect");

	// Stale explicit path falls back cleanly to Local.
	cfg.cli_movie_dir = empty_dir.string();
	r = Resolve(cfg, {local_dir.string()}, cands);
	Check(r.status == MovieStatus::Local, "empty explicit path falls back to local MOVIES*.MIX");

	// Candidate ordering checks.
	auto mp4s = External_Mp4_Candidates("D:\\Ext", "INTRO");
	Check(mp4s.size() == 3
		&& mp4s[0] == "D:\\Ext\\cutscenes\\Rerender\\INTRO.mp4"
		&& mp4s[1] == "D:\\Ext\\Rerender\\INTRO.mp4"
		&& mp4s[2] == "D:\\Ext\\INTRO.mp4",
		"External_Mp4_Candidates order matches spec");

	auto ups = External_Upscale_Dirs("D:\\Ext");
	Check(ups.size() == 2
		&& ups[0] == "D:\\Ext\\cutscenes\\_Upscale"
		&& ups[1] == "D:\\Ext\\_Upscale",
		"External_Upscale_Dirs order matches spec");
}

void Test_Pack_Downloader(std::filesystem::path const & root)
{
	using namespace CutscenePack;

	// Empty URL fails cleanly.
	Request empty_req;
	empty_req.dest_dir = (root / "dst_empty").string();
	Result r_empty = Install_Pack(empty_req);
	Check(!r_empty.ok && !r_empty.error_message.empty(), "empty PackURL fails cleanly");

	// Non-HTTPS remote URL rejected.
	Request http_req;
	http_req.manifest_url = "http://example.org/cutscenes.manifest.json";
	http_req.dest_dir = (root / "dst_http").string();
	Result r_http = Install_Pack(http_req);
	Check(!r_http.ok && r_http.error_message.find("HTTPS") != std::string::npos, "non-HTTPS remote PackURL rejected");

	tsde::updater::KeyPair kp;
	Check(tsde::updater::GenerateEd25519KeyPair("test-cut-1", kp).ok(), "generated test Ed25519 keypair");

	std::vector<PackFileSpec> const files = {
		{"MOVIES01.MIX", "SYNTHETIC-MOVIES01-DATA"},
		{"cutscenes/Rerender/INTRO.mp4", "SYNTHETIC-MP4-BYTES"},
	};

	auto const pack_ok_dir = root / "pack_ok";
	std::filesystem::path manifest_path;
	std::string manifest_json;
	Build_Synthetic_Tspd_Pack(pack_ok_dir, files, kp.key_id, "", false, manifest_path, manifest_json);

	std::string sig_json;
	Check(tsde::updater::SignBytesDetached("patch-manifest", kp.key_id, kp.seed_hex,
		manifest_json.data(), manifest_json.size(), sig_json).ok(), "signed synthetic cutscene manifest");
	std::filesystem::path const sig_path = pack_ok_dir / "cutscenes.manifest.json.sig";
	Write_Bytes(sig_path, sig_json);

	// 1. Valid signed pack installs atomically and triggers callbacks.
	auto const dst_ok = root / "installed_ok";
	bool before_called = false;
	bool after_called = false;
	int progress_events = 0;
	Request ok_req;
	ok_req.manifest_url = manifest_path.string();
	ok_req.dest_dir = dst_ok.string();
	ok_req.pubkey_hex = kp.key_id + ":" + kp.public_key_hex;
	ok_req.on_before_swap = [&]() { before_called = true; };
	ok_req.on_after_swap = [&]() { after_called = true; };

	Result r_ok = Install_Pack(ok_req, [&](Progress const &) { ++progress_events; });
	Check(r_ok.ok && r_ok.files_installed == 2 && before_called && after_called && progress_events > 0,
		"signed pack installs atomically with callbacks");
	Check(Read_Bytes(dst_ok / "MOVIES01.MIX") == "SYNTHETIC-MOVIES01-DATA"
		&& Read_Bytes(dst_ok / "cutscenes" / "Rerender" / "INTRO.mp4") == "SYNTHETIC-MP4-BYTES",
		"installed pack files match source bytes");
	Check(!std::filesystem::exists(dst_ok.wstring() + L".staging")
		&& !std::filesystem::exists(dst_ok.wstring() + L".bak"),
		"atomic swap cleans staging and backup dirs");

	// 2. Re-running over already-installed folder succeeds (reuses verified files).
	Result r_rerun = Install_Pack(ok_req);
	Check(r_rerun.ok && r_rerun.files_installed == 2, "re-install reuses verified existing files");

	// 3. Tampered signature rejected without clobbering existing install.
	auto const dst_sig_keep = root / "installed_sig_keep";
	Write_Bytes(dst_sig_keep / "KEEP.TXT", "stay");
	std::string bad_sig = sig_json;
	for (char & c : bad_sig) {
		if (c == 'a') { c = 'b'; break; }
		if (c == 'b') { c = 'a'; break; }
	}
	auto const bad_sig_path = pack_ok_dir / "bad.sig";
	Write_Bytes(bad_sig_path, bad_sig);
	Request sig_req = ok_req;
	sig_req.dest_dir = dst_sig_keep.string();
	sig_req.sig_url = bad_sig_path.string();
	Result r_sig = Install_Pack(sig_req);
	Check(!r_sig.ok && Read_Bytes(dst_sig_keep / "KEEP.TXT") == "stay", "bad Ed25519 signature rejected safely");

	// 4. Corrupt payload SHA-256 rejected without clobbering existing install.
	auto const pack_bad_dir = root / "pack_corrupt";
	std::filesystem::path bad_manifest;
	std::string bad_manifest_json;
	Build_Synthetic_Tspd_Pack(pack_bad_dir, files, kp.key_id, "", true, bad_manifest, bad_manifest_json);
	auto const dst_corrupt = root / "installed_corrupt";
	Write_Bytes(dst_corrupt / "KEEP.TXT", "intact");
	Request bad_req;
	bad_req.manifest_url = bad_manifest.string();
	bad_req.dest_dir = dst_corrupt.string();
	Result r_bad = Install_Pack(bad_req);
	Check(!r_bad.ok && Read_Bytes(dst_corrupt / "KEEP.TXT") == "intact", "corrupt SHA-256 payload rejected safely");

	// 5. Path traversal entry rejected before disk mutation.
	auto const pack_trav_dir = root / "pack_trav";
	std::filesystem::path trav_manifest;
	std::string trav_json;
	Build_Synthetic_Tspd_Pack(pack_trav_dir, files, kp.key_id, "../escape.mix", false, trav_manifest, trav_json);
	Request trav_req;
	trav_req.manifest_url = trav_manifest.string();
	trav_req.dest_dir = (root / "installed_trav").string();
	Result r_trav = Install_Pack(trav_req);
	Check(!r_trav.ok && !std::filesystem::exists(root / "escape.mix"), "manifest path traversal rejected");

	// 6. Cancellation exits cleanly.
	std::atomic<bool> cancel{true};
	Request cancel_req;
	cancel_req.manifest_url = manifest_path.string();
	cancel_req.dest_dir = (root / "installed_cancel").string();
	Result r_cancel = Install_Pack(cancel_req, nullptr, &cancel);
	Check(!r_cancel.ok && r_cancel.cancelled && !std::filesystem::exists(cancel_req.dest_dir), "cancel flag aborts cleanly");
}

} // namespace


int main(void)
{
	char temp_dir[MAX_PATH] = {};
	if (GetTempPathA(MAX_PATH, temp_dir) == 0) {
		std::printf("GetTempPathA failed\n");
		return 1;
	}
	std::filesystem::path const root = std::filesystem::path(temp_dir)
		/ ("opents-cutscenepath-" + std::to_string(GetCurrentProcessId()));
	std::error_code ec;
	std::filesystem::remove_all(root, ec);
	std::filesystem::create_directories(root, ec);

	Test_Path_And_Url_Helpers();
	Test_Cli_Parsing();
	Test_Precedence_And_Detection(root);
	Test_Pack_Downloader(root);

	std::filesystem::remove_all(root, ec);
	std::printf("\n%s (%d failures)\n", Failures == 0 ? "All checks passed." : "FAILED", Failures);
	return Failures == 0 ? 0 : 1;
}
