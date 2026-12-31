/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aimemory.h"

#include "aiseat.h"
#include "aivision.h"
#include "dbgprint.h"
#include "globals.h"
#include "house.h"
#include "session.h"
#include "techno.h"

#include <objidl.h>

#include <algorithm>
#include <utility>
#include <vector>

namespace
{
	constexpr uint32_t MAX_BLOCK_BYTES = 64u * 1024u * 1024u;

	uint32_t LastDigest = 0;

	// Objects by ID while a load reads the block.
	std::vector<std::pair<int, TechnoClass *>> LoadObjects;

	int Slot_Of(HouseClass const * house)
	{
		return(house != NULL ? (int)house->HeapID : -1);
	}

	bool Has_Slot(HouseClass const * house)
	{
		int const slot = Slot_Of(house);
		return(slot >= 0 && slot < AIVision::HOUSE_SLOTS);
	}

	// The ground seen (GRND) and the ground a scout was sent to (SENT): sector index and full frame, nonzero only.
	template<bool Sent>
	void Write_Sectors(HouseClass const * house, AIBlock::Writer & out)
	{
		int const slot = Slot_Of(house);
		std::vector<std::pair<int, int>> sectors;
		for (int sector = 0; sector < AIVision::Sector_Count(); sector++) {
			int const frame = Sent ? AIVision::Sector_Sent(slot, sector) : AIVision::Sector_Seen(slot, sector);
			if (frame >= 0) {
				sectors.emplace_back(sector, frame);
			}
		}
		AIBlock::Put_Pairs(out, sectors);
	}

	template<bool Sent>
	void Read_Sectors(HouseClass * house, AIBlock::Reader & in)
	{
		int const slot = Slot_Of(house);
		std::vector<std::pair<int, int>> sectors;
		AIBlock::Get_Pairs(in, sectors);
		for (auto const & [sector, frame] : sectors) {
			if (Sent) {
				AIVision::Restore_Sector(slot, sector, AIVision::Sector_Seen(slot, sector), frame);
			} else {
				AIVision::Restore_Sector(slot, sector, frame, AIVision::Sector_Sent(slot, sector));
			}
		}
	}

	template<bool Sent>
	void Clear_Sectors(HouseClass * house)
	{
		int const slot = Slot_Of(house);
		for (int sector = 0; sector < AIVision::Sector_Count(); sector++) {
			int const seen = AIVision::Sector_Seen(slot, sector);
			int const sent = AIVision::Sector_Sent(slot, sector);
			if (Sent ? sent >= 0 : seen >= 0) {
				AIVision::Restore_Sector(slot, sector, Sent ? seen : -1, Sent ? -1 : sent);
			}
		}
	}

	uint32_t Digest_Ground(HouseClass const * house) { return(AIVision::Digest_Seen(Slot_Of(house))); }
	uint32_t Digest_Sent(HouseClass const * house) { return(AIVision::Digest_Sent(Slot_Of(house))); }

	// The objects the house saw lately (UNIT): object ID and the full frame of the last sighting, by ID.
	void Write_Marks(HouseClass const * house, AIBlock::Writer & out)
	{
		int const slot = Slot_Of(house);
		std::vector<std::pair<int, int>> marks;
		for (int index = 0; index < Technos.Count(); index++) {
			int const frame = AIVision::Mark_Frame(Technos[index], slot);
			if (frame >= 0) {
				marks.emplace_back(Technos[index]->ID, frame);
			}
		}
		std::sort(marks.begin(), marks.end());
		AIBlock::Put_Pairs(out, marks);
	}

	void Read_Marks(HouseClass * house, AIBlock::Reader & in)
	{
		std::vector<std::pair<int, int>> marks;
		AIBlock::Get_Pairs(in, marks);
		for (auto const & [id, frame] : marks) {
			AIVision::Restore_Mark(AIMemory::Techno_By_ID(id), Slot_Of(house), frame);
		}
	}

	void Clear_Marks(HouseClass * house)
	{
		for (int index = 0; index < Technos.Count(); index++) {
			AIVision::Restore_Mark(Technos[index], Slot_Of(house), -1);
		}
	}

	uint32_t Digest_Marks(HouseClass const * house) { return(AIVision::Digest_Marks(Slot_Of(house))); }

