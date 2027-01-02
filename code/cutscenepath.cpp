/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "cutscenepath.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>

namespace CutscenePath {

namespace {

MoviesConfig GlobalConfig;

bool Equal_Ignore_Case(char const * a, char const * b)
{
	if (a == nullptr || b == nullptr) {
		return(false);
	}
	return(_stricmp(a, b) == 0);
}

bool Starts_With_Ignore_Case(std::string_view text, std::string_view prefix)
{
	if (text.size() < prefix.size()) {
		return(false);
	}
	return(_strnicmp(text.data(), prefix.data(), prefix.size()) == 0);
}

std::string Trim_Ascii(std::string_view raw)
{
	size_t first = 0;
	while (first < raw.size() && std::isspace(static_cast<unsigned char>(raw[first])) != 0) {
		++first;
	}
	size_t last = raw.size();
	while (last > first && std::isspace(static_cast<unsigned char>(raw[last - 1])) != 0) {
		--last;
	}
	return(std::string(raw.substr(first, last - first)));
}

std::string Strip_Surrounding_Quotes(std::string_view raw)
{
	std::string s = Trim_Ascii(raw);
	if (s.size() >= 2 && ((s.front() == '"' && s.back() == '"') || (s.front() == '\'' && s.back() == '\''))) {
		s = s.substr(1, s.size() - 2);
	}
	return(Trim_Ascii(s));
}

std::string Read_Env_Var(char const * name)
{
	DWORD const needed = GetEnvironmentVariableA(name, nullptr, 0);
	if (needed == 0) {
		return {};
	}
	std::string buf(needed, '\0');
	DWORD const written = GetEnvironmentVariableA(name, buf.data(), needed);
	if (written == 0) {
		return {};
	}
	buf.resize(written);
	return(buf);
}

std::string Read_Reg_String(HKEY root, char const * subkey, char const * value_name)
{
	HKEY hkey = nullptr;
	if (RegOpenKeyExA(root, subkey, 0, KEY_READ, &hkey) != ERROR_SUCCESS) {
		return {};
	}
	DWORD type = 0;
	DWORD size = 0;
	std::string out;
	if (RegQueryValueExA(hkey, value_name, nullptr, &type, nullptr, &size) == ERROR_SUCCESS
		&& (type == REG_SZ || type == REG_EXPAND_SZ)
		&& size > 0 && size <= 4096) {
		std::string buf(size, '\0');
		if (RegQueryValueExA(hkey, value_name, nullptr, &type, reinterpret_cast<LPBYTE>(buf.data()), &size) == ERROR_SUCCESS) {
			while (!buf.empty() && buf.back() == '\0') {
				buf.pop_back();
			}
			if (type == REG_EXPAND_SZ && !buf.empty()) {
				DWORD const exp_need = ExpandEnvironmentStringsA(buf.c_str(), nullptr, 0);
				if (exp_need > 0 && exp_need <= 4096) {
					std::string expanded(exp_need, '\0');
					DWORD const exp_got = ExpandEnvironmentStringsA(buf.c_str(), expanded.data(), exp_need);
					if (exp_got > 0) {
						while (!expanded.empty() && expanded.back() == '\0') {
							expanded.pop_back();
						}
						out = std::move(expanded);
					}
				}
			} else {
				out = std::move(buf);
			}
		}
	}
	RegCloseKey(hkey);
	return(out);
}

void Push_Unique_Normalized(std::vector<std::string> & out, std::string_view raw)
{
	std::string const norm = Normalize_Path(raw);
	if (norm.empty()) {
		return;
	}
	for (std::string const & existing : out) {
		if (_stricmp(existing.c_str(), norm.c_str()) == 0) {
			return;
		}
	}
	out.push_back(norm);
}

bool Dir_Exists(std::string const & dir)
{
	if (dir.empty()) {
		return(false);
	}
	DWORD const attrs = GetFileAttributesA(dir.c_str());
	return(attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

void Collect_Mix_Files_In_Dir(std::string const & dir, std::vector<std::string> & out)
{
	if (!Dir_Exists(dir)) {
		return;
	}
	std::string pattern = dir;
	if (pattern.back() != '\\') {
		pattern.push_back('\\');
	}
	pattern += "MOVIES*.MIX";

	WIN32_FIND_DATAA fd = {};
	HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) {
		return;
	}
	do {
		if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
			continue;
		}
		std::string full = dir;
		if (full.back() != '\\') {
			full.push_back('\\');
		}
		full += fd.cFileName;
		std::string const base = Base_Name(full);
		bool dup = false;
		for (std::string const & existing : out) {
			if (_stricmp(Base_Name(existing).c_str(), base.c_str()) == 0) {
				dup = true;
				break;
			}
		}
		if (!dup) {
			out.push_back(std::move(full));
		}
	} while (FindNextFileA(h, &fd));
	FindClose(h);
}

bool Dir_Has_Extension(std::string const & dir, char const * ext_pattern)
{
	if (!Dir_Exists(dir)) {
		return(false);
	}
	std::string pattern = dir;
	if (pattern.back() != '\\') {
		pattern.push_back('\\');
	}
	pattern += ext_pattern;

	WIN32_FIND_DATAA fd = {};
	HANDLE h = FindFirstFileA(pattern.c_str(), &fd);
	if (h == INVALID_HANDLE_VALUE) {
		return(false);
	}
	bool found = false;
	do {
		if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
			found = true;
			break;
		}
	} while (FindNextFileA(h, &fd));
	FindClose(h);
	return(found);
}

std::string Join_Path(std::string_view dir, std::string_view child)
{
	if (dir.empty()) {
		return(std::string(child));
	}
	std::string out(dir);
	if (out.back() != '\\' && out.back() != '/') {
		out.push_back('\\');
	}
	out.append(child);
	return(out);
}

std::string Strip_Install_Dir_From_Uninstall(std::string const & reg_val)
{
	std::string cleaned = Strip_Surrounding_Quotes(reg_val);
	if (cleaned.empty()) {
		return {};
	}
	if (Dir_Exists(cleaned)) {
		return(cleaned);
	}
	size_t const slash = cleaned.find_last_of("\\/");
	if (slash != std::string::npos) {
		std::string const parent = cleaned.substr(0, slash);
		if (Dir_Exists(parent)) {
			return(parent);
		}
	}
	return {};
}

bool Is_Loopback_Authority(std::string_view after_scheme)
{
	size_t end = after_scheme.find_first_of("/?#");
	std::string_view authority = (end == std::string_view::npos) ? after_scheme : after_scheme.substr(0, end);
	if (authority.empty()) {
		return(false);
	}
	if (authority.front() == '[') {
		size_t const close = authority.find(']');
		if (close == std::string_view::npos) {
			return(false);
		}
		std::string_view host = authority.substr(0, close + 1);
		return(host == "[::1]");
	}
	size_t const colon = authority.find(':');
	std::string_view host = (colon == std::string_view::npos) ? authority : authority.substr(0, colon);
	return(_strnicmp(host.data(), "127.0.0.1", host.size()) == 0 && host.size() == 9)
		|| (_strnicmp(host.data(), "localhost", host.size()) == 0 && host.size() == 9);
}

} // namespace


