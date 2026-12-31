/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "discordsocial.h"

#include "dbgprint.h"
#include "discordrpc.h"
#include "gamedirs.h"
#include "spawner.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>
#include <deque>
#include <vector>

namespace DiscordSocial
{
namespace
{

ULONGLONG const RESTART_COOLDOWN_MS = 5000;
int const MAX_SPAWN_FAILURES = 5;
size_t const EVENT_QUEUE_CAP = 16;
size_t const MAX_CHAT_QUEUE = 32;

struct BridgeProcessType
{
	HANDLE Process = nullptr;
	HANDLE Job = nullptr;
	HANDLE Input = nullptr;
	HANDLE Output = nullptr;
	std::wstring ExePath;
	std::wstring WorkingDir;
	DiscordSocialLogic::LineReader Reader;
	bool SpawnChecked = false;
	bool Installed = false;
	bool ShuttingDown = false;
	int Failures = 0;
	ULONGLONG LastSpawnMs = 0;
	std::string AppId;

	DiscordSocialLogic::AuthStateType Auth;
	std::string LastNotice;
	bool AuthDirty = false;
	ULONGLONG AuthChangedMs = 0;

	std::vector<DiscordSocialLogic::FriendInfoType> FriendList;
	bool FriendsDirty = false;

	std::deque<DiscordJoin::EventType> JoinEvents;
	std::string PrivateParty;
	std::string PendingFriend;
	ULONGLONG InviteDeadline = 0;

	DiscordSocialLogic::MatchmakerMachine Match;
	bool MatchDirty = false;

	bool HasPresence = false;
	std::string CachedPresenceCmd;
	std::string SentPresenceCmd;

