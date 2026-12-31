/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "epicpipe.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <string>
#include <thread>
#include <utility>

namespace P2P {

namespace {

constexpr std::size_t MAX_PACKET = 1100;
constexpr std::size_t MAX_RELAY_LINE = 5 + 2 * MAX_PACKET + 1;	// "DATA ", payload and optional CR.
constexpr std::size_t MAX_PROFILE_LINE = 8 + 2 * 16384;			// "PROFILE " and a hex-encoded record.
constexpr std::size_t MAX_REPLIES = 4;
constexpr std::size_t MAX_NEWS = 4096;							// Lines pile up while a match runs or the menu stands still.
constexpr std::size_t MAX_OUTPUT = 65536;
constexpr std::size_t MAX_PACKETS = 64;
constexpr ULONGLONG HAND_OVER_WAIT = 3000;
constexpr DWORD GOODBYE_WAIT = 2500;							// The lobby's helper takes up to two seconds to leave a game.

enum class HelperType {RELAY, LOBBY, PROFILE};
enum class PipeStatus {OK, LOST, INVALID};

struct HandleCloser
{
	void operator ()(HANDLE handle) const {CloseHandle(handle);}
};

using HandleType = std::unique_ptr<void, HandleCloser>;


std::wstring Helper_Path(HelperType helper)
{
	std::wstring path(32768, L'\0');
	DWORD const length = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
	if (!length || length >= path.size()) return(std::wstring());
	path.resize(length);
	std::size_t const slash = path.find_last_of(L"\\/");
	if (slash == std::wstring::npos) return(std::wstring());
	path.resize(slash + 1);
	path += helper == HelperType::PROFILE ? L"Epic\\epicprofile.exe" : L"Epic\\epicrelay.exe";
	DWORD const attributes = GetFileAttributesW(path.c_str());
	if (attributes == INVALID_FILE_ATTRIBUTES || (attributes & FILE_ATTRIBUTE_DIRECTORY)) return(std::wstring());
	return(path);
}


// Only the game end is nonblocking. Both ends are open before the child receives its handle.
bool Open_Stream(bool writing, HandleType & game, HandleType & child)
{
	LARGE_INTEGER ticks;
	QueryPerformanceCounter(&ticks);
	std::wstring const name = L"\\\\.\\pipe\\OpenTS-helper-" + std::to_wstring(GetCurrentProcessId()) + L"-"
		+ std::to_wstring(ticks.QuadPart) + (writing ? L"-send" : L"-receive");
	DWORD const mode = writing ? PIPE_ACCESS_OUTBOUND : PIPE_ACCESS_INBOUND;
	HANDLE const pipe = CreateNamedPipeW(name.c_str(), mode | FILE_FLAG_FIRST_PIPE_INSTANCE,
		PIPE_TYPE_BYTE | PIPE_NOWAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, MAX_OUTPUT, MAX_OUTPUT, 0, nullptr);
	if (pipe == INVALID_HANDLE_VALUE) return(false);
	game.reset(pipe);

	SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
	HANDLE const other = CreateFileW(name.c_str(), writing ? GENERIC_READ : GENERIC_WRITE, 0, &inherit, OPEN_EXISTING, 0, nullptr);
	if (other == INVALID_HANDLE_VALUE) return(false);
	child.reset(other);
	return(true);
}


int Digit(char ch)
{
	if (ch >= '0' && ch <= '9') return(ch - '0');
	if (ch >= 'a' && ch <= 'f') return(ch - 'a' + 10);
	if (ch >= 'A' && ch <= 'F') return(ch - 'A' + 10);
	return(-1);
}


bool Identifier(std::string_view text)
{
	return(text.size() == 32 && std::all_of(text.begin(), text.end(), [](char ch) {return(Digit(ch) >= 0);}));
}


bool Take(auto & queue, auto & first)
{
	if (queue.empty()) return(false);
	first = std::move(queue.front());
	queue.pop_front();
	return(true);
}


class HelperPipeClass
{
	public:
		explicit HelperPipeClass(HelperType helper, wchar_t const * mode = L"");
		~HelperPipeClass(void);
		bool Is_Open(void) const {return(Process != nullptr);}
		bool Drained(void) const {return(Pending.empty());}
		bool Send(std::string_view line);
		PipeStatus Pump(auto deliver);
		void Close(void);
		bool Release(void);

	private:
		bool Start(void);

