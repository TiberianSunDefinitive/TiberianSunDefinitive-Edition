// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "maptext.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace {

using MapText::Document;
using MapText::Entry;

int Failures = 0;
int Passed = 0;

void Check(bool ok, char const * what)
{
	if (ok) {
		++Passed;
	} else {
		std::printf("FAILED: %s\n", what);
		++Failures;
	}
}


std::string Read_File(std::filesystem::path const & path)
{
	std::ifstream file(path, std::ios::binary);
	if (!file) return {};
	file.seekg(0, std::ios::end);
	std::streamoff const size = file.tellg();
	if (size <= 0) return {};
	file.seekg(0, std::ios::beg);
	std::string bytes(static_cast<std::size_t>(size), '\0');
	file.read(bytes.data(), size);
	return bytes;
}


bool Ends_With_Map(std::filesystem::path const & path)
{
	std::string ext = path.extension().string();
	for (char & ch : ext) {
		if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
	}
	return ext == ".map";
}


void Case_Sensitivity_And_Blanks()
{
	std::string const src =
		"  [General]  \r\n"
		"  Key  =  Value  \r\n"
		"key=lower\r\n"
		"\r\n"
		"   \t   \r\n"
		"[ General ]\r\n"
		"Spaced=yes\r\n"
		"[general]\r\n"
		"Key=other\r\n";

	Document doc(src);
	Check(doc.Bytes() == src, "bytes preserved verbatim on load");
	Check(doc.Sections() == std::vector<std::string>{"General", " General ", "general"}, "section names keep case and inner spaces");
	Check(doc.Has("General") && doc.Has(" General ") && doc.Has("general") && !doc.Has("GENERAL"), "Has is case and space sensitive");
	Check(doc.Get("General", "Key") == "Value", "key and value trimmed of surrounding spaces");
	Check(doc.Get("General", "key") == "lower", "keys are case sensitive");
	Check(!doc.Get("General", "KEY").has_value(), "missing case variant returns nullopt");
	Check(doc.Get(" General ", "Spaced") == "yes", "spaces inside section brackets belong to the name");
	Check(doc.Get("general", "Key") == "other", "lowercase section is distinct");

	// Empty section header stays addressable and accepts Set without duplicating the header.
	Document empty("[Empty]\r\n\r\n[Full]\r\nA=1\r\n");
	Check(empty.Has("Empty") && empty.Entries("Empty").empty(), "empty section is present with no entries");
	empty.Set("Empty", "X", "9");
	Check(empty.Bytes() == "[Empty]\r\nX=9\r\n\r\n[Full]\r\nA=1\r\n", "Set populates an existing empty section in place");
	Check(empty.Remove("Empty", "X"), "Remove deletes the added entry from the formerly empty section");
	Check(empty.Bytes() == "[Empty]\r\n\r\n[Full]\r\nA=1\r\n", "removing the entry restores the empty section verbatim");
}