	std::string RoomLobbyCmd;
	int LobbyMembers = 0;
	std::deque<DiscordSocialLogic::RoomLobbyChatType> ChatQueue;
};

BridgeProcessType & State(void)
{
	static BridgeProcessType instance;
	return(instance);
}

ULONGLONG Now_Ms(void)
{
	return(GetTickCount64());
}

bool File_Exists_W(std::wstring const & path)
{
	DWORD const attrs = GetFileAttributesW(path.c_str());
	return(attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

std::wstring Wide_From_Acp(std::string const & text)
{
	if (text.empty()) return(std::wstring());
	int const needed = MultiByteToWideChar(CP_ACP, 0, text.data(), (int)text.size(), nullptr, 0);
	if (needed <= 0) return(std::wstring());
	std::wstring out((size_t)needed, L'\0');
	MultiByteToWideChar(CP_ACP, 0, text.data(), (int)text.size(), out.data(), needed);
	return(out);
}

std::string Utf8_From_Wide(std::wstring const & text)
{
	if (text.empty()) return(std::string());
	int const needed = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
	if (needed <= 0) return(std::string());
	std::string out((size_t)needed, '\0');
	WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), needed, nullptr, nullptr);
	return(out);
}

bool Try_Folder(std::wstring const & base_dir, BridgeProcessType & s)
{
	if (base_dir.empty()) return(false);
	std::wstring dir = base_dir;
	if (dir.back() != L'\\' && dir.back() != L'/') dir.push_back(L'\\');
	dir += L"Discord";
	std::wstring const exe = dir + L"\\discord-bridge.exe";
	std::wstring const dll = dir + L"\\discord_partner_sdk.dll";
	if (File_Exists_W(exe) && File_Exists_W(dll)) {
		s.ExePath = exe;
		s.WorkingDir = dir;
		return(true);
	}
	return(false);
}

void Probe_Installation(BridgeProcessType & s)
{
	if (s.SpawnChecked) return;
	s.SpawnChecked = true;

	wchar_t mod[MAX_PATH] = {};
	DWORD const mod_len = GetModuleFileNameW(nullptr, mod, MAX_PATH);
	if (mod_len > 0 && mod_len < MAX_PATH) {
		std::wstring exe_dir(mod, mod_len);
		size_t const slash = exe_dir.find_last_of(L"\\/");
		if (slash != std::wstring::npos) {
			exe_dir.resize(slash);
			if (Try_Folder(exe_dir, s)) {
				s.Installed = true;
				return;
			}
		}
	}

	wchar_t cwd[MAX_PATH] = {};
	DWORD const cwd_len = GetCurrentDirectoryW(MAX_PATH, cwd);
	if (cwd_len > 0 && cwd_len < MAX_PATH) {
		if (Try_Folder(std::wstring(cwd, cwd_len), s)) {
			s.Installed = true;
			return;
		}
	}
	s.Installed = false;
}

void Close_Handles(BridgeProcessType & s, bool wait_graceful)
{
	if (s.Input != nullptr) {
		CloseHandle(s.Input);
		s.Input = nullptr;
	}
	if (s.Output != nullptr) {
		CloseHandle(s.Output);
		s.Output = nullptr;
	}
	if (s.Process != nullptr) {
		if (wait_graceful) {
			if (WaitForSingleObject(s.Process, 250) == WAIT_TIMEOUT) {
				TerminateProcess(s.Process, 0);
			}
		}
		CloseHandle(s.Process);
		s.Process = nullptr;
	}
	if (s.Job != nullptr) {
		CloseHandle(s.Job);
		s.Job = nullptr;
	}
	s.Reader.Reset();
	s.JoinEvents.clear();
	if (!s.PendingFriend.empty()) {
		s.PendingFriend.clear();
		s.LastNotice = "Discord disconnected before confirming the invite.";
	}
	s.Auth.BridgeReady = false;
	s.Auth.Connected = false;
	if (s.Auth.Status == DiscordSocialLogic::AuthStateType::Ready ||
		s.Auth.Status == DiscordSocialLogic::AuthStateType::Connecting ||
		s.Auth.Status == DiscordSocialLogic::AuthStateType::Refreshing ||
		s.Auth.Status == DiscordSocialLogic::AuthStateType::Authorizing) {
		s.Auth.Status = DiscordSocialLogic::AuthStateType::Disconnected;
		s.AuthDirty = true;
	}
	s.SentPresenceCmd.clear();
	s.LobbyMembers = 0;
}

bool Send_Line(std::string const & line)
{
	if (Spawner_Background()) return(false);
	BridgeProcessType & s = State();
	if (s.Input == nullptr || s.Process == nullptr) return(false);
	if (WaitForSingleObject(s.Process, 0) != WAIT_TIMEOUT) return(false);

	DWORD wrote = 0;
	if (!WriteFile(s.Input, line.data(), (DWORD)line.size(), &wrote, nullptr) || wrote != line.size()) {
		DebugString("DiscordSocial: failed to write bridge stdin pipe\n");
		Close_Handles(s, false);
		return(false);
	}
	return(true);
}

bool Spawn_Bridge(std::string const & app_id)
{
	BridgeProcessType & s = State();
	if (!s.Installed || s.ShuttingDown || Spawner_Background()) return(false);
	if (s.Process != nullptr) return(true);
	if (s.Failures >= MAX_SPAWN_FAILURES) return(false);

	ULONGLONG const now = Now_Ms();
	if (s.LastSpawnMs != 0 && now - s.LastSpawnMs < RESTART_COOLDOWN_MS) {
		return(false);
	}
	s.LastSpawnMs = now;

	SECURITY_ATTRIBUTES inheritable = {sizeof(inheritable), nullptr, TRUE};
	HANDLE in_read = nullptr;
	HANDLE in_write = nullptr;
	HANDLE out_read = nullptr;
	HANDLE out_write = nullptr;
	if (!CreatePipe(&in_read, &in_write, &inheritable, 65536)) return(false);
	if (!CreatePipe(&out_read, &out_write, &inheritable, 65536)) {
		CloseHandle(in_read);
		CloseHandle(in_write);
		return(false);
	}
	SetHandleInformation(in_write, HANDLE_FLAG_INHERIT, 0);
	SetHandleInformation(out_read, HANDLE_FLAG_INHERIT, 0);
	HANDLE const nul = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable, OPEN_EXISTING, 0, nullptr);

	HANDLE inherit[3] = {in_read, out_write, nul};
	SIZE_T attr_size = 0;
	InitializeProcThreadAttributeList(nullptr, 1, 0, &attr_size);
	std::vector<char> storage(attr_size);
	LPPROC_THREAD_ATTRIBUTE_LIST attributes = (LPPROC_THREAD_ATTRIBUTE_LIST)storage.data();
	bool const listed = nul != INVALID_HANDLE_VALUE && attr_size > 0 && InitializeProcThreadAttributeList(attributes, 1, 0, &attr_size);
	bool ok = listed && UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit, sizeof(inherit), nullptr, nullptr);

