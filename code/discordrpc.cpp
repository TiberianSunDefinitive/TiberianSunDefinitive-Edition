/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "discordrpc.h"
#include "cncnetinvite.h"

#include "_rules.h"
#include "ccini.h"
#include "dbgprint.h"
#include "discordjoin.h"
#include "discordpolicy.h"
#include "discordsocial.h"
#include "epicpipe.h"
#include "gamemode.h"
#include "shellcncnet.h"
#include "spawner.h"
#include "winstub.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>


namespace {

// Discord accepts about five activity updates in 20 seconds; quicker changes are merged.
int const SEND_SPACING_MS = 4000;

// How long the pipe is polled for Discord's ready message before it is taken as ready.
int const READY_WAIT_MS = 2000;
int const POLL_MS = 250;
size_t const INBOX_MAX = 16;
ULONGLONG const EVENT_LIFE_MS = 60000;

struct WantType
{
	bool Show = false;
	std::string Details;
	std::string State;
	long long Started = 0;
	std::string AppId;
	bool Invites = false;
	DiscordJoin::PartyType Party;

	bool operator == (WantType const & other) const
	{
		return(Show == other.Show && Details == other.Details && State == other.State && Started == other.Started && AppId == other.AppId
			&& Invites == other.Invites && Party.Active == other.Party.Active && Party.Id == other.Party.Id && Party.Size == other.Party.Size
			&& Party.Max == other.Party.Max && Party.Secret == other.Party.Secret);
	}
};

struct InboxType
{
	DiscordJoin::EventType Event;
	ULONGLONG At = 0;
};

struct ReplyType
{
	std::string UserId;
	std::string PartyId;
	bool Accept = false;
};

std::mutex Lock;
std::condition_variable Wake;
std::condition_variable Done;
WantType Wanted;
WantType Last;					// What the main thread last asked for, before the switch is applied.
bool Changed = false;
bool Started = false;
bool Urgent = false;			// Send without waiting out the spacing.
unsigned Sent = 0;
unsigned Posted = 0;
std::deque<InboxType> Inbox;
std::deque<ReplyType> Replies;

// The main thread's alone.
DiscordSettingsType Settings;
bool SettingsRead = false;
DiscordJoin::PartyType PartyWanted;
DiscordJoin::JoinMachine Joiner;
DiscordJoin::RequestBook Requests;


// Discord wants UTF-8; a map or mission name in the game's code page is converted as Latin-1.
std::string To_UTF8(std::string const & text)
{
	bool valid = true;
	for (size_t at = 0; at < text.size() && valid;) {
		unsigned char c = (unsigned char)text[at];
		int extra = c < 0x80 ? 0 : ((c & 0xE0) == 0xC0 ? 1 : ((c & 0xF0) == 0xE0 ? 2 : ((c & 0xF8) == 0xF0 ? 3 : -1)));
		if (extra < 0 || at + extra >= text.size() + (extra == 0 ? 1 : 0)) {
			valid = false;
			break;
		}
		for (int k = 1; k <= extra; k++) {
			if (((unsigned char)text[at + k] & 0xC0) != 0x80) valid = false;
		}
		at += 1 + extra;
	}
	if (valid) return(text);
	std::string out;
	for (char ch : text) {
		unsigned char c = (unsigned char)ch;
		if (c < 0x80) {
			out.push_back(ch);
		} else {
			out.push_back((char)(0xC0 | (c >> 6)));
			out.push_back((char)(0x80 | (c & 0x3F)));
		}
	}
	return(out);
}


// Discord takes 2 to 128 characters for each line of the activity.
std::string Fit_Line(std::string const & text)
{
	std::string out = To_UTF8(text);
	if (out.size() > 120) {
		size_t cut = 117;
		while (cut > 0 && ((unsigned char)out[cut] & 0xC0) == 0x80) cut--;
		out = out.substr(0, cut) + "...";
	}
	if (!out.empty() && out.size() < 2) out += " ";
	return(out);
}


class PipeTransport : public DiscordJoin::Transport
{
	public:
		bool Open(void) override
		{
			for (int index = 0; index < 10; index++) {
				char name[64];
				snprintf(name, sizeof(name), "\\\\.\\pipe\\discord-ipc-%d", index);
				HANDLE pipe = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
				if (pipe == INVALID_HANDLE_VALUE) continue;
				Handle = pipe;
				NoPipeReported = false;
				DebugString("Discord: pipe %d opened\n", index);
				return(true);
			}
			if (!NoPipeReported) {
				NoPipeReported = true;
				DebugString("Discord: no pipe found, Discord is not running; trying again every 15 seconds\n");
			}
			return(false);
		}

