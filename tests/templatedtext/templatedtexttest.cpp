/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "templatedtext.h"

#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	int global_calls = 0;
	int local_calls = 0;
	int g_score = 42;
	int l_wave = 3;

	auto resolve_g = [&](std::string_view name) -> std::optional<int> {
		global_calls++;
		if (name == "score") {
			return(g_score);
		}
		if (name == "neg") {
			return(-7);
		}
		return(std::nullopt);
	};

	auto resolve_l = [&](std::string_view name) -> std::optional<int> {
		local_calls++;
		if (name == "wave") {
			return(l_wave);
		}
		return(std::nullopt);
	};

	// Plain text, global/local substitution, negative values, and repeated tokens.
	Check(TemplatedText::Substitute("No placeholders", resolve_g, resolve_l) == "No placeholders", "plain text stays unchanged");
	Check(TemplatedText::Substitute("Score={{g_score}}, Wave={{l_wave}}, Neg={{g_neg}}", resolve_g, resolve_l) == "Score=42, Wave=3, Neg=-7", "substitutes global, local, and negative values");
	Check(TemplatedText::Substitute("{{g_score}}/{{g_score}}", resolve_g, resolve_l) == "42/42", "repeated placeholders resolve each occurrence");

	// Unknown names, missing prefix, empty placeholder.
	Check(TemplatedText::Substitute("A{{g_missing}}B{{l_missing}}C{{other}}D{{}}E{{g_}}F{{l_}}G", resolve_g, resolve_l) == "ABCDEFG", "unknown and malformed-prefix placeholders resolve to empty");

	// Unclosed, nested, and single-brace text stay literal without infinite loops.
	Check(TemplatedText::Substitute("Open {{g_score", resolve_g, resolve_l) == "Open {{g_score", "unclosed placeholder stays literal");
	Check(TemplatedText::Substitute("Single {brace} text", resolve_g, resolve_l) == "Single {brace} text", "single braces stay literal");
	Check(TemplatedText::Substitute("Nest {{a{{g_score}}b", resolve_g, resolve_l) == "Nest {{a42b", "nested open brace recovers inner placeholder");
	Check(TemplatedText::Substitute("Lone {{x} tail {{l_wave}}", resolve_g, resolve_l) == "Lone {{x} tail 3", "single closing brace recovers later placeholder");
	Check(TemplatedText::Substitute("", resolve_g, resolve_l).empty(), "empty input yields empty output");

	// UTF-8 truncation respects codepoint boundaries.
	Check(TemplatedText::Truncate_UTF8("hello", 5) == "hello", "exact-length ASCII is untouched");
	Check(TemplatedText::Truncate_UTF8("hello world", 5) == "hello", "ASCII truncates to max_bytes");
	// "a" (1 byte) + U+00E9 (2 bytes: C3 A9) + "b" (1 byte)
	std::string const utf8_2 = std::string("a\xC3\xA9" "b");
	Check(TemplatedText::Truncate_UTF8(utf8_2, 2) == "a", "truncation avoids splitting 2-byte UTF-8 sequence");
	Check(TemplatedText::Truncate_UTF8(utf8_2, 3) == "a\xC3\xA9", "truncation keeps complete 2-byte UTF-8 sequence");
	// U+2603 snowman (3 bytes: E2 98 83)
	std::string const utf8_3 = "\xE2\x98\x83!";
	Check(TemplatedText::Truncate_UTF8(utf8_3, 1).empty(), "truncation before 3-byte codepoint drops whole sequence");
	Check(TemplatedText::Truncate_UTF8(utf8_3, 2).empty(), "truncation inside 3-byte codepoint drops whole sequence");
	Check(TemplatedText::Truncate_UTF8(utf8_3, 3) == "\xE2\x98\x83", "truncation keeps complete 3-byte codepoint");
	// U+1F600 (4 bytes: F0 9F 98 80)
	std::string const utf8_4 = "x\xF0\x9F\x98\x80y";
	Check(TemplatedText::Truncate_UTF8(utf8_4, 4) == "x", "truncation inside 4-byte codepoint drops whole sequence");
	Check(TemplatedText::Truncate_UTF8(utf8_4, 5) == "x\xF0\x9F\x98\x80", "truncation keeps complete 4-byte codepoint");

	// Long expansion clamps to MAX_DISPLAY_BYTES.
	std::string const long_input(TemplatedText::MAX_DISPLAY_BYTES + 40, 'Z');
	Check(TemplatedText::Truncate_UTF8(long_input).size() == TemplatedText::MAX_DISPLAY_BYTES, "default cap clamps to MAX_DISPLAY_BYTES");

	// BannerState caching, dirty invalidation, disable, and clear lifecycle.
	TemplatedText::BannerState banner;
	Check(!banner.Is_Active() && !banner.Is_Dirty(), "fresh banner is inactive and clean");
	Check(banner.Rendered_Text(resolve_g, resolve_l).empty(), "inactive banner renders empty");
	banner.Mark_Dirty();
	Check(!banner.Is_Dirty(), "marking inactive banner dirty is ignored");

	global_calls = 0;
	local_calls = 0;
	banner.Enable("S={{g_score}} W={{l_wave}}", 5);
	Check(banner.Is_Active() && banner.Is_Dirty() && banner.Color() == 5, "enable sets active, dirty, and color");
	Check(banner.Rendered_Text(resolve_g, resolve_l) == "S=42 W=3", "initial render substitutes variables");
	Check(!banner.Is_Dirty(), "render clears dirty flag");
	int const calls_after_first = global_calls + local_calls;
	g_score = 99;
	Check(banner.Rendered_Text(resolve_g, resolve_l) == "S=42 W=3", "clean banner returns cached text");
	Check(global_calls + local_calls == calls_after_first, "clean banner skips resolvers");

	banner.Mark_Dirty();
	Check(banner.Is_Dirty(), "dirty mark triggers recompute");
	Check(banner.Rendered_Text(resolve_g, resolve_l) == "S=99 W=3", "dirty banner refreshes substituted value");
	Check(!banner.Is_Dirty(), "refresh clears dirty flag");

	banner.Disable();
	Check(!banner.Is_Active() && !banner.Is_Dirty(), "disable deactivates and clears dirty");
	Check(banner.Color() == 5, "disable preserves color until clear");
	Check(banner.Rendered_Text(resolve_g, resolve_l).empty(), "disabled banner renders empty");

	banner.Clear();
	Check(!banner.Is_Active() && !banner.Is_Dirty() && banner.Color() == 0, "clear resets all banner state");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
