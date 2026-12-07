/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "netbench.h"

#include "adaptdelay.h"
#include "cmdcount.h"
#include "dropcut.h"
#include "event.h"
#include "latencyview.h"
#include "netadmit.h"
#include "netbundle.h"
#include "netpacket.h"
#include "netsemantic.h"
#include "nettiming.h"
#include "soakplan.h"
#include "syncparts.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <span>
#include <string>
#include <utility>
#include <vector>


namespace NetBench
{
	namespace
	{
		constexpr std::uint16_t SIM_MAGIC = 0x5453u;
		constexpr int MAX_PEERS = 4;
		constexpr int CRC_RING_SIZE = 1024;
		constexpr std::size_t ENVELOPE_SIZE = offsetof(EventClass, Data) + sizeof(decltype(std::declval<EventClass>().Data.FrameInfo));
		constexpr std::size_t RELAY_HEAD_SIZE = offsetof(EventClass, Data) + sizeof(decltype(std::declval<EventClass>().Data.DropCutoff));
		constexpr std::uint64_t DROP_ALIVE_WINDOW_MS = 2000;
		constexpr int MAP_TIBERIUM_CELLS = 256;

		static_assert(sizeof(decltype(std::declval<EventClass>().Data.DropCutoff)) == sizeof(decltype(std::declval<EventClass>().Data.FrameInfo)));


		struct InFlightDatagram
		{
			int FromPeer = 0;
			int ToPeer = 0;
			std::uint64_t DeliverMs = 0;
			std::uint64_t SeqOrder = 0;
			std::vector<std::byte> Bytes;
		};


		class VirtualMesh
		{
		public:
			explicit VirtualMesh(LinkProfile const & profile)
				: Profile(profile), Rng(profile.Seed)
			{
			}

			void Send_Datagram(int from, int to, std::uint64_t now_ms, std::span<std::byte const> payload)
			{
				if (from < 0 || from >= MAX_PEERS || to < 0 || to >= MAX_PEERS || from == to || payload.empty()) {
					return;
				}
				std::uint32_t const crc = NetAdmission::Calculate_Datagram_CRC(payload);
				std::vector<std::byte> wire(sizeof(crc) + payload.size());
				std::memcpy(wire.data(), &crc, sizeof(crc));
				std::memcpy(wire.data() + sizeof(crc), payload.data(), payload.size());

				DatagramsSent++;

				bool const cut_pair = ((from == Profile.CutPeerA && to == Profile.CutPeerB)
					|| (from == Profile.CutPeerB && to == Profile.CutPeerA));
				if (cut_pair && Profile.CutAtMs > 0 && now_ms >= Profile.CutAtMs) {
					DatagramsDropped++;
					DatagramsDroppedCut++;
					return;
				}

				if (Profile.BlackoutEndMs > Profile.BlackoutStartMs
					&& now_ms >= Profile.BlackoutStartMs && now_ms < Profile.BlackoutEndMs) {
					DatagramsDropped++;
					DatagramsDroppedBlackout++;
					return;
				}

				if (Rng.Chance_Permille(Profile.LossPermille)) {
					DatagramsDropped++;
					DatagramsDroppedLoss++;
					return;
				}

				int base_delay = Profile.BaseOneWayMs;
				if (Profile.SpikeEndMs > Profile.SpikeStartMs
					&& now_ms >= Profile.SpikeStartMs && now_ms < Profile.SpikeEndMs) {
					base_delay = Profile.SpikeOneWayMs;
				}

				std::int64_t jitter = Profile.JitterMs > 0 ? Rng.Range(-Profile.JitterMs, Profile.JitterMs) : 0;
				std::int64_t extra = (Profile.ReorderPermille > 0 && Rng.Chance_Permille(Profile.ReorderPermille))
					? Profile.ReorderExtraMs : 0;
				std::int64_t const one_way = std::max<std::int64_t>(1, static_cast<std::int64_t>(base_delay) + jitter + extra);
				std::uint64_t const deliver_ms = now_ms + static_cast<std::uint64_t>(one_way);

				if (deliver_ms < LastDeliverByPair[from][to]) {
					DatagramsReordered++;
				} else {
					LastDeliverByPair[from][to] = deliver_ms;
				}

				InFlight.push_back(InFlightDatagram{from, to, deliver_ms, ++NextSeqOrder, std::move(wire)});
			}

			std::vector<InFlightDatagram> Take_Due(int to_peer, std::uint64_t now_ms)
			{
				std::vector<InFlightDatagram> due;
				std::vector<InFlightDatagram> remaining;
				remaining.reserve(InFlight.size());
				for (InFlightDatagram & dgram : InFlight) {
					if (dgram.ToPeer == to_peer && dgram.DeliverMs <= now_ms) {
						due.push_back(std::move(dgram));
					} else {
						remaining.push_back(std::move(dgram));
					}
				}
				InFlight.swap(remaining);
				std::sort(due.begin(), due.end(), [](InFlightDatagram const & a, InFlightDatagram const & b) {
					if (a.DeliverMs != b.DeliverMs) {
						return(a.DeliverMs < b.DeliverMs);
					}
					return(a.SeqOrder < b.SeqOrder);
				});
				DatagramsDelivered += due.size();
				return(due);
			}

			std::uint64_t DatagramsSent = 0;
			std::uint64_t DatagramsDelivered = 0;
			std::uint64_t DatagramsDropped = 0;
			std::uint64_t DatagramsDroppedLoss = 0;
			std::uint64_t DatagramsDroppedBlackout = 0;
			std::uint64_t DatagramsDroppedCut = 0;
			std::uint64_t DatagramsReordered = 0;

		private:
			LinkProfile Profile;
			SplitMix64 Rng;
			std::uint64_t NextSeqOrder = 0;
			std::array<std::array<std::uint64_t, MAX_PEERS>, MAX_PEERS> LastDeliverByPair{};
			std::vector<InFlightDatagram> InFlight;
		};


		void Write_Conn_Header(std::span<std::byte> out, NetAdmission::PacketCode code, std::uint32_t packet_id)
		{
			std::uint16_t const magic = SIM_MAGIC;
			std::uint8_t const raw_code = static_cast<std::uint8_t>(code);
			std::memcpy(out.data(), &magic, sizeof(magic));
			std::memcpy(out.data() + sizeof(magic), &raw_code, sizeof(raw_code));
			std::memcpy(out.data() + sizeof(magic) + sizeof(raw_code), &packet_id, sizeof(packet_id));
		}


		std::vector<std::byte> Frame_Conn_Packet(NetAdmission::PacketCode code, std::uint32_t packet_id, std::span<std::byte const> app_payload)
		{
			std::vector<std::byte> out(NetAdmission::PRIVATE_HEADER_SIZE + app_payload.size());
			Write_Conn_Header(out, code, packet_id);
			if (!app_payload.empty()) {
				std::memcpy(out.data() + NetAdmission::PRIVATE_HEADER_SIZE, app_payload.data(), app_payload.size());
			}
			return(out);
		}


		struct ReliableEntry
		{
			std::uint32_t PacketId = 0;
			std::vector<std::byte> WirePacket;
			std::uint64_t FirstSentMs = 0;
			std::uint64_t LastSentMs = 0;
			unsigned int SendCount = 0;
			bool Acked = false;
		};


		struct ChannelStats
		{
			std::uint64_t Resends = 0;
			std::uint64_t BundlesSent = 0;
			std::uint64_t BundlePartsSent = 0;
			std::uint64_t BundlesReceived = 0;
			std::uint64_t PlainDatagrams = 0;
			std::uint64_t AdmissionErrors = 0;
			std::uint64_t MalformedBundles = 0;
			std::vector<int> RttSamplesMs;
		};


		class SimChannel
		{
		public:
			void Send_App(std::span<std::byte const> app_payload, bool ack_required, std::uint64_t now_ms,
				VirtualMesh & mesh, int from_peer, int to_peer, ChannelStats & stats)
			{
				if (ack_required) {
					std::uint32_t const id = ++NextSendAckId;
					ReliableEntry entry;
					entry.PacketId = id;
					entry.WirePacket = Frame_Conn_Packet(NetAdmission::PacketCode::DATA_ACK, id, app_payload);
					entry.FirstSentMs = now_ms;
					entry.LastSentMs = now_ms;
					entry.SendCount = 1;
					SendQueue.push_back(std::move(entry));
					Send_With_Bundle(SendQueue.size() - 1, now_ms, mesh, from_peer, to_peer, stats);
				} else {
					std::uint32_t const id = ++NextSendNoAckId;
					std::vector<std::byte> plain = Frame_Conn_Packet(NetAdmission::PacketCode::DATA_NOACK, id, app_payload);
					Send_Transient_With_Bundle(plain, now_ms, mesh, from_peer, to_peer, stats);
				}
			}

			void Service_Retries(std::uint64_t now_ms, unsigned int base_retry_ticks,
				VirtualMesh & mesh, int from_peer, int to_peer, ChannelStats & stats)
			{
				for (std::size_t i = 0; i < SendQueue.size(); i++) {
					ReliableEntry & entry = SendQueue[i];
					if (entry.Acked) {
						continue;
					}
					unsigned int const interval_ticks = NetTiming::Retry_Interval(base_retry_ticks, entry.SendCount);
					std::uint64_t const interval_ms = std::max<std::uint64_t>(
						34ULL, (static_cast<std::uint64_t>(interval_ticks) * 1000ULL) / NetTiming::NET_TICKS_PER_SECOND);
					if (now_ms - entry.LastSentMs >= interval_ms) {
						entry.SendCount++;
						entry.LastSentMs = now_ms;
						stats.Resends++;
						Send_With_Bundle(i, now_ms, mesh, from_peer, to_peer, stats);
					}
				}
			}

