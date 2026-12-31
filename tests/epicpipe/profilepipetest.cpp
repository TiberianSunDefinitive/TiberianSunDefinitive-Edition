/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "epicpipe.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>

namespace {

using namespace P2P;

void Check(bool pass, char const * test)
{
	if (!pass) {
		std::fprintf(stderr, "FAILED %s\n", test);
		std::exit(1);
	}
}


std::unique_ptr<ProfilePipeInterface> Open(char const * mode, bool sign_in = false)
{
	Check(SetEnvironmentVariableA("OPENTS_PROFILE_PIPE_CASE", mode) != FALSE, "select profile test");
	auto pipe = Open_Epic_Profile(sign_in);
	Check(pipe && !pipe->Failed(), "profile helper started");
	return(pipe);
}


std::string Reply(ProfilePipeInterface & pipe)
{
	std::string line;
	ULONGLONG const deadline = GetTickCount64() + 3000;
	while (GetTickCount64() < deadline && !pipe.Failed()) {
		pipe.Tick();
		if (pipe.Receive(line)) return(line);
		Sleep(1);
	}
	Check(false, "expected profile reply");
	return(std::string());
}


void Check_Closed(ProfilePipeInterface & pipe)
{
	ULONGLONG const deadline = GetTickCount64() + 3000;
	while (!pipe.Failed() && GetTickCount64() < deadline) {
		pipe.Tick();
		Sleep(1);
	}
	std::string line;
	Check(pipe.Failed() && !pipe.Receive(line) && !pipe.Send("READ"), "closed both profile directions");
}


void Final_Error(void)
{
	auto pipe = Open_Epic_Profile();
	// A child can fail its configuration check before the shell's first frame.
	Sleep(50);
	pipe->Tick();
	pipe->Tick();
	Check(Reply(*pipe) == "ERROR CONFIG", "final configuration error remains readable");
	Check_Closed(*pipe);
}


void Round_Trip(void)
{
	auto pipe = Open("echo");
	Check(Reply(*pipe) == "READY" && Reply(*pipe) == "NEXT", "split input and multiple replies");
	Check(!pipe->Send("") && !pipe->Send("one\nTWO") && !pipe->Send("bad\r")
		&& !pipe->Send("bad\x7f") && !pipe->Send("bad\xff") && !pipe->Send(std::string(32777, 'a')), "invalid requests refused");
	std::string const frame = "PROFILE " + std::string(32768, 'f');
	Check(pipe->Send(frame) && pipe->Send(" ~") && !pipe->Send(frame), "bounded profile writes");
	Check(Reply(*pipe) == frame && Reply(*pipe) == " ~", "maximum frame and printable boundaries");
}


void Stalled_Helper(void)
{
	auto pipe = Open("stall");
	DWORD const pid = std::stoul(Reply(*pipe));
	HANDLE const child = OpenProcess(SYNCHRONIZE, FALSE, pid);
	Check(child && WaitForSingleObject(child, 0) == WAIT_TIMEOUT, "stalled process started");
	std::string const data(32776, 'f');
	ULONGLONG const start = GetTickCount64();
	int sent = 0;
	while (sent < 32 && pipe->Send(data)) {
		sent++;
		pipe->Tick();
	}
	Check(sent > 0 && sent < 32 && !pipe->Failed(), "bounded output while child stops reading");
	pipe.reset();
	Check(WaitForSingleObject(child, 2000) == WAIT_OBJECT_0 && GetTickCount64() - start < 3000, "stalled process ended on close");
	CloseHandle(child);
}

}


int Run_Profile_Pipe_Tests(bool unconfigured)
{
	Check(P2P::Epic_Profile_Available(), "profile fixture installed");
	if (unconfigured) {
		Check(SetEnvironmentVariableA("OPENTS_EOS_PRODUCT_ID", "") != FALSE, "clear product ID");
		Final_Error();
		std::puts("Unconfigured profile helper stopped before login");
		return(0);
	}
	Round_Trip();
	Check(Reply(*Open("args")) == "none" && Reply(*Open("args", true)) == "--sign-in", "browser only when asked");
	Check(Reply(*Open_Epic_Friends()) == "--friends" && Reply(*Open_Epic_Friends(true)) == "--friends-sign-in", "friends modes");
	Check(SetEnvironmentVariableA("OPENTS_PROFILE_PIPE_CASE", "flood") != FALSE, "select backlog");
	auto friends = Open_Epic_Friends();
	Sleep(100);
	for (char const * line : {"1", "2", "3", "4", "5"}) Check(Reply(*friends) == line, "friends backlog kept");
	for (char const * mode : {"empty", "crlf", "control", "binary", "short", "overflow", "flood"}) {
		auto pipe = Open(mode);
		Check_Closed(*pipe);
	}
	Check(SetEnvironmentVariableA("OPENTS_PROFILE_PIPE_CASE", "config") != FALSE, "select final error");
	Final_Error();
	Stalled_Helper();
	std::puts("epicprofilepipe passed");
	return(0);
}
