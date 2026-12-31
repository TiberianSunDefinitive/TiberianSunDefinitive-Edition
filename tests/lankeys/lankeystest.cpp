/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The local network lobby's keys and its table of names.

#include "lankeys.h"
#include "lanroster.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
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


bool Is_Good(std::string const & datagram)
{
	LanKeys::LineType line;
	return(LanKeys::Read_Datagram(datagram, line) && LanKeys::Is_Signed(datagram, line));
}


void Test_Lines(void)
{
	LanKeys::KeyPairClass one;
	LanKeys::KeyPairClass two;
	Check(one.Create() && two.Create(), "a lobby makes its key pair");
	Check(one.Key().size() == LanKeys::KEY_DIGITS && one.ID().size() == LanKeys::ID_DIGITS, "key and key id have their fixed lengths");
	Check(one.Key() != two.Key() && one.ID() != two.ID(), "every pair is a fresh one");
	Check(LanKeys::Key_ID(one.Key()) == one.ID(), "anybody works out the same id from a key");

	std::string const text = ":Keen!lan JOIN #cncnet-ts";
	std::string const datagram = one.Sign(17, text);
	LanKeys::LineType line;
	Check(LanKeys::Read_Datagram(datagram, line), "a signed line is read back");
	Check(line.Key == one.Key() && line.Number == 17 && line.Text == text, "key, number and text arrive as they were sent");
	Check(LanKeys::Is_Signed(datagram, line), "its signature is good");
	Check(datagram.size() == 268 + 2 + 1 + text.size(), "the head takes 268 bytes, the number's digits and a line break");
	Check(one.Sign(UINT32_MAX, std::string()).size() == 279, "and never more than 279 bytes");
	Check(Is_Good(one.Sign(1, std::string())), "a line without text is well formed");
	Check(Is_Good(one.Sign(2, "PO caf\xC3\xA9 \x01 \x03" "04")), "chat bytes above ASCII and formatting codes are covered too");

	std::string const number_field = " 17\n";
	std::size_t const number = datagram.find(number_field);
	std::string other = datagram;
	other.replace(number, number_field.size(), " 18\n");
	Check(!Is_Good(other), "the signature covers the number");
	other = datagram;
	other.back() = 'S';
	Check(!Is_Good(other), "the signature covers the text");
	other = datagram;
	other.replace(datagram.find(one.Key()), LanKeys::KEY_DIGITS, two.Key());
	Check(!Is_Good(other), "the signature belongs to one key");

	LanKeys::KeyPairClass none;
	Check(none.Sign(1, text).empty(), "without a pair nothing is signed");
}


void Test_Datagram_Form(void)
{
	std::string const digits(128, 'a');
	std::string datagram;
	LanKeys::LineType line;
	auto form = [&](std::string const & signature, std::string const & key, std::string const & rest) {
		datagram = "TSDEFLAN2 " + signature + " " + key + " " + rest;
		return(LanKeys::Read_Datagram(datagram, line));
	};
	Check(form(digits, digits, "1\nx") && line.Text == "x" && line.Number == 1, "the plain form is read");
	Check(form(digits, digits, "4294967295\n") && line.Number == UINT32_MAX && line.Text.empty(), "the highest number is read");
	Check(!form(digits, digits, "0\nx"), "numbers start at 1");
	Check(!form(digits, digits, "4294967296\nx") && !form(digits, digits, "99999999999\nx"), "a number has 32 bits");
	Check(!form(digits, digits, "\nx") && !form(digits, digits, "1x\nx") && !form(digits, digits, "-1\nx") && !form(digits, digits, " 1\nx"), "a number is digits only");
	Check(!form(digits, digits, "1") && !form(digits, digits, ""), "a line break ends the head");
	Check(!form(digits.substr(1), digits, "1\nx") && !form(digits, digits.substr(1), "1\nx"), "signature and key have their full length");
	Check(!form(std::string(128, 'A'), digits, "1\nx") && !form(digits, std::string(128, 'A'), "1\nx"), "a key is written in one way only");
	Check(!LanKeys::Read_Datagram("", line) && !LanKeys::Read_Datagram("TSDEFLAN2", line) && !LanKeys::Read_Datagram("TSDEFLAN1 01234567 1\nx", line), "other datagrams are not lobby lines");
	Check(form(digits, digits, "1\nx") && !LanKeys::Is_Signed("TSDEFLAN2 " + digits + " " + digits + " 1\nx", line), "a key that is no point of the curve signs nothing");
}


