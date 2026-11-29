// ============================================================================
// OpenTS Modernization - 4-Tab Sidebar & Tactical HUD
// File: tabbed_sidebar_hud.hpp
// ============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <array>
#include <span>

namespace opents::subsystems {

enum class SidebarTab : uint8_t {
    Structures = 0, // Hotkey: Q
    Infantry,       // Hotkey: W
    Vehicles,       // Hotkey: E
    SupportWeapons, // Hotkey: R
    Count
};

struct CameoItem {
    uint32_t    item_id{0};
    SidebarTab  tab{SidebarTab::Structures};
    std::string ininame;
    uint32_t    cost{0};
    uint32_t    build_time_frames{0};
    uint32_t    progress_frames{0};
    uint8_t     queue_count{0}; // Up to 30 queued
    bool        is_available{true};
    bool        is_ready{false};
    bool        is_holding{false};
};

struct TacticalBeacon {
    uint32_t    beacon_id{0};
    int16_t     cell_x{0};
    int16_t     cell_y{0};
    uint8_t     owner_house_id{0};
    uint32_t    remaining_duration_frames{0};
    std::string label;
};

class TabbedSidebarHud {
public:
    TabbedSidebarHud() = default;

    void SetActiveTab(SidebarTab tab) noexcept { active_tab_ = tab; }
    [[nodiscard]] SidebarTab GetActiveTab() const noexcept { return active_tab_; }

    void SetMaxQueueLimit(uint8_t limit) noexcept { max_queue_limit_ = limit; }
    [[nodiscard]] uint8_t GetMaxQueueLimit() const noexcept { return max_queue_limit_; }

    // Production queue management
    bool QueueItem(uint32_t item_id);
    bool DequeueItem(uint32_t item_id);
    void CancelProduction(uint32_t item_id);

    // Beacons
    void PlaceBeacon(int16_t cx, int16_t cy, uint8_t house_id, const std::string& label, uint32_t duration_frames = 300);
    void UpdateBeacons();

    void RegisterCameo(CameoItem item);
    [[nodiscard]] std::span<const CameoItem> GetCameosForTab(SidebarTab tab) const;
    [[nodiscard]] std::span<const TacticalBeacon> GetActiveBeacons() const noexcept { return beacons_; }

private:
    SidebarTab active_tab_{SidebarTab::Structures};
    uint8_t    max_queue_limit_{30}; // Expands vanilla 5 to RA2/YR 30
    std::vector<CameoItem> cameos_;
    std::vector<TacticalBeacon> beacons_;
};

} // namespace opents::subsystems
