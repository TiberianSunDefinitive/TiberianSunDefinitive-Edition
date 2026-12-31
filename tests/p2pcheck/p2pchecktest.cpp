/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Runs the finished p2pcheck.exe for two players behind emulated routers and compares what it
// reports with what theory allows. Started by noteserver.mjs with the port of the note server.
// P2PCHECK_PAIRS=all runs every pair of network types and prints the table. P2PCHECK_PROGRAM
// names another program with the same command line; only its routes are then compared.

#include "emulator.h"
#include "nettypes.h"
#include "p2pinvite.h"
#include "p2pnostr.h"
#include "p2pwebsocket.h"

#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <memory>
#include <random>
#include <string>

using namespace NetSim;

namespace {

int Failures = 0;

std::size_t const AT_ONCE = 20;
TimeType const LONGEST_RUN = 90000;
TimeType const BREAK_DELAY = 1000;

// A route that lasts has to outlive the memory of the routers several times.
TimeType const SHORT_MEMORY = 8000;
char const * const LONG_LINE = " --seconds 20 --keepalive 3";
unsigned const MOST_SILENCE = 500;


/*
 * The network types of tests/p2psim that need neither IPv6 nor a port opened on the router,
 * because loopback has only one IPv6 address and the check opens no port there.
 */

std::vector<NetType> const TYPES = [] {
	std::vector<NetType> types;
	std::copy_if(std::begin(NET_TYPES), std::end(NET_TYPES), std::back_inserter(types), [](NetType const & net) {
		return(!net.HasV6 && !Is_Mapped(net));
	});
	return(types);
}();


char const * Type_Name(NetType const & net)
{
	switch (Expected_Type(net)) {
		case NetworkType::OPEN:			return("open");
		case NetworkType::OWN_ADDRESS:	return("own address (firewall unknown)");
		case NetworkType::NORMAL:		return("normal");
		case NetworkType::STRICT:		return("strict");
		case NetworkType::BLOCKED:		return("blocked");
		case NetworkType::UNKNOWN:		break;
	}
	return("unknown");
}


/*
 * Somebody without the invite who reads along on a note server and posts the guest's first note
 * again and again, each time under a new key. The room's public place is all he knows; the test
 * takes it from the invite because its note server shows a reader only the places he names.
 */

class OutsiderClass
{
	public:
		OutsiderClass(std::string const & invite, std::string const & server) :
			Server{1, 1, server},
			Room(Parse_Invite(invite).value_or(InviteType{}).Secret),
			Reader(Open_Web_Socket, Random_Bytes, Room_Kind(Room), [this](NoteType const & note) {
				if (Request.empty()) {
					Request = note.Bytes;
				}
			})
		{
			Reader.Listen({Room_Tag(Room)});
			Reader.Use({Server});
		}


		void Tick(TimeType now)
		{
			Reader.Tick(now);
			if (!Request.empty() && now >= NextPost) {
				NextPost = now + 400;
				Writers.push_back(std::make_unique<NoteCarrierClass>(Open_Web_Socket, Random_Bytes, Room_Kind(Room), [](NoteType const &) {}));
				Writers.back()->Use({Server});
				Writers.back()->Post(Room_Tag(Room), Request);
				if (Writers.size() > 5) {
					Writers.pop_front();
				}
			}
			for (std::unique_ptr<NoteCarrierClass> const & writer : Writers) {
				writer->Tick(now);
			}
		}

	private:
		static void Random_Bytes(std::span<std::uint8_t> bytes)
		{
			static std::mt19937_64 random(1);
			for (std::uint8_t & byte : bytes) {
				byte = static_cast<std::uint8_t>(random());
			}
		}

		NoteServerType Server;
		RoomSecretType Room;
		NoteCarrierClass Reader;
		std::deque<std::unique_ptr<NoteCarrierClass>> Writers;
		BytesType Request;
		TimeType NextPost = 0;
};


/*
 * A program that runs without a window; its output is collected here.
 */

class ProgramClass
{
	public:
		int ExitCode = -1;
		std::string Text;

		~ProgramClass(void)
		{
			Close();
		}


		bool Start(HANDLE job, std::string line)
		{
			SECURITY_ATTRIBUTES inherit = {sizeof(inherit), nullptr, TRUE};
			HANDLE write = nullptr;
			if (!CreatePipe(&Output, &write, &inherit, 1 << 16)) {
				return(false);
			}
			SetHandleInformation(Output, HANDLE_FLAG_INHERIT, 0);
			STARTUPINFOA startup{};
			startup.cb = sizeof(startup);
			startup.dwFlags = STARTF_USESTDHANDLES;
			startup.hStdOutput = write;
			startup.hStdError = write;
			PROCESS_INFORMATION info{};
			bool const started = CreateProcessA(nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info) != 0;
			CloseHandle(write);
			if (started) {
				AssignProcessToJobObject(job, info.hProcess);
				CloseHandle(info.hThread);
				Process = info.hProcess;
			}
			return(started);
		}


