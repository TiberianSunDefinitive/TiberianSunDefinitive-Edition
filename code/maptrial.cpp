/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "maptrial.h"

#include <cstdio>


void MapTrial::Begin(char const * marker)
{
	if (marker[0] == '\0') {
		return;
	}
	FILE * fp = fopen(marker, "ab");
	if (fp != NULL) {
		fputc(1, fp);
		fclose(fp);
	}
}


void MapTrial::End(char const * marker)
{
	if (marker[0] != '\0') {
		remove(marker);
	}
}


bool MapTrial::Is_Blocked(char const * marker)
{
	if (marker[0] == '\0') {
		return(false);
	}
	FILE * fp = fopen(marker, "rb");
	if (fp == NULL) {
		return(false);
	}
	bool const blocked = fseek(fp, 0, SEEK_END) == 0 && ftell(fp) >= UNFINISHED_MAX;
	fclose(fp);
	return(blocked);
}