		bool Write(void const * data, size_t size) override
		{
			DWORD wrote = 0;
			if (Handle != INVALID_HANDLE_VALUE && WriteFile(Handle, data, (DWORD)size, &wrote, nullptr) && wrote == size) {
				return(true);
			}
			DebugString("Discord: write failed (error %lu)\n", GetLastError());
			return(false);
		}

		int Read(void * data, size_t capacity) override
		{
			if (Handle == INVALID_HANDLE_VALUE) return(-1);
			DWORD waiting = 0;
			if (!PeekNamedPipe(Handle, nullptr, 0, nullptr, &waiting, nullptr)) return(-1);
			if (waiting == 0) return(0);
			DWORD got = 0;
			if (!ReadFile(Handle, data, waiting < capacity ? waiting : (DWORD)capacity, &got, nullptr)) return(-1);
			return((int)got);
		}

		void Close(void) override
		{
			if (Handle != INVALID_HANDLE_VALUE) {
				CloseHandle(Handle);
				Handle = INVALID_HANDLE_VALUE;
			}
		}

		bool Is_Open(void) const override {return(Handle != INVALID_HANDLE_VALUE);}

	private:
		HANDLE Handle = INVALID_HANDLE_VALUE;
		bool NoPipeReported = false;
};


// Discord starts the game through this command when a friend clicks Join with the game closed.
void Register_Launch(std::string const & app_id)
{
	char path[MAX_PATH] = "";
	if (GetModuleFileNameA(nullptr, path, MAX_PATH) == 0) return;
	std::string exe = path;
	std::string key = "Software\\Classes\\discord-" + app_id;
	std::string const command = "\"" + exe + "\"";
	std::string stored;
	char value[MAX_PATH * 2] = "";
	DWORD size = sizeof(value);
	if (RegGetValueA(HKEY_CURRENT_USER, (key + "\\shell\\open\\command").c_str(), nullptr, RRF_RT_REG_SZ, nullptr, value, &size) == ERROR_SUCCESS) stored = value;
	DiscordPolicy::PlanType plan;
	plan.Status = true;
	plan.Invites = true;
	if (!DiscordPolicy::Launch_Key_Needs_Write(plan, stored, command)) {
		DebugString("Discord: launch command already registered\n");
		return;
	}
	auto set = [](std::string const & subkey, char const * name, std::string const & value) {
		HKEY handle = nullptr;
		if (RegCreateKeyExA(HKEY_CURRENT_USER, subkey.c_str(), 0, nullptr, 0, KEY_SET_VALUE, nullptr, &handle, nullptr) != ERROR_SUCCESS) return(false);
		LSTATUS status = RegSetValueExA(handle, name, 0, REG_SZ, (BYTE const *)value.c_str(), (DWORD)value.size() + 1);
		RegCloseKey(handle);
		return(status == ERROR_SUCCESS);
	};
	bool ok = set(key, nullptr, "URL:Run game " + app_id + " protocol") && set(key, "URL Protocol", "")
		&& set(key + "\\DefaultIcon", nullptr, exe) && set(key + "\\shell\\open\\command", nullptr, command);
	DebugString(ok ? "Discord: launch command registered\n" : "Discord: launch command not registered\n");
}


void Queue_Events(std::vector<DiscordJoin::EventType> & events)
{
	if (events.empty()) return;
	for (DiscordJoin::EventType const & event : events) {
		if (event.Kind == DiscordJoin::EventType::Error) {
			DebugString("Discord: IPC error %d\n", event.ErrorCode);
		}
	}
	std::lock_guard<std::mutex> guard(Lock);
	for (DiscordJoin::EventType & event : events) {
		if (event.Kind != DiscordJoin::EventType::Join && event.Kind != DiscordJoin::EventType::JoinRequest) continue;
		if (Inbox.size() < INBOX_MAX) Inbox.push_back({event, GetTickCount64()});
	}
}


void Worker(void)
{
	PipeTransport transport;
	DiscordJoin::Link link(transport);
	std::string pipe_app;
	bool pipe_invites = false;
	bool registered = false;
	ULONGLONG last_send = 0;
	for (;;) {
		WantType want;
		unsigned posted = 0;
		bool send = false;
		std::deque<ReplyType> replies;
		{
			std::unique_lock<std::mutex> guard(Lock);
			Wake.wait_for(guard, std::chrono::milliseconds(link.Is_Open() ? POLL_MS : 15000), [] {return(Changed || !Replies.empty());});
			ULONGLONG now = GetTickCount64();
			if (Changed && !Urgent && last_send != 0 && now - last_send < (ULONGLONG)SEND_SPACING_MS) {
				Wake.wait_for(guard, std::chrono::milliseconds(SEND_SPACING_MS - (now - last_send)), [] {return(Urgent);});
			}
			send = Changed;
			Changed = false;
			Urgent = false;
			want = Wanted;
			posted = Posted;
			replies.swap(Replies);
		}

		bool ok = true;
		if (link.Is_Open() && want.Show && (want.AppId != pipe_app || want.Invites != pipe_invites)) {
			link.Close();
		}
		if (!link.Is_Open() && want.Show) {
			pipe_app = want.AppId;
			pipe_invites = want.Invites;
			if (want.Invites && !registered) {
				registered = true;
				Register_Launch(want.AppId);
			}
			if (link.Connect(want.AppId, want.Invites)) {
				DebugString("Discord: handshake sent\n");
				std::vector<DiscordJoin::EventType> early;
				for (int waited = 0; waited < READY_WAIT_MS && !link.Is_Ready() && link.Is_Open(); waited += 50) {
					Sleep(50);
					link.Poll(early);
				}
				link.Assume_Ready();
				if (want.Invites && link.Is_Open()) DebugString("Discord: subscribed to join events\n");
				Queue_Events(early);
				send = true;
			}
		}
		if (link.Is_Open()) {
			// A ticket may have been withdrawn while the desktop client was starting.
			{
				std::lock_guard<std::mutex> guard(Lock);
				if (Changed && (want.Party.Id != Wanted.Party.Id || want.Invites != Wanted.Invites)) continue;
			}
			if (send) {
				std::string activity = DiscordJoin::Activity_Json(want.Show, want.Details, want.State, want.Started, want.Party);
				ok = link.Set_Activity(GetCurrentProcessId(), activity);
				if (ok) {
					last_send = GetTickCount64();
					DebugString(want.Show ? "Discord: status sent\n" : "Discord: status cleared\n");
				} else {
					DebugString("Discord: pipe closed after a failed write\n");
				}
			}
			for (ReplyType const & reply : replies) {
				if (!ok || !want.Invites || !want.Party.Active || reply.PartyId != want.Party.Id) continue;
				if (link.Reply(reply.Accept, reply.UserId)) DebugString("Discord: join request %s\n", reply.Accept ? "accepted" : "refused");
			}
			std::vector<DiscordJoin::EventType> events;
			link.Poll(events);
			Queue_Events(events);
			if (!link.Is_Open() && ok) {
				DebugString("Discord: pipe closed\n");
				ok = !want.Show;
			}
			// The status switch off must also end the subscription to join events.
			if (link.Is_Open() && !want.Show && pipe_invites) {
				link.Close();
				pipe_invites = false;
				DebugString("Discord: pipe closed\n");
			}
		}

		std::lock_guard<std::mutex> guard(Lock);
		if (!ok && want.Show) Changed = true;
		Sent = posted;
		Done.notify_all();
	}
}


// A background test run is cut off from Discord whatever the settings say: the pipe is the owner's real one.
DiscordPolicy::PlanType Plan(DiscordSettingsType const & settings)
{
	bool const background = Spawner_Background();
	if (background) {
		static bool reported = false;
		if (!reported) {
			reported = true;
			DebugString("Discord: disabled in background mode\n");
		}
	}
	return(DiscordPolicy::Decide(Discord_Available && settings.Status, settings.Invites, background));
}


bool PostShuttingDown = false;


// Applies the player's switch and the application ID on the calling thread, which owns the settings.
void Post(WantType want, bool urgent = false)
{
	if (PostShuttingDown) return;
	if (!SettingsRead) {
		Discord_Load_Settings();
	}
	DiscordSettingsType const & settings = Settings;
	want.AppId = settings.AppId.empty() ? std::string(DISCORD_DEFAULT_APP_ID) : settings.AppId;
	DiscordPolicy::PlanType const plan = Plan(settings);
	if (!plan.Status) {
		want.Show = false;
	}
	want.Invites = plan.Invites;
	if (!want.Show) {
		want = WantType();
	} else if (want.Invites) {
		want.Party = PartyWanted;
	}

	DiscordPolicy::RoutesType const routes = DiscordPolicy::Presence_Routes(plan, DiscordSocial::Bridge_Installed());
	if (routes.Bridge) {
		if (!want.Show) {
			DiscordSocial::Clear_Presence();
		} else {
			DiscordSocial::Set_Presence(want.Details.c_str(), want.State.c_str(), want.Started, want.Party, want.Invites);
		}
	}

	// The pipe runs with or without the bridge (DiscordPolicy::Presence_Routes): Discord learns the game's
	// process from it. A plan without the pipe still comes through here with nothing to show, which closes it.
	if (!routes.Pipe) {
		want = WantType();
	}
	std::lock_guard<std::mutex> guard(Lock);
	if (!Started) {
		if (!want.Show) return;
		Started = true;
		std::thread(Worker).detach();
	}
	if (want == Wanted && !urgent) return;
	Wanted = want;
	Changed = true;
	Urgent = Urgent || urgent;
	Posted++;
	Wake.notify_all();
}

}