		bool Is_Started(void) const {return(Process != nullptr || ExitCode != -1);}


		// False once the program has ended.
		bool Read(void)
		{
			if (Process == nullptr) {
				return(false);
			}
			DWORD code = STILL_ACTIVE;
			GetExitCodeProcess(Process, &code);
			DWORD size = 0;
			while (PeekNamedPipe(Output, nullptr, 0, nullptr, &size, nullptr) && size > 0) {
				std::string part(size, '\0');
				if (!ReadFile(Output, part.data(), size, &size, nullptr)) {
					break;
				}
				Text.append(part, 0, size);
			}
			if (code == STILL_ACTIVE) {
				return(true);
			}
			ExitCode = static_cast<int>(code);
			Close();
			return(false);
		}


		// The rest of the line behind this text.
		std::string After(char const * mark) const
		{
			std::size_t const at = Text.find(mark);
			if (at == std::string::npos) {
				return{};
			}
			std::size_t const from = at + std::strlen(mark);
			std::size_t const end = Text.find_first_of("\r\n", from);
			return(end == std::string::npos ? "" : Text.substr(from, end - from));
		}

	private:
		void Close(void)
		{
			for (HANDLE * const handle : {&Process, &Output}) {
				if (*handle != nullptr) {
					CloseHandle(*handle);
					*handle = nullptr;
				}
			}
		}

		HANDLE Process = nullptr;
		HANDLE Output = nullptr;
};


/*
 * One pair of players.
 */

enum class CaseType
{
	PLAIN,
	BREAKS,				// The guest's router forgets its ports soon after the start.
	LONG,				// The routers forget silent ports soon, and the measurement goes on for longer.
	OUTSIDER			// Somebody else repeats the guest's first note.
};


struct PairType
{
	NetType Types[2];
	CaseType Case = CaseType::PLAIN;
	std::unique_ptr<OutsiderClass> Outsider;
	std::string Lines[2];
	int Routers[2] = {INTERNET, INTERNET};
	ProgramClass Programs[2];
	TimeType Started = 0;
	TimeType BreakAt = 0;
	bool Done = false;
	bool HasRoute = false;

	std::string Name(void) const
	{
		char const * const cases[] = {"", ", ports lost", ", long", ", outsider"};
		return(std::string(Types[0].Name) + " with " + Types[1].Name + cases[static_cast<int>(Case)]);
	}
};


class TestClass
{
	public:
		TestClass(std::string const & port, std::string program, bool other) :
			Emulator(1),
			Program(std::move(program)),
			IsOther(other)
		{
			Job = CreateJobObjectA(nullptr, nullptr);
			JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
			limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
			SetInformationJobObject(Job, JobObjectExtendedLimitInformation, &limit, sizeof(limit));
			std::string const server = "ws://127.0.0.1:" + port;
			NoteServer = server + "/a";
			Notes = " --notes " + NoteServer + "," + server + "/refuse," + server + "/b";
			AddressServers = " --stun " + Emulator.Add_Address_Server(V4(127, 2, 0, 1, 3478)) + "," + Emulator.Add_Address_Server(V4(127, 2, 0, 2, 3478));
		}


		~TestClass(void)
		{
			CloseHandle(Job);
		}


		void Add(NetType const & first, NetType const & second, CaseType what = CaseType::PLAIN)
		{
			Pairs.push_back(std::make_unique<PairType>());
			PairType & pair = *Pairs.back();
			pair.Types[0] = first;
			pair.Types[1] = second;
			pair.Case = what;
			for (int side = 0; side < 2; side++) {
				Place(pair, side, static_cast<int>(Pairs.size()));
			}
		}


		void Run(void)
		{
			std::size_t next = 0;
			for (bool busy = true; busy; ) {
				Emulator.Run();
				busy = next < Pairs.size();
				std::size_t running = 0;
				for (std::size_t i = 0; i < next; i++) {
					running += !Pairs[i]->Done && !Step(*Pairs[i]);
				}
				busy |= running > 0;
				if (next < Pairs.size() && running < AT_ONCE) {
					PairType & pair = *Pairs[next++];
					pair.Started = Emulator.Net.Now;
					Check(pair.Programs[0].Start(Job, Program + " host" + pair.Lines[0]), pair.Name() + ": the program starts");
				}
			}
		}


		// The program on its own, without a second player.
		std::string Run_Alone(std::string const & words, int code)
		{
			ProgramClass program;
			Check(program.Start(Job, Program + " " + words), words + ": the program starts");
			while (program.Read()) {
				Sleep(5);
			}
			Check(program.ExitCode == code, words.substr(0, words.find(' ')) + ": exit code " + std::to_string(program.ExitCode));
			return(program.Text);
		}


