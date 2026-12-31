#pragma once

namespace ClickDbl {

enum class Action {
	Pass,
	Translate_Left_Down,
	Translate_Right_Down,
	Drop,
};

struct State {
	bool LeftOrdinary = false;
	bool RightOrdinary = false;

	void Record_Left_Press(bool accepted_ordinary_map_click)
	{
		LeftOrdinary = accepted_ordinary_map_click;
	}

	void Record_Right_Press(bool accepted_ordinary_map_click)
	{
		RightOrdinary = accepted_ordinary_map_click;
	}

	void Clear(void)
	{
		LeftOrdinary = false;
		RightOrdinary = false;
	}

	/// The mouse capture went elsewhere. Giving it back at the end of a click (to nobody, the button already up) is part of
	/// the click, and its second click may still follow.
	void Capture_Lost(bool cancelled, bool taken_by_a_window, bool button_held)
	{
		if (cancelled || taken_by_a_window || button_held) {
			Clear();
		}
	}

	Action Resolve_Double_Click(bool is_left, bool click_mode_active) const
	{
		if (click_mode_active) {
			return(Action::Drop);
		}
		if (is_left) {
			return(LeftOrdinary ? Action::Translate_Left_Down : Action::Drop);
		}
		return(RightOrdinary ? Action::Translate_Right_Down : Action::Drop);
	}
};

}