void Discord_Load_Settings(void)
{
	// -1 for a key that is absent, else 0 or 1 (DiscordPolicy::Merge_Switch).
	auto key = [](bool present, bool value) {return(present ? (value ? 1 : 0) : -1);};
	int const status = key(ConfigINI.Is_Present("Discord", "Status"), ConfigINI.Get_Bool("Discord", "Status", true));
	int const invites = key(ConfigINI.Is_Present("Discord", "Invites"), ConfigINI.Get_Bool("Discord", "Invites", true));
	int const cncnet_status = key(ConfigINI.Is_Present("CnCNet", "DiscordStatus"), ConfigINI.Get_Int("CnCNet", "DiscordStatus", 1) != 0);
	int const cncnet_invites = key(ConfigINI.Is_Present("CnCNet", "DiscordInvites"), ConfigINI.Get_Int("CnCNet", "DiscordInvites", 1) != 0);
	char text[128] = "";
	ConfigINI.Get_String("Discord", "AppId", "", text, sizeof(text));
	std::string const app = text;
	ConfigINI.Get_String("CnCNet", "DiscordAppId", "", text, sizeof(text));
	std::string const cncnet_app = text;

	Settings.Status = DiscordPolicy::Merge_Switch(status, cncnet_status);
	Settings.Invites = DiscordPolicy::Merge_Switch(invites, cncnet_invites);
	std::string const merged = DiscordPolicy::Merge_App_Id(app, cncnet_app, DISCORD_DEFAULT_APP_ID);
	Settings.AppId = merged == DISCORD_DEFAULT_APP_ID ? std::string() : merged;
	SettingsRead = true;

	CnCNetSettingsType & mirror = CnCNet_Settings();
	mirror.DiscordStatus = Settings.Status;
	mirror.DiscordInvites = Settings.Invites;
	mirror.DiscordAppId = Settings.AppId.empty() ? std::string(DISCORD_DEFAULT_APP_ID) : Settings.AppId;
}


