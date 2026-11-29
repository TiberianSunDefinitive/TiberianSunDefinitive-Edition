// ============================================================================
// OpenTS Modernization - Modular Combat, Shields & Radiation Subsystems
// File: modular_combat_shields.hpp
// Namespace: opents::subsystems
// ============================================================================
#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>
#include <array>
#include <span>
#include <optional>
#include <cmath>
#include <algorithm>
#include <unordered_map>

namespace opents::subsystems {

// ============================================================================
// 1. Common Types & Veterancy Combat Rules
// ============================================================================

enum class VeterancyRank : uint8_t {
    Rookie  = 0,
    Veteran = 1,
    Elite   = 2
};

enum class VeterancyFormula : uint8_t {
    Additive       = 0,
    Multiplicative = 1
};

struct ColorRGBA {
    uint8_t r{255};
    uint8_t g{255};
    uint8_t b{255};
    uint8_t a{255};

    constexpr bool operator==(const ColorRGBA& other) const noexcept {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }

    constexpr bool operator!=(const ColorRGBA& other) const noexcept {
        return !(*this == other);
    }

    static constexpr ColorRGBA White()        noexcept { return {255, 255, 255, 255}; }
    static constexpr ColorRGBA Cyan()         noexcept { return {0,   200, 255, 255}; }
    static constexpr ColorRGBA ElectricBlue() noexcept { return {30,  144, 255, 255}; }
    static constexpr ColorRGBA Gold()         noexcept { return {255, 215, 0,   255}; }
    static constexpr ColorRGBA Green()        noexcept { return {50,  205, 50,  255}; }
    static constexpr ColorRGBA TiberiumRad()  noexcept { return {75,  255, 75,  255}; }
    static constexpr ColorRGBA Clear()        noexcept { return {0,   0,   0,   0};   }
};

/// Multiplicative vs Additive veterancy damage calculation
[[nodiscard]] float CalculateVeteranDamage(
    float base_damage,
    uint8_t veteran_level,
    VeterancyFormula formula = VeterancyFormula::Multiplicative,
    float veteran_combat_factor = 0.25f) noexcept;

// ============================================================================
// 2. Modular Gunner & IFV System + OpenTopped Transports
// ============================================================================

enum class IFVMode : uint8_t {
    HoverMissile   = 0,
    Repair         = 1,
    VulcanMG       = 2,
    ClusterGrenade = 3,
    PackMissile    = 4,
    SensorPulse    = 5,
    MiniRailgun    = 6,
    ChemSprayer    = 7,
    Count          = 8
};

[[nodiscard]] constexpr uint32_t GetTurretVoxelIndex(IFVMode mode) noexcept {
    return static_cast<uint32_t>(mode) + 1U; // 1..8
}

[[nodiscard]] std::string GetTurretVoxelFilename(IFVMode mode);
[[nodiscard]] std::string_view GetIFVModeName(IFVMode mode) noexcept;

enum class WeaponDamageType : uint8_t {
    Explosive,
    Bullet,
    RepairNanites,
    ClusterBomblet,
    ArmorPiercingMissile,
    SensorPulseDebuff,
    RailgunSlug,
    ToxicTiberiumChem
};

struct WeaponDefinition {
    std::string      name;
    float            damage{0.0f};
    float            range_cells{0.0f};
    uint32_t         rof_frames{0};
    WeaponDamageType damage_type{WeaponDamageType::Explosive};
    float            splash_radius_cells{0.0f};
    bool             is_healing{false};
};

struct Passenger {
    std::string            id;
    std::string            name;
    std::optional<IFVMode> ifv_mode{std::nullopt};
    WeaponDefinition       primary_weapon;
    uint8_t                veteran_level{0};
    bool                   rad_immune{false};
    uint32_t               weapon_cooldown_frames{0};
};

struct OpenToppedFireResult {
    size_t                   firing_passengers{0};
    float                    total_damage{0.0f};
    std::vector<std::string> weapon_names;
};

class ModularGunnerSystemClass {
public:
    ModularGunnerSystemClass();

