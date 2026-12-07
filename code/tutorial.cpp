/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "tutorial.h"

#include "ini.h"
#include "savestream.h"


namespace {

void Read_Section(INIClass const & ini, std::map<std::string, std::string> & dst)
{
	int const count = ini.Entry_Count("Tutorial");
	for (int index = 0; index < count; index++) {
		char const * const entry = ini.Get_Entry("Tutorial", index);
		if (entry == NULL || entry[0] == '\0') {
			continue;
		}
		std::string value = ini.Get_String("Tutorial", entry, "");
		if (!value.empty()) {
			dst[std::string(entry)] = std::move(value);
		}
	}
}

}


void TutorialTextClass::Set_Base(std::string const & key, std::string const & text)
{
	if (!key.empty()) {
		Base[key] = text;
	}
}


void TutorialTextClass::Clear_Base(void)
{
	Base.clear();
}


void TutorialTextClass::Set_Override(std::string const & key, std::string const & text)
{
	if (!key.empty()) {
		Overrides[key] = text;
	}
}


void TutorialTextClass::Clear_Overrides(void)
{
	Overrides.clear();
}


void TutorialTextClass::Clear(void)
{
	Base.clear();
	Overrides.clear();
}


bool TutorialTextClass::Is_Present(char const * key) const
{
	return(Find(key) != NULL);
}


bool TutorialTextClass::Is_Present(std::string const & key) const
{
	return(Find(key) != NULL);
}


char const * TutorialTextClass::Find(char const * key) const
{
	if (key == NULL || key[0] == '\0') {
		return(NULL);
	}
	return(Find(std::string(key)));
}


char const * TutorialTextClass::Find(std::string const & key) const
{
	if (key.empty()) {
		return(NULL);
	}

	auto over = Overrides.find(key);
	if (over != Overrides.end()) {
		return(over->second.c_str());
	}

	auto base = Base.find(key);
	if (base != Base.end()) {
		return(base->second.c_str());
	}

	return(NULL);
}


void TutorialTextClass::Read_Base(INIClass const & ini)
{
	Clear_Base();
	Read_Section(ini, Base);
}


void TutorialTextClass::Read_Overrides(INIClass const & ini)
{
	Clear_Overrides();
	Read_Section(ini, Overrides);
}


void TutorialTextClass::Serialize(SaveStreamClass & stream)
{
	Serialize_Overrides(stream);
}