		void Print_Table(void) const
		{
			std::printf("P = public address, - = no direct route, ! = not as theory says\n%-10s", "");
			for (NetType const & net : TYPES) {
				std::printf("%11s", net.Name);
			}
			std::size_t next = 0;
			for (std::size_t first = 0; first < TYPES.size(); first++) {
				std::printf("\n%-10s%*s", TYPES[first].Name, static_cast<int>(11 * first), "");
				for (std::size_t second = first; second < TYPES.size(); second++) {
					bool const found = Pairs[next++]->HasRoute;
					std::printf("%10s%c", found ? "P" : "-", found == Theory(TYPES[first], TYPES[second]).has_value() ? ' ' : '!');
				}
			}
			std::printf("\n");
		}


		static void Check(bool condition, std::string const & what)
		{
			if (!condition) {
				std::printf("FAILED  %s\n", what.c_str());
				Failures++;
			}
		}


		std::string Notes;

	private:
		void Place(PairType & pair, int side, int number)
		{
			NetType const & net = pair.Types[side];
			bool const islong = pair.Case == CaseType::LONG;
			EndpointType const inside = V4(127, 168, number, 20 + side);
			EndpointType const outside = V4(127, 51, number, 10 + side);
			std::string const ending = "." + std::to_string(number) + ".";
			HostType host;
			host.Firewall = net.Firewall;
			host.Blocked = net.Blocked;
			host.V4 = net.Router ? inside : outside;
			host.V4.Port = 32100;
			if (net.Router) {
				RouterType router;
				router.External = outside;
				router.Mapping = net.Mapping;
				router.Filtering = net.Filtering;
				router.KeepsPort = net.KeepsPort;
				router.Timeout = islong ? SHORT_MEMORY : router.Timeout;
				if (net.Carrier != CarrierType::NONE) {
					RouterType carrier;
					carrier.External = outside;
					carrier.Mapping = net.Carrier == CarrierType::STRICT ? Rule::ENDPOINT : Rule::ANY;
					router.External = V4(127, 64, number, 10 + side);
					router.Upstream = Emulator.Net.Add(carrier);
				}
				host.Router = Emulator.Net.Add(router);
			}
			pair.Routers[side] = host.Router;
			Emulator.Add_Program(host, inside);

			std::string const own = "127.168" + ending + std::to_string(20 + side);
			pair.Lines[side] = Notes + AddressServers + " --bind " + own + " --map yes"
				+ (islong ? LONG_LINE : pair.Case == CaseType::BREAKS ? " --seconds 6" : " --seconds 2")
				+ (net.Router ? "" : " --shown 127.51" + ending + std::to_string(10 + side));
		}


		// True when the pair is done.
		bool Step(PairType & pair)
		{
			TimeType const now = Emulator.Net.Now;
			bool const first = pair.Programs[0].Read();
			bool const second = pair.Programs[1].Read();
			if (!pair.Programs[1].Is_Started()) {
				std::string const invite = pair.Programs[0].After(" join ");
				if (!invite.empty()) {
					if (pair.Case == CaseType::OUTSIDER) {
						pair.Outsider = std::make_unique<OutsiderClass>(invite, NoteServer);
					}
					Check(pair.Programs[1].Start(Job, Program + " join " + invite + pair.Lines[1]), pair.Name() + ": the program starts");
					return(false);
				}
			}
			if (pair.Outsider) {
				pair.Outsider->Tick(now);
			}
			if (pair.Case == CaseType::BREAKS && pair.Programs[1].Text.find("Connected.") != std::string::npos) {
				if (pair.BreakAt == 0) {
					pair.BreakAt = now + BREAK_DELAY;
				} else if (pair.BreakAt != ~0ull && now >= pair.BreakAt) {
					pair.BreakAt = ~0ull;
					Emulator.Net.Forget_Ports(pair.Routers[1]);
				}
			}
			bool const late = now >= pair.Started + LONGEST_RUN;
			if ((first || second) && !late) {
				return(false);
			}
			Check(!late, pair.Name() + ": both ends finish");
			pair.Outsider.reset();
			pair.Done = true;
			Judge(pair);
			return(true);
		}


