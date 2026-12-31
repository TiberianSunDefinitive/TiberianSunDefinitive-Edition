/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "commanderrecord.h"
#include "commanderbinding.h"
#include "stockmissions.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

using namespace Commander;
namespace fs = std::filesystem;

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error("Failed at line " + std::to_string(__LINE__) + ": " #condition); } while (0)


std::wstring Decode_Hex_Path(std::string_view hex)
{
	constexpr std::string_view HEX = "0123456789abcdef";
	std::string utf8;
	CHECK((hex.size() % 2) == 0);
	for (std::size_t i = 0; i < hex.size(); i += 2) {
		auto const hi = HEX.find(hex[i]);
		auto const lo = HEX.find(hex[i + 1]);
		CHECK(hi != HEX.npos && lo != HEX.npos);
		utf8.push_back(static_cast<char>(hi * 16 + lo));
	}
	int const wide = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
	CHECK(wide > 0);
	std::wstring out(static_cast<std::size_t>(wide), L'\0');
	CHECK(MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), out.data(), wide) == wide);
	return(out);
}


struct Fixture
{
	struct Pipe : P2P::ProfilePipeInterface
	{
		explicit Pipe(Fixture & owner) : Host(owner), Reply(owner.Notice ? "SIGNIN" : owner.Ready()) {}
		void Tick(void) override {}
		bool Failed(void) const override {return(Host.Lost);}

		bool Receive(std::string & line) override
		{
			if (Reply.empty() || Host.Silent) return(false);
			line = std::exchange(Reply, std::string());
			if (line == "SIGNIN") Reply = Host.Ready();
			return(true);
		}

		bool Send(std::string_view line) override
		{
			Host.Commands.emplace_back(line);
			CHECK(Reply.empty());
			if (line == "FORGET") {
				++Host.Forgets;
				Reply = "FORGOTTEN";
			} else if (line == "READ") {
				Reply = Host.Cloud;
			} else if (line.starts_with("WRITE ")) {
				Reply = "ERROR STORAGE";
				if (++Host.Writes != Host.FailWrite) {
					Host.Cloud = "PROFILE " + std::string(line.substr(6));
					Reply = "SAVED";
				}
			} else if (line.starts_with("UNLOCK ")) {
				Reply = Host.FailUnlock ? "ERROR UNLOCK" : "UNLOCKED";
			} else if (line.starts_with("STATS ")) {
				Reply = Host.FailStats ? "ERROR STATS" : "STORED";
			} else if (line.starts_with("UPLOAD ")) {
				auto const rest = line.substr(7);
				auto const sp = rest.find(' ');
				CHECK(sp != rest.npos);
				std::string const name(rest.substr(0, sp));
				std::wstring const local = Decode_Hex_Path(rest.substr(sp + 1));
				CHECK(fs::path(local).is_absolute());
				std::ifstream in(fs::path(local), std::ios::binary);
				CHECK(static_cast<bool>(in));
				std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
				if (name.starts_with("S_") && Host.Meanwhile) std::exchange(Host.Meanwhile, nullptr)();
				auto const stored = Host.StoredSizes.contains(name) ? Host.StoredSizes[name] : static_cast<std::uint32_t>(bytes.size());
				Host.CloudFiles[name] = std::move(bytes);
				++Host.Uploads;
				Reply = "UPLOADED " + std::to_string(stored);
			} else if (line.starts_with("DELETE ")) {
				std::string const name(line.substr(7));
				CHECK(Host.CloudFiles.contains(name));
				CHECK(Host.CloudFiles["OpenTSSavesV1.dat"].find("F " + name.substr(2) + " ") == std::string::npos);
				++Host.Deletes;
				if (!Host.RefuseDelete) Host.CloudFiles.erase(name);
				Reply = Host.RefuseDelete ? "KEPT" : "DELETED";
			} else if (line.starts_with("DOWNLOAD ")) {
				auto const rest = line.substr(9);
				auto const sp = rest.find(' ');
				CHECK(sp != rest.npos);
				std::string const name(rest.substr(0, sp));
				std::wstring const local = Decode_Hex_Path(rest.substr(sp + 1));
				CHECK(fs::path(local).is_absolute());
				auto const it = Host.CloudFiles.find(name);
				if (it == Host.CloudFiles.end()) {
					Reply = "MISSING";
				} else {
					std::ofstream out(fs::path(local), std::ios::binary | std::ios::trunc);
					CHECK(static_cast<bool>(out));
					std::string data = it->second;
					if (Host.CorruptDownload && name != "OpenTSSavesV1.dat") data[0] ^= 0xFF;
					out.write(data.data(), static_cast<std::streamsize>(data.size()));
					out.close();
					++Host.Downloads;
					Reply = "DOWNLOADED";
				}
			} else {
				return(false);
			}
			return(true);
		}

		Fixture & Host;
		std::string Reply;
	};

	Fixture()
	{
		static int serial = 0;
		Path = fs::temp_directory_path() / ("OpenTSCommander-" + std::to_string(GetCurrentProcessId()) + "-"
			+ std::to_string(GetTickCount64()) + "-" + std::to_string(++serial));
		CHECK(fs::create_directory(Path));
		CHECK(fs::create_directory(Path / "Alice"));
		CHECK(fs::create_directory(Path / "Bob"));
	}

	~Fixture()
	{
		std::error_code error;
		fs::remove_all(Path, error);
	}

	std::string Ready(void) const {return("READY " + Id + (Epic ? " EPIC" : ""));}

