/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <span>

namespace StockMissions {

// The Tiberian Sun and Firestorm mission maps, so the campaign record can be read without the
// campaign tables, which are only loaded once the rules are.
inline constexpr char const * GdiMaps[] = {
	"GDI1A", "GDI2A", "GDI3A", "GDI3B", "GDI4A", "GDI5A", "GDI5B", "GDI5C", "GDI6A", "GDI6B", "GDI7A", "GDI8A",
	"GDI9A", "GDI9B", "GDI9C", "GDI9D", "GDI10A", "GDI10B", "GDI11A", "GDI12A"
};
inline constexpr char const * NodMaps[] = {
	"NOD1A", "NOD2A", "NOD3A", "NOD3B", "NOD4A", "NOD4B", "NOD5A", "NOD6A", "NOD6B", "NOD6C", "NOD7A", "NOD7B",
	"NOD8A", "NOD9A", "NOD9B", "NOD10A", "NOD11A", "NOD12A", "NOD12B"
};
inline constexpr char const * FsGdiMaps[] = {
	"FSGDI01", "FSGDI02", "FSGDI03", "FSGDI04", "FSGDI05", "FSGDI06", "FSGDI07", "FSGDI08", "FSGDI09"
};
inline constexpr char const * FsNodMaps[] = {
	"FSNOD01", "FSNOD02", "FSNOD03", "FSNOD04", "FSNOD05", "FSNOD06", "FSNOD07", "FSNOD08", "FSNOD09"
};
inline constexpr char const * CampaignNames[4] = {"GDI1", "NOD1", "GDIFS", "NODFS"};

inline constexpr std::span<char const * const> Maps[] = {GdiMaps, NodMaps, FsGdiMaps, FsNodMaps};

}
