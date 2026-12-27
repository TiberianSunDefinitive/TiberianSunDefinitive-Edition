/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The seal on a match's datagrams, the hand-over of its keys, and the number windows.

#include "netadmit.h"
#include "netwindow.h"
#include "packetseal.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <random>
#include <set>
#include <sstream>
#include <string>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


std::uint32_t Address(unsigned char a, unsigned char b, unsigned char c, unsigned char d)
{
	unsigned char const part[4] = {a, b, c, d};
	std::uint32_t address = 0;
	std::memcpy(&address, part, sizeof(address));
	return(address);
}


std::uint16_t Port(unsigned port)
{
	return(static_cast<std::uint16_t>(((port >> 8) & 0xFF) | ((port & 0xFF) << 8)));
}


PacketSeal::KeyType Key(unsigned char first)
{
	PacketSeal::KeyType key;
	for (std::size_t at = 0; at < key.size(); at++) key[at] = static_cast<unsigned char>(first + at);
	return(key);
}


PacketSeal::PeerType Peer(std::uint32_t address, unsigned port, unsigned char send, unsigned char receive)
{
	PacketSeal::PeerType peer;
	peer.Address = address;
	peer.Port = Port(port);
	peer.Send = Key(send);
	peer.Receive = Key(receive);
	return(peer);
}


std::uint32_t const LEFT = Address(192, 168, 1, 10);
std::uint32_t const RIGHT = Address(192, 168, 1, 11);
std::uint32_t const THIRD = Address(192, 168, 1, 12);


std::vector<unsigned char> Sealed(PacketSeal::SealClass & seal, std::uint32_t to, unsigned port, std::vector<unsigned char> const & plain)
{
	std::vector<unsigned char> buffer(plain);
	buffer.resize(plain.size() + PacketSeal::TRAILER_SIZE);
	buffer.resize(seal.Seal(to, Port(port), buffer, plain.size()));
	return(buffer);
}


std::size_t Opened(PacketSeal::SealClass & seal, std::uint32_t from, unsigned port, std::vector<unsigned char> const & datagram)
{
	std::uint32_t address = from;
	std::uint16_t net_port = Port(port);
	return(seal.Open(address, net_port, datagram));
}


void Test_Seal(void)
{
	PacketSeal::SealClass left;
	PacketSeal::SealClass right;
	Check(!left.Is_Active(), "a match without keys has no seal");
	left.Configure({Peer(RIGHT, 1234, 1, 2), Peer(THIRD, 1234, 3, 4)});
	right.Configure({Peer(LEFT, 1234, 2, 1), Peer(THIRD, 1234, 5, 6)});
	Check(left.Is_Active() && left.Knows(RIGHT, Port(1234)) && !left.Knows(RIGHT, Port(1235)) && !left.Knows(LEFT, Port(1234)), "a peer is known by address and port");

	std::vector<unsigned char> const plain = {9, 8, 7, 6, 5};
	std::vector<unsigned char> const first = Sealed(left, RIGHT, 1234, plain);
	std::vector<unsigned char> const second = Sealed(left, RIGHT, 1234, plain);
	Check(first.size() == plain.size() + 12 && std::equal(plain.begin(), plain.end(), first.begin()), "the seal adds twelve bytes behind the datagram and changes nothing in front of them");
	Check(first != second, "every datagram has its own number");
	Check(Opened(right, LEFT, 1234, second) == plain.size() && Opened(right, LEFT, 1234, first) == plain.size(), "both count in either order");
	Check(Opened(right, LEFT, 1234, first) == 0 && Opened(right, LEFT, 1234, second) == 0, "each counts once");
	Check(right.Is_Repeat(LEFT, Port(1234), first) && !right.Is_Repeat(LEFT, Port(1234), Sealed(left, RIGHT, 1234, plain)), "a copy is told from a datagram that is new");
	Check(!right.Is_Repeat(THIRD, Port(1234), first) && !right.Is_Repeat(LEFT, Port(1235), first) && !right.Is_Repeat(LEFT, Port(1234), {}) && !right.Is_Repeat(LEFT, Port(1234), std::vector<unsigned char>(20, 0)), "by its sender's address and its number");

	std::vector<unsigned char> const third = Sealed(left, RIGHT, 1234, plain);
	bool refused = true;
	for (std::size_t at = 0; at < third.size(); at++) {
		std::vector<unsigned char> changed = third;
		changed[at] ^= 1;
		refused = refused && Opened(right, LEFT, 1234, changed) == 0;
	}
	Check(refused, "no byte of it can change");
	Check(Opened(left, RIGHT, 1234, third) == 0, "a datagram does not count at its own sender");

	std::uint32_t address = Address(10, 8, 0, 3);
	std::uint16_t port = Port(4000);
	Check(right.Open(address, port, third) == plain.size() && address == LEFT && port == Port(1234), "the seal names the sender, whatever address the datagram came from");
	Check(Opened(right, LEFT, 1234, plain) == 0 && Opened(right, LEFT, 1234, {}) == 0 && Opened(right, LEFT, 1234, std::vector<unsigned char>(12, 0)) == 0, "a datagram without a seal does not count");
	Check(Sealed(left, LEFT, 1234, plain).empty() && Sealed(left, RIGHT, 1235, plain).empty(), "nothing is made for an address without a key");
	unsigned char tight[16] = {};
	Check(left.Seal(RIGHT, Port(1234), tight, 5) == 0 && left.Seal(RIGHT, Port(1234), tight, 4) == 16 && left.Seal(RIGHT, Port(1234), tight, 0) == 0, "the seal has to fit the buffer");
}


