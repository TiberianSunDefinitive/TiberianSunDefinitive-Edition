/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A network guest's map identity check (mapdigest.h): when a same-named, same-sized local map counts as
// the host's map, and when it is downloaded instead.

#include "mapdigest.h"

#include <cstdio>
#include <cstring>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static void File_Digest(char const * text, char * out, size_t size)
{
	MapDigest::Format_File_Digest(MapDigest::Fnv1a(text, std::strlen(text)), out, size);
}

int main()
{
	using namespace MapDigest;

	char a[32];
	char b[32];
	char a2[32];
	File_Digest("[Basic]\nName=Arena\n[Credits]\nAmount=10000\n", a, sizeof(a));
	File_Digest("[Basic]\nName=Arena\n[Credits]\nAmount=20000\n", b, sizeof(b));
	File_Digest("[Basic]\nName=Arena\n[Credits]\nAmount=10000\n", a2, sizeof(a2));

	Check(std::strncmp(a, FILE_PREFIX, std::strlen(FILE_PREFIX)) == 0 && std::strlen(a) == 13, "a file digest is FILE- and eight hex digits");
	Check(std::strchr(a, ':') == nullptr && std::strchr(a, ',') == nullptr, "a file digest holds no lobby separator");
	Check(std::strcmp(a, a2) == 0, "the same content gives the same digest on every machine");
	Check(std::strcmp(a, b) != 0, "same-sized content that differs gives another digest");

	// Loose maps without [Digest]: matched on their content only.
	Check(Matches(a, false, "", a2), "an identical digest-less copy is used");
	Check(!Matches(a, false, "", b), "a digest-less copy with other content is downloaded");
	Check(!Matches(PLACEHOLDER, false, "", a2), "a non-official map sent without a digest is never matched on name and size");
	Check(!Matches(a, false, "", ""), "an unreadable local copy is downloaded");

	// Maps with [Digest], and the game's own maps: as before.
	Check(Matches("x2ab0vYHkOqTmk3iN9f1UxM6Zgo=", false, "x2ab0vYHkOqTmk3iN9f1UxM6Zgo=", ""), "equal [Digest] sections match");
	Check(!Matches("x2ab0vYHkOqTmk3iN9f1UxM6Zgo=", false, "Qq7dJ1v0ZZ0bkK8pP0g8yYb5o3E=", ""), "different [Digest] sections do not");
	Check(!Matches(a, false, "Qq7dJ1v0ZZ0bkK8pP0g8yYb5o3E=", a), "a local [Digest] wins over its file digest");
	Check(Matches("", false, "", ""), "a host that sends no digest (generated map, spawner) is trusted");
	Check(Matches(nullptr, false, "", ""), "no digest at all is trusted");
	Check(Matches(PLACEHOLDER, true, "", ""), "an official listed map without [Digest] is used");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
