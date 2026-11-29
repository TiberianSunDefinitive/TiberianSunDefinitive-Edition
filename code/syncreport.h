/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class EventClass;

void Print_CRCs(EventClass const * events, int count, unsigned const * crc_ring, unsigned ring_size);
bool Report_Out_Of_Sync(EventClass const * events, int count, unsigned const * crc_ring, unsigned ring_size);
void Sync_Report_Reset(void);

/// Records the 32-frame fingerprint when the frame is due one. Reads the simulation only.
void Sync_Fingerprint_Record(void);

/// The file the latest out-of-sync report of this match was written to; empty when none was.
char const * Sync_Last_Report_Path(void);

bool Sync_Is_Out_Of_Sync(int house_id);
void Sync_Mark_Out_Of_Sync(int house_id);

/// Records which parts of the checksum (SyncParts bits) differ from a house's; zero when the hint cannot tell.
void Sync_Set_Diverged_Parts(int house_id, unsigned int parts);

/// The parts named by the first mismatch of this match as text such as "credits, ore"; empty when none is named.
char const * Sync_Diverged_Parts_Text(void);