DiscordSettingsType const & Discord_Settings(void)
{
	if (!SettingsRead) {
		Discord_Load_Settings();
	}
	return(Settings);
}


void Discord_Store_Settings(DiscordSettingsType const & settings)
{
	Settings = settings;
	if (Settings.AppId == DISCORD_DEFAULT_APP_ID) {
		Settings.AppId.clear();
	}
	SettingsRead = true;
	std::string const app = Settings.AppId.empty() ? std::string(DISCORD_DEFAULT_APP_ID) : Settings.AppId;
	ConfigINI.Put_Bool("Discord", "Status", Settings.Status);
	ConfigINI.Put_Bool("Discord", "Invites", Settings.Invites);
	ConfigINI.Put_String("Discord", "AppId", app.c_str());
	ConfigINI.Put_String("CnCNet", "DiscordStatus", Settings.Status ? "1" : "0");
	ConfigINI.Put_String("CnCNet", "DiscordInvites", Settings.Invites ? "1" : "0");
	ConfigINI.Put_String("CnCNet", "DiscordAppId", app.c_str());

	CnCNetSettingsType & mirror = CnCNet_Settings();
	mirror.DiscordStatus = Settings.Status;
	mirror.DiscordInvites = Settings.Invites;
	mirror.DiscordAppId = app;
}