    // Passenger management
    bool EmbarkPassenger(const Passenger& p);
    std::optional<Passenger> DisembarkPassenger(size_t index);
    void ClearPassengers() noexcept;

    [[nodiscard]] size_t GetPassengerCount() const noexcept { return passengers_.size(); }
    [[nodiscard]] size_t GetPassengerCapacity() const noexcept { return passenger_capacity_; }
    void SetPassengerCapacity(size_t cap) noexcept { passenger_capacity_ = cap; }
    [[nodiscard]] std::span<const Passenger> GetPassengers() const noexcept { return passengers_; }
    [[nodiscard]] std::span<Passenger> GetPassengersMut() noexcept { return passengers_; }

    // IFV Mode & Turret Voxel Swap
    [[nodiscard]] IFVMode GetCurrentIFVMode() const noexcept;
    [[nodiscard]] uint32_t GetTurretVoxelIndex() const noexcept {
        return subsystems::GetTurretVoxelIndex(GetCurrentIFVMode());
    }
    [[nodiscard]] std::string GetTurretVoxelFilename() const {
        return subsystems::GetTurretVoxelFilename(GetCurrentIFVMode());
    }
    [[nodiscard]] const WeaponDefinition& GetActiveIFVWeapon() const noexcept;

    void SetModeWeapon(IFVMode mode, const WeaponDefinition& weapon);
    [[nodiscard]] const WeaponDefinition& GetModeWeapon(IFVMode mode) const noexcept;

    // OpenTopped Transport Logic
    [[nodiscard]] bool IsOpenTopped() const noexcept { return open_topped_; }
    void SetOpenTopped(bool open_topped) noexcept { open_topped_ = open_topped; }

    [[nodiscard]] float GetOpenToppedRangeBonus() const noexcept { return open_topped_range_bonus_; }
    void SetOpenToppedRangeBonus(float bonus_cells) noexcept { open_topped_range_bonus_ = bonus_cells; }

    [[nodiscard]] float GetPassengerEffectiveRange(size_t passenger_idx) const;
    [[nodiscard]] bool CanPassengerFire(size_t passenger_idx, float target_distance) const;
    OpenToppedFireResult FireOpenToppedSalvo(float target_distance, VeterancyFormula formula = VeterancyFormula::Multiplicative);

    void UpdateCooldowns(uint32_t elapsed_frames = 1);

private:
    bool open_topped_{false};
    float open_topped_range_bonus_{1.0f}; // default +1 cell bonus
    size_t passenger_capacity_{5};
    std::vector<Passenger> passengers_;
    std::array<WeaponDefinition, static_cast<size_t>(IFVMode::Count)> mode_weapons_{};
};

// ============================================================================
// 3. Shield System: Force Shield Deployment, Blackout & Personal Shields
// ============================================================================

struct ForceShieldConfig {
    float    radius_cells{4.0f};          // 4-cell radius
    uint32_t duration_frames{450};        // 450 frames (30s at 15 FPS)
    uint32_t blackout_duration_frames{300}; // 300 frames (20s at 15 FPS)
    ColorRGBA shield_flash_color{ColorRGBA::Gold()};
};

struct ShieldDamageResult {
    float     damage_absorbed{0.0f};
    float     damage_penetrated{0.0f};
    bool      force_shield_absorbed{false};
    bool      shield_depleted{false};
    ColorRGBA flash_color{ColorRGBA::Clear()};
};

class ShieldSystemClass {
public:
    explicit ShieldSystemClass(ForceShieldConfig config = {});

    // Force Shield Deployment
    void DeployForceShield(float center_x, float center_y);
    void CancelForceShield() noexcept;

    [[nodiscard]] bool IsForceShieldActive() const noexcept { return force_shield_remaining_frames_ > 0; }
    [[nodiscard]] uint32_t GetForceShieldRemainingFrames() const noexcept { return force_shield_remaining_frames_; }
    [[nodiscard]] float GetForceShieldRadius() const noexcept { return config_.radius_cells; }
    [[nodiscard]] float GetForceShieldCenterX() const noexcept { return force_shield_center_x_; }
    [[nodiscard]] float GetForceShieldCenterY() const noexcept { return force_shield_center_y_; }

