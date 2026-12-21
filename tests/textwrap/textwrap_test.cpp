#include "textwrap.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

int failures = 0;

void Expect(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++failures;
	}
}

int MeasureByteFixed(unsigned char ch)
{
	if (ch < ' ') {
		return(0);
	}
	if (ch == ' ') {
		return(4);
	}
	// Multi-byte UTF-8 test bytes are each 4px so a 2-byte glyph is 8px, 3-byte is 12px, 4-byte is 16px.
	if (ch >= 0x80) {
		return(4);
	}
	return(8);
}

std::vector<std::string> SplitCR(char const * s)
{
	std::vector<std::string> parts;
	std::string cur;
	for (char const * p = s; *p != '\0'; ++p) {
		if (*p == '\r') {
			parts.push_back(cur);
			cur.clear();
		} else {
			cur.push_back(*p);
		}
	}
	parts.push_back(cur);
	return(parts);
}

int MeasureLine(std::string const & line)
{
	int w = 0;
	for (unsigned char ch : line) {
		w += MeasureByteFixed(ch);
	}
	return(w);
}

bool AllCodepointsValidOrSingle(std::string const & line)
{
	for (std::size_t i = 0; i < line.size();) {
		auto const b = static_cast<unsigned char>(line[i]);
		if (b >= 0x80 && b < 0xC0) {
			return(false); // Orphan continuation byte caused by splitting a code point.
		}
		std::size_t const len = TextWrap::Utf8_Codepoint_Length(line.c_str() + i);
		i += std::max<std::size_t>(1, len);
	}
	return(true);
}

}

