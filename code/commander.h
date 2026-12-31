/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Commander {

bool Available(void);

enum class Phase {IDLE, READING, REVIEW, SAVING, DONE, FAILED};

struct Summary
{
	int Missions = 0;
	int Unlocked = 0;
	int Played = 0;
	int Wins = 0;
	int Kills = 0;
	int GdiWins = 0;
	int NodWins = 0;
};

struct SaveSummary
{
	int Count = 0;
	int TotalFiles = 0;
	std::uint64_t Bytes = 0;
};

// A save the cloud holds that this PC lacks, or has only in an older version.
struct CloudSave
{
	std::string Name;
	std::string Title;		// As the player named it; empty for a copy sent before titles were kept.
	std::uint64_t Time = 0;	// FILETIME ticks.
	std::uint32_t Size = 0;
	bool Replaces = false;	// Restoring it replaces an older file on this PC.
};

struct Services;

// One exchange of the active profile with the cloud. Nothing contacts Epic before Read.
class Session
{
	public:
		Session(void);
		explicit Session(Services services);
		~Session(void);
		// With sign_in the player is asked to sign in to Epic if need be, and an account's backup may join this profile.
		void Read(bool sign_in = false);
		// Sends progress and saves. With merge, better ranks and medals in the cloud also come to this PC.
		// No save file on this PC is changed. One in the cloud that would be replaced without ever having been
		// on this PC is first brought here under a new name.
		void Back_Up(bool merge);
		// Brings the named cloud saves to this PC and merges progress. Sends no save.
		void Restore(std::vector<std::string> const & names);
		void Tick(void);
		Phase State(void) const;
		char const * Message(void) const;
		Summary Local(void) const;
		Summary Remote(void) const;
		bool Has_Remote(void) const;
		SaveSummary Local_Saves(void) const;
		SaveSummary Remote_Saves(void) const;
		bool Has_Remote_Saves(void) const;
		// What Restore can bring back, newest first.
		std::vector<CloudSave> Restorable(void) const;
		// Files a full cloud had no room for.
		int Left_Out(void) const;

	private:
		struct Impl;
		std::unique_ptr<Impl> Data;
};

struct AutoServices
{
	std::function<bool()> Outside;				// No match is running; asked on every pass.
	std::function<bool()> Ready;				// A backup is possible: a linked profile and a helper.
	std::function<bool()> Enabled;				// The player's switch.
	std::function<std::string()> Changes;		// Differs whenever the profile or its saves do.
	std::function<std::unique_ptr<Session>()> Open;
	std::function<void(Session const &)> Saved;
	std::function<void(char const *)> Failed;
	std::function<std::uint64_t()> Now;
};

struct BackupNote
{
	enum class Kind {NONE, RUNNING, DONE, FAILED};

	Kind State = Kind::NONE;
	std::string Text;

	bool operator==(BackupNote const &) const = default;
};

// Backs up in the menus: by itself after a match or a change to the saves, or when asked.
class AutoBackup
{
	public:
		explicit AutoBackup(AutoServices services) : Game(std::move(services)) {}
		void Service(void);
		// Drops a running backup; whatever it had not recorded is sent again next time.
		void Stop(void);
		// Stops and drops all state, for another profile or a change of the switch.
		void Forget(void);
		void Hold(bool hold);
		// Backs up at the next chance, even with the switch off.
		void Ask(void);
		// Starts a backup that is due without waiting for the next look. Is one running?
		bool Flush(void);
		// What to show the player now: progress, or the last result for a while.
		BackupNote Note(void) const;
		// Why the last backup failed, or empty.
		std::string const & Error(void) const {return(Broken);}

	private:
		AutoServices Game;
		std::unique_ptr<Session> Run;
		std::string Seen;
		std::string Broken;
		std::string Finished;
		bool Due = true;
		bool Held = false;
		bool Asked = false;
		bool KeepError = false;
		std::uint64_t ShownUntil = 0;
		std::uint64_t NextLook = 0;
		std::uint64_t RetryAt = 0;
};

void Auto_Backup_Service(void);
// Must run before a match starts and before a save is read or written.
void Auto_Backup_Stop(void);
void Auto_Backup_Forget(void);
// Keeps the backup away while another session talks to the cloud.
void Auto_Backup_Hold(bool hold);
void Auto_Backup_Ask(void);
bool Auto_Backup_Flush(void);
// Always empty during a match.
BackupNote Auto_Backup_Note(void);
std::string Auto_Backup_Error(void);
// Can the active profile use cloud backup?
bool Backup_Linked(void);

}
