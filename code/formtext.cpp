// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "formtext.h"

#include <algorithm>
#include <limits>

namespace {

bool Is_Continuation(unsigned char b)
{
	return (b & 0xC0u) == 0x80u;
}


// Decodes one UTF-8 scalar value at pos; advances next by 1..4 bytes and returns 0xFFFD on malformed input.
char32_t Decode_Utf8(std::string_view s, size_t pos, size_t & next)
{
	if (pos >= s.size()) {
		next = s.size();
		return 0;
	}
	unsigned char const b0 = static_cast<unsigned char>(s[pos]);
	if (b0 < 0x80u) {
		next = pos + 1;
		return b0;
	}
	if ((b0 & 0xE0u) == 0xC0u) {
		if (pos + 1 < s.size() && Is_Continuation(static_cast<unsigned char>(s[pos + 1]))) {
			char32_t const cp = ((char32_t)(b0 & 0x1Fu) << 6) | (char32_t)(static_cast<unsigned char>(s[pos + 1]) & 0x3Fu);
			if (cp >= 0x80u) {
				next = pos + 2;
				return cp;
			}
		}
		next = pos + 1;
		return 0xFFFDu;
	}
	if ((b0 & 0xF0u) == 0xE0u) {
		if (pos + 2 < s.size()
			&& Is_Continuation(static_cast<unsigned char>(s[pos + 1]))
			&& Is_Continuation(static_cast<unsigned char>(s[pos + 2]))) {
			char32_t const cp = ((char32_t)(b0 & 0x0Fu) << 12)
				| ((char32_t)(static_cast<unsigned char>(s[pos + 1]) & 0x3Fu) << 6)
				| (char32_t)(static_cast<unsigned char>(s[pos + 2]) & 0x3Fu);
			if (cp >= 0x800u && !(cp >= 0xD800u && cp <= 0xDFFFu)) {
				next = pos + 3;
				return cp;
			}
		}
		next = pos + 1;
		return 0xFFFDu;
	}
	if ((b0 & 0xF8u) == 0xF0u) {
		if (pos + 3 < s.size()
			&& Is_Continuation(static_cast<unsigned char>(s[pos + 1]))
			&& Is_Continuation(static_cast<unsigned char>(s[pos + 2]))
			&& Is_Continuation(static_cast<unsigned char>(s[pos + 3]))) {
			char32_t const cp = ((char32_t)(b0 & 0x07u) << 18)
				| ((char32_t)(static_cast<unsigned char>(s[pos + 1]) & 0x3Fu) << 12)
				| ((char32_t)(static_cast<unsigned char>(s[pos + 2]) & 0x3Fu) << 6)
				| (char32_t)(static_cast<unsigned char>(s[pos + 3]) & 0x3Fu);
			if (cp >= 0x10000u && cp <= 0x10FFFFu) {
				next = pos + 4;
				return cp;
			}
		}
		next = pos + 1;
		return 0xFFFDu;
	}
	next = pos + 1;
	return 0xFFFDu;
}


size_t Encode_Utf8(char32_t cp, char out[4])
{
	if (cp > 0x10FFFFu || (cp >= 0xD800u && cp <= 0xDFFFu)) {
		return 0;
	}
	if (cp < 0x80u) {
		out[0] = static_cast<char>(cp);
		return 1;
	}
	if (cp < 0x800u) {
		out[0] = static_cast<char>(0xC0u | (cp >> 6));
		out[1] = static_cast<char>(0x80u | (cp & 0x3Fu));
		return 2;
	}
	if (cp < 0x10000u) {
		out[0] = static_cast<char>(0xE0u | (cp >> 12));
		out[1] = static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
		out[2] = static_cast<char>(0x80u | (cp & 0x3Fu));
		return 3;
	}
	out[0] = static_cast<char>(0xF0u | (cp >> 18));
	out[1] = static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu));
	out[2] = static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu));
	out[3] = static_cast<char>(0x80u | (cp & 0x3Fu));
	return 4;
}


