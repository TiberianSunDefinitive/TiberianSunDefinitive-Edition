#pragma once

#include <cstdint>

namespace AmbientSoundLogic {

enum class SourceKind : uint8_t {
	Trigger = 0,
	ObjectType = 1,
};

enum class UpdateAction : uint8_t {
	None,
	AttachTypeSound,
	UpdatePosition,
};

inline constexpr UpdateAction Decide_AI_Update(
	bool is_active,
	bool is_down,
	bool is_in_limbo,
	bool has_valid_type_sound,
	bool type_ambient_started,
	bool has_existing_entry)
{
	if (!is_active || !is_down || is_in_limbo) {
		return(UpdateAction::None);
	}
	if (has_existing_entry) {
		return(UpdateAction::UpdatePosition);
	}
	if (!type_ambient_started && has_valid_type_sound) {
		return(UpdateAction::AttachTypeSound);
	}
	return(UpdateAction::None);
}

inline constexpr bool Should_Attach_Type_Sound(bool has_existing_entry, bool is_valid_sound)
{
	return(!has_existing_entry && is_valid_sound);
}

inline constexpr bool Should_Replace_On_Trigger_Attach(SourceKind /*existing*/)
{
	return(true);
}

inline constexpr bool Should_Reset_On_Limbo(bool was_still_attached)
{
	return(was_still_attached);
}

}