	STARTUPINFOEXW startup = {};
	startup.StartupInfo.cb = sizeof(startup);
	startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	startup.StartupInfo.hStdInput = in_read;
	startup.StartupInfo.hStdOutput = out_write;
	startup.StartupInfo.hStdError = nul;
	startup.lpAttributeList = attributes;

	wchar_t game_exe[MAX_PATH] = {};
	DWORD const game_len = GetModuleFileNameW(nullptr, game_exe, MAX_PATH);
	std::wstring game_exe_w = (game_len > 0 && game_len < MAX_PATH) ? std::wstring(game_exe, game_len) : L"Game.exe";
	std::wstring auth_file_w = Wide_From_Acp(User_File_Write_Name("Profiles\\discord_auth.ini"));

	wchar_t pid_buf[32];
	swprintf(pid_buf, 32, L"%lu", (unsigned long)GetCurrentProcessId());
	std::wstring app_w = Wide_From_Acp(app_id);

	std::wstring cmd = L"\"" + s.ExePath + L"\" --app-id " + app_w +
		L" --game-pid " + pid_buf +
		L" --game-exe \"" + game_exe_w + L"\"";
	if (!auth_file_w.empty()) {
		cmd += L" --auth-file \"" + auth_file_w + L"\"";
	}

	PROCESS_INFORMATION process = {};
	ok = ok && CreateProcessW(
		s.ExePath.c_str(),
		cmd.data(),
		nullptr,
		nullptr,
		TRUE,
		EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED | BELOW_NORMAL_PRIORITY_CLASS,
		nullptr,
		s.WorkingDir.c_str(),
		&startup.StartupInfo,
		&process);
	DWORD const err = ok ? 0 : GetLastError();
	if (listed) DeleteProcThreadAttributeList(attributes);
	CloseHandle(in_read);
	CloseHandle(out_write);
	if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);

	if (!ok) {
		CloseHandle(in_write);
		CloseHandle(out_read);
		s.Failures++;
		DebugString("DiscordSocial: failed to launch discord-bridge.exe (error %lu)\n", (unsigned long)err);
		return(false);
	}

	HANDLE const job = CreateJobObjectW(nullptr, nullptr);
	if (job != nullptr) {
		JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit = {};
		limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
		SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof(limit));
		AssignProcessToJobObject(job, process.hProcess);
	}
	ResumeThread(process.hThread);
	CloseHandle(process.hThread);

	s.Process = process.hProcess;
	s.Job = job;
	s.Input = in_write;
	s.Output = out_read;
	s.AppId = app_id;
	s.SentPresenceCmd.clear();
	DebugString("DiscordSocial: launched discord-bridge.exe (pid %lu)\n", (unsigned long)process.dwProcessId);
	return(true);
}

void Flush_Cached_State(BridgeProcessType & s, DiscordPolicy::PlanType const & plan)
{
	if (!s.Auth.BridgeReady) return;
	if (s.HasPresence && plan.Status && s.CachedPresenceCmd != s.SentPresenceCmd) {
		if (Send_Line(s.CachedPresenceCmd)) {
			s.SentPresenceCmd = s.CachedPresenceCmd;
		}
	}
	if (!s.RoomLobbyCmd.empty() && s.Auth.Connected) {
		Send_Line(s.RoomLobbyCmd);
		s.RoomLobbyCmd.clear();
	}
}