void Comments_No_Equals_Empty_And_Special_Values()
{
	std::string const src =
		"[S]\r\n"
		"; full comment\r\n"
		"   ; indented comment\r\n"
		"#hash=kept\r\n"
		"//slash=kept\r\n"
		"line without equals\r\n"
		"no_equals_before ; a=b\r\n"
		"=missing_key\r\n"
		"   =also_missing_key\r\n"
		"empty_val=\r\n"
		"space_val=   \t  \r\n"
		"comment_val=  ; comment only\r\n"
		"semi_val=alpha ; trailing note\r\n"
		"eq_val=AA==BB=CC\r\n"
		"both=x=y ; z=w\r\n"
		"[Header;WithSemi] ; ignored after bracket\r\n"
		"k=1\r\n";

	Document doc(src);
	Check(doc.Bytes() == src, "comment and special syntax file stays verbatim");
	Check(doc.Sections() == std::vector<std::string>{"S", "Header;WithSemi"}, "section header is not cut by semicolon before ']'");
	Check(doc.Get("S", "#hash") == "kept", "'#' is not a comment mark");
	Check(doc.Get("S", "//slash") == "kept", "'//' is not a comment mark");
	Check(!doc.Get("S", "line without equals").has_value(), "line without '=' is ignored");
	Check(!doc.Get("S", "a").has_value(), "assignment inside comment is ignored");
	Check(!doc.Get("S", "").has_value(), "empty key is ignored");
	Check(!doc.Get("S", "empty_val").has_value(), "empty value is ignored");
	Check(!doc.Get("S", "space_val").has_value(), "whitespace-only value is ignored");
	Check(!doc.Get("S", "comment_val").has_value(), "comment-only value is ignored");
	Check(doc.Get("S", "semi_val") == "alpha", "value ends at first ';'");
	Check(doc.Get("S", "eq_val") == "AA==BB=CC", "value keeps '=' characters");
	Check(doc.Get("S", "both") == "x=y", "value keeps '=' before ';'");
	Check(doc.Get("Header;WithSemi", "k") == "1", "entries under section with semicolon read cleanly");

	// Updating a value preserves inline comments and surrounding whitespace.
	doc.Set("S", "semi_val", "beta");
	Check(doc.Get("S", "semi_val") == "beta", "Set updates value with inline comment");
	Check(doc.Bytes().find("semi_val=beta ; trailing note\r\n") != std::string::npos, "inline comment stays untouched");
	doc.Set("S", "semi_val", "alpha");
	Check(doc.Bytes() == src, "setting back restores exact bytes");

	// Setting an empty value removes the key; invalid values with ';' or newline are refused.
	doc.Set("S", "semi_val", "bad;val");
	Check(doc.Get("S", "semi_val") == "alpha", "Set refuses a value containing ';'");
	doc.Set("S", "semi_val", "bad\nval");
	Check(doc.Get("S", "semi_val") == "alpha", "Set refuses a value containing newline");
	doc.Set("S", "[bad]", "1");
	Check(!doc.Get("S", "[bad]").has_value() && !doc.Has("bad"), "Set refuses a key that parses as a section header");
	doc.Set("S", "semi_val", "");
	Check(!doc.Get("S", "semi_val").has_value(), "Set with empty value removes the key");
}


void Repeated_Keys_And_Sections()
{
	std::string const src =
		"[NALASR]\n"
		"Name=Laser\n"
		"Primary=LaserFire2\n"
		"Turret=yes\n"
		";\n"
		"Turret=no\n"
		"TurretAnim=NALASR\n"
		"\n"
		"[Other]\n"
		"Keep=1\n"
		"\n"
		"[NALASR]\n"
		"Name=Laser2\n"
		"Extra=9\n";

	Document doc(src);
	Check(doc.Sections() == std::vector<std::string>{"NALASR", "Other"}, "repeated section appears once in file order");
	std::vector<Entry> const expected{
		{"Primary", "LaserFire2"},
		{"Turret", "no"},
		{"TurretAnim", "NALASR"},
		{"Name", "Laser2"},
		{"Extra", "9"},
	};
	Check(doc.Entries("NALASR") == expected, "repeated keys and sections merge in last-occurrence order");
	Check(doc.Get("NALASR", "Turret") == "no" && doc.Get("NALASR", "Name") == "Laser2", "later value wins across repeats");

	// Changing a repeated key updates the last occurrence; changing it back restores exact bytes.
	doc.Set("NALASR", "Name", "Laser3");
	Check(doc.Get("NALASR", "Name") == "Laser3", "Set updates repeated key's winning occurrence");
	doc.Set("NALASR", "Name", "Laser2");
	Check(doc.Bytes() == src, "restoring repeated key gives identical bytes");

	// Adding a new key to a repeated section places it in the last block.
	Document add_doc(src);
	add_doc.Set("NALASR", "Added", "7");
	Check(add_doc.Entries("NALASR").back() == Entry{"Added", "7"}, "new key in repeated section lands at the end");

	// Removing a repeated key removes every occurrence so no older value resurfaces.
	Document rem_doc(src);
	Check(rem_doc.Remove("NALASR", "Name"), "Remove returns true for repeated key");
	Check(!rem_doc.Get("NALASR", "Name").has_value(), "earlier occurrence of removed key does not resurface");
	Check(rem_doc.Get("Other", "Keep") == "1", "other section stays untouched when removing from repeated section");

	// Renaming a repeated key drops earlier duplicates and keeps place/value of the winning one.
	Document ren_doc(src);
	Check(ren_doc.Rename("NALASR", "Turret", "HasTurret"), "Rename succeeds on repeated key");
	Check(!ren_doc.Get("NALASR", "Turret").has_value() && ren_doc.Get("NALASR", "HasTurret") == "no",
		"renamed repeated key leaves no shadow behind");

	// Removing a repeated section removes every block of it.
	Document rem_sec(src);
	Check(rem_sec.Remove_Section("NALASR"), "Remove_Section returns true");
	Check(!rem_sec.Has("NALASR") && rem_sec.Sections() == std::vector<std::string>{"Other"}, "all blocks of repeated section removed");
	Check(rem_sec.Get("Other", "Keep") == "1", "middle section survives repeated section removal");
}