			void Receive_Datagram(std::span<std::byte const> datagram, std::uint64_t now_ms,
				VirtualMesh & mesh, int local_peer, int remote_peer,
				std::vector<std::vector<std::byte>> & delivered_apps, ChannelStats & stats)
			{
				NetAdmission::DatagramResult const adm = NetAdmission::Admit_Datagram(datagram, NetAdmission::DATAGRAM_PAYLOAD_CAPACITY);
				if (!adm.Succeeded()) {
					stats.AdmissionErrors++;
					return;
				}
				Process_Packet(adm.Payload, now_ms, mesh, local_peer, remote_peer, delivered_apps, stats, false);
			}

			void Flush_Ack_Prefix(void)
			{
				while (!SendQueue.empty() && SendQueue.front().Acked) {
					SendQueue.pop_front();
				}
			}

			int Recent_Rtt_Ms(int fallback_ms) const
			{
				return(HasRtt ? SmoothedRttMs : fallback_ms);
			}

			int Loss_Percent(void) const
			{
				std::uint64_t const total = TotalSentPackets + TotalResentAcked;
				if (total == 0) {
					return(0);
				}
				return(static_cast<int>(std::min<std::uint64_t>(100ULL, (TotalResentAcked * 100ULL) / total)));
			}

			int Resend_Count(void) const
			{
				return(static_cast<int>(TotalResentAcked));
			}

		private:
			void Send_With_Bundle(std::size_t primary_idx, std::uint64_t now_ms,
				VirtualMesh & mesh, int from_peer, int to_peer, ChannelStats & stats)
			{
				ReliableEntry const & primary = SendQueue[primary_idx];
				std::array<std::byte, NetAdmission::DATAGRAM_PAYLOAD_CAPACITY> buf{};
				if (primary.WirePacket.size() + 2 * NetBundle::PART_LENGTH_SIZE >= buf.size()) {
					stats.PlainDatagrams++;
					TotalSentPackets++;
					mesh.Send_Datagram(from_peer, to_peer, now_ms, primary.WirePacket);
					return;
				}

				Write_Conn_Header(buf, NetAdmission::PacketCode::BUNDLE, 0);
				NetBundle::Builder builder(buf, NetAdmission::PRIVATE_HEADER_SIZE);
				builder.Add(primary.WirePacket);

				for (std::size_t i = 0; i < SendQueue.size(); i++) {
					if (i == primary_idx) {
						continue;
					}
					ReliableEntry const & extra = SendQueue[i];
					if (extra.Acked || extra.SendCount == 0) {
						continue;
					}
					builder.Add(extra.WirePacket);
				}

				if (builder.Parts() < 2) {
					stats.PlainDatagrams++;
					TotalSentPackets++;
					mesh.Send_Datagram(from_peer, to_peer, now_ms, primary.WirePacket);
					return;
				}
				stats.BundlesSent++;
				stats.BundlePartsSent += static_cast<std::uint64_t>(builder.Parts());
				TotalSentPackets++;
				mesh.Send_Datagram(from_peer, to_peer, now_ms, std::span<std::byte const>(buf.data(), builder.Size()));
			}

			void Send_Transient_With_Bundle(std::span<std::byte const> primary_wire, std::uint64_t now_ms,
				VirtualMesh & mesh, int from_peer, int to_peer, ChannelStats & stats)
			{
				std::array<std::byte, NetAdmission::DATAGRAM_PAYLOAD_CAPACITY> buf{};
				if (primary_wire.size() + 2 * NetBundle::PART_LENGTH_SIZE >= buf.size()) {
					stats.PlainDatagrams++;
					TotalSentPackets++;
					mesh.Send_Datagram(from_peer, to_peer, now_ms, primary_wire);
					return;
				}

				Write_Conn_Header(buf, NetAdmission::PacketCode::BUNDLE, 0);
				NetBundle::Builder builder(buf, NetAdmission::PRIVATE_HEADER_SIZE);
				builder.Add(primary_wire);

				for (ReliableEntry const & extra : SendQueue) {
					if (extra.Acked || extra.SendCount == 0) {
						continue;
					}
					builder.Add(extra.WirePacket);
				}

				if (builder.Parts() < 2) {
					stats.PlainDatagrams++;
					TotalSentPackets++;
					mesh.Send_Datagram(from_peer, to_peer, now_ms, primary_wire);
					return;
				}
				stats.BundlesSent++;
				stats.BundlePartsSent += static_cast<std::uint64_t>(builder.Parts());
				TotalSentPackets++;
				mesh.Send_Datagram(from_peer, to_peer, now_ms, std::span<std::byte const>(buf.data(), builder.Size()));
			}

			void Process_Packet(std::span<std::byte const> pkt, std::uint64_t now_ms,
				VirtualMesh & mesh, int local_peer, int remote_peer,
				std::vector<std::vector<std::byte>> & delivered_apps, ChannelStats & stats, bool inside_bundle)
			{
				NetAdmission::ConnectionResult const conn = NetAdmission::Admit_Connection_Packet(
					pkt, NetAdmission::PRIVATE_HEADER_SIZE, NetAdmission::DATAGRAM_PAYLOAD_CAPACITY);
				if (!conn.Succeeded() || conn.Magic != SIM_MAGIC) {
					stats.AdmissionErrors++;
					return;
				}

				if (conn.Code == static_cast<std::uint8_t>(NetAdmission::PacketCode::BUNDLE)) {
					if (inside_bundle) {
						stats.AdmissionErrors++;
						return;
					}
					stats.BundlesReceived++;
					bool const ok = NetBundle::Split(conn.Payload, [&](std::span<std::byte const> part) {
						if (part.size() > NetAdmission::PRIVATE_HEADER_SIZE
							&& static_cast<std::uint8_t>(part[sizeof(std::uint16_t)]) != static_cast<std::uint8_t>(NetAdmission::PacketCode::BUNDLE)) {
							Process_Packet(part, now_ms, mesh, local_peer, remote_peer, delivered_apps, stats, true);
						}
					});
					if (!ok) {
						stats.MalformedBundles++;
					}
					return;
				}

				if (conn.Code == static_cast<std::uint8_t>(NetAdmission::PacketCode::ACK)) {
					for (ReliableEntry & entry : SendQueue) {
						if (!entry.Acked && entry.PacketId == conn.PacketID) {
							entry.Acked = true;
							if (entry.SendCount > 1) {
								TotalResentAcked += static_cast<std::uint64_t>(entry.SendCount - 1);
							}
							if (entry.SendCount == 1) {
								int const sample = static_cast<int>(std::max<std::uint64_t>(1ULL, now_ms - entry.FirstSentMs));
								stats.RttSamplesMs.push_back(sample);
								SmoothedRttMs = HasRtt ? ((SmoothedRttMs * 3 + sample) / 4) : sample;
								HasRtt = true;
							}
							break;
						}
					}
					Flush_Ack_Prefix();
					return;
				}

				if (conn.Code == static_cast<std::uint8_t>(NetAdmission::PacketCode::DATA_NOACK)) {
					std::vector<std::byte> app(conn.Payload.begin(), conn.Payload.end());
					if (NetAdmission::Validate_Destination(app, NetAdmission::DATAGRAM_PAYLOAD_CAPACITY) == NetAdmission::Error::NONE) {
						delivered_apps.push_back(std::move(app));
					}
					return;
				}

				if (conn.Code == static_cast<std::uint8_t>(NetAdmission::PacketCode::DATA_ACK)) {
					std::array<std::byte, NetAdmission::PRIVATE_HEADER_SIZE> ack{};
					Write_Conn_Header(ack, NetAdmission::PacketCode::ACK, conn.PacketID);
					mesh.Send_Datagram(local_peer, remote_peer, now_ms, ack);

					if (conn.PacketID >= NextReadAckId && !RecvBuffer.contains(conn.PacketID)) {
						RecvBuffer[conn.PacketID] = std::vector<std::byte>(conn.Payload.begin(), conn.Payload.end());
					}
					while (true) {
						auto it = RecvBuffer.find(NextReadAckId);
						if (it == RecvBuffer.end()) {
							break;
						}
						delivered_apps.push_back(std::move(it->second));
						RecvBuffer.erase(it);
						NextReadAckId++;
					}
				}
			}

			std::uint32_t NextSendAckId = 0;
			std::uint32_t NextSendNoAckId = 0;
			std::uint32_t NextReadAckId = 1;
			std::deque<ReliableEntry> SendQueue;
			std::map<std::uint32_t, std::vector<std::byte>> RecvBuffer;
			int SmoothedRttMs = 0;
			bool HasRtt = false;
			std::uint64_t TotalSentPackets = 0;
			std::uint64_t TotalResentAcked = 0;
		};


		std::vector<std::byte> Encode_Standalone_Envelope(EventClass const & env)
		{
			std::vector<std::byte> out(ENVELOPE_SIZE);
			std::memcpy(out.data(), &env, ENVELOPE_SIZE);
			return(out);
		}