void Handle_Bridge_Event(BridgeProcessType & s, DiscordSocialLogic::BridgeEventType const & ev, DiscordPolicy::PlanType const & plan)
{
	using Ev = DiscordSocialLogic::BridgeEventType;
	switch (ev.Kind) {
		case Ev::BridgeReady:
			s.Failures = 0;
			DiscordSocialLogic::Apply_Auth_Event(s.Auth, ev);
			s.AuthDirty = true;
			DebugString("DiscordSocial: bridge ready (SDK %s)\n", ev.Text.c_str());
			Flush_Cached_State(s, plan);
			break;

		case Ev::AuthState:
		case Ev::AuthError:
		case Ev::DesktopUser: {
			DiscordSocialLogic::AuthStateType::StatusType const before = s.Auth.Status;
			DiscordSocialLogic::Apply_Auth_Event(s.Auth, ev);
			if (!s.Auth.Connected && !s.PendingFriend.empty()) {
				s.PendingFriend.clear();
				s.LastNotice = "Discord disconnected before confirming the invite.";
			}
			if (ev.Kind == Ev::AuthState && s.Auth.Status != before) {
				s.AuthChangedMs = Now_Ms();
				DebugString("DiscordSocial: account %s (%s)\n", DiscordSocialLogic::Auth_Status_Name(s.Auth.Status), s.Auth.Detail.c_str());
			}
			if (ev.Kind == Ev::AuthError) {
				DebugString("DiscordSocial: auth error [%s]\n", ev.Secondary.c_str());
			} else if (ev.Kind == Ev::AuthState && ev.Text == "ready") {
				Flush_Cached_State(s, plan);
			}
			s.AuthDirty = true;
			break;
		}

		case Ev::Relationships:
			s.FriendList = ev.Friends;
			s.FriendsDirty = true;
			break;

		case Ev::ActivityJoin:
			if (plan.Invites && s.JoinEvents.size() < EVENT_QUEUE_CAP) {
				DiscordJoin::EventType join;
				join.Kind = DiscordJoin::EventType::Join;
				join.Secret = ev.Secret;
				join.PartyId = ev.PartyId;
				s.JoinEvents.push_back(std::move(join));
			}
			break;

		case Ev::ActivityJoinRequest:
		case Ev::ActivityInvite:
			if (plan.Invites && s.JoinEvents.size() < EVENT_QUEUE_CAP && !ev.InviteKey.empty() && ev.InviteKey.size() <= 41) {
				DiscordJoin::EventType event;
				if (ev.Kind == Ev::ActivityJoinRequest) {
					if (!ev.BoolFlag || s.PrivateParty.empty() || ev.PartyId != s.PrivateParty) break;
					event.Kind = DiscordJoin::EventType::JoinRequest;
				} else {
					event.Kind = ev.BoolFlag ? DiscordJoin::EventType::Invitation : DiscordJoin::EventType::Withdrawn;
				}
				event.UserId = ev.UserId;
				event.UserName = !ev.DisplayName.empty() ? ev.DisplayName : ev.Username;
				event.PartyId = ev.PartyId;
				event.InviteKey = ev.InviteKey;
				s.JoinEvents.push_back(std::move(event));
			}
			break;

		case Ev::InviteResult:
			if (s.PendingFriend.empty() || ev.UserId != s.PendingFriend) break;
			s.PendingFriend.clear();
			s.LastNotice = ev.BoolFlag ? "Discord invite sent" : "Discord could not send the invite. Check your connection and retry.";
			s.AuthDirty = true;
			DebugString("DiscordSocial: invite_result ok=%d\n", ev.BoolFlag ? 1 : 0);
			break;

		case Ev::MatchHostNeeded:
			s.Match.On_Host_Needed(ev.LobbyId, ev.Count);
			s.MatchDirty = true;
			break;

		case Ev::MatchFound:
			s.Match.On_Match_Found(ev.Secret, ev.UserId, ev.DisplayName);
			s.MatchDirty = true;
			break;

		case Ev::MatchPublished:
			s.Match.On_Host_Published(s.Match.State().HostJoinSecret);
			s.MatchDirty = true;
			break;

		case Ev::MatchError:
			s.Match.On_Error(ev.Text);
			s.MatchDirty = true;
			break;

		case Ev::MatchState:
			if (ev.Text == "idle") {
				s.Match.Stop();
				s.MatchDirty = true;
			}
			break;

		case Ev::RoomLobbyState:
			s.LobbyMembers = ev.Count;
			break;

		case Ev::RoomLobbyChat:
			if (s.ChatQueue.size() < MAX_CHAT_QUEUE) {
				DiscordSocialLogic::RoomLobbyChatType chat;
				chat.LobbyId = ev.Secondary;
				chat.AuthorId = ev.UserId;
				chat.Author = ev.DisplayName;
				chat.Content = ev.Text;
				chat.FromGame = ev.BoolFlag;
				s.ChatQueue.push_back(std::move(chat));
			}
			break;

		case Ev::RoomLobbyClosed:
			s.LobbyMembers = 0;
			break;

		case Ev::SdkLog:
			if (ev.Text.find("TSJ1") == std::string::npos) DebugString("DiscordSDK [%s]: %s\n", ev.Level.c_str(), ev.Text.c_str());
			break;

		default:
			break;
	}
}