void Pre_Section_Missing_Eol_Tabs_High_Bytes_And_Long_Lines()
{
	// Text before first section, tabs, bytes > 127, embedded control trim, missing final EOL.
	std::string const high_key = std::string("K") + static_cast<char>(0xDD) + static_cast<char>(0x9D);
	std::string const high_val = std::string(1, static_cast<char>(0xDD)) + "val" + static_cast<char>(0xFF);
	std::string const src =
		"; header comment\n"
		"Orphan=ignored\n"
		"\t[S]\t\n"
		"\tTabKey\t=\tTabVal\t; tab comment\n"
		+ high_key + "=" + high_val + "\n"
		"Last=no_eol";

	Document doc(src);
	Check(doc.Bytes() == src, "special bytes and missing final EOL preserved verbatim");
	Check(doc.Sections() == std::vector<std::string>{"S"}, "pre-section lines are ignored");
	Check(!doc.Get("S", "Orphan").has_value(), "pre-section key is not read");
	Check(doc.Get("S", "TabKey") == "TabVal", "tabs around header, key, value, and comment trim cleanly");
	Check(doc.Get("S", high_key) == high_val, "bytes above 127 are preserved without being trimmed");
	Check(doc.Get("S", "Last") == "no_eol", "final line without newline is read");

	// Changing last line without EOL and changing back preserves missing EOL.
	doc.Set("S", "Last", "changed");
	Check(doc.Get("S", "Last") == "changed" && doc.Bytes().back() != '\n', "editing last line keeps missing EOL");
	doc.Set("S", "Last", "no_eol");
	Check(doc.Bytes() == src, "restoring last line without EOL gives identical bytes");

	// Appending a new key after a line without EOL inserts the file's EOL (LF) first.
	doc.Set("S", "After", "1");
	Check(doc.Get("S", "Last") == "no_eol" && doc.Get("S", "After") == "1", "new key after unterminated line separates cleanly");
	Check(doc.Bytes().find("\r\n") == std::string::npos, "LF file uses LF for new entries");

	// Very long lines (> 2000 chars) and Longest_Line().
	Check(Document::Longest_Line() == std::numeric_limits<std::size_t>::max(), "Longest_Line reflects unbounded INIClass reader");
	std::string const long_val(2500, 'Q');
	Document long_doc("[Long]\r\nList=" + long_val + "\r\n");
	Check(long_doc.Get("Long", "List") == long_val, "2500-char value reads whole");
	std::string const long_val2(3000, 'Z');
	long_doc.Set("Long", "List", long_val2);
	Check(long_doc.Get("Long", "List") == long_val2, "3000-char value writes and reads whole");

	// Embedded CR inside a line matches BufferedLineReader stripping CR.
	Document cr_doc("[S]\nk=a\rb\n");
	Check(cr_doc.Get("S", "k") == "ab", "embedded CR is stripped when reading");
}