		HelperType const Helper;
		std::wstring const Mode;
		HandleType Job;
		HandleType Process;
		HandleType Input;
		HandleType Output;
		std::string Pending;
		std::string Line;
};


HelperPipeClass::HelperPipeClass(HelperType helper, wchar_t const * mode) : Helper(helper), Mode(mode)
{
	if (!Start()) Close();
}


HelperPipeClass::~HelperPipeClass(void)
{
	// Closing stdin gives the helper a short chance to sign out before its job closes.
	Input.reset();
	if (!Process) return;
	if (Helper == HelperType::PROFILE) {
		// A finished backup closes in the running menu, which must not wait.
		std::thread([process = std::move(Process), job = std::move(Job)]() {WaitForSingleObject(process.get(), 100);}).detach();
	} else if (Helper == HelperType::LOBBY) {
		Close();
	} else {
		WaitForSingleObject(Process.get(), 100);
	}
}


bool HelperPipeClass::Start(void)
{
	std::wstring const exe = Helper_Path(Helper);
	if (exe.empty()) return(false);
	std::wstring const directory = exe.substr(0, exe.find_last_of(L'\\'));

	Job.reset(CreateJobObjectW(nullptr, nullptr));
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
	// The lobby's helper ends by itself once its pipes close, so that it can leave its game at Epic even after a crash here.
	if (Helper != HelperType::LOBBY) limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
	// A browser started for the sign-in must not close with the helper.
	if (Helper == HelperType::PROFILE) limit.BasicLimitInformation.LimitFlags |= JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK;
	if (!Job || !SetInformationJobObject(Job.get(), JobObjectExtendedLimitInformation, &limit, sizeof(limit))) return(false);

	HandleType child_in, child_out;
	if (!Open_Stream(true, Input, child_in) || !Open_Stream(false, Output, child_out)) return(false);
	SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
	HANDLE const sink = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inherit, OPEN_EXISTING, 0, nullptr);
	if (sink == INVALID_HANDLE_VALUE) return(false);
	HandleType child_err(sink);

	SIZE_T size = 0;
	InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
	std::vector<std::uint8_t> storage(size);
	auto const attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
	if (!size || !InitializeProcThreadAttributeList(attributes, 1, 0, &size)) return(false);
	STARTUPINFOEXW startup{};
	startup.StartupInfo.cb = sizeof(startup);
	startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
	startup.StartupInfo.hStdInput = child_in.get();
	startup.StartupInfo.hStdOutput = child_out.get();
	startup.StartupInfo.hStdError = child_err.get();
	startup.lpAttributeList = attributes;
	PROCESS_INFORMATION process{};
	std::wstring command = L"\"" + exe + L"\"" + Mode;
	HANDLE handles[] = {child_in.get(), child_out.get(), child_err.get()};
	bool const created = UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles), nullptr, nullptr)
		&& CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE, EXTENDED_STARTUPINFO_PRESENT | CREATE_NO_WINDOW | CREATE_SUSPENDED,
			nullptr, directory.c_str(), &startup.StartupInfo, &process);
	DeleteProcThreadAttributeList(attributes);
	if (!created) return(false);

	Process.reset(process.hProcess);
	HandleType thread(process.hThread);
	if (!AssignProcessToJobObject(Job.get(), Process.get()) || ResumeThread(thread.get()) == DWORD(-1)) {
		TerminateProcess(Process.get(), EXIT_FAILURE);
		return(false);
	}
	return(true);
}


void HelperPipeClass::Close(void)
{
	Pending.clear();
	Line.clear();
	Input.reset();
	Output.reset();
	if (Helper == HelperType::LOBBY && Process) {
		std::thread([process = std::move(Process)]() {
			if (WaitForSingleObject(process.get(), GOODBYE_WAIT) == WAIT_TIMEOUT) TerminateProcess(process.get(), EXIT_FAILURE);
		}).detach();
	}
	Process.reset();
	Job.reset();
}


// Lets go of the helper without ending it.
bool HelperPipeClass::Release(void)
{
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
	if (!Is_Open() || !SetInformationJobObject(Job.get(), JobObjectExtendedLimitInformation, &limit, sizeof(limit))) return(false);
	Process.reset();
	Close();
	return(true);
}


bool HelperPipeClass::Send(std::string_view line)
{
	if (!Is_Open() || line.empty() || line.size() > (Helper == HelperType::PROFILE ? MAX_PROFILE_LINE : MAX_RELAY_LINE)
		|| Pending.size() + line.size() + 1 > MAX_OUTPUT
		|| !std::all_of(line.begin(), line.end(), [](char ch) {return(ch >= ' ' && ch <= '~');})) return(false);
	Pending += line;
	Pending += '\n';
	return(true);
}


