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

#include "coord.h"

#include "voc.hh"

class CCINIClass;
class VocClass;

void Init_Vocs(CCINIClass const &ini);
void Free_Vocs(void);

int Sound_Effect(VocType voc, float volume=1, int=0);
// Plays a short repeating sound only when no earlier copy of it is still sounding, so copies never stack.
int Sound_Effect_Single(VocType voc, float volume=1);
int Voice_Sound_Effect(VocType voc, float volume=1);
// Plays a unit's spoken response as heard over the radio, which an ion storm breaks up (ionradio.h).
int Radio_Sound_Effect(VocType voc);
/*
**	What kind of world sound a positional effect is; each kind has its own level in the
**	audio options.
*/
enum WorldSoundKind {
	WORLD_OTHER,
	WORLD_WEAPON,
	WORLD_EXPLOSION,
	WORLD_LIFEFORM		// A Tiberium lifeform: heard only near the view, under effects volume (ambience.h).
};
int Sound_Effect(VocType voc, Coord const & coord, int kind = WORLD_OTHER, char const * context = NULL);
VocClass * VocClass_From_Name(char const * name);
char const * Voc_Name(VocType voc);

/***************************************************************************
**	Controls what special effects may occur on the sound effect.
*/
enum ContextType {
	IN_NOVAR,			// No variation or alterations allowed.
	IN_VAR				// Infantry variance response modification.
};

class VocClass
{
	public:
		VocClass(const char *filename);
		~VocClass(void);

		bool Fill_In(CCINIClass const &ini);

		bool Can_Play(void);
		bool Is_Playing(void);
		int Play(float vol, int var, int pan = 0, int freq_scale_permille = 1000);
		int Play(float vol);
		bool Play_World(Coord const & coord, float trim = 1.0f, char const * context = NULL, bool ambient = false, bool is_explosion = false);	// Through the spatial audio; false if it must go the old way.
		int Play_World_Fallback(Coord const & coord, float trim = 1.0f);	// DirectSound positional path when spatial playback is not used.

		VocType Voc_Type(void);

		// The sound's .AUD image (NULL when it is not loaded) and its level in the sound list.
		void const * Sample_Data(void) const {return(FilePtr);}
		float Rating(void) const {return(Volume);}

		static VocType From_Name(char const * name);
		friend VocClass *VocClass_From_Name(char const * name);
		friend char const * Voc_Name(VocType voc);

	private:
		char 				Name[256];			// Digitized voice file name.
		int	 				Priority;			// Playback priority of this sample.
		float 				Volume;
		const void *		FilePtr;
};
