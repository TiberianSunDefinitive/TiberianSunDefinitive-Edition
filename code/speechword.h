/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The length limits of a word that is read aloud. No Windows or game headers, so it is unit tested alone.

#pragma once

#include <string>


// The longest word and the longest run of digits handed to the speech library, in characters.
int const SPEECH_WORD_MAX = 48;
int const SPEECH_DIGITS_MAX = 15;


inline bool Speech_Is_Digit(wchar_t letter)
{
	return((letter >= L'0' && letter <= L'9') || (letter >= 0x0660 && letter <= 0x0669)
		|| (letter >= 0x06F0 && letter <= 0x06F9) || (letter >= 0xFF10 && letter <= 0xFF19));
}


// Writing that puts no spaces between words: Thai, Lao, Myanmar, Khmer, kana and Han.
inline bool Speech_Is_Spaceless(wchar_t letter)
{
	return((letter >= 0x0E00 && letter <= 0x0EFF) || (letter >= 0x1000 && letter <= 0x109F)
		|| (letter >= 0x1780 && letter <= 0x17FF) || (letter >= 0x3000 && letter <= 0x30FF)
		|| (letter >= 0x3400 && letter <= 0x9FFF) || (letter >= 0xF900 && letter <= 0xFAFF)
		|| (letter >= 0xFF00 && letter <= 0xFF0F) || (letter >= 0xFF61 && letter <= 0xFF9F));
}


// A word without spaces, cut to SPEECH_WORD_MAX characters with no more than SPEECH_DIGITS_MAX
// digits in a row. Longer writing without spaces is parted by a space instead, so nothing of it is lost.
inline std::wstring Speech_Limit_Word(std::wstring const & word)
{
	std::wstring out;
	int length = 0;
	int counted = 0;
	int digits = 0;
	for (wchar_t letter : word) {
		digits = Speech_Is_Digit(letter) ? digits + 1 : 0;
		if (digits > SPEECH_DIGITS_MAX) continue;
		counted = Speech_Is_Spaceless(letter) ? 0 : counted + 1;
		if (counted > SPEECH_WORD_MAX) break;
		if (length >= SPEECH_WORD_MAX && (letter < 0xDC00 || letter > 0xDFFF)) {
			out += L' ';
			length = 0;
		}
		out += letter;
		length++;
	}
	// The first half of a surrogate pair is not left on its own.
	if (!out.empty() && out.back() >= 0xD800 && out.back() <= 0xDBFF) out.pop_back();
	return(out);
}
