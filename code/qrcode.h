/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

// Version 5-M QR codes, large enough for a CnCNet room code.
namespace QRCode {

constexpr int MODULES = 37;
constexpr int MARGIN = 4;
constexpr std::size_t TEXT_MAX = 84;

using MatrixType = std::array<std::array<uint8_t, MODULES>, MODULES>;

// Rows of modules, 1 for dark. Empty when the text is empty or longer than TEXT_MAX bytes.
std::optional<MatrixType> Encode(std::string_view text);

// A size x size block of opaque ARGB, black on white with the standard margin. Empty when Encode fails or size is too small.
std::vector<uint32_t> Draw(std::string_view text, int size);

}