	// The structures the house has ever seen (BLDG): object IDs, ascending.
	void Write_Ever_Seen(HouseClass const * house, AIBlock::Writer & out)
	{
		int const slot = Slot_Of(house);
		std::vector<int> ids;
		for (int index = 0; index < Technos.Count(); index++) {
			if (AIVision::Mark_Ever_Seen(Technos[index], slot)) {
				ids.push_back(Technos[index]->ID);
			}
		}
		std::sort(ids.begin(), ids.end());
		AIBlock::Put_Keys(out, ids);
	}

	void Read_Ever_Seen(HouseClass * house, AIBlock::Reader & in)
	{
		std::vector<int> ids;
		AIBlock::Get_Keys(in, ids);
		for (int id : ids) {
			AIVision::Restore_Ever_Seen(AIMemory::Techno_By_ID(id), Slot_Of(house), true);
		}
	}

	void Clear_Ever_Seen(HouseClass * house)
	{
		for (int index = 0; index < Technos.Count(); index++) {
			AIVision::Restore_Ever_Seen(Technos[index], Slot_Of(house), false);
		}
	}

	uint32_t Digest_Ever_Seen(HouseClass const * house) { return(AIVision::Digest_Ever_Seen(Slot_Of(house))); }

	std::vector<AIMemory::RecordType> & Records(void)
	{
		static std::vector<AIMemory::RecordType> records = [] {
			std::vector<AIMemory::RecordType> list = {
				{ AIBlock::Tag('B', 'L', 'D', 'G'), Write_Ever_Seen, Read_Ever_Seen, Clear_Ever_Seen, Digest_Ever_Seen, false, true },
				{ AIBlock::Tag('G', 'R', 'N', 'D'), Write_Sectors<false>, Read_Sectors<false>, Clear_Sectors<false>, Digest_Ground, false, true },
				{ AIBlock::Tag('S', 'E', 'N', 'T'), Write_Sectors<true>, Read_Sectors<true>, Clear_Sectors<true>, Digest_Sent, false, true },
				{ AIBlock::Tag('U', 'N', 'I', 'T'), Write_Marks, Read_Marks, Clear_Marks, Digest_Marks, false, true },
			};
			std::sort(list.begin(), list.end(), [](AIMemory::RecordType const & a, AIMemory::RecordType const & b) {
				return(a.Tag < b.Tag);
			});
			return(list);
		}();
		return(records);
	}

	void Sort_Records(void)
	{
		std::sort(Records().begin(), Records().end(), [](AIMemory::RecordType const & a, AIMemory::RecordType const & b) {
			return(a.Tag < b.Tag);
		});
	}

	AIMemory::RecordType const * Find_Record(uint32_t tag)
	{
		for (AIMemory::RecordType const & record : Records()) {
			if (record.Tag == tag) {
				return(&record);
			}
		}
		return(NULL);
	}

	// Every registered record of every house with a slot, in tag order.
	void Clear_All(void)
	{
		Sort_Records();
		for (int index = 0; index < Houses.Count(); index++) {
			if (Has_Slot(Houses[index])) {
				for (AIMemory::RecordType const & record : Records()) {
					record.Clear(Houses[index]);
				}
			}
		}
	}
}

void AIMemory::Reset(void)
{
	Clear_All();
	AIVision::Rebuild_Digests();
}

bool AIMemory::Register(RecordType const & record)
{
	if (Find_Record(record.Tag) != NULL || record.Write == NULL || record.Read == NULL || record.Clear == NULL || record.Digest == NULL) {
		return(false);
	}
	Records().push_back(record);
	Sort_Records();
	return(true);
}

TechnoClass * AIMemory::Techno_By_ID(int id)
{
	auto const found = std::lower_bound(LoadObjects.begin(), LoadObjects.end(), std::make_pair(id, (TechnoClass *)NULL),
		[](std::pair<int, TechnoClass *> const & a, std::pair<int, TechnoClass *> const & b) { return(a.first < b.first); });
	if (found == LoadObjects.end() || found->first != id) {
		return(NULL);
	}
	return(found->second);
}

