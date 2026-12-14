/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Map identity for a network guest's "use my own copy" check (sendfile.cpp, session.cpp). A map with a
// [Digest] section is matched by it; a loose map without one by a digest of its whole file, which both
// machines compute alike, so copies that differ in content are downloaded instead of taken as the same.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace MapDigest {

// What a map from the game's own lists sends in place of a digest (MultiMission::Set_Digest).
inline constexpr char PLACEHOLDER[] = "No Digest";

// Starts a file-content digest. Never ':' or ',': the lobby's options string uses both as separators.
inline constexpr char FILE_PREFIX[] = "FILE-";

inline uint32_t Fnv1a(void const * data, size_t size, uint32_t hash = 2166136261u)
{
	unsigned char const * bytes = static_cast<unsigned char const *>(data);
	for (size_t i = 0; i < size; ++i) {
		hash ^= bytes[i];
		hash *= 16777619u;
	}
	return(hash);
}

inline void Format_File_Digest(uint32_t hash, char * out, size_t size)
{
	std::snprintf(out, size, "%s%08X", FILE_PREFIX, static_cast<unsigned>(hash));
}

// Is the local copy the map the host means? 'host' is what the host sent; 'local' the local file's
// [Digest] ("" when it has none); 'local_file' the local file's Format_File_Digest ("" if unread).
inline bool Matches(char const * host, bool official, char const * local, char const * local_file)
{
	if (host == nullptr || host[0] == '\0') {
		return(true);
	}
	if (local != nullptr && local[0] != '\0') {
		return(std::strcmp(host, local) == 0);
	}
	if (std::strcmp(host, PLACEHOLDER) == 0) {
		return(official);
	}
	return(local_file != nullptr && local_file[0] != '\0' && std::strcmp(host, local_file) == 0);
}

}