void Test_Shared(void)
{
	LanKeys::KeyPairClass host;
	LanKeys::KeyPairClass guest;
	LanKeys::KeyPairClass other;
	host.Create();
	guest.Create();
	other.Create();
	LanKeys::SecretType a;
	LanKeys::SecretType b;
	LanKeys::SecretType c;
	Check(host.Share(guest.Key(), a) && guest.Share(host.Key(), b) && a == b, "two lobbies work out the same secret");
	Check(other.Share(host.Key(), c) && c != a, "a third one has a secret of its own");
	Check(!host.Share(std::string(128, '1'), c) && !host.Share("", c), "no secret comes from something that is no key");

	std::string const channel = "#cncnet-ts-game1234567";
	std::string const proof = LanKeys::Password_Proof(a, channel, "tiberium");
	Check(proof.size() == 32 && proof == LanKeys::Password_Proof(b, channel, "tiberium"), "host and guest agree on the password's proof");
	Check(proof != LanKeys::Password_Proof(a, channel, "Tiberium") && proof != LanKeys::Password_Proof(a, "#cncnet-ts-game1234568", "tiberium"), "it depends on password and room");
	other.Share(host.Key(), c);
	Check(proof != LanKeys::Password_Proof(c, channel, "tiberium"), "and on who shows it");

	unsigned char const token[16] = {1, 2, 3};
	unsigned char const another[16] = {1, 2, 4};
	std::string const invitation = LanKeys::Invitation_Proof(token, host.ID());
	Check(invitation.size() == 32 && invitation == LanKeys::Invitation_Proof(token, host.ID()), "who holds an invitation knows the room that made it");
	Check(invitation != LanKeys::Invitation_Proof(token, guest.ID()) && invitation != LanKeys::Invitation_Proof(another, host.ID()), "by the invitation and the host's key");

	std::string const start = "77;Slavik;0.0.0.0:1234;Keen;0.0.0.0:1234;" + LanKeys::Text_Digest("seats and rules");
	LanKeys::SecretType const out = LanKeys::Match_Key(a, start, host.Key(), guest.Key());
	Check(out == LanKeys::Match_Key(b, start, host.Key(), guest.Key()), "both ends of a match have the same key for one direction");
	Check(out != LanKeys::Match_Key(a, start, guest.Key(), host.Key()), "each direction has its own key");
	Check(out != LanKeys::Match_Key(a, "78" + start.substr(2), host.Key(), guest.Key()), "each match has its own keys");
	Check(LanKeys::Text_Digest("seats and rules").size() == 32 && LanKeys::Text_Digest("seats and rules") != LanKeys::Text_Digest("Seats and rules"), "a text is stood for by 32 digits of its own");
}


std::uint32_t Address(unsigned a, unsigned b, unsigned c, unsigned d)
{
	return(a | b << 8 | c << 16 | d << 24);
}


void Test_Line_Form(void)
{
	LanRoster::LineType line;
	Check(LanRoster::Read_Line(":Keen!lan JOIN #cncnet-ts", line) && line.Name == "Keen" && line.Command == "JOIN" && line.First == "#cncnet-ts", "a line names its sender, its command and what it is about");
	Check(LanRoster::Read_Line(":Keen!lan QUIT :Leaving", line) && line.Command == "QUIT" && line.First == "Leaving", "a goodbye is read");
	Check(LanRoster::Read_Line(":Keen!lan QUIT", line) && line.First.empty(), "a command may stand alone");
	Check(LanRoster::Read_Line(":Keen!lan NICK Morgan", line) && line.First == "Morgan", "a change of name is read");
	Check(!LanRoster::Read_Line(":Keen!lan NICK :Morgan", line) && !LanRoster::Read_Line(":Keen!lan NICK Morgan Le", line), "a new name is one word");
	Check(!LanRoster::Read_Line("JOIN #cncnet-ts", line) && !LanRoster::Read_Line(":!lan JOIN #x", line) && !LanRoster::Read_Line(":Keen JOIN #x", line) && !LanRoster::Read_Line("", line), "a line without a sender is none");
	Check(!LanRoster::Read_Line(":Keen Le!lan JOIN #x", line), "a name has no space");
	char const * const server[] = {"001", "433", "ERROR", "353", "366", "MODE", "PING", "TOPIC", "439", "NOTE", ""};
	bool refused = true;
	for (char const * command : server) refused = refused && !LanRoster::Read_Line(std::string(":Keen!lan ") + command + " x", line);
	Check(refused, "what a server says is not taken from the network");
}