		void Append_Compressed_Event(std::vector<std::byte> & out, EventClass const & ev)
		{
			out.push_back(static_cast<std::byte>(ev.Type));
			if (ev.Type == EventClass::MEGAMISSION) {
				out.push_back(static_cast<std::byte>(1));
			}
			std::size_t const len = EventClass::EventLength[ev.Type];
			std::size_t const offset = (ev.Type == EventClass::RESPONSE_TIME)
				? offsetof(decltype(std::declval<EventClass>().Data.FrameInfo), Delay) : 0;
			if (len > 0) {
				std::byte const * ptr = reinterpret_cast<std::byte const *>(&ev.Data) + offset;
				out.insert(out.end(), ptr, ptr + len);
			}
		}


		std::vector<std::byte> Encode_Compressed_Frame_Packet(EventClass const & env, std::vector<EventClass> const & cmds)
		{
			std::vector<std::byte> out = Encode_Standalone_Envelope(env);
			for (EventClass const & ev : cmds) {
				Append_Compressed_Event(out, ev);
			}
			return(out);
		}


		std::vector<std::byte> Encode_Drop_Relay_Packet(EventClass const & env, EventClass const & cmd)
		{
			std::vector<std::byte> out = Encode_Standalone_Envelope(env);
			std::array<std::byte, sizeof(EventClass) + 8> body{};
			std::size_t const body_len = NetPacket::Encode_Relay_Body(cmd, body);
			out.insert(out.end(), body.begin(), body.begin() + static_cast<std::ptrdiff_t>(body_len));
			return(out);
		}


		struct PeerSimState
		{
			int Id = 0;
			int Frame = 0;
			int DesiredFrameRate = 60;
			int FrameSendRate = 3;
			int MaxAhead = 9;
			int MaxAheadStart = 9;
			int MaxAheadPeak = 9;
			int MasterId = 0;
			bool DroppedSelf = false;
			bool FrameZeroReady = false;
			std::uint32_t ActiveMask = 0;

			std::uint32_t SentCommandCount = 0;
			std::uint64_t NextStepMs = 0;
			bool Waiting = false;
			std::uint64_t StallStartMs = 0;
			std::uint64_t LastStallResendMs = 0;
			std::uint64_t LastLatencyPushMs = 0;
			int StallCount = 0;
			std::uint64_t StallMs = 0;

			int NewMaxAheadFrame1 = 0;
			int NewMaxAheadFrame2 = 0;

			std::array<int, MAX_PEERS> TheirFrame{};
			std::array<unsigned int, MAX_PEERS> TheirSent{};
			std::array<unsigned int, MAX_PEERS> TheirRecv{};
			std::array<SimChannel, MAX_PEERS> Channels;
			std::array<LatencyView::Link, MAX_PEERS> LatencyLinks;

			AdaptiveDelay StallDelay;
			DropCut::Member DropMember;
			DropCut::Arbiter DropArbiter;
			DropCut::OrderLog<EventClass> DropLog;
			SoakPlan Plan;

			std::array<unsigned int, CRC_RING_SIZE> CrcRing{};
			std::array<SyncParts::Digests, CRC_RING_SIZE> PartsRing{};
			std::vector<EventClass> OutList;
			std::vector<EventClass> DoList;

			// Deterministic local simulation state stepped solely by DoList events.
			std::array<std::int32_t, 8> UnitX{};
			std::array<std::int32_t, 8> UnitY{};
			std::array<std::int32_t, MAX_PEERS> Credits{};
			std::array<std::int32_t, MAX_PEERS> PowerOut{};
			std::array<std::int32_t, MAX_PEERS> PowerDrain{};
			std::array<unsigned int, MAP_TIBERIUM_CELLS> Cells{};
			SyncParts::OreDigest OreDigest;
			unsigned int LastCrc = 0;
			int LastCrcFrame = -1;
			std::uint64_t ExecutedCommands = 0;
			bool SyncMismatch = false;
			std::string ErrorDetail;
		};


		void Init_Peer(PeerSimState & peer, int id, LinkProfile const & profile, NetTiming::Result const & initial_timing)
		{
			peer.Id = id;
			peer.Frame = 0;
			peer.DesiredFrameRate = initial_timing.DesiredFrameRate;
			peer.FrameSendRate = initial_timing.FrameSendRate;
			peer.MaxAhead = initial_timing.MaxAhead;
			peer.MaxAheadStart = initial_timing.MaxAhead;
			peer.MaxAheadPeak = initial_timing.MaxAhead;
			peer.MasterId = 0;
			peer.ActiveMask = (1u << profile.PeerCount) - 1u;
			peer.SentCommandCount = profile.InitialCommandCount;
			peer.TheirFrame.fill(-1);
			peer.TheirSent.fill(profile.InitialCommandCount);
			peer.TheirRecv.fill(profile.InitialCommandCount);
			peer.Plan.Configure(profile.BurstPerSendCycle > 0 ? 15 : 45, static_cast<unsigned int>(profile.Seed), id);
			peer.DropMember.Clear();
			peer.DropArbiter.Clear();
			peer.DropLog.Clear();
			peer.StallDelay.Reset();

			for (int i = 0; i < 8; i++) {
				peer.UnitX[i] = 256 * (4 + i * 3);
				peer.UnitY[i] = 256 * (6 + i * 2);
			}
			for (int p = 0; p < MAX_PEERS; p++) {
				peer.Credits[p] = 5000 + p * 250;
				peer.PowerOut[p] = 200;
				peer.PowerDrain[p] = 100;
			}
			for (int c = 0; c < MAP_TIBERIUM_CELLS; c++) {
				peer.Cells[c] = (c % 9 == 0) ? SyncParts::OreDigest::Pack(c % 3, (c % 11) + 1) : 0u;
			}
			peer.OreDigest.Reset();
		}


		SyncParts::Digests Compute_Frame_Digests(PeerSimState & peer)
		{
			peer.OreDigest.Step(peer.Frame, MAP_TIBERIUM_CELLS, [&](int idx) {
				return(peer.Cells[static_cast<std::size_t>(idx)]);
			});

			SyncParts::Digests digests;
			unsigned int units_h = SyncParts::SEED;
			for (int i = 0; i < 8; i++) {
				units_h = SyncParts::Mix(units_h, static_cast<unsigned int>(peer.UnitX[i]));
				units_h = SyncParts::Mix(units_h, static_cast<unsigned int>(peer.UnitY[i]));
			}
			digests.Value[SyncParts::UNITS] = units_h;

			unsigned int credits_h = SyncParts::SEED;
			unsigned int power_h = SyncParts::SEED;
			for (int p = 0; p < MAX_PEERS; p++) {
				credits_h = SyncParts::Mix(credits_h, static_cast<unsigned int>(peer.Credits[p]));
				power_h = SyncParts::Mix(power_h, static_cast<unsigned int>(peer.PowerOut[p]));
				power_h = SyncParts::Mix(power_h, static_cast<unsigned int>(peer.PowerDrain[p]));
			}
			digests.Value[SyncParts::CREDITS] = credits_h;
			digests.Value[SyncParts::POWER] = power_h;
			digests.Value[SyncParts::ORE] = peer.OreDigest.Value();
			return(digests);
		}


		EventClass Make_Drop_Packet(PeerSimState const & peer, std::uint8_t type, int house, std::uint8_t flags,
			unsigned int cut_frame, unsigned int count)
		{
			EventClass ev{};
			std::memset(&ev, 0, sizeof(ev));
			ev.Type = type;
			ev.Frame = ((peer.Frame + peer.MaxAhead + (peer.FrameSendRate - 1)) / peer.FrameSendRate) * peer.FrameSendRate;
			ev.ID = peer.Id;
			ev.Data.DropCutoff.CutFrame = cut_frame;
			ev.Data.DropCutoff.Count = static_cast<unsigned short>(count);
			ev.Data.DropCutoff.Delay = static_cast<std::uint8_t>(peer.MaxAhead);
			ev.Data.DropCutoff.House = DropCut::Pack_House(house, flags);
			return(ev);
		}


		void Send_Drop_Packet(PeerSimState & peer, std::uint8_t type, int house, std::uint8_t flags,
			unsigned int cut_frame, unsigned int count, int target_peer, std::uint64_t now_ms,
			VirtualMesh & mesh, ChannelStats & stats)
		{
			EventClass const ev = Make_Drop_Packet(peer, type, house, flags, cut_frame, count);
			std::vector<std::byte> const bytes = Encode_Standalone_Envelope(ev);
			if (target_peer >= 0) {
				if ((peer.ActiveMask & DropCut::Bit(target_peer)) != 0 && target_peer != peer.Id) {
					peer.Channels[target_peer].Send_App(bytes, true, now_ms, mesh, peer.Id, target_peer, stats);
				}
			} else {
				for (int j = 0; j < MAX_PEERS; j++) {
					if (j != peer.Id && (peer.ActiveMask & DropCut::Bit(j)) != 0) {
						peer.Channels[j].Send_App(bytes, true, now_ms, mesh, peer.Id, j, stats);
					}
				}
			}
		}


		unsigned int Peer_Frame_Held(PeerSimState const & peer, int house)
		{
			unsigned int f = static_cast<unsigned int>(peer.Frame);
			for (EventClass const & ev : peer.DoList) {
				if (ev.ID == house && ev.Type != EventClass::FRAMEINFO && !ev.IsExecuted && ev.Frame > 0) {
					f = std::max(f, static_cast<unsigned int>(ev.Frame));
				}
			}
			return(f);
		}