PipeStatus HelperPipeClass::Pump(auto deliver)
{
	if (!Is_Open()) return(PipeStatus::LOST);
	std::size_t const limit = Helper == HelperType::PROFILE ? MAX_PROFILE_LINE : MAX_RELAY_LINE;
	// Sample exit before draining so a final ERROR line cannot race the exit check.
	bool const exited = WaitForSingleObject(Process.get(), 0) != WAIT_TIMEOUT;
	std::array<char, 8192> bytes;
	for (int i = 0; i < 8; i++) {
		DWORD read = 0;
		if (!ReadFile(Output.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr)) {
			if (GetLastError() == ERROR_NO_DATA) break;
			return(Line.empty() ? PipeStatus::LOST : PipeStatus::INVALID);
		}
		if (!read) break;
		for (DWORD index = 0; index < read; index++) {
			char const ch = bytes[index];
			if (ch == '\n') {
				if (Line.empty() || !deliver(Line)) return(PipeStatus::INVALID);
				Line.clear();
			} else if (Line.size() == limit || ((ch < ' ' || ch > '~') && !(ch == '\r' && Helper != HelperType::PROFILE))) {
				return(PipeStatus::INVALID);
			} else {
				Line += ch;
			}
		}
	}

	if (exited) return(Line.empty() ? PipeStatus::LOST : PipeStatus::INVALID);
	if (!Pending.empty()) {
		DWORD wrote = 0;
		if (!WriteFile(Input.get(), Pending.data(), static_cast<DWORD>(Pending.size()), &wrote, nullptr)) return(PipeStatus::LOST);
		Pending.erase(0, wrote);
	}
	return(PipeStatus::OK);
}


// What the lobby's helper says about the room, about the game it belongs to, and about everything else.
constexpr std::string_view ROOM_LINES[] = {"BRIDGE", "UP", "DOWN"};
constexpr std::string_view GAME_LINES[] = {"LOBBY", "REFUSED", "MEMBER", "NAME", "GONE", "CLOSED"};
constexpr std::string_view LIST_LINES[] = {"SIGNIN", "ME", "REGION", "GAME", "GAMEREGION", "LISTED", "UNLISTED"};


bool Is_Among(auto const & words, std::string_view line)
{
	return(std::ranges::find(words, line.substr(0, line.find(' '))) != std::end(words));
}


class EpicPipeClass final : public LobbyRelayInterface
{
	public:
		explicit EpicPipeClass(HelperType helper, wchar_t const * mode = L"") : Pipe(helper, mode), Lobby(helper == HelperType::LOBBY)
		{
			if (!Pipe.Is_Open()) Fail(RelayError::UNAVAILABLE);
		}
		void Tick(void) override;
		RelayError Error(void) const override {return(Failure);}
		std::string_view Local_Id(void) const override {return(Local);}
		bool Pair(std::string_view peer, std::string_view socket) override;
		bool Connected(void) const override {return(Active);}
		bool Send(ViewType data) override;
		bool Receive(BytesType & data) override {return(Active && Take(Received, data));}
		bool Open_Room(std::string_view host, std::string_view socket) override;
		bool Add_Player(std::string_view id, std::uint32_t lobby, std::uint32_t match) override;
		bool Drop_Player(std::string_view id) override;
		bool Reaches(std::string_view id) const override;
		bool Open_Bridge(void) override;
		int Bridge_Port(void) const override {return(Port);}
		bool Hand_Over(unsigned long process) override;
		bool Tell(std::string_view line) override {return(!Local.empty() && !Leaving && Pipe.Send(line));}
		bool Hear(std::string & line) override {return(Take(News, line));}
		bool Leave_Room(void) override;

	private:
		void Fail(RelayError error);
		void Parse(std::string_view line);

		HelperPipeClass Pipe;
		bool const Lobby;
		RelayError Failure = RelayError::NONE;
		std::string Local;
		bool Paired = false;
		bool Active = false;
		bool Bridged = false;
		bool Leaving = false;
		bool Left = false;
		bool Room = false;
		int Port = 0;
		std::map<std::string, bool, std::less<>> Players;	// Those in the room, and whether the helper reaches them.
		std::deque<BytesType> Received;
		std::deque<std::string> News;
		int Goodbyes = 0;		// Those the helper has not answered. Until then it speaks of a room that is over.
};


void EpicPipeClass::Fail(RelayError error)
{
	Failure = error;
	Active = false;
	Port = 0;
	Local.clear();
	Players.clear();
	Received.clear();
	News.clear();
	Pipe.Close();
}


