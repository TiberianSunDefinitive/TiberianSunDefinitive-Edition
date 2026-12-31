/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Who is who in the local network lobby. A name belongs to the first key that uses it, until that
// key gives it back or falls silent, and a key is reached only at an address it has named itself.
// Pure: the caller supplies the time and checks the signatures.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace LanRoster {

std::size_t constexpr KEYS_MAX = 1024;
std::size_t constexpr NAMES_MAX = 256;
std::size_t constexpr KEYS_PER_ADDRESS = 64;		// One computer's share of the two tables.
std::size_t constexpr NAMES_PER_ADDRESS = 16;
std::size_t constexpr ADDRESSES_MAX = 32;			// A computer's own addresses.
std::uint32_t constexpr SILENCE_MS = 12000;			// Four heartbeats without a line give the name back.
std::uint32_t constexpr ADDRESS_HOLD_MS = 4000;		// Another address counts once the known one has been quiet this long.
std::uint32_t constexpr CLASH_MS = 4000;			// Two keys that use one name for longer than this are spoken of.
std::uint32_t constexpr REORDER_HOLD_MS = 120;		// How long a gap waits for an overtaken line before moving on.
std::size_t constexpr REORDER_WINDOW = 16;			// At most this many lines held per key.
std::uint32_t constexpr REORDER_SPAN = 32;			// A larger jump flushes at once instead of waiting.
std::size_t constexpr REORDER_KEYS_MAX = 64;		// At most this many keys held at once.

using AddressesType = std::vector<std::uint32_t>;	// Network byte order.

// A line of the lobby, ":name!lan COMMAND first second ...".
struct LineType
{
	std::string Name;
	std::string Command;
	std::string First;
	AddressesType Addresses;		// Those a JOIN names as its sender's own.
};

// This key uses a name that another one holds.
struct ClashType
{
	bool Runs = false;
	bool Told = false;
	std::uint32_t Since = 0;
	std::uint32_t Last = 0;
};

struct EntryType
{
	std::string Key;
	std::string ID;
	std::string Name;						// The name the key holds, or held last.
	bool Holds = false;
	std::uint32_t Number = 0;				// The highest running number heard from it.
	std::uint32_t Heard = 0;
	AddressesType Named;					// The addresses it says are its own,
	std::uint32_t Address = 0;				// and the one of them it is heard from, or 0.
	std::uint32_t AddressHeard = 0;
	std::uint32_t Source = 0;				// The computer whose share it takes from.
	ClashType Clash;
};

enum TakeType {
	TAKE_DROP,			// The line does not count.
	TAKE_LINE,			// The line counts, after the lines put in front of it.
	TAKE_OWN_NAME,		// Another player uses this machine's own name; the line does not count.
};


inline bool Same_Name(std::string const & a, std::string const & b)
{
	return(!a.empty() && _stricmp(a.c_str(), b.c_str()) == 0);
}


// What another machine may send; everything else a lobby hears only from itself.
inline bool Is_Network_Command(std::string const & command)
{
	static char const * const _commands[] = {"JOIN", "PART", "QUIT", "NICK", "KICK", "PRIVMSG", "NOTICE", "LJOIN", "ADMIT", "471", "475"};
	return(std::any_of(std::begin(_commands), std::end(_commands), [&](char const * known) {return(command == known);}));
}


// A computer's addresses as its heartbeat names them: "192.168.1.7,10.0.0.7".
inline std::string Format_Addresses(AddressesType const & addresses)
{
	std::string text;
	for (std::uint32_t const address : addresses) {
		if (!text.empty()) text += ",";
		for (int part = 0; part < 4; part++) text += (part > 0 ? "." : "") + std::to_string(address >> (8 * part) & 255);
	}
	return(text);
}


// Nothing unless all of the text has that form.
inline AddressesType Read_Addresses(std::string_view text)
{
	AddressesType addresses;
	std::uint32_t address = 0;
	std::uint32_t value = 0;
	int digits = 0;
	int part = 0;
	for (std::size_t at = 0; at <= text.size(); at++) {
		char const ch = at < text.size() ? text[at] : ',';
		if (ch >= '0' && ch <= '9') {
			value = value * 10 + static_cast<std::uint32_t>(ch - '0');
			if (++digits > 3 || value > 255) return(AddressesType());
			continue;
		}
		if (digits == 0 || ch != (part < 3 ? '.' : ',')) return(AddressesType());
		address |= value << (8 * part++);
		value = 0;
		digits = 0;
		if (part < 4) continue;
		if (address == 0 || addresses.size() == ADDRESSES_MAX) return(AddressesType());
		addresses.push_back(address);
		address = 0;
		part = 0;
	}
	return(addresses);
}