DiscordPolicy::PlanType Current_Plan(std::string & out_app_id)
{
	DiscordSettingsType const & settings = Discord_Settings();
	out_app_id = settings.AppId.empty() ? std::string(DISCORD_DEFAULT_APP_ID) : settings.AppId;
	return(DiscordPolicy::Decide(Discord_Available && settings.Status, settings.Invites, Spawner_Background()));
}

} // namespace


bool Bridge_Installed(void)
{
	BridgeProcessType & s = State();
	Probe_Installation(s);
	return(s.Installed);
}


void Pump(void)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	if (s.ShuttingDown) return;
	Probe_Installation(s);
	if (!s.Installed) return;

	std::string app_id;
	DiscordPolicy::PlanType const plan = Current_Plan(app_id);
	if (!plan.Invites) {
		s.JoinEvents.clear();
		if (!s.PrivateParty.empty()) Clear_Presence();
	}
	if (!plan.Status) {
		if (s.Process != nullptr) {
			Send_Line(DiscordSocialLogic::Cmd_Shutdown());
			Close_Handles(s, true);
		}
		return;
	}

	if (s.Process != nullptr && (s.AppId != app_id || WaitForSingleObject(s.Process, 0) != WAIT_TIMEOUT)) {
		bool const exited = WaitForSingleObject(s.Process, 0) != WAIT_TIMEOUT;
		if (exited) {
			DebugString("DiscordSocial: discord-bridge.exe exited unexpectedly\n");
			s.Failures++;
		}
		Close_Handles(s, false);
	}

	if (s.Process == nullptr) {
		if (!Spawn_Bridge(app_id)) return;
	}

	// Non-blocking drain up to 64 KB per frame from bridge stdout.
	size_t total_read = 0;
	while (s.Output != nullptr && total_read < 65536) {
		DWORD waiting = 0;
		if (!PeekNamedPipe(s.Output, nullptr, 0, nullptr, &waiting, nullptr)) {
			Close_Handles(s, false);
			break;
		}
		if (waiting == 0) break;
		char buf[4096];
		DWORD to_read = waiting < (DWORD)sizeof(buf) ? waiting : (DWORD)sizeof(buf);
		DWORD got = 0;
		if (!ReadFile(s.Output, buf, to_read, &got, nullptr) || got == 0) {
			Close_Handles(s, false);
			break;
		}
		s.Reader.Feed(buf, got);
		total_read += got;
	}

	std::string line;
	while (s.Reader.Next(line)) {
		DiscordSocialLogic::BridgeEventType ev;
		if (DiscordSocialLogic::Parse_Bridge_Event(line, ev)) {
			Handle_Bridge_Event(s, ev, plan);
		}
	}

	if (!s.PendingFriend.empty() && Now_Ms() >= s.InviteDeadline) {
		s.PendingFriend.clear();
		s.LastNotice = "Discord did not confirm delivery. Check with your friend before trying again.";
	}
	if (s.Match.Tick(Now_Ms())) {
		Send_Line(DiscordSocialLogic::Cmd_Matchmake_Stop());
		s.MatchDirty = true;
	}

	Flush_Cached_State(s, plan);
}


void Shutdown(void)
{
	BridgeProcessType & s = State();
	s.ShuttingDown = true;
	if (Spawner_Background()) return;
	if (s.Process == nullptr) return;
	Send_Line(DiscordSocialLogic::Cmd_Clear_Presence());
	Send_Line(DiscordSocialLogic::Cmd_Shutdown());
	Close_Handles(s, true);
	s.HasPresence = false;
	s.CachedPresenceCmd.clear();
	s.SentPresenceCmd.clear();
	s.Match.Stop();
}


void Set_Presence(char const * details, char const * state, long long started, DiscordJoin::PartyType const & party, bool invites_enabled)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	Probe_Installation(s);
	if (!s.Installed) return;

	std::string d = details != nullptr ? details : "";
	std::string st = state != nullptr ? state : "";
	std::string app_id;
	DiscordPolicy::PlanType const plan = Current_Plan(app_id);
	if (!plan.Status) return;
	bool const sharing = plan.Invites && invites_enabled && DiscordJoin::Valid_Social_Party(party);
	std::string const id = sharing ? party.Id : std::string();
	if (id != s.PrivateParty) {
		s.LastNotice.clear();
		s.PendingFriend.clear();
		s.PrivateParty = id;
	}
	std::string cmd = DiscordSocialLogic::Cmd_Presence(d, st, started, sharing ? party : DiscordJoin::PartyType{});
	s.HasPresence = true;
	s.CachedPresenceCmd = cmd;

	if (s.Process == nullptr) {
		Spawn_Bridge(app_id);
	}
	if (s.Auth.BridgeReady && s.CachedPresenceCmd != s.SentPresenceCmd) {
		if (Send_Line(s.CachedPresenceCmd)) {
			s.SentPresenceCmd = s.CachedPresenceCmd;
		}
	}
}