		void Send_Drop_Report(PeerSimState & peer, DropCut::Member::Hold const & hold, std::uint64_t now_ms,
			VirtualMesh & mesh, ChannelStats & stats)
		{
			if (peer.MasterId == peer.Id || (peer.ActiveMask & DropCut::Bit(peer.MasterId)) == 0) {
				return;
			}
			std::uint8_t flags = 0;
			if (peer.DropMember.Is_Alive(hold.Suspect, static_cast<long long>(now_ms), static_cast<long long>(DROP_ALIVE_WINDOW_MS))) {
				flags |= DropCut::FLAG_HEARD;
			}
			if (hold.Quit) {
				flags |= DropCut::FLAG_QUIT;
			}
			Send_Drop_Packet(peer, EventClass::DROP_REPORT, hold.Suspect, flags,
				Peer_Frame_Held(peer, hold.Suspect), peer.TheirRecv[hold.Suspect],
				peer.MasterId, now_ms, mesh, stats);
		}


		void Apply_Drop_Decision(PeerSimState & peer, int victim, unsigned int cut_frame, unsigned int count,
			bool pass_on, std::uint64_t now_ms, VirtualMesh & mesh, ChannelStats & stats)
		{
			if (victim == peer.Id) {
				peer.DroppedSelf = true;
				return;
			}
			if (peer.DropMember.Find_Cut(victim) != nullptr) {
				return;
			}
			if (pass_on && (peer.ActiveMask & DropCut::Bit(victim)) != 0) {
				Send_Drop_Packet(peer, EventClass::DROP_CUTOFF, victim, DropCut::FLAG_FORWARDED,
					cut_frame, count, victim, now_ms, mesh, stats);
			}
			unsigned int const held = std::min(peer.TheirRecv[victim], count);
			peer.DropMember.Begin_Cut(victim, cut_frame, count, held, static_cast<long long>(now_ms));
			peer.DropMember.Close_Hold(victim);
			peer.ActiveMask &= ~DropCut::Bit(victim);

			DropCut::Cut const * cut = peer.DropMember.Find_Cut(victim);
			if (cut != nullptr && !peer.DropMember.Cut_Complete(*cut)) {
				for (int j = 0; j < MAX_PEERS; j++) {
					if (j != peer.Id && (peer.ActiveMask & DropCut::Bit(j)) != 0) {
						Send_Drop_Packet(peer, EventClass::DROP_NEED, victim, 0, 0, cut->Held, j, now_ms, mesh, stats);
					}
				}
			}
		}


		void Handle_Drop_Packet(PeerSimState & peer, int sender, NetPacket::DecodeResult const & decoded,
			std::uint64_t now_ms, VirtualMesh & mesh, ChannelStats & stats)
		{
			EventClass const & ev = decoded.Envelope;
			std::uint8_t const flags = static_cast<std::uint8_t>(ev.Data.DropCutoff.House & ~DropCut::HOUSE_MASK);
			int const house = DropCut::House_Of(ev.Data.DropCutoff.House);

			if (ev.Type == EventClass::DROP_QUERY) {
				if (house < 0 || house >= MAX_PEERS || house == peer.Id || peer.DropMember.Find_Cut(house) != nullptr) {
					return;
				}
				if (sender == peer.MasterId) {
					peer.DropMember.Open_Hold(house, static_cast<long long>(now_ms), static_cast<unsigned int>(peer.Frame), false);
				}
				DropCut::Member::Hold hold;
				hold.Suspect = house;
				if (DropCut::Member::Hold const * held = peer.DropMember.Find_Hold(house)) {
					hold = *held;
				}
				Send_Drop_Report(peer, hold, now_ms, mesh, stats);
				return;
			}

			if (ev.Type == EventClass::DROP_REPORT) {
				if (peer.MasterId != peer.Id || house < 0 || house >= MAX_PEERS || house == peer.Id) {
					return;
				}
				if (DropCut::Cut const * cut = peer.DropMember.Find_Cut(house)) {
					Send_Drop_Packet(peer, EventClass::DROP_CUTOFF, house, 0, cut->CutFrame, cut->Count, sender, now_ms, mesh, stats);
					return;
				}
				bool const heard = (flags & DropCut::FLAG_HEARD) != 0;
				bool const quit = (flags & DropCut::FLAG_QUIT) != 0;
				if (!peer.DropArbiter.Is_Open(house)) {
					if (peer.DropArbiter.Open(house, static_cast<long long>(now_ms))) {
						peer.DropMember.Open_Hold(house, static_cast<long long>(now_ms), static_cast<unsigned int>(peer.Frame), quit);
						for (int j = 0; j < MAX_PEERS; j++) {
							if (j != peer.Id && j != house && (peer.ActiveMask & DropCut::Bit(j)) != 0) {
								Send_Drop_Packet(peer, EventClass::DROP_QUERY, house, 0, 0, 0, j, now_ms, mesh, stats);
							}
						}
						bool const self_heard = peer.DropMember.Is_Alive(house, static_cast<long long>(now_ms), static_cast<long long>(DROP_ALIVE_WINDOW_MS));
						peer.DropArbiter.Note(house, peer.Id, self_heard, quit, Peer_Frame_Held(peer, house), peer.TheirRecv[house]);
					}
				}
				unsigned int const widened = DropCut::Widen_Near(peer.TheirRecv[house], ev.Data.DropCutoff.Count);
				peer.DropArbiter.Note(house, sender, heard, quit, ev.Data.DropCutoff.CutFrame, widened);
				return;
			}

			if (ev.Type == EventClass::DROP_CUTOFF) {
				bool const reprieve = (flags & DropCut::FLAG_REPRIEVE) != 0;
				bool const forwarded = !reprieve && (flags & DropCut::FLAG_FORWARDED) != 0;
				if (house < 0 || house >= MAX_PEERS || house == sender) {
					return;
				}
				if (sender == peer.MasterId) {
					peer.DropMember.Master_Answered(peer.MasterId);
				}
				if (reprieve) {
					if (sender == peer.MasterId && house != peer.Id) {
						peer.DropMember.Close_Hold(house);
					}
					return;
				}
				if (sender != peer.MasterId && !(forwarded && house == peer.Id)) {
					return;
				}
				if (sender != peer.MasterId
					&& peer.DropMember.Is_Alive(peer.MasterId, static_cast<long long>(now_ms), static_cast<long long>(DROP_ALIVE_WINDOW_MS))) {
					return;
				}
				unsigned int const count = DropCut::Widen_Near(peer.TheirRecv[house], ev.Data.DropCutoff.Count);
				Apply_Drop_Decision(peer, house, ev.Data.DropCutoff.CutFrame, count, sender == peer.MasterId, now_ms, mesh, stats);
				return;
			}

			if (ev.Type == EventClass::DROP_NEED) {
				if (house < 0 || house >= MAX_PEERS || house == peer.Id || house == sender) {
					return;
				}
				unsigned int limit = peer.TheirRecv[house];
				if (DropCut::Cut const * cut = peer.DropMember.Find_Cut(house)) {
					limit = std::min(limit, cut->Count);
				}
				unsigned int sent = 0;
				unsigned int const start = DropCut::Widen_Near(limit, ev.Data.DropCutoff.Count) + 1;
				for (unsigned int ordinal = start; ordinal <= limit && sent < DropCut::RELAY_BATCH; ordinal++, sent++) {
					EventClass const * logged = peer.DropLog.Get(house, ordinal);
					if (logged == nullptr) {
						break;
					}
					EventClass const head = Make_Drop_Packet(peer, EventClass::DROP_RELAY, house, 0,
						static_cast<unsigned int>(logged->Frame), ordinal);
					std::vector<std::byte> const relay_bytes = Encode_Drop_Relay_Packet(head, *logged);
					peer.Channels[sender].Send_App(relay_bytes, true, now_ms, mesh, peer.Id, sender, stats);
				}
				return;
			}

			if (ev.Type == EventClass::DROP_RELAY && decoded.Events.size() == 2) {
				EventClass const & command = decoded.Events[1].Event;
				DropCut::Cut const * cut = peer.DropMember.Find_Cut(house);
				unsigned int const ordinal = DropCut::Widen_Near(cut != nullptr ? cut->Held + 1 : 0, ev.Data.DropCutoff.Count);
				DropCut::RelayResult const res = DropCut::Check_Relay(cut, sender, ordinal,
					static_cast<unsigned int>(command.Frame), NetPacket::Is_Relayable(command.Type));
				if (res != DropCut::RelayResult::ACCEPT || house == peer.Id) {
					return;
				}
				EventClass queued = command;
				queued.ID = house;
				queued.IsExecuted = false;
				peer.DoList.push_back(queued);
				peer.DropLog.Add(house, ordinal, queued);
				peer.DropMember.Note_Relayed(house);
			}
		}