bool EpicPipeClass::Pair(std::string_view peer, std::string_view socket)
{
	if (Lobby || Local.empty() || Paired || Room || !Identifier(peer) || !Identifier(socket)) return(false);
	if (std::equal(peer.begin(), peer.end(), Local.begin(), [](char a, char b) {return(Digit(a) == Digit(b));})) return(false);
	if (!Pipe.Send("PAIR " + std::string(peer) + " " + std::string(socket))) return(false);
	Paired = true;
	return(true);
}


bool EpicPipeClass::Send(ViewType data)
{
	if (!Active || data.empty() || data.size() > MAX_PACKET) return(false);
	constexpr char HEX[] = "0123456789abcdef";
	std::string line = "SEND ";
	line.reserve(5 + data.size() * 2);
	for (std::uint8_t const byte : data) {
		line += HEX[byte >> 4];
		line += HEX[byte & 15];
	}
	return(Pipe.Send(line));
}


bool EpicPipeClass::Open_Room(std::string_view host, std::string_view socket)
{
	if (Local.empty() || Paired || Room || !Identifier(host) || !Identifier(socket)) return(false);
	if (!Pipe.Send("ROOM " + std::string(host) + " " + std::string(socket))) return(false);
	Room = Bridged = true;
	return(true);
}


bool EpicPipeClass::Add_Player(std::string_view id, std::uint32_t lobby, std::uint32_t match)
{
	if (!Room || Leaving || !Identifier(id) || Players.contains(id)) return(false);
	char numbers[20];
	std::snprintf(numbers, sizeof(numbers), " %08x %08x", lobby, match);
	if (!Pipe.Send("PEER " + std::string(id) + numbers)) return(false);
	Players.emplace(id, false);
	return(true);
}


bool EpicPipeClass::Drop_Player(std::string_view id)
{
	auto const player = Players.find(id);
	if (player == Players.end() || Leaving || !Pipe.Send("DROP " + player->first)) return(false);
	Players.erase(player);
	return(true);
}


bool EpicPipeClass::Reaches(std::string_view id) const
{
	auto const player = Players.find(id);
	return(player != Players.end() && player->second);
}


bool EpicPipeClass::Open_Bridge(void)
{
	if (!Active || Bridged || !Pipe.Send("BRIDGE")) return(false);
	Bridged = true;
	return(true);
}


bool EpicPipeClass::Hand_Over(unsigned long process)
{
	if (!Port || Leaving || !Pipe.Send("MATCH " + std::to_string(process))) return(false);
	Leaving = true;
	ULONGLONG const deadline = GetTickCount64() + HAND_OVER_WAIT;
	while (!Left && Failure == RelayError::NONE && GetTickCount64() < deadline) {
		Tick();
		Sleep(1);
	}
	bool const done = Left && Pipe.Release();
	Fail(RelayError::LOST);
	return(done);
}


bool EpicPipeClass::Leave_Room(void)
{
	if (Local.empty() || Leaving || !Pipe.Send("LEAVE")) return(false);
	Goodbyes++;
	Room = Bridged = false;
	Port = 0;
	Players.clear();
	std::erase_if(News, [](std::string const & line) {return(Is_Among(GAME_LINES, line));});
	return(true);
}