void Test_Order_And_Loss(void)
{
	PacketSeal::SealClass left;
	PacketSeal::SealClass right;
	left.Configure({Peer(RIGHT, 1234, 1, 2)});
	right.Configure({Peer(LEFT, 1234, 2, 1)});
	std::vector<std::vector<unsigned char>> wire;
	for (int at = 0; at < 4000; at++) wire.push_back(Sealed(left, RIGHT, 1234, {static_cast<unsigned char>(at), static_cast<unsigned char>(at >> 8)}));

	// Every tenth is lost, every seventh comes twice, and each is up to 500 places late.
	std::mt19937 random(1);
	std::vector<std::pair<std::uint32_t, int>> order;
	std::set<int> sent;
	for (int at = 0; at < 4000; at++) {
		if (at % 10 == 3) continue;
		sent.insert(at);
		order.push_back({static_cast<std::uint32_t>(at) + random() % 500, at});
		if (at % 7 == 0) order.push_back({static_cast<std::uint32_t>(at) + random() % 500, at});
	}
	std::stable_sort(order.begin(), order.end());
	std::set<int> got;
	int twice = 0;
	for (auto const & entry : order) {
		if (Opened(right, LEFT, 1234, wire[entry.second]) == 0) continue;
		if (!got.insert(entry.second).second) twice++;
	}
	Check(got == sent, "loss, delay and a new order cost none of the datagrams that arrive");
	Check(twice == 0, "and none counts twice");
}


void Test_Sizes(void)
{
	PacketSeal::SealClass seal;
	seal.Configure({Peer(RIGHT, 1234, 1, 2)});
	std::vector<unsigned char> const largest = Sealed(seal, RIGHT, 1234, std::vector<unsigned char>(sizeof(std::uint32_t) + NetAdmission::DATAGRAM_PAYLOAD_CAPACITY, 1));
	Check(largest.size() == 784, "the largest datagram with its seal is 784 bytes");
	Check(largest.size() <= 1024, "and fits the receive buffer");
}