		void Deliver_Peer_Incoming(PeerSimState & peer, std::uint64_t now_ms, VirtualMesh & mesh, ChannelStats & stats)
		{
			std::vector<InFlightDatagram> dgrams = mesh.Take_Due(peer.Id, now_ms);
			for (InFlightDatagram const & dgram : dgrams) {
				if (dgram.FromPeer < 0 || dgram.FromPeer >= MAX_PEERS) {
					continue;
				}
				std::vector<std::vector<std::byte>> app_packets;
				peer.Channels[dgram.FromPeer].Receive_Datagram(dgram.Bytes, now_ms, mesh, peer.Id, dgram.FromPeer, app_packets, stats);

				for (std::vector<std::byte> const & app : app_packets) {
					NetPacket::DecodeResult decoded = NetPacket::Decode_Event_Packet(app, NetPacket::Encoding::COMPRESSED, dgram.FromPeer);
					if (!decoded.Succeeded() || !decoded.HasEnvelope) {
						stats.AdmissionErrors++;
						continue;
					}
					EventClass const & env = decoded.Envelope;
					auto reported = NetPacket::Compute_Reported_Frame(env.Frame, env.Data.FrameInfo.Delay, peer.Frame, 2000u);
					if (!reported) {
						stats.AdmissionErrors++;
						continue;
					}

					peer.DropMember.Note_Heard(dgram.FromPeer, static_cast<long long>(now_ms));

					int const rep_frame = static_cast<int>(*reported);
					if (peer.TheirFrame[dgram.FromPeer] < rep_frame) {
						peer.TheirFrame[dgram.FromPeer] = rep_frame;
					}

					if (env.Type == EventClass::DROP_CUTOFF || env.Type == EventClass::DROP_REPORT
						|| env.Type == EventClass::DROP_QUERY || env.Type == EventClass::DROP_NEED
						|| env.Type == EventClass::DROP_RELAY) {
						Handle_Drop_Packet(peer, dgram.FromPeer, decoded, now_ms, mesh, stats);
						continue;
					}

					unsigned int const widened = CommandCount::Widen(peer.TheirSent[dgram.FromPeer], env.Data.FrameInfo.CommandCount);
					if (widened > peer.TheirSent[dgram.FromPeer]) {
						peer.TheirSent[dgram.FromPeer] = widened;
					}

					if (env.Type != EventClass::FRAMESYNC) {
						unsigned int ordinal = peer.TheirRecv[dgram.FromPeer];
						for (NetPacket::DecodedEvent const & item : decoded.Events) {
							EventClass queued = item.Event;
							queued.IsExecuted = false;
							if (queued.Type != EventClass::FRAMEINFO) {
								ordinal++;
								peer.DropLog.Add(dgram.FromPeer, ordinal, queued);
							}
							peer.DoList.push_back(queued);
						}
						peer.TheirRecv[dgram.FromPeer] = ordinal;
					}
				}
			}
		}


		bool Can_Peer_Advance(PeerSimState const & peer)
		{
			if (peer.DropMember.Any_Pending()) {
				return(false);
			}
			int oldest_remote = peer.Frame + 10000;
			int remotes = 0;
			for (int j = 0; j < MAX_PEERS; j++) {
				if (j == peer.Id || (peer.ActiveMask & DropCut::Bit(j)) == 0) {
					continue;
				}
				remotes++;
				if (peer.TheirRecv[j] < peer.TheirSent[j]) {
					return(false);
				}
				oldest_remote = std::min(oldest_remote, peer.TheirFrame[j]);
			}
			if (remotes == 0) {
				return(true);
			}
			return(peer.Frame < oldest_remote + peer.MaxAhead);
		}


		void Execute_Peer_Frame(PeerSimState & peer)
		{
			for (EventClass & ev : peer.DoList) {
				if (ev.Type != EventClass::FRAMEINFO && ev.Frame > peer.NewMaxAheadFrame1 && ev.Frame < peer.NewMaxAheadFrame2) {
					ev.Frame = peer.NewMaxAheadFrame2;
				}
			}

			int const ring_idx = peer.Frame & (CRC_RING_SIZE - 1);
			for (EventClass const & ev : peer.DoList) {
				if (ev.Type != EventClass::FRAMEINFO || ev.Frame != peer.Frame || ev.IsExecuted) {
					continue;
				}
				if (ev.Data.FrameInfo.Delay >= CRC_RING_SIZE || ev.Frame < ev.Data.FrameInfo.Delay) {
					continue;
				}
				if ((peer.ActiveMask & DropCut::Bit(ev.ID)) == 0) {
					continue;
				}
				int const check_idx = (ev.Frame - ev.Data.FrameInfo.Delay) & (CRC_RING_SIZE - 1);
				if (peer.CrcRing[check_idx] != ev.Data.FrameInfo.CRC) {
					peer.SyncMismatch = true;
					char parts_buf[64] = {};
					unsigned int const diff_mask = SyncParts::Differing(peer.PartsRing[check_idx].Hint(), ev.Data.FrameInfo.Parts);
					SyncParts::Describe(diff_mask, parts_buf, sizeof(parts_buf));
					peer.ErrorDetail = "CRC mismatch from peer " + std::to_string(ev.ID)
						+ " at frame " + std::to_string(ev.Frame - ev.Data.FrameInfo.Delay)
						+ " (" + std::string(parts_buf[0] != '\0' ? parts_buf : "exact") + ")";
				}
			}

			for (int h = 0; h < MAX_PEERS; h++) {
				for (EventClass & ev : peer.DoList) {
					if (ev.ID != h || ev.IsExecuted || peer.Frame < ev.Frame) {
						continue;
					}
					if (ev.Type != EventClass::FRAMEINFO) {
						if (peer.Frame > ev.Frame) {
							peer.SyncMismatch = true;
							peer.ErrorDetail = "Packet executed late for peer " + std::to_string(h)
								+ " (event frame " + std::to_string(ev.Frame)
								+ " vs local frame " + std::to_string(peer.Frame) + ")";
						}
						if (ev.Type == EventClass::MEGAMISSION) {
							int const unit = static_cast<int>(ev.Data.MegaMission.Whom.Value() & 0x00FFFFFFu) % 8;
							int const dest_val = static_cast<int>(ev.Data.MegaMission.Destination.Value() & 0x00FFFFFFu);
							int const dx = (dest_val % 17) - 8;
							int const dy = ((dest_val / 17) % 17) - 8;
							peer.UnitX[unit] += dx;
							peer.UnitY[unit] += dy;
							peer.Credits[h % MAX_PEERS] += 15;
							int const cell = static_cast<int>(ev.Data.MegaMission.Target.Value() & 0x00FFFFFFu) % MAP_TIBERIUM_CELLS;
							peer.Cells[cell] = SyncParts::OreDigest::Pack((cell + peer.Frame) % 3, (peer.Frame % 12) + 1);
							peer.ExecutedCommands++;
						} else if (ev.Type == EventClass::SCATTER || ev.Type == EventClass::IDLE) {
							int const unit = static_cast<int>(ev.Data.Target.Whom.Value() & 0x00FFFFFFu) % 8;
							peer.UnitX[unit] += (ev.Type == EventClass::SCATTER) ? 3 : -1;
							peer.PowerDrain[h % MAX_PEERS] += 1;
							peer.ExecutedCommands++;
						} else if (ev.Type == EventClass::TIMING) {
							if (NetSemantic::Timing_Authority_Is_Valid(ev.ID, peer.MasterId)
								&& NetSemantic::Timing_Values_Are_Valid(ev.Data.Timing.DesiredFrameRate,
									ev.Data.Timing.MaxAhead, ev.Data.Timing.FrameSendRate)) {
								int const new_ahead = static_cast<int>(ev.Data.Timing.MaxAhead);
								int const new_rate = static_cast<int>(ev.Data.Timing.FrameSendRate);
								if (new_ahead > peer.MaxAhead || new_rate > peer.FrameSendRate) {
									peer.NewMaxAheadFrame1 = peer.Frame;
									peer.NewMaxAheadFrame2 = new_rate * ((new_rate + new_ahead + peer.Frame - 1) / new_rate);
								} else {
									peer.NewMaxAheadFrame1 = 0;
									peer.NewMaxAheadFrame2 = 0;
								}
								peer.DesiredFrameRate = static_cast<int>(ev.Data.Timing.DesiredFrameRate);
								peer.MaxAhead = new_ahead;
								peer.MaxAheadPeak = std::max(peer.MaxAheadPeak, new_ahead);
								peer.FrameSendRate = new_rate;
							}
							peer.ExecutedCommands++;
						}
					}
					ev.IsExecuted = true;
				}
			}

			std::erase_if(peer.DoList, [](EventClass const & ev) {
				return(ev.IsExecuted);
			});

			SyncParts::Digests const digests = Compute_Frame_Digests(peer);
			peer.PartsRing[ring_idx] = digests;
			peer.CrcRing[ring_idx] = digests.Combined();
			peer.LastCrc = peer.CrcRing[ring_idx];
			peer.LastCrcFrame = peer.Frame;
		}