    [[nodiscard]] bool IsBaseBlackoutActive() const noexcept { return blackout_remaining_frames_ > 0; }
    [[nodiscard]] uint32_t GetBlackoutRemainingFrames() const noexcept { return blackout_remaining_frames_; }

    [[nodiscard]] bool IsPositionProtected(float x, float y) const noexcept;

    // Personal / Unit / Building Energy Shield
    void SetShieldCapacity(float max_hp) noexcept;
    [[nodiscard]] float GetMaxShieldHp() const noexcept { return max_shield_hp_; }
    [[nodiscard]] float GetCurrentShieldHp() const noexcept { return current_shield_hp_; }
    void SetCurrentShieldHp(float hp) noexcept { current_shield_hp_ = std::clamp(hp, 0.0f, max_shield_hp_); }

    void SetSelfHealingRate(float hp_per_frame) noexcept { self_healing_rate_ = hp_per_frame; }
    [[nodiscard]] float GetSelfHealingRate() const noexcept { return self_healing_rate_; }

    void SetHealDelayFrames(uint32_t delay) noexcept { heal_delay_frames_ = delay; }
    [[nodiscard]] uint32_t GetHealDelayFrames() const noexcept { return heal_delay_frames_; }
    [[nodiscard]] uint32_t GetCurrentHealDelayFrames() const noexcept { return current_heal_delay_frames_; }

    void SetHitFlashColor(ColorRGBA color) noexcept { hit_flash_color_ = color; }
    [[nodiscard]] ColorRGBA GetHitFlashColor() const noexcept { return hit_flash_color_; }
    [[nodiscard]] bool IsHitFlashActive() const noexcept { return hit_flash_remaining_frames_ > 0; }
    [[nodiscard]] uint32_t GetHitFlashRemainingFrames() const noexcept { return hit_flash_remaining_frames_; }

    ShieldDamageResult AbsorbDamage(float incoming_damage, float target_x, float target_y);
    void UpdateFrame(uint32_t elapsed_frames = 1);

private:
    ForceShieldConfig config_;
    float    force_shield_center_x_{0.0f};
    float    force_shield_center_y_{0.0f};
    uint32_t force_shield_remaining_frames_{0};
    uint32_t blackout_remaining_frames_{0};

    // Personal shield properties
    float     max_shield_hp_{0.0f};
    float     current_shield_hp_{0.0f};
    float     self_healing_rate_{0.0f}; // HP per frame
    uint32_t  heal_delay_frames_{30};   // frames of peace before self-healing begins
    uint32_t  current_heal_delay_frames_{0};
    ColorRGBA hit_flash_color_{ColorRGBA::Cyan()};
    uint32_t  hit_flash_duration_frames_{10};
    uint32_t  hit_flash_remaining_frames_{0};
};

// ============================================================================
// 4. Radiation & Tiberium Field Subsystem
// ============================================================================

enum class TechnoCategory : uint8_t {
    Infantry,
    Unit,     // Vehicles, tanks, hovercraft
    Building
};

struct TechnoTarget {
    std::string    id;
    TechnoCategory category{TechnoCategory::Infantry};
    int16_t        cell_x{0};
    int16_t        cell_y{0};
    float          current_hp{100.0f};
    float          max_hp{100.0f};
    bool           is_rad_immune{false};
    float          rad_resistance{0.0f}; // 0.0 = full damage, 1.0 = completely immune
    bool           is_destroyed{false};
};

struct RadiationCell {
    int16_t  x{0};
    int16_t  y{0};
    float    intensity{0.0f}; // 0.0 to 100.0
    uint32_t lifetime_frames{0};
};

struct TechnoDamageEvent {
    std::string    target_id;
    TechnoCategory category{TechnoCategory::Infantry};
    float          damage_dealt{0.0f};
    float          hp_before{0.0f};
    float          hp_after{0.0f};
    bool           target_killed{false};
    bool           was_rad_immune{false};
};

class RadiationFieldSystemClass {
public:
    RadiationFieldSystemClass();