void Test_Counter_Window(void)
{
	NetWindow::CounterWindow window;
	Check(!window.Is_New(0) && window.Is_New(1), "numbers start at 1");
	window.Mark(1);
	window.Mark(5000);
	Check(!window.Is_New(1) && !window.Is_New(5000 - 1024), "a number that has left the window is old");
	Check(window.Is_New(5000 - 1023) && window.Is_New(4999), "one inside it still counts");
	window.Mark(4999);
	Check(!window.Is_New(4999) && !window.Is_New(5000) && window.Is_New(5001), "but once only");
	window.Mark(UINT32_MAX);
	Check(!window.Is_New(UINT32_MAX) && window.Is_New(UINT32_MAX - 1), "the highest number is an ordinary one");

	// Against a plain set, over a long run of steps of every size.
	NetWindow::CounterWindow fast;
	std::set<std::uint32_t> seen;
	std::uint32_t highest = 0;
	std::mt19937 random(1);
	bool same = true;
	for (int step = 0; step < 200000 && same; step++) {
		std::uint32_t const span = random() % 50 == 0 ? 3000u : 40u;
		std::uint32_t const base = highest > 1100 ? highest - 1100 : 0;
		std::uint32_t const counter = random() % 3 == 0 ? highest + 1 + random() % span : base + random() % 1110;
		bool const expected = counter != 0 && (counter > highest || (highest - counter < 1024 && seen.count(counter) == 0));
		same = fast.Is_New(counter) == expected;
		if (expected) {
			fast.Mark(counter);
			seen.insert(counter);
			highest = std::max(highest, counter);
		}
	}
	Check(same, "the window agrees with a plain list of the numbers seen");
}


void Test_Reach(void)
{
	using NetWindow::Within_Reach;
	Check(Within_Reach(0, 0xFFFFFFFFu, 32) && Within_Reach(31, 0xFFFFFFFFu, 32), "a new connection takes the first packets in its reach");
	Check(!Within_Reach(32, 0xFFFFFFFFu, 32), "and not the one after them");
	Check(Within_Reach(101, 100, 32) && Within_Reach(132, 100, 32) && !Within_Reach(133, 100, 32), "the reach moves on with the last packet in order");
	Check(!Within_Reach(100, 100, 32) && !Within_Reach(0, 100, 32), "a packet already taken in order is not ahead");
	Check(Within_Reach(0xFFFFFFFFu, 0xFFFFFFFEu, 32) && !Within_Reach(0xFFFFFFFFu, 100, 32), "the highest number is an ordinary one here too");
}


