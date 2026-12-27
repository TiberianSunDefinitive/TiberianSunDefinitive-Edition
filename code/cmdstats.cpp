/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/
#include "always.h"

#include "cmdstats.h"

#include "event.h"
#include "globals.h"
#include "house.h"
#include "queue.h"
#include "savestream.h"
#include "stimer.h"

#include <algorithm>
#include <cstring>
#include <vector>


namespace
{
	struct HouseCommands
	{
		unsigned Total = 0;
		int LastFrame = -1;			// Frame of the last command counted.
		unsigned LastKey = 0;		// Its order and target, for grouping one order given to many objects.
		std::vector<unsigned> Minutes;

		void Serialize(SaveStreamClass & stream)
		{
			stream.Serialize(Total);
			stream.Serialize(LastFrame);
			stream.Serialize(LastKey);
			stream.Serialize(Minutes);
		}
	};

	std::vector<HouseCommands> _Houses;		// Indexed by HouseClass::HeapID.

	int const MAX_MINUTES = 24 * 60;		// A day of play; later minutes add to the total only.


	bool Is_Command(int type)
	{
		switch (type) {
			case EventClass::POWERON:
			case EventClass::POWEROFF:
			case EventClass::ALLY:
			case EventClass::MEGAMISSION:
			case EventClass::MEGAMISSION_F:
			case EventClass::IDLE:
			case EventClass::SCATTER:
			case EventClass::DESTRUCT:
			case EventClass::DEPLOY:
			case EventClass::PLACE:
			case EventClass::PRODUCE:
			case EventClass::SUSPEND:
			case EventClass::ABANDON:
			case EventClass::PRIMARY:
			case EventClass::SPECIAL_PLACE:
			case EventClass::REPAIR:
			case EventClass::SELL:
			case EventClass::SELLCELL:
			case EventClass::ARCHIVE:
			case EventClass::BEACON_PLACE:
			case EventClass::BEACON_REMOVE:
			case EventClass::DROP_SET_LZ:
			case EventClass::DROP_MANIFEST:
			case EventClass::REVERSE_MOVE:
			case EventClass::PRONE_HOLD:
			case EventClass::STANCE_SET:
			case EventClass::HORDE_SEND_NOW:
			case EventClass::HORDE_VOTE_HARDER:
			case EventClass::BUILD_QUEUE:
			case EventClass::WALL_PLAN:
			case EventClass::PAVE_PLAN:
			case EventClass::LIGHT_MODE:
			case EventClass::UPGRADE_SELL:
			case EventClass::CLIFF_JUMP:
			case EventClass::DONATE:
			case EventClass::EJECT_PASSENGER:
			case EventClass::FLARE_DROP:
				return(true);

			default:
				return(false);
		}
	}


	unsigned Hash_Bytes(unsigned crc, void const * data, int length)
	{
		unsigned char const * bytes = static_cast<unsigned char const *>(data);
		for (int index = 0; index < length; index++) {
			Add_CRC(&crc, bytes[index]);
		}
		return(crc);
	}


	// An order the client sends once per selected object; returns false for one that stands alone.
	bool Group_Key(EventClass const & event, unsigned & key)
	{
		key = (unsigned)event.Type + 1;
		switch (event.Type) {
			case EventClass::MEGAMISSION:
			case EventClass::MEGAMISSION_F:
				key = Hash_Bytes(key, &event.Data.MegaMission.Mission, sizeof(event.Data.MegaMission.Mission));
				key = Hash_Bytes(key, &event.Data.MegaMission.Target, sizeof(event.Data.MegaMission.Target));
				key = Hash_Bytes(key, &event.Data.MegaMission.Destination, sizeof(event.Data.MegaMission.Destination));
				return(true);

			case EventClass::REVERSE_MOVE:
			case EventClass::CLIFF_JUMP:
				key = Hash_Bytes(key, &event.Data.NavCom.Where, sizeof(event.Data.NavCom.Where));
				return(true);

			case EventClass::PRONE_HOLD:
			case EventClass::STANCE_SET:
			case EventClass::LIGHT_MODE:
				key = Hash_Bytes(key, &event.Data.Stance.IsOn, sizeof(event.Data.Stance.IsOn));
				return(true);

			case EventClass::IDLE:
			case EventClass::SCATTER:
			case EventClass::DEPLOY:
				return(true);

			default:
				return(false);
		}
	}


	HouseCommands const * Find(HouseClass const * house)
	{
		if (house == NULL || house->HeapID < 0 || house->HeapID >= (int)_Houses.size()) {
			return(NULL);
		}
		return(&_Houses[house->HeapID]);
	}
}


void CommandStats::Count(HouseClass const * house, EventClass const & event)
{
	if (house == NULL || house->HeapID < 0 || !Is_Command(event.Type)) {
		return;
	}
	if (house->HeapID >= (int)_Houses.size()) {
		_Houses.resize(house->HeapID + 1);
	}
	HouseCommands & stats = _Houses[house->HeapID];

	unsigned key = 0;
	bool const grouped = Group_Key(event, key);
	if (grouped && stats.LastFrame == Frame && stats.LastKey == key) {
		return;
	}
	stats.LastFrame = Frame;
	stats.LastKey = grouped ? key : 0;
	stats.Total++;

	int const minute = Frame > 0 ? Frame / TICKS_PER_MINUTE : 0;
	if (minute < MAX_MINUTES) {
		if (minute >= (int)stats.Minutes.size()) {
			stats.Minutes.resize(minute + 1, 0);
		}
		stats.Minutes[minute]++;
	}
}


void CommandStats::Clear(void)
{
	_Houses.clear();
}


void CommandStats::Serialize(SaveStreamClass & stream)
{
	stream.Serialize(_Houses);
}


unsigned CommandStats::CRC(void)
{
	unsigned crc = 0;
	for (HouseCommands const & stats : _Houses) {
		Add_CRC(&crc, stats.Total);
		Add_CRC(&crc, (unsigned)stats.LastFrame);
		Add_CRC(&crc, stats.LastKey);
		Add_CRC(&crc, (unsigned)stats.Minutes.size());
	}
	return(crc);
}


unsigned CommandStats::Total(HouseClass const * house)
{
	HouseCommands const * stats = Find(house);
	return(stats != NULL ? stats->Total : 0);
}


int CommandStats::Average_APM(HouseClass const * house)
{
	HouseCommands const * stats = Find(house);
	if (stats == NULL || Frame <= 0) {
		return(0);
	}
	return((int)(((long long)stats->Total * TICKS_PER_MINUTE) / Frame));
}


int CommandStats::Minute_Count(HouseClass const * house)
{
	HouseCommands const * stats = Find(house);
	if (stats == NULL || stats->Total == 0) {
		return(0);
	}
	return(std::min((Frame > 0 ? Frame / TICKS_PER_MINUTE : 0) + 1, MAX_MINUTES));
}


unsigned CommandStats::In_Minute(HouseClass const * house, int minute)
{
	HouseCommands const * stats = Find(house);
	if (stats == NULL || minute < 0 || minute >= (int)stats->Minutes.size()) {
		return(0);
	}
	return(stats->Minutes[minute]);
}