void Discord_Change_Settings(bool status, bool invites)
{
	DiscordSettingsType settings = Discord_Settings();
	settings.Status = status;
	settings.Invites = invites;
	Discord_Store_Settings(settings);
	Discord_Refresh();
	if (DiscordSocial::Bridge_Installed()) {
		DiscordSocial::Pump();
	}
}


void Discord_Presence(char const * details, char const * state, time_t started)
{
	// Menu screens repeat the same status every frame; the unchanged case costs no allocation.
	static std::string raw_details;
	static std::string raw_state;
	static time_t raw_started = 0;
	char const * d = details != nullptr ? details : "";
	char const * s = state != nullptr ? state : "";
	if (Last.Show && started == raw_started && raw_details == d && raw_state == s) return;
	raw_details = d;
	raw_state = s;
	raw_started = started;

	WantType want;
	want.Show = true;
	want.Details = Fit_Line(details != nullptr ? details : "");
	want.State = Fit_Line(state != nullptr ? state : "");
	want.Started = (long long)started;
	Last = want;
	Post(want);
}


void Discord_Clear(void)
{
	Last = WantType();
	if (PartyWanted.Active) Discord_Clear_Party();
	else Post(WantType());
}


void Discord_Menus(void)
{
	Discord_Pump();
	if (Last.Show && Last.Details == "In the menus") return;
	Discord_Presence("In the menus", nullptr);
}


void Discord_Refresh(void)
{
	Post(Last);
}


bool Discord_Invites_Enabled(void)
{
	return(!PostShuttingDown && Plan(Discord_Settings()).Invites);
}


bool Discord_Share_Private(std::string const & invite)
{
	if (!Discord_Invites_Enabled() || !P2P::Epic_Relay_Available() || !RuleINI || !Last.Show) return(false);
	auto party = DiscordJoin::Private_Party(invite, Network_Build_Id(), Rulesets::Lobby_Hash());
	if (!party.Active) return(false);
	if (PartyWanted.Active) Discord_Clear_Party();
	PartyWanted = std::move(party);
	Post(Last, true);
	return(true);
}


bool Discord_Share_CnCNet(std::string const & code, int players, int seats)
{
	if (!Discord_Invites_Enabled() || !RuleINI || !Last.Show || !DiscordSocial::Auth_State().Connected) return(false);
	auto const ticket = CnCNetInvite::Parse(code);
	if (!ticket || ticket->Secret.Build != Network_Build_Id() || ticket->Secret.Rules != Rulesets::Lobby_Hash()) return(false);
	DiscordJoin::PartyType party{true, ticket->Party_Id(), players, seats, code};
	if (!DiscordJoin::Valid_Social_Party(party)) return(false);
	PartyWanted = std::move(party);
	Post(Last, true);
	return(true);
}


bool Discord_Review_Invite(void)
{
	if (!Discord_Invites_Enabled() || (!Joiner.Is_CnCNet() && !P2P::Epic_Relay_Available())
		|| !Joiner.Request_Secret(GetTickCount64())) return(false);
	if (DiscordSocial::Accept_Incoming_Invite(Joiner.Invite_Key(), Joiner.User_Id())) return(true);
	Joiner.Cancel();
	return(false);
}


void Discord_Clear_Party(void)
{
	if (!PartyWanted.Active) return;
	PartyWanted = DiscordJoin::PartyType();
	Requests.Clear();
	{
		std::lock_guard<std::mutex> guard(Lock);
		Replies.clear();
		std::erase_if(Inbox, [](InboxType const & item) {return(item.Event.Kind == DiscordJoin::EventType::JoinRequest);});
	}
	Post(Last, true);
}


