/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "shroudart.h"

#include "mixfile.h"
#include "rawfile.h"
#include "shapeset.h"

#include <mutex>
#include <vector>

static_assert(sizeof(ShapeSet) == 8, "ShroudArt expects 8-byte ShapeSet header");

namespace ShroudArt {

namespace {

constexpr int MAX_SHROUD_FILE_BYTES = 16 * 1024 * 1024;

struct ArtSlot {
	std::vector<std::uint8_t> Owned;
	ShapeSet const * Shape = nullptr;
	unsigned int Digest = 0u;
	bool Valid = false;
	bool IsLoose = false;
};

struct ArtState {
	std::mutex Mutex;
	ArtSlot Shroud;
	ArtSlot Fog;
	unsigned int CombinedDigest = 0u;
	unsigned int RevisionCounter = 0u;
	bool Loaded = false;
};

ArtState & State(void)
{
	static ArtState instance;
	return(instance);
}

void Load_Slot(char const * filename, ArtSlot & slot)
{
	ArtSlot next;

	RawFileClass loose(filename);
	if (loose.Is_Available()) {
		next.IsLoose = true;
		int const size = loose.Size();
		if (size > 0 && size <= MAX_SHROUD_FILE_BYTES) {
			next.Owned.resize(static_cast<std::size_t>(size));
			int const bytes_read = loose.Read(next.Owned.data(), size);
			loose.Close();
			if (bytes_read == size) {
				unsigned int digest = 0u;
				if (Validate_Shape_Data(next.Owned.data(), next.Owned.size(), digest)) {
					next.Shape = reinterpret_cast<ShapeSet const *>(next.Owned.data());
					next.Digest = digest;
					next.Valid = true;
				}
			}
			if (!next.Valid) {
				next.Owned.clear();
			}
		} else {
			loose.Close();
		}

		// Keep the existing loose allocation intact when bytes are unchanged so renderer caches stay valid.
		if (slot.IsLoose && slot.Valid && next.Valid && slot.Owned == next.Owned) {
			return;
		}
		slot = std::move(next);
		return;
	}

	void * mix_ptr = nullptr;
	int mix_size = 0;
	if (MixFileClass::Offset(filename, &mix_ptr, nullptr, nullptr, &mix_size) && mix_ptr != nullptr && mix_size > 0) {
		unsigned int digest = 0u;
		if (Validate_Shape_Data(static_cast<std::uint8_t const *>(mix_ptr), static_cast<std::size_t>(mix_size), digest)) {
			next.Shape = static_cast<ShapeSet const *>(mix_ptr);
			next.Digest = digest;
			next.Valid = true;
		}
	}

	if (!slot.IsLoose && slot.Shape == next.Shape && slot.Valid == next.Valid && slot.Digest == next.Digest) {
		return;
	}
	slot = std::move(next);
}

void Reload_Locked(ArtState & s)
{
	ShapeSet const * const prev_shroud = s.Shroud.Shape;
	ShapeSet const * const prev_fog = s.Fog.Shape;
	unsigned int const prev_digest = s.CombinedDigest;
	bool const was_loaded = s.Loaded;

	Load_Slot("SHROUD.SHP", s.Shroud);
	Load_Slot("FOG.SHP", s.Fog);
	s.CombinedDigest = Combine_Digests(s.Shroud.Valid, s.Shroud.Digest, s.Fog.Valid, s.Fog.Digest);
	s.Loaded = true;

	if (!was_loaded || s.Shroud.Shape != prev_shroud || s.Fog.Shape != prev_fog || s.CombinedDigest != prev_digest) {
		++s.RevisionCounter;
	}
}

void Ensure_Loaded_Locked(ArtState & s)
{
	if (!s.Loaded) {
		Reload_Locked(s);
	}
}

}	// namespace

ShapeSet const * Shroud(void)
{
	ArtState & s = State();
	std::scoped_lock lock(s.Mutex);
	Ensure_Loaded_Locked(s);
	return(s.Shroud.Shape);
}

ShapeSet const * Fog(void)
{
	ArtState & s = State();
	std::scoped_lock lock(s.Mutex);
	Ensure_Loaded_Locked(s);
	return(s.Fog.Shape);
}

unsigned int Digest(void)
{
	ArtState & s = State();
	std::scoped_lock lock(s.Mutex);
	Ensure_Loaded_Locked(s);
	return(s.CombinedDigest);
}

unsigned int Revision(void)
{
	ArtState & s = State();
	std::scoped_lock lock(s.Mutex);
	Ensure_Loaded_Locked(s);
	return(s.RevisionCounter);
}

void Reload(void)
{
	ArtState & s = State();
	std::scoped_lock lock(s.Mutex);
	Reload_Locked(s);
}

}	// namespace ShroudArt