inline bool Read_Line(std::string const & text, LineType & line)
{
	std::size_t const bang = text.find("!lan ");
	if (text.empty() || text[0] != ':' || bang == std::string::npos || bang < 2 || text.find(' ') < bang) return(false);
	line.Name = text.substr(1, bang - 1);
	std::size_t const start = bang + 5;
	std::size_t const end = text.find(' ', start);
	line.Command = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
	line.First.clear();
	line.Addresses.clear();
	if (end != std::string::npos) {
		std::size_t const from = text.compare(end + 1, 1, ":") == 0 ? end + 2 : end + 1;
		std::size_t const to = text.find(' ', from);
		line.First = text.substr(from, to == std::string::npos ? std::string::npos : to - from);
		if (line.Command == "NICK" && text.size() != end + 1 + line.First.size()) return(false);
		if (line.Command == "JOIN" && to != std::string::npos) line.Addresses = Read_Addresses(std::string_view(text).substr(to + 1));
	}
	return(Is_Network_Command(line.Command));
}


class RosterClass
{
	public:
		// Takes a name for this machine. False while another key holds it.
		bool Take_Own_Name(std::string const & name)
		{
			if (By_Name(name) != nullptr) return(false);
			Forget_Name(name);
			OwnName = name;
			return(true);
		}

		// Is this number above all that the key has sent? A copy that came by another network only
		// shows that an address is in use.
		bool Is_New(std::string const & key, std::uint32_t number, std::uint32_t address, std::uint32_t now)
		{
			EntryType * entry = Find(key);
			if (entry == nullptr || number > entry->Number) return(true);
			if (number == entry->Number) Note_Address(*entry, address, now);
			return(false);
		}

		// Takes a new line whose signature is good. What has to be handled in front of it is added to `before`.
		TakeType Take(std::string const & key, std::string const & id, std::uint32_t number, std::uint32_t address, LineType const & line, std::uint32_t now, std::vector<std::string> & before)
		{
			EntryType * entry = Find(key);
			if (entry == nullptr) {
				if (!Make_Room(address, now)) return(TAKE_DROP);
				Entries.emplace_back();
				entry = &Entries.back();
				entry->Key = key;
				entry->ID = id;
				entry->Heard = now;
				entry->Source = address;
			}
			if (!line.Addresses.empty()) {
				entry->Named = line.Addresses;
				if (!Is_Named(*entry, entry->Address)) entry->Address = 0;
			}
			Note_Address(*entry, address, now);

			bool const leaving = line.Command == "QUIT";
			bool const own = Same_Name(line.Name, OwnName);
			EntryType * const holder = Holder(line.Name);

			// Asked before the number is noted, so that a copy from the key's own address still counts.
			if (!entry->Holds && !leaving && !own && holder == nullptr && !Has_Share(entry->Source)) return(TAKE_DROP);
			entry->Number = number;

			if (own) {
				if (leaving) return(TAKE_DROP);
				if (Clash_Lasts(entry->Clash, now, now)) {
					before.push_back(":lan NOTE :Another player on this network uses the name " + OwnName + " too. If the others do not see you, pick another name.");
				}
				return(TAKE_OWN_NAME);
			}
			if (holder != nullptr && holder != entry) {
				if (!leaving && Clash_Lasts(entry->Clash, holder->Heard, now)) {
					before.push_back(":lan NOTE :Two computers on this network use the name " + holder->Name + ". The one heard first is shown.");
				}
				return(TAKE_DROP);
			}
			if (!entry->Holds) {
				if (leaving) return(TAKE_DROP);
				Give(*entry, line.Name);
			} else if (entry->Name != line.Name) {
				// Its change of name was lost on the way.
				before.push_back(":" + entry->Name + "!lan NICK " + line.Name);
				Give(*entry, line.Name);
			}

			if (leaving) {
				entry->Holds = false;
			} else if (line.Command == "NICK") {
				EntryType const * const other = By_Name(line.First);
				if (line.First.empty() || Same_Name(line.First, OwnName) || (other != nullptr && other != entry)) return(TAKE_DROP);
				Give(*entry, line.First);
			}
			entry->Heard = now;
			return(TAKE_LINE);
		}

		// Gives back the names of keys not heard for a while, as if each had said goodbye.
		void Release_Silent(std::uint32_t now, std::vector<std::string> & lines)
		{
			for (EntryType & entry : Entries) {
				if (!entry.Holds || now - entry.Heard <= SILENCE_MS) continue;
				entry.Holds = false;
				lines.push_back(":" + entry.Name + "!lan QUIT :Timed out");
			}
		}