void MoviesConfig::Reset(void)
{
	*this = MoviesConfig{};
}


MoviesConfig & Global(void)
{
	return(GlobalConfig);
}


std::string Normalize_Path(std::string_view raw)
{
	std::string s = Strip_Surrounding_Quotes(raw);
	if (s.empty()) {
		return {};
	}
	for (char & ch : s) {
		if (ch == '/') {
			ch = '\\';
		}
	}

	bool const is_unc = (s.size() >= 2 && s[0] == '\\' && s[1] == '\\');
	std::string out;
	out.reserve(s.size());
	bool prev_slash = false;
	for (size_t i = 0; i < s.size(); ++i) {
		char const ch = s[i];
		if (ch == '\\') {
			if (is_unc && i < 2) {
				out.push_back('\\');
				prev_slash = true;
				continue;
			}
			if (!prev_slash) {
				out.push_back('\\');
				prev_slash = true;
			}
		} else {
			out.push_back(ch);
			prev_slash = false;
		}
	}

	while (out.size() > 1 && out.back() == '\\') {
		if (out.size() == 3 && std::isalpha(static_cast<unsigned char>(out[0])) != 0 && out[1] == ':') {
			break;
		}
		if (is_unc && out.size() == 2) {
			break;
		}
		out.pop_back();
	}
	if (out.size() == 2 && std::isalpha(static_cast<unsigned char>(out[0])) != 0 && out[1] == ':') {
		out.push_back('\\');
	}
	return(out);
}


std::string Sanitize_Pack_Url(std::string_view raw)
{
	std::string out = Strip_Surrounding_Quotes(raw);
	out.erase(std::remove_if(out.begin(), out.end(), [](unsigned char ch) {
		return(ch < 0x20u || ch == 0x7Fu);
	}), out.end());
	if (out.size() > 2048) {
		out.resize(2048);
	}
	return(out);
}


