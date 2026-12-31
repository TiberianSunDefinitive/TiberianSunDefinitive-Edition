// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#pragma once

#include <climits>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// Single-line UTF-8 edit buffer with caret, selection, word motion, byte cap, whole-number mode,
// forbidden characters and UTF-16 keyboard input (surrogate pairs included). Pure C++20.
class FormTextClass
{
	public:
		void Configure_Text(int max_bytes, std::string_view forbidden = ",;");
		void Configure_Number(int min_value, int max_value, int max_bytes = 16);

		void Set(std::string_view utf8);
		void Set_Int(int value);
		void Clear();

		std::string const & Text() const {return Buffer;}
		bool Modified() const {return Edited;}
		bool Is_Number() const {return Numeric;}
		int Min_Value() const {return MinValue;}
		int Max_Value() const {return MaxValue;}
		int Max_Bytes() const {return MaxBytes;}

		// Parses the buffer in number mode and clamps to [MinValue, MaxValue]. False if empty or lone '-'.
		bool Try_Int(int & out) const;
		// Clamps the number (empty or lone '-' becomes 0 clamped to range), updates the text and returns it.
		int Accept_Int();

		size_t Caret_Pos() const {return Caret;}
		size_t Anchor_Pos() const {return Anchor;}
		bool Has_Selection() const {return Caret != Anchor;}
		size_t Selection_Start() const {return Caret < Anchor ? Caret : Anchor;}
		size_t Selection_End() const {return Caret > Anchor ? Caret : Anchor;}
		std::string Selected_Text() const;

		void Set_Caret(size_t byte_pos, bool extend_selection = false);
		void Select_All();
		void Select_Word_At(size_t byte_pos);

		void Move_Left(bool extend_selection = false);
		void Move_Right(bool extend_selection = false);
		void Move_Word_Left(bool extend_selection = false);
		void Move_Word_Right(bool extend_selection = false);
		void Move_Home(bool extend_selection = false);
		void Move_End(bool extend_selection = false);

		bool Backspace(bool whole_word = false);
		bool Delete(bool whole_word = false);

		// One UTF-16 code unit from the keyboard (WM_CHAR). Buffers a high surrogate until its pair arrives.
		bool Push_Utf16(char16_t unit);
		bool Push_Codepoint(char32_t cp);

		std::string Copy() const;
		std::string Cut();
		bool Paste(std::string_view utf8);

		// UTF-8 boundary helpers, also used by the renderer for caret hit-testing.
		static size_t Prev_Char(std::string_view s, size_t pos);
		static size_t Next_Char(std::string_view s, size_t pos);
		static size_t Snap_Boundary(std::string_view s, size_t pos);
		static size_t Fit_Bytes(std::string_view s, size_t max_bytes);

	private:
		bool Allowed_Codepoint(char32_t cp) const;
		size_t Word_Left_From(size_t pos) const;
		size_t Word_Right_From(size_t pos) const;
		bool Erase_Selection();

		std::string Buffer;
		std::string Forbidden = ",;";
		size_t Caret = 0;
		size_t Anchor = 0;
		int MaxBytes = 128;
		int MinValue = INT_MIN;
		int MaxValue = INT_MAX;
		bool Numeric = false;
		bool Edited = false;
		char16_t PendingHigh = 0;
};

// Matches when every whitespace-separated word of 'query' appears (case-insensitively) in 'label' or 'sub'.
bool Form_Filter_Match(std::string_view label, std::string_view sub, std::string_view query);

struct FormInputEvent
{
	enum KindType : uint8_t {
		KEY,
		CHAR
	};
	KindType Kind = KEY;
	uint16_t Code = 0;
	int16_t X = 0;
	int16_t Y = 0;
	bool HasPos = false;
};

// Single ordered FIFO for shell keyboard, mouse button and UTF-16 character input. Pure C++20.
class FormInputQueueClass
{
	public:
		static constexpr size_t CAPACITY = 512;

		void Clear() {Head = Tail = 0;}
		bool Empty() const {return Head == Tail;}
		size_t Count() const {return (Tail + CAPACITY - Head) % CAPACITY;}

		bool Push_Key(uint16_t key);
		bool Push_Mouse(uint16_t key, int16_t x, int16_t y);
		bool Push_Char(char16_t unit);
		bool Peek(FormInputEvent & out) const;
		bool Pop(FormInputEvent & out);

	private:
		bool Push(FormInputEvent const & ev);

		FormInputEvent Ring[CAPACITY];
		size_t Head = 0;
		size_t Tail = 0;
};

struct FormControlSlot
{
	int Id = -1;
	int Arg = 0;
	bool Enabled = true;
};

// Finds the next enabled control after (anchor_id, anchor_arg) in Tab order, falling back to anchor_index
// when a rebuild removed the anchor. Returns -1 if no enabled control exists.
int Form_Next_Focus(FormControlSlot const * controls, int count, int anchor_id, int anchor_arg, int anchor_index, bool reverse);

struct FormWidthHint
{
	std::string_view Label;
	std::string_view Sub;
	bool HasSwatch = false;
};

// Picks up to max_samples indices with the largest estimated display width, widest-first.
std::vector<int> Form_Sample_Widest(FormWidthHint const * items, size_t count, size_t max_samples = 32);