int main()
{
	using namespace TextWrap;

	int w = -1, h = -1;

	// Null / empty
	Expect(Format_Window_String_Core(nullptr, 80, 12, MeasureByteFixed, w, h) == 0 && w == 0 && h == 0, "null string");
	char empty[] = "";
	Expect(Format_Window_String_Core(empty, 80, 12, MeasureByteFixed, w, h) == 0 && w == 0 && h == 0, "empty string");

	// Exact fit on single line
	char exact[] = "abcd"; // 32px
	Expect(Format_Window_String_Core(exact, 32, 14, MeasureByteFixed, w, h) == 1, "exact fit 1 line");
	Expect(w == 32 && h == 14, "exact fit dimensions");
	Expect(std::strcmp(exact, "abcd") == 0, "exact fit untouched");

	// #278 regression: overflow followed immediately by a space
	char overflow_space[] = "ab cd ef"; // ab=16, space=4 (20), cd=16 (36), space=4
	// With maxlinelen=32, 'd' overflows (36>32), followed by ' '. Line 1 must be "ab" (16px), not "ab cd" (36px).
	// Remaining "cd ef" is 36px (>32), so it wraps to "cd" (16px) and "ef" (16px).
	int lines = Format_Window_String_Core(overflow_space, 32, 12, MeasureByteFixed, w, h);
	auto parts = SplitCR(overflow_space);
	Expect(lines == 3, "overflow-followed-by-space wraps to 3 lines");
	Expect(parts.size() == 3 && parts[0] == "ab" && parts[1] == "cd" && parts[2] == "ef", "overflow-followed-by-space exact lines");
	Expect(MeasureLine(parts[0]) <= 32, "line 0 fits within maxlinelen");
	Expect(w == 16 && h == 36, "reported width/height exact");

	// Space right at overflow boundary breaks cleanly at that space
	char space_at_edge[] = "abc de"; // abc=24, space=4 (28 <= 26? no -> 24+4=28 > 26)
	lines = Format_Window_String_Core(space_at_edge, 26, 10, MeasureByteFixed, w, h);
	parts = SplitCR(space_at_edge);
	Expect(lines == 2 && parts[0] == "abc" && parts[1] == "de", "space at overflow breaks at space");
	Expect(w == 24 && h == 20, "space at overflow width/height");

	// Long word wider than maxlinelen keeps first glyph intact and wraps afterward
	char long_word[] = "ABCDEFG ok";
	lines = Format_Window_String_Core(long_word, 24, 15, MeasureByteFixed, w, h);
	parts = SplitCR(long_word);
	Expect(lines == 2 && parts[0] == "ABCDEFG" && parts[1] == "ok", "long word keeps first glyph");
	Expect(w == 56 && h == 30, "long word reports actual width and line_height * lines");

	// Single glyph wider than maxlinelen
	char wide_glyph[] = "X";
	lines = Format_Window_String_Core(wide_glyph, 4, 11, MeasureByteFixed, w, h);
	Expect(lines == 1 && std::strcmp(wide_glyph, "X") == 0 && w == 8 && h == 11, "single wide glyph preserved");

	// Zero and negative maxlinelen terminate safely and never lose characters
	char zero_w[] = "hi there";
	lines = Format_Window_String_Core(zero_w, 0, 13, MeasureByteFixed, w, h);
	parts = SplitCR(zero_w);
	Expect(lines == 2 && parts[0] == "hi" && parts[1] == "there" && w == 40 && h == 26, "zero maxlinelen safe");

	char neg_w[] = "a b";
	lines = Format_Window_String_Core(neg_w, -10, 9, MeasureByteFixed, w, h);
	parts = SplitCR(neg_w);
	Expect(lines == 2 && parts[0] == "a" && parts[1] == "b" && w == 8 && h == 18, "negative maxlinelen safe");

	// Explicit '@' breaks: leading, middle, repeated, trailing
	char ats[] = "@a@@b@";
	lines = Format_Window_String_Core(ats, 100, 10, MeasureByteFixed, w, h);
	Expect(lines == 4 && std::strcmp(ats, "\ra\r\rb\r") == 0, "explicit @ breaks preserved");
	Expect(w == 8 && h == 40, "explicit @ dimensions");

	// Existing '\r' breaks
	char crs[] = "ab\rcde";
	lines = Format_Window_String_Core(crs, 100, 10, MeasureByteFixed, w, h);
	Expect(lines == 2 && std::strcmp(crs, "ab\rcde") == 0 && w == 24 && h == 20, "existing CR preserved");

	// 2-byte, 3-byte, and 4-byte UTF-8 sequences never split
	char utf2[] = "a \xC3\xA9 b"; // 2-byte e-acute (8px)
	lines = Format_Window_String_Core(utf2, 16, 12, MeasureByteFixed, w, h);
	parts = SplitCR(utf2);
	Expect(lines == 3 && parts[0] == "a" && parts[1] == "\xC3\xA9" && parts[2] == "b", "2-byte UTF-8 wrapped intact");
	for (auto const & line : parts) {
		Expect(AllCodepointsValidOrSingle(line), "2-byte UTF-8 no split");
	}

	char utf3[] = "a \xE2\x9C\x93"; // 3-byte checkmark (12px)
	lines = Format_Window_String_Core(utf3, 18, 12, MeasureByteFixed, w, h);
	parts = SplitCR(utf3);
	Expect(lines == 2 && parts[0] == "a" && parts[1] == "\xE2\x9C\x93", "3-byte UTF-8 intact");
	for (auto const & line : parts) {
		Expect(AllCodepointsValidOrSingle(line), "3-byte UTF-8 no split");
	}

	char utf4[] = "a \xF0\x9F\x9A\x80"; // 4-byte rocket (16px)
	lines = Format_Window_String_Core(utf4, 20, 12, MeasureByteFixed, w, h);
	parts = SplitCR(utf4);
	Expect(lines == 2 && parts[0] == "a" && parts[1] == "\xF0\x9F\x9A\x80", "4-byte UTF-8 intact");
	for (auto const & line : parts) {
		Expect(AllCodepointsValidOrSingle(line), "4-byte UTF-8 no split");
	}

	// Truncated/invalid UTF-8 bytes terminate safely
	char bad_utf[] = "\xE2\x9C";
	Expect(Utf8_Codepoint_Length(bad_utf) == 1, "truncated 3-byte lead returns 1");
	lines = Format_Window_String_Core(bad_utf, 4, 12, MeasureByteFixed, w, h);
	Expect(lines == 1 && w == 8 && h == 12, "truncated UTF-8 terminates safely");

	char bad_lead[] = "\xFF";
	Expect(Utf8_Codepoint_Length(bad_lead) == 1, "invalid lead byte returns 1");

	// Line height uses requested height (never X spacing)
	char two_lines[] = "ab cd";
	lines = Format_Window_String_Core(two_lines, 20, 17, MeasureByteFixed, w, h);
	Expect(lines == 2 && h == 34, "height uses exact line_height * lines");

	return(failures == 0 ? 0 : 1);
}
