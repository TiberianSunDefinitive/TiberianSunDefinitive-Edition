#pragma once

// Pure startup archive policy distinguishing optional missing archives from corrupt ones (#489).
namespace ArchiveStartup {

enum class ArchiveRole {
	BootstrapCache,
	LocalData,
	GameRoot,
	ConquerCore,
	SoundsBase,
	SoundsExpansion,
	ScoresBase,
	MoviesBase,
	OptionalFamily
};

enum class ArchivePresence {
	Missing,
	PresentValid,
	PresentCorrupt
};

enum class Decision {
	Allow,
	FailMissingArchive,
	FailMissingRequiredResource,
	FailCorruptArchive
};

struct ArchiveSpec {
	ArchiveRole Role;
	char const * Name;
	bool AllowMissingWhenReplaced;
	bool OptionalWithoutSentinels;
};

inline constexpr ArchiveSpec Spec_For(ArchiveRole role)
{
	switch (role) {
		case ArchiveRole::BootstrapCache:
			return(ArchiveSpec{role, "CACHE.MIX", true, false});
		case ArchiveRole::LocalData:
			return(ArchiveSpec{role, "LOCAL.MIX", true, false});
		case ArchiveRole::GameRoot:
			return(ArchiveSpec{role, "TIBSUN.MIX", true, false});
		case ArchiveRole::ConquerCore:
			return(ArchiveSpec{role, "CONQUER.MIX", true, false});
		case ArchiveRole::SoundsBase:
			return(ArchiveSpec{role, "SOUNDS.MIX", true, false});
		case ArchiveRole::SoundsExpansion:
			return(ArchiveSpec{role, "SOUNDS01.MIX", true, false});
		case ArchiveRole::ScoresBase:
			return(ArchiveSpec{role, "SCORES.MIX", true, true});
		case ArchiveRole::MoviesBase:
			return(ArchiveSpec{role, "MOVIES*.MIX", true, true});
		case ArchiveRole::OptionalFamily:
			return(ArchiveSpec{role, "OPTIONAL", true, true});
	}
	return(ArchiveSpec{role, "UNKNOWN", false, false});
}

inline constexpr Decision Evaluate(
	ArchiveRole role,
	ArchivePresence presence,
	bool required_resources_available,
	bool audio_active = true)
{
	if (presence == ArchivePresence::PresentCorrupt) {
		return(Decision::FailCorruptArchive);
	}
	if (presence == ArchivePresence::PresentValid) {
		return(Decision::Allow);
	}

	ArchiveSpec const spec = Spec_For(role);
	if (spec.OptionalWithoutSentinels) {
		return(Decision::Allow);
	}
	if (role == ArchiveRole::SoundsBase || role == ArchiveRole::SoundsExpansion) {
		return((!audio_active || required_resources_available)
			? Decision::Allow
			: Decision::FailMissingRequiredResource);
	}
	if (spec.AllowMissingWhenReplaced && required_resources_available) {
		return(Decision::Allow);
	}
	return(spec.AllowMissingWhenReplaced
		? Decision::FailMissingRequiredResource
		: Decision::FailMissingArchive);
}

}
