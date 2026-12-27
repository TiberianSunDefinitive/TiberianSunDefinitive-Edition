/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the queues of a player's connection: what stays when more arrives than the receive queue holds, and a send
// queue that is served again while one of its packets is written.

#include "always.h"

#include "connect.h"

#include "_mono.h"
#include "_timer.h"
#include "dbgprint.h"
#include "mono.h"
#include "netbundle.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <span>
#include <utility>
#include <vector>


// What the connection code asks of the engine.
static int Clock = 0;
void DebugString(char const *, ...) {}
int SystemTimerClass::operator () (void) const {return(Clock);}
TTimerClass<SystemTimerClass> TickCount;
MonoClass::MonoClass(void) {}
MonoClass::~MonoClass(void) {}
MonoClass Mono;
void MonoClass::Clear(void) {}
void MonoClass::Set_Cursor(int, int) {}
void MonoClass::Printf(char const *, ...) {}


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-86s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


constexpr int RECEIVE = 64;
constexpr unsigned short MAGIC = 0x1234;


class Line : public ConnectionClass
{
	public:
		Line(void) : ConnectionClass(RECEIVE / 2, RECEIVE, 500, MAGIC, 6, static_cast<unsigned int>(-1), 600) {Init();}

		bool Arrive(int code, std::uint32_t id, int value)
		{
			CommHeaderType header;
			header.MagicNumber = MAGIC;
			header.Code = static_cast<std::uint8_t>(code);
			header.PacketID = id;
			char packet[sizeof(header) + sizeof(value)];
			std::memcpy(packet, &header, sizeof(header));
			std::memcpy(packet + sizeof(header), &value, sizeof(value));
			return(Receive_Packet(packet, code == PACKET_ACK ? sizeof(header) : sizeof(packet)) != 0);
		}

		bool Report(int value) {return(Arrive(PACKET_DATA_NOACK, NextReport++, value));}
		bool Order(int value) {return(Arrive(PACKET_DATA_ACK, NextOrder++, value));}

		bool Give(int value) {return(Send_Packet(&value, sizeof(value), 1) != 0);}
		bool Say(int value) {return(Send_Packet(&value, sizeof(value), 0) != 0);}
		void Answer(std::uint32_t id) {Arrive(PACKET_ACK, id, 0);}

		bool Read(int & value)
		{
			char packet[500];
			int length = 0;
			if (!Get_Packet(packet, sizeof(packet), &length) || length != sizeof(value)) {
				return(false);
			}
			std::memcpy(&value, packet, sizeof(value));
			Service();
			return(true);
		}

		std::vector<int> Read_All(void)
		{
			std::vector<int> values;
			for (int value = 0; Read(value); ) {
				values.push_back(value);
			}
			return(values);
		}

		std::vector<std::uint32_t> Acknowledged;
		std::vector<int> Written;
		std::uint32_t NextReport = 0;
		std::uint32_t NextOrder = 0;
		std::function<void(void)> Meanwhile;		// What a message does that is handled while the next packet is written.

	protected:
		int Send(char * buf, int buflen, void *, int) override
		{
			Note(std::as_bytes(std::span(buf, static_cast<std::size_t>(buflen))));
			if (Meanwhile) {
				std::exchange(Meanwhile, nullptr)();
			}
			return(1);
		}

	private:
		void Note(std::span<std::byte const> packet)
		{
			CommHeaderType header;
			int value;
			if (packet.size() < sizeof(header)) {
				return;
			}
			std::memcpy(&header, packet.data(), sizeof(header));
			if (header.Code == PACKET_ACK) {
				Acknowledged.push_back(header.PacketID);
			} else if (header.Code == PACKET_BUNDLE) {
				NetBundle::Split(packet.subspan(sizeof(header)), [this](std::span<std::byte const> part) {Note(part);});
			} else if (packet.size() == sizeof(header) + sizeof(value)) {
				std::memcpy(&value, packet.data() + sizeof(header), sizeof(value));
				Written.push_back(value);
			}
		}
};


std::vector<int> Range(int from, int to)
{
	std::vector<int> values;
	for (int value = from; value < to; value++) {
		values.push_back(value);
	}
	return(values);
}


