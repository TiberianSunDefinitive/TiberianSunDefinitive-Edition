/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                     $Archive:: /Sun/WSPUDP.h                                               $*
 *                                                                                             *
 *                      $Author:: Joe_b                                                       $*
 *                                                                                             *
 *                     $Modtime:: 8/05/97 6:45p                                               $*
 *                                                                                             *
 *                    $Revision:: 3                                                           $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "packetseal.h"
#include "wsproto.h"

#include <nspapi.h>
#include <vector>


/*
**	Class to allow access to UDP specific portions of the Winsock interface.
**
*/
class UDPInterfaceClass : public WinsockInterfaceClass {
		typedef WinsockInterfaceClass BASECLASS;

	public:

		UDPInterfaceClass (void);
		virtual ~UDPInterfaceClass(void) override;

		virtual int Message_Handler(HWND window, UINT message, UINT wParam, LONG lParam) override;
		virtual bool Open_Socket ( SOCKET socketnum ) override;
		virtual void Set_Broadcast_Address ( const IPXAddressClass &address ) override;
		virtual void Clear_Broadcast_Addresses(void) override;
		virtual void Broadcast (void *buffer, int buffer_len) override;

		/*
		 * Ports are in host order. Left unset, both follow WestwoodOnline_PortNumber; a
		 * local port of zero binds whatever port Winsock hands out.
		 */
		void Set_Local_Port(unsigned short port);
		void Set_Destination_Port(unsigned short port);

		void Enable_Broadcast(bool enable);

		/*
		 * Route everything through a CnCNet tunnel server, which forwards between players
		 * that cannot reach each other directly. Every datagram gains a routing header
		 * naming the sender and the recipient by their tunnel ID; a player is addressed by
		 * that ID in place of a real endpoint. All arguments are in network order.
		 */
		void Configure_Tunnel(unsigned short local_id, unsigned long tunnel_ip, unsigned short tunnel_port);

		/*
		 * The same through a version 3 tunnel, whose routing header names the sender and the
		 * recipient by 32 bit IDs, and which forwards only to machines that have registered
		 * with it lately. A player is addressed by the ID held where the IP address goes.
		 */
		void Configure_Tunnel_V3(unsigned long local_id, unsigned long tunnel_ip, unsigned short tunnel_port);

		/*
		 * Seals every datagram with the key of the player it goes to, and takes only sealed ones.
		 * Without keys the datagrams go out and come in as they are.
		 */
		void Configure_Seal(std::vector<PacketSeal::PeerType> const & peers);

		virtual ProtocolEnum Get_Protocol (void) override {
			return(PROTOCOL_UDP);
		};

		virtual int Protocol_Event_Message (void) override {
			return(WM_UDPASYNCEVENT);
		};

		virtual int Get_Num_Local_Addresses(void) override {
			return(LocalAddresses.Count());
		};

		virtual unsigned char *Get_Local_Address(int index) override {
			return(LocalAddresses[index]);
		};

	protected:

		virtual void Fetch_Packets(void) override;

	private:

		bool Take_Packet(void);
		void Register_Local_Addresses();

		/*
		 * Wrappers around sendto/recvfrom that add and strip the tunnel routing header.
		 * They fall through to plain Winsock when no tunnel is configured.
		 */
		int Send_To(const char *buffer, int buffer_len, sockaddr_in *destination);
		int Receive_From(char *buffer, int buffer_len, sockaddr_in *source);
		void Register_V3(bool force);

		/*
		**	Addresses to send to when broadcasting a packet.
		*/
		DynamicVectorClass <IPXAddressClass *> BroadcastAddresses;

		/*
		**	List of local addresses.
		*/
		DynamicVectorClass <unsigned char *> LocalAddresses;

		unsigned short LocalPort;
		unsigned short DestinationPort;
		bool LocalPortSet;
		bool DestinationPortSet;
		bool UseBroadcast;

		// A tunnel is in use when TunnelPort is non-zero.
		unsigned short TunnelID;
		unsigned long TunnelIP;
		unsigned short TunnelPort;

		// A version 3 tunnel is in use when TunnelV3 is set.
		bool TunnelV3;
		unsigned long TunnelID3;
		unsigned long LastRegister;

		PacketSeal::SealClass MatchSeal;
};

// What a version 3 tunnel peer carries where the port goes, so its address is told apart.
#define TUNNEL_V3_PEER_PORT 0x0300