void Test_Address_Form(void)
{
	using namespace LanRoster;
	AddressesType const two = {Address(192, 168, 1, 7), Address(10, 0, 0, 255)};
	Check(Format_Addresses(two) == "192.168.1.7,10.0.0.255" && Format_Addresses({}).empty(), "a computer's addresses are written one after the other");
	Check(Read_Addresses("192.168.1.7,10.0.0.255") == two, "and read back");
	char const * const bad[] = {"", "ra1-derp", "1.2.3", "1.2.3.4.5", "1.2.3.256", "1.2.3.0004", "1..3.4", "1.2.3.4,", ",1.2.3.4", "1.2.3.4 ", "1.2.3.4;1.2.3.5", "-1.2.3.4", "0.0.0.0", "1.2.3.4,0.0.0.0"};
	bool refused = true;
	for (char const * text : bad) refused = refused && Read_Addresses(text).empty();
	Check(refused, "any other form names none");
	AddressesType many;
	for (unsigned at = 0; at < ADDRESSES_MAX; at++) many.push_back(Address(10, 0, 0, at + 1));
	Check(Read_Addresses(Format_Addresses(many)) == many, "a computer may have as many as the limit");
	many.push_back(Address(10, 0, 1, 1));
	Check(Read_Addresses(Format_Addresses(many)).empty(), "and not one more");

	LineType line;
	Check(Read_Line(":Keen!lan JOIN #cncnet-ts 192.168.1.7,10.0.0.255", line) && line.First == "#cncnet-ts" && line.Addresses == two, "a heartbeat names them");
	Check(Read_Line(":Keen!lan JOIN #cncnet-ts ", line) && line.Addresses.empty() && Read_Line(":Keen!lan PRIVMSG #cncnet-ts 192.168.1.7", line) && line.Addresses.empty(), "other lines do not");
}


LanRoster::LineType Line(char const * name, char const * command, char const * first = "", LanRoster::AddressesType const & addresses = {})
{
	LanRoster::LineType line;
	line.Name = name;
	line.Command = command;
	line.First = first;
	line.Addresses = addresses;
	return(line);
}


void Test_Names(void)
{
	using namespace LanRoster;
	RosterClass roster;
	roster.Take_Own_Name("Slavik");
	std::vector<std::string> before;
	std::uint32_t now = 1000;
	Check(roster.Take("k1", "i1", 1, 10, Line("Keen", "JOIN", "", {10}), now, before) == TAKE_LINE && before.empty(), "a free name goes to the first key that uses it");
	Check(roster.Take("k2", "i2", 1, 11, Line("keen", "JOIN", "", {11}), now, before) == TAKE_DROP, "nobody else speaks under it, in whatever case");
	Check(roster.By_Name("KEEN") != nullptr && roster.By_Name("KEEN")->ID == "i1", "the holder is found by name");
	Check(roster.Take("k2", "i2", 2, 11, Line("Keen", "QUIT"), now, before) == TAKE_DROP && roster.By_Name("Keen") != nullptr, "nobody else gives it back");
	Check(roster.Take("k2", "i2", 3, 11, Line("Morgan", "JOIN"), now, before) == TAKE_LINE, "the other key takes another name");
	Check(roster.Take("k2", "i2", 4, 11, Line("Morgan", "NICK", "Keen"), now, before) == TAKE_DROP && roster.By_Name("Morgan") != nullptr, "a name in use cannot be changed to");
	Check(roster.Take("k2", "i2", 5, 11, Line("Morgan", "NICK", "morgan"), now, before) == TAKE_LINE && roster.By_Name("Morgan")->Name == "morgan", "the case of one's own name can be changed");
	Check(roster.Take("k2", "i2", 6, 11, Line("morgan", "NICK", "Anya"), now, before) == TAKE_LINE && roster.By_Name("Morgan") == nullptr && roster.By_Name("Anya")->ID == "i2", "a free name can be changed to, and the old one is free");
	before.clear();
	Check(roster.Take("k2", "i2", 7, 11, Line("Umagon", "PRIVMSG", "#cncnet-ts"), now, before) == TAKE_LINE && before.size() == 1 && before[0] == ":Anya!lan NICK Umagon", "a change of name that was lost is made up for");
	Check(roster.Take("k2", "i2", 8, 11, Line("Umagon", "QUIT"), now, before) == TAKE_LINE && roster.By_Name("Umagon") == nullptr, "a goodbye frees the name");
	Check(roster.By_ID("i2") != nullptr && roster.By_ID("i2")->Address == 11, "key and address stay known after it");
	Check(roster.Last_With("umagon") != nullptr && roster.Last_With("umagon")->ID == "i2" && roster.Last_With("Anya") == nullptr, "and which name it held last");
	Check(roster.Take("k3", "i3", 1, 12, Line("Umagon", "JOIN"), now, before) == TAKE_LINE && roster.Last_With("Umagon")->ID == "i3", "a freed name can be taken again, and then belongs to nobody else");
}


