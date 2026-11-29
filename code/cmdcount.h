/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Frame info packets carry the sender's running command count in 16 bits, so it wraps after 65535
 * commands. The receiver keeps a 32 bit count and widens each packet's value against it.
 */

namespace CommandCount {

/// Returns the receiver's count after hearing a packet's 16 bit count. A value that is behind the
/// known count, as a late or repeated packet is, leaves it unchanged; one ahead by up to 32767
/// moves it forward across the wrap.
inline unsigned int Widen(unsigned int known, unsigned short wire)
{
	short const ahead = static_cast<short>(static_cast<unsigned short>(wire - static_cast<unsigned short>(known)));
	if (ahead > 0) {
		return(known + static_cast<unsigned int>(ahead));
	}
	return(known);
}

}
