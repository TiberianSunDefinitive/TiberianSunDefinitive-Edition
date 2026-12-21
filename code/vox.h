/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#pragma once

#include "evaregistry.h"
#include "vox.hh"

#include <algorithm>
#include <cstddef>
#include <cstring>

void Speak(VoxType voice, bool now=false);
void Speak_By_Name(char const * name, bool now=false);
void Init_Eva_Registry(void);
EvaRegistry::Registry const & Get_Eva_Registry(void);
int Eva_Resolve_Name(char const * name);
char const * Eva_Entry_Name(int id);
class SaveStreamClass;
void Serialize_Eva_Registry(SaveStreamClass & stream);
void Speak_AI(void);
void Stop_Speaking(void);
bool Is_Speaking(void);
bool Is_Speech_Queued(void);
void Speech_Focus_Lost(void);
void Speech_Focus_Restored(void);

void Set_Speech_Volume(int volume);
void Set_Speech_State(bool state);
bool Get_Speech_State(void);

char const * Speech_Name(VoxType speech);
VoxType Vox_From_Name(char const * name);

void Set_Speech_Voice(bool cabal);
bool Is_Extended_Voice_Ready(VoxType voice);
VoxType Extended_Voice_Or(VoxType voice, VoxType fallback);
bool Is_Original_Voice_Present(VoxType voice);
bool Is_Restored_Voice_Ready(VoxType voice);
VoxType Restored_Voice_Or(VoxType voice, VoxType fallback);

class HouseClass;
void Speech_Note_Resign(HouseClass const * house);
bool Speech_Has_Resigned(HouseClass const * house);
VoxType Speech_Defeat_Line(HouseClass const * house);
void Speech_Clear_Match(void);

extern char const * Speech[VOX_COUNT];

/// <summary>
/// Resolves a rules voice name or filename stem against the base and extended speech tables
/// without remapping duplicate filenames when an INI key is absent.
/// </summary>
inline VoxType Resolve_Vox_From_Tables(
	char const * name,
	char const * const * base_names,
	int base_count,
	char const * const * extended_names,
	int extended_count
)
{
	auto ci_eq = [](char const * a, char const * b) -> bool {
		if (a == nullptr || b == nullptr) {
			return(false);
		}
		while (*a != '\0' && *b != '\0') {
			char const ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a + ('a' - 'A')) : *a;
			char const cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b + ('a' - 'A')) : *b;
			if (ca != cb) {
				return(false);
			}
			++a;
			++b;
		}
		return(*a == '\0' && *b == '\0');
	};

	if (name == nullptr || name[0] == '\0' || ci_eq(name, "none") || ci_eq(name, "<none>")) {
		return(VOX_NONE);
	}
	if (base_names != nullptr) {
		for (int index = 0; index < base_count; ++index) {
			if (ci_eq(name, base_names[index])) {
				return(static_cast<VoxType>(index));
			}
		}
	}
	if (extended_names != nullptr) {
		for (int index = 0; index < extended_count; ++index) {
			if (ci_eq(name, extended_names[index])) {
				return(static_cast<VoxType>(VOX_EXTENDED_FIRST + index));
			}
		}
	}
	return(VOX_NONE);
}

/// <summary>
/// Parses a RIFF WAVE buffer for a playable PCM payload (mono/stereo, 8/16-bit, 4000..65535 Hz)
/// whose length fits within max_payload_bytes.
/// </summary>
inline bool Parse_Speech_WAV_Memory(
	unsigned char const * data,
	size_t size,
	size_t max_payload_bytes,
	unsigned & out_rate,
	unsigned & out_channels,
	unsigned & out_bits,
	size_t & out_data_offset,
	size_t & out_data_length
)
{
	if (data == nullptr || size <= 12 ||
		std::memcmp(data, "RIFF", 4) != 0 ||
		std::memcmp(data + 8, "WAVE", 4) != 0)
	{
		return(false);
	}

	unsigned format = 0;
	unsigned channels = 0;
	unsigned rate = 0;
	unsigned bits = 0;
	bool have_format = false;
	size_t at = 12;

	while (at + 8 <= size) {
		unsigned chunk = 0;
		std::memcpy(&chunk, data + at + 4, 4);
		unsigned char const * const body = data + at + 8;
		size_t const room = size - (at + 8);
		if (std::memcmp(data + at, "fmt ", 4) == 0 && chunk >= 16 && room >= 16) {
			format = body[0] | (body[1] << 8);
			channels = body[2] | (body[3] << 8);
			std::memcpy(&rate, body + 4, 4);
			bits = body[14] | (body[15] << 8);
			have_format = true;
		} else if (std::memcmp(data + at, "data", 4) == 0) {
			if (!have_format || format != 1 || (channels != 1 && channels != 2) ||
				(bits != 8 && bits != 16) || rate < 4000 || rate > 65535)
			{
				return(false);
			}
			size_t length = (std::min)(static_cast<size_t>(chunk), room);
			length -= length % (channels * (bits / 8));
			if (length == 0 || length > max_payload_bytes) {
				return(false);
			}
			out_rate = rate;
			out_channels = channels;
			out_bits = bits;
			out_data_offset = at + 8;
			out_data_length = length;
			return(true);
		}
		if (chunk > room) {
			break;
		}
		at += 8 + ((static_cast<size_t>(chunk) + 1) & ~static_cast<size_t>(1));
	}
	return(false);
}