void Includes_And_Digest_Placement()
{
	std::string const src =
		"[$Inherit]\r\n"
		"0=BASE.INI\r\n"
		"\r\n"
		"[$Include]\r\n"
		"0=EXTRA.INI\r\n"
		"\r\n"
		"[Basic]\r\n"
		"Name=Test\r\n"
		"\r\n"
		"[Digest]\r\n"
		"1=NhbK+lo9l+X8FYEk8IBhyM244bU=\r\n"
		"\r\n"
		"; trailing note after digest\r\n"
		"[AfterDigest]\r\n"
		"Keep=yes\r\n";

	Document doc(src);
	Check(doc.Has("$Inherit") && doc.Has("$Include") && doc.Has("Digest") && doc.Has("AfterDigest"),
		"directives, Digest, and sections after Digest are kept as raw text");
	Check(doc.Get("$Include", "0") == "EXTRA.INI", "include directive stays readable and unexpanded");

	// New section goes before [Digest] with one empty line before it, in CRLF.
	doc.Set("Triggers", "01000000", "GDI,<none>,Win,0,1,1,1,0");
	std::string const expected =
		"[$Inherit]\r\n"
		"0=BASE.INI\r\n"
		"\r\n"
		"[$Include]\r\n"
		"0=EXTRA.INI\r\n"
		"\r\n"
		"[Basic]\r\n"
		"Name=Test\r\n"
		"\r\n"
		"[Triggers]\r\n"
		"01000000=GDI,<none>,Win,0,1,1,1,0\r\n"
		"\r\n"
		"[Digest]\r\n"
		"1=NhbK+lo9l+X8FYEk8IBhyM244bU=\r\n"
		"\r\n"
		"; trailing note after digest\r\n"
		"[AfterDigest]\r\n"
		"Keep=yes\r\n";
	Check(doc.Bytes() == expected, "new section inserts before [Digest] with one empty line in file EOL");
	Check(doc.Remove_Section("Triggers") && doc.Bytes() == src, "removing the new section restores bytes verbatim");

	// Without [Digest], new section goes to the end with one empty line, using LF if the file uses LF.
	Document lf("[Basic]\nName=LF\n");
	lf.Set("Triggers", "T1", "v1");
	Check(lf.Bytes() == "[Basic]\nName=LF\n\n[Triggers]\nT1=v1\n", "without [Digest], new section appends at end in LF");
	Check(lf.Remove_Section("Triggers") && lf.Bytes() == "[Basic]\nName=LF\n", "removing trailing section drops separator blank line");

	// Empty document gets a new section without a leading blank line (default CRLF).
	Document blank;
	blank.Set("Basic", "Name", "New");
	Check(blank.Bytes() == "[Basic]\r\nName=New\r\n", "empty document starts cleanly with CRLF");
}


