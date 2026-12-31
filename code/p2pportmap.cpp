/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "p2pportmap.h"

#include <algorithm>


namespace P2P {

namespace {

constexpr std::uint16_t LAN_LOBBY_PORT = 1234;
constexpr std::uint16_t FIRST_USER_PORT = 1024;

constexpr std::uint8_t PMP_VERSION = 0;
constexpr std::uint8_t PMP_ADDRESS = 0;
constexpr std::uint8_t PMP_MAP_UDP = 1;

constexpr std::uint8_t PCP_VERSION = 2;
constexpr std::uint8_t PCP_MAP = 1;
constexpr std::uint8_t PCP_UDP = 17;
constexpr std::size_t PCP_MAP_SIZE = 60;
constexpr std::size_t PCP_MAX_SIZE = 1100;

constexpr std::uint8_t REPLY = 128;
constexpr std::uint8_t WRONG_VERSION = 1;		// The same number in both protocols.

constexpr std::array<std::uint8_t, 12> V4_PREFIX = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};


void Put_16(BytesType & out, std::uint32_t value)
{
	out.push_back(static_cast<std::uint8_t>(value >> 8));
	out.push_back(static_cast<std::uint8_t>(value));
}


void Put_32(BytesType & out, std::uint32_t value)
{
	Put_16(out, value >> 16);
	Put_16(out, value);
}


std::uint16_t Read_16(ViewType data, std::size_t at)
{
	return(static_cast<std::uint16_t>(data[at] << 8 | data[at + 1]));
}


std::uint32_t Read_32(ViewType data, std::size_t at)
{
	return(static_cast<std::uint32_t>(Read_16(data, at)) << 16 | Read_16(data, at + 2));
}


// The part both NAT-PMP replies share; Answer is GRANTED only if the rest has the full size.
std::optional<PortMapReplyType> Read_Pmp_Header(ViewType datagram, std::uint8_t opcode, std::size_t size)
{
	if (datagram.size() < 8 || datagram[1] != REPLY + opcode) {
		return(std::nullopt);
	}
	PortMapReplyType reply;
	std::uint16_t const code = Read_16(datagram, 2);
	if (datagram[0] != PMP_VERSION || code == WRONG_VERSION) {
		reply.Answer = PortMapAnswer::OTHER_VERSION;
		return(reply);
	}
	reply.Epoch = Read_32(datagram, 4);
	if (code == 0) {
		if (datagram.size() != size) {
			return(std::nullopt);
		}
		reply.Answer = PortMapAnswer::GRANTED;
	}
	return(reply);
}

}	// namespace


bool Is_Mappable_Port(std::uint16_t port)
{
	return(port >= FIRST_USER_PORT && port != LAN_LOBBY_PORT);
}


BytesType Make_Pmp_Address_Request(void)
{
	return{PMP_VERSION, PMP_ADDRESS};
}


BytesType Make_Pmp_Map_Request(std::uint16_t port, std::uint16_t wanted, std::uint32_t lifetime)
{
	if (!Is_Mappable_Port(port) || !Is_Mappable_Port(wanted)) {
		return{};
	}
	BytesType request = {PMP_VERSION, PMP_MAP_UDP, 0, 0};
	Put_16(request, port);
	Put_16(request, lifetime != 0 ? wanted : 0);
	Put_32(request, lifetime);
	return(request);
}


BytesType Make_Pcp_Map_Request(EndpointType const & own, MapNonceType const & nonce, std::uint16_t wanted, std::uint32_t lifetime)
{
	if (!Is_Mappable_Port(own.Port) || !Is_Mappable_Port(wanted)) {
		return{};
	}
	BytesType request = {PCP_VERSION, PCP_MAP, 0, 0};
	Put_32(request, lifetime);
	if (own.IsV6) {
		request.insert(request.end(), own.Address.begin(), own.Address.end());
	} else {
		request.insert(request.end(), V4_PREFIX.begin(), V4_PREFIX.end());
		request.insert(request.end(), own.Address.begin(), own.Address.begin() + 4);
	}
	request.insert(request.end(), nonce.begin(), nonce.end());
	Put_32(request, static_cast<std::uint32_t>(PCP_UDP) << 24);
	Put_16(request, own.Port);
	Put_16(request, wanted);

	// Any address of the family will do.
	if (own.IsV6) {
		request.resize(PCP_MAP_SIZE);
	} else {
		request.insert(request.end(), V4_PREFIX.begin(), V4_PREFIX.end());
		Put_32(request, 0);
	}
	return(request);
}


std::optional<PortMapReplyType> Read_Pmp_Address_Reply(ViewType datagram)
{
	std::optional<PortMapReplyType> reply = Read_Pmp_Header(datagram, PMP_ADDRESS, 12);
	if (reply && reply->Answer == PortMapAnswer::GRANTED) {
		std::copy_n(datagram.begin() + 8, 4, reply->External.Address.begin());
	}
	return(reply);
}


std::optional<PortMapReplyType> Read_Pmp_Map_Reply(ViewType datagram, std::uint16_t port)
{
	std::optional<PortMapReplyType> reply = Read_Pmp_Header(datagram, PMP_MAP_UDP, 16);
	if (reply && reply->Answer == PortMapAnswer::GRANTED) {
		if (Read_16(datagram, 8) != port) {
			return(std::nullopt);
		}
		reply->External.Port = Read_16(datagram, 10);
		reply->Lifetime = Read_32(datagram, 12);
	}
	return(reply);
}


std::optional<PortMapReplyType> Read_Pcp_Map_Reply(ViewType datagram, MapNonceType const & nonce, std::uint16_t port)
{
	if (datagram.size() < 4 || datagram.size() > PCP_MAX_SIZE || (datagram[1] & REPLY) == 0) {
		return(std::nullopt);
	}
	PortMapReplyType reply;
	if (datagram[0] != PCP_VERSION || datagram[3] == WRONG_VERSION) {
		reply.Answer = PortMapAnswer::OTHER_VERSION;
		return(reply);
	}
	if (datagram.size() < PCP_MAP_SIZE || datagram.size() % 4 != 0
		|| datagram[1] != REPLY + PCP_MAP
		|| !std::equal(nonce.begin(), nonce.end(), datagram.begin() + 24)
		|| datagram[36] != PCP_UDP
		|| Read_16(datagram, 40) != port) {
		return(std::nullopt);
	}
	reply.Lifetime = Read_32(datagram, 4);
	reply.Epoch = Read_32(datagram, 8);
	if (datagram[3] != 0) {
		return(reply);
	}
	reply.Answer = PortMapAnswer::GRANTED;
	reply.External.Port = Read_16(datagram, 42);
	reply.External.IsV6 = !std::equal(V4_PREFIX.begin(), V4_PREFIX.end(), datagram.begin() + 44);
	if (reply.External.IsV6) {
		std::copy_n(datagram.begin() + 44, 16, reply.External.Address.begin());
	} else {
		std::copy_n(datagram.begin() + 56, 4, reply.External.Address.begin());
	}
	return(reply);
}

}
