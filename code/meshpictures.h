/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

/*
 * Pure bookkeeping of the pictures on the graphics card that several 3D models wear: each is there once, whoever brought it, and goes with
 * its last user. Makes and destroys nothing itself. Unit-tested standalone.
 */
namespace GpuMeshPictures {

// What makes two pictures the same: every byte of them, all their smaller levels among these.
struct Key
{
	uint64_t Hash[2] = {};
	int Width = 0;
	int Height = 0;
	int Format = 0;

	bool operator==(Key const &) const = default;
};

int const NONE = -1;

class Store
{
public:
	// The number of the texture that shows this picture, with one user more; NONE when there is none.
	int Take(Key const & key)
	{
		for (Entry & e : Entries) {
			if (e.What == key) {
				++e.Users;
				return e.Texture;
			}
		}
		return NONE;
	}

	// One that was just made, for its first user.
	void Add(Key const & key, int texture, size_t bytes)
	{
		Entries.push_back({ key, texture, 1u, bytes });
		Held += bytes;
	}

	// One user less. The bytes that are free now, for the last one, who has to destroy the texture; else 0.
	size_t Give_Back(int texture)
	{
		auto const it = std::find_if(Entries.begin(), Entries.end(), [texture](Entry const & e) { return e.Texture == texture; });
		if (it == Entries.end() || --it->Users != 0u) {
			return 0u;
		}
		size_t const bytes = it->Bytes;
		Held -= bytes;
		*it = Entries.back();
		Entries.pop_back();
		return bytes;
	}

	size_t Count(void) const { return Entries.size(); }
	size_t Bytes(void) const { return Held; }

	size_t Users(void) const
	{
		size_t users = 0u;
		for (Entry const & e : Entries) users += e.Users;
		return users;
	}

	// What the same models would take besides, each with pictures of its own.
	size_t Saved(void) const
	{
		size_t bytes = 0u;
		for (Entry const & e : Entries) bytes += (e.Users - 1u) * e.Bytes;
		return bytes;
	}

private:
	struct Entry
	{
		Key What;
		int Texture = NONE;
		size_t Users = 0u;
		size_t Bytes = 0u;
	};

	std::vector<Entry> Entries;
	size_t Held = 0u;
};

}	// namespace GpuMeshPictures
