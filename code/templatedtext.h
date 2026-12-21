/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace TemplatedText {

inline constexpr size_t MAX_DISPLAY_BYTES = 255;

// Truncates UTF-8 text to at most max_bytes without splitting a multibyte codepoint.
inline std::string Truncate_UTF8(std::string_view text, size_t max_bytes = MAX_DISPLAY_BYTES)
{
	if (text.size() <= max_bytes) {
		return(std::string(text));
	}
	size_t cut = max_bytes;
	while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0u) == 0x80u) {
		cut--;
	}
	return(std::string(text.substr(0, cut)));
}

// Replaces {{g_name}} and {{l_name}} placeholders using the supplied resolvers.
// Literal text outside valid non-nested {{...}} spans stays unchanged.
template <typename ResolveGlobalFn, typename ResolveLocalFn>
std::string Substitute(std::string_view input, ResolveGlobalFn && resolve_global, ResolveLocalFn && resolve_local)
{
	std::string out;
	out.reserve(input.size());

	size_t pos = 0;
	while (pos < input.size()) {
		size_t const open = input.find("{{", pos);
		if (open == std::string_view::npos) {
			out.append(input.substr(pos));
			break;
		}
		out.append(input.substr(pos, open - pos));

		size_t const name_start = open + 2;
		size_t cursor = name_start;
		bool closed = false;
		bool nested = false;
		while (cursor < input.size()) {
			if (input[cursor] == '{') {
				nested = true;
				break;
			}
			if (input[cursor] == '}') {
				if (cursor + 1 < input.size() && input[cursor + 1] == '}') {
					closed = true;
				} else {
					nested = true;
				}
				break;
			}
			cursor++;
		}

		if (nested || !closed) {
			if (nested && cursor > open) {
				out.append(input.substr(open, cursor - open));
				pos = cursor;
			} else {
				out.append(input.substr(open));
				break;
			}
			continue;
		}

		std::string_view const token = input.substr(name_start, cursor - name_start);
		if (token.size() > 2 && token[0] == 'g' && token[1] == '_') {
			std::optional<int> const val = resolve_global(token.substr(2));
			if (val.has_value()) {
				out.append(std::to_string(*val));
			}
		} else if (token.size() > 2 && token[0] == 'l' && token[1] == '_') {
			std::optional<int> const val = resolve_local(token.substr(2));
			if (val.has_value()) {
				out.append(std::to_string(*val));
			}
		}
		pos = cursor + 2;
	}
	return(out);
}

// Manages the single active persistent templated text line and caches its rendered text until dirty.
class BannerState
{
	public:
		void Enable(std::string_view raw_template, int color_scheme)
		{
			RawTemplate.assign(raw_template);
			ColorScheme = color_scheme;
			Active = true;
			Dirty = true;
		}

		void Disable(void)
		{
			Active = false;
			Dirty = false;
			RawTemplate.clear();
			Cached.clear();
		}

		void Clear(void)
		{
			Disable();
			ColorScheme = 0;
		}

		void Mark_Dirty(void)
		{
			if (Active) {
				Dirty = true;
			}
		}

		bool Is_Active(void) const { return(Active); }
		bool Is_Dirty(void) const { return(Dirty); }
		int Color(void) const { return(ColorScheme); }

		template <typename ResolveGlobalFn, typename ResolveLocalFn>
		std::string const & Rendered_Text(ResolveGlobalFn && resolve_global, ResolveLocalFn && resolve_local)
		{
			if (!Active) {
				Cached.clear();
				Dirty = false;
				return(Cached);
			}
			if (Dirty) {
				Cached = Truncate_UTF8(Substitute(RawTemplate, resolve_global, resolve_local));
				Dirty = false;
			}
			return(Cached);
		}

	private:
		std::string RawTemplate;
		std::string Cached;
		int ColorScheme = 0;
		bool Active = false;
		bool Dirty = false;
};

void Enable(std::string const & raw_template, int color_scheme);
void Disable(void);
void Clear(void);
void Mark_Variables_Dirty(void);
void Draw(void);
std::string Format_One_Shot(std::string_view raw_template);

}