		// The key that holds a name now.
		EntryType const * By_Name(std::string const & name) const
		{
			for (EntryType const & entry : Entries) if (entry.Holds && Same_Name(name, entry.Name)) return(&entry);
			return(nullptr);
		}

		// The key that holds a name, or held it last: a player whose game has started has left the lobby.
		EntryType const * Last_With(std::string const & name) const
		{
			for (EntryType const & entry : Entries) if (Same_Name(name, entry.Name)) return(&entry);
			return(nullptr);
		}

		EntryType const * By_ID(std::string const & id) const
		{
			for (EntryType const & entry : Entries) if (entry.ID == id) return(&entry);
			return(nullptr);
		}

		// The highest number already taken for this key, or 0 if it has not been heard yet.
		std::uint32_t Last_Number(std::string const & key) const
		{
			for (EntryType const & entry : Entries) if (entry.Key == key) return(entry.Number);
			return(0);
		}

		std::size_t Names(void) const
		{
			return(static_cast<std::size_t>(std::count_if(Entries.begin(), Entries.end(), [](EntryType const & entry) {return(entry.Holds);})));
		}

		std::size_t Keys(void) const {return(Entries.size());}

	private:
		EntryType * Find(std::string const & key)
		{
			for (EntryType & entry : Entries) if (entry.Key == key) return(&entry);
			return(nullptr);
		}

		EntryType * Holder(std::string const & name) {return(const_cast<EntryType *>(By_Name(name)));}

		static bool Is_Named(EntryType const & entry, std::uint32_t address)
		{
			return(std::find(entry.Named.begin(), entry.Named.end(), address) != entry.Named.end());
		}

		// A line counts for an address only when the key has named it. The known one is kept while it is in use.
		static void Note_Address(EntryType & entry, std::uint32_t address, std::uint32_t now)
		{
			if (!Is_Named(entry, address)) return;
			if (entry.Address != 0 && entry.Address != address && now - entry.AddressHeard <= ADDRESS_HOLD_MS) return;
			entry.Address = address;
			entry.AddressHeard = now;
			entry.Source = address;
		}

		// A name is remembered for the last key that held it only.
		void Forget_Name(std::string const & name)
		{
			for (EntryType & entry : Entries) if (Same_Name(name, entry.Name)) entry.Name.clear();
		}

		void Give(EntryType & entry, std::string const & name)
		{
			Forget_Name(name);
			entry.Name = name;
			entry.Holds = true;
			entry.Clash = ClashType();
		}

		// May one more name be held, and one more by this computer?
		bool Has_Share(std::uint32_t source) const
		{
			auto const own = std::count_if(Entries.begin(), Entries.end(), [&](EntryType const & entry) {return(entry.Holds && entry.Source == source);});
			return(Names() < NAMES_MAX && static_cast<std::size_t>(own) < NAMES_PER_ADDRESS);
		}

		// A full table or share forgets the key that has been silent longest, but none that still holds
		// a name or has only just given it back.
		bool Make_Room(std::uint32_t source, std::uint32_t now)
		{
			auto const own = std::count_if(Entries.begin(), Entries.end(), [&](EntryType const & entry) {return(entry.Source == source);});
			bool const share = static_cast<std::size_t>(own) < KEYS_PER_ADDRESS;
			if (share && Entries.size() < KEYS_MAX) return(true);
			auto oldest = Entries.end();
			for (auto it = Entries.begin(); it != Entries.end(); ++it) {
				if (it->Holds || now - it->Heard <= SILENCE_MS || (!share && it->Source != source)) continue;
				if (oldest == Entries.end() || now - it->Heard > now - oldest->Heard) oldest = it;
			}
			if (oldest == Entries.end()) return(false);
			Entries.erase(oldest);
			return(true);
		}

		// Do two keys go on using one name? Said once. A newcomer soon takes another name, and a holder
		// not heard since it began has only left without a word.
		static bool Clash_Lasts(ClashType & clash, std::uint32_t holder_heard, std::uint32_t now)
		{
			if (!clash.Runs || now - clash.Last > SILENCE_MS) clash = {true, false, now, now};
			clash.Last = now;
			if (clash.Told || now - clash.Since <= CLASH_MS || now - holder_heard >= now - clash.Since) return(false);
			clash.Told = true;
			return(true);
		}

		std::string OwnName;
		std::vector<EntryType> Entries;
};


// A signed line waiting briefly so a burst reordered on the wire still reaches the roster in order.
struct PendingLineType
{
	std::string Key;
	std::string ID;
	std::uint32_t Number = 0;
	std::uint32_t Address = 0;
	std::string Text;
	LineType Parts;
};


class OrderClass
{
	public:
		bool Empty(void) const {return(Queues.empty());}

