// ============================================================================
// OpenTS Modernization - Locomotion & Pathfinding Unit Test Suite
// File: test_locomotion.cpp
// ============================================================================

#include "opents/subsystems/locomotion_upgrades.hpp"

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <vector>
#include <unordered_map>

using namespace opents::subsystems;

namespace {

int g_Passes = 0;
int g_Failures = 0;

void Check(bool condition, const char* message) {
    if (condition) {
        ++g_Passes;
        std::printf("  [PASS] %s\n", message);
    } else {
        ++g_Failures;
        std::fprintf(stderr, "  [FAIL] %s\n", message);
    }
}

// ============================================================================
// Test 1: ContinuousDestinationCheck
// ============================================================================
void Test_ContinuousDestinationCheck() {
    std::printf("\n--- Test 1: ContinuousDestinationCheck ---\n");

    // 1.1 Modern Mode: Tracking moving target without losing queued waypoints
    {
        ContinuousDestinationTracker tracker;
        tracker.SetEnabled(true);

        // Initial target entity 101 at cell (10, 10)
        QueuedMovementOrder primary_order{
            .order_id = 1,
            .target_cell = CellCoord{10, 10},
            .target_entity_id = 101,
            .is_waypoint = false
        };
        tracker.SetInitialOrder(primary_order);

        // Queue subsequent waypoints (Shift-click patrol / route orders)
        tracker.EnqueueOrder(QueuedMovementOrder{2, CellCoord{20, 20}, 0, true});
        tracker.EnqueueOrder(QueuedMovementOrder{3, CellCoord{30, 20}, 0, true});
        tracker.EnqueueOrder(QueuedMovementOrder{4, CellCoord{10, 10}, 0, true});

        Check(tracker.GetQueuedOrderCount() == 3, "Modern: 3 pending waypoints queued behind primary target");

        std::unordered_map<uint32_t, CellCoord> live_entities;
        live_entities[101] = CellCoord{10, 10};

        // Unit at (0, 0), moving towards target
        tracker.StepSimulation(live_entities, CellCoord{2, 2});
        Check(tracker.GetActiveOrder().has_value() && tracker.GetActiveOrder()->target_cell == CellCoord{10, 10},
              "Modern: Active destination remains (10, 10)");

        // Target entity moves from (10, 10) to (12, 14)
        live_entities[101] = CellCoord{12, 14};
        tracker.StepSimulation(live_entities, CellCoord{5, 5});

        Check(tracker.GetActiveOrder().has_value() && tracker.GetActiveOrder()->target_cell == CellCoord{12, 14},
              "Modern: Active destination dynamically updated to (12, 14) following moving entity");
        Check(tracker.GetDestinationReevaluationCount() >= 1,
              "Modern: Destination reevaluation count registered");
        Check(tracker.GetQueuedOrderCount() == 3,
              "Modern: Queued waypoints strictly preserved during target re-evaluation");
        Check(tracker.WereQueuedOrdersPreserved(),
              "Modern: Orders preserved flag is true");

        // Unit arrives at target entity's new position (12, 14)
        tracker.StepSimulation(live_entities, CellCoord{12, 14});
        Check(tracker.GetCompletedWaypointsCount() == 1,
              "Modern: First mission completed upon arriving at dynamic target");
        Check(tracker.GetActiveOrder().has_value() && tracker.GetActiveOrder()->target_cell == CellCoord{20, 20},
              "Modern: Smoothly advanced to queued waypoint #2 (20, 20)");
        Check(tracker.GetQueuedOrderCount() == 2,
              "Modern: Remaining queued count is now 2");
    }

    // 1.2 Purist Mode: Classic TS behavior (queued orders dropped during destination update)
    {
        ContinuousDestinationTracker tracker;
        tracker.SetEnabled(false); // Purist

        QueuedMovementOrder primary_order{1, CellCoord{10, 10}, 101, false};
        tracker.SetInitialOrder(primary_order);
        tracker.EnqueueOrder(QueuedMovementOrder{2, CellCoord{20, 20}, 0, true});

        std::unordered_map<uint32_t, CellCoord> live_entities;
        live_entities[101] = CellCoord{15, 15}; // Target moved

        tracker.StepSimulation(live_entities, CellCoord{2, 2});
        Check(!tracker.WereQueuedOrdersPreserved(),
              "Purist: Queued orders clobbered by vanilla destination check bug");
        Check(tracker.GetQueuedOrderCount() == 0,
              "Purist: Pending queue wiped to 0");
    }
}

// ============================================================================
// Test 2: InstantStraightTrackStop
// ============================================================================
void Test_InstantStraightTrackStop() {
    std::printf("\n--- Test 2: InstantStraightTrackStop ---\n");

    // 2.1 Modern Mode: Straight track instant stop without gliding overshoot
    {
        DriveTrackStopController controller;
        controller.SetEnabled(true);

        // Start straight track from cell (5, 5) heading to (6, 5)
        controller.StartTrack(
            DriveTrackType::Straight,
            0, // Track 0 (Straight)
            16, // 16 track points
            32, // 32 leptons/frame speed
            CellCoord{5, 5},
            CellCoord{6, 5}
        );

        Check(controller.IsDriving(), "Drive: Unit is driving on straight track");
        controller.AdvanceTrackProgress(4); // Advance 4 steps along track
        Check(controller.GetTrackIndex() == 4, "Drive: Advanced 4 steps");

        // Player presses 'S' (stop) or triggers ReadyToNextMission
        const int32_t overshoot = controller.HandleReadyToNextMissionStop();
        Check(!controller.IsDriving(), "Modern: Driving stopped immediately");
        Check(controller.GetSpeed() == 0, "Modern: Speed zeroed immediately");
        Check(overshoot == 0, "Modern: Zero leptons gliding overshoot on straight track");
        Check(controller.GetLastOvershootLeptons() == 0, "Modern: Controller records 0 overshoot leptons");
    }

    // 2.2 Purist Mode: Gliding overshoot occurs
    {
        DriveTrackStopController controller;
        controller.SetEnabled(false); // Purist mode

        controller.StartTrack(
            DriveTrackType::Straight,
            0,
            16,
            32,
            CellCoord{5, 5},
            CellCoord{6, 5}
        );
        controller.AdvanceTrackProgress(4);

        const int32_t overshoot = controller.HandleReadyToNextMissionStop();
        Check(!controller.IsDriving(), "Purist: Vehicle eventually stops");
        Check(overshoot > 0, "Purist: Gliding overshoot > 0 leptons (reproduces stock TS glide bug)");
        Check(controller.GetLastOvershootLeptons() > 0, "Purist: Non-zero overshoot recorded");
    }

    // 2.3 Non-straight track (turns)
    {
        DriveTrackStopController controller;
        controller.SetEnabled(true);
        controller.StartTrack(DriveTrackType::Turn90, 1, 16, 24, CellCoord{5, 5}, CellCoord{5, 6});
        controller.AdvanceTrackProgress(6);

        const int32_t overshoot = controller.HandleReadyToNextMissionStop();
        Check(overshoot == 0, "Modern: Turn track stops without uncontrolled straight overshoot");
    }
}

// ============================================================================
// Test 3: BlockagePathDelay
// ============================================================================
void Test_BlockagePathDelay() {
    std::printf("\n--- Test 3: BlockagePathDelay ---\n");

    // 3.1 Modern Mode: 15 frames retry delay
    {
        BlockagePathDelayController controller(kModernBlockagePathDelay); // 15 frames
        Check(controller.GetConfiguredDelay() == 15, "Modern: Configured blockage delay is 15 frames");

        controller.OnBlockageEncountered();
        Check(controller.IsPathingAroundBlockage(), "Modern: Unit enters blockage pathing state");
        Check(controller.GetRemainingDelayFrames() == 15, "Modern: 15 frames remaining initially");
        Check(!controller.ShouldRetryPath(), "Modern: Cannot retry immediately");

        // Tick 14 frames
        for (int i = 0; i < 14; ++i) {
            controller.Tick();
        }
        Check(controller.GetRemainingDelayFrames() == 1, "Modern: 1 frame remaining after 14 ticks");
        Check(!controller.ShouldRetryPath(), "Modern: Still waiting on tick 14");

        // Tick 15th frame
        controller.Tick();
        Check(controller.GetRemainingDelayFrames() == 0, "Modern: Delay reached 0 frames");
        Check(controller.ShouldRetryPath(), "Modern: Ready to retry path on frame 15 (1.0 sec @ 15fps)");

        controller.OnPathRetryStarted();
        Check(!controller.IsPathingAroundBlockage(), "Modern: Blockage cleared upon retry");
        Check(controller.GetTotalRetriesTriggered() == 1, "Modern: 1 retry recorded");
    }

    // 3.2 Purist Mode: 60 frames retry delay (4x slower)
    {
        BlockagePathDelayController controller(kPuristBlockagePathDelay); // 60 frames
        Check(controller.GetConfiguredDelay() == 60, "Purist: Configured blockage delay is 60 frames");

        controller.OnBlockageEncountered();
        for (int i = 0; i < 15; ++i) {
            controller.Tick();
        }
        Check(!controller.ShouldRetryPath(), "Purist: Frame 15 does NOT trigger retry in Purist mode");
        Check(controller.GetRemainingDelayFrames() == 45, "Purist: 45 frames still remaining");

        // Fast forward remaining 45 ticks
        for (int i = 0; i < 45; ++i) {
            controller.Tick();
        }
        Check(controller.ShouldRetryPath(), "Purist: Finally ready to retry on frame 60 (4.0 sec @ 15fps)");
    }
}

// ============================================================================
// Test 4: BalloonHoverPathingFix
// ============================================================================
void Test_BalloonHoverPathingFix() {
    std::printf("\n--- Test 4: BalloonHoverPathingFix ---\n");

    // 4.1 Modern Mode: Bridge pillar and cliff edge avoidance
    {
        BalloonHoverNavigator nav;
        nav.SetEnabled(true);

        const TerrainCellInfo water_tile{TerrainTileKind::Water, 0, false, false};
        const TerrainCellInfo shore_tile{TerrainTileKind::Shore, 0, false, false};
        const TerrainCellInfo ground_tile{TerrainTileKind::ClearGround, 0, false, false};
        const TerrainCellInfo bridge_pillar_tile{TerrainTileKind::BridgePillar, 0, true, true};
        const TerrainCellInfo cliff_edge_tile{TerrainTileKind::CliffEdge, 2, false, false}; // Sheer height drop of 2

        Check(nav.CanHoverTraverse(CellCoord{0, 0}, CellCoord{0, 1}, water_tile, shore_tile),
              "Modern: Water-to-shore transition is valid");
        Check(nav.CanHoverTraverse(CellCoord{0, 1}, CellCoord{0, 2}, shore_tile, ground_tile),
              "Modern: Shore-to-ground transition is valid");

        // Bridge pillar clearance check
        Check(!nav.CanHoverTraverse(CellCoord{5, 5}, CellCoord{5, 6}, water_tile, bridge_pillar_tile),
              "Modern: Bridge pillar is marked IMPASSABLE (prevents hovercraft trapping under bridges)");

        // Cliff edge clearance check
        Check(!nav.CanHoverTraverse(CellCoord{10, 10}, CellCoord{10, 11}, ground_tile, cliff_edge_tile),
              "Modern: Sheer cliff edge is marked IMPASSABLE (prevents cliff fall deadlocks)");
    }

    // 4.2 Purist Mode: Classic bugged clearance checks
    {
        BalloonHoverNavigator nav;
        nav.SetEnabled(false); // Purist

        const TerrainCellInfo water_tile{TerrainTileKind::Water, 0, false, false};
        const TerrainCellInfo bridge_pillar_tile{TerrainTileKind::BridgePillar, 0, true, true};
        const TerrainCellInfo ground_tile{TerrainTileKind::ClearGround, 0, false, false};
        const TerrainCellInfo cliff_edge_tile{TerrainTileKind::CliffEdge, 2, false, false};

        Check(nav.CanHoverTraverse(CellCoord{5, 5}, CellCoord{5, 6}, water_tile, bridge_pillar_tile),
              "Purist: Buggy check allows driving directly into bridge pillar (causes traffic jams)");
        Check(nav.CanHoverTraverse(CellCoord{10, 10}, CellCoord{10, 11}, ground_tile, cliff_edge_tile),
              "Purist: Buggy check allows pathing off sheer cliff edge");
    }

    // 4.3 Group navigation detour around bridge pillar
    {
        BalloonHoverNavigator nav;
        nav.SetEnabled(true);

        std::unordered_map<CellCoord, TerrainCellInfo, CellCoordHash> map_tiles;
        // Create 5x5 river corridor with bridge pillar at (2, 2)
        for (int y = 0; y < 5; ++y) {
            for (int x = 0; x < 5; ++x) {
                map_tiles[CellCoord{x, y}] = TerrainCellInfo{TerrainTileKind::Water, 0, false, false};
            }
        }
        map_tiles[CellCoord{2, 2}] = TerrainCellInfo{TerrainTileKind::BridgePillar, 0, true, true};

        std::vector<CellCoord> friendly_hovers = { CellCoord{2, 1} }; // Friendly hover unit congesting (2, 1)

        auto path = nav.PlanHoverDetourAroundObstacle(CellCoord{2, 0}, CellCoord{2, 4}, map_tiles, friendly_hovers);
        Check(!path.empty(), "Modern: Hover detour successfully computed around pillar and friendly unit");

        bool path_hit_pillar = false;
        for (const auto& step : path) {
            if (step == CellCoord{2, 2}) {
                path_hit_pillar = true;
                break;
            }
        }
        Check(!path_hit_pillar, "Modern: Detour path never enters bridge pillar (2, 2)");
    }
}

// ============================================================================
// Test 5: FixPiggybackState
// ============================================================================
void Test_FixPiggybackState() {
    std::printf("\n--- Test 5: FixPiggybackState ---\n");

    // 5.1 Modern Mode: Magnetron lift unoccupies source cell and restores Power_On
    {
        PiggybackStateManager mgr;
        mgr.SetEnabled(true);

        const uint32_t titan_id = 42;
        const CellCoord source_cell{12, 15};
        const CellCoord drop_cell{18, 20};

        mgr.RegisterUnit(titan_id, source_cell);
        Check(mgr.IsCellOccupied(source_cell), "Piggyback: Source cell initially occupied");
        Check(mgr.IsUnitPowered(titan_id), "Piggyback: Unit initially powered");

        // Magnetron lifts unit into the air
        mgr.BeginPiggybackLift(titan_id, PiggybackLiftSource::MagnetronBeam);
        Check(!mgr.IsCellOccupied(source_cell),
              "Modern: Source cell immediately UNOCCUPIED on lift (no ghost cell bug!)");
        Check(!mgr.HasGhostCellBugOccurred(source_cell),
              "Modern: Ghost cell flag is clean");

        // Unit drops onto target cell (Magnetron release or Chrono touchdown)
        mgr.EndPiggybackDrop(titan_id, drop_cell);
        Check(mgr.IsCellOccupied(drop_cell),
              "Modern: Landing cell cleanly occupied");
        Check(!mgr.IsCellOccupied(source_cell),
              "Modern: Source cell remains free for other traffic");
        Check(mgr.IsUnitPowered(titan_id),
              "Modern: Power_On restored after piggyback ends");
        Check(mgr.IsUnitLocomotorUnlocked(titan_id),
              "Modern: Locomotor unlocked and fully operational");
    }

    // 5.2 Purist Mode: Chrono/Magnetron leaves ghost cell bug and unpowered locomotor
    {
        PiggybackStateManager mgr;
        mgr.SetEnabled(false); // Purist

        const uint32_t tank_id = 77;
        const CellCoord source_cell{8, 8};
        const CellCoord drop_cell{14, 14};

        mgr.RegisterUnit(tank_id, source_cell);
        mgr.BeginPiggybackLift(tank_id, PiggybackLiftSource::ChronosphereWarp);

        Check(mgr.IsCellOccupied(source_cell),
              "Purist: Source cell falsely remains marked OCCUPIED (GHOST CELL BUG)");
        Check(mgr.HasGhostCellBugOccurred(source_cell),
              "Purist: Ghost cell bug detected on source cell");

        mgr.EndPiggybackDrop(tank_id, drop_cell);
        Check(!mgr.IsUnitPowered(tank_id),
              "Purist: Power_On not properly restored (unpowered unit bug in purist)");
    }
}

// ============================================================================
// Test 6: PreserveGlideOnFire
// ============================================================================
void Test_PreserveGlideOnFire() {
    std::printf("\n--- Test 6: PreserveGlideOnFire ---\n");

    // 6.1 Modern Mode: Hover MLRS preserves glide momentum while launching missiles
    {
        HoverGlideController glide;
        glide.SetEnabled(true);

        // Cruising east at 64 leptons/tick
        glide.SetPosition(1000, 1000);
        glide.SetVelocity(64, 0);
        Check(glide.GetScalarSpeed() == 64, "Glide: Initial cruising speed is 64 leptons/tick");

        // Hover MLRS acquires target and fires weapon
        glide.OnFireAtTarget(CellCoord{20, 20});
        Check(glide.IsFiring(), "Glide: Hover MLRS is firing weapon");
        Check(glide.GetVelocityX() == 64, "Modern: Velocity vector preserved on fire");

        // Simulate 4 frames of glide-kiting during missile salvo
        for (int f = 0; f < 4; ++f) {
            glide.Tick();
        }

        Check(glide.GetPositionX() > 1000, "Modern: Unit drifted forward while firing");
        Check(glide.GetGlidedDistanceWhileFiring() > 100,
              "Modern: Significant distance glided while actively firing (>100 leptons)");
        Check(glide.GetVelocityX() > 0, "Modern: Momentum decays smoothly via aerodynamic damping");
    }

    // 6.2 Purist Mode: Classic dead stop on fire
    {
        HoverGlideController glide;
        glide.SetEnabled(false); // Purist

        glide.SetPosition(1000, 1000);
        glide.SetVelocity(64, 0);

        glide.OnFireAtTarget(CellCoord{20, 20});
        Check(glide.GetVelocityX() == 0 && glide.GetVelocityY() == 0,
              "Purist: Speed instantly killed to 0 on fire (Stock TS Stop() called)");

        for (int f = 0; f < 4; ++f) {
            glide.Tick();
        }
        Check(glide.GetGlidedDistanceWhileFiring() == 0,
              "Purist: Glided distance is 0 leptons (dead stop)");
        Check(glide.GetPositionX() == 1000,
              "Purist: Unit position frozen in place while firing");
    }
}

// ============================================================================
// Test 7: Unified LocomotionUpgradesSubsystem Coordination
// ============================================================================
void Test_UnifiedSubsystemCoordinator() {
    std::printf("\n--- Test 7: Unified LocomotionUpgradesSubsystem ---\n");

    LocomotionUpgradesSubsystem modern_subsystem(LocomotionUpgradesConfig::ModernDefaults());
    Check(modern_subsystem.GetConfig().continuous_destination_check, "Config: ContinuousDestinationCheck enabled");
    Check(modern_subsystem.GetConfig().instant_straight_track_stop,  "Config: InstantStraightTrackStop enabled");
    Check(modern_subsystem.GetConfig().blockage_path_delay == 15,    "Config: BlockagePathDelay is 15");
    Check(modern_subsystem.GetConfig().balloon_hover_pathing_fix,    "Config: BalloonHoverPathingFix enabled");
    Check(modern_subsystem.GetConfig().fix_piggyback_state,          "Config: FixPiggybackState enabled");
    Check(modern_subsystem.GetConfig().preserve_glide_on_fire,       "Config: PreserveGlideOnFire enabled");

    // Switch to Purist defaults
    modern_subsystem.ApplyConfig(LocomotionUpgradesConfig::PuristDefaults());
    Check(!modern_subsystem.GetConfig().continuous_destination_check, "Config: Switched to Purist destination check");
    Check(modern_subsystem.GetConfig().blockage_path_delay == 60,     "Config: Switched to Purist blockage delay (60)");
    Check(!modern_subsystem.GetConfig().preserve_glide_on_fire,        "Config: Switched to Purist glide stop");
}

} // namespace

int main() {
    std::printf("============================================================\n");
    std::printf("OpenTS Modernization: Locomotion & Pathfinding Upgrade Suite\n");
    std::printf("============================================================\n");

    Test_ContinuousDestinationCheck();
    Test_InstantStraightTrackStop();
    Test_BlockagePathDelay();
    Test_BalloonHoverPathingFix();
    Test_FixPiggybackState();
    Test_PreserveGlideOnFire();
    Test_UnifiedSubsystemCoordinator();

    std::printf("\n============================================================\n");
    std::printf("Locomotion Suite Results: %d Passed, %d Failed\n", g_Passes, g_Failures);
    std::printf("============================================================\n");

    return (g_Failures == 0) ? 0 : 1;
}