void Test_The_Newest_Reports_Stay(void)
{
	Line line;
	bool taken = true;
	for (int i = 0; i < 200; i++) {
		taken = line.Report(i) && taken;
	}
	Check(taken, "a report that finds the queue full is taken all the same");
	Check(line.Percent_Lost() == 0, "and none counts as lost on the way");
	Check(line.Read_All() == Range(200 - (RECEIVE - 1), 200), "the newest reports stay, in the order they came");
	Check(line.Report(200) && line.Read_All() == Range(200, 201), "and the queue goes on as before");
}


void Test_Orders_Find_Room(void)
{
	Line line;
	for (int i = 0; i < 5; i++) {
		line.Order(1000 + i);
	}
	for (int i = 0; i < 200; i++) {
		line.Report(i);
	}
	bool taken = true;
	for (int i = 5; i < 25; i++) {
		taken = line.Order(1000 + i) && taken;
	}
	Check(taken && line.Acknowledged.size() == 25, "orders find room in a queue full of reports, and each is acknowledged");

	std::vector<int> orders;
	std::vector<int> reports;
	for (int value : line.Read_All()) {
		(value >= 1000 ? orders : reports).push_back(value);
	}
	Check(orders == Range(1000, 1025), "every order is read, in the order they were sent");
	Check(!reports.empty() && reports == Range(200 - static_cast<int>(reports.size()), 200), "and the reports beside them are the newest");
}


void Test_Orders_Never_Give_Way(void)
{
	Line line;
	int held = 0;
	while (held < 2 * RECEIVE && line.Order(1000 + held)) {
		held++;
	}
	Check(held == RECEIVE, "unread orders fill the queue");
	Check(line.Acknowledged.size() == static_cast<std::size_t>(RECEIVE), "the one that found no room is not acknowledged");
	Check(!line.Report(1), "a report finds no room among orders");
	line.NextOrder = held;
	Check(line.Read_All() == Range(1000, 1000 + held), "no order was given up for either");
	Check(line.Order(1000 + held) && line.Read_All() == Range(1000 + held, 1001 + held), "and the one that was refused gets in when it is sent again");
}


void Test_Reading_Between(void)
{
	// A machine that stood still: 64 packets come in for each one the game reads.
	Line line;
	std::vector<int> read;
	int value = 0;
	for (int sent = 0; sent < 600; ) {
		for (int i = 0; i < 64 && sent < 600; i++) {
			line.Report(sent++);
		}
		if (line.Read(value)) {
			read.push_back(value);
		}
	}
	for (int rest : line.Read_All()) {
		read.push_back(rest);
	}
	Check(std::is_sorted(read.begin(), read.end()), "reports are read in the order they came");
	Check(!read.empty() && read.back() == 599, "the last thing a player said is read after a standstill");
}


void Test_Served_While_Sending(void)
{
	// Writing a packet handles the window's messages, and one of those can serve the line again.
	Line line;
	for (int i = 0; i < 4; i++) {
		line.Give(i);
	}
	line.Service();
	line.Give(4);
	line.Give(5);
	line.Meanwhile = [&line] {
		for (int i = 0; i < 4; i++) {
			line.Answer(static_cast<std::uint32_t>(i));
		}
		line.Service();
	};
	line.Service();
	Check(line.Queue->Num_Send() == 2, "a send queue that gets shorter while it is sent is not read past its end");
	Clock += 600;
	line.Written.clear();
	Check(line.Service() != 0 && line.Queue->Num_Send() == 2, "and what is left stays in it");
	Check(std::count(line.Written.begin(), line.Written.end(), 4) > 0 && std::count(line.Written.begin(), line.Written.end(), 5) > 0, "and goes on being sent");

	Line once;
	once.Give(1);
	once.Meanwhile = [&once] {
		Clock++;
		once.Service();
	};
	Check(once.Service() != 0 && once.Written == std::vector<int>{1}, "a packet that is served again while it is written goes out once");

	Line place;
	place.Say(1);
	place.Meanwhile = [&place] {
		place.Service();
		place.Service();
		place.Say(2);
	};
	place.Service();
	place.Service();
	Check(place.Written == std::vector<int>{1, 2}, "the packet that gets the place of the one just written is sent as well");
}

}


int main(void)
{
	Test_The_Newest_Reports_Stay();
	Test_Orders_Find_Room();
	Test_Orders_Never_Give_Way();
	Test_Reading_Between();
	Clock = 1000;
	Test_Served_While_Sending();
	std::printf("%d failures\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