	Services Game(std::string name = "Alice", std::string saves_dir = "")
	{
		return {Path.string() + "\\", name, [this]() {return(Active);},
			[this](Record & r) {r = Local; return(true);},
			[this](Record const & r) {
				++Restores;
				if (FailRestore) return(false);
				if (MissingContent) return(true);
				Local.Ranks = r.Ranks;
				Local.Medals = r.Medals;
				return(true);
			},
			[this](bool sign_in) {++Opened; Asked = sign_in; return(std::make_unique<Pipe>(*this));},
			[this]() {return(Now);},
			saves_dir,
			[](std::string const & file) {return("Title of " + file);},
			[this](bool epic) {Account = epic;}};
	}

	fs::path Path;
	std::string Id = std::string(32, '1');
	bool Epic = false;
	bool Notice = false;
	bool Asked = false;
	int Forgets = 0;
	bool Account = false;
	std::string Cloud = "EMPTY";
	std::map<std::string, std::string> CloudFiles;
	std::map<std::string, std::uint32_t> StoredSizes;	// What the helper claims a file takes in the cloud.
	bool RefuseDelete = false;
	std::function<void()> Meanwhile;	// What another PC does during the next save upload.
	int Deletes = 0;
	std::vector<std::string> Commands;
	Record Local;
	int Opened = 0;
	int Restores = 0;
	int Writes = 0;
	int Uploads = 0;
	int Downloads = 0;
	int FailWrite = 0;
	bool FailUnlock = false;
	bool FailStats = false;
	bool FailRestore = false;
	bool CorruptDownload = false;
	bool MissingContent = false;
	bool Active = true;
	bool Lost = false;
	bool Silent = false;
	std::uint64_t Now = 0;
};


void Pump(Session & session, Phase expected)
{
	for (int i = 0; i < 4000 && (session.State() == Phase::READING || session.State() == Phase::SAVING); ++i) {
		session.Tick();
	}
	if (session.State() != expected) throw std::runtime_error(session.Message());
}


void Sync(Fixture & f, Phase end = Phase::DONE)
{
	Session s(f.Game());
	s.Read();
	Pump(s, Phase::REVIEW);
	s.Back_Up(true);
	Pump(s, end);
}


void Test_Format(void)
{
	std::string const key(32, 'b');
	Record r;
	r.Totals = {10, 5, 100, 3, 2};
	r.Medals = {"ACH_NOD_INITIATE", "ACH_GDI_FIRST_BLOOD"};
	for (auto const & maps : StockMissions::Maps) {
		for (auto map : maps) r.Ranks.emplace(map, 2);
	}
	auto wire = Encode(r, key);
	CHECK(r.Ranks.size() == 57 && !wire.empty() && Decode(wire, key) == r);
	CHECK(!Decode(wire, std::string(32, 'c')));
	CHECK(!Decode(wire + "00", key) && !Decode(wire + "f", key) && !Decode("GG", key));
	CHECK(!Decode(wire + "4d20474449314120320a", key)); // Duplicate mission.
	CHECK(!Decode(std::string(32770, '1'), key));
	CHECK(Encode(r, std::string(32, '0')).empty());
	r.Ranks["GDI1A"] = 3;
	CHECK(!r.Valid());
	r.Ranks = {{"UserMap", 1}};
	CHECK(!r.Valid());
	r.Ranks.clear();
	r.Medals.insert("ACH_MOD_PROFILE_NAME");
	CHECK(Encode(r, key).empty());
	r.Medals.clear();
	r.Totals[1] = 11;
	CHECK(!r.Valid());
	r.Totals = {1, 1, -1, 0, 1};
	CHECK(!r.Valid());
}


void Test_Consent(void)
{
	Fixture f;
	{
		Session preview(f.Game());
		preview.Back_Up(true);
		preview.Tick();
		CHECK(preview.State() == Phase::IDLE && !f.Opened);
		preview.Read();
		Pump(preview, Phase::REVIEW);
		CHECK(!preview.Has_Remote() && f.Commands.size() == 1 && f.Commands.front() == "READ");
		Session concurrent(f.Game("Bob"));
		concurrent.Read();
		Pump(concurrent, Phase::FAILED);
		CHECK(f.Opened == 1);
	}
	CHECK(!fs::exists(f.Path / "OnlineCommander.dat") && !fs::exists(f.Path / "OnlineCommander.dat.lock"));
	Session expiry(f.Game("Bob"));
	expiry.Read();
	Pump(expiry, Phase::REVIEW);
	f.Now += 180000;
	expiry.Back_Up(true);
	Pump(expiry, Phase::FAILED);

	Session changed(f.Game());
	changed.Read();
	Pump(changed, Phase::REVIEW);
	f.Local.Ranks["GDI1A"] = 0;
	changed.Back_Up(true);
	Pump(changed, Phase::FAILED);

	Session stale(f.Game());
	stale.Read();
	Pump(stale, Phase::REVIEW);
	f.Cloud = "PROFILE " + Encode({}, std::string(32, 'a'));
	stale.Back_Up(true);
	Pump(stale, Phase::FAILED);
	Session foreign(f.Game());
	foreign.Read();
	Pump(foreign, Phase::FAILED);
	CHECK(!foreign.Has_Remote());
	f.Cloud = "ERROR STORAGE";
	Session error(f.Game());
	error.Read();
	Pump(error, Phase::FAILED);
	f.Cloud = "EMPTY";
	Session switched(f.Game());
	switched.Read();
	Pump(switched, Phase::REVIEW);
	switched.Back_Up(true);
	f.Active = false;
	Pump(switched, Phase::FAILED);
	CHECK(!f.Writes && !f.Restores && !fs::exists(f.Path / "OnlineCommander.dat"));
	CHECK(std::ranges::all_of(f.Commands, [](auto const & command) {return(command == "READ");}));
}


