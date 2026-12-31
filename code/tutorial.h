/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <map>
#include <string>

class INIClass;
class SaveStreamClass;


/// <summary>
/// Case-sensitive string-keyed table of tutorial messages, separated into read-only
/// base entries from TUTORIAL.INI and per-scenario overrides cleared on scenario reset
/// and carried in saves from SaveStamps::Wave_2000 onward.
/// </summary>
class TutorialTextClass
{
	public:
		void Set_Base(std::string const & key, std::string const & text);
		void Clear_Base(void);

		void Set_Override(std::string const & key, std::string const & text);
		void Clear_Overrides(void);

		void Clear(void);

		bool Is_Present(char const * key) const;
		bool Is_Present(std::string const & key) const;

		char const * Find(char const * key) const;
		char const * Find(std::string const & key) const;

		char const * operator[](char const * key) const { return(Find(key)); }
		char const * operator[](std::string const & key) const { return(Find(key)); }

		int Base_Count(void) const { return(static_cast<int>(Base.size())); }
		int Override_Count(void) const { return(static_cast<int>(Overrides.size())); }
		std::map<std::string, std::string> const & Entries(bool overrides = false) const { return(overrides ? Overrides : Base); }

		void Read_Base(INIClass const & ini);
		void Read_Overrides(INIClass const & ini);

		void Serialize(SaveStreamClass & stream);

		template<typename Stream>
		void Serialize_Overrides(Stream & stream)
		{
			int count = static_cast<int>(Overrides.size());
			stream.Serialize(count);

			if (stream.Is_Loading()) {
				Overrides.clear();
				if (count < 0 || count > 100000) {
					stream.Fail();
					return;
				}
				for (int index = 0; index < count; index++) {
					std::string key;
					std::string text;
					stream.Serialize(key);
					stream.Serialize(text);
					if (stream.Was_Error()) {
						return;
					}
					if (!key.empty()) {
						Overrides.emplace(std::move(key), std::move(text));
					}
				}
			} else {
				for (auto const & entry : Overrides) {
					std::string key = entry.first;
					std::string text = entry.second;
					stream.Serialize(key);
					stream.Serialize(text);
				}
			}
		}

	private:
		std::map<std::string, std::string> Base;
		std::map<std::string, std::string> Overrides;
};