    // Field configuration & emission
    void AddRadiation(int16_t cx, int16_t cy, float intensity);
    void EmitRadiationRadius(int16_t cx, int16_t cy, float center_intensity, float radius_cells);
    void ClearAllRadiation() noexcept;

    [[nodiscard]] float GetRadiationAt(int16_t cx, int16_t cy) const noexcept;
    [[nodiscard]] size_t GetActiveCellCount() const noexcept { return cells_.size(); }
    [[nodiscard]] std::vector<RadiationCell> GetActiveCells() const;

    // Decay settings
    void SetDecayRatePerFrame(float rate) noexcept { decay_rate_per_frame_ = rate; }
    [[nodiscard]] float GetDecayRatePerFrame() const noexcept { return decay_rate_per_frame_; }

    // Damage application intervals
    void SetInfantryDamageInterval(uint32_t frames) noexcept { infantry_damage_interval_frames_ = frames; }
    [[nodiscard]] uint32_t GetInfantryDamageInterval() const noexcept { return infantry_damage_interval_frames_; }

    void SetBuildingDamageInterval(uint32_t frames) noexcept { building_damage_interval_frames_ = frames; }
    [[nodiscard]] uint32_t GetBuildingDamageInterval() const noexcept { return building_damage_interval_frames_; }

    [[nodiscard]] bool IsInfantryTickFrame() const noexcept { return is_infantry_tick_; }
    [[nodiscard]] bool IsBuildingTickFrame() const noexcept { return is_building_tick_; }

    // Damage scaling & base values
    void SetInfantryBaseDamage(float dmg) noexcept { infantry_base_damage_ = dmg; }
    [[nodiscard]] float GetInfantryBaseDamage() const noexcept { return infantry_base_damage_; }

    void SetBuildingBaseDamage(float dmg) noexcept { building_base_damage_ = dmg; }
    [[nodiscard]] float GetBuildingBaseDamage() const noexcept { return building_base_damage_; }

    void SetVehicleBaseDamage(float dmg) noexcept { vehicle_base_damage_ = dmg; }
    [[nodiscard]] float GetVehicleBaseDamage() const noexcept { return vehicle_base_damage_; }

    void SetDamageScalingMultiplier(float mult) noexcept { damage_scaling_multiplier_ = mult; }
    [[nodiscard]] float GetDamageScalingMultiplier() const noexcept { return damage_scaling_multiplier_; }

    // Calculation & simulation
    [[nodiscard]] float CalculateTargetDamage(const TechnoTarget& target) const noexcept;
    std::vector<TechnoDamageEvent> UpdateAndApplyDamage(std::span<TechnoTarget> targets, uint32_t elapsed_frames = 1);

private:
    [[nodiscard]] static uint32_t PackCoord(int16_t x, int16_t y) noexcept {
        return (static_cast<uint32_t>(static_cast<uint16_t>(x)) << 16) |
               static_cast<uint32_t>(static_cast<uint16_t>(y));
    }

    std::unordered_map<uint32_t, RadiationCell> cells_;
    float    decay_rate_per_frame_{0.2f};
    uint32_t infantry_damage_interval_frames_{15};  // every 15 frames (1s at 15 FPS)
    uint32_t building_damage_interval_frames_{30};  // every 30 frames (2s at 15 FPS)
    uint32_t infantry_tick_accumulator_{0};
    uint32_t building_tick_accumulator_{0};
    bool     is_infantry_tick_{false};
    bool     is_building_tick_{false};

    float infantry_base_damage_{20.0f};
    float building_base_damage_{12.0f};
    float vehicle_base_damage_{8.0f};
    float damage_scaling_multiplier_{1.0f};
};

} // namespace opents::subsystems
