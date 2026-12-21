#pragma once

namespace CrateFallback {

inline constexpr bool Should_Fall_Back_To_Money(bool is_shroud_crate, bool shroud_enabled)
{
	return(is_shroud_crate && !shroud_enabled);
}

}
