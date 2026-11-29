// ============================================================================
// OpenTS Modernization - RHI Frame Graph & Deferred Rendering Pipeline
// File: rhi_framegraph.hpp
// ============================================================================
#pragma once

#include "opents/gfx/opents_voxel_terrain_pipeline.hpp"

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <array>
#include <functional>

namespace opents::subsystems {

enum class RenderBackendType : uint8_t {
    Null = 0,
    Direct3D12,
    Vulkan,
    Metal,
    SoftwareFallback
};

enum class FrameGraphPassId : uint8_t {
    GBuffer_Terrain = 0,
    GBuffer_Voxels,
    GBuffer_Sprites,
    Cluster_Light_Cull,
    Deferred_Lighting_Resolve,
    Ion_Storm_PostProcess,
    HUD_Composite,
    Count
};

struct GBufferDimensions {
    uint32_t width{1920};
    uint32_t height{1080};
    float    aspect_ratio{16.0f / 9.0f};
};

struct RhiTextureDesc {
    uint32_t width{0};
    uint32_t height{0};
    uint32_t depth{1};
    uint32_t format{0}; // DXGI / Vulkan format token
    uint32_t sample_count{1};
    bool     is_render_target{false};
    bool     is_depth_stencil{false};
    std::string debug_name;
};

// ----------------------------------------------------------------------------
// RhiFrameGraph
// ----------------------------------------------------------------------------
class RhiFrameGraph {
public:
    RhiFrameGraph() = default;
    ~RhiFrameGraph() = default;

    bool Initialize(RenderBackendType backend, const GBufferDimensions& dims);
    void Shutdown();

    void Resize(uint32_t new_width, uint32_t new_height);

    void SetVisualMode(gfx::RenderVisualMode mode) noexcept { visual_mode_ = mode; }
    [[nodiscard]] gfx::RenderVisualMode GetVisualMode() const noexcept { return visual_mode_; }
    void ToggleVisualMode() noexcept {
        visual_mode_ = (visual_mode_ == gfx::RenderVisualMode::Classic1999Indexed)
                           ? gfx::RenderVisualMode::ModernizedHdPbr
                           : gfx::RenderVisualMode::Classic1999Indexed;
    }

    // Frame execution
    void BeginFrame();
    void ExecutePass(FrameGraphPassId pass);
    void EndFrame();

    // Accessors
    [[nodiscard]] const GBufferDimensions& GetDimensions() const noexcept { return dims_; }
    [[nodiscard]] RenderBackendType GetBackend() const noexcept { return backend_; }
    [[nodiscard]] uint64_t GetFrameCount() const noexcept { return frame_index_; }
    [[nodiscard]] bool IsInitialized() const noexcept { return is_initialized_; }

    // Performance telemetry
    struct PassStats {
        FrameGraphPassId pass_id{};
        float duration_ms{0.0f};
        uint32_t draw_calls{0};
        uint32_t primitives{0};
    };
    [[nodiscard]] const std::vector<PassStats>& GetPassStats() const noexcept { return stats_; }

private:
    RenderBackendType    backend_{RenderBackendType::SoftwareFallback};
    GBufferDimensions    dims_{};
    gfx::RenderVisualMode visual_mode_{gfx::RenderVisualMode::ModernizedHdPbr};
    bool                 is_initialized_{false};
    uint64_t             frame_index_{0};
    std::vector<PassStats> stats_;
};

} // namespace opents::subsystems
