// ============================================================================
// OpenTS Modernization - Clustered Lighting Bridge & Light Harvester
// File: clustered_lighting_bridge.cpp
// ============================================================================

#include "opents/subsystems/clustered_lighting_bridge.hpp"

#include <algorithm>
#include <cmath>

namespace opents::subsystems {

void ClusteredLightingBridge::Initialize(uint32_t viewport_w, uint32_t viewport_h) {
    viewport_w_ = (viewport_w > 0) ? viewport_w : 1920;
    viewport_h_ = (viewport_h > 0) ? viewport_h : 1080;

    cluster_grid_.assign(kClusterDimX * kClusterDimY * kClusterDimZ, ClusterCell{});
    active_lights_.clear();
    is_ion_storm_ = false;
    ion_ambient_ = 0.35f;
    ambient_rgb_ = {0.8f, 0.8f, 0.8f, 1.0f};
}

void ClusteredLightingBridge::SetAmbientLighting(float red, float green, float blue, float map_ambient_factor) noexcept {
    const float factor = std::max(0.0f, map_ambient_factor);
    ambient_rgb_[0] = red * factor;
    ambient_rgb_[1] = green * factor;
    ambient_rgb_[2] = blue * factor;
    ambient_rgb_[3] = 1.0f;
}

void ClusteredLightingBridge::SetIonStormActive(
    bool active,
    float ion_ambient,
    float tint_r,
    float tint_g,
    float tint_b) noexcept
{
    is_ion_storm_ = active;
    ion_ambient_ = ion_ambient;
    if (active) {
        ambient_rgb_[0] = tint_r * ion_ambient;
        ambient_rgb_[1] = tint_g * ion_ambient;
        ambient_rgb_[2] = tint_b * ion_ambient;
        ambient_rgb_[3] = 1.0f;
    }
}

bool ClusteredLightingBridge::AddPointLight(
    const gfx::ClusteredPointLightGpu& light,
    LightSourceType type,
    float duration_seconds)
{
    if (active_lights_.size() >= kMaxSceneLights) {
        return false;
    }

    ScenePointLight item{};
    item.gpu_data = light;
    item.source_type = type;
    item.lifetime_remaining = duration_seconds;
    item.is_active = true;

    // Negative stealth light support: stealth darkness voids absorb ambient light
    if (type == LightSourceType::StealthDarknessVoid && item.gpu_data.intensity > 0.0f) {
        item.gpu_data.intensity = -item.gpu_data.intensity;
    }

    active_lights_.push_back(item);
    return true;
}

void ClusteredLightingBridge::ClearTransientLights() noexcept {
    // Everything except persistent building lamps is re-harvested each frame,
    // Tiberium emissive included; keeping those let the list fill to kMaxSceneLights.
    std::erase_if(active_lights_, [](const ScenePointLight& light) {
        return !light.is_active ||
               light.source_type != LightSourceType::BuildingLamp ||
               light.lifetime_remaining > 0.0f;
    });
}

void ClusteredLightingBridge::BuildClusters() {
    if (cluster_grid_.size() != kClusterDimX * kClusterDimY * kClusterDimZ) {
        cluster_grid_.assign(kClusterDimX * kClusterDimY * kClusterDimZ, ClusterCell{});
    }

    // Reset light count for all cluster cells
    for (auto& cell : cluster_grid_) {
        cell.light_count = 0;
    }

    if (active_lights_.empty() || viewport_w_ == 0 || viewport_h_ == 0) {
        return;
    }

    const float tile_w = static_cast<float>(viewport_w_) / static_cast<float>(kClusterDimX);
    const float tile_h = static_cast<float>(viewport_h_) / static_cast<float>(kClusterDimY);

    for (size_t light_idx = 0; light_idx < active_lights_.size(); ++light_idx) {
        const auto& light = active_lights_[light_idx];
        if (!light.is_active) {
            continue;
        }

        const float radius = std::max(light.gpu_data.radius_leptons, 1.0f);
        const float lx = light.gpu_data.world_leptons[0];
        const float ly = light.gpu_data.world_leptons[1];
        const float lz = light.gpu_data.world_leptons[2];

        // Screen/viewport tile X and Y
        const int cx_min = static_cast<int>(std::floor((lx - radius) / tile_w));
        const int cx_max = static_cast<int>(std::floor((lx + radius) / tile_w));

        const int cy_min = static_cast<int>(std::floor((ly - radius) / tile_h));
        const int cy_max = static_cast<int>(std::floor((ly + radius) / tile_h));

        // Depth slice Z (normalized 0..1 or lepton range 0..4096)
        int cz_min = 0;
        int cz_max = 0;
        if (lz <= 1.0f && lz >= 0.0f && radius <= 1.0f) {
            constexpr float kSliceZ = 1.0f / static_cast<float>(kClusterDimZ);
            cz_min = static_cast<int>(std::floor((lz - radius) / kSliceZ));
            cz_max = static_cast<int>(std::floor((lz + radius) / kSliceZ));
        } else {
            constexpr float kLeptonSliceZ = 256.0f; // 1 cell height per cluster slice
            cz_min = static_cast<int>(std::floor((lz - radius) / kLeptonSliceZ));
            cz_max = static_cast<int>(std::floor((lz + radius) / kLeptonSliceZ));
        }

        // Frustum cull
        if (cx_max < 0 || cx_min >= static_cast<int>(kClusterDimX) ||
            cy_max < 0 || cy_min >= static_cast<int>(kClusterDimY) ||
            cz_max < 0 || cz_min >= static_cast<int>(kClusterDimZ)) {
            continue;
        }

        const uint32_t start_x = static_cast<uint32_t>(std::clamp(cx_min, 0, static_cast<int>(kClusterDimX - 1)));
        const uint32_t end_x   = static_cast<uint32_t>(std::clamp(cx_max, 0, static_cast<int>(kClusterDimX - 1)));
        const uint32_t start_y = static_cast<uint32_t>(std::clamp(cy_min, 0, static_cast<int>(kClusterDimY - 1)));
        const uint32_t end_y   = static_cast<uint32_t>(std::clamp(cy_max, 0, static_cast<int>(kClusterDimY - 1)));
        const uint32_t start_z = static_cast<uint32_t>(std::clamp(cz_min, 0, static_cast<int>(kClusterDimZ - 1)));
        const uint32_t end_z   = static_cast<uint32_t>(std::clamp(cz_max, 0, static_cast<int>(kClusterDimZ - 1)));

        const uint16_t idx16 = static_cast<uint16_t>(light_idx);

        for (uint32_t z = start_z; z <= end_z; ++z) {
            for (uint32_t y = start_y; y <= end_y; ++y) {
                for (uint32_t x = start_x; x <= end_x; ++x) {
                    const size_t cell_idx = static_cast<size_t>(x) +
                                           static_cast<size_t>(y) * kClusterDimX +
                                           static_cast<size_t>(z) * (kClusterDimX * kClusterDimY);
                    auto& cell = cluster_grid_[cell_idx];
                    if (cell.light_count < kMaxLightsPerCluster) {
                        cell.light_indices[cell.light_count++] = idx16;
                    }
                }
            }
        }
    }
}

std::span<const uint16_t> ClusteredLightingBridge::GetClusterLightIndices(
    uint32_t cx,
    uint32_t cy,
    uint32_t cz) const noexcept
{
    if (cx >= kClusterDimX || cy >= kClusterDimY || cz >= kClusterDimZ || cluster_grid_.empty()) {
        return {};
    }

    const size_t cell_idx = static_cast<size_t>(cx) +
                           static_cast<size_t>(cy) * kClusterDimX +
                           static_cast<size_t>(cz) * (kClusterDimX * kClusterDimY);

    const auto& cell = cluster_grid_[cell_idx];
    return std::span<const uint16_t>(cell.light_indices.data(), cell.light_count);
}

} // namespace opents::subsystems