bool AIMemory::Save(IStream * stream)
{
	if (stream == NULL) {
		return(false);
	}
	Sort_Records();
	AIBlock::Writer out;
	out.Put(AIBlock::MAGIC);
	out.Put(AIBlock::VERSION);
	size_t const houses_at = out.Bytes.size();
	out.Put(0);
	uint32_t houses = 0;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * house = Houses[index];
		if (!Has_Slot(house)) {
			continue;
		}
		out.Put_Int(Slot_Of(house));
		out.Put((uint32_t)Records().size());
		for (RecordType const & record : Records()) {
			size_t const at = out.Begin_Record(record.Tag);
			record.Write(house, out);
			out.End_Record(at);
		}
		houses++;
	}
	out.Patch(houses_at, houses);

	uint32_t const size = (uint32_t)out.Bytes.size();
	if (FAILED(stream->Write(&size, sizeof(size), NULL)) || FAILED(stream->Write(out.Bytes.data(), size, NULL))) {
		return(false);
	}
	DebugString("[AI] memory saved: %u houses, %u bytes\n", houses, size);
	return(true);
}

bool AIMemory::Load(IStream * stream)
{
	if (stream == NULL) {
		return(false);
	}
	uint32_t size = 0;
	ULONG got = 0;
	if (FAILED(stream->Read(&size, sizeof(size), &got)) || got != sizeof(size) || size > MAX_BLOCK_BYTES) {
		return(false);
	}
	std::vector<unsigned char> bytes(size);
	if (size > 0 && (FAILED(stream->Read(bytes.data(), size, &got)) || got != size)) {
		return(false);
	}

	Sort_Records();
	LoadObjects.clear();
	for (int index = 0; index < Technos.Count(); index++) {
		if (Technos[index] != NULL) {
			LoadObjects.emplace_back(Technos[index]->ID, Technos[index]);
		}
	}
	std::sort(LoadObjects.begin(), LoadObjects.end(), [](std::pair<int, TechnoClass *> const & a, std::pair<int, TechnoClass *> const & b) {
		return(a.first < b.first);
	});

	Clear_All();

	AIBlock::Reader in(bytes.data(), bytes.size());
	uint32_t magic = 0;
	uint32_t version = 0;
	uint32_t houses = 0;
	bool ok = in.Get(magic) && in.Get(version) && in.Get(houses) && magic == AIBlock::MAGIC && version == AIBlock::VERSION;
	uint32_t read = 0;
	for (uint32_t house_index = 0; ok && house_index < houses; house_index++) {
		int slot = -1;
		uint32_t records = 0;
		if (!in.Get_Int(slot) || !in.Get(records)) {
			ok = false;
			break;
		}
		HouseClass * house = (slot >= 0 && slot < Houses.Count()) ? Houses[slot] : NULL;
		ok = AIBlock::For_Each_Record(in, records, [&](uint32_t tag, AIBlock::Reader & body) {
			RecordType const * record = Find_Record(tag);
			if (record != NULL && house != NULL && Has_Slot(house)
				&& AISeat::Restores_Record(house->AISeat, house->Is_Human_Player(), Session.Type == GAME_NORMAL, record->Humans, record->Campaign)) {
				record->Read(house, body);
				read++;
			}
		});
	}

	LoadObjects.clear();
	AIVision::Rebuild_Digests();
	DebugString("[AI] memory loaded: %u houses, %u records, %u bytes%s\n", houses, read, size, ok ? "" : " (block cut short)");
	return(ok);
}

uint32_t AIMemory::Digest(void)
{
	uint32_t digest = 0;
	bool any = false;
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * house = Houses[index];
		if (!Has_Slot(house)) {
			continue;
		}
		uint32_t part = AIBlock::Mix(AIBlock::Mix(0, (uint32_t)index), (uint32_t)house->AISeat);
		bool filled = house->AISeat != 0;
		for (RecordType const & record : Records()) {
			uint32_t const value = record.Digest(house);
			if (record.Humans && value == 0) {
				continue;
			}
			filled = filled || value != 0;
			part = AIBlock::Mix(part, value);
		}
		if (filled) {
			digest = AIBlock::Mix(digest, part);
			any = true;
		}
	}
	if (any && digest == 0) {
		digest = 1;
	}
	LastDigest = digest;
	return(digest);
}

uint32_t AIMemory::Last_Digest(void)
{
	return(LastDigest);
}
