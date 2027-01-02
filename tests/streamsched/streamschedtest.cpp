/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Engine-free predictive streaming scheduler, ModelAhead cooldown, and DrawCull edge-pop invariants.

#include "drawcull.h"
#include "modelahead.h"
#include "streamsched.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	Failures += condition ? 0 : 1;
}

}	// namespace

int main(void)
{
	using namespace StreamSched;

	// 1. Card tier classification & tier-scaled budgets (8 / 12 / 16 / 24 GB, both DXGI budgets and nominal sizes).
	{
		Check(Classify_Card_Tier(0u) == CardTier::Tier8GB
			&& Classify_Card_Tier(MiB(7168)) == CardTier::Tier8GB
			&& Classify_Card_Tier(MiB(8192)) == CardTier::Tier8GB
			&& Classify_Card_Tier(MiB(11264)) == CardTier::Tier12GB
			&& Classify_Card_Tier(MiB(12288)) == CardTier::Tier12GB
			&& Classify_Card_Tier(MiB(15360)) == CardTier::Tier16GB
			&& Classify_Card_Tier(MiB(16384)) == CardTier::Tier16GB
			&& Classify_Card_Tier(MiB(21840)) == CardTier::Tier24GB
			&& Classify_Card_Tier(MiB(24576)) == CardTier::Tier24GB,
			"Classify_Card_Tier maps 8/12/16/24 GB DXGI & nominal VRAM cleanly");

		Check(Speculative_Vram_Budget_Bytes(MiB(7168), 2160) == MiB(128)
			&& Speculative_Vram_Budget_Bytes(MiB(7168), 1080) == MiB(256)
			&& Speculative_Vram_Budget_Bytes(MiB(11264), 2160) == MiB(256)
			&& Speculative_Vram_Budget_Bytes(MiB(15360), 2160) == MiB(768)
			&& Speculative_Vram_Budget_Bytes(MiB(22301), 2160) == MiB(1536),
			"Speculative_Vram_Budget_Bytes returns 128/256/768/1536 MiB (8GB 1080p=256)");

		Check(SignSheet_Kept_Bytes(MiB(7168)) == MiB(128)
			&& SignSheet_Kept_Bytes(MiB(11264)) == MiB(192)
			&& SignSheet_Kept_Bytes(MiB(15360)) == MiB(256)
			&& SignSheet_Kept_Bytes(MiB(22301)) == MiB(384),
			"SignSheet_Kept_Bytes returns 128/192/256/384 MiB by card tier");

		Check(SignSheet_Idle_Evict_Sec(MiB(7168)) == 6.0
			&& SignSheet_Idle_Evict_Sec(MiB(11264)) == 10.0
			&& SignSheet_Idle_Evict_Sec(MiB(15360)) == 20.0
			&& SignSheet_Idle_Evict_Sec(MiB(22301)) == 60.0,
			"SignSheet_Idle_Evict_Sec returns 6/10/20/60 s by card tier");

		Check(Mesh_Vram_Budget_Bytes(MiB(7168), 2160) == MiB(1664)
			&& Mesh_Vram_Budget_Bytes(MiB(7168), 1080) == MiB(2048)
			&& Mesh_Vram_Budget_Bytes(MiB(11264), 2160) == MiB(2560)
			&& Mesh_Vram_Budget_Bytes(MiB(15360), 2160) == MiB(3840)
			&& Mesh_Vram_Budget_Bytes(MiB(22301), 2160) == MiB(6144),
			"Mesh_Vram_Budget_Bytes returns 1664/2560/3840/6144 MiB (8GB 1080p=2048)");

		Check(!Should_Prewarm_Winter(0.17f, 199)
			&& Should_Prewarm_Winter(0.18f, 0)
			&& Should_Prewarm_Winter(0.0f, 200),
			"Should_Prewarm_Winter triggers at snow >= 0.18 or sim_snow >= 200");
	}

	// 2. Strict 6-band priority ordering, isolated per-band caps, and deduplication/promotion.
	{
		Scheduler s;
		s.Set_Band_Cap(Band::P5_Idle, 4u);
		s.Set_Band_Cap(Band::P0_Visible, 4u);
		s.Set_Speculative_Cap(MiB(512));

		// Flood P5_Idle beyond its cap: must never affect P0..P4.
		for (uint64_t k = 1u; k <= 10u; ++k) {
			Request r{};
			r.Key = 1000u + k;
			r.Kind = AssetKind::Mesh;
			r.Priority = Band::P5_Idle;
			r.Score = float(k);
			r.EstVramBytes = MiB(4);
			s.Enqueue(r);
		}
		Check(s.Band_Size(Band::P5_Idle) == 4u, "isolated band cap bounds P5_Idle to 4 best entries");

		// Enqueue one entry in each of P4..P0 in reverse priority order.
		Band const order_in[5] = { Band::P4_Variant, Band::P3_Intent, Band::P2_Ring, Band::P1_Imminent, Band::P0_Visible };
		for (int i = 0; i < 5; ++i) {
			Request r{};
			r.Key = uint64_t(100 + i);
			r.Kind = AssetKind::Mesh;
			r.Priority = order_in[i];
			r.Score = 1.0f;
			r.EstVramBytes = MiB(4);
			s.Enqueue(r);
		}
		// Promote P5 entry 1004 to P1_Imminent (must deduplicate and move out of P5).
		{
			Request promo{};
			promo.Key = 1004u;
			promo.Kind = AssetKind::Mesh;
			promo.Priority = Band::P1_Imminent;
			promo.Score = 0.25f;
			promo.EstVramBytes = MiB(4);
			s.Enqueue(promo);
		}
		Check(s.Band_Size(Band::P5_Idle) == 3u && s.Band_Size(Band::P1_Imminent) == 2u,
			"promoting a queued key removes it from its lower band without duplication");

		// Attempting to re-enqueue P0 key 104 into P4 must NOT demote it.
		{
			Request demote{};
			demote.Key = 104u;
			demote.Kind = AssetKind::Mesh;
			demote.Priority = Band::P4_Variant;
			demote.Score = 5.0f;
			s.Enqueue(demote);
		}
		Check(s.Band_Size(Band::P0_Visible) == 1u && s.Band_Size(Band::P4_Variant) == 1u,
			"lower-band re-enqueue never demotes a higher-band request");

		std::vector<Band> popped_bands;
		std::vector<uint64_t> popped_keys;
		Request out{};
		while (s.Pop_Next(AssetKind::Mesh, out)) {
			popped_bands.push_back(out.Priority);
			popped_keys.push_back(out.Key);
		}
		bool strictly_non_decreasing = (popped_bands.size() == 9u);
		for (size_t i = 1u; i < popped_bands.size(); ++i) {
			if (uint8_t(popped_bands[i]) < uint8_t(popped_bands[i - 1])) {
				strictly_non_decreasing = false;
			}
		}
		Check(strictly_non_decreasing && popped_bands[0] == Band::P0_Visible
			&& popped_keys[1] == 1004u && popped_keys[2] == 103u,
			"Pop_Next drains strictly P0 -> P1 -> P2 -> P3 -> P4 -> P5 (best score first in band)");
	}

	// 3. Pre-dispatch _SpeculativeVramBytes admission: blocks P1..P5 over cap, NEVER blocks P0_Visible.
	{
		Scheduler s;
		s.Set_Speculative_Cap(MiB(128));

		Request p2a{}; p2a.Key = 1u; p2a.Kind = AssetKind::Mesh; p2a.Priority = Band::P2_Ring; p2a.EstVramBytes = MiB(80); p2a.Score = 0.1f;
		Request p2b{}; p2b.Key = 2u; p2b.Kind = AssetKind::Mesh; p2b.Priority = Band::P2_Ring; p2b.EstVramBytes = MiB(80); p2b.Score = 0.2f;
		Request p0{};  p0.Key = 3u;  p0.Kind = AssetKind::Mesh;  p0.Priority = Band::P0_Visible; p0.EstVramBytes = MiB(100); p0.Score = 0.0f;
		s.Enqueue(p2a);
		s.Enqueue(p2b);

		Request out{};
		Check(s.Pop_Next(AssetKind::Mesh, out) && out.Key == 1u && s.Speculative_In_Flight_Bytes() == MiB(80),
			"speculative pop reserves EstVramBytes within SpeculativeCapBytes");
		Check(!s.Pop_Next(AssetKind::Mesh, out),
			"second 80 MiB speculative pop is held back under 128 MiB speculative cap");

		s.Enqueue(p0);
		Check(s.Pop_Next(AssetKind::Mesh, out) && out.Key == 3u && s.Speculative_In_Flight_Bytes() == MiB(80),
			"P0_Visible always bypasses speculative cap and does not debit speculative bytes");

		s.Release_Speculative(MiB(80));
		Check(s.Pop_Next(AssetKind::Mesh, out) && out.Key == 2u && s.Speculative_In_Flight_Bytes() == MiB(80),
			"releasing speculative bytes admits the waiting P2_Ring request");
	}

	// 4. Unzoomed 1x world rect, velocity bias, imminent cone, and CameraEpoch cancellation on jump/reversal.
	{
		// 4K screen (3840x2160) zoomed 4x -> drawn TacticalRect is 960x540 at (2000, 1500).
		ViewRect const u1x = Compute_Unzoomed_1x_Rect(2000, 1500, 960, 540, 3840, 2160);
		Check(u1x.Width == 3840 && u1x.Height == 2160
			&& u1x.Center_X() == 2000 + 480 && u1x.Center_Y() == 1500 + 270,
			"Compute_Unzoomed_1x_Rect expands 4x-shrunk TacticalRect around exact center");

		Scheduler s;
		s.Set_Speculative_Cap(MiB(256));
		s.Update_Camera(1.00, 1000, 1000, 1920, 1080, 1920, 1080, 1.0f, 1.0f);
		// Pan rightward at +1200 px/sec across several frames.
		CameraSnapshot cam{};
		for (int step = 1; step <= 6; ++step) {
			cam = s.Update_Camera(1.00 + 0.05 * double(step), 1000 + 60 * step, 1000, 1920, 1080, 1920, 1080, 1.0f, 1.0f);
		}
		Check(cam.VelX > 800.0f && !cam.JumpedThisFrame && !cam.ReversedThisFrame,
			"CameraTracker tracks steady rightward pan velocity without false jump/reversal");

		int const cy = cam.Unzoomed1xView.Center_Y();
		int const ahead_x = cam.Unzoomed1xView.X + cam.Unzoomed1xView.Width + 600;
		int const behind_x = cam.Unzoomed1xView.X - 600;
		Check(Velocity_Biased_Screens_Away(ahead_x, cy, cam) < Velocity_Biased_Screens_Away(behind_x, cy, cam),
			"Velocity_Biased_Screens_Away ranks ahead-of-pan points strictly closer than trailing points");
		Check(In_Imminent_Cone(ahead_x, cy, cam) && !In_Imminent_Cone(behind_x, cy, cam),
			"In_Imminent_Cone includes forward 0-1.5 s cone and excludes trailing points");
		Check(Terrain_Tile_Score(ahead_x, cy, cam) < Terrain_Tile_Score(behind_x, cy, cam),
			"Terrain_Tile_Score prioritizes forward tiles ahead of trailing tiles");

		// Queue P0, transient P2, and persistent P3 before a camera jump.
		uint64_t const pre_epoch = s.Camera_Epoch();
		Request r_p0{}; r_p0.Key = 10u; r_p0.Kind = AssetKind::Mesh; r_p0.Priority = Band::P0_Visible; r_p0.CameraEpoch = pre_epoch;
		Request r_p2{}; r_p2.Key = 11u; r_p2.Kind = AssetKind::Mesh; r_p2.Priority = Band::P2_Ring; r_p2.CameraEpoch = pre_epoch;
		Request r_p3{}; r_p3.Key = 12u; r_p3.Kind = AssetKind::Mesh; r_p3.Priority = Band::P3_Intent; r_p3.CameraEpoch = pre_epoch; r_p3.Flags = FLAG_PERSISTENT_INTENT;
		s.Enqueue(r_p0);
		s.Enqueue(r_p2);
		s.Enqueue(r_p3);

		// Jump > 1 screen: bumps CameraEpoch, cancels transient P2, keeps P0 and persistent P3.
		CameraSnapshot const jumped = s.Update_Camera(1.35, 8000, 5000, 1920, 1080, 1920, 1080, 1.0f, 1.0f);
		Check(jumped.JumpedThisFrame && jumped.Epoch == pre_epoch + 1u
			&& s.Band_Size(Band::P0_Visible) == 1u
			&& s.Band_Size(Band::P2_Ring) == 0u
			&& s.Band_Size(Band::P3_Intent) == 1u,
			"CameraEpoch jump cancels stale speculative requests while keeping P0 and persistent intents");

		// Velocity reversal test: pan right briskly, then reverse left briskly.
		for (int step = 1; step <= 6; ++step) {
			s.Update_Camera(2.00 + 0.05 * double(step), 8000 + 40 * step, 5000, 1920, 1080, 1920, 1080, 1.0f, 1.0f);
		}
		uint64_t const before_rev = s.Camera_Epoch();
		CameraSnapshot const rev = s.Update_Camera(2.35, 8000 + 240 - 40, 5000, 1920, 1080, 1920, 1080, 1.0f, 1.0f);
		Check(rev.ReversedThisFrame && rev.Epoch == before_rev + 1u,
			"CameraTracker advances CameraEpoch on sharp velocity reversal");
	}

	// 5. HoverDebouncer (>= 160 ms debounce) and Focus/Type intent expiration.
	{
		HoverDebouncer hd;
		Check(!hd.Update(42u, true, 10.00) && !hd.Just_Triggered(), "hover does not trigger immediately at t=0");
		Check(!hd.Update(42u, true, 10.15) && !hd.Just_Triggered(), "hover does not trigger before 160 ms (t=150 ms)");
		Check(hd.Update(42u, true, 10.16) && hd.Just_Triggered(), "hover triggers cleanly at >= 160 ms");
		Check(hd.Update(42u, true, 10.30) && !hd.Just_Triggered(), "sustained hover stays ready without re-firing edge");
		Check(!hd.Update(99u, true, 10.35), "switching hover key resets debounce timer immediately");
		Check(hd.Update(99u, true, 10.52) && hd.Just_Triggered(), "new hover key triggers after its own 160 ms dwell");
		Check(!hd.Update(0u, false, 10.60), "leaving hover target clears debouncer");

		Scheduler s;
		s.Note_Focus_Intent(1u, 500, 600, Band::P3_Intent, 10.0, 1.0);
		s.Note_Type_Intent(IntentDomain::Building, 7, "GAPOWR", Band::P1_Imminent, 10.0, 1.0);
		Check(s.Focus_Intents().size() == 1u && s.Type_Intents().size() == 1u, "focus and type intents register cleanly");
		s.Prune_Expired_Intents(11.5);
		Check(s.Focus_Intents().empty() && s.Type_Intents().empty(), "expired focus and type intents prune cleanly");
	}

	// 6. ModelAhead::Round::Go_On backpressure cooldown (prevents every-frame spin-restart on hurry).
	{
		ModelAhead::Round r;
		r.Begin(10.0, 0, 0, 1920, 1080);
		r.Add(0, 1, 0.5f, false, false);
		r.Add(1, 2, 3.0f, false, false);
		r.Arrange();
		r.Go_On([](ModelAhead::Spot const & s) { return s.Away <= ModelAhead::REACH; });
		Check(!r.Is_Due(10.02, 0, 0, 1920, 1080, true) && !r.Is_Due(10.20, 0, 0, 1920, 1080, true),
			"ModelAhead::Round::Go_On early stop suppresses hurry spin-restart until PAUSE");
		Check(r.Is_Due(10.26, 0, 0, 1920, 1080, true),
			"ModelAhead::Round restarts cleanly once PAUSE elapses");
		Check(r.Is_Due(10.02, 600, 0, 1920, 1080, false),
			"ModelAhead::Round still restarts immediately on camera jump > JUMP");
	}

	// 7. DrawCull edge-pop invariants (DropPod 173px AGL, aircraft water reflection, tall RTTI_ANIM, building light margin).
	{
		int const W = 1920;
		int const H = 1080;
		// DropPod descending at py = -173 (above top edge, 173 px AGL): Edge_Zone_Box would have pre-culled it at -144,
		// while Overlaps_View_X + Mobile_Box(..., 173) keeps it cleanly!
		Check(!DrawCull::Overlaps_View(DrawCull::Edge_Zone_Box(500, -173, 0), W, H)
			&& DrawCull::Overlaps_View_X(DrawCull::Edge_Zone_Box(500, -173, 0), W)
			&& DrawCull::Overlaps_View(DrawCull::Mobile_Box(500, -173, DrawCull::MOBILE_INFANTRY, 173, false, false, 0), W, H),
			"DropPod at -173 px with 173 px AGL survives horizontal Edge_Zone_Box + Mobile_Box");
		// High-altitude aircraft at py = -320 with agl = 220 px reflecting on water (2*220 + 160 = 600 px downward).
		Check(DrawCull::Overlaps_View_X(DrawCull::Edge_Zone_Box(800, -320, DrawCull::DOGFIGHT_PAD_PX), W)
			&& DrawCull::Overlaps_View(DrawCull::Mobile_Box(800, -320, DrawCull::MOBILE_AIRCRAFT, 220, true, false, DrawCull::DOGFIGHT_PAD_PX), W, H),
			"high-altitude aircraft water reflection above top edge is kept");
		// Tall RTTI_ANIM anchored at py = H + 260 (would have clipped at +144 in Edge_Zone_Box).
		Check(!DrawCull::Overlaps_View(DrawCull::Edge_Zone_Box(700, H + 260, 0), W, H)
			&& DrawCull::Overlaps_View(DrawCull::Anim_Box(700, H + 260, 128, 320, 0), W, H)
			&& !DrawCull::Overlaps_View(DrawCull::Anim_Box(700, H + 700, 128, 320, 0), W, H),
			"Anim_Box preserves tall animations past -144 px while still culling far off-screen anims");
		// Off-edge 3D building dynamic ground light margin.
		Check(DrawCull::Overlaps_View(DrawCull::Building_Light_Box(-300, 400), W, H)
			&& !DrawCull::Overlaps_View(DrawCull::Building_Light_Box(-500, 400), W, H),
			"Building_Light_Box keeps off-edge dynamic ground lights alive within reach margin");
	}

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