void Clear_Presence(void)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	s.HasPresence = false;
	s.PrivateParty.clear();
	s.PendingFriend.clear();
	s.CachedPresenceCmd.clear();
	s.SentPresenceCmd.clear();
	if (s.Process != nullptr && s.Auth.BridgeReady) {
		Send_Line(DiscordSocialLogic::Cmd_Clear_Presence());
	}
}


bool Poll_Join_Events(std::vector<DiscordJoin::EventType> & out_events)
{
	if (Spawner_Background()) return(false);
	BridgeProcessType & s = State();
	if (s.JoinEvents.empty()) return(false);
	while (!s.JoinEvents.empty()) {
		out_events.push_back(std::move(s.JoinEvents.front()));
		s.JoinEvents.pop_front();
	}
	return(!out_events.empty());
}


void Reply_Join(std::string const & user_id, std::string const & key, bool accept)
{
	if (!Discord_Invites_Enabled() || State().PrivateParty.empty() || key.empty()) return;
	Send_Line(DiscordSocialLogic::Cmd_Reply_Join(user_id, key, accept));
}


void Auth_Connect(void)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	Probe_Installation(s);
	if (!s.Installed) return;

	std::string app_id;
	DiscordPolicy::PlanType const plan = Current_Plan(app_id);
	if (!plan.Status) return;

	if (s.Process == nullptr) {
		s.Failures = 0;
		s.LastSpawnMs = 0;
		if (!Spawn_Bridge(app_id)) return;
	}
	// A click while the saved session is still being restored waits for it, unless that has stalled.
	if (!DiscordSocialLogic::Auth_Connect_Needed(s.Auth) && (s.Auth.Status == DiscordSocialLogic::AuthStateType::Ready || Now_Ms() - s.AuthChangedMs < 30000)) {
		return;
	}
	s.Auth.LastError.clear();
	s.Auth.Status = DiscordSocialLogic::AuthStateType::Authorizing;
	s.AuthDirty = true;
	Send_Line(DiscordSocialLogic::Cmd_Auth_Connect());
}


void Auth_Provisional(int external_auth_type, std::string const & external_auth_token)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	Probe_Installation(s);
	if (!s.Installed) return;
	std::string app_id;
	DiscordPolicy::PlanType const plan = Current_Plan(app_id);
	if (!plan.Status) return;
	if (s.Process == nullptr && !Spawn_Bridge(app_id)) return;

	std::string cmd = "{\"cmd\":\"auth_provisional\",\"external_auth_type\":" + std::to_string(external_auth_type) +
		",\"external_auth_token\":" + DiscordSocialLogic::Json_Quote(external_auth_token) + "}\n";
	Send_Line(cmd);
}


void Auth_Disconnect(void)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	s.Match.Stop();
	s.FriendList.clear();
	s.FriendsDirty = true;
	s.LastNotice.clear();
	s.JoinEvents.clear();
	s.PendingFriend.clear();
	Send_Line(DiscordSocialLogic::Cmd_Auth_Disconnect());
}


DiscordSocialLogic::AuthStateType const & Auth_State(void)
{
	return(State().Auth);
}


std::string const & Last_Notice(void)
{
	return(State().LastNotice);
}


bool Consume_Auth_Dirty(void)
{
	BridgeProcessType & s = State();
	bool const dirty = s.AuthDirty;
	s.AuthDirty = false;
	return(dirty);
}


std::vector<DiscordSocialLogic::FriendInfoType> const & Friends(void)
{
	return(State().FriendList);
}


void Refresh_Relationships(void)
{
	if (Spawner_Background()) return;
	Send_Line(DiscordSocialLogic::Cmd_Refresh_Relationships());
}