void Test_Own_Name(void)
{
	using namespace LanRoster;
	RosterClass roster;
	std::vector<std::string> before;
	std::uint32_t const now = 1000;
	Check(roster.Take_Own_Name("Slavik"), "this machine takes a free name");
	Check(roster.Take("k4", "i4", 1, 13, Line("SLAVIK", "JOIN"), now, before) == TAKE_OWN_NAME, "another player who uses it is noticed");
	Check(roster.Take("k4", "i4", 2, 13, Line("Slavik", "QUIT"), now, before) == TAKE_DROP, "but not when he leaves");
	Check(roster.Take("k3", "i3", 1, 12, Line("Umagon", "JOIN"), now, before) == TAKE_LINE, "a third player has a name of his own");
	Check(roster.Take("k3", "i3", 2, 12, Line("Umagon", "NICK", "Slavik"), now, before) == TAKE_DROP && roster.By_Name("Umagon") != nullptr, "nor can this machine's name be changed to");
	Check(!roster.Take_Own_Name("umagon") && roster.Take("k4", "i4", 3, 13, Line("Slavik", "JOIN"), now, before) == TAKE_OWN_NAME, "a name in use is not taken for this machine, and its own one stays");
	Check(roster.Take_Own_Name("Keen") && roster.Take("k4", "i4", 4, 13, Line("Slavik", "JOIN"), now, before) == TAKE_LINE, "with another name its old one is free");
	Check(roster.Take("k5", "i5", 1, 14, Line("Keen", "JOIN"), now, before) == TAKE_OWN_NAME, "and the new one is its own at once");

	roster.Take("k3", "i3", 3, 12, Line("Umagon", "QUIT"), now, before);
	Check(roster.Take_Own_Name("Umagon") && roster.Last_With("Umagon") == nullptr, "a name given back is taken with nobody left who held it");
	before.clear();
	roster.Take("k4", "i4", 5, 13, Line("Umagon", "JOIN"), now, before);
	roster.Release_Silent(now + SILENCE_MS + 1, before);
	Check(before.size() == 1 && before[0] == ":Slavik!lan QUIT :Timed out", "nothing is ever said for this machine's name");
}


void Test_Two_Under_One_Name(void)
{
	using namespace LanRoster;
	RosterClass roster;
	std::vector<std::string> notes;
	roster.Take_Own_Name("Slavik");
	std::uint32_t number = 0;
	auto beat = [&](char const * key, char const * name, std::uint32_t now) {
		roster.Take(key, key, ++number, 10, Line(name, "JOIN"), now, notes);
	};
	beat("k1", "Keen", 10000);
	beat("k2", "Keen", 11000);
	beat("k1", "Keen", 13000);
	beat("k2", "Keen", 15000);
	Check(notes.empty(), "a newcomer has four seconds to take another name");
	beat("k2", "Keen", 15001);
	Check(notes.size() == 1 && notes[0] == ":lan NOTE :Two computers on this network use the name Keen. The one heard first is shown.", "after them two players under one name are spoken of");
	beat("k1", "Keen", 16000);
	beat("k2", "Keen", 18000);
	beat("k2", "Keen", 26000);
	Check(notes.size() == 1, "once");
	beat("k1", "Keen", 40000);
	beat("k2", "Keen", 41000);
	beat("k1", "Keen", 43000);
	beat("k2", "Keen", 45001);
	Check(notes.size() == 2, "and again after it had ended");

	notes.clear();
	beat("k3", "Anya", 50000);
	for (std::uint32_t now = 51000; now <= 62000; now += 1000) beat("k4", "Anya", now);
	Check(notes.empty(), "a player who starts again after a crash is not a second one");

	beat("k5", "Slavik", 70000);
	beat("k5", "Slavik", 74000);
	Check(notes.empty(), "the same goes for this machine's name");
	beat("k5", "Slavik", 74001);
	beat("k5", "Slavik", 77000);
	Check(notes.size() == 1 && notes[0].find(":lan NOTE :Another player on this network uses the name Slavik too.") == 0, "which is said once as well");

	notes.clear();
	beat("k6", "Slavik", 90000);
	beat("k7", "Slavik", 95000);
	Check(notes.empty(), "two newcomers one after the other, each for a moment, are not two who go on");
}