void Rename_And_Reorder()
{
	std::string const src =
		"[S]\r\n"
		"  A = 1 ; first\r\n"
		"X=99\r\n"
		"B=2 ; second\r\n"
		"Y=88\r\n"
		"C=3\r\n";

	Document doc(src);
	Check(!doc.Rename("S", "Missing", "Z"), "Rename returns false for missing key");
	Check(!doc.Rename("S", "A", "bad=key"), "Rename rejects invalid target key");
	Check(doc.Rename("S", "A", "A1"), "Rename succeeds");
	Check(doc.Bytes().find("  A1 = 1 ; first\r\n") != std::string::npos, "Rename preserves indentation, spacing, value, and comment");
	Check(doc.Rename("S", "A1", "A") && doc.Bytes() == src, "renaming back restores exact bytes");

	// Rename onto an existing later key overwrites it while keeping the source key's place and value.
	Document collide(src);
	Check(collide.Rename("S", "A", "C"), "Rename onto existing later key succeeds");
	std::vector<Entry> const after_collide{{"C", "1"}, {"X", "99"}, {"B", "2"}, {"Y", "88"}};
	Check(collide.Entries("S") == after_collide, "Rename onto existing later key keeps source place and value");

	// Rename onto an existing earlier key removes the earlier key and keeps source place and value.
	Document collide_early(src);
	Check(collide_early.Rename("S", "C", "A"), "Rename onto existing earlier key succeeds");
	std::vector<Entry> const after_early{{"X", "99"}, {"B", "2"}, {"Y", "88"}, {"A", "3"}};
	Check(collide_early.Entries("S") == after_early, "Rename onto existing earlier key keeps source place and value");

	// Aliasing view into Bytes() stays safe on Set and Rename.
	Document alias("[S]\r\nA=hello\r\nB=world\r\n");
	std::size_t const wpos = alias.Bytes().find("world");
	alias.Set("S", "A", std::string_view(alias.Bytes()).substr(wpos, 5));
	Check(alias.Get("S", "A") == "world", "Set handles string_view aliasing Bytes()");

	// Reorder places given keys in order where the earliest of them stood, keeping untouched lines and comments.
	Document re(src);
	re.Reorder("S", {"C", "Missing", "A", "C"});
	std::string const expected =
		"[S]\r\n"
		"C=3\r\n"
		"  A = 1 ; first\r\n"
		"X=99\r\n"
		"B=2 ; second\r\n"
		"Y=88\r\n";
	Check(re.Bytes() == expected, "Reorder moves given keys in order to where the first stood");

	// Reorder across repeated sections and repeated keys yields the requested engine order.
	Document re_rep("[S]\nA=1\nX=0\nB=2\n\n[Other]\nK=1\n\n[S]\nA=3\nC=4\n");
	re_rep.Reorder("S", {"A", "B"});
	std::vector<Entry> const re_rep_exp{{"X", "0"}, {"A", "3"}, {"B", "2"}, {"C", "4"}};
	Check(re_rep.Entries("S") == re_rep_exp && re_rep.Get("Other", "K") == "1",
		"Reorder across repeated section/key puts winning values in order at earliest effective spot");

	// Reorder of already-ordered contiguous keys is a no-op; missing final EOL stays valid.
	Document no_eol("[S]\nA=1\nB=2");
	no_eol.Reorder("S", {"A", "B"});
	Check(no_eol.Bytes() == "[S]\nA=1\nB=2", "Reorder is a no-op when already in place");
	no_eol.Reorder("S", {"B", "A"});
	Check(no_eol.Entries("S") == (std::vector<Entry>{{"B", "2"}, {"A", "1"}}), "Reorder handles missing final EOL cleanly");

	// Remove_Section preserves comments before the next section and handles adjacent repeated blocks.
	Document rem_comment("[Top]\nT=1\n\n[Drop]\nD=1\n\n; about Keep\n[Keep]\nK=2\n");
	Check(rem_comment.Remove_Section("Drop"), "Remove_Section removes section before commented next section");
	Check(rem_comment.Bytes() == "[Top]\nT=1\n\n; about Keep\n[Keep]\nK=2\n", "comment above next section survives Remove_Section");

	Document rem_adj("[Top]\nT=1\n\n[Dup]\nA=1\n\n[Dup]\nB=2\n");
	Check(rem_adj.Remove_Section("Dup") && rem_adj.Bytes() == "[Top]\nT=1\n", "adjacent repeated trailing blocks remove cleanly");
}


