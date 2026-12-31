// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "formtext.h"

#include <climits>
#include <cstdio>
#include <string>

namespace {

int Failures = 0;

void Check(bool ok, char const * name)
{
	if (!ok) {
		std::printf("FormText failed: %s\n", name);
		++Failures;
	}
}


void Basic_Editing()
{
	FormTextClass t;
	t.Configure_Text(64, ",;");
	Check(t.Text().empty() && t.Caret_Pos() == 0 && !t.Has_Selection(), "starts empty");

	Check(t.Push_Utf16('a') && t.Push_Utf16('b') && t.Push_Utf16('c'), "inserts ASCII");
	Check(t.Text() == "abc" && t.Caret_Pos() == 3, "caret advances");

	t.Move_Left();
	Check(t.Caret_Pos() == 2, "left moves one char");
	Check(t.Push_Utf16('X') && t.Text() == "abXc" && t.Caret_Pos() == 3, "inserts at caret");

	t.Move_Home();
	Check(t.Caret_Pos() == 0, "home jumps to start");
	Check(t.Delete() && t.Text() == "bXc" && t.Caret_Pos() == 0, "delete removes forward");
	Check(!t.Backspace(), "backspace at start does nothing");

	t.Move_End();
	Check(t.Caret_Pos() == 3, "end jumps to end");
	Check(!t.Delete(), "delete at end does nothing");
	Check(t.Backspace() && t.Text() == "bX" && t.Caret_Pos() == 2, "backspace removes backward");
}


void Selection_And_Clipboard()
{
	FormTextClass t;
	t.Configure_Text(64, ",;");
	t.Set("alpha beta gamma");

	t.Select_All();
	Check(t.Has_Selection() && t.Copy() == "alpha beta gamma", "select all and copy");

	t.Move_Left(false);
	Check(!t.Has_Selection() && t.Caret_Pos() == 0, "left collapses selection to start");

	t.Move_Right(true);
	t.Move_Right(true);
	t.Move_Right(true);
	t.Move_Right(true);
	t.Move_Right(true);
	Check(t.Selected_Text() == "alpha", "shift+right extends selection");

	t.Move_Right(false);
	Check(!t.Has_Selection() && t.Caret_Pos() == 5, "right collapses selection to end");

	t.Select_Word_At(7);
	Check(t.Selected_Text() == "beta", "double-click word selection");
	Check(t.Cut() == "beta" && t.Text() == "alpha  gamma" && t.Caret_Pos() == 6, "cut removes selection");
	Check(t.Cut().empty() && t.Copy().empty(), "cut/copy empty when nothing selected");

	Check(t.Paste("DELTA") && t.Text() == "alpha DELTA gamma", "paste inserts at caret");
	t.Select_All();
	Check(t.Paste("one") && t.Text() == "one" && !t.Has_Selection(), "paste replaces selection");

	t.Set("hello");
	t.Select_All();
	Check(t.Backspace() && t.Text().empty(), "backspace deletes selection");

	t.Set("world");
	t.Select_All();
	Check(t.Delete() && t.Text().empty(), "delete deletes selection");
}


void Word_Motion()
{
	FormTextClass t;
	t.Configure_Text(128, "");
	t.Set("GDI_01   bridge, north");
	t.Move_Home();

	t.Move_Word_Right();
	Check(t.Caret_Pos() == 9, "word right skips word with underscore and spaces");
	t.Move_Word_Right();
	Check(t.Caret_Pos() == 15, "word right stops at punctuation");
	t.Move_Word_Right();
	Check(t.Caret_Pos() == 17, "word right skips punctuation and space");
	t.Move_Word_Right();
	Check(t.Caret_Pos() == t.Text().size(), "word right reaches end");

	t.Move_Word_Left();
	Check(t.Caret_Pos() == 17, "word left to last word");
	t.Move_Word_Left();
	Check(t.Caret_Pos() == 15, "word left to punctuation");
	t.Move_Word_Left();
	Check(t.Caret_Pos() == 9, "word left to bridge");
	t.Move_Word_Left(true);
	Check(t.Selected_Text() == "GDI_01   ", "ctrl+shift+left selects previous word and spaces");

	t.Move_End();
	Check(t.Backspace(true) && t.Text() == "GDI_01   bridge, ", "ctrl+backspace deletes last word");
	t.Move_Home();
	Check(t.Delete(true) && t.Text() == "bridge, ", "ctrl+delete deletes first word and trailing space");

	// Non-ASCII UTF-8 words: Cyrillic "привет мир" (12 + 1 + 6 = 19 bytes).
	std::string const cyr = "\xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82 \xD0\xBC\xD0\xB8\xD1\x80";
	t.Set(cyr);
	t.Move_Word_Left();
	Check(t.Caret_Pos() == 13, "word left crosses whole Cyrillic word");
	t.Move_Word_Left();
	Check(t.Caret_Pos() == 0, "word left reaches start of Cyrillic text");
}


void Utf8_And_Byte_Limits()
{
	// 1-byte 'A', 2-byte 'é' (C3 A9), 3-byte '€' (E2 82 AC), 4-byte '😀' (F0 9F 98 80).
	std::string const sample = "A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80";
	Check(sample.size() == 10, "sample byte length");

	FormTextClass t;
	t.Configure_Text(10, ",;");
	t.Set(sample);
	Check(t.Text() == sample && t.Caret_Pos() == 10, "fits exact 10 bytes");

	t.Move_Left();
	Check(t.Caret_Pos() == 6, "left crosses 4-byte code point");
	t.Move_Left();
	Check(t.Caret_Pos() == 3, "left crosses 3-byte code point");
	t.Move_Left();
	Check(t.Caret_Pos() == 1, "left crosses 2-byte code point");
	t.Move_Left();
	Check(t.Caret_Pos() == 0, "left crosses 1-byte code point");

	t.Move_Right();
	Check(t.Caret_Pos() == 1, "right crosses 1-byte");
	t.Move_Right();
	Check(t.Caret_Pos() == 3, "right crosses 2-byte");
	t.Move_Right();
	Check(t.Caret_Pos() == 6, "right crosses 3-byte");
	t.Move_Right();
	Check(t.Caret_Pos() == 10, "right crosses 4-byte");

	Check(t.Backspace() && t.Text().size() == 6, "backspace removes whole 4-byte char");
	t.Move_Home();
	t.Move_Right();
	Check(t.Delete() && t.Text() == "A\xE2\x82\xAC", "delete removes whole 2-byte char");

	// Byte limit never splits a code point.
	t.Configure_Text(5, ",;");
	t.Set(sample);
	Check(t.Text() == "A\xC3\xA9" && t.Text().size() == 3, "Set truncates before 3-byte char that would exceed 5 bytes");

	// Pasting 4-byte emoji when 2 bytes remain must not insert partial bytes.
	Check(!t.Paste("\xF0\x9F\x98\x80") && t.Text() == "A\xC3\xA9", "paste refuses char that does not fit");
	Check(t.Paste("\xC3\xA9\xC3\xA9") && t.Text() == "A\xC3\xA9\xC3\xA9" && t.Text().size() == 5, "paste takes only whole chars that fit");

	// Replacing selection reclaims its bytes before checking the limit.
	t.Select_All();
	Check(t.Paste("\xF0\x9F\x98\x80!") && t.Text() == "\xF0\x9F\x98\x80!", "replacing selection uses freed byte room");

	// Zero byte limit refuses everything.
	t.Configure_Text(0, ",;");
	Check(t.Text().empty() && !t.Push_Utf16('x'), "zero byte limit allows nothing");
}


void Utf16_And_Surrogates()
{
	FormTextClass t;
	t.Configure_Text(12, ",;");

	// High + low surrogate for U+1F600 (😀 = F0 9F 98 80).
	Check(!t.Push_Utf16(0xD83D), "high surrogate waits for low");
	Check(t.Text().empty(), "nothing inserted before pair completes");
	Check(t.Push_Utf16(0xDE00), "low surrogate completes pair");
	Check(t.Text() == "\xF0\x9F\x98\x80", "surrogate pair encoded as 4-byte UTF-8");

	// Orphan low surrogate is ignored.
	Check(!t.Push_Utf16(0xDE00) && t.Text().size() == 4, "orphan low surrogate dropped");

	// Unpaired high surrogate followed by BMP drops high surrogate and inserts BMP.
	Check(!t.Push_Utf16(0xD83D), "first high surrogate buffered");
	Check(t.Push_Utf16(0x0041) && t.Text() == "\xF0\x9F\x98\x80" "A", "BMP clears stale high surrogate");

	// Two high surrogates then low uses the second high surrogate (U+1D11E = D834 DD1E = F0 9D 84 9E).
	Check(!t.Push_Utf16(0xD83D), "stale high");
	Check(!t.Push_Utf16(0xD834), "replacement high");
	Check(t.Push_Utf16(0xDD1E) && t.Text() == "\xF0\x9F\x98\x80" "A\xF0\x9D\x84\x9E", "second high surrogate pairs with low");

	// Only 3 bytes remain (9 of 12 used): next 4-byte surrogate pair must be rejected cleanly.
	Check(!t.Push_Utf16(0xD83D) && !t.Push_Utf16(0xDE00), "surrogate pair rejected when <4 bytes remain");
	Check(t.Text().size() == 9, "buffer untouched after rejected surrogate");

	// Navigation clears a pending high surrogate.
	t.Configure_Text(32, ",;");
	Check(!t.Push_Utf16(0xD83D), "high buffered before move");
	t.Move_Left();
	Check(!t.Push_Utf16(0xDE00) && t.Text().size() == 9, "move clears pending high surrogate");
}


void Forbidden_Characters()
{
	FormTextClass t;
	t.Configure_Text(64, ",;");

	Check(!t.Push_Utf16(','), "comma rejected");
	Check(!t.Push_Utf16(';'), "semicolon rejected");
	Check(!t.Push_Utf16('\n') && !t.Push_Utf16('\r') && !t.Push_Utf16('\t') && !t.Push_Utf16(0x00) && !t.Push_Utf16(0x7F),
		"control characters rejected");

	Check(t.Paste("Convoy, north;\r\n\tphase\x7F 1") && t.Text() == "Convoy northphase 1",
		"paste strips forbidden and control characters");

	// Pasting only forbidden characters over a selection does not destroy the selection.
	t.Select_All();
	Check(!t.Paste(",;\r\n") && t.Text() == "Convoy northphase 1" && t.Has_Selection(),
		"all-forbidden paste leaves selection intact");

	// Invalid raw UTF-8 bytes are dropped on paste.
	t.Clear();
	Check(t.Paste("ok\xFF\xFE!") && t.Text() == "ok!", "malformed UTF-8 bytes dropped on paste");

	// Non-ASCII forbidden character.
	t.Configure_Text(64, "\xC3\xA9");
	t.Clear();
	Check(!t.Push_Utf16(0x00E9) && t.Paste("caf\xC3\xA9") && t.Text() == "caf", "non-ASCII forbidden char stripped");
}


void Whole_Number_Mode()
{
	FormTextClass t;
	t.Configure_Number(-50, 200);

	// Lone minus allowed while typing.
	Check(t.Push_Utf16('-') && t.Text() == "-", "lone minus allowed while typing");
	int v = 999;
	Check(!t.Try_Int(v), "lone minus is not yet a valid int");
	Check(t.Accept_Int() == 0 && t.Text() == "0", "accepting lone minus clamps 0 into range");

	// Typing negative number.
	t.Clear();
	Check(t.Push_Utf16('-') && t.Push_Utf16('7') && t.Push_Utf16('5'), "types -75");
	Check(!t.Push_Utf16('-'), "second minus rejected");
	Check(!t.Push_Utf16('a') && !t.Push_Utf16(' ') && !t.Push_Utf16('.'), "non-digits rejected");
	t.Move_Home();
	Check(!t.Push_Utf16('1') && t.Text() == "-75", "cannot insert digit before minus");
	Check(t.Try_Int(v) && v == -50, "Try_Int clamps below minimum");
	Check(t.Accept_Int() == -50 && t.Text() == "-50", "Accept_Int clamps and updates text");

	// Above max and huge overflow.
	t.Clear();
	Check(t.Paste("9999999999999999999999999") && t.Try_Int(v) && v == 200, "positive overflow clamps to max");
	t.Clear();
	Check(t.Paste("-9999999999999999999999999") && t.Try_Int(v) && v == -50, "negative overflow clamps to min");

	// Positive-only range rejects minus.
	t.Configure_Number(10, 50);
	t.Clear();
	Check(!t.Push_Utf16('-') && t.Text().empty(), "minus rejected when min >= 0");
	Check(t.Accept_Int() == 10 && t.Text() == "10", "empty clamped to positive minimum");

	// Paste strips junk in number mode.
	t.Configure_Number(-1000, 1000);
	t.Clear();
	Check(t.Paste(" -12a-34 ") && t.Text() == "-1234", "paste keeps leading minus and digits");
	Check(t.Accept_Int() == -1000 && t.Text() == "-1000", "clamped pasted negative");

	// Full INT_MIN / INT_MAX bounds without overflow UB.
	t.Configure_Number(INT_MIN, INT_MAX);
	t.Set("-2147483648");
	Check(t.Try_Int(v) && v == INT_MIN, "INT_MIN parses cleanly");
	t.Set("2147483647");
	Check(t.Try_Int(v) && v == INT_MAX, "INT_MAX parses cleanly");
	t.Set("2147483648");
	Check(t.Try_Int(v) && v == INT_MAX, "INT_MAX+1 clamps to INT_MAX");
	t.Set("-2147483649");
	Check(t.Try_Int(v) && v == INT_MIN, "INT_MIN-1 clamps to INT_MIN");
}


void Filter_Matching()
{
	Check(Form_Filter_Match("Reinforce Bridge", "01000042", ""), "empty query matches");
	Check(Form_Filter_Match("Reinforce Bridge", "01000042", "   "), "whitespace query matches");
	Check(Form_Filter_Match("Reinforce Bridge", "01000042", "bridge 42"), "words across label and sub in any order");
	Check(Form_Filter_Match("Reinforce Bridge", "01000042", "0100 REINFORCE"), "case-insensitive across sub and label");
	Check(!Form_Filter_Match("Reinforce Bridge", "01000042", "bridge nod"), "missing word fails");

	// Non-ASCII case folding: Latin-1 É/é, Cyrillic П/п & Ё/ё, Greek Ω/ω.
	Check(Form_Filter_Match("Caf\xC3\xA9", "", "CAF\xC3\x89"), "Latin-1 case folding");
	Check(Form_Filter_Match("\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82 \xD0\x81\xD0\xBB\xD0\xBA\xD0\xB0", "",
		"\xD1\x91\xD0\xBB\xD0\xBA\xD0\xB0 \xD0\xBF\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82"), "Cyrillic case folding + word order");
	Check(Form_Filter_Match("\xCE\xA9mega", "", "\xCF\x89MEGA"), "Greek case folding");
}


void Modified_Tracking()
{
	// Overlong text truncated on Set() starts clean and stays clean across non-mutating actions.
	FormTextClass t;
	t.Configure_Text(5, ",;");
	t.Set("abcdefghij");
	Check(t.Text() == "abcde" && !t.Modified(), "Set on overlong text starts unmodified");

	t.Select_All();
	Check(t.Copy() == "abcde" && !t.Modified(), "select all and copy stay unmodified");
	t.Move_Home();
	Check(!t.Backspace() && !t.Modified(), "backspace at start stays unmodified");
	t.Move_End();
	Check(!t.Delete() && !t.Modified(), "delete at end stays unmodified");
	Check(!t.Push_Utf16('x') && !t.Modified(), "char rejected by byte cap stays unmodified");
	Check(!t.Push_Utf16(',') && !t.Modified(), "forbidden char stays unmodified");
	Check(!t.Push_Utf16(0xD83D) && !t.Modified(), "lone high surrogate stays unmodified");
	t.Select_Word_At(2);
	t.Set_Caret(1, true);
	Check(!t.Modified(), "caret and selection moves stay unmodified");

	Check(t.Backspace() && t.Modified(), "deleting selection marks modified");
	t.Set("abc");
	Check(!t.Modified(), "Set clears modified");
	Check(t.Push_Utf16('d') && t.Modified(), "inserting char marks modified");
	t.Clear();
	Check(!t.Modified(), "Clear resets modified");

	// Cut / Paste / Delete mark modified only when they change text.
	t.Configure_Text(16, ",;");
	t.Set("hello");
	Check(t.Cut().empty() && !t.Modified(), "Cut without selection stays unmodified");
	t.Select_All();
	Check(t.Cut() == "hello" && t.Modified(), "Cut with selection marks modified");
	t.Set("hello");
	Check(!t.Paste(",;\r\n") && !t.Modified(), "all-forbidden Paste stays unmodified");
	Check(t.Paste("!") && t.Modified(), "valid Paste marks modified");
	t.Set("hello");
	t.Move_Home();
	Check(t.Delete() && t.Modified(), "Delete marks modified");

	// Out-of-range number starts clean and stays clean unless edited.
	FormTextClass n;
	n.Configure_Number(0, 32767);
	n.Set_Int(50000);
	Check(n.Text() == "50000" && !n.Modified(), "out-of-range Set_Int starts unmodified");
	Check(!n.Push_Utf16('a') && !n.Push_Utf16('-') && !n.Modified(), "rejected number input stays unmodified");
	n.Select_All();
	Check(n.Copy() == "50000" && !n.Modified(), "copying out-of-range number stays unmodified");
	Check(n.Push_Utf16('7') && n.Modified() && n.Text() == "7", "typing digit marks number modified");
	Check(n.Accept_Int() == 7 && !n.Modified(), "Accept_Int resets modified");
}


void Input_Queue_Ordering()
{
	FormInputQueueClass q;
	Check(q.Empty() && q.Count() == 0, "queue starts empty");

	// Control characters are dropped; space and Unicode pass.
	Check(!q.Push_Char(0x00) && !q.Push_Char('\b') && !q.Push_Char('\t') && !q.Push_Char('\r') && !q.Push_Char(0x7F),
		"control chars rejected");
	Check(q.Empty(), "rejected control chars do not enqueue");

	// Exact FIFO order across clicks, keys and chars in one pump.
	Check(q.Push_Mouse(0x01, 120, 340), "push mouse down");
	Check(q.Push_Key('X'), "push key X");
	Check(q.Push_Char(L'x'), "push char x");
	Check(q.Push_Key(0x08), "push key Backspace");
	Check(q.Push_Key(0x09), "push key Tab");
	Check(q.Push_Char(0x00FC), "push char u-umlaut");
	Check(q.Count() == 6, "six queued events");

	FormInputEvent ev;
	Check(q.Peek(ev) && ev.Kind == FormInputEvent::KEY && ev.Code == 0x01 && ev.HasPos && ev.X == 120 && ev.Y == 340,
		"peek returns mouse event with coordinates");
	Check(q.Pop(ev) && ev.Kind == FormInputEvent::KEY && ev.Code == 0x01 && ev.HasPos && ev.X == 120 && ev.Y == 340,
		"pop 1: mouse down");
	Check(q.Pop(ev) && ev.Kind == FormInputEvent::KEY && ev.Code == 'X' && !ev.HasPos, "pop 2: key X");
	Check(q.Pop(ev) && ev.Kind == FormInputEvent::CHAR && ev.Code == L'x', "pop 3: char x");
	Check(q.Pop(ev) && ev.Kind == FormInputEvent::KEY && ev.Code == 0x08, "pop 4: key Backspace");
	Check(q.Pop(ev) && ev.Kind == FormInputEvent::KEY && ev.Code == 0x09, "pop 5: key Tab");
	Check(q.Pop(ev) && ev.Kind == FormInputEvent::CHAR && ev.Code == 0x00FC, "pop 6: char u-umlaut");
	Check(!q.Pop(ev) && q.Empty(), "queue empty after pops");

	// Wrap-around and full-capacity behavior.
	size_t const max_items = FormInputQueueClass::CAPACITY - 1u;
	for (size_t i = 0; i < 100; ++i) {
		Check(q.Push_Char(static_cast<char16_t>('a' + (i % 26))), "prime push");
		Check(q.Pop(ev), "prime pop");
	}
	for (size_t i = 0; i < max_items; ++i) {
		Check(q.Push_Key(static_cast<uint16_t>(i & 0xFFu)), "fill wrapped ring");
	}
	Check(!q.Push_Key(99), "full queue refuses extra event");
	Check(q.Count() == max_items, "count matches max capacity");
	for (size_t i = 0; i < max_items; ++i) {
		Check(q.Pop(ev) && ev.Kind == FormInputEvent::KEY && ev.Code == static_cast<uint16_t>(i & 0xFFu),
			"wrapped ring preserves FIFO order");
	}
	Check(q.Empty(), "wrapped ring empties cleanly");

	// Simulated single-pump dispatch: (a) 'x' then Backspace; (b) '1' then Tab then '2'; (c) click then 'q'; (d) dropped inactive char.
	FormTextClass field_a, field_b;
	field_a.Configure_Text(32, "");
	field_b.Configure_Text(32, "");
	field_a.Set("abc");
	int active = 0; // -1 none, 0 field_a, 1 field_b
	auto run_pump = [&]() {
		FormInputEvent e;
		while (q.Pop(e)) {
			if (e.Kind == FormInputEvent::CHAR) {
				if (active == 0) field_a.Push_Utf16(static_cast<char16_t>(e.Code));
				else if (active == 1) field_b.Push_Utf16(static_cast<char16_t>(e.Code));
			} else if (e.Code == 0x08) {
				if (active == 0) field_a.Backspace();
				else if (active == 1) field_b.Backspace();
			} else if (e.Code == 0x09) {
				active = (active == 0) ? 1 : 0;
			} else if (e.Code == 0x01) {
				active = 1;
			}
		}
	};

	// (a) 'x' then Backspace leaves "abc", not "abx".
	q.Push_Char('x');
	q.Push_Key(0x08);
	run_pump();
	Check(field_a.Text() == "abc", "char before backspace applies before backspace");

	// (b) '1' then Tab then '2' sends '1' to A and '2' to B.
	q.Push_Char('1');
	q.Push_Key(0x09);
	q.Push_Char('2');
	run_pump();
	Check(field_a.Text() == "abc1" && field_b.Text() == "2", "char after Tab belongs to next field");

	// (c) & (d) inactive char dropped at dispatch; click activates B and following char lands in B.
	active = -1;
	field_b.Clear();
	q.Push_Char('z');
	q.Push_Mouse(0x01, 10, 10);
	q.Push_Char('q');
	run_pump();
	Check(field_b.Text() == "q", "char before click dropped, char after click belongs to opened field");
}


void Tab_Focus_Stepping()
{
	FormControlSlot const five[] = {
		{10, 0, true},
		{20, 0, true},
		{30, 0, false},
		{40, 0, true},
		{50, 0, true}
	};
	Check(Form_Next_Focus(five, 5, 10, 0, 0, false) == 1, "tab forward to next enabled");
	Check(Form_Next_Focus(five, 5, 20, 0, 1, false) == 3, "tab forward skips disabled");
	Check(Form_Next_Focus(five, 5, 50, 0, 4, false) == 0, "tab forward wraps");
	Check(Form_Next_Focus(five, 5, 10, 0, 0, true) == 4, "shift+tab wraps backward");
	Check(Form_Next_Focus(five, 5, 40, 0, 3, true) == 1, "shift+tab skips disabled");

	// Fewer controls after edit: anchor still exists at end -> wraps cleanly to first enabled.
	FormControlSlot const shrunk_keep[] = {
		{10, 0, true},
		{20, 0, true}
	};
	Check(Form_Next_Focus(shrunk_keep, 2, 20, 0, 1, false) == 0, "tab wraps when trailing controls vanish");

	// Anchor itself disappeared at index 2 -> forward lands on new index 2 (old 3), reverse lands on index 1.
	FormControlSlot const removed_mid[] = {
		{10, 0, true},
		{20, 0, true},
		{40, 0, true},
		{50, 0, true}
	};
	Check(Form_Next_Focus(removed_mid, 4, 30, 0, 2, false) == 2, "removed mid anchor steps forward to next existing");
	Check(Form_Next_Focus(removed_mid, 4, 30, 0, 2, true) == 1, "removed mid anchor steps backward to previous existing");

	// Anchor was at index 4, page now has only 2 controls -> forward wraps to 0, reverse lands on last (1).
	Check(Form_Next_Focus(shrunk_keep, 2, 50, 0, 4, false) == 0, "removed tail anchor wraps forward to 0");
	Check(Form_Next_Focus(shrunk_keep, 2, 50, 0, 4, true) == 1, "removed tail anchor steps backward to last remaining");

	// Anchor at index 0 disappeared -> forward lands on new 0, reverse wraps to last.
	Check(Form_Next_Focus(removed_mid, 4, 5, 0, 0, false) == 0, "removed head anchor steps forward to 0");
	Check(Form_Next_Focus(removed_mid, 4, 5, 0, 0, true) == 3, "removed head anchor wraps backward to last");

	// Fallback position disabled -> skips to next enabled.
	FormControlSlot const removed_disabled[] = {
		{10, 0, true},
		{20, 0, false},
		{40, 0, false},
		{50, 0, true}
	};
	Check(Form_Next_Focus(removed_disabled, 4, 30, 0, 2, false) == 3, "fallback skips disabled forward");
	Check(Form_Next_Focus(removed_disabled, 4, 30, 0, 2, true) == 0, "fallback skips disabled backward");

	// No enabled controls or empty list.
	FormControlSlot const none_enabled[] = {{1, 0, false}, {2, 0, false}};
	Check(Form_Next_Focus(none_enabled, 2, 1, 0, 0, false) == -1, "all disabled returns -1");
	Check(Form_Next_Focus(nullptr, 0, 1, 0, 0, false) == -1, "empty returns -1");
}


void Picker_Width_Sampling()
{
	Check(Form_Sample_Widest(nullptr, 0).empty(), "empty sample");

	// 5,000 entries -> capped to 32, widest entry at the very end comes first.
	std::vector<std::string> labels(5000, "Short");
	labels[4999] = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
	labels[1234] = "Medium length trigger label";
	std::vector<FormWidthHint> hints;
	hints.reserve(labels.size());
	for (size_t i = 0; i < labels.size(); ++i) {
		hints.push_back({labels[i], i == 4999 ? "01000099" : "", i == 4999});
	}
	std::vector<int> const sampled = Form_Sample_Widest(hints.data(), hints.size());
	Check(sampled.size() == 32, "5000 entries capped to 32 samples");
	Check(sampled[0] == 4999 && sampled[1] == 1234, "widest entries ranked first");

	// Wide characters outrank narrow characters of equal length; UTF-8 multibyte counts codepoints, not bytes.
	FormWidthHint const proportional[] = {
		{"iiiiiiiiii", "", false},
		{"WWWWWWWWWW", "", false},
		{"\xD0\xB0\xD0\xB1\xD0\xB2\xD0\xB3", "", false}, // 4 Cyrillic chars (8 bytes -> 8 units < 10 narrow i)
		{"abcdefghij", "SUB123", true}
	};
	std::vector<int> const prop = Form_Sample_Widest(proportional, 4);
	Check(prop.size() == 4, "small picker returns all entries");
	Check(prop[0] == 3, "label + sub + swatch ranks widest");
	Check(prop[1] == 1, "wide W string outranks narrow i and 4-char Cyrillic");
	Check(prop[2] == 0 && prop[3] == 2, "4-char Cyrillic (8 bytes) ranks by codepoints, below 10 narrow i");
}

} // namespace


int main()
{
	Basic_Editing();
	Selection_And_Clipboard();
	Word_Motion();
	Utf8_And_Byte_Limits();
	Utf16_And_Surrogates();
	Forbidden_Characters();
	Whole_Number_Mode();
	Filter_Matching();
	Modified_Tracking();
	Input_Queue_Ordering();
	Tab_Focus_Stepping();
	Picker_Width_Sampling();
	if (Failures == 0) std::printf("FormText: all checks passed\n");
	return Failures > 0 ? 1 : 0;
}