void Test_Retry(void)
{
	Fixture f;
	f.Local.Totals = {7, 5, 300, 3, 2};
	f.Local.Medals = {
		"ACH_EGG_CRATE_HUNTER", "ACH_EGG_GHOST_TRAIN", "ACH_EGG_JOYRIDE", "ACH_EGG_SHELL_VOICE",
		"ACH_EGG_SUBTERRANEAN", "ACH_EGG_TIB_CHAIN", "ACH_EGG_VEINHOLE_SLAYER", "ACH_EGG_VISCEROID_MERGE",
		"ACH_EGG_WEED_HARVEST", "ACH_FEAT_BRIDGE_DROP", "ACH_FEAT_CARRYALL_DROP", "ACH_FEAT_CHEM_MISSILE",
		"ACH_FEAT_CLUSTER_SWEEP", "ACH_FEAT_CONYARD_THEFT", "ACH_FEAT_DAVID_GOLIATH", "ACH_FEAT_DROP_POD",
		"ACH_FEAT_EMP_SURGE"
	};
	f.FailWrite = 1;
	Sync(f, Phase::FAILED);
	CHECK(f.Cloud == "EMPTY" && f.Commands.size() == 3 && f.Commands.back().starts_with("WRITE "));

	// Portal achievement/stat errors do not block saving the cloud profile file.
	f.FailUnlock = true;
	f.Commands.clear();
	Sync(f, Phase::DONE);
	CHECK(f.Cloud.starts_with("PROFILE ") && f.Commands.size() == 4);
	CHECK(f.Commands[2].starts_with("WRITE ") && f.Commands[3].starts_with("UNLOCK "));
	CHECK(std::ranges::count(f.Commands[3], ' ') == 16);

	f.FailUnlock = false;
	f.FailStats = true;
	f.Local.Totals[0] = 8;
	f.Local.Medals.insert("ACH_GDI_FIRST_BLOOD");
	f.Commands.clear();
	Sync(f, Phase::DONE);
	CHECK(f.Commands.size() == 5 && f.Commands[2].starts_with("WRITE "));
	CHECK(f.Commands[3] == "UNLOCK ACH_GDI_FIRST_BLOOD" && f.Commands[4] == "STATS 8 5 300 3 2");

	f.FailStats = false;
	f.Commands.clear();
	Sync(f);
	CHECK(f.Commands.size() == 2 && f.Commands[0] == "READ" && f.Commands[1] == "READ");
}


void Test_Merge(void)
{
	Fixture f;
	f.Local.Totals = {7, 5, 300, 3, 2};
	f.Local.Medals = {"ACH_NOD_INITIATE"};
	f.Local.Ranks = {{"GDI1A", 2}, {"NOD1A", 0}};
	Sync(f);
	f.Commands.clear();
	f.Local.Totals = {8, 4, 200, 3, 1};
	f.Local.Medals = {"ACH_GDI_FIRST_BLOOD"};
	f.Local.Ranks = {{"GDI1A", 1}, {"NOD1A", 1}};
	f.FailRestore = true;
	Sync(f, Phase::FAILED);
	CHECK(f.Commands.size() == 5 && f.Commands[2].starts_with("WRITE "));
	CHECK(f.Commands[3] == "UNLOCK ACH_GDI_FIRST_BLOOD" && f.Commands[4] == "STATS 8 5 300 3 2");
	f.FailRestore = false;
	f.MissingContent = true;
	Sync(f, Phase::FAILED);
	f.MissingContent = false;
	f.Commands.clear();
	Sync(f);
	CHECK(f.Commands.size() == 2 && f.Restores == 3);
	CHECK(f.Local.Medals.size() == 2 && f.Local.Ranks.at("GDI1A") == 2 && f.Local.Ranks.at("NOD1A") == 1);
	CHECK(f.Local.Totals[1] == 4 && f.Local.Totals[2] == 200);
	Session lower(f.Game("alice"));
	lower.Read();
	Pump(lower, Phase::REVIEW);
	CHECK(lower.Has_Remote() && lower.Remote().Wins == 5 && lower.Remote().Played == 8 && lower.Local().Wins == 4);
}


void Test_Identity(void)
{
	Fixture f;
	auto inspect = [&](char const * name) {return Binding::Inspect(f.Path.string() + "\\", name);};
	CHECK(inspect("Alice") == Binding::State::Local && !fs::exists(f.Path / "OnlineCommander.dat"));
	Sync(f);
	CHECK(inspect("alice") == Binding::State::Linked && inspect("Bob") == Binding::State::Other);
	CHECK(!fs::exists(f.Path / "OnlineCommander.dat.lock"));
	f.Commands.clear();
	auto reject = [&](char const * name) {
		Session wrong(f.Game(name));
		wrong.Read();
		Pump(wrong, Phase::FAILED);
		CHECK(!wrong.Has_Remote() && !f.Restores);
	};
	reject("Bob");
	f.Id.assign(32, '2');
	reject("Alice");
	f.Id.assign(32, '1');
	CHECK(f.Commands.empty());
	f.Cloud = "PROFILE " + Encode({}, std::string(32, 'a'));
	reject("Alice");
	f.Cloud = "PROFILE ffff";
	reject("Alice");
	CHECK(f.Commands.size() == 2);
	fs::rename(f.Path / "Alice", f.Path / "OldAlice");
	fs::create_directory(f.Path / "Alice");
	CHECK(inspect("Alice") == Binding::State::Other);
	reject("Alice");
	fs::remove(f.Path / "Alice");
	fs::rename(f.Path / "OldAlice", f.Path / "Alice");
	std::ofstream(f.Path / "OnlineCommander.dat", std::ios::binary) << "bad data";
	CHECK(inspect("Alice") == Binding::State::Other);
	reject("Alice");
	CHECK(f.Commands.size() == 2);
}


