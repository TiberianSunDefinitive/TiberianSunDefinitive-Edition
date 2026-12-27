/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The length limits of a word that is read aloud.

#include "speechword.h"

#include <algorithm>
#include <cstdio>
#include <string>


static int Failures = 0;

static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAIL: %s\n", what);
		Failures++;
	}
}


int main(void)
{
	std::wstring const ordinary[] = {L"hello", L"gg!", L"1000000", L"3,5", L"Stra\x00DF" L"enbahnhaltestelle",
		L"pneumonoultramicroscopicsilicovolcanoconiosis", L"\x043F\x0440\x0438\x0432\x0435\x0442"};
	for (std::wstring const & word : ordinary) Check(Speech_Limit_Word(word) == word, "an ordinary word is unchanged");

	std::wstring const longest(SPEECH_WORD_MAX, L'a');
	Check(Speech_Limit_Word(longest) == longest, "a word at the limit is unchanged");
	Check(Speech_Limit_Word(longest + L"bc") == longest, "a longer word is cut");

	std::wstring const number(SPEECH_DIGITS_MAX, L'7');
	Check(Speech_Limit_Word(number) == number, "a number at the limit is unchanged");
	Check(Speech_Limit_Word(number + L"77") == number, "a longer number is cut");
	Check(Speech_Limit_Word(number + L"77kg") == number + L"kg", "text after a cut number stays");
	Check(Speech_Limit_Word(number + L"," + number) == number + L"," + number, "each run of digits counts alone");

	std::wstring const han(100, static_cast<wchar_t>(0x4E2D));
	std::wstring const parted = Speech_Limit_Word(han);
	Check(parted.size() == 102 && parted[48] == L' ' && parted[97] == L' ', "writing without spaces is parted");
	Check(std::count(parted.begin(), parted.end(), han[0]) == 100, "and nothing of it is lost");
	std::wstring const mixed = std::wstring(20, han[0]) + L"GDI" + std::wstring(20, han[0]);
	Check(Speech_Limit_Word(mixed) == mixed, "a shorter line in two kinds of writing is unchanged");

	std::wstring const pair = std::wstring(SPEECH_WORD_MAX - 1, L'a') + L"\xD83D\xDE00";
	Check(Speech_Limit_Word(pair) == std::wstring(SPEECH_WORD_MAX - 1, L'a'), "a surrogate pair is not split");

	Check(Speech_Limit_Word(L"").empty(), "an empty word stays empty");

	std::printf("%s\n", Failures ? "FAILED" : "PASSED");
	return(Failures ? 1 : 0);
}