void Performance_30k()
{
	std::string big;
	big.reserve(1600000);
	big += "[Basic]\r\nName=Huge\r\nPlayer=GDI\r\n\r\n[IsoMapPack5]\r\n";
	for (int i = 1; i <= 30000; ++i) {
		big += std::to_string(i);
		big += "=AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\r\n";
	}
	big += "\r\n[Digest]\r\n1=NhbK+lo9l+X8FYEk8IBhyM244bU=\r\n";

	auto const t0 = std::chrono::steady_clock::now();
	Document doc(big);
	auto const t1 = std::chrono::steady_clock::now();

	int hits = 0;
	for (int i = 0; i < 1000; ++i) {
		auto v = doc.Get("IsoMapPack5", std::to_string((i * 29) % 30000 + 1));
		if (v.has_value() && v->size() == 40) ++hits;
	}
	auto const t2 = std::chrono::steady_clock::now();

	for (int i = 0; i < 100; ++i) {
		doc.Set("Basic", "Name", (i % 2 == 0) ? "HugeEdited" : "Huge");
	}
	auto const t3 = std::chrono::steady_clock::now();

	double const load_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
	double const get_ms = std::chrono::duration<double, std::milli>(t2 - t1).count();
	double const set_ms = std::chrono::duration<double, std::milli>(t3 - t2).count();
	std::printf("30k-line map: load %.2f ms, 1000 Get %.2f ms, 100 Set %.2f ms\n", load_ms, get_ms, set_ms);

	Check(hits == 1000, "1000 lookups on 30k-line map all hit");
	Check(doc.Bytes() == big, "100 alternating Sets leave 30k-line map byte-identical");
	Check(load_ms < 500.0 && get_ms < 50.0 && set_ms < 500.0, "30k-line map stays fast");
}


void Corpus()
{
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable: 4996)
#endif
	char const * env = std::getenv("MAP_CORPUS");
