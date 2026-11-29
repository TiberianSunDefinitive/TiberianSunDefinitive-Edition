// ============================================================================
// OpenTS Modernization - Modular Combat, Shields & Radiation Subsystems
// File: modular_combat_shields.cpp
// Namespace: opents::subsystems
// ============================================================================

#include "opents/subsystems/modular_combat_shields.hpp"

#include <cmath>
#include <algorithm>
#include <string>

namespace opents::subsystems {

// ============================================================================
// 1. Veterancy Combat Calculation
// ============================================================================

float CalculateVeteranDamage(
    float base_damage,
    uint8_t veteran_level,
    VeterancyFormula formula,
    float veteran_combat_factor) noexcept
{
    if (veteran_level == 0U || veteran_combat_factor <= 0.0f) {
        return base_damage;
    }

    if (formula == VeterancyFormula::Multiplicative) {
        // Multiplicative formula: Base * (1.0 + factor)^level
        const float multiplier = std::pow(1.0f + veteran_combat_factor, static_cast<float>(veteran_level));
        return base_damage * multiplier;
    }

    // Additive formula: Base * (1.0 + level * factor)
    const float multiplier = 1.0f + (static_cast<float>(veteran_level) * veteran_combat_factor);
    return base_damage * multiplier;
}

// ============================================================================
// 2. IFV Mode & Turret Voxel Swap Helpers
// ============================================================================

std::string GetTurretVoxelFilename(IFVMode mode) {
    const uint32_t idx = GetTurretVoxelIndex(mode);
    return "fvtur" + std::to_string(idx) + ".vxl";
}

std::string_view GetIFVModeName(IFVMode mode) noexcept {
    switch (mode) {
        case IFVMode::HoverMissile:   return "HoverMissile";
        case IFVMode::Repair:         return "Repair";
        case IFVMode::VulcanMG:       return "VulcanMG";
        case IFVMode::ClusterGrenade: return "ClusterGrenade";
        case IFVMode::PackMissile:    return "PackMissile";
        case IFVMode::SensorPulse:    return "SensorPulse";
        case IFVMode::MiniRailgun:    return "MiniRailgun";
        case IFVMode::ChemSprayer:    return "ChemSprayer";
        case IFVMode::Count:
        default:                      return "Unknown";
    }
}

// ============================================================================
// 3. ModularGunnerSystemClass Implementation
// ============================================================================

ModularGunnerSystemClass::ModularGunnerSystemClass() {
    // Mode 0: HoverMissile (Default IFV Missile Turret)
    mode_weapons_[static_cast<size_t>(IFVMode::HoverMissile)] = WeaponDefinition{
        .name = "HoverMissile",
        .damage = 50.0f,
        .range_cells = 6.0f,
        .rof_frames = 45,
        .damage_type = WeaponDamageType::Explosive,
        .splash_radius_cells = 0.5f,
        .is_healing = false
    };

    // Mode 1: Repair (Technician / Engineer Nanite Arm)
    mode_weapons_[static_cast<size_t>(IFVMode::Repair)] = WeaponDefinition{
        .name = "RepairArm",
        .damage = 30.0f,
        .range_cells = 2.5f,
        .rof_frames = 20,
        .damage_type = WeaponDamageType::RepairNanites,
        .splash_radius_cells = 0.0f,
        .is_healing = true
    };

    // Mode 2: VulcanMG (Standard Rifle Infantry / Minigunner)
    mode_weapons_[static_cast<size_t>(IFVMode::VulcanMG)] = WeaponDefinition{
        .name = "VulcanMG",
        .damage = 25.0f,
        .range_cells = 5.0f,
        .rof_frames = 15,
        .damage_type = WeaponDamageType::Bullet,
        .splash_radius_cells = 0.0f,
        .is_healing = false
    };

    // Mode 3: ClusterGrenade (Grenadier / Light Artillerist)
    mode_weapons_[static_cast<size_t>(IFVMode::ClusterGrenade)] = WeaponDefinition{
        .name = "ClusterGrenade",
        .damage = 45.0f,
        .range_cells = 4.5f,
        .rof_frames = 50,
        .damage_type = WeaponDamageType::ClusterBomblet,
        .splash_radius_cells = 1.5f,
        .is_healing = false
    };

    // Mode 4: PackMissile (Missile Squad / Heavy Anti-Tank)
    mode_weapons_[static_cast<size_t>(IFVMode::PackMissile)] = WeaponDefinition{
        .name = "PackMissile",
        .damage = 80.0f,
        .range_cells = 7.0f,
        .rof_frames = 60,
        .damage_type = WeaponDamageType::ArmorPiercingMissile,
        .splash_radius_cells = 0.8f,
        .is_healing = false
    };

    // Mode 5: SensorPulse (Infiltrator / Spy / Sensor Drone)
    mode_weapons_[static_cast<size_t>(IFVMode::SensorPulse)] = WeaponDefinition{
        .name = "SensorPulse",
        .damage = 10.0f,
        .range_cells = 5.5f,
        .rof_frames = 40,
        .damage_type = WeaponDamageType::SensorPulseDebuff,
        .splash_radius_cells = 3.0f,
        .is_healing = false
    };

    // Mode 6: MiniRailgun (Ghost / Elite Commando / Railgunner)
    mode_weapons_[static_cast<size_t>(IFVMode::MiniRailgun)] = WeaponDefinition{
        .name = "MiniRailgun",
        .damage = 75.0f,
        .range_cells = 6.5f,
        .rof_frames = 55,
        .damage_type = WeaponDamageType::RailgunSlug,
        .splash_radius_cells = 0.0f,
        .is_healing = false
    };

    // Mode 7: ChemSprayer (Chemical Trooper / Tiberium Sprayer)
    mode_weapons_[static_cast<size_t>(IFVMode::ChemSprayer)] = WeaponDefinition{
        .name = "ChemSprayer",
        .damage = 35.0f,
        .range_cells = 3.5f,
        .rof_frames = 30,
        .damage_type = WeaponDamageType::ToxicTiberiumChem,
        .splash_radius_cells = 1.2f,
        .is_healing = false
    };
}

bool ModularGunnerSystemClass::EmbarkPassenger(const Passenger& p) {
    if (passengers_.size() >= passenger_capacity_) {
        return false;
    }
    passengers_.push_back(p);
    return true;
}

std::optional<Passenger> ModularGunnerSystemClass::DisembarkPassenger(size_t index) {
    if (index >= passengers_.size()) {
        return std::nullopt;
    }
    Passenger disembarked = passengers_[index];
    passengers_.erase(passengers_.begin() + static_cast<std::ptrdiff_t>(index));
    return disembarked;
}

void ModularGunnerSystemClass::ClearPassengers() noexcept {
    passengers_.clear();
}

IFVMode ModularGunnerSystemClass::GetCurrentIFVMode() const noexcept {
    // If no passenger is aboard, default to HoverMissile (Mode 0)
    if (passengers_.empty()) {
        return IFVMode::HoverMissile;
    }

    // First passenger with an explicit IFVMode determines the turret mode
    for (const auto& p : passengers_) {
        if (p.ifv_mode.has_value()) {
            return p.ifv_mode.value();
        }
    }

    return IFVMode::HoverMissile;
}

const WeaponDefinition& ModularGunnerSystemClass::GetActiveIFVWeapon() const noexcept {
    const IFVMode mode = GetCurrentIFVMode();
    return mode_weapons_[static_cast<size_t>(mode)];
}

void ModularGunnerSystemClass::SetModeWeapon(IFVMode mode, const WeaponDefinition& weapon) {
    mode_weapons_[static_cast<size_t>(mode)] = weapon;
}

const WeaponDefinition& ModularGunnerSystemClass::GetModeWeapon(IFVMode mode) const noexcept {
    return mode_weapons_[static_cast<size_t>(mode)];
}

float ModularGunnerSystemClass::GetPassengerEffectiveRange(size_t passenger_idx) const {
    if (passenger_idx >= passengers_.size()) {
        return 0.0f;
    }
    const float base_range = passengers_[passenger_idx].primary_weapon.range_cells;
    const float bonus = open_topped_ ? open_topped_range_bonus_ : 0.0f;
    return base_range + bonus;
}

bool ModularGunnerSystemClass::CanPassengerFire(size_t passenger_idx, float target_distance) const {
    if (!open_topped_ || passenger_idx >= passengers_.size()) {
        return false;
    }

    const auto& p = passengers_[passenger_idx];
    if (p.weapon_cooldown_frames > 0) {
        return false;
    }

    const float effective_range = GetPassengerEffectiveRange(passenger_idx);
    return target_distance <= effective_range;
}

OpenToppedFireResult ModularGunnerSystemClass::FireOpenToppedSalvo(
    float target_distance,
    VeterancyFormula formula)
{
    OpenToppedFireResult result;
    if (!open_topped_) {
        return result;
    }

    for (size_t i = 0; i < passengers_.size(); ++i) {
        if (CanPassengerFire(i, target_distance)) {
            auto& p = passengers_[i];
            const float scaled_dmg = CalculateVeteranDamage(
                p.primary_weapon.damage,
                p.veteran_level,
                formula);

            result.total_damage += scaled_dmg;
            result.weapon_names.push_back(p.primary_weapon.name);
            ++result.firing_passengers;

            // Trigger weapon ROF cooldown
            p.weapon_cooldown_frames = p.primary_weapon.rof_frames;
        }
    }

    return result;
}

void ModularGunnerSystemClass::UpdateCooldowns(uint32_t elapsed_frames) {
    for (auto& p : passengers_) {
        if (p.weapon_cooldown_frames > elapsed_frames) {
            p.weapon_cooldown_frames -= elapsed_frames;
        } else {
            p.weapon_cooldown_frames = 0;
        }
    }
}

// ============================================================================
// 4. ShieldSystemClass Implementation
// ============================================================================

ShieldSystemClass::ShieldSystemClass(ForceShieldConfig config)
    : config_(config)
{}

void ShieldSystemClass::DeployForceShield(float center_x, float center_y) {
    force_shield_center_x_ = center_x;
    force_shield_center_y_ = center_y;
    force_shield_remaining_frames_ = config_.duration_frames;
    blackout_remaining_frames_ = config_.blackout_duration_frames;
}

void ShieldSystemClass::CancelForceShield() noexcept {
    force_shield_remaining_frames_ = 0;
}

bool ShieldSystemClass::IsPositionProtected(float x, float y) const noexcept {
    if (force_shield_remaining_frames_ == 0) {
        return false;
    }

    const float dx = x - force_shield_center_x_;
    const float dy = y - force_shield_center_y_;
    const float dist_sq = (dx * dx) + (dy * dy);
    const float r = config_.radius_cells;
    return dist_sq <= (r * r);
}

void ShieldSystemClass::SetShieldCapacity(float max_hp) noexcept {
    max_shield_hp_ = max_hp;
    current_shield_hp_ = std::min(current_shield_hp_, max_shield_hp_);
}

ShieldDamageResult ShieldSystemClass::AbsorbDamage(float incoming_damage, float target_x, float target_y) {
    ShieldDamageResult result;
    if (incoming_damage <= 0.0f) {
        return result;
    }

    // 1. Force Shield invulnerability check: complete absorption within radius
    if (IsPositionProtected(target_x, target_y)) {
        result.damage_absorbed = incoming_damage;
        result.damage_penetrated = 0.0f;
        result.force_shield_absorbed = true;
        result.flash_color = config_.shield_flash_color;
        return result;
    }

    // 2. Personal / Unit Energy Shield absorption
    if (current_shield_hp_ > 0.0f) {
        // Trigger hit-flash
        hit_flash_remaining_frames_ = hit_flash_duration_frames_;
        result.flash_color = hit_flash_color_;

        // Reset self-healing delay timer
        current_heal_delay_frames_ = heal_delay_frames_;

        if (incoming_damage <= current_shield_hp_) {
            result.damage_absorbed = incoming_damage;
            result.damage_penetrated = 0.0f;
            current_shield_hp_ -= incoming_damage;
        } else {
            result.damage_absorbed = current_shield_hp_;
            result.damage_penetrated = incoming_damage - current_shield_hp_;
            current_shield_hp_ = 0.0f;
            result.shield_depleted = true;
        }
        return result;
    }

    // 3. No shield active or shield depleted
    result.damage_absorbed = 0.0f;
    result.damage_penetrated = incoming_damage;
    return result;
}

void ShieldSystemClass::UpdateFrame(uint32_t elapsed_frames) {
    // 1. Force Shield frame duration countdown
    if (force_shield_remaining_frames_ > elapsed_frames) {
        force_shield_remaining_frames_ -= elapsed_frames;
    } else {
        force_shield_remaining_frames_ = 0;
    }

    // 2. Base Blackout frame countdown
    if (blackout_remaining_frames_ > elapsed_frames) {
        blackout_remaining_frames_ -= elapsed_frames;
    } else {
        blackout_remaining_frames_ = 0;
    }

    // 3. Hit-flash countdown
    if (hit_flash_remaining_frames_ > elapsed_frames) {
        hit_flash_remaining_frames_ -= elapsed_frames;
    } else {
        hit_flash_remaining_frames_ = 0;
    }

    // 4. Personal shield healing delay & regeneration
    if (current_heal_delay_frames_ >= elapsed_frames) {
        current_heal_delay_frames_ -= elapsed_frames;
    } else {
        const uint32_t active_heal_frames = elapsed_frames - current_heal_delay_frames_;
        current_heal_delay_frames_ = 0;
        if (self_healing_rate_ > 0.0f && current_shield_hp_ < max_shield_hp_) {
            const float heal_amount = self_healing_rate_ * static_cast<float>(active_heal_frames);
            current_shield_hp_ = std::min(max_shield_hp_, current_shield_hp_ + heal_amount);
        }
    }
}

// ============================================================================
// 5. RadiationFieldSystemClass Implementation
// ============================================================================

RadiationFieldSystemClass::RadiationFieldSystemClass() = default;

void RadiationFieldSystemClass::AddRadiation(int16_t cx, int16_t cy, float intensity) {
    if (intensity <= 0.0f) {
        return;
    }

    const uint32_t key = PackCoord(cx, cy);
    auto it = cells_.find(key);
    if (it != cells_.end()) {
        it->second.intensity = std::clamp(it->second.intensity + intensity, 0.0f, 100.0f);
    } else {
        cells_.emplace(key, RadiationCell{
            .x = cx,
            .y = cy,
            .intensity = std::clamp(intensity, 0.0f, 100.0f),
            .lifetime_frames = 0
        });
    }
}

void RadiationFieldSystemClass::EmitRadiationRadius(
    int16_t cx,
    int16_t cy,
    float center_intensity,
    float radius_cells)
{
    if (center_intensity <= 0.0f || radius_cells < 0.0f) {
        return;
    }

    const int16_t r_int = static_cast<int16_t>(std::ceil(radius_cells));
    for (int16_t dy = -r_int; dy <= r_int; ++dy) {
        for (int16_t dx = -r_int; dx <= r_int; ++dx) {
            const float dist = std::sqrt(static_cast<float>((dx * dx) + (dy * dy)));
            if (dist <= radius_cells) {
                const float falloff = (radius_cells > 0.0f) ? (1.0f - (dist / (radius_cells + 0.001f))) : 1.0f;
                const float intensity = center_intensity * std::clamp(falloff, 0.0f, 1.0f);
                AddRadiation(static_cast<int16_t>(cx + dx), static_cast<int16_t>(cy + dy), intensity);
            }
        }
    }
}

void RadiationFieldSystemClass::ClearAllRadiation() noexcept {
    cells_.clear();
}

float RadiationFieldSystemClass::GetRadiationAt(int16_t cx, int16_t cy) const noexcept {
    const uint32_t key = PackCoord(cx, cy);
    auto it = cells_.find(key);
    if (it != cells_.end()) {
        return it->second.intensity;
    }
    return 0.0f;
}

std::vector<RadiationCell> RadiationFieldSystemClass::GetActiveCells() const {
    std::vector<RadiationCell> result;
    result.reserve(cells_.size());
    for (const auto& [_, cell] : cells_) {
        if (cell.intensity > 0.0f) {
            result.push_back(cell);
        }
    }
    return result;
}

float RadiationFieldSystemClass::CalculateTargetDamage(const TechnoTarget& target) const noexcept {
    if (target.is_rad_immune) {
        return 0.0f;
    }

    const float intensity = GetRadiationAt(target.cell_x, target.cell_y);
    if (intensity <= 0.0f) {
        return 0.0f;
    }

    float base_damage = infantry_base_damage_;
    switch (target.category) {
        case TechnoCategory::Infantry:
            base_damage = infantry_base_damage_;
            break;
        case TechnoCategory::Building:
            base_damage = building_base_damage_;
            break;
        case TechnoCategory::Unit:
            base_damage = vehicle_base_damage_;
            break;
    }

    const float normalized_intensity = intensity / 100.0f;
    const float vulnerability = std::max(0.0f, 1.0f - target.rad_resistance);
    return base_damage * normalized_intensity * vulnerability * damage_scaling_multiplier_;
}

std::vector<TechnoDamageEvent> RadiationFieldSystemClass::UpdateAndApplyDamage(
    std::span<TechnoTarget> targets,
    uint32_t elapsed_frames)
{
    // 1. Persistent field decay
    const float decay = decay_rate_per_frame_ * static_cast<float>(elapsed_frames);
    for (auto it = cells_.begin(); it != cells_.end(); ) {
        it->second.intensity -= decay;
        it->second.lifetime_frames += elapsed_frames;
        if (it->second.intensity <= 0.0f) {
            it = cells_.erase(it);
        } else {
            ++it;
        }
    }

    // 2. Damage application interval accumulators
    infantry_tick_accumulator_ += elapsed_frames;
    building_tick_accumulator_ += elapsed_frames;

    is_infantry_tick_ = (infantry_tick_accumulator_ >= infantry_damage_interval_frames_);
    is_building_tick_ = (building_tick_accumulator_ >= building_damage_interval_frames_);

    if (is_infantry_tick_) {
        infantry_tick_accumulator_ %= infantry_damage_interval_frames_;
    }
    if (is_building_tick_) {
        building_tick_accumulator_ %= building_damage_interval_frames_;
    }

    std::vector<TechnoDamageEvent> events;

    // 3. Apply radiation damage to targets on tick frames
    for (auto& target : targets) {
        if (target.is_destroyed) {
            continue;
        }

        bool should_tick = false;
        if ((target.category == TechnoCategory::Infantry || target.category == TechnoCategory::Unit) && is_infantry_tick_) {
            should_tick = true;
        } else if (target.category == TechnoCategory::Building && is_building_tick_) {
            should_tick = true;
        }

        if (!should_tick) {
            continue;
        }

        if (target.is_rad_immune) {
            TechnoDamageEvent evt{
                .target_id = target.id,
                .category = target.category,
                .damage_dealt = 0.0f,
                .hp_before = target.current_hp,
                .hp_after = target.current_hp,
                .target_killed = false,
                .was_rad_immune = true
            };
            events.push_back(evt);
            continue;
        }

        const float dmg = CalculateTargetDamage(target);
        if (dmg > 0.0f) {
            TechnoDamageEvent evt;
            evt.target_id = target.id;
            evt.category = target.category;
            evt.hp_before = target.current_hp;
            evt.damage_dealt = std::min(target.current_hp, dmg);
            target.current_hp -= evt.damage_dealt;
            evt.hp_after = target.current_hp;
            evt.was_rad_immune = false;

            if (target.current_hp <= 0.0f) {
                target.current_hp = 0.0f;
                target.is_destroyed = true;
                evt.target_killed = true;
            }

            events.push_back(evt);
        }
    }

    return events;
}

} // namespace opents::subsystems