void Test_Silence(void)
{
	using namespace LanRoster;
	RosterClass roster;
	std::vector<std::string> lines;
	std::uint32_t const start = 0xFFFFF000u;		// The clock wraps during the test.
	roster.Take("k1", "i1", 1, 10, Line("Keen", "JOIN"), start, lines);
	roster.Take("k2", "i2", 1, 11, Line("Anya", "JOIN"), start, lines);
	roster.Take("k2", "i2", 2, 11, Line("Anya", "JOIN"), start + 9000, lines);
	roster.Release_Silent(start + SILENCE_MS, lines);
	Check(lines.empty(), "four heartbeats may be missed");
	roster.Release_Silent(start + SILENCE_MS + 1, lines);
	Check(lines.size() == 1 && lines[0] == ":Keen!lan QUIT :Timed out", "a silent player is gone after them");
	Check(roster.By_Name("Keen") == nullptr && roster.By_Name("Anya") != nullptr, "and only that one");
	Check(roster.Last_With("Keen") != nullptr && roster.Last_With("Keen")->ID == "i1", "he is remembered by his name until another takes it");
	lines.clear();
	roster.Release_Silent(start + SILENCE_MS + 2, lines);
	Check(lines.empty(), "it is said once");
	Check(roster.Take("k1", "i1", 2, 10, Line("Keen", "JOIN"), start + 13000, lines) == TAKE_LINE, "he may come back under his name");
	roster.Take("k3", "i3", 1, 12, Line("Keen", "JOIN"), start + 13500, lines);
	roster.Take("k3", "i3", 2, 12, Line("Keen", "JOIN"), start + 24900, lines);
	roster.Release_Silent(start + 25001, lines);
	Check(roster.By_Name("Keen") == nullptr, "lines of another key do not keep a name alive");
}


void Test_Numbers_And_Addresses(void)
{
	using namespace LanRoster;
	RosterClass roster;
	std::vector<std::string> before;
	std::uint32_t const now = 5000;
	Check(roster.Is_New("k1", 5, 10, now), "a new key starts at any number");
	roster.Take("k1", "i1", 5, 10, Line("Keen", "JOIN", "", {10, 20}), now, before);
	Check(!roster.Is_New("k1", 5, 10, now) && !roster.Is_New("k1", 4, 10, now) && roster.Is_New("k1", 6, 10, now), "each number counts once and only upwards");
	Check(roster.Is_New("k2", 1, 10, now), "a number belongs to its key");

	roster.Take("k1", "i1", 6, 20, Line("Keen", "JOIN", "", {10, 20}), now + 3000, before);
	Check(roster.By_ID("i1")->Address == 10, "a line by a second network does not move a player");
	Check(!roster.Is_New("k1", 6, 10, now + 3001), "the copy by the first one shows it is still in use");
	roster.Take("k1", "i1", 7, 20, Line("Keen", "PRIVMSG"), now + 6000, before);
	Check(roster.By_ID("i1")->Address == 10, "so the address stays");
	roster.Take("k1", "i1", 8, 20, Line("Keen", "JOIN", "", {10, 20}), now + 9000, before);
	Check(roster.By_ID("i1")->Address == 20, "an address that has gone quiet is replaced");
	roster.Take("k1", "i1", 9, 30, Line("Keen", "JOIN", "", {10, 30}), now + 9001, before);
	Check(roster.By_ID("i1")->Address == 30, "one the player no longer has is replaced at once");

	roster.Take("k2", "i2", 1, 99, Line("Anya", "JOIN", "", {40}), now, before);
	Check(roster.By_Name("Anya") != nullptr && roster.By_ID("i2")->Address == 0, "a line that comes from an address its sender does not name says nothing of where he is");
	Check(!roster.Is_New("k2", 1, 40, now) && roster.By_ID("i2")->Address == 40, "the copy from his own one does");
	roster.Take("k2", "i2", 2, 99, Line("Anya", "JOIN", "", {40}), now + 60000, before);
	Check(roster.By_ID("i2")->Address == 40, "and stays, however long it has been quiet");
	roster.Take("k3", "i3", 1, 50, Line("Morgan", "JOIN"), now, before);
	Check(roster.By_ID("i3")->Address == 0, "a player who names no address has none");
}