bool Is_Allowed_Pack_Url(std::string_view url)
{
	std::string const clean = Sanitize_Pack_Url(url);
	if (clean.empty()) {
		return(false);
	}
	if (Starts_With_Ignore_Case(clean, "https://")) {
		return(clean.size() > 8);
	}
	if (Starts_With_Ignore_Case(clean, "http://")) {
		return(Is_Loopback_Authority(std::string_view(clean).substr(7)));
	}
	return(false);
}


std::string Effective_Pack_Url(MoviesConfig const & cfg)
{
	if (!cfg.cli_pack_url.empty()) {
		return(Sanitize_Pack_Url(cfg.cli_pack_url));
	}
	return(Sanitize_Pack_Url(cfg.pack_url));
}


std::string Default_Pack_Install_Dir(void)
{
	std::string const local = Read_Env_Var("LOCALAPPDATA");
	if (local.empty()) {
		return {};
	}
	return(Normalize_Path(Join_Path(local, "TiberianSunDefinitive\\Cutscenes")));
}


std::string Format_Status_Label(MovieStatus status, std::string_view external_dir)
{
	switch (status) {
		case MovieStatus::Local:
			return("Local");
		case MovieStatus::External:
			if (!external_dir.empty()) {
				return("External: " + std::string(external_dir));
			}
			return("External");
		case MovieStatus::NotInstalled:
		default:
			return("Not Installed");
	}
}


std::string Shorten_Path_For_Display(std::string_view path, std::size_t max_chars)
{
	if (path.size() <= max_chars || max_chars < 10) {
		return(std::string(path));
	}
	size_t const tail = max_chars - 5;
	size_t const sep = path.find('\\');
	if (sep != std::string_view::npos && sep <= 3) {
		std::string const prefix(path.substr(0, sep + 1));
		size_t const rem = max_chars > prefix.size() + 3 ? max_chars - prefix.size() - 3 : 4;
		return(prefix + "..." + std::string(path.substr(path.size() - std::min(rem, path.size()))));
	}
	return("..." + std::string(path.substr(path.size() - tail)));
}


std::string Base_Name(std::string_view path)
{
	size_t const slash = path.find_last_of("\\/");
	if (slash == std::string_view::npos) {
		return(std::string(path));
	}
	return(std::string(path.substr(slash + 1)));
}


bool Try_Parse_Cli_Arg(MoviesConfig & cfg, int & index, int argc, char const * const * argv)
{
	if (argv == nullptr || index < 0 || index >= argc || argv[index] == nullptr) {
		return(false);
	}
	std::string const cleaned = Strip_Surrounding_Quotes(argv[index]);
	auto consume = [&](char const * prefix_eq, char const * exact, std::string & out_val) -> bool {
		if (Starts_With_Ignore_Case(cleaned, prefix_eq)) {
			out_val = Strip_Surrounding_Quotes(std::string_view(cleaned).substr(std::strlen(prefix_eq)));
			return(true);
		}
		if (Equal_Ignore_Case(cleaned.c_str(), exact) && index + 1 < argc && argv[index + 1] != nullptr) {
			++index;
			out_val = Strip_Surrounding_Quotes(argv[index]);
			return(true);
		}
		return(false);
	};

	std::string val;
	if (consume("-MOVIEDIR=", "-MOVIEDIR", val)) {
		cfg.cli_movie_dir = Normalize_Path(val);
		return(true);
	}
	if (consume("-MOVIEPACKURL=", "-MOVIEPACKURL", val)) {
		cfg.cli_pack_url = Sanitize_Pack_Url(val);
		return(true);
	}
	return(false);
}


DetectionResult Inspect_Directory(std::string const & dir)
{
	DetectionResult res;
	std::string const norm = Normalize_Path(dir);
	if (norm.empty() || !Dir_Exists(norm)) {
		return(res);
	}

	Collect_Mix_Files_In_Dir(norm, res.mix_files);
	Collect_Mix_Files_In_Dir(Join_Path(norm, "MIX"), res.mix_files);
	std::sort(res.mix_files.begin(), res.mix_files.end(), [](std::string const & a, std::string const & b) {
		return(_stricmp(Base_Name(a).c_str(), Base_Name(b).c_str()) < 0);
	});
	res.has_mix = !res.mix_files.empty();

	res.has_rerender = Dir_Has_Extension(Join_Path(norm, "cutscenes\\Rerender"), "*.mp4")
		|| Dir_Has_Extension(Join_Path(norm, "Rerender"), "*.mp4")
		|| Dir_Has_Extension(norm, "*.mp4");

	res.has_upscale = Dir_Has_Extension(Join_Path(norm, "cutscenes\\_Upscale"), "*.mp4")
		|| Dir_Has_Extension(Join_Path(norm, "_Upscale"), "*.mp4");

	return(res);
}