		void Peer_Send_Period(PeerSimState & peer, LinkProfile const & profile, std::uint64_t now_ms,
			VirtualMesh & mesh, ChannelStats & stats)
		{
			if (peer.Frame % peer.FrameSendRate != 0) {
				return;
			}

			if (peer.Id == peer.MasterId && peer.Frame > 0 && (peer.Frame & 0x7F) == 0) {
				int worst_rtt_ms = 0;
				for (int j = 0; j < MAX_PEERS; j++) {
					if (j != peer.Id && (peer.ActiveMask & DropCut::Bit(j)) != 0) {
						worst_rtt_ms = std::max(worst_rtt_ms, peer.Channels[j].Recent_Rtt_Ms(profile.BaseOneWayMs * 2));
					}
				}
				NetTiming::Input tin;
				tin.HighestTicks = 1000 / std::max(1, profile.TargetFps);
				tin.SpecifiedFrameRate = profile.TargetFps;
				tin.ResponseTime = static_cast<unsigned int>((worst_rtt_ms * NetTiming::NET_TICKS_PER_SECOND + 500) / 1000);
				tin.LatencyFudge = profile.LatencyFudge;
				tin.IsInternet = profile.IsInternet;
				tin.CurrentSendRate = profile.FrameSendRate;
				tin.IsFogOfWar = false;
				NetTiming::Result tres = NetTiming::Compute(tin);
				tres.MaxAhead = NetTiming::Apply_Floor(tres.MaxAhead, peer.StallDelay.Floor(static_cast<long long>(now_ms)), tres.FrameSendRate);

				if (tres.MaxAhead != peer.MaxAhead || tres.DesiredFrameRate != peer.DesiredFrameRate || tres.FrameSendRate != peer.FrameSendRate) {
					EventClass tev{};
					std::memset(&tev, 0, sizeof(tev));
					tev.Type = EventClass::TIMING;
					tev.ID = peer.Id;
					tev.Data.Timing.DesiredFrameRate = static_cast<unsigned short>(tres.DesiredFrameRate);
					tev.Data.Timing.MaxAhead = static_cast<unsigned short>(tres.MaxAhead);
					tev.Data.Timing.FrameSendRate = static_cast<unsigned char>(tres.FrameSendRate);
					peer.OutList.push_back(tev);
				}
			}

			if (peer.Plan.Due(peer.Frame)) {
				int const order = peer.Plan.Pick_Order();
				EventClass ev{};
				std::memset(&ev, 0, sizeof(ev));
				ev.ID = peer.Id;
				if (order == 0) {
					ev.Type = EventClass::MEGAMISSION;
					ev.Data.MegaMission.Whom.Decode((static_cast<int>(RTTI_UNIT) << 24) | static_cast<int>(peer.Plan.Next() & 0x7FFFu));
					ev.Data.MegaMission.Mission = MISSION_MOVE;
					ev.Data.MegaMission.Target.Decode((static_cast<int>(RTTI_CELL) << 24) | static_cast<int>(peer.Plan.Next() & 0x7FFFu));
					ev.Data.MegaMission.Destination.Decode((static_cast<int>(RTTI_CELL) << 24) | static_cast<int>(peer.Plan.Next() & 0x7FFFu));
				} else {
					ev.Type = (order == 1) ? EventClass::SCATTER : EventClass::IDLE;
					ev.Data.Target.Whom.Decode((static_cast<int>(RTTI_UNIT) << 24) | static_cast<int>(peer.Plan.Next() & 0x7FFFu));
				}
				peer.OutList.push_back(ev);
			}

			if (profile.BurstPerSendCycle > 0 && peer.Frame >= 10 && peer.Frame <= 240) {
				for (int b = 0; b < profile.BurstPerSendCycle; b++) {
					EventClass ev{};
					std::memset(&ev, 0, sizeof(ev));
					ev.Type = EventClass::MEGAMISSION;
					ev.ID = peer.Id;
					ev.Data.MegaMission.Whom.Decode((static_cast<int>(RTTI_UNIT) << 24) | ((peer.Frame * 13 + b + peer.Id) & 0xFF));
					ev.Data.MegaMission.Mission = MISSION_MOVE;
					ev.Data.MegaMission.Target.Decode((static_cast<int>(RTTI_CELL) << 24) | ((peer.Frame * 29 + b) & 0xFF));
					ev.Data.MegaMission.Destination.Decode((static_cast<int>(RTTI_CELL) << 24) | ((peer.Frame * 43 + b) & 0xFF));
					peer.OutList.push_back(ev);
				}
			}

			int const target_frame = ((peer.Frame + peer.MaxAhead + (peer.FrameSendRate - 1)) / peer.FrameSendRate) * peer.FrameSendRate;
			std::size_t idx = 0;
			do {
				std::vector<EventClass> batch;
				std::size_t batch_bytes = ENVELOPE_SIZE;
				while (idx < peer.OutList.size()) {
					EventClass ev = peer.OutList[idx];
					ev.Frame = target_frame;
					ev.ID = peer.Id;
					ev.IsExecuted = false;
					std::size_t const extra = (ev.Type == EventClass::MEGAMISSION ? 2 : 1) + EventClass::EventLength[ev.Type];
					// Cap each reliable packet comfortably below max datagram size so 4-part bundles always fit.
					if (!batch.empty() && (batch_bytes + extra > 120 || batch.size() >= 3)) {
						break;
					}
					batch_bytes += extra;
					batch.push_back(ev);
					peer.DoList.push_back(ev);
					peer.SentCommandCount++;
					peer.DropLog.Add(peer.Id, peer.SentCommandCount, ev);
					idx++;
				}

				int const ring_idx = peer.Frame & (CRC_RING_SIZE - 1);
				EventClass env{};
				std::memset(&env, 0, sizeof(env));
				env.Type = EventClass::FRAMEINFO;
				env.Frame = target_frame;
				env.ID = peer.Id;
				env.Data.FrameInfo.CRC = peer.CrcRing[ring_idx];
				env.Data.FrameInfo.Parts = peer.PartsRing[ring_idx].Hint();
				env.Data.FrameInfo.CommandCount = static_cast<unsigned short>(peer.SentCommandCount);
				env.Data.FrameInfo.Delay = static_cast<std::uint8_t>(peer.MaxAhead);

				std::vector<std::byte> const wire = Encode_Compressed_Frame_Packet(env, batch);
				bool const ack_req = !batch.empty();
				for (int j = 0; j < MAX_PEERS; j++) {
					if (j != peer.Id && (peer.ActiveMask & DropCut::Bit(j)) != 0) {
						peer.Channels[j].Send_App(wire, ack_req, now_ms, mesh, peer.Id, j, stats);
					}
				}
			} while (idx < peer.OutList.size());

			peer.OutList.clear();
		}


		void Peer_Send_FrameSync(PeerSimState & peer, std::uint64_t now_ms, VirtualMesh & mesh, ChannelStats & stats)
		{
			int const target_frame = ((peer.Frame + peer.MaxAhead + (peer.FrameSendRate - 1)) / peer.FrameSendRate) * peer.FrameSendRate;
			EventClass fs{};
			std::memset(&fs, 0, sizeof(fs));
			fs.Type = EventClass::FRAMESYNC;
			fs.Frame = target_frame;
			fs.ID = peer.Id;
			fs.Data.FrameInfo.CRC = 0xCAFEBABEu;
			fs.Data.FrameInfo.CommandCount = static_cast<unsigned short>(peer.SentCommandCount);
			fs.Data.FrameInfo.Delay = static_cast<std::uint8_t>(peer.MaxAhead);
			std::vector<std::byte> const wire = Encode_Standalone_Envelope(fs);
			for (int j = 0; j < MAX_PEERS; j++) {
				if (j != peer.Id && (peer.ActiveMask & DropCut::Bit(j)) != 0) {
					peer.Channels[j].Send_App(wire, false, now_ms, mesh, peer.Id, j, stats);
				}
			}
		}


		void Service_Peer_Drop(PeerSimState & peer, LinkProfile const & profile, std::uint64_t now_ms,
			VirtualMesh & mesh, ChannelStats & stats)
		{
			if (profile.CutAtMs == 0 || now_ms < profile.CutAtMs + DROP_ALIVE_WINDOW_MS) {
				return;
			}
			for (int j = 0; j < profile.PeerCount; j++) {
				if (j == peer.Id || (peer.ActiveMask & DropCut::Bit(j)) == 0) {
					continue;
				}
				if (!peer.DropMember.Is_Alive(j, static_cast<long long>(now_ms), static_cast<long long>(DROP_ALIVE_WINDOW_MS))
					&& peer.DropMember.Find_Hold(j) == nullptr
					&& peer.DropMember.Find_Cut(j) == nullptr) {
					if (peer.Id == peer.MasterId) {
						if (peer.DropArbiter.Open(j, static_cast<long long>(now_ms))) {
							peer.DropMember.Open_Hold(j, static_cast<long long>(now_ms), static_cast<unsigned int>(peer.Frame), false);
							for (int k = 0; k < MAX_PEERS; k++) {
								if (k != peer.Id && k != j && (peer.ActiveMask & DropCut::Bit(k)) != 0) {
									Send_Drop_Packet(peer, EventClass::DROP_QUERY, j, 0, 0, 0, k, now_ms, mesh, stats);
								}
							}
							peer.DropArbiter.Note(j, peer.Id, false, false, Peer_Frame_Held(peer, j), peer.TheirRecv[j]);
						}
					} else if (peer.DropMember.Open_Hold(j, static_cast<long long>(now_ms), static_cast<unsigned int>(peer.Frame), false)) {
						DropCut::Member::Hold const * hold = peer.DropMember.Find_Hold(j);
						if (hold != nullptr) {
							Send_Drop_Report(peer, *hold, now_ms, mesh, stats);
						}
					}
				}
			}

			if (peer.Id == peer.MasterId) {
				for (int suspect : peer.DropArbiter.Open_Suspects()) {
					std::optional<DropCut::Verdict> const verdict = peer.DropArbiter.Decide(
						suspect, peer.ActiveMask, 0u, peer.MasterId, static_cast<long long>(now_ms));
					if (verdict) {
						if (verdict->Spared >= 0) {
							Send_Drop_Packet(peer, EventClass::DROP_CUTOFF, verdict->Spared, DropCut::FLAG_REPRIEVE, 0, 0, -1, now_ms, mesh, stats);
							peer.DropMember.Close_Hold(verdict->Spared);
						}
						if (verdict->Victim >= 0) {
							Send_Drop_Packet(peer, EventClass::DROP_CUTOFF, verdict->Victim, 0, verdict->CutFrame, verdict->Count, -1, now_ms, mesh, stats);
							Apply_Drop_Decision(peer, verdict->Victim, verdict->CutFrame, verdict->Count, false, now_ms, mesh, stats);
						}
					}
				}
			}
		}

	}	// namespace


