// ============================================================================
// OpenTS Modernization - 4-Tab Sidebar & Tactical HUD
// File: tabbed_sidebar_hud.cpp
// ============================================================================

#include "opents/subsystems/tabbed_sidebar_hud.hpp"

#include <algorithm>

namespace opents::subsystems {

bool TabbedSidebarHud::QueueItem(uint32_t item_id) {
    auto it = std::find_if(cameos_.begin(), cameos_.end(), [item_id](const CameoItem& c) {
        return c.item_id == item_id;
    });

    if (it == cameos_.end() || !it->is_available) {
        return false;
    }

    if (it->queue_count >= max_queue_limit_) {
        return false; // Queue limit reached (e.g. 30 units)
    }

    ++it->queue_count;
    return true;
}

bool TabbedSidebarHud::DequeueItem(uint32_t item_id) {
    auto it = std::find_if(cameos_.begin(), cameos_.end(), [item_id](const CameoItem& c) {
        return c.item_id == item_id;
    });

    if (it == cameos_.end() || it->queue_count == 0) {
        return false;
    }

    --it->queue_count;
    if (it->queue_count == 0) {
        it->progress_frames = 0;
        it->is_ready = false;
        it->is_holding = false;
    }
    return true;
}

void TabbedSidebarHud::CancelProduction(uint32_t item_id) {
    auto it = std::find_if(cameos_.begin(), cameos_.end(), [item_id](const CameoItem& c) {
        return c.item_id == item_id;
    });

    if (it != cameos_.end()) {
        it->queue_count = 0;
        it->progress_frames = 0;
        it->is_ready = false;
        it->is_holding = false;
    }
}

void TabbedSidebarHud::PlaceBeacon(
    int16_t cx,
    int16_t cy,
    uint8_t house_id,
    const std::string& label,
    uint32_t duration_frames)
{
    static uint32_t s_beacon_counter = 1;
    TacticalBeacon beacon{};
    beacon.beacon_id = s_beacon_counter++;
    beacon.cell_x = cx;
    beacon.cell_y = cy;
    beacon.owner_house_id = house_id;
    beacon.remaining_duration_frames = duration_frames;
    beacon.label = label;
    beacons_.push_back(std::move(beacon));
}

void TabbedSidebarHud::UpdateBeacons() {
    for (auto& b : beacons_) {
        if (b.remaining_duration_frames > 0) {
            --b.remaining_duration_frames;
        }
    }

    std::erase_if(beacons_, [](const TacticalBeacon& b) {
        return b.remaining_duration_frames == 0;
    });
}

void TabbedSidebarHud::RegisterCameo(CameoItem item) {
    auto it = std::find_if(cameos_.begin(), cameos_.end(), [id = item.item_id](const CameoItem& c) {
        return c.item_id == id;
    });

    if (it != cameos_.end()) {
        *it = std::move(item);
    } else {
        cameos_.push_back(std::move(item));
    }

    // Preserve tab grouping so GetCameosForTab returns a valid contiguous span
    std::stable_sort(cameos_.begin(), cameos_.end(), [](const CameoItem& a, const CameoItem& b) {
        return static_cast<uint8_t>(a.tab) < static_cast<uint8_t>(b.tab);
    });
}

std::span<const CameoItem> TabbedSidebarHud::GetCameosForTab(SidebarTab tab) const {
    auto first = std::find_if(cameos_.begin(), cameos_.end(), [tab](const CameoItem& c) {
        return c.tab == tab;
    });

    if (first == cameos_.end()) {
        return {};
    }

    auto last = std::find_if(first, cameos_.end(), [tab](const CameoItem& c) {
        return c.tab != tab;
    });

    const size_t count = static_cast<size_t>(std::distance(first, last));
    return std::span<const CameoItem>(&(*first), count);
}

} // namespace opents::subsystems