void Test_Hand_Over(char const * self)
{
	std::vector<PacketSeal::PeerType> const peers = {Peer(RIGHT, 1234, 1, 2), Peer(Address(255, 0, 10, 9), 65535, 3, 4)};
	std::string const text = PacketSeal::Format_Hand_Over(4000000000u, peers);
	std::uint32_t game = 0;
	std::vector<PacketSeal::PeerType> read;
	Check(PacketSeal::Parse_Hand_Over(text, game, read) && game == 4000000000u && read.size() == 2, "the keys of a match are written and read back");
	Check(read.size() == 2 && read[1].Address == peers[1].Address && read[1].Port == peers[1].Port && read[1].Send == peers[1].Send && read[1].Receive == peers[1].Receive, "with address, port and both keys of each player");
	Check(text.compare(0, 31, "1;4000000000;192.168.1.11:1234:") == 0, "in the agreed form");

	char const * const bad[] = {"", "1", "1;5", "2;5;1.2.3.4:5:", "1;;1.2.3.4:5:", "1;5;"};
	bool refused = true;
	for (char const * one : bad) refused = refused && !PacketSeal::Parse_Hand_Over(one, game, read);
	std::string const head = "1;5;";
	std::string const keys = ":" + std::string(64, 'a') + ":" + std::string(64, 'b');
	refused = refused && PacketSeal::Parse_Hand_Over(head + "1.2.3.4:5" + keys, game, read);
	refused = refused && !PacketSeal::Parse_Hand_Over(head + "1.2.3:5" + keys, game, read) && !PacketSeal::Parse_Hand_Over(head + "1.2.3.4.5:5" + keys, game, read);
	refused = refused && !PacketSeal::Parse_Hand_Over(head + "1.2.3.256:5" + keys, game, read) && !PacketSeal::Parse_Hand_Over(head + "1.2.3.4:0" + keys, game, read) && !PacketSeal::Parse_Hand_Over(head + "1.2.3.4:65536" + keys, game, read);
	refused = refused && !PacketSeal::Parse_Hand_Over(head + "1.2.3.4:5" + keys + "b", game, read) && !PacketSeal::Parse_Hand_Over(head + "1.2.3.4:5" + keys.substr(0, keys.size() - 1), game, read);
	std::string many = "1;5";
	for (int at = 0; at < 16; at++) many += ";1.2.3.4:5" + keys;
	Check(refused && !PacketSeal::Parse_Hand_Over(many, game, read), "any other form is refused");

	PacketSeal::Hand_Over(77, std::vector<PacketSeal::PeerType>(15, peers[0]));
	PacketSeal::Take_Over();
	Check(GetEnvironmentVariableA("OPENTS_MATCH_KEYS", nullptr, 0) == 0, "taking the keys clears the variable");
	Check(PacketSeal::Keys_For(78).empty() && PacketSeal::Keys_For(77).size() == 15 && PacketSeal::Keys_For(77).empty(), "they serve one match, and once");

	// The game a lobby starts is another process.
	PacketSeal::Hand_Over(77, peers);
	std::string command = "\"" + std::string(self) + "\" taken";
	STARTUPINFOA startup = {sizeof(startup)};
	PROCESS_INFORMATION process = {};
	DWORD code = 0;
	if (CreateProcessA(nullptr, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) {
		WaitForSingleObject(process.hProcess, 20000);
		GetExitCodeProcess(process.hProcess, &code);
		CloseHandle(process.hThread);
		CloseHandle(process.hProcess);
	}
	Check(code == 42, "a game started next finds them and clears them for itself");
	PacketSeal::Withdraw();
	Check(GetEnvironmentVariableA("OPENTS_MATCH_KEYS", nullptr, 0) == 0, "what was left can be withdrawn");
}


// The engine files that ask these rules are not linked here, so the places are looked up in the source.
std::string Read_Source(char const * name)
{
	std::ifstream in(std::filesystem::path(OPENTS_SOURCE_DIR) / name, std::ios::binary);
	std::ostringstream text;
	text << in.rdbuf();
	return(text.str());
}


std::string Extract_Block(std::string const & source, char const * anchor, char const * stop)
{
	std::size_t const start = source.find(anchor);
	if (start == std::string::npos) return(std::string());
	std::size_t const end = source.find(stop, start + 1);
	return(source.substr(start, end == std::string::npos ? std::string::npos : end - start));
}


bool Comes_First(std::string const & block, char const * question, char const * act)
{
	std::size_t const asked = block.find(question);
	std::size_t const acted = block.find(act);
	return(asked != std::string::npos && acted != std::string::npos && asked < acted);
}


void Test_Places(void)
{
	std::string const udp = Read_Source("code/wspudp.cpp");
	std::string const received = Extract_Block(udp, "int UDPInterfaceClass::Receive_From(", "bool UDPInterfaceClass::Open_Socket");
	std::string const v3 = Extract_Block(received, "TUNNEL_V3_HEADER_SIZE", "TUNNEL_HEADER_SIZE + WS_RECEIVE_BUFFER_LEN");
	std::string const v2 = Extract_Block(received, "TUNNEL_HEADER_SIZE + WS_RECEIVE_BUFFER_LEN", "bool UDPInterfaceClass::Open_Socket");
	char const * const tunnel = "source->sin_addr.s_addr != TunnelIP || source->sin_port != TunnelPort";
	Check(Comes_First(v3, tunnel, "std::memcpy(header") && Comes_First(v2, tunnel, "std::memcpy(header"), "a tunnelled datagram is asked for the tunnel's address first");
	Check(v2.find("header[0] == 0") != std::string::npos, "and has a sender");

	std::string const taking = Extract_Block(udp, "bool UDPInterfaceClass::Take_Packet(", "void UDPInterfaceClass::Fetch_Packets(");
	Check(Comes_First(taking, "MatchSeal.Open(", "NetAdmission::Admit_Datagram("), "the seal is opened before a datagram is looked at");
	Check(taking.find("Is_Repeat(address, port, sealed) ? WS_DROP_SEEN_BEFORE : WS_DROP_BAD_SEAL") != std::string::npos, "a copy and a foreign datagram are counted apart");
	std::string const fetching = Extract_Block(udp, "void UDPInterfaceClass::Fetch_Packets(", "int UDPInterfaceClass::Message_Handler(");
	Check(fetching.find("i < WS_MAX_FETCH && Take_Packet()") != std::string::npos, "what waits is fetched, and only so many at once");
	std::string const writing = Extract_Block(udp, "case FD_WRITE:", "no such text");
	Check(Comes_First(writing, "MatchSeal.Seal(", "Send_To ((char const *)sealed"), "and made before it is sent");
	std::string const opening = Extract_Block(udp, "bool UDPInterfaceClass::Open_Socket", "no such text");
	Check(Comes_First(opening, "MatchSeal.Knows(", "= socket("), "a match with keys has one for every player");
	Check(Comes_First(opening, "ioctlsocket (Socket, FIONBIO", "UDP Socket init complete"), "an empty socket keeps nobody waiting");

	std::string const beyond = Extract_Block(Read_Source("code/connect.cpp"), "end of scan for resend", "int ConnectionClass::Get_Packet");
	Check(Comes_First(beyond, "NetWindow::Within_Reach(packet->PacketID, LastSeqID, Queue->Max_Receive() / 2)", "Queue->Queue_Receive"), "a packet beyond half the queue is turned away after the resend scan and before it is stored");
	std::string const connecting = Extract_Block(Read_Source("code/ipxmgr.cpp"), "int IPXManagerClass::Create_Connection(", "int IPXManagerClass::Delete_Connection(");
	Check(connecting.find("Pvt_NumPackets * 2, Pvt_MaxPacketLen") != std::string::npos, "which is as long as a sender's queue");

	std::string const buffers = Extract_Block(Read_Source("code/wsproto.cpp"), "WinsockInterfaceClass::Get_New_In_Buffer", "WinsockInterfaceClass::Read");
	Check(Comes_First(buffers, "InBuffers.Count() >= WS_MAX_IN_BUFFERS", "new "), "the waiting datagrams are counted before another is kept");
	std::string const receipt = Extract_Block(Read_Source("code/ipxgconn.cpp"), "int IPXGlobalConnClass::Receive_Packet", "int IPXGlobalConnClass::Get_Packet");
	Check(Comes_First(receipt, "send_entry->ExtraBuffer == *address", "send_entry->IsACK = 1"), "a receipt comes from the machine the message went to");
	std::string const query = Extract_Block(Read_Source("code/conquer.cpp"), "case NET_QUERY_GAME:", "break;");
	Check(!query.empty() && query.find("Process_Global_Packet") == std::string::npos, "the lobby's questions have no answer in a match");
}

}


int main(int argc, char ** argv)
{
	if (argc == 2 && std::strcmp(argv[1], "taken") == 0) {
		PacketSeal::Take_Over();
		bool const gone = GetEnvironmentVariableA("OPENTS_MATCH_KEYS", nullptr, 0) == 0;
		return(gone && PacketSeal::Keys_For(77).size() == 2 ? 42 : 1);
	}

	Test_Seal();
	Test_Order_And_Loss();
	Test_Sizes();
	Test_Counter_Window();
	Test_Reach();
	Test_Hand_Over(argv[0]);
	Test_Places();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
