/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Exercises the framing that carries unacknowledged packets in the next datagram.

#include "netbundle.h"
#include "netadmit.h"

#include <array>
#include <cstdio>
#include <vector>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


std::vector<std::byte> Part(unsigned char fill, std::size_t size)
{
	return(std::vector<std::byte>(size, static_cast<std::byte>(fill)));
}


void Test_Round_Trip(void)
{
	std::array<std::byte, 64> out{};
	NetBundle::Builder builder(out, 7);
	std::vector<std::byte> const a = Part(1, 5);
	std::vector<std::byte> const b = Part(2, 9);
	Check(builder.Add(a) && builder.Add(b), "two parts fit");
	Check(builder.Size() == 7 + 2 + 5 + 2 + 9 && builder.Parts() == 2, "the size counts headers, lengths and parts");

	std::vector<std::vector<std::byte>> seen;
	bool const ok = NetBundle::Split(std::span<std::byte const>(out).subspan(7, builder.Size() - 7),
		[&](std::span<std::byte const> part) {seen.emplace_back(part.begin(), part.end());});
	Check(ok && seen.size() == 2 && seen[0] == a && seen[1] == b, "the parts come back whole and in order");
}


void Test_Limits(void)
{
	std::array<std::byte, 20> out{};
	NetBundle::Builder builder(out, 7);
	Check(builder.Add(Part(1, 8)), "a part that fits is added");
	Check(!builder.Add(Part(2, 8)) && builder.Parts() == 1, "a part that does not fit is refused and leaves the bundle alone");
	Check(!builder.Add({}), "an empty part is refused");

	std::array<std::byte, 256> large{};
	NetBundle::Builder many(large, 7);
	int added = 0;
	for (int i = 0; i < 10; i++) {
		added += many.Add(Part(3, 4)) ? 1 : 0;
	}
	Check(added == NetBundle::MAX_PARTS, "a bundle holds at most four parts");
}


void Test_Malformed(void)
{
	auto never = [](std::span<std::byte const>) {Check(false, "no part of a malformed bundle is visited");};

	std::vector<std::byte> truncated = {std::byte{5}, std::byte{0}, std::byte{1}, std::byte{2}};
	Check(!NetBundle::Split(truncated, never), "a part longer than the bytes left is refused");

	std::vector<std::byte> stray = {std::byte{1}};
	Check(!NetBundle::Split(stray, never), "a stray byte is refused");

	std::vector<std::byte> zero = {std::byte{0}, std::byte{0}};
	Check(!NetBundle::Split(zero, never), "a zero-length part is refused");

	std::vector<std::byte> good = {std::byte{1}, std::byte{0}, std::byte{9}, std::byte{5}, std::byte{0}};
	Check(!NetBundle::Split(good, never), "a good part followed by a bad one visits nothing");

	std::vector<std::byte> five;
	for (int i = 0; i < 5; i++) {
		five.push_back(std::byte{1});
		five.push_back(std::byte{0});
		five.push_back(std::byte{7});
	}
	Check(!NetBundle::Split(five, never), "more than four parts is refused");
}


void Test_Admission(void)
{
	std::array<std::byte, 16> packet{};
	packet[2] = static_cast<std::byte>(NetAdmission::PacketCode::BUNDLE);
	NetAdmission::ConnectionResult result = NetAdmission::Admit_Connection_Packet(packet, NetAdmission::PRIVATE_HEADER_SIZE, 64);
	Check(result.Succeeded() && result.Payload.size() == packet.size() - NetAdmission::PRIVATE_HEADER_SIZE,
		"a bundle packet is admitted with its payload");

	result = NetAdmission::Admit_Connection_Packet(std::span<std::byte const>(packet).first(NetAdmission::PRIVATE_HEADER_SIZE),
		NetAdmission::PRIVATE_HEADER_SIZE, 64);
	Check(result.ErrorCode == NetAdmission::Error::INVALID_PACKET_LENGTH, "a bundle without parts is refused");

	packet[2] = static_cast<std::byte>(NetAdmission::PacketCode::COUNT);
	result = NetAdmission::Admit_Connection_Packet(packet, NetAdmission::PRIVATE_HEADER_SIZE, 64);
	Check(result.ErrorCode == NetAdmission::Error::INVALID_PACKET_CODE, "the code after the bundle code is still invalid");
}

}	// namespace


int main(void)
{
	Test_Round_Trip();
	Test_Limits();
	Test_Malformed();
	Test_Admission();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