int Char_Class(char32_t cp)
{
	if (cp == ' ' || cp == '\t' || cp == 0x00A0u || cp == 0x3000u) return 0;
	if ((cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') || cp == '_') return 1;
	if (cp >= 0x80u) return 1;
	return 2;
}


char32_t Fold_Case(char32_t cp)
{
	if (cp >= 'A' && cp <= 'Z') return cp + 32;
	if ((cp >= 0x00C0u && cp <= 0x00D6u) || (cp >= 0x00D8u && cp <= 0x00DEu)) return cp + 32;
	if (cp >= 0x0410u && cp <= 0x042Fu) return cp + 32;
	if (cp == 0x0401u) return 0x0451u;
	if ((cp >= 0x0391u && cp <= 0x03A1u) || (cp >= 0x03A3u && cp <= 0x03ABu)) return cp + 32;
	return cp;
}


std::string Fold_Utf8(std::string_view s)
{
	std::string out;
	out.reserve(s.size());
	size_t pos = 0;
	while (pos < s.size()) {
		size_t next = pos;
		char32_t const cp = Fold_Case(Decode_Utf8(s, pos, next));
		char buf[4];
		size_t const len = Encode_Utf8(cp, buf);
		out.append(buf, len);
		pos = next;
	}
	return out;
}


bool Is_Filter_Space(char32_t cp)
{
	return cp == ' ' || cp == '\t' || cp == '\r' || cp == '\n' || cp == 0x00A0u || cp == 0x3000u;
}

} // namespace


void FormTextClass::Configure_Text(int max_bytes, std::string_view forbidden)
{
	Numeric = false;
	MaxBytes = max_bytes;
	Forbidden.assign(forbidden);
	PendingHigh = 0;
	if (MaxBytes >= 0 && Buffer.size() > static_cast<size_t>(MaxBytes)) {
		Buffer.resize(Fit_Bytes(Buffer, static_cast<size_t>(MaxBytes)));
		Caret = Snap_Boundary(Buffer, Caret);
		Anchor = Snap_Boundary(Buffer, Anchor);
	}
}


void FormTextClass::Configure_Number(int min_value, int max_value, int max_bytes)
{
	Numeric = true;
	MinValue = min_value <= max_value ? min_value : max_value;
	MaxValue = min_value <= max_value ? max_value : min_value;
	MaxBytes = max_bytes;
	Forbidden.clear();
	PendingHigh = 0;
}


void FormTextClass::Set(std::string_view utf8)
{
	PendingHigh = 0;
	Edited = false;
	size_t const limit = MaxBytes >= 0 ? static_cast<size_t>(MaxBytes) : utf8.size();
	Buffer.assign(utf8.substr(0, Fit_Bytes(utf8, limit)));
	Caret = Anchor = Buffer.size();
}


void FormTextClass::Set_Int(int value)
{
	PendingHigh = 0;
	Edited = false;
	Buffer = std::to_string(value);
	Caret = Anchor = Buffer.size();
}


void FormTextClass::Clear()
{
	PendingHigh = 0;
	Edited = false;
	Buffer.clear();
	Caret = Anchor = 0;
}


bool FormTextClass::Try_Int(int & out) const
{
	if (Buffer.empty()) return false;
	size_t i = 0;
	bool neg = false;
	if (Buffer[0] == '-') {
		neg = true;
		i = 1;
	}
	if (i >= Buffer.size()) return false;

	// Accumulate unsigned magnitude so INT_MIN and arbitrarily long digit runs clamp cleanly without overflow.
	uint64_t const bound = neg
		? (MinValue < 0 ? static_cast<uint64_t>(-static_cast<int64_t>(MinValue)) : 0u)
		: (MaxValue > 0 ? static_cast<uint64_t>(MaxValue) : 0u);
	uint64_t const cap = std::max<uint64_t>(bound, static_cast<uint64_t>(INT_MAX) + 1u);
	uint64_t mag = 0;
	bool overflow = false;
	for (; i < Buffer.size(); ++i) {
		char const ch = Buffer[i];
		if (ch < '0' || ch > '9') return false;
		uint64_t const digit = static_cast<uint64_t>(ch - '0');
		if (!overflow) {
			if (mag > (cap - digit) / 10u) {
				overflow = true;
			} else {
				mag = mag * 10u + digit;
			}
		}
	}

	if (overflow) {
		out = neg ? MinValue : MaxValue;
		return true;
	}
	int64_t const signed_val = neg ? -static_cast<int64_t>(mag) : static_cast<int64_t>(mag);
	out = static_cast<int>(std::clamp<int64_t>(signed_val, MinValue, MaxValue));
	return true;
}


int FormTextClass::Accept_Int()
{
	int value = 0;
	if (!Try_Int(value)) {
		value = std::clamp(0, MinValue, MaxValue);
	}
	Set_Int(value);
	return value;
}


std::string FormTextClass::Selected_Text() const
{
	if (!Has_Selection()) return {};
	size_t const a = Selection_Start();
	size_t const b = Selection_End();
	return Buffer.substr(a, b - a);
}


void FormTextClass::Set_Caret(size_t byte_pos, bool extend_selection)
{
	PendingHigh = 0;
	Caret = Snap_Boundary(Buffer, byte_pos);
	if (!extend_selection) Anchor = Caret;
}


void FormTextClass::Select_All()
{
	PendingHigh = 0;
	Anchor = 0;
	Caret = Buffer.size();
}


void FormTextClass::Select_Word_At(size_t byte_pos)
{
	PendingHigh = 0;
	if (Buffer.empty()) {
		Anchor = Caret = 0;
		return;
	}
	if (Numeric) {
		Select_All();
		return;
	}
	size_t pos = Snap_Boundary(Buffer, byte_pos);
	if (pos >= Buffer.size()) pos = Prev_Char(Buffer, Buffer.size());
	size_t next = pos;
	int const cls = Char_Class(Decode_Utf8(Buffer, pos, next));
	size_t start = pos;
	while (start > 0) {
		size_t const prev = Prev_Char(Buffer, start);
		size_t dummy = prev;
		if (Char_Class(Decode_Utf8(Buffer, prev, dummy)) != cls) break;
		start = prev;
	}
	size_t end = next;
	while (end < Buffer.size()) {
		size_t after = end;
		if (Char_Class(Decode_Utf8(Buffer, end, after)) != cls) break;
		end = after;
	}
	Anchor = start;
	Caret = end;
}


void FormTextClass::Move_Left(bool extend_selection)
{
	PendingHigh = 0;
	if (!extend_selection && Has_Selection()) {
		Caret = Anchor = Selection_Start();
		return;
	}
	Caret = Prev_Char(Buffer, Caret);
	if (!extend_selection) Anchor = Caret;
}


void FormTextClass::Move_Right(bool extend_selection)
{
	PendingHigh = 0;
	if (!extend_selection && Has_Selection()) {
		Caret = Anchor = Selection_End();
		return;
	}
	Caret = Next_Char(Buffer, Caret);
	if (!extend_selection) Anchor = Caret;
}


void FormTextClass::Move_Word_Left(bool extend_selection)
{
	PendingHigh = 0;
	Caret = Word_Left_From(Caret);
	if (!extend_selection) Anchor = Caret;
}


void FormTextClass::Move_Word_Right(bool extend_selection)
{
	PendingHigh = 0;
	Caret = Word_Right_From(Caret);
	if (!extend_selection) Anchor = Caret;
}


void FormTextClass::Move_Home(bool extend_selection)
{
	PendingHigh = 0;
	Caret = 0;
	if (!extend_selection) Anchor = 0;
}


void FormTextClass::Move_End(bool extend_selection)
{
	PendingHigh = 0;
	Caret = Buffer.size();
	if (!extend_selection) Anchor = Caret;
}


bool FormTextClass::Erase_Selection()
{
	if (!Has_Selection()) return false;
	size_t const a = Selection_Start();
	size_t const b = Selection_End();
	Buffer.erase(a, b - a);
	Caret = Anchor = a;
	Edited = true;
	return true;
}


bool FormTextClass::Backspace(bool whole_word)
{
	PendingHigh = 0;
	if (Erase_Selection()) return true;
	if (Caret == 0) return false;
	size_t const from = whole_word ? Word_Left_From(Caret) : Prev_Char(Buffer, Caret);
	Buffer.erase(from, Caret - from);
	Caret = Anchor = from;
	Edited = true;
	return true;
}


bool FormTextClass::Delete(bool whole_word)
{
	PendingHigh = 0;
	if (Erase_Selection()) return true;
	if (Caret >= Buffer.size()) return false;
	size_t const to = whole_word ? Word_Right_From(Caret) : Next_Char(Buffer, Caret);
	Buffer.erase(Caret, to - Caret);
	Anchor = Caret;
	Edited = true;
	return true;
}


bool FormTextClass::Push_Utf16(char16_t unit)
{
	if (unit >= 0xD800u && unit <= 0xDBFFu) {
		PendingHigh = unit;
		return false;
	}
	if (unit >= 0xDC00u && unit <= 0xDFFFu) {
		if (PendingHigh == 0) return false;
		char32_t const cp = 0x10000u
			+ ((static_cast<char32_t>(PendingHigh - 0xD800u) << 10)
				| static_cast<char32_t>(unit - 0xDC00u));
		PendingHigh = 0;
		return Push_Codepoint(cp);
	}
	PendingHigh = 0;
	return Push_Codepoint(static_cast<char32_t>(unit));
}


bool FormTextClass::Push_Codepoint(char32_t cp)
{
	char encoded[4];
	size_t const len = Encode_Utf8(cp, encoded);
	if (len == 0) return false;
	return Paste(std::string_view(encoded, len));
}


std::string FormTextClass::Copy() const
{
	return Selected_Text();
}


std::string FormTextClass::Cut()
{
	PendingHigh = 0;
	if (!Has_Selection()) return {};
	std::string out = Selected_Text();
	Erase_Selection();
	return out;
}


bool FormTextClass::Paste(std::string_view utf8)
{
	PendingHigh = 0;
	if (utf8.empty()) return false;

	size_t const sel_start = Selection_Start();
	size_t const sel_end = Selection_End();
	size_t const kept_bytes = Buffer.size() - (sel_end - sel_start);
	size_t const room = MaxBytes < 0
		? std::numeric_limits<size_t>::max()
		: (static_cast<size_t>(MaxBytes) > kept_bytes ? static_cast<size_t>(MaxBytes) - kept_bytes : 0u);
	if (room == 0) return false;
	if (Numeric && sel_end < Buffer.size() && Buffer[sel_end] == '-') return false;

	// In number mode a minus sign is valid only at index 0 and only if no minus survives after replacing the selection.
	bool minus_allowed = Numeric && MinValue < 0 && sel_start == 0;

	std::string clean;
	size_t pos = 0;
	while (pos < utf8.size()) {
		size_t next = pos;
		char32_t const cp = Decode_Utf8(utf8, pos, next);
		// Skip lone/malformed bytes instead of turning them into U+FFFD on paste.
		bool const raw_fffd = (next - pos == 3)
			&& static_cast<unsigned char>(utf8[pos]) == 0xEFu
			&& static_cast<unsigned char>(utf8[pos + 1]) == 0xBFu
			&& static_cast<unsigned char>(utf8[pos + 2]) == 0xBDu;
		pos = next;
		if (cp == 0xFFFDu && !raw_fffd) continue;

		if (Numeric) {
			if (cp == '-') {
				if (!minus_allowed || !clean.empty()) continue;
				minus_allowed = false;
			} else if (cp < '0' || cp > '9') {
				continue;
			}
		} else if (!Allowed_Codepoint(cp)) {
			continue;
		}

		char buf[4];
		size_t const len = Encode_Utf8(cp, buf);
		if (len == 0) continue;
		if (clean.size() + len > room) break;
		clean.append(buf, len);
	}

	if (clean.empty()) return false;
	Buffer.replace(sel_start, sel_end - sel_start, clean);
	Caret = Anchor = sel_start + clean.size();
	Edited = true;
	return true;
}


size_t FormTextClass::Prev_Char(std::string_view s, size_t pos)
{
	if (pos > s.size()) pos = s.size();
	if (pos == 0) return 0;
	--pos;
	while (pos > 0 && Is_Continuation(static_cast<unsigned char>(s[pos]))) --pos;
	return pos;
}


size_t FormTextClass::Next_Char(std::string_view s, size_t pos)
{
	if (pos >= s.size()) return s.size();
	++pos;
	while (pos < s.size() && Is_Continuation(static_cast<unsigned char>(s[pos]))) ++pos;
	return pos;
}


size_t FormTextClass::Snap_Boundary(std::string_view s, size_t pos)
{
	if (pos >= s.size()) return s.size();
	while (pos > 0 && Is_Continuation(static_cast<unsigned char>(s[pos]))) --pos;
	return pos;
}


size_t FormTextClass::Fit_Bytes(std::string_view s, size_t max_bytes)
{
	if (s.size() <= max_bytes) return s.size();
	size_t pos = 0;
	while (pos < s.size()) {
		size_t const next = Next_Char(s, pos);
		if (next > max_bytes) break;
		pos = next;
	}
	return pos;
}


bool FormTextClass::Allowed_Codepoint(char32_t cp) const
{
	if (cp < 0x20u || cp == 0x7Fu) return false;
	size_t pos = 0;
	while (pos < Forbidden.size()) {
		size_t next = pos;
		if (Decode_Utf8(Forbidden, pos, next) == cp) return false;
		pos = next;
	}
	return true;
}


size_t FormTextClass::Word_Left_From(size_t pos) const
{
	pos = Snap_Boundary(Buffer, pos);
	while (pos > 0) {
		size_t const prev = Prev_Char(Buffer, pos);
		size_t dummy = prev;
		if (Char_Class(Decode_Utf8(Buffer, prev, dummy)) != 0) break;
		pos = prev;
	}
	if (pos == 0) return 0;
	size_t const lead = Prev_Char(Buffer, pos);
	size_t dummy = lead;
	int const cls = Char_Class(Decode_Utf8(Buffer, lead, dummy));
	pos = lead;
	while (pos > 0) {
		size_t const prev = Prev_Char(Buffer, pos);
		size_t d2 = prev;
		if (Char_Class(Decode_Utf8(Buffer, prev, d2)) != cls) break;
		pos = prev;
	}
	return pos;
}


size_t FormTextClass::Word_Right_From(size_t pos) const
{
	pos = Snap_Boundary(Buffer, pos);
	if (pos >= Buffer.size()) return Buffer.size();
	size_t next = pos;
	int const cls = Char_Class(Decode_Utf8(Buffer, pos, next));
	if (cls != 0) {
		pos = next;
		while (pos < Buffer.size()) {
			size_t after = pos;
			if (Char_Class(Decode_Utf8(Buffer, pos, after)) != cls) break;
			pos = after;
		}
	}
	while (pos < Buffer.size()) {
		size_t after = pos;
		if (Char_Class(Decode_Utf8(Buffer, pos, after)) != 0) break;
		pos = after;
	}
	return pos;
}


bool Form_Filter_Match(std::string_view label, std::string_view sub, std::string_view query)
{
	if (query.empty()) return true;
	std::string const folded_query = Fold_Utf8(query);
	std::string folded_label;
	std::string folded_sub;
	bool prepared = false;

	size_t pos = 0;
	while (pos < folded_query.size()) {
		size_t next = pos;
		while (pos < folded_query.size()) {
			char32_t const cp = Decode_Utf8(folded_query, pos, next);
			if (!Is_Filter_Space(cp)) break;
			pos = next;
		}
		if (pos >= folded_query.size()) break;

		size_t const start = pos;
		while (pos < folded_query.size()) {
			char32_t const cp = Decode_Utf8(folded_query, pos, next);
			if (Is_Filter_Space(cp)) break;
			pos = next;
		}
		std::string_view const token(folded_query.data() + start, pos - start);
		if (!prepared) {
			folded_label = Fold_Utf8(label);
			folded_sub = Fold_Utf8(sub);
			prepared = true;
		}
		if (folded_label.find(token) == std::string::npos && folded_sub.find(token) == std::string::npos) {
			return false;
		}
	}
	return true;
}


bool FormInputQueueClass::Push(FormInputEvent const & ev)
{
	size_t const next = (Tail + 1u) % CAPACITY;
	if (next == Head) return false;
	Ring[Tail] = ev;
	Tail = next;
	return true;
}


bool FormInputQueueClass::Push_Key(uint16_t key)
{
	FormInputEvent ev;
	ev.Kind = FormInputEvent::KEY;
	ev.Code = key;
	return Push(ev);
}


bool FormInputQueueClass::Push_Mouse(uint16_t key, int16_t x, int16_t y)
{
	FormInputEvent ev;
	ev.Kind = FormInputEvent::KEY;
	ev.Code = key;
	ev.X = x;
	ev.Y = y;
	ev.HasPos = true;
	return Push(ev);
}


bool FormInputQueueClass::Push_Char(char16_t unit)
{
	if (unit < 0x20u || unit == 0x7Fu) return false;
	FormInputEvent ev;
	ev.Kind = FormInputEvent::CHAR;
	ev.Code = static_cast<uint16_t>(unit);
	return Push(ev);
}


bool FormInputQueueClass::Peek(FormInputEvent & out) const
{
	if (Head == Tail) return false;
	out = Ring[Head];
	return true;
}


bool FormInputQueueClass::Pop(FormInputEvent & out)
{
	if (Head == Tail) return false;
	out = Ring[Head];
	Head = (Head + 1u) % CAPACITY;
	return true;
}


int Form_Next_Focus(FormControlSlot const * controls, int count, int anchor_id, int anchor_arg, int anchor_index, bool reverse)
{
	if (controls == nullptr || count <= 0) return -1;

	int at = -1;
	for (int i = 0; i < count; ++i) {
		if (controls[i].Id == anchor_id && controls[i].Arg == anchor_arg) {
			at = i;
			break;
		}
	}

	int const step = reverse ? -1 : 1;
	int idx = 0;
	if (at >= 0) {
		idx = (at + count + step) % count;
	} else if (anchor_index >= 0) {
		if (reverse) {
			idx = anchor_index > 0 ? std::min(anchor_index - 1, count - 1) : (count - 1);
		} else {
			idx = anchor_index < count ? anchor_index : 0;
		}
	} else {
		idx = reverse ? (count - 1) : 0;
	}

	for (int tried = 0; tried < count; ++tried) {
		if (controls[idx].Enabled) return idx;
		idx = (idx + count + step) % count;
	}
	return -1;
}


namespace {

uint64_t Estimate_Width_Units(std::string_view s)
{
	uint64_t units = 0;
	size_t pos = 0;
	while (pos < s.size()) {
		size_t next = pos;
		char32_t const cp = Decode_Utf8(s, pos, next);
		pos = next;
		if (cp == 'i' || cp == 'l' || cp == 'I' || cp == '1' || cp == '.' || cp == ','
			|| cp == ';' || cp == ':' || cp == '!' || cp == '|' || cp == '\'' || cp == ' '
			|| cp == 't' || cp == 'f' || cp == 'j' || cp == 'r' || cp == '(' || cp == ')'
			|| cp == '[' || cp == ']') {
			units += 1u;
		} else if (cp == 'W' || cp == 'M' || cp == '@' || cp == '%' || cp == 'Q' || cp == 'O'
			|| cp == 'G' || cp == 'D' || cp == 'H' || cp == 'N' || cp == 'U' || cp == 'w'
			|| cp == 'm' || cp >= 0x1100u) {
			units += 3u;
		} else {
			units += 2u;
		}
	}
	return units;
}

} // namespace


std::vector<int> Form_Sample_Widest(FormWidthHint const * items, size_t count, size_t max_samples)
{
	std::vector<int> out;
	if (items == nullptr || count == 0 || max_samples == 0) return out;

	struct Ranked {
		uint64_t Score;
		int Index;
	};
	std::vector<Ranked> ranked;
	ranked.reserve(count);
	for (size_t i = 0; i < count; ++i) {
		FormWidthHint const & h = items[i];
		uint64_t score = 56u + (h.HasSwatch ? 42u : 0u);
		if (!h.Label.empty()) score += Estimate_Width_Units(h.Label) * 8u;
		if (!h.Sub.empty()) score += 24u + Estimate_Width_Units(h.Sub) * 7u;
		ranked.push_back({score, static_cast<int>(i)});
	}

	size_t const take = std::min(count, max_samples);
	auto better = [](Ranked const & a, Ranked const & b) {
		if (a.Score != b.Score) return a.Score > b.Score;
		return a.Index < b.Index;
	};
	std::partial_sort(ranked.begin(), ranked.begin() + static_cast<ptrdiff_t>(take), ranked.end(), better);

	out.reserve(take);
	for (size_t i = 0; i < take; ++i) {
		out.push_back(ranked[i].Index);
	}
	return out;
}
