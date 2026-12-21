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

/* $Header: /CounterStrike/INTRO.CPP 1     3/03/97 10:24a Joe_bostic $ */
/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                    File Name : INTRO.H                                                      *
 *                                                                                             *
 *                   Programmer : Barry W. Green                                               *
 *                                                                                             *
 *                   Start Date : May 8, 1995                                                  *
 *                                                                                             *
 *                  Last Update : May 8, 1995  [BWG]                                           *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "always.h"

#include "intro.h"

#include "campaign.h"
#include "campaignintro.h"
#include "ccfile.h"
#include "mixfile.h"
#include "movie.h"

#include <cstdio>


/***********************************************************************************************
 * Choose_Side -- play the introduction movies, select house                                   *
 *                                                                                             *
 * INPUT:   side  -- the side whose intro to play, as its disc number.                         *
 *                                                                                             *
 * OUTPUT:  none                                                                               *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   5/08/1995 BWG : Created.                                                                  *
 *=============================================================================================*/
void Choose_Side(int side)
{
	Play_Movie(Side_Intro(side));
}


/// <summary>
/// Names a side's campaign intro. Each side's intro was INTRO.VQA on its own disc, so an
/// installation holding both discs' movies finds only GDI's under that name. The intro inside
/// each disc's movie mix is given a name of its own, INTR0.VQA for GDI and INTR1.VQA for Nod,
/// unless a loose or mixed file already goes by it.
/// </summary>
char const * Side_Intro(int side)
{
	static char _names[2][16];
	if (side < 0 || side > 1) return("INTRO.VQA");
	char * name = _names[side];
	std::snprintf(name, 16, "INTR%d.VQA", side);
	if (!CCFileClass(name).Is_Available()) {
		MixFileClass::Alias(name, side == 0 ? "MOVIES01.MIX" : "MOVIES02.MIX", "INTRO.VQA");
	}
	return(CCFileClass(name).Is_Available() ? name : "INTRO.VQA");
}


char const * Campaign_Intro_Movie(CampaignClass const * campaign)
{
	if (campaign == NULL) {
		return(NULL);
	}
	static std::string _custom;
	_custom = CampaignIntro::Normalize_Movie_Name(campaign->IntroMovie);
	bool const custom_available = !_custom.empty() && Movie_Is_Available(_custom.c_str());
	char const * fallback = CampaignIntro::Eligible_For_CD_Fallback(campaign->CDNumber) ? Side_Intro(campaign->CDNumber) : NULL;
	return(CampaignIntro::Select_Campaign_Intro(_custom.c_str(), custom_available, campaign->CDNumber, fallback));
}


void Play_Campaign_Intro(CampaignClass const * campaign)
{
	if (char const * movie = Campaign_Intro_Movie(campaign)) {
		Play_Movie(movie);
	}
}


void Play_Menu_Intros(void)
{
	char const * side0 = Side_Intro(0);
	char const * side1 = Side_Intro(1);
	char const * queue[2] = {};
	int const count = CampaignIntro::Collect_Menu_Intros(
		side0, Movie_Is_Available(side0),
		side1, Movie_Is_Available(side1),
		queue);
	for (int i = 0; i < count; i++) {
		Play_Movie(queue[i]);
	}
}
