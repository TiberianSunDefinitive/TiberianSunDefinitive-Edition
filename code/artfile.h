/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "ccfile.h"

#include <cstring>


// A file of artwork, which is named and never addressed: a name with a directory in it has no file.
class ArtFileClass : public CCFileClass
{
	public:
		explicit ArtFileClass(char const * filename) : CCFileClass(Art_Name(filename)) {}

		// The name itself, or an empty name, which no file has, when it carries a directory.
		static char const * Art_Name(char const * filename)
		{
			return((filename != NULL && std::strpbrk(filename, "\\/:") == NULL) ? filename : "");
		}
};
