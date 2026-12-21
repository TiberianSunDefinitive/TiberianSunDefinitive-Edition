#pragma once

namespace SidebarTabCmd {

enum class Category : int {
	Structure = 0,
	Infantry = 1,
	Unit = 2,
	Special = 3,
};

inline constexpr int Tab_Index_For(Category cat)
{
	switch (cat) {
		case Category::Structure: return(0);
		case Category::Infantry: return(2);
		case Category::Unit: return(3);
		case Category::Special: return(0);
		default: return(0);
	}
}

inline constexpr bool Should_Start_Structure_Placement(
	bool has_completed_building,
	bool is_already_pending,
	bool has_builder,
	bool input_locked)
{
	return(has_completed_building && !is_already_pending && has_builder && !input_locked);
}

inline constexpr bool Fires_Superweapon(Category)
{
	return(false);
}

}