	LinkProfile Default_Profile(ProfileId id)
	{
		LinkProfile p;
		p.Id = id;
		switch (id) {
			case ProfileId::CLEAN_LAN:
				p.Name = "CLEAN_LAN";
				p.TargetSummary = "4P 10ms 0%L";
				p.PeerCount = 4;
				p.DurationMs = 10000;
				p.TargetFps = 60;
				p.IsInternet = false;
				p.FrameSendRate = 3;
				p.BaseOneWayMs = 5;
				p.JitterMs = 2;
				p.Seed = 0x1100110011001101ULL;
				break;

			case ProfileId::METRO_JITTER:
				p.Name = "METRO_JITTER";
				p.TargetSummary = "4P 60ms +-20 1%L";
				p.PeerCount = 4;
				p.DurationMs = 12000;
				p.TargetFps = 60;
				p.IsInternet = false;
				p.FrameSendRate = 3;
				p.BaseOneWayMs = 30;
				p.JitterMs = 20;
				p.LossPermille = 10;
				p.ReorderPermille = 10;
				p.ReorderExtraMs = 35;
				p.Seed = 0x2200220022002202ULL;
				break;

			case ProfileId::LOSSY_WAN:
				p.Name = "LOSSY_WAN";
				p.TargetSummary = "4P 140ms +-40 8%L";
				p.PeerCount = 4;
				p.DurationMs = 15000;
				p.TargetFps = 30;
				p.IsInternet = true;
				p.FrameSendRate = 5;
				p.BaseOneWayMs = 70;
				p.JitterMs = 40;
				p.LossPermille = 80;
				p.ReorderPermille = 50;
				p.ReorderExtraMs = 60;
				p.Seed = 0x3300330033003303ULL;
				break;

			case ProfileId::PING_SPIKE:
				p.Name = "PING_SPIKE";
				p.TargetSummary = "3P 50->350->50ms";
				p.PeerCount = 3;
				p.DurationMs = 62000;
				p.TargetFps = 60;
				p.IsInternet = false;
				p.FrameSendRate = 3;
				p.BaseOneWayMs = 25;
				p.JitterMs = 5;
				p.SpikeStartMs = 4000;
				p.SpikeEndMs = 5200;
				p.SpikeOneWayMs = 360;
				p.Seed = 0x4400440044004404ULL;
				break;

			case ProfileId::BLACKOUT_AND_CUT:
				p.Name = "BLACKOUT_AND_CUT";
				p.TargetSummary = "3P 800ms + cut0-1";
				p.PeerCount = 3;
				p.DurationMs = 14000;
				p.TargetFps = 60;
				p.IsInternet = false;
				p.FrameSendRate = 3;
				p.BaseOneWayMs = 15;
				p.JitterMs = 5;
				p.BlackoutStartMs = 1800;
				p.BlackoutEndMs = 2600;
				p.CutPeerA = 0;
				p.CutPeerB = 1;
				p.CutAtMs = 4500;
				p.Seed = 0x5500550055005505ULL;
				break;

			case ProfileId::CMD_WRAP_BURST:
				p.Name = "CMD_WRAP_BURST";
				p.TargetSummary = "3P wrap+4part 4%L";
				p.PeerCount = 3;
				p.DurationMs = 10000;
				p.TargetFps = 60;
				p.IsInternet = false;
				p.FrameSendRate = 3;
				p.BaseOneWayMs = 35;
				p.JitterMs = 10;
				p.LossPermille = 40;
				p.ReorderPermille = 20;
				p.ReorderExtraMs = 30;
				p.InitialCommandCount = 65500u;
				p.BurstPerSendCycle = 6;
				p.Seed = 0x6600660066006606ULL;
				break;

			default:
				break;
		}
		return(p);
	}


	char const * Profile_Name(ProfileId id)
	{
		return(Default_Profile(id).Name);
	}