void Test_Shares(void)
{
	using namespace LanRoster;
	RosterClass roster;
	std::vector<std::string> before;
	std::uint32_t const own = static_cast<std::uint32_t>(NAMES_PER_ADDRESS);
	auto join = [&](std::string const & key, std::uint32_t address, std::uint32_t now) {
		return(roster.Take(key, key, 1, address, Line(("Name" + key).c_str(), "JOIN", "", {address}), now, before));
	};
	bool taken = true;
	for (std::uint32_t at = 0; at < own; at++) taken = taken && join("a" + std::to_string(at), 1, 1000) == TAKE_LINE;
	Check(taken && join("a16", 1, 1000) == TAKE_DROP, "one computer holds sixteen names");
	Check(join("b0", 2, 1000) == TAKE_LINE, "which leaves the others theirs");
	Check(roster.Take("c0", "c0", 1, 1, Line("Late", "JOIN", "", {3}), 1000, before) == TAKE_DROP, "a line that comes by a computer with no share left does not count");
	Check(roster.Is_New("c0", 1, 3, 1000) && roster.Take("c0", "c0", 1, 3, Line("Late", "JOIN", "", {3}), 1000, before) == TAKE_LINE, "its copy from its sender's own address does");

	for (std::uint32_t address = 2; address <= NAMES_MAX / own; address++) {
		for (std::uint32_t at = 0; at < own; at++) join("d" + std::to_string(address) + "x" + std::to_string(at), address, 1000);
	}
	Check(roster.Names() == NAMES_MAX && join("more", 99, 1000) == TAKE_DROP && roster.Names() == NAMES_MAX, "all computers together hold the table's number of names");
	Check(roster.Take("a0", "a0", 2, 1, Line("Namea0", "JOIN"), 1000, before) == TAKE_LINE, "those it holds go on");
}


void Test_Forgetting(void)
{
	using namespace LanRoster;
	RosterClass roster;
	std::vector<std::string> before;
	auto pass = [&](std::string const & key, std::uint32_t address, std::uint32_t now) {
		roster.Take(key, key, 1, address, Line("Keen", "JOIN"), now, before);
		return(roster.By_ID(key) != nullptr);
	};
	roster.Take("k0", "k0", 1, 1, Line("Keen", "JOIN"), 1000, before);
	bool kept = true;
	for (std::uint32_t at = 1; at < KEYS_PER_ADDRESS; at++) kept = kept && pass("a" + std::to_string(at), 1, 1000 + at);
	Check(kept && roster.Keys() == KEYS_PER_ADDRESS, "one computer has its share of keys");
	Check(!pass("late", 1, 13001) && roster.By_ID("a1") != nullptr, "a key heard in the last twelve seconds is kept");
	Check(pass("late", 1, 13002) && roster.By_ID("a1") == nullptr && roster.By_ID("a2") != nullptr, "then the one silent longest makes room");
	Check(roster.By_ID("k0") != nullptr && roster.By_Name("Keen")->ID == "k0", "but none that holds a name");

	for (std::uint32_t address = 2; address <= KEYS_MAX / KEYS_PER_ADDRESS; address++) {
		for (std::uint32_t at = 0; at < KEYS_PER_ADDRESS; at++) pass("b" + std::to_string(address) + "x" + std::to_string(at), address, 14000);
	}
	Check(roster.Keys() == KEYS_MAX, "all computers together have the table's number of keys");
	Check(pass("new", 99, 14100) && roster.Keys() == KEYS_MAX && roster.By_ID("a2") == nullptr && roster.By_ID("a3") != nullptr, "a full table forgets the key silent longest, whoever had it");
	Check(roster.By_ID("k0") != nullptr, "a held name is safe there too");
}


