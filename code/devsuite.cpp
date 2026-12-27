/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "devsuite.h"

#include "adaptdelay.h"
#include "atmosphere.h"
#include "carpath.h"
#include "cfxdepth.h"
#include "cmdcount.h"
#include "cratemath.h"
#include "dayglide.h"
#include "dbgprint.h"
#include "desync.h"
#include "dropcut.h"
#include "event.h"
#include "gpucfx.h"
#include "gpulight.h"
#include "groupmove.h"
#include "ionaurora.h"
#include "lamppost.h"
#include "latencyview.h"
#include "lunar.h"
#include "mpload.h"
#include "mutatedlook.h"
#include "netadmit.h"
#include "netbundle.h"
#include "netglobal.h"
#include "netpacket.h"
#include "netreader.h"
#include "netsemantic.h"
#include "nettiming.h"
#include "raindouse.h"
#include "reconnectview.h"
#include "rulesmatch.h"
#include "seastate.h"
#include "soakplan.h"
#include "spotlight.h"
#include "sunshadow.h"
#include "syncparts.h"
#include "tibglow.h"
#include "tunneltraffic.h"
#include "unitindlogic.h"
#include "unitlamps.h"
#include "vehicledeathmath.h"
#include "weathermath.h"
#include "weatherword.h"
#include "wheelturn.h"
#include "win.h"
#include "worldshots.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <span>
#include <sstream>
#include <string>
#include <utility>
#include <vector>


namespace DevSuite
{
	namespace
	{
		bool CliRequested = false;
		int CliProfile = 0;
		bool CliCTest = false;


		double Read_Host_Ms(RunConfig const & config)
		{
			if (config.NowMs != nullptr) {
				return(config.NowMs(config.NowMsUser));
			}
			return(0.0);
		}


		class CheckRunner
		{
		public:
			explicit CheckRunner(char const * name, char const * category = "NET/SYNC")
			{
				Result.Category = category != nullptr ? category : "NET/SYNC";
				Result.Name = name != nullptr ? name : "";
			}

			void Assert(bool cond, char const * detail)
			{
				Result.Assertions++;
				if (!cond) {
					Result.Failures++;
					if (Result.Detail.empty() && detail != nullptr) {
						Result.Detail = detail;
					}
				}
			}

			ContractCheckResult Finish(double elapsed_ms)
			{
				Result.ElapsedMs = std::max(0.0, elapsed_ms);
				if (Result.Detail.empty()) {
					Result.Detail = Result.Failures == 0 ? "all invariants passed" : "failed";
				}
				return(Result);
			}

		private:
			ContractCheckResult Result;
		};