	ScenarioMetrics Run_Scenario(LinkProfile const & profile)
	{
		ScenarioMetrics metrics;
		metrics.Id = profile.Id;
		metrics.Name = profile.Name != nullptr ? profile.Name : "";
		metrics.TargetSummary = profile.TargetSummary != nullptr ? profile.TargetSummary : "";
		metrics.SimDurationMs = profile.DurationMs;
		metrics.PeersTotal = std::clamp(profile.PeerCount, 2, MAX_PEERS);

		LinkProfile cfg = profile;
		cfg.PeerCount = metrics.PeersTotal;

		NetTiming::Input init_in;
		init_in.HighestTicks = 1000 / std::max(1, cfg.TargetFps);
		init_in.SpecifiedFrameRate = cfg.TargetFps;
		init_in.ResponseTime = static_cast<unsigned int>((cfg.BaseOneWayMs * 2 * NetTiming::NET_TICKS_PER_SECOND + 500) / 1000);
		init_in.LatencyFudge = cfg.LatencyFudge;
		init_in.IsInternet = cfg.IsInternet;
		init_in.CurrentSendRate = cfg.FrameSendRate;
		init_in.IsFogOfWar = false;
		NetTiming::Result const init_timing = NetTiming::Compute(init_in);

		metrics.MaxAheadStart = init_timing.MaxAhead;
		metrics.MaxAheadPeak = init_timing.MaxAhead;
		metrics.MaxAheadEnd = init_timing.MaxAhead;
		metrics.FrameSendRate = init_timing.FrameSendRate;

		VirtualMesh mesh(cfg);
		ChannelStats stats;
		std::vector<PeerSimState> peers(static_cast<std::size_t>(cfg.PeerCount));
		for (int i = 0; i < cfg.PeerCount; i++) {
			Init_Peer(peers[static_cast<std::size_t>(i)], i, cfg, init_timing);
			Peer_Send_FrameSync(peers[static_cast<std::size_t>(i)], 0, mesh, stats);
		}

		for (std::uint64_t sim_ms = 1; sim_ms <= cfg.DurationMs; sim_ms++) {
			for (int i = 0; i < cfg.PeerCount; i++) {
				PeerSimState & peer = peers[static_cast<std::size_t>(i)];
				if (peer.DroppedSelf) {
					continue;
				}
				Deliver_Peer_Incoming(peer, sim_ms, mesh, stats);
			}

			for (int i = 0; i < cfg.PeerCount; i++) {
				PeerSimState & peer = peers[static_cast<std::size_t>(i)];
				if (peer.DroppedSelf) {
					continue;
				}

				int avg_rtt_ms = cfg.BaseOneWayMs * 2;
				int remote_cnt = 0;
				int sum_rtt = 0;
				for (int j = 0; j < cfg.PeerCount; j++) {
					if (j != peer.Id && (peer.ActiveMask & DropCut::Bit(j)) != 0) {
						sum_rtt += peer.Channels[j].Recent_Rtt_Ms(cfg.BaseOneWayMs * 2);
						remote_cnt++;
					}
				}
				if (remote_cnt > 0) {
					avg_rtt_ms = sum_rtt / remote_cnt;
				}
				unsigned int const rtt_ticks = static_cast<unsigned int>((avg_rtt_ms * NetTiming::NET_TICKS_PER_SECOND + 500) / 1000);
				unsigned int const retry_ticks = NetTiming::Retry_Delta(rtt_ticks);

				for (int j = 0; j < cfg.PeerCount; j++) {
					if (j != peer.Id && (peer.ActiveMask & DropCut::Bit(j)) != 0) {
						peer.Channels[j].Service_Retries(sim_ms, retry_ticks, mesh, peer.Id, j, stats);
					}
				}

				if (sim_ms - peer.LastLatencyPushMs >= 1000ULL) {
					peer.LastLatencyPushMs = sim_ms;
					for (int j = 0; j < cfg.PeerCount; j++) {
						if (j != peer.Id && (peer.ActiveMask & DropCut::Bit(j)) != 0) {
							LatencyView::Reading rd;
							rd.HasSample = true;
							rd.Ms = peer.Channels[j].Recent_Rtt_Ms(cfg.BaseOneWayMs * 2);
							rd.Resends = peer.Channels[j].Resend_Count();
							rd.PercentLost = peer.Channels[j].Loss_Percent();
							peer.LatencyLinks[j].Push(rd);
						}
					}
				}

				Service_Peer_Drop(peer, cfg, sim_ms, mesh, stats);
				if (peer.DroppedSelf) {
					continue;
				}

				if (!peer.FrameZeroReady) {
					bool all_heard = true;
					for (int j = 0; j < cfg.PeerCount; j++) {
						if (j != peer.Id && (peer.ActiveMask & DropCut::Bit(j)) != 0 && peer.TheirFrame[j] < 0) {
							all_heard = false;
							break;
						}
					}
					if (!all_heard) {
						if (sim_ms - peer.LastStallResendMs >= 200ULL) {
							peer.LastStallResendMs = sim_ms;
							Peer_Send_FrameSync(peer, sim_ms, mesh, stats);
						}
						continue;
					}
					peer.FrameZeroReady = true;
					peer.NextStepMs = sim_ms;
				}

				if (sim_ms < peer.NextStepMs) {
					continue;
				}

				if (!Can_Peer_Advance(peer)) {
					if (!peer.Waiting) {
						peer.Waiting = true;
						peer.StallStartMs = sim_ms;
						peer.LastStallResendMs = sim_ms;
						peer.StallCount++;
					}
					unsigned int const stall_ticks = NetTiming::Stall_Resend_Delta(rtt_ticks);
					std::uint64_t const stall_resend_ms = std::max<std::uint64_t>(
						100ULL, (static_cast<std::uint64_t>(stall_ticks) * 1000ULL) / NetTiming::NET_TICKS_PER_SECOND);
					if (sim_ms - peer.LastStallResendMs >= stall_resend_ms) {
						peer.LastStallResendMs = sim_ms;
						Peer_Send_FrameSync(peer, sim_ms, mesh, stats);
						if (peer.MasterId != peer.Id) {
							for (DropCut::Member::Hold const & hold : peer.DropMember.All_Holds()) {
								if (hold.Suspect != peer.MasterId) {
									Send_Drop_Report(peer, hold, sim_ms, mesh, stats);
								}
							}
						} else {
							for (int suspect : peer.DropArbiter.Open_Suspects()) {
								for (int k = 0; k < cfg.PeerCount; k++) {
									if (k != peer.Id && k != suspect && (peer.ActiveMask & DropCut::Bit(k)) != 0) {
										Send_Drop_Packet(peer, EventClass::DROP_QUERY, suspect, 0, 0, 0, k, sim_ms, mesh, stats);
									}
								}
							}
						}
						for (DropCut::Cut const & cut : peer.DropMember.All_Cuts()) {
							if (!peer.DropMember.Cut_Complete(cut)) {
								for (int k = 0; k < cfg.PeerCount; k++) {
									if (k != peer.Id && (peer.ActiveMask & DropCut::Bit(k)) != 0) {
										Send_Drop_Packet(peer, EventClass::DROP_NEED, cut.Victim, 0, 0, cut.Held, k, sim_ms, mesh, stats);
									}
								}
							}
						}
					}
					continue;
				}

				if (peer.Waiting) {
					int const wait_ms = static_cast<int>(sim_ms - peer.StallStartMs);
					peer.StallMs += static_cast<std::uint64_t>(wait_ms);
					peer.Waiting = false;
					if (peer.Id == peer.MasterId) {
						int const req = peer.StallDelay.On_Wait(
							wait_ms, static_cast<long long>(sim_ms), peer.MaxAhead, peer.DesiredFrameRate, peer.FrameSendRate);
						if (req > 0) {
							EventClass tev{};
							std::memset(&tev, 0, sizeof(tev));
							tev.Type = EventClass::TIMING;
							tev.ID = peer.Id;
							tev.Data.Timing.DesiredFrameRate = static_cast<unsigned short>(peer.DesiredFrameRate);
							tev.Data.Timing.MaxAhead = static_cast<unsigned short>(req);
							tev.Data.Timing.FrameSendRate = static_cast<unsigned char>(peer.FrameSendRate);
							peer.OutList.push_back(tev);
						}
					}
				}

				Execute_Peer_Frame(peer);
				Peer_Send_Period(peer, cfg, sim_ms, mesh, stats);
				peer.Frame++;

				std::uint64_t const step_ms = std::max<std::uint64_t>(1ULL, 1000ULL / static_cast<std::uint64_t>(std::max(1, peer.DesiredFrameRate)));
				peer.NextStepMs = sim_ms + step_ms;
			}
		}

		// Close any in-progress stall durations at simulation end.
		std::vector<PeerSimState const *> survivors;
		for (PeerSimState & peer : peers) {
			if (peer.Waiting) {
				peer.StallMs += (cfg.DurationMs - peer.StallStartMs);
			}
			if (!peer.DroppedSelf) {
				survivors.push_back(&peer);
			} else if (metrics.VictimDropped < 0) {
				metrics.VictimDropped = peer.Id;
			}
		}

		metrics.ActivePeersEnd = static_cast<int>(survivors.size());
		if (!survivors.empty()) {
			PeerSimState const * master = survivors.front();
			metrics.MaxAheadPeak = master->MaxAheadPeak;
			metrics.MaxAheadEnd = master->MaxAhead;
			metrics.FrameSendRate = master->FrameSendRate;
			metrics.CommandsTotal = master->SentCommandCount;

			int min_frames = master->LastCrcFrame;
			for (PeerSimState const * p : survivors) {
				min_frames = std::min(min_frames, p->LastCrcFrame);
				metrics.StallCount += p->StallCount;
				metrics.StallMs += p->StallMs;
				if (p->SyncMismatch) {
					metrics.FailureDetail = p->ErrorDetail;
				}
			}
			metrics.FramesSimulated = std::max(0, min_frames + 1);

			// Verify every survivor agrees at the highest common completed frame.
			bool agree = !survivors.empty() && min_frames >= 10 && metrics.FailureDetail.empty();
			if (agree) {
				int const common_idx = min_frames & (CRC_RING_SIZE - 1);
				unsigned int const ref_crc = survivors[0]->CrcRing[common_idx];
				for (PeerSimState const * p : survivors) {
					if (p->CrcRing[common_idx] != ref_crc) {
						agree = false;
						metrics.FailureDetail = "Survivor CRC mismatch at common frame " + std::to_string(min_frames);
						break;
					}
				}
			} else if (metrics.FailureDetail.empty() && min_frames < 10) {
				metrics.FailureDetail = "Insufficient frames progressed (" + std::to_string(min_frames) + ")";
			}
			metrics.PeersAgree = agree;
		}

		metrics.DatagramsSent = mesh.DatagramsSent;
		metrics.DatagramsDropped = mesh.DatagramsDropped;
		metrics.DatagramsResent = stats.Resends;
		metrics.BundlesSent = stats.BundlesSent;
		metrics.BundlePartsSent = stats.BundlePartsSent;
		metrics.PlainDatagrams = stats.PlainDatagrams;

		if (!stats.RttSamplesMs.empty()) {
			std::sort(stats.RttSamplesMs.begin(), stats.RttSamplesMs.end());
			metrics.MinRttMs = stats.RttSamplesMs.front();
			metrics.MaxRttMs = stats.RttSamplesMs.back();
			std::size_t const p95_idx = (stats.RttSamplesMs.size() * 95) / 100;
			metrics.P95RttMs = stats.RttSamplesMs[std::min(p95_idx, stats.RttSamplesMs.size() - 1)];
			long long sum = 0;
			for (int v : stats.RttSamplesMs) {
				sum += v;
			}
			metrics.AvgRttMs = static_cast<int>(sum / static_cast<long long>(stats.RttSamplesMs.size()));
		}

		// Scenario-specific invariants.
		bool ok = metrics.PeersAgree && stats.AdmissionErrors == 0 && stats.MalformedBundles == 0;
		if (ok && cfg.Id == ProfileId::CLEAN_LAN) {
			if (metrics.FramesSimulated < 200 || metrics.AvgRttMs > 30) {
				ok = false;
				metrics.FailureDetail = "CLEAN_LAN throughput/RTT out of bounds";
			}
		} else if (ok && cfg.Id == ProfileId::METRO_JITTER) {
			if (metrics.FramesSimulated < 200) {
				ok = false;
				metrics.FailureDetail = "METRO_JITTER progressed too few frames";
			}
		} else if (ok && cfg.Id == ProfileId::LOSSY_WAN) {
			if (metrics.DatagramsDropped == 0 || metrics.DatagramsResent == 0 || metrics.BundlesSent == 0) {
				ok = false;
				metrics.FailureDetail = "LOSSY_WAN did not exercise loss/resend/bundle recovery";
			}
		} else if (ok && cfg.Id == ProfileId::PING_SPIKE) {
			if (metrics.MaxAheadPeak <= metrics.MaxAheadStart || metrics.MaxAheadEnd >= metrics.MaxAheadPeak) {
				ok = false;
				metrics.FailureDetail = "PING_SPIKE did not exercise AdaptiveDelay escalation and decay";
			}
		} else if (ok && cfg.Id == ProfileId::BLACKOUT_AND_CUT) {
			if (metrics.VictimDropped != cfg.CutPeerB || metrics.ActivePeersEnd != cfg.PeerCount - 1) {
				ok = false;
				metrics.FailureDetail = "BLACKOUT_AND_CUT did not drop expected victim (" + std::to_string(metrics.VictimDropped) + ")";
			}
		} else if (ok && cfg.Id == ProfileId::CMD_WRAP_BURST) {
			if (metrics.CommandsTotal < 65600u || metrics.BundlesSent == 0) {
				ok = false;
				metrics.FailureDetail = "CMD_WRAP_BURST did not cross 65536 wrap or exercise bundles";
			}
		}

		if (stats.AdmissionErrors > 0 || stats.MalformedBundles > 0) {
			ok = false;
			metrics.FailureDetail = "Admission errors (" + std::to_string(stats.AdmissionErrors)
				+ ") or malformed bundles (" + std::to_string(stats.MalformedBundles) + ")";
		}
		metrics.Passed = ok;
		return(metrics);
	}


	std::vector<ScenarioMetrics> Run_Matrix(int profile_filter)
	{
		std::vector<ScenarioMetrics> results;
		if (profile_filter >= 1 && profile_filter <= PROFILE_COUNT) {
			results.push_back(Run_Scenario(Default_Profile(static_cast<ProfileId>(profile_filter - 1))));
		} else {
			results.reserve(PROFILE_COUNT);
			for (int i = 0; i < PROFILE_COUNT; i++) {
				results.push_back(Run_Scenario(Default_Profile(static_cast<ProfileId>(i))));
			}
		}
		return(results);
	}
}