std::vector<std::string> Default_Auto_Detect_Candidates(std::string const & local_app_data_override)
{
	std::vector<std::string> candidates;

	std::string const local = local_app_data_override.empty()
		? Read_Env_Var("LOCALAPPDATA")
		: local_app_data_override;
	if (!local.empty()) {
		Push_Unique_Normalized(candidates, Join_Path(local, "TiberianSunDefinitive\\Cutscenes"));
		Push_Unique_Normalized(candidates, Join_Path(local, "Programs\\Tiberian Sun"));
	}

	std::string const pf86 = Read_Env_Var("ProgramFiles(x86)");
	std::string const pf64 = Read_Env_Var("ProgramFiles");

	for (std::string const & root : {pf86, pf64}) {
		if (root.empty()) {
			continue;
		}
		Push_Unique_Normalized(candidates, Join_Path(root, "Steam\\steamapps\\common\\Command & Conquer Tiberian Sun"));
		Push_Unique_Normalized(candidates, Join_Path(root, "Steam\\steamapps\\common\\Tiberian Sun"));
		Push_Unique_Normalized(candidates, Join_Path(root, "EA Games\\Command & Conquer Tiberian Sun"));
		Push_Unique_Normalized(candidates, Join_Path(root, "EA Games\\Command and Conquer Tiberian Sun"));
		Push_Unique_Normalized(candidates, Join_Path(root, "Origin Games\\Command & Conquer Tiberian Sun"));
		Push_Unique_Normalized(candidates, Join_Path(root, "Origin Games\\Command and Conquer Tiberian Sun"));
		Push_Unique_Normalized(candidates, Join_Path(root, "Westwood\\SUN"));
		Push_Unique_Normalized(candidates, Join_Path(root, "CnCNet\\TiberianSun"));
		Push_Unique_Normalized(candidates, Join_Path(root, "Games\\Tiberian Sun"));
	}

	// Read-only registry probes for existing Steam / EA / Westwood installs.
	struct RegProbe {
		HKEY root;
		char const * subkey;
		char const * value;
		bool strip_leaf;
	};
	RegProbe const probes[] = {
		{HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\Westwood\\Tiberian Sun", "InstallPath", true},
		{HKEY_LOCAL_MACHINE, "SOFTWARE\\Westwood\\Tiberian Sun", "InstallPath", true},
		{HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\EA Games\\Command & Conquer Tiberian Sun", "Install Dir", false},
		{HKEY_LOCAL_MACHINE, "SOFTWARE\\EA Games\\Command & Conquer Tiberian Sun", "Install Dir", false},
		{HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\EA Games\\Command and Conquer Tiberian Sun", "Install Dir", false},
		{HKEY_CURRENT_USER, "SOFTWARE\\Westwood\\Tiberian Sun", "InstallPath", true},
		{HKEY_LOCAL_MACHINE, "SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\CnCNet Tiberian Sun", "InstallLocation", false},
		{HKEY_CURRENT_USER, "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\CnCNet Tiberian Sun", "InstallLocation", false},
	};
	for (RegProbe const & p : probes) {
		std::string const raw = Read_Reg_String(p.root, p.subkey, p.value);
		if (raw.empty()) {
			continue;
		}
		std::string const dir = p.strip_leaf ? Strip_Install_Dir_From_Uninstall(raw) : raw;
		Push_Unique_Normalized(candidates, dir);
	}

	for (HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
		std::string const steam = Read_Reg_String(root, "SOFTWARE\\Valve\\Steam", "SteamPath");
		std::string const steam_alt = Read_Reg_String(root, "SOFTWARE\\WOW6432Node\\Valve\\Steam", "InstallPath");
		for (std::string const & base : {steam, steam_alt}) {
			if (!base.empty()) {
				Push_Unique_Normalized(candidates, Join_Path(base, "steamapps\\common\\Command & Conquer Tiberian Sun"));
				Push_Unique_Normalized(candidates, Join_Path(base, "steamapps\\common\\Tiberian Sun"));
			}
		}
	}

	return(candidates);
}


std::string Auto_Detect_Directory(std::vector<std::string> const & candidates)
{
	std::string first_partial;
	for (std::string const & cand : candidates) {
		std::string const norm = Normalize_Path(cand);
		if (norm.empty()) {
			continue;
		}
		DetectionResult const det = Inspect_Directory(norm);
		if (det.has_mix) {
			return(norm);
		}
		if (first_partial.empty() && (det.has_rerender || det.has_upscale)) {
			first_partial = norm;
		}
	}
	return(first_partial);
}


Resolution Resolve(
	MoviesConfig const & cfg,
	std::vector<std::string> const & local_roots,
	std::vector<std::string> const & auto_detect_candidates)
{
	Resolution res;

	for (std::string const & root : local_roots) {
		DetectionResult const det = Inspect_Directory(root);
		if (det.has_mix) {
			res.local_assets.has_mix = true;
			for (std::string const & mix : det.mix_files) {
				std::string const base = Base_Name(mix);
				bool dup = false;
				for (std::string const & ex : res.local_assets.mix_files) {
					if (_stricmp(Base_Name(ex).c_str(), base.c_str()) == 0) {
						dup = true;
						break;
					}
				}
				if (!dup) {
					res.local_assets.mix_files.push_back(mix);
				}
			}
		}
		res.local_assets.has_rerender = res.local_assets.has_rerender || det.has_rerender;
		res.local_assets.has_upscale = res.local_assets.has_upscale || det.has_upscale;
	}

	// Explicit precedence: CLI -MOVIEDIR > SUN.INI [Movies] ExternalPath > OPENTS.INI [Directories] Movies.
	struct Candidate {
		PathSource source;
		std::string const * path;
	};
	Candidate const explicit_order[] = {
		{PathSource::Cli, &cfg.cli_movie_dir},
		{PathSource::UserIni, &cfg.external_path},
		{PathSource::DeploymentIni, &cfg.deployment_movies_dir},
	};
	for (Candidate const & c : explicit_order) {
		std::string const norm = Normalize_Path(*c.path);
		if (norm.empty()) {
			continue;
		}
		DetectionResult const det = Inspect_Directory(norm);
		if (det.Any()) {
			res.status = MovieStatus::External;
			res.source = c.source;
			res.external_dir = norm;
			res.external_assets = det;
			res.status_label = Format_Status_Label(res.status, res.external_dir);
			return(res);
		}
	}

	// When local MOVIES*.MIX is present, do not auto-detect external installations.
	if (res.local_assets.has_mix) {
		res.status = MovieStatus::Local;
		res.source = PathSource::None;
		res.status_label = Format_Status_Label(res.status, {});
		return(res);
	}

	if (cfg.auto_detect) {
		std::string const detected = Auto_Detect_Directory(auto_detect_candidates);
		if (!detected.empty()) {
			res.status = MovieStatus::External;
			res.source = PathSource::AutoDetect;
			res.external_dir = detected;
			res.external_assets = Inspect_Directory(detected);
			res.status_label = Format_Status_Label(res.status, res.external_dir);
			return(res);
		}
	}

	if (res.local_assets.Any()) {
		res.status = MovieStatus::Local;
		res.source = PathSource::None;
		res.status_label = Format_Status_Label(res.status, {});
		return(res);
	}

	res.status = MovieStatus::NotInstalled;
	res.source = PathSource::None;
	res.status_label = Format_Status_Label(res.status, {});
	return(res);
}


std::vector<std::string> External_Mp4_Candidates(std::string const & ext_dir, std::string const & stem)
{
	std::vector<std::string> out;
	std::string const norm = Normalize_Path(ext_dir);
	if (norm.empty() || stem.empty()) {
		return(out);
	}
	out.push_back(Join_Path(norm, "cutscenes\\Rerender\\" + stem + ".mp4"));
	out.push_back(Join_Path(norm, "Rerender\\" + stem + ".mp4"));
	out.push_back(Join_Path(norm, stem + ".mp4"));
	return(out);
}


std::vector<std::string> External_Upscale_Dirs(std::string const & ext_dir)
{
	std::vector<std::string> out;
	std::string const norm = Normalize_Path(ext_dir);
	if (norm.empty()) {
		return(out);
	}
	out.push_back(Join_Path(norm, "cutscenes\\_Upscale"));
	out.push_back(Join_Path(norm, "_Upscale"));
	return(out);
}

} // namespace CutscenePath
