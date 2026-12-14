/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The identity of a generated map: a 64-bit FNV-1a hash over the generator settings, each field mixed in
// under its own tag. It names the map in the lobby and, with the preview cache version added, its rmcache
// entry. The old 32-bit shift-and-add sum gave the same value for neighbouring settings (Cliffs+1 with
// Seed-2, Hills+1 with Time-2, Width+1 with Height-2), so the cache served another map's preview.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace RMGDigest {

struct Settings
{
	int Biome = 0;
	int Hills = 0;
	int Time = 0;
	int WaterAmount = 0;
	int NumPlayers = 0;
	int Tiberium = 0;
	int TiberiumLayout = 0;
	int Vegetation = 0;
	int Cities = 0;
	int Width = 0;
	int Height = 0;
	int Accessibility = 0;
	int Cliffs = 0;
	int Seed = 0;
	int TiberiumWildlife = 0;
	int VeinholeMonsters = 0;
	int TechStructures = 0;
	int Symmetry = 0;
	bool UseTechStructures = false;
	bool UseIonStorms = false;
	bool UseBlueTiberium = false;
	bool UseTransitions = false;
	bool IonApplied = false;	// The generator folds ION.INI into the map (lobby option and settings together).
	int CacheVersion = -1;		// The preview cache version for an rmcache name; below 0 for the lobby digest.
};


inline uint64_t Mix(uint64_t hash, uint32_t tag, int32_t value)
{
	uint32_t const words[2] = {tag, (uint32_t)value};
	for (uint32_t word : words) {
		for (int byte = 0; byte < 4; byte++) {
			hash = (hash ^ ((word >> (byte * 8)) & 0xFFu)) * 1099511628211ull;
		}
	}
	return(hash);
}


constexpr uint32_t Tag(char a, char b, char c, char d)
{
	return((uint32_t)(unsigned char)a | ((uint32_t)(unsigned char)b << 8) | ((uint32_t)(unsigned char)c << 16) | ((uint32_t)(unsigned char)d << 24));
}


inline uint64_t Hash(Settings const & s)
{
	uint64_t hash = 14695981039346656037ull;
	hash = Mix(hash, Tag('B', 'I', 'O', 'M'), s.Biome);
	hash = Mix(hash, Tag('H', 'I', 'L', 'L'), s.Hills);
	hash = Mix(hash, Tag('T', 'I', 'M', 'E'), s.Time);
	hash = Mix(hash, Tag('W', 'A', 'T', 'R'), s.WaterAmount);
	hash = Mix(hash, Tag('P', 'L', 'R', 'S'), s.NumPlayers);
	hash = Mix(hash, Tag('T', 'I', 'B', 'R'), s.Tiberium);
	hash = Mix(hash, Tag('T', 'L', 'A', 'Y'), s.TiberiumLayout);
	hash = Mix(hash, Tag('V', 'E', 'G', 'E'), s.Vegetation);
	hash = Mix(hash, Tag('C', 'I', 'T', 'Y'), s.Cities);
	hash = Mix(hash, Tag('W', 'I', 'D', 'E'), s.Width);
	hash = Mix(hash, Tag('H', 'I', 'G', 'H'), s.Height);
	hash = Mix(hash, Tag('A', 'C', 'C', 'S'), s.Accessibility);
	hash = Mix(hash, Tag('C', 'L', 'I', 'F'), s.Cliffs);
	hash = Mix(hash, Tag('S', 'E', 'E', 'D'), s.Seed);
	hash = Mix(hash, Tag('W', 'I', 'L', 'D'), s.TiberiumWildlife);
	hash = Mix(hash, Tag('V', 'M', 'O', 'N'), s.VeinholeMonsters);
	// Tech structures switched off make the same map whatever their number says.
	hash = Mix(hash, Tag('T', 'E', 'C', 'H'), s.UseTechStructures ? s.TechStructures : 0);
	hash = Mix(hash, Tag('S', 'Y', 'M', 'M'), s.Symmetry);
	hash = Mix(hash, Tag('U', 'T', 'E', 'C'), s.UseTechStructures ? 1 : 0);
	hash = Mix(hash, Tag('U', 'I', 'O', 'N'), s.UseIonStorms ? 1 : 0);
	hash = Mix(hash, Tag('U', 'B', 'L', 'U'), s.UseBlueTiberium ? 1 : 0);
	hash = Mix(hash, Tag('U', 'T', 'R', 'N'), s.UseTransitions ? 1 : 0);
	hash = Mix(hash, Tag('I', 'O', 'N', 'A'), s.IonApplied ? 1 : 0);
	if (s.CacheVersion >= 0) {
		hash = Mix(hash, Tag('P', 'V', 'E', 'R'), s.CacheVersion);
	}
	return(hash);
}


// Sixteen upper-case hex digits; out must hold at least 17 characters.
inline void Format(uint64_t hash, char * out, size_t size)
{
	std::snprintf(out, size, "%016llX", (unsigned long long)hash);
}


// Is name an rmcache entry ("<16 hex digits>-r<revision>.mmp" or "...-r<revision>c.mmp") of this revision?
inline bool Is_Current_Cache_Name(char const * name, int revision)
{
	if (name == nullptr) {
		return(false);
	}
	for (int index = 0; index < 16; index++) {
		char const ch = name[index];
		bool const hex = (ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F') || (ch >= 'a' && ch <= 'f');
		if (!hex) {
			return(false);
		}
	}
	char plain[32];
	char classic[32];
	std::snprintf(plain, sizeof(plain), "-r%d.mmp", revision);
	std::snprintf(classic, sizeof(classic), "-r%dc.mmp", revision);
	auto same = [](char const * a, char const * b) {
		for (; *a != '\0' && *b != '\0'; a++, b++) {
			char ca = *a;
			char cb = *b;
			if (ca >= 'A' && ca <= 'Z') ca = (char)(ca - 'A' + 'a');
			if (cb >= 'A' && cb <= 'Z') cb = (char)(cb - 'A' + 'a');
			if (ca != cb) return(false);
		}
		return(*a == '\0' && *b == '\0');
	};
	return(same(name + 16, plain) || same(name + 16, classic));
}

}