		std::string Upper_Trim(char const * text)
		{
			if (text == nullptr) {
				return(std::string());
			}
			std::string s(text);
			while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) {
				s.erase(s.begin());
			}
			while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) {
				s.pop_back();
			}
			for (char & c : s) {
				c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
			}
			return(s);
		}


		ContractCheckResult Check_NetTiming(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("NetTiming");

			NetTiming::Input in;
			in.HighestTicks = 16;
			in.SpecifiedFrameRate = 60;
			in.ResponseTime = 0;
			in.LatencyFudge = 1;
			in.IsInternet = false;
			in.CurrentSendRate = 3;
			in.IsFogOfWar = false;
			NetTiming::Result res = NetTiming::Compute(in);
			r.Assert(res.DesiredFrameRate == 60 && res.FrameSendRate == 3 && res.MaxAhead == 9, "LAN baseline");

			in.IsInternet = true;
			in.SpecifiedFrameRate = 60;
			res = NetTiming::Compute(in);
			r.Assert(res.FrameSendRate == 10 && res.MaxAhead == 30, "Internet >30fps send rate");

			in.SpecifiedFrameRate = 30;
			res = NetTiming::Compute(in);
			r.Assert(res.FrameSendRate == 5 && res.MaxAhead == 15, "Internet <=30fps send rate");

			in.IsFogOfWar = true;
			r.Assert(NetTiming::Compute(in).MaxAhead == 25, "Fog of war +10 padding");

			r.Assert(NetTiming::Apply_Floor(9, 24, 3) == 24, "Apply_Floor raises delay");
			r.Assert(NetTiming::Apply_Floor(9, 400, 6) == 246, "Apply_Floor clamps within range");
			r.Assert(NetTiming::Retry_Delta(0) == 3 && NetTiming::Retry_Delta(40) == 50, "Retry_Delta");
			r.Assert(NetTiming::Retry_Interval(5, 1) == 5 && NetTiming::Retry_Interval(5, 3) == 20 && NetTiming::Retry_Interval(10, 50) == 60, "Retry_Interval backoff");
			r.Assert(NetTiming::Stall_Resend_Delta(0) == 6 && NetTiming::Stall_Resend_Delta(500) == 60, "Stall_Resend_Delta");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_AdaptiveDelay(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("AdaptiveDelay");

			AdaptiveDelay delay;
			delay.Reset();
			r.Assert(delay.On_Wait(100, 1000, 9, 30, 3) == 0, "short wait ignored");
			r.Assert(delay.On_Wait(20000, 2000, 9, 30, 3) == 0, "disconnect wait ignored");
			int const req = delay.On_Wait(500, 10000, 9, 30, 3);
			r.Assert(req == 24 && delay.Floor(10001) == 24, "stall escalation sets floor");
			r.Assert(delay.On_Wait(600, 10500, 24, 30, 3) == 0, "cooldown suppresses immediate re-ask");
			r.Assert(delay.On_Wait(600, 12500, 24, 30, 3) > 24, "post-cooldown re-ask");

			delay.Reset();
			int const raised = delay.On_Wait(500, 0, 9, 30, 3);
			r.Assert(delay.Floor(AdaptiveDelay::CALM_MS) == raised, "holds through CALM_MS");
			r.Assert(delay.Floor(AdaptiveDelay::CALM_MS + 1) == raised - 3, "decays by send rate after CALM_MS");
			r.Assert(delay.Floor(AdaptiveDelay::CALM_MS + 100 * AdaptiveDelay::STEP_MS) == 0, "returns to zero");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_NetBundle(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("NetBundle");

			std::array<std::byte, 64> out{};
			NetBundle::Builder b(out, 7);
			std::vector<std::byte> const p1(6, std::byte{0x11});
			std::vector<std::byte> const p2(9, std::byte{0x22});
			r.Assert(b.Add(p1) && b.Add(p2) && b.Parts() == 2 && b.Size() == 7 + 2 + 6 + 2 + 9, "builder packs two parts");

			std::vector<std::vector<std::byte>> visited;
			bool const ok = NetBundle::Split(std::span<std::byte const>(out).subspan(7, b.Size() - 7),
				[&](std::span<std::byte const> part) { visited.emplace_back(part.begin(), part.end()); });
			r.Assert(ok && visited.size() == 2 && visited[0] == p1 && visited[1] == p2, "split round-trips order");

			std::array<std::byte, 128> many_buf{};
			NetBundle::Builder many(many_buf, 7);
			int added = 0;
			for (int i = 0; i < 6; i++) {
				added += many.Add(p1) ? 1 : 0;
			}
			r.Assert(added == NetBundle::MAX_PARTS, "max 4 parts limit");

			std::vector<std::byte> bad_zero = {std::byte{0}, std::byte{0}};
			r.Assert(!NetBundle::Split(bad_zero, [&](std::span<std::byte const>) { r.Assert(false, "zero-length visited"); }), "zero-length part refused");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_NetAdmission(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("NetAdmission");

			std::array<std::byte, 20> dgram{};
			std::array<std::byte, 16> payload{};
			payload[2] = static_cast<std::byte>(NetAdmission::PacketCode::DATA_ACK);
			payload[7] = std::byte{0x5A};
			std::uint32_t const crc = NetAdmission::Calculate_Datagram_CRC(payload);
			std::memcpy(dgram.data(), &crc, sizeof(crc));
			std::memcpy(dgram.data() + sizeof(crc), payload.data(), payload.size());

			NetAdmission::DatagramResult dr = NetAdmission::Admit_Datagram(dgram);
			r.Assert(dr.Succeeded() && dr.Payload.size() == payload.size(), "valid datagram admitted");

			dgram[10] ^= std::byte{0x01};
			r.Assert(NetAdmission::Admit_Datagram(dgram).ErrorCode == NetAdmission::Error::BAD_CRC, "corrupted CRC rejected");
			r.Assert(NetAdmission::Admit_Datagram(std::span<std::byte const>(dgram).first(4)).ErrorCode == NetAdmission::Error::DATAGRAM_TOO_SHORT, "short datagram rejected");

			NetAdmission::ConnectionResult cr = NetAdmission::Admit_Connection_Packet(payload, NetAdmission::PRIVATE_HEADER_SIZE, 64);
			r.Assert(cr.Succeeded() && cr.Payload.size() == 9, "DATA_ACK admitted");

			std::array<std::byte, NetAdmission::PRIVATE_HEADER_SIZE> ack{};
			ack[2] = static_cast<std::byte>(NetAdmission::PacketCode::ACK);
			r.Assert(NetAdmission::Admit_Connection_Packet(ack, NetAdmission::PRIVATE_HEADER_SIZE, 64).Succeeded(), "header-only ACK admitted");

			ack[2] = static_cast<std::byte>(NetAdmission::PacketCode::COUNT);
			r.Assert(NetAdmission::Admit_Connection_Packet(ack, NetAdmission::PRIVATE_HEADER_SIZE, 64).ErrorCode == NetAdmission::Error::INVALID_PACKET_CODE, "invalid packet code rejected");

			r.Assert(NetAdmission::Validate_Destination(payload, 8) == NetAdmission::Error::DESTINATION_TOO_SMALL, "destination capacity enforced");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_NetPacket(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("NetPacket");

			constexpr std::size_t EnvSize = offsetof(EventClass, Data) + sizeof(decltype(std::declval<EventClass>().Data.FrameInfo));
			EventClass env{};
			std::memset(&env, 0, sizeof(env));
			env.Type = EventClass::FRAMEINFO;
			env.Frame = 120;
			env.ID = 2;
			env.Data.FrameInfo.CRC = 0x11223344u;
			env.Data.FrameInfo.CommandCount = 15;
			env.Data.FrameInfo.Delay = 6;

			std::vector<std::byte> pkt(EnvSize);
			std::memcpy(pkt.data(), &env, EnvSize);
			pkt.push_back(static_cast<std::byte>(EventClass::MEGAMISSION));
			pkt.push_back(static_cast<std::byte>(1));
			EventClass mm{};
			std::memset(&mm, 0, sizeof(mm));
			mm.Data.MegaMission.Whom.Decode((static_cast<int>(RTTI_UNIT) << 24) | 42);
			std::byte const * mm_ptr = reinterpret_cast<std::byte const *>(&mm.Data);
			pkt.insert(pkt.end(), mm_ptr, mm_ptr + EventClass::EventLength[EventClass::MEGAMISSION]);

			NetPacket::DecodeResult res = NetPacket::Decode_Event_Packet(pkt, NetPacket::Encoding::COMPRESSED, 2);
			r.Assert(res.Succeeded() && res.HasEnvelope && res.Events.size() == 2 && res.Events[1].Event.Type == EventClass::MEGAMISSION, "compressed FRAMEINFO + MEGAMISSION decodes");
			r.Assert(!NetPacket::Decode_Event_Packet(pkt, NetPacket::Encoding::COMPRESSED, 1).Succeeded(), "sender mismatch refused");

			auto rep = NetPacket::Compute_Reported_Frame(120, 6, 120, 60);
			r.Assert(rep && *rep == 114, "reported frame computed");
			r.Assert(!NetPacket::Compute_Reported_Frame(5, 10).has_value(), "underflow frame refused");

			EventClass cmd{};
			std::memset(&cmd, 0, sizeof(cmd));
			cmd.Type = EventClass::SELL;
			cmd.Frame = 150;
			cmd.ID = 3;
			std::array<std::byte, 64> body{};
			std::size_t const blen = NetPacket::Encode_Relay_Body(cmd, body);
			r.Assert(blen == 1 + EventClass::EventLength[EventClass::SELL] && NetPacket::Is_Relayable(EventClass::SELL), "relay body encodes");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_NetSemantic(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("NetSemantic");

			r.Assert(NetSemantic::Index_Is_Valid(0, 4) && !NetSemantic::Index_Is_Valid(4, 4) && !NetSemantic::Index_Is_Valid(-1, 4), "Index_Is_Valid");
			r.Assert(NetSemantic::Subject_Owner_Is_Valid(2, 2) && !NetSemantic::Subject_Owner_Is_Valid(1, 2), "Subject_Owner_Is_Valid");
			r.Assert(NetSemantic::Game_Speed_Is_Valid(6) && !NetSemantic::Game_Speed_Is_Valid(7), "Game_Speed_Is_Valid");
			r.Assert(NetSemantic::Latency_Fudge_Is_Valid(3) && !NetSemantic::Latency_Fudge_Is_Valid(4), "Latency_Fudge_Is_Valid");
			r.Assert(NetSemantic::Timing_Authority_Is_Valid(0, 0) && !NetSemantic::Timing_Authority_Is_Valid(1, 0), "Timing_Authority_Is_Valid");
			r.Assert(NetSemantic::Response_Time_Is_Valid(10, 4, 5, true) && !NetSemantic::Response_Time_Is_Valid(7, 4, 5, true), "Response_Time_Is_Valid");
			r.Assert(NetSemantic::Timing_Values_Are_Valid(60, 9, 3) && !NetSemantic::Timing_Values_Are_Valid(60, 8, 3), "Timing_Values_Are_Valid");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_NetGlobal(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("NetGlobal");

			std::array<NetGlobal::Endpoint, 2> const roster = {{{0x0A000001u, 1234}, {0x0A000002u, 0}}};
			r.Assert(NetGlobal::Resolve_Sender({0x0A000001u, 1234}, roster).RosterIndex == 0, "exact endpoint resolves");
			r.Assert(NetGlobal::Resolve_Sender({0x0A000002u, 9999}, roster).Match == NetGlobal::EndpointMatch::ZERO_PORT, "zero-port wildcard resolves");
			r.Assert(NetGlobal::Resolve_Sender({0x0A000003u, 1234}, roster).Error == NetGlobal::DecodeError::SENDER_NOT_MEMBER, "unknown endpoint rejected");

			NetGlobal::ValidationContext member;
			member.SenderIsMember = true;
			member.SenderPlayerID = 1;
			member.SenderPlayerColor = 2;
			member.MasterPlayerID = 0;
			member.ActivePlayers[0] = true;
			member.ActivePlayers[1] = true;
			member.ActivePlayers[2] = true;

			NetGlobal::ValidationContext master = member;
			master.SenderPlayerID = 0;

			GlobalPacketType pkt{};
			NetGlobal::Initialize_Packet(pkt, NET_MESSAGE);
			std::snprintf(pkt.Name, sizeof(pkt.Name), "Player");
			std::snprintf(pkt.Message.Buf, sizeof(pkt.Message.Buf), "glhf");
			r.Assert(NetGlobal::Validate_In_Game_Packet(pkt, sizeof(pkt), member) == NetGlobal::DecodeError::NONE, "valid NET_MESSAGE accepted");

			NetGlobal::Initialize_Packet(pkt, NET_PROPOSE_KICK);
			pkt.Kick.KickeeID = 1;
			r.Assert(NetGlobal::Validate_In_Game_Packet(pkt, sizeof(pkt), member) == NetGlobal::DecodeError::SELF_KICK, "self-kick rejected");

			NetGlobal::Initialize_Packet(pkt, NET_LOAD_GAME);
			pkt.LoadGame.Slot = 0;
			r.Assert(NetGlobal::Validate_In_Game_Packet(pkt, sizeof(pkt), member) == NetGlobal::DecodeError::SENDER_NOT_MASTER, "non-master load rejected");
			r.Assert(NetGlobal::Validate_In_Game_Packet(pkt, sizeof(pkt), master) == NetGlobal::DecodeError::NONE, "master load accepted");

			NetGlobal::RejectionCounters counters;
			r.Assert(counters.Record(NetGlobal::DecodeError::INVALID_LENGTH).ShouldLog && counters.Count(NetGlobal::DecodeError::INVALID_LENGTH) == 1, "rejection counter tracks");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_LatencyView(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("LatencyView");

			r.Assert(LatencyView::Ticks_To_Ms(6) == 100 && LatencyView::Quality_For(50) == LatencyView::Quality::Good, "band mapping");
			r.Assert(LatencyView::Quality_With_Hysteresis(76, LatencyView::Quality::Fair) == LatencyView::Quality::Fair, "hysteresis prevents flicker");
			r.Assert(LatencyView::Quality_With_Hysteresis(68, LatencyView::Quality::Fair) == LatencyView::Quality::Good, "hysteresis clears below edge");

			LatencyView::Link link;
			link.Push({true, 50, 0, 0});
			link.Push({true, 50, 0, 0});
			link.Push({true, 50, 0, 0});
			link.Push({true, 250, 4, 2});
			r.Assert(link.Average_Ms() == 100 && link.Peak_Ms() == 250 && link.Loss() >= 1, "link window average, peak, loss");
			r.Assert(LatencyView::Format_Ms(64) == "64 MS" && LatencyView::Format_Input_Delay(6, 15) == "6 FR  400 MS", "formatting");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_ReconnectView(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("ReconnectView");

			ReconnectView::Input in;
			in.Where = ReconnectView::Situation::InGame;
			in.RemainingTicks = 600;
			in.TotalTicks = 1200;
			in.Players = {
				{"Me", 0, 0, -1, true, false, true, true, 100, -1, {}},
				{"Ann", 1, 1, 0, false, false, false, true, 90, 30, {}},
				{"Bob", 2, 2, 1, false, false, false, true, 80, 700, {0}},
			};
			ReconnectView::View view = ReconnectView::Build_View(in);
			r.Assert(view.DropRow == 2 && view.Kind == ReconnectView::Headline::NotResponding && view.SecondsLeft == 10, "culprit and drop row");

			in.Players[1].HeardTicks = 700;
			r.Assert(ReconnectView::Build_View(in).NobodyAnswers && ReconnectView::Build_View(in).Kind == ReconnectView::Headline::YouOffline, "self offline detection");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_CommandCount(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("CommandCount");

			r.Assert(CommandCount::Widen(65530u, 5) == 65541u, "crosses 65536 wrap");
			r.Assert(CommandCount::Widen(65541u, 3) == 65541u, "ignores pre-wrap late packet");

			unsigned int known = 0;
			bool ok = true;
			for (unsigned int i = 1; i <= 140000u; i++) {
				known = CommandCount::Widen(known, static_cast<unsigned short>(i));
				if (known != i) {
					ok = false;
					break;
				}
			}
			r.Assert(ok, "140000 monotonic steps across two 16-bit wraps");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_DropCut(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("DropCut");

			r.Assert(DropCut::Elect_Master(DropCut::Bit(0) | DropCut::Bit(1) | DropCut::Bit(2), DropCut::Bit(0)) == 1, "Elect_Master skips excluded");
			DropCut::Wait const waits[] = {{0, false, true, 100}, {1, true, false, 120}};
			r.Assert(DropCut::Choose_Blocker(waits) == 1, "a silent player before one who is slow");

			DropCut::Arbiter arb;
			std::uint32_t const roster = DropCut::Bit(0) | DropCut::Bit(1) | DropCut::Bit(2);
			r.Assert(arb.Open(1, false, 0), "arbiter opens suspect");
			arb.Note(1, 0, false, 160, 30);
			arb.Note(1, 2, true, 166, 32);
			auto v = arb.Decide(1, roster, DropCut::Evidence::SILENT, DropCut::GRACE_MS);
			r.Assert(v && v->Suspect == 1 && v->Goes && arb.Peek(1)->Frame == 166 && DropCut::Removal_Frame(166) == 167, "a silent player goes");

			DropCut::Gathering<int> kept;
			kept.Note(1, 0, 31, 32, 7);
			r.Assert(kept.From(1, 32, DropCut::Bit(0)) != NULL && kept.From(1, 32, DropCut::Bit(2)) == NULL, "a kept command counts for its giver");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_RulesMatch(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("RulesMatch");

			unsigned int const a = RulesMatch::Fold_Text(RulesMatch::Fold(RulesMatch::Seed, 0x1234u), "Definitive");
			unsigned int const b = RulesMatch::Fold_Text(RulesMatch::Fold(RulesMatch::Seed, 0x1234u), "DEFINITIVE");
			unsigned int const c = RulesMatch::Fold_Text(RulesMatch::Fold(RulesMatch::Seed, 0x1235u), "Definitive");
			r.Assert(a == b && a != c, "case-insensitive text folding and digest sensitivity");

			unsigned int const s1 = RulesMatch::Fold_Text(RulesMatch::Fold_Text(RulesMatch::Seed, "ab"), "c");
			unsigned int const s2 = RulesMatch::Fold_Text(RulesMatch::Fold_Text(RulesMatch::Seed, "a"), "bc");
			r.Assert(s1 != s2, "length-delimited adjacent text protection");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_SyncParts(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("SyncParts");

			SyncParts::Digests d1{{10u, 20u, 30u, 40u}};
			SyncParts::Digests d2 = d1;
			d2.Value[SyncParts::CREDITS]++;
			r.Assert(d1.Combined() != d2.Combined(), "part change alters combined CRC");
			r.Assert(SyncParts::Differing(d1, d2) == (1u << SyncParts::CREDITS), "exact part mismatch mask");

			std::vector<unsigned int> map_a(256, 0u);
			std::vector<unsigned int> map_b(256, 0u);
			map_a[7] = SyncParts::OreDigest::Pack(1, 4);
			map_b[7] = SyncParts::OreDigest::Pack(1, 5);
			SyncParts::OreDigest oa;
			SyncParts::OreDigest ob;
			oa.Step(0, 256, [&](int idx) { return(map_a[static_cast<std::size_t>(idx)]); });
			ob.Step(0, 256, [&](int idx) { return(map_b[static_cast<std::size_t>(idx)]); });
			r.Assert(oa.Value() != ob.Value(), "OreDigest catches cell stage change");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_SoakPlan(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("SoakPlan");

			SoakPlan off;
			off.Configure(0, 1, 0);
			r.Assert(!off.Enabled() && !off.Due(5000), "zero interval disabled");

			SoakPlan a;
			SoakPlan b;
			SoakPlan c;
			a.Configure(60, 7, 1);
			b.Configure(60, 7, 1);
			c.Configure(60, 7, 2);
			r.Assert(a.Enabled() && !a.Due(59) && a.Due(60) && !a.Due(60), "schedule cadence");
			r.Assert(b.Due(60), "identical seed/house Due matches");
			r.Assert(a.Next() == b.Next(), "deterministic repeat with identical seed/house");
			r.Assert(a.Next() != c.Next(), "different house diverges");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_DesyncClass(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("DesyncClass");

			DesyncClass desync;
			desync.Begin(1000);
			r.Assert(desync.Heartbeat_Is_Due(1000), "heartbeat due on open");
			desync.Heartbeat_Sent(1000);
			r.Assert(!desync.Heartbeat_Is_Due(1500) && desync.Heartbeat_Is_Due(1000 + DesyncClass::HEARTBEAT_INTERVAL_MS), "heartbeat interval");
			r.Assert(!desync.Is_Silent(2, 1000 + DesyncClass::HEARTBEAT_TIMEOUT_MS), "not silent at edge");
			r.Assert(desync.Is_Silent(2, 1000 + DesyncClass::HEARTBEAT_TIMEOUT_MS + 1), "silent past timeout");
			desync.Mark_Left(3, "Rampa");
			r.Assert(desync.Has_Left(3) && std::strcmp(desync.Left_Name(3), "Rampa") == 0, "departed name stored");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_CrateMath(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("CrateMath", "LIGHT/VFX");

			int min_t = 0;
			int max_t = 0;
			CrateMath::Lifespan_Tick_Bounds(3.0, 900, 1.25, min_t, max_t);
			r.Assert(min_t == 1688 && max_t == 6750, "1.25x lifespan bounds");
			int const warn = CrateMath::Warn_Window_Ticks(15);
			r.Assert(warn == 180 && CrateMath::Warn_Strength(warn, warn) == 0.0f && CrateMath::Warn_Strength(1, warn) > 0.99f, "warning telegraph");
			r.Assert(CrateMath::Appear_Envelope(0.0f) == 0.0f && CrateMath::Disappear_Envelope(1.0f) == 0.0f && CrateMath::Capture_Envelope(0.0f) == 1.0f, "FX envelopes");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_SunShadow(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("SunShadow", "LIGHT/VFX");

			SunShadow::State const s = SunShadow::Make_State(true, 0.5f, 1.0f);
			float const len = std::sqrt(s.SunX * s.SunX + s.SunY * s.SunY);
			r.Assert(std::fabs(len - 1.0f) < 1e-4f && s.SunY > 0.9f && s.SunX < 0.0f, "unit sun direction vector");

			constexpr int N = 32;
			std::vector<uint16_t> cells(static_cast<size_t>(N) * N, 0u);
			for (int y = 20; y < N; ++y) {
				for (int x = 0; x < N; ++x) {
					cells[static_cast<size_t>(y) * N + x] = static_cast<uint16_t>(416.0f * SunShadow::OCC_SCALE);
				}
			}
			std::vector<uint16_t> texels(static_cast<size_t>(N * SunShadow::FINE) * (N * SunShadow::FINE), 0u);
			SunShadow::Field field{N, N, cells.data()};
			SunShadow::Build_Fine(field, 0, 0, N, N, texels.data(), N);
			SunShadow::Fine fine{N, texels.data(), cells.data()};

			float const cast_near = SunShadow::Ground_Cover(fine, 16.0f, 19.2f, 0.0f, s);
			float const cast_far = SunShadow::Ground_Cover(fine, 16.0f, 4.0f, 0.0f, s);
			r.Assert(cast_near > 0.7f && cast_far < 0.1f, "cliff shadow march cast and falloff");
			r.Assert(SunShadow::Sprite_Deficit(s, fine, 16.0f, 19.2f, 0.0f) > 0.15f, "sprite shadow deficit under cliff");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_LampPost(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("LampPost", "LIGHT/VFX");

			r.Assert(LampPost::Is_Colorable_Post("GALITE", 50, false) && !LampPost::Is_Colorable_Post("GALITE", 50, true), "visible GALITE only");
			r.Assert(LampPost::Next_Color(LampPost::CYCLIC_PRESET_COUNT - 1) == 0 && LampPost::Next_Color(0) == 1, "preset cycle wraps");
			float rr = 0.0f, rg = 0.0f, rb = 0.0f;
			LampPost::Resolve_Tint(2, 1.0f, 1.0f, 1.0f, rr, rg, rb);
			r.Assert(rr > 0.9f && rg > 0.5f && rb < 0.2f, "amber per-post override resolves");
			r.Assert(LampPost::Panel_Clear_Radius(100.0f, 48.0f) == 148.0f, "panel clear radius covers overhang");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_Spotlight(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("Spotlight", "LIGHT/VFX");

			r.Assert(Spotlight::Is_Sweep(LIGHT_BEHAVIOR_SWEEP) && Spotlight::Is_Sweep(LIGHT_BEHAVIOR_SWEEP_NORTH), "sweep modes detected");
			r.Assert(Spotlight::Can_Step_From(LIGHT_BEHAVIOR_CIRCLE) && Spotlight::Can_Step_From(LIGHT_BEHAVIOR_HOLD), "player modes cycleable");
			r.Assert(Spotlight::Next_Mode(LIGHT_BEHAVIOR_CIRCLE) == LIGHT_BEHAVIOR_SWEEP_NORTH, "circle -> sweep north");
			r.Assert(Spotlight::Next_Mode(LIGHT_BEHAVIOR_HOLD) == LIGHT_BEHAVIOR_CIRCLE, "hold -> circle wrap");
			r.Assert(Spotlight::Sweep_Dir256(LIGHT_BEHAVIOR_SWEEP_EAST) == 32 && Spotlight::Sweep_Dir256(LIGHT_BEHAVIOR_HOLD) == -1, "cardinal headings");
			r.Assert(UnitLamps::Has_Taillights(false, false, false, false, false) && !UnitLamps::Has_Taillights(false, true, false, false, false), "vehicle taillight eligibility");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_TibGlow(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("TibGlow", "LIGHT/VFX");

			r.Assert(std::fabs(TibGlow::Bell(0.0f, 0.0f) - 1.0f) < 1e-6f && TibGlow::Bell(float(TibGlowLook::RX), 0.0f) == 0.0f, "bell smooth rim falloff");
			r.Assert(TibGlow::Level(0.0f) == 0.0f && std::fabs(TibGlow::Level(TibGlowLook::FULL) - 1.0f) < 1e-4f, "density field normalization");
			r.Assert(TibGlow::Peak(1.0f) > TibGlow::Peak(0.0f) * 5.0f, "night glow amplification");
			TibGlow::Spark sp = TibGlow::Spark_Slot(7u, 1.5f, 1.0f, 2.0f, 0.5f, 0.25f);
			r.Assert(sp.Age >= 0.0f && sp.Age <= 1.0f, "spark slot phase bounded");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_IonAurora(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("IonAurora", "LIGHT/VFX");

			r.Assert(IonAurora::Storm_Dim(100, IonAurora::DIM_DAY, 1.0f) < 0.7f && IonAurora::Storm_Dim(0, IonAurora::DIM_DAY, 1.0f) >= IonAurora::DIM_FLOOR, "day/night storm dim bounds");
			r.Assert(IonAurora::Grade_Share(1.0f, 1.0f) > 0.0f && IonAurora::Aurora_Gain(0, 1.0f) >= 1.0f, "grade share and aurora gain");
			float drift[3] = {};
			IonAurora::Drift(12.0f, drift);
			IonAurora::Sample const sample = IonAurora::Light(480.0f, 240.0f, 12.0f, drift, 0.8f, true);
			r.Assert(sample.Light >= 0.0f && IonAurora::Surge_Local(0.0f, 0.0f) == 1.0f && IonAurora::Surge_Local(4000.0f, 0.0f) < 0.01f, "aurora field & lightning surge halo");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_VfxBudgets(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("VfxBudgets", "LIGHT/VFX");

			r.Assert(GPU_CFX_MAX_QUADS >= 96000 && GPU_LIGHT_TILE_BATCH_MAX == 16000, "GPU quad & tile budgets");
			r.Assert(GpuLight_Tile_Batch_Count(32001) == 3, "tile chunking boundary");
			r.Assert(VehicleDeathMath::Look::MAX_DEATHS >= 384 && VehicleDeathMath::Look::HUSK_LINGER_S > 5.0f, "carcass linger pool & duration");
			r.Assert(CfxDepth::Ground(100.0f) > CfxDepth::Upright(100.0f, 90.0f), "upright depth sorts nearer than ground");

			auto const h_linger = VehicleDeathMath::Evaluate_Husk_Timeline(2.0f, 0.5f, false, 0.0f, VehicleDeathMath::WarheadEffect::Standard);
			auto const h_sink = VehicleDeathMath::Evaluate_Husk_Timeline(9.0f, 0.5f, false, 0.0f, VehicleDeathMath::WarheadEffect::FireNapalm);
			auto const h_fast = VehicleDeathMath::Evaluate_Husk_Timeline(1.0f, 0.5f, true, 0.2f, VehicleDeathMath::WarheadEffect::Standard);
			r.Assert(h_linger.Visible && !h_linger.Dissolving && h_sink.Dissolving && h_fast.DissolveFraction > 0.9f, "husk sink & occupied fast-clear");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_Atmosphere(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("Atmosphere", "WEATHER");

			Atmosphere::Clock clock{45.0f * 60.0f * Atmosphere::FRAMES_PER_SECOND, 8.0f};
			for (int e = 0; e < Atmosphere::ENV_COUNT; ++e) {
				auto const env = static_cast<Atmosphere::Env>(e);
				Atmosphere::Profile const & p = Atmosphere::Get_Profile(env);
				r.Assert(p.EventChance > 0.0f && p.EventChance <= 0.9f, "valid biome profile chance");
				Atmosphere::State const s1 = Atmosphere::Evaluate(env, Atmosphere::MODE_VARIED, 1500, 42u, clock, Atmosphere::Override());
				Atmosphere::State const s2 = Atmosphere::Evaluate(env, Atmosphere::MODE_VARIED, 1500, 42u, clock, Atmosphere::Override());
				r.Assert(s1.Event == s2.Event && s1.Night == s2.Night && s1.Wind == s2.Wind, "deterministic atmosphere schedule");
			}
			Atmosphere::State const off = Atmosphere::Evaluate(Atmosphere::ENV_TEMPERATE, Atmosphere::MODE_OFF, 1500, 42u, clock, Atmosphere::Override());
			r.Assert(off.Event == Atmosphere::KIND_NONE && off.EventLevel == 0.0f && off.DustLevel[0] == 0.0f, "weather off zeroes particles");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_MutatedLook(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("MutatedLook", "WEATHER");

			MutatedLook::Input in;
			in.Hour = 9.0f;
			Atmosphere::Daypart_Mix(in.Hour, in.DayMix);
			in.Event = Atmosphere::KIND_ION_CHARGE;
			in.EventLevel = 0.8f;
			in.Seconds = 22.0;
			in.Seed = 77u;

			in.Look = MutatedLook::VARIANT_SHAFTS;
			MutatedLook::Look shafts = MutatedLook::Evaluate(in);
			r.Assert(shafts.Strength > 0.9f && shafts.ShaftGain > 0.5f && shafts.ShaftDir[0] > 0.0f, "morning shaft heading leans east");

			MutatedLook::Disable_Top_Cutout(shafts);
			r.Assert(shafts.ShadeDepth == 0.0f && shafts.EdgeGain == 0.0f && shafts.ShaftGain == 0.0f, "Disable_Top_Cutout zeroes cutout layer");
			r.Assert(!MutatedLook::CLOUD_TOP_CUTOUT, "shipped CLOUD_TOP_CUTOUT disabled parity");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_LunarAndGlide(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("LunarAndGlide", "WEATHER");

			r.Assert(Lunar::Lit(Lunar::PHASE_NEW) == 0.0f && Lunar::Lit(Lunar::PHASE_FULL) == 1.0f, "new and full moon extremes");
			r.Assert(Lunar::Night_Light(1.0f) > Lunar::Night_Light(0.0f) && Lunar::Key(1.0f) > Lunar::Key(0.0f), "full moon brightens night");
			float rgb[3] = {};
			Lunar::Tint(0.5f, rgb);
			float const luma = 0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2];
			r.Assert(std::fabs(luma - 1.0f) < 1e-3f, "moon tint normalized to luma 1");

			DayGlide::Glide glide;
			glide.Follow(100.0f, 0.0, 45.0f);
			glide.Follow(200.0f, 10.0, 45.0f);
			float const mid = glide.Value(32.5, 45.0f);
			r.Assert(mid > 140.0f && mid < 160.0f, "daylight glide smooths step jump");
			glide.Follow(300.0f, 1.0, 45.0f);
			r.Assert(glide.Value(1.0, 45.0f) == 300.0f, "time rewind snaps glide");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_RainDouse(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("RainDouse", "WEATHER");

			r.Assert(RainDouse::Extra_Loops(0, 1u, 100u) == 0 && RainDouse::Damage_Scale(0) == 1024 && RainDouse::Spread_Scale(0) == 1024, "dry baseline untouched");
			int sum_loops = 0;
			for (uint32_t f = 0; f < 64u; ++f) {
				sum_loops += RainDouse::Extra_Loops(1024, 99u, f);
			}
			r.Assert(sum_loops >= 350 && RainDouse::Damage_Scale(1024) == 512 && RainDouse::Spread_Scale(1024) == 256, "full rain douses fires, halves damage, cuts spread");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_WeatherWordSea(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("WeatherWordSea", "WEATHER");

			WeatherWord::Levels ov{};
			ov.Cloud = 700;
			r.Assert(WeatherWord::Classify(ov) == WeatherWord::WORD_OVERCAST, "overcast cloud word classification");
			WeatherWord::Levels storm = ov;
			storm.Precip = 900;
			storm.Ion = 800;
			storm.IonIsStorm = false;
			r.Assert(WeatherWord::Classify(storm) == WeatherWord::WORD_THUNDERSTORM, "non-ion thunderstorm label");

			SeaState::Inputs s_in{0.5f, 0.8f, 0.6f, 0.0f};
			float const target = SeaState::Target(s_in);
			SeaState::Easer e{};
			float level = 0.0f;
			for (int f = 0; f <= 300; f += 15) {
				level = SeaState::Step(e, target, static_cast<float>(f));
			}
			r.Assert(target > 0.8f && level > 0.7f && SeaState::Local(level, 0.0f, 1.0f, 5.0f, 0.25f) < level, "sea state ramps and attenuates in rivers");

			WeatherMath::BuildingHeatInput b{};
			b.active = true;
			b.power_plant = true;
			b.power_output = 200;
			r.Assert(WeatherMath::Compute_Building_Heat(b) == 0.35f, "weathering heat mask");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_GroupMoveDensity(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("GroupMoveDensity", "DENSITY");

			struct DenseGridWorld
			{
				enum { W = 224, H = 224 };
				static bool In_Radar(GroupMove::CellXY c) { return c.X >= 0 && c.Y >= 0 && c.X < W && c.Y < H; }
				static bool Under_Bridge(GroupMove::CellXY) { return false; }
				static int Height(GroupMove::CellXY) { return 0; }
				static int Zone(int, GroupMove::CellXY, bool) { return 1; }
				static bool Can_Stop(int, GroupMove::CellXY c, int)
				{
					// Carve obstacle bands to force formation detours under 2048-unit no-cap army load.
					if (c.Y == 90 && (c.X % 5) == 0) return false;
					return In_Radar(c);
				}
			};

			constexpr int MOVER_COUNT = 2048;
			std::vector<GroupMove::Mover> movers;
			movers.reserve(MOVER_COUNT);
			for (int i = 0; i < MOVER_COUNT; ++i) {
				GroupMove::Mover m;
				m.Position = {64 + (i % 64), 128 + (i / 64)};
				m.Heading = m.Position;
				m.Rank = i % GroupMove::RANK_COUNT;
				movers.push_back(m);
			}
			DenseGridWorld world;
			auto const orders = GroupMove::Plan(world, movers, GroupMove::CellXY{112, 56}, movers[0].Position, true, 0);
			bool all_valid = (orders.size() == movers.size());
			double assault_y_sum = 0.0, utility_y_sum = 0.0;
			int assault_n = 0, utility_n = 0;
			for (auto const & o : orders) {
				if (!DenseGridWorld::Can_Stop(o.Mover, o.Target, 0)) {
					all_valid = false;
				}
				int const rk = movers[static_cast<size_t>(o.Mover)].Rank;
				if (rk == GroupMove::RANK_ASSAULT) { assault_y_sum += o.Target.Y; assault_n++; }
				if (rk == GroupMove::RANK_UTILITY) { utility_y_sum += o.Target.Y; utility_n++; }
			}
			r.Assert(all_valid, "2048-unit no-cap mixed formation inside valid cells");
			r.Assert(assault_n > 0 && utility_n > 0 && (assault_y_sum / assault_n) <= (utility_y_sum / utility_n), "assault armor leads ahead of utility rear under 2048-unit load");

			double const ms = Read_Host_Ms(cfg) - t0;
			char detail[96];
			std::snprintf(detail, sizeof(detail), "2048 mixed units formed in %.2f ms", ms);
			ContractCheckResult res = r.Finish(ms);
			if (res.Passed()) {
				res.Detail = detail;
			}
			return(res);
		}


		ContractCheckResult Check_UnitIndDensity(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("UnitIndDensity", "DENSITY");

			using namespace UnitIndLogic;
			constexpr int N = 8192;
			std::vector<BarState> bars(N);
			for (int frame = 0; frame < 30; ++frame) {
				unsigned const now = static_cast<unsigned>(1000 + frame * 33);
				for (int i = 0; i < N; ++i) {
					float const ratio = std::clamp(0.95f - static_cast<float>(frame % 15) * 0.05f - static_cast<float>(i % 7) * 0.02f, 0.05f, 1.0f);
					Bar_Update(bars[static_cast<size_t>(i)], ratio, now);
					Opacity_Update(bars[static_cast<size_t>(i)], (i % 8) == 0, (i % 32) == 1, now);
				}
			}
			bool sane = true;
			for (BarState const & b : bars) {
				if (b.Shown < 0.0f || b.Shown > 1.0f || b.Opacity < OPACITY_IDLE - 0.01f || b.Opacity > 1.01f) {
					sane = false;
					break;
				}
			}
			r.Assert(sane, "8192 active bar states remain bounded under burst updates");
			r.Assert(Scale_For_Height(1080) == 1.0f && Scale_For_Height(2160) == 2.0f && Scale_For_Height(8000) == 3.0f, "HD indicator scaling at 1080p/4K/8K");
			r.Assert(Block_Count(36) == 18 && Blocks_Filled(18, 0.5f) == 9, "structure isometric block count & fill");

			double const ms = Read_Host_Ms(cfg) - t0;
			char detail[96];
			std::snprintf(detail, sizeof(detail), "8192 units x 30 frames in %.2f ms", ms);
			ContractCheckResult res = r.Finish(ms);
			if (res.Passed()) {
				res.Detail = detail;
			}
			return(res);
		}


		ContractCheckResult Check_CombatDensityAudio(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("CombatDensity", "DENSITY");

			// Simulate 20 staggered combat units firing over 600 frames through a 6-voice limit.
			std::vector<int64_t> playing_start;
			int fired = 0;
			int heard = 0;
			constexpr int cap = 6;
			constexpr int64_t sample_ms = 1690;
			for (int frame = 0; frame < 600; ++frame) {
				int64_t const now = static_cast<int64_t>(frame) * 1000 / 60;
				for (size_t k = 0; k < playing_start.size();) {
					if (now - playing_start[k] >= sample_ms) {
						playing_start.erase(playing_start.begin() + static_cast<std::ptrdiff_t>(k));
					} else {
						++k;
					}
				}
				for (int u = 0; u < 20; ++u) {
					if (frame < u * 2 || (frame - u * 2) % 21 != 0) continue;
					fired++;
					std::vector<WorldShots::Copy> copies;
					copies.reserve(playing_start.size());
					for (int64_t st : playing_start) {
						copies.push_back(WorldShots::Copy{now - st, 0.4f});
					}
					auto const ch = WorldShots::Make_Room(copies.data(), static_cast<int>(copies.size()), cap);
					if (ch.What == WorldShots::Verdict::Drop) continue;
					if (ch.What == WorldShots::Verdict::Steal) {
						playing_start.erase(playing_start.begin() + ch.Victim);
					}
					playing_start.push_back(now);
					heard++;
				}
			}
			r.Assert(fired > 400 && heard * 100 >= fired * 90 && playing_start.size() <= static_cast<size_t>(cap * WorldShots::TAIL_FACTOR),
				"20-shooter combat keeps >=90% staggered audibility within voice cap");

			// Extreme no-cap mass-battle burst: 256 shooters firing simultaneously over 300 frames must never breach voice cap.
			std::vector<int64_t> mass_playing;
			int mass_fired = 0;
			int mass_admitted = 0;
			bool mass_bounded = true;
			for (int frame = 0; frame < 300; ++frame) {
				int64_t const now = static_cast<int64_t>(frame) * 1000 / 60;
				for (size_t k = 0; k < mass_playing.size();) {
					if (now - mass_playing[k] >= sample_ms) {
						mass_playing.erase(mass_playing.begin() + static_cast<std::ptrdiff_t>(k));
					} else {
						++k;
					}
				}
				for (int u = 0; u < 1024; ++u) {
					if ((frame + u * 3) % 15 != 0) continue;
					mass_fired++;
					std::vector<WorldShots::Copy> copies;
					copies.reserve(mass_playing.size());
					for (int64_t st : mass_playing) {
						copies.push_back(WorldShots::Copy{now - st, 0.35f + 0.05f * static_cast<float>(u % 5)});
					}
					auto const ch = WorldShots::Make_Room(copies.data(), static_cast<int>(copies.size()), cap);
					if (ch.What == WorldShots::Verdict::Drop) continue;
					if (ch.What == WorldShots::Verdict::Steal) {
						mass_playing.erase(mass_playing.begin() + ch.Victim);
					}
					mass_playing.push_back(now);
					mass_admitted++;
					if (mass_playing.size() > static_cast<size_t>(cap * WorldShots::TAIL_FACTOR)) {
						mass_bounded = false;
					}
				}
			}
			r.Assert(mass_fired >= 20000 && mass_admitted > 0 && mass_bounded,
				"1024-shooter mass battle (>20000 volleys) strictly bounded by voice cap");

			TunnelTraffic::TubeEndpoints const a{10, 10, 20, 10};
			TunnelTraffic::TubeEndpoints const sibling{11, 10, 21, 10};
			TunnelTraffic::TubeEndpoints const counter{20, 10, 10, 10};
			r.Assert(TunnelTraffic::Are_Sibling_Tubes(a, sibling) && TunnelTraffic::Are_Counterflow_Tubes(a, counter), "tunnel density lane classification");

			double const ms = Read_Host_Ms(cfg) - t0;
			char detail[96];
			std::snprintf(detail, sizeof(detail), "1024 shooters (%d volleys) + tunnel yield", mass_fired);
			ContractCheckResult res = r.Finish(ms);
			if (res.Passed()) {
				res.Detail = detail;
			}
			return(res);
		}


		ContractCheckResult Check_WheeledTurn(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("WheeledTurn", "MOVEMENT");

			r.Assert(WheeledTurn::Clamped_Short_Turn_Steps(0, 0x0800) == 0, "sub-22.5 deg skips short track");
			r.Assert(WheeledTurn::Clamped_Short_Turn_Steps(0, 0x2000) == 1 && WheeledTurn::Clamped_Short_Turn_Steps(0, -0x4000) == -2, "45/90 deg octants");
			r.Assert(WheeledTurn::Next_Short_Track_Facing(0, -0x2000) == FACING_NW, "north wrap to NW");
			r.Assert(WheeledTurn::Sanitize_Track_Raw_Facing(4, 31, 66) == 64 && WheeledTurn::Should_Skip_Track_Zero(6, 0, false), "track quirk sanitization");
			auto plan = WheeledTurn::Plan_Car_Turn(5, 5, FACING_N, FACING_E, 10, 5, false, [](int, int, FacingType) { return(true); });
			r.Assert(plan.Action == WheeledTurn::CarTurnAction::FORWARD_ARC_2CELL, "90 deg 2-cell car arc");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		ContractCheckResult Check_CarPath(RunConfig const & cfg)
		{
			double const t0 = Read_Host_Ms(cfg);
			CheckRunner r("CarPath", "MOVEMENT");

			r.Assert(CarPath::Heading_Of(0, -10) == 0 && CarPath::Heading_Of(10, 0) == 0x4000, "cardinal headings");
			CarPath::Vec2 const c{10 * CarPath::CELL + CarPath::HALF_CELL, 10 * CarPath::CELL + CarPath::HALF_CELL};
			CarPath::Vec2 const g_in = CarPath::Gate({c.X, c.Y + CarPath::CELL}, c);
			CarPath::Vec2 const g_out = CarPath::Gate(c, {c.X + CarPath::CELL, c.Y});
			CarPath::Curve const curve = CarPath::Make_Cell_Curve(g_in, c, g_out);
			r.Assert(!curve.Is_Empty() && CarPath::Sample(curve, 0).At == g_in && CarPath::Sample(curve, curve.Length).At == g_out, "cell curve endpoints");
			CarPath::Segment const diag = CarPath::Plan_Segment(c, 0, {c.X + CarPath::CELL, c.Y - CarPath::CELL}, 0x2000);
			r.Assert(diag.Count == 2 && diag.Length > 0, "diagonal 2-leg segment");
			CarPath::ThreePointTurn const tpt = CarPath::Plan_Fitted_Three_Point_Turn(c, 0, 0x8000);
			r.Assert(tpt.Count == 3, "fitted 3-point turn");

			return(r.Finish(Read_Host_Ms(cfg) - t0));
		}


		std::string Normalize_Path_Dir(std::filesystem::path const & path)
		{
			std::error_code ec;
			std::filesystem::path canon = std::filesystem::weakly_canonical(path, ec);
			return((ec ? path : canon).generic_string());
		}


		std::string Resolve_Exe_Dir(char const * override_dir)
		{
			if (override_dir != nullptr && override_dir[0] != '\0') {
				return(std::string(override_dir));
			}
			char module_path[MAX_PATH] = {};
			if (GetModuleFileNameA(nullptr, module_path, MAX_PATH) != 0) {
				std::filesystem::path p(module_path);
				return(p.parent_path().string());
			}
			return(std::string());
		}


		void Emit_Progress(RunConfig const & cfg, ProgressInfo const & info)
		{
			if (cfg.OnProgress != nullptr) {
				cfg.OnProgress(info, cfg.ProgressUser);
			}
		}


		bool Is_Cancelled(RunConfig const & cfg)
		{
			return(cfg.CancelFlag != nullptr && cfg.CancelFlag->load(std::memory_order_relaxed));
		}


		std::string Extract_Last_NonEmpty_Line(std::string const & text)
		{
			std::size_t end = text.size();
			while (end > 0 && (text[end - 1] == '\r' || text[end - 1] == '\n' || text[end - 1] == ' ' || text[end - 1] == '\t')) {
				end--;
			}
			if (end == 0) {
				return(std::string());
			}
			std::size_t start = text.rfind('\n', end - 1);
			start = (start == std::string::npos) ? 0 : (start + 1);
			while (start < end && (text[start] == ' ' || text[start] == '\t' || text[start] == '\r')) {
				start++;
			}
			return(text.substr(start, end - start));
		}


		ExternalCTestResult Execute_External_CTest(RunConfig const & cfg, ProgressInfo * progress = nullptr)
		{
			ExternalCTestResult out;
			out.BuildDir = Find_CTest_Build_Dir(cfg.ExeDirOverride);
			out.BuildTreeFound = !out.BuildDir.empty();

			if (!cfg.AllowExternalCTest) {
				out.Executed = false;
				out.Passed = true;
				out.StatusLine = "External CTest: skipped (in-process test runner)";
				return(out);
			}

			char guard_env[16] = {};
			if (GetEnvironmentVariableA("OPENTS_DEVSUITE_IN_CTEST", guard_env, sizeof(guard_env)) > 0 && guard_env[0] == '1') {
				out.Executed = false;
				out.Passed = true;
				out.StatusLine = "External CTest: skipped (already inside CTest)";
				return(out);
			}

			if (!out.BuildTreeFound) {
				out.Executed = false;
				out.Passed = true;
				out.StatusLine = "External CTest: not present (standalone runtime)";
				return(out);
			}

			if (!cfg.RunExternalCTest) {
				out.Executed = false;
				out.Passed = true;
				out.StatusLine = "External CTest: build tree detected at " + out.BuildDir + " (not requested)";
				return(out);
			}

			char const * config_name = cfg.BuildConfigName;
			if (config_name == nullptr || config_name[0] == '\0') {
#ifdef _DEBUG
				config_name = "Debug";
#else
				config_name = "Release";
#endif
			}

			std::string ctest_exe = "ctest";
			char found_ctest[MAX_PATH] = {};
			if (SearchPathA(nullptr, "ctest.exe", nullptr, MAX_PATH, found_ctest, nullptr) > 0) {
				ctest_exe = found_ctest;
			} else if (std::filesystem::exists("C:\\Program Files\\CMake\\bin\\ctest.exe")) {
				ctest_exe = "C:\\Program Files\\CMake\\bin\\ctest.exe";
			}

			std::string cmd = "\"" + ctest_exe + "\" --test-dir \"" + out.BuildDir + "\" -C " + config_name + " --output-on-failure -j8";

			SECURITY_ATTRIBUTES sa{};
			sa.nLength = sizeof(sa);
			sa.bInheritHandle = TRUE;

			HANDLE read_pipe = nullptr;
			HANDLE write_pipe = nullptr;
			if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
				out.Executed = true;
				out.Passed = false;
				out.StatusLine = "External CTest: failed to create output pipe";
				return(out);
			}
			SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

			if (Is_Cancelled(cfg)) {
				out.Executed = false;
				out.Passed = false;
				out.StatusLine = "External CTest: cancelled";
				return(out);
			}

			if (progress != nullptr) {
				progress->RunningCTest = true;
				progress->ItemFinished = false;
				progress->Stage = "EXTERNAL CTEST";
				progress->CurrentItem = "Launching ctest...";
				Emit_Progress(cfg, *progress);
			}

			STARTUPINFOA si{};
			si.cb = sizeof(si);
			si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
			si.wShowWindow = SW_HIDE;
			si.hStdOutput = write_pipe;
			si.hStdError = write_pipe;

			PROCESS_INFORMATION pi{};
			double const t0 = Read_Host_Ms(cfg);
			SetEnvironmentVariableA("OPENTS_DEVSUITE_IN_CTEST", "1");
			BOOL const created = CreateProcessA(
				nullptr,
				cmd.data(),
				nullptr,
				nullptr,
				TRUE,
				CREATE_NO_WINDOW,
				nullptr,
				out.BuildDir.c_str(),
				&si,
				&pi);
			SetEnvironmentVariableA("OPENTS_DEVSUITE_IN_CTEST", nullptr);
			CloseHandle(write_pipe);

			if (!created) {
				CloseHandle(read_pipe);
				out.Executed = true;
				out.Passed = false;
				out.StatusLine = "External CTest: failed to launch ctest process";
				return(out);
			}

			std::string captured;
			std::string last_reported_line;
			bool timed_out = false;
			bool cancelled = false;
			int poll_guard = 0;
			while (true) {
				DWORD avail = 0;
				bool got_bytes = false;
				while (PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
					char chunk[4096];
					DWORD got = 0;
					if (!ReadFile(read_pipe, chunk, std::min<DWORD>(avail, sizeof(chunk)), &got, nullptr) || got == 0) {
						break;
					}
					captured.append(chunk, got);
					got_bytes = true;
				}

				if (progress != nullptr && (got_bytes || (poll_guard % 10) == 0)) {
					std::string const latest = Extract_Last_NonEmpty_Line(captured);
					if (!latest.empty() && latest != last_reported_line) {
						last_reported_line = latest;
					}
					progress->RunningCTest = true;
					progress->ItemFinished = false;
					progress->Stage = "EXTERNAL CTEST";
					progress->CurrentItem = last_reported_line.empty() ? "Running ctest..." : last_reported_line.c_str();
					Emit_Progress(cfg, *progress);
				}

				if (Is_Cancelled(cfg)) {
					cancelled = true;
					TerminateProcess(pi.hProcess, 1);
					WaitForSingleObject(pi.hProcess, 1000);
					break;
				}

				DWORD const wait_res = WaitForSingleObject(pi.hProcess, 25);
				if (wait_res == WAIT_OBJECT_0) {
					while (PeekNamedPipe(read_pipe, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
						char chunk[4096];
						DWORD got = 0;
						if (!ReadFile(read_pipe, chunk, std::min<DWORD>(avail, sizeof(chunk)), &got, nullptr) || got == 0) {
							break;
						}
						captured.append(chunk, got);
					}
					break;
				}

				poll_guard++;
				double const elapsed = Read_Host_Ms(cfg) - t0;
				if ((cfg.NowMs != nullptr && elapsed > 180000.0) || poll_guard > 7200) {
					timed_out = true;
					TerminateProcess(pi.hProcess, 1);
					WaitForSingleObject(pi.hProcess, 1000);
					break;
				}
			}

			DWORD exit_code = 1;
			GetExitCodeProcess(pi.hProcess, &exit_code);
			CloseHandle(pi.hProcess);
			CloseHandle(pi.hThread);
			CloseHandle(read_pipe);

			out.Executed = true;
			out.ElapsedMs = std::max(0.0, Read_Host_Ms(cfg) - t0);
			out.Passed = (!timed_out && !cancelled && exit_code == 0);

			// Extract summary line (e.g. "100% tests passed, 0 tests failed out of 241").
			std::istringstream iss(captured);
			std::string line;
			std::vector<std::string> tail_lines;
			std::string summary;
			while (std::getline(iss, line)) {
				if (!line.empty() && line.back() == '\r') {
					line.pop_back();
				}
				if (line.find("tests failed out of") != std::string::npos) {
					summary = line;
					int pct = 0;
					int failed = 0;
					int total = 0;
					if (std::sscanf(line.c_str(), "%d%% tests passed, %d tests failed out of %d", &pct, &failed, &total) == 3) {
						out.Total = total;
						out.FailedCount = failed;
						out.PassedCount = std::max(0, total - failed);
					}
				}
				if (!line.empty()) {
					tail_lines.push_back(line);
					if (tail_lines.size() > 16) {
						tail_lines.erase(tail_lines.begin());
					}
				}
			}

			for (std::size_t i = 0; i < tail_lines.size(); i++) {
				if (i > 0) {
					out.OutputTail += "\n";
				}
				out.OutputTail += tail_lines[i];
			}

			if (cancelled) {
				out.StatusLine = "External CTest: cancelled";
			} else if (timed_out) {
				out.StatusLine = "External CTest: TIMED OUT after 180s";
			} else if (!summary.empty()) {
				out.StatusLine = "External CTest: " + summary;
			} else {
				out.StatusLine = std::string("External CTest: exit ") + std::to_string(exit_code);
			}

			return(out);
		}


		void Write_And_Log_Report(Report & report, RunConfig const & cfg)
		{
			if (cfg.WriteReportFile) {
				std::string dir;
				if (cfg.ReportDirOverride != nullptr && cfg.ReportDirOverride[0] != '\0') {
					dir = cfg.ReportDirOverride;
				} else {
					char const * dbg_dir = Debug_Directory();
					if (dbg_dir != nullptr) {
						dir = dbg_dir;
					}
				}
				if (!dir.empty()) {
					std::error_code ec;
					std::filesystem::create_directories(dir, ec);
					std::filesystem::path const out_path = std::filesystem::path(dir) / "DEVBENCH_REPORT.TXT";
					std::ofstream file(out_path, std::ios::binary | std::ios::trunc);
					if (file.is_open()) {
						file.write(report.FormattedText.data(), static_cast<std::streamsize>(report.FormattedText.size()));
						file.close();
						report.ReportFilePath = out_path.string();
					}
				}
			}

			if (cfg.LogToDebug) {
				std::istringstream iss(report.FormattedText);
				std::string line;
				while (std::getline(iss, line)) {
					if (!line.empty() && line.back() == '\r') {
						line.pop_back();
					}
					DebugString("%s\n", line.c_str());
				}
			}
		}

	}	// namespace


	void Set_Cli_Request(int profile_filter, bool run_ctest)
	{
		CliRequested = true;
		CliProfile = profile_filter;
		CliCTest = run_ctest;
	}


	bool Has_Cli_Request(void)
	{
		return(CliRequested);
	}


	int Cli_Profile_Filter(void)
	{
		return(CliProfile);
	}


	bool Cli_Run_CTest(void)
	{
		return(CliCTest);
	}


	bool Parse_Profile_Token(char const * token, int & out_profile_filter, bool & out_ctest)
	{
		out_profile_filter = 0;
		out_ctest = false;
		if (token == nullptr || token[0] == '\0') {
			return(true);
		}

		std::string text = Upper_Trim(token);
		std::istringstream iss(text);
		std::string part;
		bool set_profile = false;
		while (std::getline(iss, part, ',')) {
			std::string const u = Upper_Trim(part.c_str());
			if (u.empty()) {
				continue;
			}
			if (u == "CTEST") {
				out_ctest = true;
				continue;
			}
			if (set_profile) {
				return(false);
			}
			if (u == "0" || u == "FULL" || u == "ALL" || u == "MATRIX") {
				out_profile_filter = 0;
			} else if (u == "1" || u == "CLEAN_LAN" || u == "CLEAN" || u == "LAN") {
				out_profile_filter = 1;
			} else if (u == "2" || u == "METRO_JITTER" || u == "METRO" || u == "JITTER") {
				out_profile_filter = 2;
			} else if (u == "3" || u == "LOSSY_WAN" || u == "LOSSY" || u == "WAN") {
				out_profile_filter = 3;
			} else if (u == "4" || u == "PING_SPIKE" || u == "SPIKE") {
				out_profile_filter = 4;
			} else if (u == "5" || u == "BLACKOUT_AND_CUT" || u == "BLACKOUT" || u == "CUT") {
				out_profile_filter = 5;
			} else if (u == "6" || u == "CMD_WRAP_BURST" || u == "WRAP" || u == "BURST") {
				out_profile_filter = 6;
			} else {
				return(false);
			}
			set_profile = true;
		}
		return(true);
	}


	std::string Find_CTest_Build_Dir(char const * exe_dir)
	{
		std::string const base_str = Resolve_Exe_Dir(exe_dir);
		if (base_str.empty()) {
			return(std::string());
		}
		std::filesystem::path base(base_str);
		std::array<std::filesystem::path, 4> const candidates = {
			base,
			base / "..",
			base / ".." / "..",
			base / ".." / ".." / "..",
		};
		std::error_code ec;
		for (std::filesystem::path const & dir : candidates) {
			if (std::filesystem::is_regular_file(dir / "CTestTestfile.cmake", ec)) {
				return(Normalize_Path_Dir(dir));
			}
		}
		return(std::string());
	}


	char const * Profile_Label(int profile_filter)
	{
		switch (profile_filter) {
			case 0: return("Full Matrix");
			case 1: return("Clean LAN");
			case 2: return("Metro Jitter");
			case 3: return("Lossy WAN");
			case 4: return("Ping Spike");
			case 5: return("Blackout & Cut");
			case 6: return("Cmd Wrap Burst");
			default: return("Invalid Profile");
		}
	}


	std::string Format_Report(Report const & report)
	{
		std::ostringstream oss;
		char buf[512];

		oss << "================================================================================\n";
		oss << "OpenTS Dev Suite & Net/Ping Simulation Report\n";
		oss << "================================================================================\n";
		std::snprintf(buf, sizeof(buf),
			"Result   : %s | Profile: %s | Contracts: %d/%d | NetSim: %d/%d | Time: %.2f ms\n",
			report.AllPassed ? "PASS" : "FAIL",
			Profile_Label(report.ProfileFilter),
			report.ContractPassed, report.ContractTotal,
			report.SimPassed, report.SimTotal,
			report.ElapsedMs);
		oss << buf;
		{
			std::array<char const *, 5> const cats = {"NET/SYNC", "LIGHT/VFX", "WEATHER", "DENSITY", "MOVEMENT"};
			oss << "Suites   : ";
			for (size_t i = 0; i < cats.size(); ++i) {
				int cp = 0;
				int ct = 0;
				for (ContractCheckResult const & c : report.Contracts) {
					if (c.Category == cats[i]) {
						ct++;
						if (c.Passed()) cp++;
					}
				}
				std::snprintf(buf, sizeof(buf), "%s%s %d/%d", i == 0 ? "" : " | ", cats[i], cp, ct);
				oss << buf;
			}
			oss << "\n";
		}
		oss << report.CTest.StatusLine << "\n";
		oss << "Visual/Stress Runner: modernization/bench/run_stress_suite.ps1 (run_isolated.ps1)\n";
		if (!report.ReportFilePath.empty()) {
			oss << "Report   : " << report.ReportFilePath << "\n";
		}

		if (!report.Contracts.empty()) {
			oss << "\n--- Contract Checks ------------------------------------------------------------\n";
			std::snprintf(buf, sizeof(buf), "%-10s %-17s %-7s %-6s %-9s %s\n",
				"CATEGORY", "MODULE", "ASSERTS", "RESULT", "TIME(MS)", "DETAIL");
			oss << buf;
			for (ContractCheckResult const & c : report.Contracts) {
				std::snprintf(buf, sizeof(buf), "%-10s %-17s %-7d %-6s %-9.2f %s\n",
					c.Category.c_str(), c.Name.c_str(), c.Assertions, c.Passed() ? "PASS" : "FAIL", c.ElapsedMs, c.Detail.c_str());
				oss << buf;
			}
		}

		if (!report.Simulations.empty()) {
			oss << "\n--- Net/Ping Simulation Metrics ------------------------------------------------\n";
			std::snprintf(buf, sizeof(buf), "%-17s %-18s %-12s %-14s %-11s %-11s %-7s %s\n",
				"SCENARIO", "TARGET", "AVG/P95 RTT", "DROP/RESEND", "MAXAHEAD", "STALL MS", "FRAMES", "RES");
			oss << buf;
			for (NetBench::ScenarioMetrics const & s : report.Simulations) {
				char rtt_col[32];
				std::snprintf(rtt_col, sizeof(rtt_col), "%d/%d ms", s.AvgRttMs, s.P95RttMs);
				char loss_col[32];
				std::snprintf(loss_col, sizeof(loss_col), "%llu/%llu",
					static_cast<unsigned long long>(s.DatagramsDropped),
					static_cast<unsigned long long>(s.DatagramsResent));
				char ahead_col[32];
				std::snprintf(ahead_col, sizeof(ahead_col), "%d->%d->%d", s.MaxAheadStart, s.MaxAheadPeak, s.MaxAheadEnd);
				char stall_col[32];
				std::snprintf(stall_col, sizeof(stall_col), "%llu (%d)",
					static_cast<unsigned long long>(s.StallMs), s.StallCount);

				std::snprintf(buf, sizeof(buf), "%-17s %-18s %-12s %-14s %-11s %-11s %-7d %s\n",
					s.Name.c_str(), s.TargetSummary.c_str(), rtt_col, loss_col, ahead_col, stall_col,
					s.FramesSimulated, s.Passed ? "PASS" : "FAIL");
				oss << buf;

				std::snprintf(buf, sizeof(buf),
					"  peers=%d/%d agree=%s min/max_rtt=%d/%dms sent=%llu bundles=%llu(parts=%llu) plain=%llu send_rate=%d cmds=%u\n",
					s.ActivePeersEnd, s.PeersTotal, s.PeersAgree ? "yes" : "no",
					s.MinRttMs, s.MaxRttMs,
					static_cast<unsigned long long>(s.DatagramsSent),
					static_cast<unsigned long long>(s.BundlesSent),
					static_cast<unsigned long long>(s.BundlePartsSent),
					static_cast<unsigned long long>(s.PlainDatagrams),
					s.FrameSendRate, s.CommandsTotal);
				oss << buf;
				if (!s.FailureDetail.empty()) {
					oss << "  detail=" << s.FailureDetail << "\n";
				}
			}
		}

		if (report.CTest.Executed && !report.CTest.OutputTail.empty()) {
			oss << "\n--- External CTest Output ------------------------------------------------------\n";
			oss << report.CTest.OutputTail << "\n";
		}

		double sim_frames = 0.0;
		for (NetBench::ScenarioMetrics const & s : report.Simulations) {
			sim_frames += static_cast<double>(s.FramesSimulated);
		}
		double const total_sec = report.ElapsedMs > 0.001 ? (report.ElapsedMs / 1000.0) : 0.0;
		double const sim_fps = total_sec > 0.0 ? (sim_frames / total_sec) : 0.0;
		std::snprintf(buf, sizeof(buf), "\nTiming: %.2f ms total | %.0f simulated frames | %.0f sim-fps\n",
			report.ElapsedMs, sim_frames, sim_fps);
		oss << buf;

		return(oss.str());
	}


	Report Run(RunConfig const & config)
	{
		double const start_ms = Read_Host_Ms(config);
		Report report;
		report.ProfileFilter = config.ProfileFilter;

		if (config.ProfileFilter < 0 || config.ProfileFilter > NetBench::PROFILE_COUNT) {
			ContractCheckResult invalid;
			invalid.Name = "CliProfile";
			invalid.Assertions = 1;
			invalid.Failures = 1;
			invalid.Detail = "Invalid NetBench profile selector";
			report.Contracts.push_back(invalid);
			report.ContractTotal = 1;
			report.AllPassed = false;
			report.ElapsedMs = std::max(0.0, Read_Host_Ms(config) - start_ms);
			report.CTest.StatusLine = "External CTest: skipped";
			report.FormattedText = Format_Report(report);
			Write_And_Log_Report(report, config);
			return(report);
		}

		struct ContractEntry {
			char const * Name;
			ContractCheckResult (*Fn)(RunConfig const &);
		};
		static ContractEntry const contract_checks[] = {
			{"CrateMath", Check_CrateMath},
			{"SunShadow", Check_SunShadow},
			{"LampPost", Check_LampPost},
			{"Spotlight", Check_Spotlight},
			{"TibGlow", Check_TibGlow},
			{"IonAurora", Check_IonAurora},
			{"VfxBudgets", Check_VfxBudgets},
			{"Atmosphere", Check_Atmosphere},
			{"MutatedLook", Check_MutatedLook},
			{"LunarAndGlide", Check_LunarAndGlide},
			{"RainDouse", Check_RainDouse},
			{"WeatherWordSea", Check_WeatherWordSea},
			{"GroupMoveDensity", Check_GroupMoveDensity},
			{"UnitIndDensity", Check_UnitIndDensity},
			{"CombatDensity", Check_CombatDensityAudio},
			{"WheeledTurn", Check_WheeledTurn},
			{"CarPath", Check_CarPath},
			{"NetTiming", Check_NetTiming},
			{"AdaptiveDelay", Check_AdaptiveDelay},
			{"NetBundle", Check_NetBundle},
			{"NetAdmission", Check_NetAdmission},
			{"NetPacket", Check_NetPacket},
			{"NetSemantic", Check_NetSemantic},
			{"NetGlobal", Check_NetGlobal},
			{"LatencyView", Check_LatencyView},
			{"ReconnectView", Check_ReconnectView},
			{"CommandCount", Check_CommandCount},
			{"DropCut", Check_DropCut},
			{"RulesMatch", Check_RulesMatch},
			{"SyncParts", Check_SyncParts},
			{"SoakPlan", Check_SoakPlan},
			{"DesyncClass", Check_DesyncClass},
		};

		int const sims_total = config.RunSimulations
			? ((config.ProfileFilter >= 1 && config.ProfileFilter <= NetBench::PROFILE_COUNT) ? 1 : NetBench::PROFILE_COUNT)
			: 0;
		bool const will_run_ctest = config.RunExternalCTest && config.AllowExternalCTest;

		ProgressInfo progress;
		progress.ContractsTotal = config.RunContracts ? static_cast<int>(std::size(contract_checks)) : 0;
		progress.SimsTotal = sims_total;
		progress.TotalSteps = progress.ContractsTotal + progress.SimsTotal + (will_run_ctest ? 1 : 0);
		progress.Stage = "STARTING";
		progress.CurrentItem = "Preparing test suite...";
		Emit_Progress(config, progress);

		if (config.RunContracts) {
			report.Contracts.reserve(std::size(contract_checks));
			for (ContractEntry const & entry : contract_checks) {
				if (Is_Cancelled(config)) {
					break;
				}
				progress.ItemFinished = false;
				progress.Stage = "CONTRACTS";
				progress.CurrentItem = entry.Name;
				Emit_Progress(config, progress);

				ContractCheckResult res = entry.Fn(config);
				bool const ok = res.Passed();
				double const item_ms = res.ElapsedMs;
				report.Contracts.push_back(std::move(res));

				progress.ContractsDone++;
				progress.CompletedSteps++;
				if (ok) progress.PassedSoFar++;
				else progress.FailedSoFar++;
				progress.ItemFinished = true;
				progress.ItemPassed = ok;
				progress.ItemElapsedMs = item_ms;
				progress.CurrentItem = report.Contracts.back().Name.c_str();
				Emit_Progress(config, progress);
			}
		}

		for (ContractCheckResult const & c : report.Contracts) {
			report.ContractTotal++;
			if (c.Passed()) {
				report.ContractPassed++;
			}
		}

		if (config.RunSimulations && !Is_Cancelled(config)) {
			int const first_profile = (config.ProfileFilter >= 1 && config.ProfileFilter <= NetBench::PROFILE_COUNT)
				? (config.ProfileFilter - 1) : 0;
			int const last_profile = (config.ProfileFilter >= 1 && config.ProfileFilter <= NetBench::PROFILE_COUNT)
				? (config.ProfileFilter - 1) : (NetBench::PROFILE_COUNT - 1);
			report.Simulations.reserve(static_cast<std::size_t>(last_profile - first_profile + 1));
			for (int i = first_profile; i <= last_profile; i++) {
				if (Is_Cancelled(config)) {
					break;
				}
				NetBench::LinkProfile const profile = NetBench::Default_Profile(static_cast<NetBench::ProfileId>(i));
				progress.ItemFinished = false;
				progress.Stage = "NET/PING SIM";
				progress.CurrentItem = profile.Name;
				Emit_Progress(config, progress);

				double const sim_t0 = Read_Host_Ms(config);
				NetBench::ScenarioMetrics metrics = NetBench::Run_Scenario(profile);
				double const sim_ms = std::max(0.0, Read_Host_Ms(config) - sim_t0);
				bool const ok = metrics.Passed;
				report.Simulations.push_back(std::move(metrics));

				progress.SimsDone++;
				progress.CompletedSteps++;
				if (ok) progress.PassedSoFar++;
				else progress.FailedSoFar++;
				progress.ItemFinished = true;
				progress.ItemPassed = ok;
				progress.ItemElapsedMs = sim_ms;
				progress.CurrentItem = report.Simulations.back().Name.c_str();
				Emit_Progress(config, progress);
			}
		}
		for (NetBench::ScenarioMetrics const & s : report.Simulations) {
			report.SimTotal++;
			if (s.Passed) {
				report.SimPassed++;
			}
		}

		report.CTest = Execute_External_CTest(config, &progress);
		if (will_run_ctest) {
			progress.RunningCTest = false;
			progress.CompletedSteps = std::min(progress.TotalSteps, progress.CompletedSteps + 1);
			progress.ItemFinished = true;
			progress.ItemPassed = report.CTest.Passed;
			progress.ItemElapsedMs = report.CTest.ElapsedMs;
			progress.Stage = "EXTERNAL CTEST";
			progress.CurrentItem = report.CTest.StatusLine.c_str();
			Emit_Progress(config, progress);
		}
		report.ElapsedMs = std::max(0.0, Read_Host_Ms(config) - start_ms);
		report.AllPassed = !Is_Cancelled(config)
			&& (report.ContractPassed == report.ContractTotal)
			&& (report.SimPassed == report.SimTotal)
			&& report.CTest.Passed;

		progress.RunningCTest = false;
		progress.ItemFinished = false;
		progress.Stage = "FINALIZING";
		progress.CurrentItem = "Writing DEVBENCH_REPORT.TXT";
		Emit_Progress(config, progress);

		report.FormattedText = Format_Report(report);
		Write_And_Log_Report(report, config);
		return(report);
	}
}