static void Dispatch_Join_Event(DiscordJoin::EventType const & event, ULONGLONG now, bool from_bridge)
{
	using Event = DiscordJoin::EventType;
	if (event.Kind == Event::JoinRequest) {
		if (!PartyWanted.Active || (from_bridge && (event.PartyId != PartyWanted.Id || event.InviteKey.empty()))) return;
		Requests.Add(event.UserId, event.UserName, now, event.InviteKey);
	} else if (event.Kind == Event::Withdrawn) {
		if (Joiner.Stage() == DiscordJoin::JoinStage::Invitation && event.InviteKey == Joiner.Invite_Key()) Joiner.Cancel();
	} else if (!PartyWanted.Active && event.Kind == Event::Invitation) {
		Joiner.On_Invitation(event.InviteKey, event.UserId, event.PartyId, now);
	} else if (!PartyWanted.Active && event.Kind == Event::Join) {
		if (Joiner.On_Join_Event(event.Secret, now, event.PartyId)) DebugString("Discord: invitation received\n");
	}
}


void Discord_Poll_Join(void)
{
	if (PostShuttingDown) return;
	if (!SettingsRead) {
		Discord_Load_Settings();
	}
	bool const social = DiscordSocial::Bridge_Installed();
	if (social) {
		DiscordSocial::Pump();
	}
	// An invitation can arrive before the rules are loaded (the game started from Discord); it waits.
	if (RuleINI == nullptr) {
		return;
	}
	std::deque<InboxType> events;
	std::vector<DiscordJoin::EventType> social_events;
	if (social) {
		DiscordSocial::Poll_Join_Events(social_events);
	}
	{
		std::lock_guard<std::mutex> guard(Lock);
		if (!Inbox.empty()) events.swap(Inbox);
	}
	bool const invites_allowed = Plan(Settings).Invites;
	if (!invites_allowed) {
		events.clear();
		social_events.clear();
		Requests.Clear();
		Joiner.Cancel();
		Discord_Clear_Party();
	}
	ULONGLONG now = GetTickCount64();
	if (!events.empty() || !social_events.empty()) {
		Joiner.Set_Local(Network_Build_Id(), Rulesets::Lobby_Hash());
	}
	for (DiscordJoin::EventType const & event : social_events) {
		Dispatch_Join_Event(event, now, true);
	}
	for (InboxType const & item : events) {
		if (now - item.At > EVENT_LIFE_MS) continue;
		Dispatch_Join_Event(item.Event, now, false);
	}
	Joiner.Tick(now);
	Requests.Expire(now);
}


void Discord_Pump(void)
{
	Discord_Poll_Join();
}


DiscordJoin::JoinMachine & Discord_Joiner(void)
{
	return(Joiner);
}


DiscordJoin::RequestBook & Discord_Requests(void)
{
	return(Requests);
}


void Discord_Reply_Join(bool accept)
{
	DiscordJoin::RequestBook::RequestType request;
	if (!Requests.Front(request)) return;
	Requests.Remove_Front();
	if (!PartyWanted.Active || !Discord_Invites_Enabled()) return;
	if (!request.InviteKey.empty()) {
		DiscordSocial::Reply_Join(request.UserId, request.InviteKey, accept);
		return;
	}
	std::lock_guard<std::mutex> guard(Lock);
	if (Replies.size() < 8) Replies.push_back({request.UserId, PartyWanted.Id, accept});
	Wake.notify_all();
}


void Discord_Answer_Request(bool accept)
{
	Discord_Reply_Join(accept);
}


void Discord_Shutdown(void)
{
	Last = WantType();
	PartyWanted = DiscordJoin::PartyType();
	Joiner.Cancel();
	Requests.Clear();
	if (DiscordSocial::Bridge_Installed()) {
		DiscordSocial::Shutdown();
	}
	Post(WantType(), true);
	PostShuttingDown = true;
	std::unique_lock<std::mutex> guard(Lock);
	if (!Started) return;
	unsigned const wanted = Posted;
	Done.wait_for(guard, std::chrono::milliseconds(500), [wanted] {return((int)(Sent - wanted) >= 0);});
}