void Test_Reorder(void)
{
	using namespace LanRoster;
	OrderClass order;
	std::vector<PendingLineType> ready;
	auto make = [](char const * key, std::uint32_t number) {
		return(PendingLineType{key, key, number, 10, "line" + std::to_string(number), Line("Keen", "PRIVMSG")});
	};
	auto numbers = [&]() {
		std::vector<std::uint32_t> out;
		for (PendingLineType const & item : ready) out.push_back(item.Number);
		ready.clear();
		return(out);
	};

	order.Push(make("k1", 5), 0, 1000, ready);
	Check(numbers() == std::vector<std::uint32_t>({5}) && order.Empty(), "a new key's first line goes through at once");
	order.Push(make("k1", 6), 5, 1005, ready);
	Check(numbers() == std::vector<std::uint32_t>({6}) && order.Empty(), "the next line in order goes through at once");
	order.Push(make("k1", 6), 6, 1006, ready);
	Check(numbers().empty() && order.Empty(), "a line already passed is ignored");

	// Burst reordered by jitter: 8, 9, 7 arrive out of order and leave as 7, 8, 9.
	order.Push(make("k1", 8), 6, 1010, ready);
	order.Push(make("k1", 9), 6, 1012, ready);
	Check(numbers().empty() && !order.Empty() && order.Is_Held("k1", 8) && order.Is_Held("k1", 9) && !order.Is_Held("k1", 7), "lines ahead of a gap wait for the missing one");
	order.Push(make("k1", 8), 6, 1013, ready);
	Check(numbers().empty(), "a copy of a held line is ignored");
	order.Push(make("k1", 7), 6, 1015, ready);
	Check(numbers() == std::vector<std::uint32_t>({7, 8, 9}) && order.Empty(), "once the missing line arrives the whole burst leaves in order");

	// Lost line across a 32-bit clock wrap: 11 and 12 wait for 10, then flush together after REORDER_HOLD_MS.
	std::uint32_t const start = 0xFFFFFFC0u;
	order.Push(make("k1", 11), 9, start, ready);
	order.Push(make("k1", 12), 9, start + 10, ready);
	order.Flush_Due(start + REORDER_HOLD_MS - 1, ready);
	Check(numbers().empty() && !order.Empty(), "a held burst waits its full window");
	order.Flush_Due(start + REORDER_HOLD_MS, ready);
	Check(numbers() == std::vector<std::uint32_t>({11, 12}) && order.Empty(), "a lost line does not stall those behind it");

	// Two separate gaps: 14 flushes first while 16 keeps waiting for 15.
	order.Push(make("k1", 14), 12, 2000, ready);
	order.Push(make("k1", 16), 12, 2010, ready);
	order.Flush_Due(2000 + REORDER_HOLD_MS, ready);
	Check(numbers() == std::vector<std::uint32_t>({14}) && !order.Empty() && order.Is_Held("k1", 16), "a second gap keeps its own wait");
	order.Flush_Due(2000 + 2 * REORDER_HOLD_MS, ready);
	Check(numbers() == std::vector<std::uint32_t>({16}) && order.Empty(), "and flushes once that wait ends");

	// A jump past REORDER_SPAN flushes at once in ascending order.
	order.Push(make("k1", 18), 16, 3000, ready);
	order.Push(make("k1", 16 + REORDER_SPAN + 5), 16, 3005, ready);
	Check(numbers() == std::vector<std::uint32_t>({18, 16 + REORDER_SPAN + 5}) && order.Empty(), "a jump past the span flushes in order");

	// Exceeding REORDER_WINDOW releases the front run rather than growing without bound.
	for (std::uint32_t n = 102; n <= 102 + static_cast<std::uint32_t>(REORDER_WINDOW); n++) order.Push(make("k1", n), 100, 4000, ready);
	Check(ready.size() == REORDER_WINDOW + 1 && ready.front().Number == 102 && ready.back().Number == 102 + static_cast<std::uint32_t>(REORDER_WINDOW) && order.Empty(), "a full window flushes its held run");
	ready.clear();

	// Holding more than REORDER_KEYS_MAX keys flushes the oldest one.
	for (std::uint32_t k = 0; k < REORDER_KEYS_MAX; k++) order.Push(make(("key" + std::to_string(k)).c_str(), 3), 1, 5000 + k, ready);
	Check(numbers().empty(), "up to the key limit are held at once");
	order.Push(make("extra", 3), 1, 6000, ready);
	Check(ready.size() == 1 && ready[0].Key == "key0" && ready[0].Number == 3 && !order.Is_Held("key0", 3) && order.Is_Held("extra", 3), "one more flushes the oldest held key");
	ready.clear();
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
	std::string const lobby = Read_Source("code/shellcncnet.cpp");
	std::string const run = Extract_Block(lobby, "void Lan_Run(", "void Link_Run(");
	Check(Comes_First(run, "LanKeys::Is_Signed(", "Roster.Take(") && Comes_First(run, "Roster.Take(", "Link_Deliver(*link, text, id)"), "a line is handed on only signed and under its sender's own name");

	std::string const handle = Extract_Block(lobby, "void CnCNetClientClass::Handle(", "void CnCNetClientClass::Find_Room_Host(");
	Check(Comes_First(handle, "params[1] == Link->Keys.ID()", "Answer_Guest(from, key"), "a room's host answers the requests made to it");
	Check(Comes_First(handle, "key != RoomHostKey || _stricmp(params[1]", "Room = ROOM_IN"), "a guest is let in by the room's host");
	std::string const refusal = Extract_Block(handle, "command == \"471\"", "command == \"353\"");
	Check(Comes_First(refusal, "if (Lan && (key != RoomHostKey || Room != ROOM_JOINING", "LobbyRouter.On_Error_Numeric("), "and refused by it, for the room he is asking for");
	Check(Comes_First(handle, "params[2] == std::to_string(JoinSince)", "Room = ROOM_IN;") && refusal.find("params[2] != std::to_string(JoinSince)") != std::string::npos, "only the answer to the present question counts");
	Check(Comes_First(refusal, "std::string(\"Could not join: \") + why", "if (Lan) Leave_Room();"), "who is refused gives back the seat a repeated question may have got");
	Check(handle.find("if (Lan && command == \"KICK\" && (key != RoomHostKey") != std::string::npos, "and removed by it");
	Check(handle.find("if (key == Link->Keys.ID() && Host && Room == ROOM_JOINING) Open_Own_Room();") != std::string::npos, "a room's join is no line of the network");
	Check(Comes_First(handle, "LanRoster::Is_Network_Command(command) && key != Link->Keys.ID()) return;", "command == \"LJOIN\""), "nobody else speaks for this machine");
	Check(Comes_First(handle, "if (Lan && key == Link->Keys.ID()) from = Nick;", "State = CNC_ONLINE;"), "the lobby's own join counts under the name it has by then");

	std::string const orders = Extract_Block(lobby, "void CnCNetClientClass::Handle_Room_Command(", "void CnCNetClientClass::Apply_Players(");
	Check(Comes_First(orders, "Lan ? key != RoomHostKey : from != RoomHost", "Apply_Players(args)"), "a room's orders come from its host");
	std::string const v2 = Extract_Block(orders, "command == \"STARTV2\"", "command == \"STARTV3\"");
	std::string const v3 = Extract_Block(orders, "command == \"STARTV3\"", "no such text");
	Check(Comes_First(v2, "Agreed_To_Start()", "Launch()") && Comes_First(v3, "Agreed_To_Start()", "Launch()"), "a game starts only for a player who agreed");
	Check(Comes_First(v2, "Tunnel.Address != address[0]", "Launch()") && Comes_First(v3, "Tunnel.Address != address[0]", "Launch()"), "over the relay the room showed");

	std::string const button = Extract_Block(lobby, "void CnCNetClientClass::Toggle_Ready(", "void CnCNetClientClass::Add_AI(");
	std::string const begin = Extract_Block(lobby, "void CnCNetClientClass::Begin_Start(", "bool CnCNetClientClass::Write_Spawn(");
	std::string const keys = Extract_Block(lobby, "bool CnCNetClientClass::Hand_Over_Keys(", "void CnCNetClientClass::Launch(");
	Check(Comes_First(button, "Everyone_Known(why, true)", "SaidReady = true") && Comes_First(begin, "Everyone_Known(why, true)", "Broadcast_Players()") && Comes_First(keys, "Everyone_Known(fault, false)", "PacketSeal::Hand_Over("), "a player says ready, and a match starts, only when every seat's key is the known one");

	std::string const joinable = Extract_Block(lobby, "bool CnCNetClientClass::Game_Joinable(", "void CnCNetClientClass::Host_Room(");
	Check(joinable.find("Is_Room_Channel(game.Channel)") != std::string::npos, "only a room's channel is joined");
	Check(lobby.find("fprintf(file, \"HostName=%s\\n\"") != std::string::npos, "the launch file names the host");
}

}


int main(void)
{
	Test_Lines();
	Test_Datagram_Form();
	Test_Shared();
	Test_Line_Form();
	Test_Address_Form();
	Test_Names();
	Test_Own_Name();
	Test_Two_Under_One_Name();
	Test_Silence();
	Test_Numbers_And_Addresses();
	Test_Shares();
	Test_Forgetting();
	Test_Reorder();
	Test_Places();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
