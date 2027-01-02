/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A ratchet on the things that make a lockstep simulation diverge between machines: reading the wall
// clock, drawing from the C library's random numbers, keying an associative container on a
// pointer (whose order follows the allocator), and starting threads or using atomics (a second
// thread has no fixed order against the tick; docs/_triage/plan-cpu-threading.md section 5). Each
// source file may use each no more often than baseline.txt records. A new use fails the test; the author either removes it, keeps it out of
// simulation code, or raises the count in the baseline in the same change, where a reviewer sees it.
//
//   SimLint            checks the tree against the baseline.
//   SimLint --print    writes the current counts in the baseline format.

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct Rule {
	char const * Name;
	std::regex Pattern;
};


std::vector<Rule> const & Rules(void)
{
	static std::vector<Rule> const rules = {
		{"wallclock", std::regex(R"(\b(timeGetTime|GetTickCount|GetTickCount64|QueryPerformanceCounter|steady_clock|system_clock|high_resolution_clock|GetSystemTime|GetLocalTime|GetSystemTimeAsFileTime)\b|\btime\s*\(\s*(NULL|0|nullptr)\s*\)|\bclock\s*\(\s*\))")},
		{"clibrandom", std::regex(R"(\b(rand|srand)\s*\()")},
		{"pointerkey", std::regex(R"(\b(unordered_)?(multi)?(map|set)\s*<\s*(const\s+)?[A-Za-z_][A-Za-z0-9_:]*\s*(const\s*)?\*)")},
		{"threads", std::regex(R"(\b(std::thread|std::jthread|std::async|std::atomic\w*|CreateThread|_beginthread|_beginthreadex|thread_local|RenderJobs::Run)\b)")},
	};
	return(rules);
}


// Removes comments and string contents so that prose does not count; keeps line structure.
std::string Strip(std::string const & text)
{
	std::string out;
	out.reserve(text.size());
	enum { CODE, LINE, BLOCK, STRING, CHAR } state = CODE;
	for (std::size_t i = 0; i < text.size(); i++) {
		char c = text[i];
		char next = i + 1 < text.size() ? text[i + 1] : '\0';
		switch (state) {
			case CODE:
				if (c == '/' && next == '/') { state = LINE; i++; }
				else if (c == '/' && next == '*') { state = BLOCK; i++; }
				else if (c == '"') { state = STRING; out += c; }
				else if (c == '\'') { state = CHAR; out += c; }
				else { out += c; }
				break;
			case LINE:
				if (c == '\n') { state = CODE; out += c; }
				break;
			case BLOCK:
				if (c == '*' && next == '/') { state = CODE; i++; }
				else if (c == '\n') { out += c; }
				break;
			case STRING:
				if (c == '\\') { i++; }
				else if (c == '"') { state = CODE; out += c; }
				else if (c == '\n') { state = CODE; out += c; }
				break;
			case CHAR:
				if (c == '\\') { i++; }
				else if (c == '\'' || c == '\n') { state = CODE; out += c; }
				break;
		}
	}
	return(out);
}


// "rule count path" keyed by rule and path, with forward slashes.
using Counts = std::map<std::pair<std::string, std::string>, int>;


Counts Scan(fs::path const & root)
{
	Counts counts;
	for (fs::directory_entry const & entry : fs::recursive_directory_iterator(root)) {
		if (!entry.is_regular_file()) {
			continue;
		}
		std::string const extension = entry.path().extension().string();
		if (extension != ".cpp" && extension != ".h" && extension != ".hh" && extension != ".hpp") {
			continue;
		}
		std::string const relative = fs::relative(entry.path(), root).generic_string();
		if (relative.rfind("shaders/generated", 0) == 0) {
			continue;
		}
		std::ifstream file(entry.path(), std::ios::binary);
		std::stringstream buffer;
		buffer << file.rdbuf();
		std::string const code = Strip(buffer.str());
		for (Rule const & rule : Rules()) {
			int const found = static_cast<int>(std::distance(std::sregex_iterator(code.begin(), code.end(), rule.Pattern), std::sregex_iterator()));
			if (found > 0) {
				counts[{rule.Name, relative}] = found;
			}
		}
	}
	return(counts);
}


Counts Load_Baseline(char const * path)
{
	Counts counts;
	std::ifstream file(path);
	std::string line;
	while (std::getline(file, line)) {
		if (line.empty() || line[0] == '#') {
			continue;
		}
		std::istringstream stream(line);
		std::string rule, name;
		int count = 0;
		if (stream >> rule >> count >> name) {
			counts[{rule, name}] = count;
		}
	}
	return(counts);
}

}	// namespace


int main(int argc, char ** argv)
{
	Counts const now = Scan(SIMLINT_SOURCE_DIR);

	if (argc > 1 && std::string(argv[1]) == "--print") {
		std::printf("# rule count path. A file may use a rule no more often than recorded; see simlint.cpp.\n");
		for (auto const & [key, count] : now) {
			std::printf("%s %d %s\n", key.first.c_str(), count, key.second.c_str());
		}
		return(0);
	}

	Counts const baseline = Load_Baseline(SIMLINT_BASELINE);
	if (baseline.empty()) {
		std::printf("baseline.txt is missing or empty\n");
		return(1);
	}

	int failures = 0;
	for (auto const & [key, count] : now) {
		auto known = baseline.find(key);
		int const allowed = known == baseline.end() ? 0 : known->second;
		if (count > allowed) {
			std::printf("NEW %s use in %s: %d found, %d recorded\n", key.first.c_str(), key.second.c_str(), count, allowed);
			failures++;
		}
	}
	std::printf("%zu file/rule pairs checked, %d new use(s)\n", now.size(), failures);
	return(failures == 0 ? 0 : 1);
}