void EpicPipeClass::Parse(std::string_view line)
{
	if (line.ends_with('\r')) line.remove_suffix(1);
	if (line == "ERROR CONFIG") return(Fail(RelayError::CONFIG));
	if (line == "ERROR LOGIN") return(Fail(RelayError::LOGIN));
	if (line == "ERROR POLICY") return(Fail(RelayError::POLICY));
	if (line == "ERROR LOST") return(Fail(RelayError::LOST));
	if (line == "ERROR SDK") return(Fail(RelayError::SDK));
	if (line.starts_with("READY ") && Local.empty() && Identifier(line.substr(6))) {
		Local = line.substr(6);
		return;
	}
	if (Lobby) {
		if (line.starts_with("ERROR LINK ")) return(Fail(RelayError::LINK));
		if (line.starts_with("ERROR SIGNIN ")) {
			bool const away = line.ends_with("NoConnection") || line.ends_with("TimedOut") || line.ends_with("ServiceFailure");
			return(Fail(away ? RelayError::LOST : RelayError::SIGN_IN));
		}
		if (line == "LEFT" && Goodbyes) {
			Goodbyes--;
			return;
		}
		bool const game = Is_Among(GAME_LINES, line);
		if (Goodbyes && (game || Is_Among(ROOM_LINES, line))) return;
		if (game || Is_Among(LIST_LINES, line)) {
			if (News.size() == MAX_NEWS) return(Fail(RelayError::PROTOCOL));
			News.emplace_back(line);
			return;
		}
	}
	if (line == "RELAY" && Paired && !Active && Pipe.Drained()) {
		Active = true;
		return;
	}
	if (line.starts_with("BRIDGE ") && Bridged && !Port) {
		auto const end = line.data() + line.size();
		int port = 0;
		auto const result = std::from_chars(line.data() + 7, end, port);
		if (result.ec != std::errc() || result.ptr != end || port < 1 || port > 65535) return(Fail(RelayError::PROTOCOL));
		Port = port;
		return;
	}
	bool const up = line.starts_with("UP ");
	if (Room && (up || line.starts_with("DOWN "))) {
		std::string_view const id = line.substr(up ? 3 : 5);
		if (!Identifier(id)) return(Fail(RelayError::PROTOCOL));
		// The helper may not have heard yet that this one has left.
		if (auto const player = Players.find(id); player != Players.end()) player->second = up;
		return;
	}
	if (line == "MATCH" && Leaving && !Left) {
		Left = true;
		return;
	}
	if (!Active || !line.starts_with("DATA ")) return(Fail(RelayError::PROTOCOL));
	line.remove_prefix(5);
	if (line.empty() || line.size() % 2 || line.size() > MAX_PACKET * 2) return(Fail(RelayError::PROTOCOL));

	BytesType packet;
	packet.reserve(line.size() / 2);
	for (std::size_t at = 0; at < line.size(); at += 2) {
		int const high = Digit(line[at]);
		int const low = Digit(line[at + 1]);
		if (high < 0 || low < 0) return(Fail(RelayError::PROTOCOL));
		packet.push_back(static_cast<std::uint8_t>(high * 16 + low));
	}
	// As on UDP, drop excess datagrams if the game does not keep up.
	if (Received.size() < MAX_PACKETS) Received.push_back(std::move(packet));
}


void EpicPipeClass::Tick(void)
{
	if (Failure != RelayError::NONE) return;
	PipeStatus const status = Pipe.Pump([this](std::string const & line) {
		Parse(line);
		return(Failure == RelayError::NONE);
	});
	if (Failure == RelayError::NONE && status != PipeStatus::OK) {
		Fail(status == PipeStatus::INVALID ? RelayError::PROTOCOL : RelayError::LOST);
	}
}


class ProfilePipeClass final : public ProfilePipeInterface
{
	public:
		explicit ProfilePipeClass(wchar_t const * mode, std::size_t limit = MAX_REPLIES) : Pipe(HelperType::PROFILE, mode), Limit(limit) {}
		void Tick(void) override;
		bool Failed(void) const override {return(!Pipe.Is_Open() && Replies.empty());}
		bool Send(std::string_view line) override {return(Pipe.Send(line));}
		bool Receive(std::string & line) override {return(Take(Replies, line));}

	private:
		HelperPipeClass Pipe;
		std::size_t const Limit;
		std::deque<std::string> Replies;
};


void ProfilePipeClass::Tick(void)
{
	if (!Pipe.Is_Open()) return;
	PipeStatus const status = Pipe.Pump([this](std::string & line) {
		if (Replies.size() == Limit) return(false);
		Replies.push_back(std::move(line));
		return(true);
	});
	if (status == PipeStatus::INVALID) Replies.clear();
	if (status != PipeStatus::OK) Pipe.Close();
}

}


bool Epic_Relay_Available(void)
{
	return(!Helper_Path(HelperType::RELAY).empty());
}


std::unique_ptr<RelayInterface> Open_Epic_Relay(void)
{
	return(std::make_unique<EpicPipeClass>(HelperType::RELAY));
}


std::unique_ptr<LobbyRelayInterface> Open_Epic_Lobby(bool sign_in)
{
	return(std::make_unique<EpicPipeClass>(HelperType::LOBBY, sign_in ? L" --lobby-sign-in" : L" --lobby"));
}


bool Epic_Profile_Available(void)
{
	return(!Helper_Path(HelperType::PROFILE).empty());
}


std::unique_ptr<ProfilePipeInterface> Open_Epic_Profile(bool sign_in)
{
	return(std::make_unique<ProfilePipeClass>(sign_in ? L" --sign-in" : L""));
}


std::unique_ptr<ProfilePipeInterface> Open_Epic_Friends(bool sign_in)
{
	return(std::make_unique<ProfilePipeClass>(sign_in ? L" --friends-sign-in" : L" --friends", MAX_NEWS));
}

}
