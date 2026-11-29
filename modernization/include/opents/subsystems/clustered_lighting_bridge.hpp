// ============================================================================
// OpenTS Modernization - Clustered Lighting Bridge & Light Harvester
// File: clustered_lighting_bridge.hpp
// ============================================================================
#pragma once

#include "opents/gfx/opents_voxel_terrain_pipeline.hpp"

#include <cstdint>
#include <cstddef>
#include <vector>
#include <array>
#include <span>
#include <cmath>

namespace opents::subsystems {

// 2.5D Clustered Light Grid Constants
constexpr uint32_t kClusterDimX = 16;
constexpr uint32_t kClusterDimY = 16;
constexpr uint32_t kClusterDimZ = 16;
constexpr uint32_t kMaxLightsPerCluster = 64;
constexpr uint32_t kMaxSceneLights = 1024;

enum class LightSourceType : uint8_t {
    PointExplosion = 0,
    LaserBeam,
    TiberiumEmissive,
    IonStormAtmospheric,
    StealthDarknessVoid, // Negative intensity light
    MuzzleFlash,
    BuildingLamp
};

struct ScenePointLight {
    gfx::ClusteredPointLightGpu gpu_data{};
    LightSourceType             source_type{LightSourceType::PointExplosion};
    float                       lifetime_remaining{0.0f};
    bool                        is_active{true};
};

class ClusteredLightingBridge {
public:
    ClusteredLightingBridge() = default;

    void Initialize(uint32_t viewport_w, uint32_t viewport_h);

    void SetAmbientLighting(float red, float green, float blue, float map_ambient_factor) noexcept;
    void SetIonStormActive(bool active, float ion_ambient = 0.35f, float tint_r = 0.3f, float tint_g = 0.5f, float tint_b = 0.8f) noexcept;

    // Light submission during render prep
    bool AddPointLight(const gfx::ClusteredPointLightGpu& light, LightSourceType type, float duration_seconds = 0.0f);
    void ClearTransientLights() noexcept;

    // Cluster binning (CPU fallback or GPU dispatch preparation)
    void BuildClusters();

    [[nodiscard]] std::span<const ScenePointLight> GetActiveLights() const noexcept { return active_lights_; }
    [[nodiscard]] size_t GetActiveLightCount() const noexcept { return active_lights_.size(); }
    [[nodiscard]] const std::array<float, 4>& GetAmbientLinearRgb() const noexcept { return ambient_rgb_; }
    [[nodiscard]] bool IsIonStormActive() const noexcept { return is_ion_storm_; }

    // Query light indices in a specific cluster
    [[nodiscard]] std::span<const uint16_t> GetClusterLightIndices(uint32_t cx, uint32_t cy, uint32_t cz) const noexcept;

private:
    uint32_t viewport_w_{1920};
    uint32_t viewport_h_{1080};

    std::array<float, 4> ambient_rgb_{0.8f, 0.8f, 0.8f, 1.0f};
    bool                 is_ion_storm_{false};
    float                ion_ambient_{0.35f};

    std::vector<ScenePointLight> active_lights_;

    // Flat cluster grid: (kClusterDimX * kClusterDimY * kClusterDimZ) * kMaxLightsPerCluster
    struct ClusterCell {
        uint16_t light_count{0};
        std::array<uint16_t, kMaxLightsPerCluster> light_indices{};
    };
    std::vector<ClusterCell> cluster_grid_;
};

} // namespace opents::subsystems