#ifdef _MSC_VER
#pragma warning(pop)
#endif
	if (env == nullptr || env[0] == '\0') {
		std::printf("Corpus skipped: MAP_CORPUS is not set.\n");
		return;
	}
	std::filesystem::path const root(env);
	std::error_code ec;
	if (!std::filesystem::exists(root, ec) || !std::filesystem::is_directory(root, ec)) {
		std::printf("Corpus skipped: folder not found (%s).\n", env);
		return;
	}

	std::vector<std::filesystem::path> maps;
	for (auto const & entry : std::filesystem::recursive_directory_iterator(root, ec)) {
		if (entry.is_regular_file(ec) && Ends_With_Map(entry.path())) maps.push_back(entry.path());
	}
	std::sort(maps.begin(), maps.end());
	if (maps.empty()) {
		std::printf("Corpus skipped: no .map files in %s.\n", env);
		return;
	}

	char const * const logic_sections[] = {
		"Triggers", "Events", "Actions", "Tags", "TeamTypes", "TaskForces", "ScriptTypes", "VariableNames"
	};

	int maps_checked = 0;
	int logic_ops = 0;
	for (std::filesystem::path const & path : maps) {
		std::string const orig = Read_File(path);
		if (orig.empty()) {
			Check(false, "corpus map readable and non-empty");
			continue;
		}
		++maps_checked;

		Document doc(orig);
		if (doc.Bytes() != orig) {
			std::printf("FAILED: byte-for-byte load mismatch in %s\n", path.string().c_str());
			++Failures;
			continue;
		}
		++Passed;

		// Change one value and change it back -> exact same bytes.
		std::vector<std::string> const orig_sections = doc.Sections();
		bool did_roundtrip = false;
		for (std::string const & sec : orig_sections) {
			if (sec == "Digest") continue;
			std::vector<Entry> const entries = doc.Entries(sec);
			if (entries.empty()) continue;
			std::string const & k = entries.front().Key;
			std::string const & v = entries.front().Value;
			std::string const alt = (v == "MapTextProbe") ? "MapTextProbe2" : "MapTextProbe";
			doc.Set(sec, k, alt);
			bool ok = doc.Get(sec, k) == alt;
			doc.Set(sec, k, v);
			ok = ok && (doc.Bytes() == orig);
			if (!ok) {
				std::printf("FAILED: value round-trip mismatch in %s [%s] %s\n", path.string().c_str(), sec.c_str(), k.c_str());
				++Failures;
			} else {
				++Passed;
			}
			did_roundtrip = true;
			break;
		}
		Check(did_roundtrip, "corpus map had at least one editable value");

		// Snapshot every section's entries once for cross-section isolation checks.
		std::vector<std::vector<Entry>> orig_entries;
		orig_entries.reserve(orig_sections.size());
		for (std::string const & sec : orig_sections) orig_entries.push_back(doc.Entries(sec));

		auto others_intact = [&](Document const & work, std::string_view edited) {
			for (std::size_t i = 0; i < orig_sections.size(); ++i) {
				if (orig_sections[i] == edited) continue;
				if (!work.Has(orig_sections[i])) return false;
				if (work.Entries(orig_sections[i]) != orig_entries[i]) return false;
			}
			return true;
		};

		// Change, add, and remove one entry in each logic section; all other sections stay untouched.
		for (char const * sec : logic_sections) {
			Document work(orig);
			bool const had_section = work.Has(sec);
			std::vector<Entry> const before = work.Entries(sec);

			bool ok = true;
			if (!before.empty()) {
				std::string const & k = before.front().Key;
				std::string const & v = before.front().Value;
				std::string const alt = (v == "MapTextEdit") ? "MapTextEdit2" : "MapTextEdit";
				work.Set(sec, k, alt);
				ok = ok && (work.Get(sec, k) == alt) && others_intact(work, sec);
				work.Set(sec, k, v);
				ok = ok && (work.Get(sec, k) == v) && (work.Bytes() == orig);
			}

			std::string probe = "MTPROBE0";
			for (int n = 1; work.Get(sec, probe).has_value(); ++n) probe = "MTPROBE" + std::to_string(n);

			work.Set(sec, probe, "1,2,3");
			ok = ok && (work.Get(sec, probe) == "1,2,3") && others_intact(work, sec);
			if (!had_section && doc.Has("Digest")) {
				std::vector<std::string> const secs = work.Sections();
				auto const it_sec = std::find(secs.begin(), secs.end(), sec);
				auto const it_dig = std::find(secs.begin(), secs.end(), "Digest");
				ok = ok && it_sec != secs.end() && it_dig != secs.end() && it_sec < it_dig;
			}

			work.Set(sec, probe, "4,5,6");
			ok = ok && (work.Get(sec, probe) == "4,5,6") && others_intact(work, sec);

			ok = ok && work.Remove(sec, probe) && !work.Get(sec, probe).has_value() && others_intact(work, sec);
			if (had_section) {
				ok = ok && (work.Bytes() == orig);
			} else {
				ok = ok && work.Remove_Section(sec) && (work.Bytes() == orig);
			}

			if (!ok) {
				std::printf("FAILED: logic section [%s] edit in %s\n", sec, path.string().c_str());
				++Failures;
			} else {
				++Passed;
				++logic_ops;
			}
		}
	}

	std::printf("Corpus: %d maps checked, %d logic-section round-trips passed.\n", maps_checked, logic_ops);
}

}


int main()
{
	Case_Sensitivity_And_Blanks();
	Comments_No_Equals_Empty_And_Special_Values();
	Repeated_Keys_And_Sections();
	Pre_Section_Missing_Eol_Tabs_High_Bytes_And_Long_Lines();
	Includes_And_Digest_Placement();
	Rename_And_Reorder();
	Performance_30k();
	Corpus();
	std::printf("MapText: %d checks passed, %d failed.\n", Passed, Failures);
	return Failures == 0 ? 0 : 1;
}