		bool Is_Held(std::string const & key, std::uint32_t number) const
		{
			for (KeyQueueType const & queue : Queues) {
				if (queue.Key != key) continue;
				for (PendingLineType const & item : queue.Held) if (item.Number == number) return(true);
				return(false);
			}
			return(false);
		}

		void Push(PendingLineType line, std::uint32_t known, std::uint32_t now, std::vector<PendingLineType> & ready)
		{
			if (known > 0 && line.Number <= known) return;
			if (known == 0 || (known < UINT32_MAX && line.Number == known + 1)) {
				std::uint32_t next = line.Number;
				std::string const key = line.Key;
				ready.push_back(std::move(line));
				auto const it = Find(key);
				if (it != Queues.end()) Drain(*it, next, now, ready);
				return;
			}
			if (line.Number - known > REORDER_SPAN) {
				auto const it = Find(line.Key);
				if (it != Queues.end()) {
					for (PendingLineType & item : it->Held) if (item.Number < line.Number) ready.push_back(std::move(item));
					Queues.erase(it);
				}
				ready.push_back(std::move(line));
				return;
			}

			auto it = Find(line.Key);
			if (it == Queues.end()) {
				if (Queues.size() >= REORDER_KEYS_MAX) Flush_Oldest(now, ready);
				Queues.push_back({line.Key, now, {}});
				it = Queues.end() - 1;
			}
			auto const pos = std::lower_bound(it->Held.begin(), it->Held.end(), line.Number,
				[](PendingLineType const & item, std::uint32_t number) {return(item.Number < number);});
			if (pos != it->Held.end() && pos->Number == line.Number) return;
			it->Held.insert(pos, std::move(line));
			if (it->Held.size() > REORDER_WINDOW) {
				PendingLineType first = std::move(it->Held.front());
				it->Held.erase(it->Held.begin());
				std::uint32_t const next = first.Number;
				ready.push_back(std::move(first));
				Drain(*it, next, now, ready);
			}
		}

		void Flush_Due(std::uint32_t now, std::vector<PendingLineType> & ready)
		{
			for (std::size_t at = 0; at < Queues.size();) {
				KeyQueueType & queue = Queues[at];
				if (queue.Held.empty()) {
					Queues.erase(Queues.begin() + static_cast<std::ptrdiff_t>(at));
					continue;
				}
				if (now - queue.WaitingSince < REORDER_HOLD_MS) {
					at++;
					continue;
				}
				PendingLineType first = std::move(queue.Held.front());
				queue.Held.erase(queue.Held.begin());
				std::uint32_t const next = first.Number;
				ready.push_back(std::move(first));
				Drain_At(at, next, now, ready);
			}
		}

	private:
		struct KeyQueueType
		{
			std::string Key;
			std::uint32_t WaitingSince = 0;
			std::vector<PendingLineType> Held;
		};

		std::vector<KeyQueueType>::iterator Find(std::string const & key)
		{
			return(std::find_if(Queues.begin(), Queues.end(), [&](KeyQueueType const & queue) {return(queue.Key == key);}));
		}

		void Drain(KeyQueueType & queue, std::uint32_t delivered, std::uint32_t now, std::vector<PendingLineType> & ready)
		{
			std::size_t at = static_cast<std::size_t>(&queue - Queues.data());
			Drain_At(at, delivered, now, ready);
		}

		void Drain_At(std::size_t & at, std::uint32_t delivered, std::uint32_t now, std::vector<PendingLineType> & ready)
		{
			KeyQueueType & queue = Queues[at];
			while (!queue.Held.empty() && queue.Held.front().Number <= delivered) {
				queue.Held.erase(queue.Held.begin());
			}
			while (!queue.Held.empty() && delivered < UINT32_MAX && queue.Held.front().Number == delivered + 1) {
				delivered = queue.Held.front().Number;
				ready.push_back(std::move(queue.Held.front()));
				queue.Held.erase(queue.Held.begin());
			}
			if (queue.Held.empty()) {
				Queues.erase(Queues.begin() + static_cast<std::ptrdiff_t>(at));
			} else {
				queue.WaitingSince = now;
				at++;
			}
		}

		void Flush_Oldest(std::uint32_t now, std::vector<PendingLineType> & ready)
		{
			if (Queues.empty()) return;
			auto oldest = Queues.begin();
			for (auto it = Queues.begin() + 1; it != Queues.end(); ++it) {
				if (now - it->WaitingSince > now - oldest->WaitingSince) oldest = it;
			}
			for (PendingLineType & item : oldest->Held) ready.push_back(std::move(item));
			Queues.erase(oldest);
		}

		std::vector<KeyQueueType> Queues;
};

}