std::string Contents(fs::path const & path)
{
	std::ifstream in(path, std::ios::binary);
	return(std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()));
}


// The first PC is gone. A new one signs in to the same Epic account.
void Test_New_Pc(void)
{
	Fixture old;
	fs::path const saves = old.Path / "Alice" / "Saves";
	fs::create_directory(saves);
	auto put = [](fs::path const & path, char const * text, int hours) {
		std::ofstream(path, std::ios::binary) << text;
		fs::last_write_time(path, fs::last_write_time(path) - std::chrono::hours(hours));
	};
	put(saves / "QUICKSAVE.SAV", "old quick", 5);
	put(saves / "SAVE1234.SAV", "old named", 6);
	old.Local.Ranks = {{"GDI1A", 2}};
	old.Epic = true;
	old.Notice = true;
	auto link = [](Fixture & f, fs::path const & folder, Phase end) {
		Session s(f.Game("Alice", folder.string()));
		s.Read(true);
		Pump(s, Phase::REVIEW);
		s.Back_Up(true);
		Pump(s, end);
		return(s.Restorable());
	};
	CHECK(link(old, saves, Phase::DONE).empty() && old.Asked && old.Account);

	Fixture pc;
	pc.Epic = true;
	pc.Cloud = old.Cloud;
	pc.CloudFiles = old.CloudFiles;
	fs::path const fresh = pc.Path / "Alice" / "Saves";
	fs::create_directory(fresh);
	put(fresh / "QUICKSAVE.SAV", "new quick!", 0);

	// Without a sign-in by the player nothing on a new PC may join the backup.
	Session quiet(pc.Game("Alice", fresh.string()));
	quiet.Read();
	Pump(quiet, Phase::FAILED);
	CHECK(!fs::exists(pc.Path / "OnlineCommander.dat"));

	// Cut off before the old quicksave is safe: the cloud copy stays, also through later backups.
	{
		Session cut(pc.Game("Alice", fresh.string()));
		cut.Read(true);
		Pump(cut, Phase::REVIEW);
		cut.Back_Up(true);
		cut.Tick();
	}
	CHECK(pc.CloudFiles["S_QUICKSAVE.SAV"] == "old quick");

	auto const waiting = link(pc, fresh, Phase::DONE);
	CHECK(waiting.size() == 1 && waiting[0].Name == "SAVE1234.SAV");
	CHECK(pc.Local.Ranks.at("GDI1A") == 2);
	CHECK(Contents(fresh / "QUICKSAVE.SAV") == "new quick!" && Contents(fresh / "CLOUD_QUICKSAVE.SAV") == "old quick");
	CHECK(pc.CloudFiles["S_QUICKSAVE.SAV"] == "new quick!" && pc.CloudFiles["S_CLOUD_QUICKSAVE.SAV"] == "old quick");
	CHECK(Binding::Inspect(pc.Path.string() + "\\", "Alice") == Binding::State::Linked);

	// Playing on before restoring must not cost the old PC's save of the same name either.
	auto back_up = [&]() {
		Session s(pc.Game("Alice", fresh.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		s.Back_Up(false);
		Pump(s, Phase::DONE);
	};
	put(fresh / "SAVE1234.SAV", "played on", 0);
	put(fresh / "QUICKSAVE.SAV", "newer quick", 0);
	pc.CloudFiles["S_SAVE1234.SAV"] = "ahead of the index";
	back_up();
	CHECK(Contents(fresh / "CLOUD_SAVE1234.SAV") == "ahead of the index" && pc.CloudFiles["S_CLOUD_SAVE1234.SAV"] == "ahead of the index");
	CHECK(pc.CloudFiles["S_SAVE1234.SAV"] == "played on" && pc.CloudFiles["S_QUICKSAVE.SAV"] == "newer quick");
	CHECK(!fs::exists(fresh / "CLOUD2_QUICKSAVE.SAV"));	// This PC's own copy is simply replaced.
	auto const uploads = pc.Uploads;
	back_up();
	CHECK(pc.Uploads == uploads);
	fs::remove(fresh / "SAVE1234.SAV");

	Session restore(pc.Game("Alice", fresh.string()));
	restore.Read();
	Pump(restore, Phase::REVIEW);
	restore.Restore({"SAVE1234.SAV"});
	Pump(restore, Phase::DONE);
	CHECK(Contents(fresh / "SAVE1234.SAV") == "played on" && restore.Restorable().empty());

	// A lapsed sign-in falls back to a device this backup does not know.
	pc.Epic = false;
	pc.Id.assign(32, '3');
	Session lapsed(pc.Game("Alice", fresh.string()));
	lapsed.Read();
	Pump(lapsed, Phase::FAILED);
	CHECK(!pc.Account && std::string(lapsed.Message()).starts_with("Sign in to Epic again"));
	// Another account must not replace a link a profile here still uses.
	pc.Epic = true;
	Session other(pc.Game("Alice", fresh.string()));
	other.Read(true);
	Pump(other, Phase::FAILED);
	CHECK(!pc.Account && pc.Forgets == 1);

	// A link whose first backup never arrived takes over the record another PC made since.
	pc.Id.assign(32, '1');
	pc.Cloud = "PROFILE " + Encode({}, std::string(32, 'd'));
	pc.CloudFiles.clear();
	Session behind(pc.Game("Alice", fresh.string()));
	behind.Read();
	Pump(behind, Phase::FAILED);
	CHECK(!pc.Account);
	link(pc, fresh, Phase::DONE);
	back_up();
}


// Windows was reinstalled or the linked profile deleted, and the binding file stayed behind.
void Test_Take_Over(void)
{
	Fixture f;
	f.Epic = true;
	Sync(f);
	fs::remove(f.Path / "Alice");
	fs::create_directory(f.Path / "Alice");
	auto const stale = Contents(f.Path / "OnlineCommander.dat");
	Session quiet(f.Game());
	quiet.Read();
	Pump(quiet, Phase::FAILED);
	CHECK(Contents(f.Path / "OnlineCommander.dat") == stale);
	Session s(f.Game());
	s.Read(true);
	Pump(s, Phase::REVIEW);
	CHECK(Contents(f.Path / "OnlineCommander.dat") == stale);
	s.Back_Up(true);
	Pump(s, Phase::DONE);
	CHECK(Binding::Inspect(f.Path.string() + "\\", "Alice") == Binding::State::Linked && Contents(f.Path / "OnlineCommander.dat.old") == stale);
	// Bob cannot take the link from Alice.
	Session bob(f.Game("Bob"));
	bob.Read(true);
	Pump(bob, Phase::FAILED);
}


// Another PC finishes a backup while this one is still sending.
void Test_Two_Pcs(void)
{
	Fixture f;
	fs::path const here = f.Path / "Alice" / "Saves";
	fs::path const there = f.Path / "There";
	fs::create_directory(here);
	fs::create_directory(there);
	auto put = [](fs::path const & path, char const * text) {std::ofstream(path, std::ios::binary) << text;};
	auto sync = [&]() {
		Session s(f.Game("Alice", here.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		s.Back_Up(false);
		Pump(s, Phase::DONE);
		return(s.Restorable());
	};
	put(here / "SHARED.SAV", "shared");
	put(here / "GONE.SAV", "gone");
	sync();
	put(here / "MINE.SAV", "mine");
	auto const other = std::string("F THEIRS.SAV 6 5 ") + std::string(64, 'a') + " 6 -\n";
	f.Meanwhile = [&]() {
		auto & index = f.CloudFiles["OpenTSSavesV1.dat"];
		auto const gone = index.find("F GONE.SAV ");
		CHECK(gone != index.npos);
		index.erase(gone, index.find('\n', gone) + 1 - gone);
		index += other;
	};
	auto const waiting = sync();
	auto const & index = f.CloudFiles["OpenTSSavesV1.dat"];
	CHECK(!f.Meanwhile && index.find(other) != index.npos && index.find("F MINE.SAV ") != index.npos);
	CHECK(index.find("F SHARED.SAV ") != index.npos && index.find("F GONE.SAV ") == index.npos);
	CHECK(waiting.size() == 1 && waiting[0].Name == "THEIRS.SAV");
	// The save dropped from the index is still on this PC, so the next backup sends it again.
	sync();
	CHECK(f.CloudFiles["OpenTSSavesV1.dat"].find("F GONE.SAV ") != std::string::npos);
}


void Test_Disconnect(void)
{
	Fixture f;
	f.Silent = true;
	Session stalled(f.Game());
	stalled.Read();
	f.Now += 75000;
	Pump(stalled, Phase::FAILED);
	f.Silent = false;
	// A reply that came while the menus were busy still counts.
	{
		Session late(f.Game());
		late.Read();
		f.Now += 75000;
		Pump(late, Phase::REVIEW);
	}
	Session lost(f.Game());
	lost.Read();
	Pump(lost, Phase::REVIEW);
	f.Lost = true;
	lost.Tick();
	CHECK(lost.State() == Phase::FAILED && !f.Writes && !f.Restores);
}


void Test_Save_Backup(void)
{
	Fixture f;
	fs::path const saves = f.Path / "Alice" / "Saves";
	CHECK(fs::create_directories(saves));
	auto write_file = [&](std::string const & name, std::string_view content) {
		std::ofstream out(saves / name, std::ios::binary | std::ios::trunc);
		out.write(content.data(), static_cast<std::streamsize>(content.size()));
	};
	write_file("SAVE0001.SAV", "save-one-payload");
	write_file("SAVE0001.PRV", "preview-one");
	write_file("GEN01.SED", "seed-data");
	write_file("IGNORE.TXT", "not-a-save");

	// 1. First backup uploads .SAV, .SED and OpenTSSavesV1.dat, ignoring previews and .TXT.
	{
		Session s(f.Game("Alice", saves.string()));
		CHECK(s.Local_Saves().Count == 1 && s.Local_Saves().TotalFiles == 2);
		s.Read();
		Pump(s, Phase::REVIEW);
		CHECK(!s.Has_Remote_Saves() && s.Remote_Saves().Count == 0);
		s.Back_Up(true);
		Pump(s, Phase::DONE);
		CHECK(s.Has_Remote_Saves() && s.Remote_Saves().Count == 1 && s.Remote_Saves().TotalFiles == 2);
		CHECK(f.Uploads == 3 && f.Downloads == 0);
		CHECK(f.CloudFiles.contains("S_SAVE0001.SAV") && !f.CloudFiles.contains("S_SAVE0001.PRV")
			&& f.CloudFiles.contains("S_GEN01.SED") && f.CloudFiles.contains("OpenTSSavesV1.dat"));
		CHECK(!f.CloudFiles.contains("S_IGNORE.TXT"));
	}

	// 2. Unchanged second sync transfers zero save files (only reads manifest).
	f.Uploads = 0;
	f.Downloads = 0;
	{
		Session s(f.Game("Alice", saves.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		CHECK(s.Has_Remote_Saves() && s.Remote_Saves().Count == 1 && s.Remote_Saves().TotalFiles == 2);
		s.Back_Up(true);
		Pump(s, Phase::DONE);
		CHECK(f.Uploads == 0 && f.Downloads == 1);	// 1 download = OpenTSSavesV1.dat manifest during Read.
	}

	// 3. Updating one save uploads only that save + updated manifest.
	Sleep(20);
	write_file("SAVE0001.SAV", "save-one-updated-bytes");
	f.Uploads = 0;
	f.Downloads = 0;
	{
		Session s(f.Game("Alice", saves.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		s.Back_Up(true);
		Pump(s, Phase::DONE);
		CHECK(f.Uploads == 2 && f.CloudFiles["S_SAVE0001.SAV"] == "save-one-updated-bytes");
	}

	// 4. A backup never brings a deleted save back; choosing it does, with exact bytes, time and nothing else.
	fs::remove(saves / "SAVE0001.SAV");
	write_file("OTHER.SAV", "other");
	f.Uploads = 0;
	f.Downloads = 0;
	{
		Session s(f.Game("Alice", saves.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		s.Back_Up(true);
		Pump(s, Phase::DONE);
		CHECK(!fs::exists(saves / "SAVE0001.SAV") && f.CloudFiles.contains("S_SAVE0001.SAV"));
		CHECK(std::string(s.Message()) == "Backed up 1 save.");
	}
	fs::remove(saves / "OTHER.SAV");
	write_file("UNSENT.SAV", "unsent");
	f.Uploads = 0;
	f.Downloads = 0;
	{
		Session s(f.Game("Alice", saves.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		auto const missing = s.Restorable();
		CHECK(missing.size() == 2 && missing[0].Name == "OTHER.SAV" && missing[1].Name == "SAVE0001.SAV");
		CHECK(missing[1].Title == "Title of SAVE0001.SAV" && !missing[1].Replaces && missing[1].Size == 22);
		s.Restore({"save0001.sav", "NOTHERE.SAV"});
		Pump(s, Phase::DONE);
		CHECK(f.Uploads == 0 && f.Downloads == 2 && !fs::exists(saves / "OTHER.SAV"));	// Index and the save.
		CHECK(std::string(s.Message()) == "Restored 1 save.");
		std::ifstream in(saves / "SAVE0001.SAV", std::ios::binary);
		std::string restored((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		CHECK(restored == "save-one-updated-bytes");
	}

	// 5. A restored save is not offered or sent again; an older file here is offered as a replacement.
	fs::remove(saves / "UNSENT.SAV");
	f.Uploads = 0;
	{
		Session s(f.Game("Alice", saves.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		CHECK(s.Restorable().size() == 1);
		s.Back_Up(false);
		Pump(s, Phase::DONE);
		CHECK(f.Uploads == 0 && std::string(s.Message()) == "Everything is backed up.");
	}
	write_file("SAVE0001.SAV", "old");
	fs::last_write_time(saves / "SAVE0001.SAV", fs::file_time_type::clock::now() - std::chrono::hours(100));
	{
		Session s(f.Game("Alice", saves.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		auto const missing = s.Restorable();
		CHECK(missing.size() == 2 && missing[1].Name == "SAVE0001.SAV" && missing[1].Replaces);
	}
	fs::remove(saves / "SAVE0001.SAV");

	// 6. A download that fails verification is skipped without leaving a file.
	f.CorruptDownload = true;
	{
		Session s(f.Game("Alice", saves.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		s.Restore({"SAVE0001.SAV"});
		Pump(s, Phase::DONE);
		CHECK(!fs::exists(saves / "SAVE0001.SAV") && !fs::exists(saves / "SAVE0001.SAV.cloud"));
		CHECK(std::string(s.Message()).find("could not be verified") != std::string::npos);
	}

	// 7. Relative Directory / SavesDirectory must still emit absolute paths to the helper
	//    (epicprofile.exe runs with Epic\ as its working directory, not the game root).
	f.CorruptDownload = false;
	{
		fs::path const old_cwd = fs::current_path();
		fs::current_path(f.Path.parent_path());
		try {
			std::string const rel_root = f.Path.filename().string() + "\\";
			std::string const rel_saves = rel_root + "Alice\\Saves";
			Services svc = f.Game("Alice", rel_saves);
			svc.Directory = rel_root;
			Session s(std::move(svc));
			s.Read();
			Pump(s, Phase::REVIEW);
			s.Restore({"SAVE0001.SAV"});
			Pump(s, Phase::DONE);
			CHECK(fs::exists(saves / "SAVE0001.SAV"));
		} catch (...) {
			fs::current_path(old_cwd);
			throw;
		}
		fs::current_path(old_cwd);
	}
}


// A full cloud gives up the oldest copies that this PC still has, and nothing else.
void Test_Full_Cloud(void)
{
	Fixture f;
	fs::path const saves = f.Path / "Alice" / "Saves";
	CHECK(fs::create_directories(saves));
	auto put = [&](std::string const & name, int age) {
		std::ofstream(saves / name, std::ios::binary) << "body of " << name;
		fs::last_write_time(saves / name, fs::file_time_type::clock::now() - std::chrono::hours(age));
	};
	auto sync = [&](bool automatic) {
		f.Uploads = f.Downloads = f.Deletes = 0;
		Session s(f.Game("Alice", saves.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		s.Back_Up(!automatic);
		Pump(s, Phase::DONE);
		return(std::string(s.Message()));
	};
	auto held = [&](std::string const & name) {return(f.CloudFiles.contains("S_" + name));};

	// 950 saves fill every place.
	for (int i = 0; i < 949; ++i) put("P" + std::to_string(1000 + i) + ".SAV", 100 + i);
	put("ONLYCLOUD.SAV", 5000);
	sync(false);
	CHECK(f.CloudFiles.size() == 951 && f.Uploads > 950);
	fs::remove(saves / "ONLYCLOUD.SAV");
	put("NEW1.SAV", 2);
	put("NEW2.SAV", 1);
	sync(true);
	CHECK(f.Deletes == 2 && held("NEW1.SAV") && held("NEW2.SAV") && held("ONLYCLOUD.SAV"));
	CHECK(!held("P1948.SAV") && !held("P1947.SAV") && held("P1946.SAV") && f.CloudFiles.size() == 951);
	CHECK(fs::exists(saves / "P1948.SAV") && !fs::exists(saves / "ONLYCLOUD.SAV"));

	// What was given up does not push anything else out on the next run.
	CHECK(sync(true).find("full") != std::string::npos && !f.Deletes && !f.Uploads);

	// An older file on this PC does not make the newer cloud copy of it expendable.
	auto const newer = f.CloudFiles["S_P1946.SAV"];
	{
		std::ofstream(saves / "P1946.SAV", std::ios::binary) << "an older version";
		fs::last_write_time(saves / "P1946.SAV", fs::file_time_type::clock::now() - std::chrono::hours(9000));
	}
	put("NEW2B.SAV", 1);
	sync(true);
	CHECK(f.Deletes == 1 && f.CloudFiles["S_P1946.SAV"] == newer && !held("P1945.SAV") && held("NEW2B.SAV"));

	// Without permission to delete, the run still ends well and the index still lists every copy.
	f.RefuseDelete = true;
	put("NEW3.SAV", 0);
	sync(true);
	CHECK(f.Deletes == 1 && !held("NEW3.SAV") && held("P1944.SAV"));
	CHECK(f.CloudFiles["OpenTSSavesV1.dat"].find("F P1944.SAV ") != std::string::npos);
}


void Test_Packed_Index(void)
{
	Fixture f;
	fs::path const saves = f.Path / "Alice" / "Saves";
	CHECK(fs::create_directories(saves));
	std::ofstream(saves / "ONE.SAV", std::ios::binary) << std::string(1000, 'x');
	std::ofstream(saves / "TWO.SAV", std::ios::binary) << std::string(1000, 'y');
	auto sync = [&]() {
		f.Uploads = f.Downloads = 0;
		Session s(f.Game("Alice", saves.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		auto const before = s.Remote_Saves().Bytes;
		s.Back_Up(true);
		Pump(s, Phase::DONE);
		return(std::pair(before, s.Remote_Saves().Bytes));
	};
	f.StoredSizes = {{"S_ONE.SAV", 400}, {"S_TWO.SAV", 300}};
	CHECK(sync() == std::pair(std::uint64_t(0), std::uint64_t(700)));

	// An index from before packing counts full sizes and has every file sent once more.
	auto & index = f.CloudFiles["OpenTSSavesV1.dat"];
	index.replace(index.find("OpenTSSaves3"), 12, "OpenTSSaves1");
	for (char const * tail : {" 400 ", " 300 "}) {
		auto const at = index.find(tail);
		index.erase(at, index.find('\n', at) - at);
	}
	CHECK(sync() == std::pair(std::uint64_t(2000), std::uint64_t(700)) && f.Uploads == 3);
	CHECK(sync() == std::pair(std::uint64_t(700), std::uint64_t(700)) && !f.Uploads);

	// An index from before titles gets them without the files being sent again.
	index.replace(index.find("OpenTSSaves3"), 12, "OpenTSSaves2");
	for (char const * tail : {" 400 ", " 300 "}) {
		auto const at = index.find(tail) + 4;
		index.erase(at, index.find('\n', at) - at);
	}
	sync();
	CHECK(f.Uploads == 1 && index.starts_with("OpenTSSaves3 ") && index.find(" 400 5469746c65") != std::string::npos);
	auto const good = index;
	for (char const * title : {" 400 zz", " 400 546", " 400 -5"}) {
		index = good;
		index.replace(index.find(" 400 5469746c65"), 15, title);
		Session bad(f.Game("Alice", saves.string()));
		bad.Read();
		Pump(bad, Phase::FAILED);
	}
	index = good;

	// Previews in an older backup leave the index and the cloud, and never come back to this PC.
	index += "F ONE.PRV 7 1 " + std::string(64, 'a') + " 7 -\n";
	f.CloudFiles["S_ONE.PRV"] = "picture";
	sync();
	CHECK(f.Deletes == 1 && !f.CloudFiles.contains("S_ONE.PRV") && index.find(".PRV") == std::string::npos && !fs::exists(saves / "ONE.PRV"));

	// An index left behind its file neither blocks the other restores nor harms what is here.
	f.CloudFiles["S_ONE.SAV"] = "newer bytes than the index knows";
	std::ofstream(saves / "ONE.SAV", std::ios::binary) << "local";
	fs::last_write_time(saves / "ONE.SAV", fs::file_time_type::clock::now() - std::chrono::hours(1000));
	fs::remove(saves / "TWO.SAV");
	{
		Session s(f.Game("Alice", saves.string()));
		s.Read();
		Pump(s, Phase::REVIEW);
		s.Restore({"ONE.SAV", "TWO.SAV"});
		Pump(s, Phase::DONE);
	}
	CHECK(fs::file_size(saves / "ONE.SAV") == 5 && fs::file_size(saves / "TWO.SAV") == 1000);
	std::ofstream(saves / "ONE.SAV", std::ios::binary) << std::string(1000, 'x');

	// A touched file with the same bytes is not sent again.
	fs::last_write_time(saves / "ONE.SAV", fs::file_time_type::clock::now() + std::chrono::hours(1));
	sync();
	CHECK(!f.Uploads);
}


void Test_Automatic(void)
{
	Fixture f;
	fs::path const saves = f.Path / "Alice" / "Saves";
	CHECK(fs::create_directories(saves));
	auto put = [&](char const * name, char const * text) {std::ofstream(saves / name, std::ios::binary) << text;};
	put("KEEP.SAV", "keep");
	put("GONE.SAV", "gone");
	bool ready = false;
	bool enabled = true;
	int saved = 0;
	int failed = 0;
	std::string changes = "a";
	AutoBackup backup({[&]() {return(f.Active);}, [&]() {return(ready);}, [&]() {return(enabled);}, [&]() {return(changes);},
		[&]() {return(std::make_unique<Session>(f.Game("Alice", saves.string())));},
		[&](Session const &) {++saved;}, [&](char const *) {++failed;}, [&]() {return(f.Now);}});
	auto run = [&](std::uint64_t elapsed) {
		f.Now += elapsed;
		for (int i = 0; i < 60; ++i) backup.Service();
	};

	run(5000);
	CHECK(!f.Opened);
	ready = true;
	run(5000);
	CHECK(f.Opened == 1 && saved == 1 && f.CloudFiles.contains("S_KEEP.SAV") && backup.Error().empty());
	run(3600000);
	CHECK(f.Opened == 1);

	// It never brings back a deleted save or writes progress to this PC.
	fs::remove(saves / "GONE.SAV");
	put("MORE.SAV", "more");
	f.Local.Ranks.clear();
	changes = "b";
	run(5000);
	CHECK(saved == 2 && !fs::exists(saves / "GONE.SAV") && f.CloudFiles.contains("S_GONE.SAV")
		&& f.CloudFiles.contains("S_MORE.SAV") && !f.Restores);

	// A failure waits before trying again, unless something new needs a backup.
	f.Lost = true;
	changes = "c";
	run(5000);
	CHECK(failed == 1 && !backup.Error().empty());
	run(300000);
	CHECK(failed == 1);
	f.Lost = false;
	run(300000);
	CHECK(failed == 1 && saved == 3 && backup.Error().empty());

	// A match interrupts a backup, which starts over afterwards. A manual sync keeps it away.
	changes = "d";
	f.Now += 5000;
	backup.Service();
	int const opened = f.Opened;
	backup.Stop();
	run(5000);
	CHECK(f.Opened == opened + 1 && saved == 4);
	// One caught by a match that never announced itself ends without counting as a failure.
	changes = "d2";
	f.Now += 5000;
	backup.Service();
	f.Active = false;
	run(5000);
	CHECK(backup.Error().empty() && failed == 1 && saved == 4);
	f.Active = true;
	run(5000);
	CHECK(saved == 5);
	changes = "e";
	backup.Hold(true);
	run(5000);
	CHECK(saved == 5);
	{
		Session manual(f.Game("Alice", saves.string()));
		manual.Read();
		Pump(manual, Phase::REVIEW);
	}
	backup.Hold(false);
	run(5000);
	CHECK(saved == 6);

	// The player sees progress, then the result for a while.
	using enum BackupNote::Kind;
	CHECK(backup.Note().State == DONE && backup.Note().Text == "Everything is backed up.");
	f.Now += 60000;
	CHECK(backup.Note().State == NONE && !backup.Flush());
	changes = "f";
	CHECK(backup.Flush() && backup.Note().State == RUNNING && backup.Note().Text == "Connecting to Epic...");
	run(0);
	CHECK(saved == 7 && !backup.Flush());

	// With the switch off nothing runs until asked, and only an asked backup merges progress here.
	enabled = false;
	backup.Forget();
	changes = "g";
	run(5000);
	CHECK(saved == 7 && !backup.Flush() && backup.Note().State == NONE);
	f.Local.Ranks = {{"GDI1A", 2}};
	enabled = true;
	run(5000);
	CHECK(saved == 8 && !f.Restores);
	enabled = false;
	f.Local.Ranks.clear();
	backup.Ask();
	CHECK(backup.Note().State == RUNNING);
	backup.Service();
	backup.Stop();
	CHECK(backup.Note().State == RUNNING);
	run(5000);
	CHECK(saved == 9 && f.Restores == 1 && f.Local.Ranks.at("GDI1A") == 2);
	run(60000);
	CHECK(saved == 9);

	// A failed one the player asked for stops being shown, as nothing will repeat it.
	f.Lost = true;
	backup.Ask();
	run(0);
	CHECK(failed == 2 && backup.Note().State == FAILED && !backup.Flush());
	f.Now += 60000;
	CHECK(backup.Note().State == NONE && !backup.Error().empty());
	enabled = true;
	changes = "h";
	run(5000);
	f.Now += 60000;
	CHECK(failed == 3 && backup.Note().State == FAILED && !backup.Flush());
	backup.Forget();
	CHECK(backup.Error().empty());
}

}


int main(void)
{
	try {
		Test_Format();
		Test_Consent();
		Test_Retry();
		Test_Merge();
		Test_Identity();
		Test_New_Pc();
		Test_Take_Over();
		Test_Two_Pcs();
		Test_Disconnect();
		Test_Save_Backup();
		Test_Full_Cloud();
		Test_Packed_Index();
		Test_Automatic();
	} catch (std::exception const & error) {
		std::fprintf(stderr, "%s\n", error.what());
		return(1);
	}
	return(0);
}