		void Judge(PairType & pair)
		{
			NetType const & host = pair.Types[0];
			NetType const & guest = pair.Types[1];
			bool const theory = Theory(host, guest).has_value();
			bool const breaks = pair.Case == CaseType::BREAKS;
			int const before = Failures;
			for (int side = 0; side < 2; side++) {
				ProgramClass const & program = pair.Programs[side];
				std::string const who = pair.Name() + (side == 0 ? ", host: " : ", guest: ");
				std::string const line = program.After("P2PCHECK 1");
				bool const route = line.find("| route public address |") != std::string::npos;
				pair.HasRoute = side == 0 ? route : route && pair.HasRoute;
				Check(route == theory && (line.find("| no route |") != std::string::npos) == !theory, who + "the route");
				Check(program.ExitCode == (theory ? 0 : 1), who + "exit code " + std::to_string(program.ExitCode));
				if (IsOther) {
					continue;
				}
				Check(line.find(std::string("| host ") + Type_Name(host) + ", guest " + Type_Name(guest) + " |") != std::string::npos, who + "the network types");
				Check(line.find(side == 0 ? "| notes ok 1 3, failed 2" : "| notes ok 1 3") != std::string::npos, who + "the note servers");
				Check(line.find("silent") == std::string::npos, who + "the friend's numbers arrive");
				Check(program.Text.find("127.") == std::string::npos, who + "no address is printed");
				Check(program.Text.find("router") == std::string::npos, who + "no router is asked in a test");
				if (theory) {
					Check(program.Text.find(breaks ? "| breaks 1 |" : "| breaks 0 |") != std::string::npos, who + "breaks");
					std::size_t const loss = line.find("| loss ");
					std::size_t const second = line.find("to host, ");
					double const most = breaks ? 80 : 20;
					Check(loss != std::string::npos && second != std::string::npos
						&& std::atof(line.c_str() + loss + 7) < most && std::atof(line.c_str() + second + 9) < most, who + "loss");

					unsigned silence[2] = {};
					std::size_t const at = line.find("| longest silence ");
					bool const told = at != std::string::npos
						&& sscanf_s(line.c_str() + at, "| longest silence %u ms to host, %u ms to guest", &silence[0], &silence[1]) == 2;
					Check(told && silence[0] > 0 && silence[1] > 0, who + "the longest silence is told");
					if (pair.Case == CaseType::LONG) {
						Check(silence[0] < MOST_SILENCE && silence[1] < MOST_SILENCE, who + "the route is steady");
					} else if (breaks) {
						Check(silence[0] > MOST_SILENCE && silence[1] > MOST_SILENCE, who + "the break shows as a silence");
					}
				}
			}
			if (Failures != before) {
				std::printf("--- host, exit code %d\n%s--- guest, exit code %d\n%s---\n", pair.Programs[0].ExitCode, pair.Programs[0].Text.c_str(),
					pair.Programs[1].ExitCode, pair.Programs[1].Text.c_str());
			}
		}


		EmulatorClass Emulator;
		std::string Program;
		bool IsOther;
		std::string NoteServer;
		HANDLE Job;
		std::string AddressServers;
		std::vector<std::unique_ptr<PairType>> Pairs;
};


std::string Program_Beside(void)
{
	char path[MAX_PATH] = "";
	GetModuleFileNameA(nullptr, path, MAX_PATH);
	std::string const own = path;
	return("\"" + own.substr(0, own.find_last_of("\\/") + 1) + "p2pcheck.exe\"");
}

}	// namespace


int main(int count, char ** words)
{
	WSADATA data;
	if (count < 2 || WSAStartup(MAKEWORD(2, 2), &data) != 0) {
		std::printf("start this through noteserver.mjs\n");
		return(1);
	}
	char program[MAX_PATH] = "";
	char pairs[8] = "";
	bool const other = GetEnvironmentVariableA("P2PCHECK_PROGRAM", program, sizeof(program)) != 0;
	bool const all = GetEnvironmentVariableA("P2PCHECK_PAIRS", pairs, sizeof(pairs)) != 0 && std::string(pairs) == "all";

	TestClass test(words[1], other ? program : Program_Beside(), other);
	for (std::size_t first = 0; first < TYPES.size(); first++) {
		for (std::size_t second = first; second < TYPES.size(); second++) {
			if (all || first == second) {
				test.Add(TYPES[first], TYPES[second]);
			}
		}
	}
	if (!other) {
		NetType const & normal = Net_Type("any/port");
		test.Add(normal, Net_Type("port/port"));
		test.Add(normal, normal, CaseType::BREAKS);
		test.Add(normal, normal, CaseType::OUTSIDER);

		// The first lives on the port shown to the address server, the second on one that only a
		// question to an older address keeps open.
		test.Add(Net_Type("any/addr"), Net_Type("port/any"), CaseType::LONG);
		test.Add(Net_Type("port/any"), Net_Type("port/addr"), CaseType::LONG);

		std::string const list = test.Run_Alone("servers" + test.Notes, 0);
		test.Check(list.find("2 of 3 note servers work") != std::string::npos, "servers: two of three work");
		test.Run_Alone("join TSJ1P-nonsense" + test.Notes, 2);
		test.Run_Alone("host --bind 127.0.0.1", 2);
	}
	test.Run();
	if (all) {
		test.Print_Table();
	}
	std::printf(Failures == 0 ? "all checks passed\n" : "%d checks failed\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