bool Send_Invite(std::string const & user_id, std::string const & content)
{
	BridgeProcessType & s = State();
	if (!Discord_Invites_Enabled() || !s.Auth.BridgeReady || !s.Auth.Connected || !s.HasPresence
		|| s.PrivateParty.empty() || s.CachedPresenceCmd != s.SentPresenceCmd || !s.PendingFriend.empty()
		|| !DiscordSocialLogic::Parse_UInt64_String(user_id)) return(false);
	s.LastNotice.clear();
	if (!Send_Line(DiscordSocialLogic::Cmd_Send_Invite(user_id, content, s.PrivateParty))) return(false);
	s.PendingFriend = user_id;
	s.InviteDeadline = Now_Ms() + 30000;
	return(true);
}


bool Consume_Friends_Dirty(void)
{
	BridgeProcessType & s = State();
	bool const dirty = s.FriendsDirty;
	s.FriendsDirty = false;
	return(dirty);
}


bool Accept_Incoming_Invite(std::string const & invite_key, std::string const & user_id)
{
	return(Discord_Invites_Enabled() && State().Auth.Connected && !invite_key.empty()
		&& Send_Line(DiscordSocialLogic::Cmd_Accept_Invite(invite_key, user_id)));
}


void Matchmake_Start(std::string const & bucket, std::string const & player_name, unsigned host_wait_ms)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	std::string app_id;
	DiscordPolicy::PlanType const plan = Current_Plan(app_id);
	if (!DiscordSocialLogic::Can_Matchmake(s.Installed, false, plan, s.Auth)) {
		s.Match.On_Error("Connect your Discord account in Options -> Interface first");
		s.MatchDirty = true;
		return;
	}
	s.Match.Start(bucket, Now_Ms());
	s.MatchDirty = true;
	Send_Line(DiscordSocialLogic::Cmd_Matchmake_Start(bucket, host_wait_ms, player_name));
}


void Matchmake_Publish(std::string const & bucket, std::string const & host_join_secret, std::string const & host_name, std::string const & map_name)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	s.Match.On_Host_Published(host_join_secret);
	s.MatchDirty = true;
	Send_Line(DiscordSocialLogic::Cmd_Matchmake_Publish(bucket, host_join_secret, host_name, map_name));
}


void Matchmake_Stop(void)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	if (s.Match.State().Stage == DiscordSocialLogic::MatchStage::Idle) return;
	s.Match.Stop();
	s.MatchDirty = true;
	Send_Line(DiscordSocialLogic::Cmd_Matchmake_Stop());
}


DiscordSocialLogic::MatchStateType const & Match_State(void)
{
	return(State().Match.State());
}


bool Consume_Match_Dirty(void)
{
	BridgeProcessType & s = State();
	bool const dirty = s.MatchDirty;
	s.MatchDirty = false;
	return(dirty);
}


void Room_Lobby_Sync(
	std::string const & secret,
	bool is_host,
	std::string const & room_name,
	std::string const & map_name,
	std::string const & mode_name,
	int players,
	int max_players,
	std::string const & player_name)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	if (!s.Installed || secret.empty()) return;
	std::string cmd = DiscordSocialLogic::Cmd_Room_Lobby_Sync(
		secret, is_host, room_name, map_name, mode_name, players, max_players, player_name);
	if (!s.Auth.Connected) {
		s.RoomLobbyCmd = cmd;
		return;
	}
	Send_Line(cmd);
}


void Room_Lobby_Leave(void)
{
	if (Spawner_Background()) return;
	BridgeProcessType & s = State();
	s.RoomLobbyCmd.clear();
	s.LobbyMembers = 0;
	s.ChatQueue.clear();
	Send_Line(DiscordSocialLogic::Cmd_Room_Lobby_Leave());
}


void Room_Lobby_Send_Chat(std::string const & content)
{
	if (Spawner_Background()) return;
	if (!content.empty()) {
		Send_Line(DiscordSocialLogic::Cmd_Room_Lobby_Chat(content));
	}
}


bool Poll_Room_Lobby_Chat(DiscordSocialLogic::RoomLobbyChatType & out_chat)
{
	if (Spawner_Background()) return(false);
	BridgeProcessType & s = State();
	if (s.ChatQueue.empty()) return(false);
	out_chat = std::move(s.ChatQueue.front());
	s.ChatQueue.pop_front();
	return(true);
}


int Room_Lobby_Member_Count(void)
{
	return(State().LobbyMembers);
}

} // namespace DiscordSocial
