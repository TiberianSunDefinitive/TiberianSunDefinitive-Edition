/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Native in-game update UI for the front-end shell: persistent main menu badge,
// Update Available modal, scrollable Patch Notes reader, compact progress modal,
// and Verify & Repair result modal.

#include "always.h"

#include "shellupdate.h"

#include "globals.h"
#include "holotext.h"
#include "opents_build.h"
#include "opents_version.h"
#include "shelldraw.h"
#include "shellholo.h"
#include "shellmenu.h"
#include "shellscreen.h"
#include "shellscroll.h"
#include "updater/update_service.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>


namespace {

char const * const EM_DASH = "\xE2\x80\x94";
char const * const BULLET = "\xE2\x80\xA2";

enum UpdateAvailableResultType {
	UPD_AVAIL_CLOSED = 0,
	UPD_AVAIL_SHOW_NOTES = 1,
	UPD_AVAIL_START_DOWNLOAD = 2
};

enum PatchNotesResultType {
	NOTES_BACK = 0,
	NOTES_CLOSED = 1,
	NOTES_START_DOWNLOAD = 2
};

enum UpdateProgressResultType {
	UPD_PROG_CLOSED = 0,
	UPD_PROG_SHOW_AVAILABLE = 1,
	UPD_PROG_SHOW_VERIFY_RESULT = 2,
	UPD_PROG_EXIT_FOR_UPDATE = 3
};

enum VerifyResultOutcomeType {
	VERIFY_RES_CLOSED = 0,
	VERIFY_RES_START_REPAIR = 1
};

enum UpdateProgressIntentType {
	INTENT_CHECK = 0,
	INTENT_DOWNLOAD,
	INTENT_VERIFY,
	INTENT_REPAIR
};


std::string Effective_Current_Version(UpdateSnapshot const & snap)
{
	if (!snap.current_release_id.empty()) {
		return(snap.current_release_id);
	}
	return(OPENTS_VERSION);
}


std::string Stage_Text_For(UpdateSnapshot const & snap, UpdateProgressIntentType intent)
{
	if (snap.phase == UpdatePhase::ReadyToRestart || snap.phase == UpdatePhase::Restarting) {
		return("Restarting to apply update...");
	}
	if (!snap.stage_label.empty()) {
		return(snap.stage_label);
	}
	switch (snap.phase) {
		case UpdatePhase::Checking:
			return("Checking for updates...");
		case UpdatePhase::Scanning:
		case UpdatePhase::Verifying:
			return("Scanning installed files...");
		case UpdatePhase::Downloading:
			return(intent == INTENT_REPAIR || snap.is_repair_operation
				? "Downloading repair files..."
				: "Downloading update...");
		case UpdatePhase::VerifyingStaged:
			return("Verifying files...");
		case UpdatePhase::UpToDate:
			return("Up to date");
		case UpdatePhase::VerifyClean:
			return("All files verified");
		case UpdatePhase::VerifyNeedsRepair:
			return("Repair required");
		case UpdatePhase::Error:
			return("Operation failed");
		default:
			return("Working...");
	}
}


struct NoteLineType {
	std::string Text;
	bool Heading = false;
	bool Bullet = false;
};


// Pre-wraps markdown-lite release notes (# headings, -/* bullets, plain paragraphs)
// into styled display lines for the scrollable Patch Notes reader.
std::vector<NoteLineType> Wrap_Patch_Notes(ShellCanvasClass & canvas, std::string const & raw, float max_width)
{
	std::vector<NoteLineType> out;
	if (raw.empty()) {
		return(out);
	}

	size_t pos = 0;
	while (pos <= raw.size()) {
		size_t nl = raw.find('\n', pos);
		std::string line = raw.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
		if (!line.empty() && line.back() == '\r') {
			line.pop_back();
		}

		size_t lead = 0;
		while (lead < line.size() && (line[lead] == ' ' || line[lead] == '\t')) {
			++lead;
		}
		std::string trimmed = line.substr(lead);

		if (trimmed.empty()) {
			out.push_back({"", false, false});
		} else if (trimmed[0] == '#') {
			size_t hash = 0;
			while (hash < trimmed.size() && trimmed[hash] == '#') ++hash;
			while (hash < trimmed.size() && trimmed[hash] == ' ') ++hash;
			std::string heading = trimmed.substr(hash);
			std::vector<std::string> wrapped = Shell_Wrap(canvas, heading.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, max_width);
			for (std::string const & seg : wrapped) {
				out.push_back({seg, true, false});
			}
		} else if ((trimmed.size() >= 2 && (trimmed[0] == '-' || trimmed[0] == '*') && trimmed[1] == ' ')) {
			std::string body = trimmed.substr(2);
			std::vector<std::string> wrapped = Shell_Wrap(canvas, body.c_str(), SHELL_FONT_BODY, 28.0f, max_width - 36.0f);
			for (size_t i = 0; i < wrapped.size(); ++i) {
				out.push_back({wrapped[i], false, i == 0});
			}
		} else {
			std::vector<std::string> wrapped = Shell_Wrap(canvas, trimmed.c_str(), SHELL_FONT_BODY, 28.0f, max_width);
			for (std::string const & seg : wrapped) {
				out.push_back({seg, false, false});
			}
		}

		if (nl == std::string::npos) break;
		pos = nl + 1;
	}
	return(out);
}


//---------------------------------------------------------------------------------------
// Update Available modal dialog (compact summary + download size + 3 action buttons)
//---------------------------------------------------------------------------------------

class UpdateAvailableDialogClass : public ShellScreenClass
{
	public:
		UpdateAvailableDialogClass(UpdateSnapshot const * snapshot_override = nullptr);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual bool Tick(DWORD now) override;
		virtual int Abandoned(void) override {return(UPD_AVAIL_CLOSED);}
		virtual float Box_Width(void) const override {return(WIDTH);}
		virtual float Box_Height(void) const override {return(HEIGHT);}

	private:
		enum HitIdType {
			HIT_REMIND = 1,
			HIT_NOTES,
			HIT_UPDATE
		};

		static constexpr float WIDTH = 1760.0f;
		static constexpr float HEIGHT = 610.0f;
		static constexpr float PAD = 64.0f;
		static constexpr float INNER_W = WIDTH - PAD * 2.0f;

		bool OverrideMode = false;
		UpdateSnapshot Snap;
		uint64_t LastRevision = 0;
};


UpdateAvailableDialogClass::UpdateAvailableDialogClass(UpdateSnapshot const * snapshot_override)
{
	Use_Backdrop(150);
	Use_MenuStudio_Skin();
	if (snapshot_override != nullptr) {
		OverrideMode = true;
		Snap = *snapshot_override;
		LastRevision = Snap.revision;
	} else {
		Snap = UpdateService::Instance().Snapshot();
		LastRevision = Snap.revision;
	}
}


bool UpdateAvailableDialogClass::Tick(DWORD now)
{
	(void)now;
	if (OverrideMode) {
		return(false);
	}
	uint64_t const rev = UpdateService::Instance().Revision();
	if (rev != LastRevision) {
		Snap = UpdateService::Instance().Snapshot();
		LastRevision = rev;
		return(true);
	}
	return(false);
}


void UpdateAvailableDialogClass::Render(ShellCanvasClass & canvas)
{
	unsigned const trim = Shell_Highlight(canvas);
	canvas.Fill(0.0f, 0.0f, WIDTH, 3.0f, trim);
	canvas.Fill(0.0f, HEIGHT - 3.0f, WIDTH, 3.0f, trim);

	std::string const release = Snap.latest_release_id.empty()
		? std::string("NEW RELEASE")
		: Shell_Upper(Snap.latest_release_id.c_str());
	std::string const header = std::string("UPDATE AVAILABLE ") + EM_DASH + " " + release;
	Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "UPD", header.c_str(), SHELL_AMBER);

	// Clean version transition line.
	std::string const cur_ver = Shell_Upper(Effective_Current_Version(Snap).c_str());
	float vx = PAD;
	float const vy = 102.0f;
	vx += canvas.Text(vx, vy, cur_ver.c_str(), SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.08f) + 22.0f;
	vx += canvas.Text(vx, vy, SHELL_RCHEVRON, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.0f) + 22.0f;
	canvas.Text(vx, vy, release.c_str(), SHELL_FONT_MONO, 24.0f, trim, SHELL_ALIGN_LEFT, 0.10f);

	if (Snap.is_offline_only) {
		canvas.Text(WIDTH - PAD, vy, "OFFLINE PACKAGE", SHELL_FONT_MONO, 21.0f, SHELL_AMBER, SHELL_ALIGN_RIGHT, 0.10f);
	}

	// Release summary (up to 3 wrapped lines).
	std::string const summary = Snap.summary.empty()
		? std::string("A new update is ready to install.")
		: Snap.summary;
	std::vector<std::string> sum_lines = Shell_Wrap(canvas, summary.c_str(), SHELL_FONT_BODY, 32.0f, INNER_W);
	int const max_sum = 3;
	float ly = 158.0f;
	for (int i = 0; i < (int)sum_lines.size() && i < max_sum; ++i) {
		std::string line = sum_lines[(size_t)i];
		if (i == max_sum - 1 && (int)sum_lines.size() > max_sum) {
			line = Fit(canvas, (line + " " SHELL_ELLIPSIS).c_str(), SHELL_FONT_BODY, 32.0f, INNER_W);
		}
		canvas.Text(PAD, ly, line.c_str(), SHELL_FONT_BODY, 32.0f, SHELL_WHITE, SHELL_ALIGN_LEFT);
		ly += 46.0f;
	}

	Shell_Row_Rule(canvas, PAD, 324.0f, INNER_W);

	// Compact download size or offline notice line.
	float const info_y = 358.0f;
	if (Snap.is_offline_only) {
		std::string const notice = Snap.offline_notice.empty()
			? std::string("Manual update required. Apply the offline patch package with TSDE-Updater.exe.")
			: Snap.offline_notice;
		std::vector<std::string> nlines = Shell_Wrap(canvas, notice.c_str(), SHELL_FONT_BODY, 28.0f, INNER_W);
		float ny = info_y;
		for (int i = 0; i < (int)nlines.size() && i < 2; ++i) {
			canvas.Text(PAD, ny, nlines[(size_t)i].c_str(), SHELL_FONT_BODY, 28.0f, SHELL_AMBER);
			ny += 40.0f;
		}
	} else if (Snap.phase == UpdatePhase::Scanning) {
		canvas.Text(PAD, info_y, "Checking installed files" SHELL_ELLIPSIS, SHELL_FONT_BODY, 28.0f, SHELL_AMBER);
	} else {
		std::string size_line;
		if (Snap.files_to_update > 0 || Snap.download_bytes > 0) {
			size_line = "Download size: " + UpdateService::Format_Byte_Size(Snap.download_bytes) + " ("
				+ std::to_string(Snap.files_to_update)
				+ (Snap.files_to_update == 1 ? " file)" : " files)");
			if (Snap.files_to_delete > 0) {
				size_line += std::string("  ") + BULLET + "  " + std::to_string(Snap.files_to_delete) + " removed";
			}
		} else if (Snap.files_to_delete > 0) {
			size_line = std::to_string(Snap.files_to_delete)
				+ (Snap.files_to_delete == 1 ? " obsolete file to remove" : " obsolete files to remove");
		} else {
			size_line = "Ready to install.";
		}
		Fit_Line(canvas, PAD, info_y, INNER_W, size_line.c_str(), SHELL_FONT_MONO, 26.0f, SHELL_SOFT);
	}

	// Bottom three themed buttons.
	float const bh = 96.0f;
	float const by = HEIGHT - 48.0f - bh;
	float const gap = 24.0f;
	float const bw = (INNER_W - gap * 2.0f) / 3.0f;
	bool const can_notes = !Snap.patch_notes.empty();
	bool const can_update = !Snap.is_offline_only && !Snap.Is_Busy();

	Button(canvas, PAD, by, bw, bh, "REMIND ME LATER", HIT_REMIND, 0, false, true);
	Button(canvas, PAD + bw + gap, by, bw, bh, "PATCH NOTES", HIT_NOTES, 0, false, can_notes);
	Button(canvas, PAD + (bw + gap) * 2.0f, by, INNER_W - (bw + gap) * 2.0f, bh, "UPDATE & RESTART", HIT_UPDATE, 0, true, can_update);
}


int UpdateAvailableDialogClass::Click(int id, int arg, int direction)
{
	(void)arg;
	(void)direction;
	switch (id) {
		case HIT_REMIND:
			if (!OverrideMode) {
				UpdateService::Instance().Remind_Me_Later();
			}
			return(UPD_AVAIL_CLOSED);

		case HIT_NOTES:
			if (!Snap.patch_notes.empty()) {
				return(UPD_AVAIL_SHOW_NOTES);
			}
			return(-1);

		case HIT_UPDATE:
			if (!Snap.is_offline_only && !Snap.Is_Busy()) {
				return(UPD_AVAIL_START_DOWNLOAD);
			}
			return(-1);

		default:
			return(-1);
	}
}


int UpdateAvailableDialogClass::Key(int code, int key)
{
	(void)key;
	if (code == VK_ESCAPE) {
		return(UPD_AVAIL_CLOSED);
	}
	if (code == VK_RETURN && !Snap.is_offline_only && !Snap.Is_Busy()) {
		return(UPD_AVAIL_START_DOWNLOAD);
	}
	return(-1);
}


//---------------------------------------------------------------------------------------
// Dedicated scrollable Patch Notes modal (opened from Update Available -> Patch Notes)
//---------------------------------------------------------------------------------------

class PatchNotesDialogClass : public ShellScreenClass
{
	public:
		PatchNotesDialogClass(UpdateSnapshot const * snapshot_override = nullptr);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Release(int id, int arg) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual int Abandoned(void) override {return(NOTES_CLOSED);}
		virtual float Box_Width(void) const override {return(WIDTH);}
		virtual float Box_Height(void) const override {return(HEIGHT);}

	private:
		enum HitIdType {
			HIT_BACK = 1,
			HIT_REMIND,
			HIT_UPDATE,
			HIT_WHEEL,
			HIT_SCROLL
		};

		static constexpr float WIDTH = 1840.0f;
		static constexpr float HEIGHT = 1040.0f;
		static constexpr float PAD = 64.0f;
		static constexpr float INNER_W = WIDTH - PAD * 2.0f;
		static constexpr float LINE_H = 46.0f;
		static constexpr int VISIBLE_LINES = 15;

		void Ensure_Notes(ShellCanvasClass & canvas);

		bool OverrideMode = false;
		UpdateSnapshot Snap;
		std::vector<NoteLineType> NoteLines;
		bool Built = false;
		int Scroll = 0;
		ShellRowScrollClass Bar;
};


PatchNotesDialogClass::PatchNotesDialogClass(UpdateSnapshot const * snapshot_override)
{
	Use_Backdrop(150);
	Use_MenuStudio_Skin();
	if (snapshot_override != nullptr) {
		OverrideMode = true;
		Snap = *snapshot_override;
	} else {
		Snap = UpdateService::Instance().Snapshot();
	}
}


void PatchNotesDialogClass::Ensure_Notes(ShellCanvasClass & canvas)
{
	if (Built) {
		return;
	}
	Built = true;
	std::string const source = Snap.patch_notes.empty()
		? std::string("No release notes available.")
		: Snap.patch_notes;
	NoteLines = Wrap_Patch_Notes(canvas, source, INNER_W - 116.0f);
}


void PatchNotesDialogClass::Render(ShellCanvasClass & canvas)
{
	Ensure_Notes(canvas);

	unsigned const trim = Shell_Highlight(canvas);
	canvas.Fill(0.0f, 0.0f, WIDTH, 3.0f, trim);
	canvas.Fill(0.0f, HEIGHT - 3.0f, WIDTH, 3.0f, trim);

	std::string const release = Snap.latest_release_id.empty()
		? std::string("NEW RELEASE")
		: Shell_Upper(Snap.latest_release_id.c_str());
	std::string const header = std::string("PATCH NOTES ") + EM_DASH + " " + release;
	Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "UPD", header.c_str(), SHELL_AMBER);

	float const box_y = 98.0f;
	float const box_h = 758.0f;
	Shell_Open_Ground(canvas, PAD, box_y, INNER_W, box_h);
	canvas.Fill(PAD, box_y, 6.0f, box_h, trim);

	int const total = (int)NoteLines.size();
	int const max_scroll = std::max(0, total - VISIBLE_LINES);
	Scroll = std::clamp(Scroll, 0, max_scroll);

	float const view_x = PAD + 32.0f;
	float const view_y = box_y + 32.0f;
	float const view_w = INNER_W - 108.0f;
	float const view_h = VISIBLE_LINES * LINE_H;

	Hit(PAD, box_y, INNER_W - 44.0f, box_h, HIT_WHEEL, 0, SHELL_HIT_PLAIN);

	canvas.Set_Clip(view_x - 4.0f, view_y, view_w + 8.0f, view_h);
	for (int i = 0; i < VISIBLE_LINES && Scroll + i < total; ++i) {
		NoteLineType const & nl = NoteLines[(size_t)(Scroll + i)];
		float const ry = view_y + i * LINE_H;
		if (nl.Text.empty()) continue;
		if (nl.Heading) {
			canvas.Text(view_x, ry + 6.0f, nl.Text.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, trim);
		} else if (nl.Bullet) {
			canvas.Fill(view_x + 8.0f, ry + 18.0f, 9.0f, 9.0f, trim);
			canvas.Text(view_x + 32.0f, ry + 7.0f, nl.Text.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
		} else {
			canvas.Text(view_x, ry + 7.0f, nl.Text.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_SOFT);
		}
	}
	canvas.Clear_Clip();

	if (Bar.Draw(canvas, WIDTH - PAD - 12.0f, view_y, view_h, total, VISIBLE_LINES, Scroll, Is_Hover_Id(HIT_SCROLL))) {
		float const sb_w = ShellRowScrollClass::WIDTH;
		Hit(WIDTH - PAD - 12.0f - sb_w, view_y, sb_w, view_h, HIT_SCROLL, 0, SHELL_HIT_DRAG);
	}

	float const bh = 96.0f;
	float const by = HEIGHT - 48.0f - bh;
	float const right_edge = WIDTH - PAD;
	bool const can_update = !Snap.is_offline_only && !Snap.Is_Busy();

	Button(canvas, PAD, by, 340.0f, bh, "BACK", HIT_BACK, 0, false, true);
	Button(canvas, right_edge - 480.0f - 24.0f - 460.0f, by, 460.0f, bh, "REMIND ME LATER", HIT_REMIND, 0, false, true);
	Button(canvas, right_edge - 480.0f, by, 480.0f, bh, "UPDATE & RESTART", HIT_UPDATE, 0, true, can_update);
}


int PatchNotesDialogClass::Click(int id, int arg, int direction)
{
	(void)arg;
	(void)direction;
	switch (id) {
		case HIT_BACK:
			return(NOTES_BACK);
		case HIT_REMIND:
			if (!OverrideMode) {
				UpdateService::Instance().Remind_Me_Later();
			}
			return(NOTES_CLOSED);
		case HIT_UPDATE:
			if (!Snap.is_offline_only && !Snap.Is_Busy()) {
				return(NOTES_START_DOWNLOAD);
			}
			return(-1);
		default:
			return(-1);
	}
}


int PatchNotesDialogClass::Key(int code, int key)
{
	(void)key;
	int const max_scroll = std::max(0, (int)NoteLines.size() - VISIBLE_LINES);
	if (code == VK_UP) {
		Scroll = std::clamp(Scroll - 1, 0, max_scroll);
		Dirty = true;
		return(-1);
	}
	if (code == VK_DOWN) {
		Scroll = std::clamp(Scroll + 1, 0, max_scroll);
		Dirty = true;
		return(-1);
	}
	if (code == VK_PRIOR) {
		Scroll = std::clamp(Scroll - VISIBLE_LINES, 0, max_scroll);
		Dirty = true;
		return(-1);
	}
	if (code == VK_NEXT) {
		Scroll = std::clamp(Scroll + VISIBLE_LINES, 0, max_scroll);
		Dirty = true;
		return(-1);
	}
	if (code == VK_HOME) {
		Scroll = 0;
		Dirty = true;
		return(-1);
	}
	if (code == VK_END) {
		Scroll = max_scroll;
		Dirty = true;
		return(-1);
	}
	if (code == VK_ESCAPE || code == VK_BACK) {
		return(NOTES_BACK);
	}
	return(-1);
}


void PatchNotesDialogClass::Drag(int id, int arg, float fraction)
{
	(void)arg;
	if (id == HIT_SCROLL) {
		int const max_scroll = std::max(0, (int)NoteLines.size() - VISIBLE_LINES);
		Scroll = std::clamp(Bar.Drag(fraction), 0, max_scroll);
		Dirty = true;
	}
}


void PatchNotesDialogClass::Release(int id, int arg)
{
	(void)arg;
	if (id == HIT_SCROLL) {
		Bar.Release();
	}
}


void PatchNotesDialogClass::Wheel(int id, int arg, int steps)
{
	(void)arg;
	if (id == HIT_WHEEL || id == HIT_SCROLL) {
		int const max_scroll = std::max(0, (int)NoteLines.size() - VISIBLE_LINES);
		Scroll = std::clamp(Scroll - steps * 3, 0, max_scroll);
		Dirty = true;
	}
}


//---------------------------------------------------------------------------------------
// Compact Progress / Check / Status / Error modal dialog
//---------------------------------------------------------------------------------------

class UpdateProgressDialogClass : public ShellScreenClass
{
	public:
		UpdateProgressDialogClass(UpdateProgressIntentType intent, UpdateSnapshot const * snapshot_override = nullptr);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual bool Tick(DWORD now) override;
		virtual int Poll(void) override;
		virtual bool Runs_Unfocused(void) const override {return(true);}
		virtual int Abandoned(void) override {return(UPD_PROG_CLOSED);}
		virtual float Box_Width(void) const override {return(WIDTH);}
		virtual float Box_Height(void) const override {return(HEIGHT);}

	private:
		enum HitIdType {
			HIT_CANCEL = 1,
			HIT_CLOSE,
			HIT_RETRY
		};

		static constexpr float WIDTH = 1640.0f;
		static constexpr float HEIGHT = 486.0f;
		static constexpr float PAD = 64.0f;
		static constexpr float INNER_W = WIDTH - PAD * 2.0f;
		static constexpr DWORD RESTART_BEAT_MS = 240;

		UpdateProgressIntentType Intent;
		bool OverrideMode = false;
		UpdateSnapshot Snap;
		uint64_t LastRevision = 0;
		bool Cancelling = false;
		bool LaunchAttempted = false;
		DWORD ReadyTick = 0;
		DWORD LastAnimTick = 0;
};


UpdateProgressDialogClass::UpdateProgressDialogClass(UpdateProgressIntentType intent, UpdateSnapshot const * snapshot_override) :
	Intent(intent)
{
	Use_Backdrop(150);
	Use_MenuStudio_Skin();
	if (snapshot_override != nullptr) {
		OverrideMode = true;
		Snap = *snapshot_override;
		LastRevision = Snap.revision;
	} else {
		Snap = UpdateService::Instance().Snapshot();
		LastRevision = Snap.revision;
	}
}


bool UpdateProgressDialogClass::Tick(DWORD now)
{
	if (OverrideMode) {
		return(false);
	}
	bool changed = false;
	uint64_t const rev = UpdateService::Instance().Revision();
	if (rev != LastRevision) {
		Snap = UpdateService::Instance().Snapshot();
		LastRevision = rev;
		if (!Snap.Is_Busy()) {
			Cancelling = false;
		}
		changed = true;
	}

	if (Snap.phase == UpdatePhase::ReadyToRestart && ReadyTick == 0) {
		ReadyTick = now;
		changed = true;
	} else if (Snap.phase != UpdatePhase::ReadyToRestart) {
		ReadyTick = 0;
		LaunchAttempted = false;
	}

	// Keep the indeterminate sweep and busy spinner moving smoothly at ~20 Hz.
	if (Snap.Is_Busy() || Snap.phase == UpdatePhase::ReadyToRestart) {
		if (LastAnimTick == 0 || now - LastAnimTick >= 50) {
			LastAnimTick = now;
			changed = true;
		}
	}
	return(changed);
}


int UpdateProgressDialogClass::Poll(void)
{
	if (OverrideMode) {
		return(-1);
	}
	if (UpdateService::Instance().Is_Exit_Requested()) {
		return(UPD_PROG_EXIT_FOR_UPDATE);
	}

	// Manual Check for Updates hands off straight to Update Available when a release is found.
	if (Intent == INTENT_CHECK && Snap.phase == UpdatePhase::UpdateAvailable && Snap.has_update && !Cancelling) {
		return(UPD_PROG_SHOW_AVAILABLE);
	}

	// Verify & Repair hands off to the dedicated affected-files modal when repair is needed.
	if (Intent == INTENT_VERIFY && Snap.phase == UpdatePhase::VerifyNeedsRepair && !Cancelling) {
		return(UPD_PROG_SHOW_VERIFY_RESULT);
	}

	// Close cleanly once a user-requested cancellation finishes.
	if (Cancelling && !Snap.Is_Busy()) {
		Cancelling = false;
		if (Snap.phase == UpdatePhase::Idle || Snap.phase == UpdatePhase::UpToDate
			|| Snap.phase == UpdatePhase::UpdateAvailable || Snap.phase == UpdatePhase::VerifyNeedsRepair) {
			return(UPD_PROG_CLOSED);
		}
	}

	// Present "Restarting to apply update..." briefly before launching TSDE-Updater.exe and exiting.
	if (Snap.phase == UpdatePhase::ReadyToRestart && !LaunchAttempted) {
		DWORD const now = GetTickCount();
		if (ReadyTick != 0 && now - ReadyTick >= RESTART_BEAT_MS) {
			LaunchAttempted = true;
			bool const launched = UpdateService::Instance().Launch_Staged_Update_And_Exit();
			Snap = UpdateService::Instance().Snapshot();
			LastRevision = Snap.revision;
			Dirty = true;
			if (launched && UpdateService::Instance().Is_Exit_Requested()) {
				return(UPD_PROG_EXIT_FOR_UPDATE);
			}
		}
	}

	return(-1);
}


void UpdateProgressDialogClass::Render(ShellCanvasClass & canvas)
{
	unsigned const trim = Shell_Highlight(canvas);
	bool const is_verify = (Intent == INTENT_VERIFY);
	bool const is_repair = (Intent == INTENT_REPAIR || Snap.is_repair_operation);
	bool const is_error = (Snap.phase == UpdatePhase::Error);
	bool const is_restarting = (Snap.phase == UpdatePhase::ReadyToRestart || Snap.phase == UpdatePhase::Restarting);
	bool const is_busy = Snap.Is_Busy() || is_restarting;

	unsigned head_bar = SHELL_AMBER;
	if (is_error) head_bar = SHELL_RED;
	else if (Snap.phase == UpdatePhase::UpToDate || Snap.phase == UpdatePhase::VerifyClean || is_restarting) head_bar = SHELL_GREEN;

	canvas.Fill(0.0f, 0.0f, WIDTH, 3.0f, is_error ? SHELL_RED : trim);
	canvas.Fill(0.0f, HEIGHT - 3.0f, WIDTH, 3.0f, is_error ? SHELL_RED : trim);

	std::string head_title;
	char const * head_code = (is_verify || is_repair) ? "VRF" : "UPD";
	if (Intent == INTENT_CHECK) {
		head_title = "CHECK FOR UPDATES";
	} else if (is_verify) {
		head_title = "VERIFY & REPAIR";
	} else if (is_repair) {
		head_title = "REPAIRING";
	} else if (!Snap.latest_release_id.empty()) {
		head_title = std::string("UPDATING ") + EM_DASH + " " + Shell_Upper(Snap.latest_release_id.c_str());
	} else {
		head_title = "UPDATING";
	}
	Panel_Head(canvas, 0.0f, 0.0f, WIDTH, head_code, head_title.c_str(), head_bar);

	DWORD const now = GetTickCount();

	if (is_busy) {
		float const stage_y = 114.0f;
		Icon(canvas, is_restarting ? SHELL_ICON_ONLINE : SHELL_ICON_BUSY, PAD + 18.0f, stage_y + 20.0f, 16.0f, is_restarting ? SHELL_GREEN : trim);
		std::string const stage = Stage_Text_For(Snap, Intent);
		Fit_Line(canvas, PAD + 52.0f, stage_y + 2.0f, INNER_W - 210.0f, stage.c_str(), SHELL_FONT_DISPLAY, 32.0f, SHELL_WHITE);

		// Compute determinate fraction, or -1 for indeterminate sweep.
		float fraction = -1.0f;
		if (is_restarting) {
			fraction = 1.0f;
		} else if (Snap.phase == UpdatePhase::Downloading && Snap.bytes_total > 0) {
			fraction = std::clamp((float)((double)Snap.bytes_done / (double)Snap.bytes_total), 0.0f, 1.0f);
		} else if (Snap.phase == UpdatePhase::VerifyingStaged && Snap.files_total > 0) {
			fraction = std::clamp((float)((double)Snap.files_done / (double)Snap.files_total), 0.0f, 1.0f);
		} else if ((Snap.phase == UpdatePhase::Verifying || Snap.phase == UpdatePhase::Scanning) && Snap.verify_total_count > 0) {
			fraction = std::clamp((float)((double)Snap.verify_checked_count / (double)Snap.verify_total_count), 0.0f, 1.0f);
		} else if (Snap.files_total > 0 && Snap.files_done > 0) {
			fraction = std::clamp((float)((double)Snap.files_done / (double)Snap.files_total), 0.0f, 1.0f);
		}

		if (fraction >= 0.0f) {
			char pct[16];
			snprintf(pct, sizeof(pct), "%d%%", (int)std::lround(fraction * 100.0f));
			Digits(canvas, WIDTH - PAD, stage_y + 4.0f, pct, SHELL_FONT_MONO, 30.0f, is_restarting ? SHELL_GREEN : trim, SHELL_ALIGN_RIGHT, 0.08f);
		}

		float const bar_y = 180.0f;
		float const bar_h = 20.0f;
		canvas.Fill(PAD, bar_y, INNER_W, bar_h, SHELL_RULE);
		if (fraction >= 0.0f) {
			float const fill_w = INNER_W * fraction;
			canvas.Fill(PAD, bar_y, fill_w, bar_h, is_restarting ? SHELL_GREEN : trim);
			if (fill_w > 14.0f && !is_restarting) {
				canvas.Fill(PAD + fill_w - 10.0f, bar_y, 10.0f, bar_h, SHELL_WHITE, 220);
			}
		} else {
			float const sweep_w = std::max(180.0f, INNER_W * 0.22f);
			float const phase = (float)(now % 1400) / 1400.0f;
			float const sx = PAD + (INNER_W - sweep_w) * phase;
			canvas.Fill(sx, bar_y, sweep_w, bar_h, trim, 210);
			canvas.Fill(sx + sweep_w * 0.25f, bar_y, sweep_w * 0.5f, bar_h, SHELL_WHITE, 140);
		}

		// Compact byte / file count line.
		float const stat_y = 224.0f;
		std::string left_stat;
		std::string right_stat;
		if (Snap.phase == UpdatePhase::Downloading || Snap.phase == UpdatePhase::VerifyingStaged) {
			if (Snap.bytes_total > 0) {
				left_stat = UpdateService::Format_Byte_Size(Snap.bytes_done) + " / " + UpdateService::Format_Byte_Size(Snap.bytes_total);
			} else if (Snap.bytes_done > 0) {
				left_stat = UpdateService::Format_Byte_Size(Snap.bytes_done);
			}
			if (Snap.files_total > 0) {
				right_stat = std::to_string(Snap.files_done) + " / " + std::to_string(Snap.files_total) + " files";
			}
		} else if (Snap.phase == UpdatePhase::Verifying || Snap.phase == UpdatePhase::Scanning) {
			if (Snap.verify_total_count > 0) {
				left_stat = std::to_string(Snap.verify_checked_count) + " / " + std::to_string(Snap.verify_total_count) + " files";
			} else if (Snap.files_total > 0) {
				left_stat = std::to_string(Snap.files_done) + " / " + std::to_string(Snap.files_total) + " files";
			}
		}

		if (!left_stat.empty()) {
			Digits(canvas, PAD, stat_y, left_stat.c_str(), SHELL_FONT_MONO, 25.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
		}
		if (!right_stat.empty()) {
			Digits(canvas, WIDTH - PAD, stat_y, right_stat.c_str(), SHELL_FONT_MONO, 24.0f, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.06f);
		}

		// Subtle active filename (only while actively transferring/scanning).
		if (!is_restarting && !Snap.current_file.empty()) {
			Fit_Line(canvas, PAD, 274.0f, INNER_W, Snap.current_file.c_str(), SHELL_FONT_MONO, 21.0f, SHELL_MUTED);
		}
	} else if (Snap.phase == UpdatePhase::UpToDate || Snap.phase == UpdatePhase::VerifyClean) {
		bool const clean = (Snap.phase == UpdatePhase::VerifyClean);
		Icon(canvas, SHELL_ICON_ONLINE, PAD + 22.0f, 152.0f, 20.0f, SHELL_GREEN);
		canvas.Text(PAD + 64.0f, 130.0f,
			clean ? "ALL FILES VERIFIED" : "UP TO DATE",
			SHELL_FONT_DISPLAY, 36.0f, SHELL_GREEN, SHELL_ALIGN_LEFT, 0.08f);

		std::string const ver = Effective_Current_Version(Snap);
		std::string const msg = clean
			? ("All " + std::to_string(Snap.verify_checked_count) + " files verified.")
			: ("You are running the latest version (" + ver + ").");
		Fit_Line(canvas, PAD, 212.0f, INNER_W, msg.c_str(), SHELL_FONT_BODY, 32.0f, SHELL_WHITE);
	} else if (is_error) {
		Icon(canvas, SHELL_ICON_WARNING, PAD + 22.0f, 146.0f, 20.0f, SHELL_RED);
		canvas.Text(PAD + 64.0f, 124.0f,
			is_verify ? "VERIFICATION FAILED" : "UPDATE FAILED",
			SHELL_FONT_DISPLAY, 34.0f, SHELL_RED, SHELL_ALIGN_LEFT, 0.08f);

		std::string const err = Snap.error_message.empty()
			? std::string("Could not complete the operation. Check your connection and try again.")
			: Snap.error_message;
		std::vector<std::string> elines = Shell_Wrap(canvas, err.c_str(), SHELL_FONT_BODY, 28.0f, INNER_W);
		float ey = 192.0f;
		for (int i = 0; i < (int)elines.size() && i < 3; ++i) {
			canvas.Text(PAD, ey, elines[(size_t)i].c_str(), SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
			ey += 42.0f;
		}
	} else {
		canvas.Text(PAD, 148.0f, "CANCELLED", SHELL_FONT_DISPLAY, 34.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.08f);
		canvas.Text(PAD, 210.0f, "Operation cancelled.", SHELL_FONT_BODY, 30.0f, SHELL_SOFT);
	}

	// Bottom buttons.
	float const bh = 96.0f;
	float const by = HEIGHT - 48.0f - bh;
	float const right_edge = WIDTH - PAD;
	if (is_restarting) {
		Button(canvas, right_edge - 400.0f, by, 400.0f, bh, "RESTARTING" SHELL_ELLIPSIS, HIT_CLOSE, 0, true, false);
	} else if (is_busy) {
		bool const allow_cancel = Snap.can_cancel && !Cancelling;
		Button(canvas, right_edge - 360.0f, by, 360.0f, bh, Cancelling ? "CANCELLING" SHELL_ELLIPSIS : "CANCEL", HIT_CANCEL, 0, false, allow_cancel);
	} else if (is_error && Snap.can_retry) {
		float const bw = 340.0f;
		Button(canvas, right_edge - bw * 2.0f - 24.0f, by, bw, bh, "CLOSE", HIT_CLOSE, 0, false, true);
		Button(canvas, right_edge - bw, by, bw, bh, "RETRY", HIT_RETRY, 0, true, true);
	} else {
		Button(canvas, right_edge - 340.0f, by, 340.0f, bh, "CLOSE", HIT_CLOSE, 0, true, true);
	}
}


int UpdateProgressDialogClass::Click(int id, int arg, int direction)
{
	(void)arg;
	(void)direction;
	switch (id) {
		case HIT_CANCEL:
			if (!OverrideMode && Snap.can_cancel && !Cancelling) {
				Cancelling = true;
				UpdateService::Instance().Cancel();
				Dirty = true;
			}
			return(-1);

		case HIT_CLOSE:
			if (!OverrideMode && !Snap.Is_Busy() && Snap.phase != UpdatePhase::ReadyToRestart) {
				UpdateService::Instance().Clear_Transient_State();
				return(UPD_PROG_CLOSED);
			}
			return(-1);

		case HIT_RETRY:
			if (!OverrideMode && Snap.phase == UpdatePhase::Error && Snap.can_retry) {
				Cancelling = false;
				LaunchAttempted = false;
				ReadyTick = 0;
				UpdateService::Instance().Retry_Last_Action();
				Snap = UpdateService::Instance().Snapshot();
				LastRevision = Snap.revision;
				Dirty = true;
			}
			return(-1);

		default:
			return(-1);
	}
}


int UpdateProgressDialogClass::Key(int code, int key)
{
	(void)key;
	bool const is_restarting = (Snap.phase == UpdatePhase::ReadyToRestart || Snap.phase == UpdatePhase::Restarting);
	if (code == VK_ESCAPE) {
		if (is_restarting) {
			return(-1);
		}
		if (Snap.Is_Busy()) {
			if (!OverrideMode && Snap.can_cancel && !Cancelling) {
				Cancelling = true;
				UpdateService::Instance().Cancel();
				Dirty = true;
			}
			return(-1);
		}
		if (!OverrideMode) {
			UpdateService::Instance().Clear_Transient_State();
		}
		return(UPD_PROG_CLOSED);
	}
	if (code == VK_RETURN && !Snap.Is_Busy() && !is_restarting) {
		if (Snap.phase == UpdatePhase::Error && Snap.can_retry) {
			return(Click(HIT_RETRY, 0, 1));
		}
		return(Click(HIT_CLOSE, 0, 1));
	}
	return(-1);
}


//---------------------------------------------------------------------------------------
// Verify & Repair result modal (shown only when missing or corrupted files are found)
//---------------------------------------------------------------------------------------

class VerifyResultDialogClass : public ShellScreenClass
{
	public:
		VerifyResultDialogClass(UpdateSnapshot const * snapshot_override = nullptr);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Release(int id, int arg) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual int Abandoned(void) override {return(VERIFY_RES_CLOSED);}
		virtual float Box_Width(void) const override {return(WIDTH);}
		virtual float Box_Height(void) const override {return(HEIGHT);}

	private:
		enum HitIdType {
			HIT_CLOSE = 1,
			HIT_REPAIR,
			HIT_WHEEL,
			HIT_SCROLL
		};

		static constexpr float WIDTH = 1680.0f;
		static constexpr float HEIGHT = 720.0f;
		static constexpr float PAD = 64.0f;
		static constexpr float INNER_W = WIDTH - PAD * 2.0f;
		static constexpr float ROW_H = 44.0f;
		static constexpr int VISIBLE_ROWS = 6;

		bool OverrideMode = false;
		UpdateSnapshot Snap;
		int Scroll = 0;
		ShellRowScrollClass Bar;
};


VerifyResultDialogClass::VerifyResultDialogClass(UpdateSnapshot const * snapshot_override)
{
	Use_Backdrop(150);
	Use_MenuStudio_Skin();
	if (snapshot_override != nullptr) {
		OverrideMode = true;
		Snap = *snapshot_override;
	} else {
		Snap = UpdateService::Instance().Snapshot();
	}
}


void VerifyResultDialogClass::Render(ShellCanvasClass & canvas)
{
	unsigned const trim = Shell_Highlight(canvas);
	canvas.Fill(0.0f, 0.0f, WIDTH, 3.0f, trim);
	canvas.Fill(0.0f, HEIGHT - 3.0f, WIDTH, 3.0f, trim);
	Panel_Head(canvas, 0.0f, 0.0f, WIDTH, "VRF", "VERIFY & REPAIR", SHELL_AMBER);

	uint64_t const repair_count = Snap.repair_file_count > 0
		? Snap.repair_file_count
		: (Snap.verify_missing_count + Snap.verify_corrupted_count);

	Icon(canvas, SHELL_ICON_WARNING, PAD + 18.0f, 122.0f, 18.0f, SHELL_AMBER);
	std::string headline;
	if (Snap.is_offline_only) {
		headline = std::to_string(repair_count) + (repair_count == 1 ? " file needs repair" : " files need repair")
			+ " " + EM_DASH + " offline package required.";
	} else {
		headline = std::to_string(repair_count) + (repair_count == 1 ? " file needs repair" : " files need repair")
			+ " " + EM_DASH + " " + UpdateService::Format_Byte_Size(Snap.repair_download_bytes) + " download.";
	}
	Fit_Line(canvas, PAD + 52.0f, 102.0f, INNER_W - 52.0f, headline.c_str(), SHELL_FONT_BODY_BOLD, 32.0f, SHELL_WHITE);

	char counts[160];
	snprintf(counts, sizeof(counts), "%llu MISSING   %s   %llu CORRUPTED   %s   %llu CHECKED",
		(unsigned long long)Snap.verify_missing_count, BULLET,
		(unsigned long long)Snap.verify_corrupted_count, BULLET,
		(unsigned long long)Snap.verify_checked_count);
	canvas.Text(PAD, 158.0f, counts, SHELL_FONT_MONO, 21.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.08f);

	// Affected files list.
	float const list_y = 204.0f;
	float const list_h = 340.0f;
	Shell_Open_Ground(canvas, PAD, list_y, INNER_W, list_h);
	canvas.Fill(PAD, list_y, 6.0f, list_h, SHELL_AMBER);
	canvas.Text(PAD + 32.0f, list_y + 18.0f, "AFFECTED FILES", SHELL_FONT_MONO, 19.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	Shell_Row_Rule(canvas, PAD + 32.0f, list_y + 52.0f, INNER_W - 64.0f);

	int const count = (int)Snap.verify_affected_files.size();
	int const max_scroll = std::max(0, count - VISIBLE_ROWS);
	Scroll = std::clamp(Scroll, 0, max_scroll);

	float const rows_y = list_y + 64.0f;
	float const rows_h = VISIBLE_ROWS * ROW_H;
	Hit(PAD, list_y + 54.0f, INNER_W - 44.0f, list_h - 56.0f, HIT_WHEEL, 0, SHELL_HIT_PLAIN);

	canvas.Set_Clip(PAD + 28.0f, rows_y, INNER_W - 96.0f, rows_h);
	for (int i = 0; i < VISIBLE_ROWS && Scroll + i < count; ++i) {
		float const ry = rows_y + i * ROW_H;
		if (i % 2 == 1) {
			canvas.Fill(PAD + 32.0f, ry, INNER_W - 104.0f, ROW_H - 4.0f, SHELL_PANEL2, 110);
		}
		Fit_Line(canvas, PAD + 44.0f, ry + 10.0f, INNER_W - 128.0f,
			Snap.verify_affected_files[(size_t)(Scroll + i)].c_str(),
			SHELL_FONT_MONO, 22.0f, SHELL_WHITE);
	}
	canvas.Clear_Clip();

	if (Bar.Draw(canvas, WIDTH - PAD - 12.0f, rows_y, rows_h, count, VISIBLE_ROWS, Scroll, Is_Hover_Id(HIT_SCROLL))) {
		float const sb_w = ShellRowScrollClass::WIDTH;
		Hit(WIDTH - PAD - 12.0f - sb_w, rows_y, sb_w, rows_h, HIT_SCROLL, 0, SHELL_HIT_DRAG);
	}

	// Bottom buttons.
	float const bh = 96.0f;
	float const by = HEIGHT - 48.0f - bh;
	float const right_edge = WIDTH - PAD;
	float const bw_repair = 460.0f;
	float const bw_close = 340.0f;
	Button(canvas, right_edge - bw_repair - 24.0f - bw_close, by, bw_close, bh, "CLOSE", HIT_CLOSE, 0, false, true);
	Button(canvas, right_edge - bw_repair, by, bw_repair, bh, "REPAIR & RESTART", HIT_REPAIR, 0, true, !Snap.is_offline_only);
}


int VerifyResultDialogClass::Click(int id, int arg, int direction)
{
	(void)arg;
	(void)direction;
	if (id == HIT_CLOSE) {
		if (!OverrideMode) {
			UpdateService::Instance().Clear_Transient_State();
		}
		return(VERIFY_RES_CLOSED);
	}
	if (id == HIT_REPAIR && !Snap.is_offline_only) {
		return(VERIFY_RES_START_REPAIR);
	}
	return(-1);
}


int VerifyResultDialogClass::Key(int code, int key)
{
	(void)key;
	if (code == VK_ESCAPE) {
		return(Click(HIT_CLOSE, 0, 1));
	}
	if (code == VK_RETURN && !Snap.is_offline_only) {
		return(VERIFY_RES_START_REPAIR);
	}
	int const max_scroll = std::max(0, (int)Snap.verify_affected_files.size() - VISIBLE_ROWS);
	if (code == VK_UP) {
		Scroll = std::clamp(Scroll - 1, 0, max_scroll);
		Dirty = true;
	} else if (code == VK_DOWN) {
		Scroll = std::clamp(Scroll + 1, 0, max_scroll);
		Dirty = true;
	}
	return(-1);
}


void VerifyResultDialogClass::Drag(int id, int arg, float fraction)
{
	(void)arg;
	if (id == HIT_SCROLL) {
		int const max_scroll = std::max(0, (int)Snap.verify_affected_files.size() - VISIBLE_ROWS);
		Scroll = std::clamp(Bar.Drag(fraction), 0, max_scroll);
		Dirty = true;
	}
}


void VerifyResultDialogClass::Release(int id, int arg)
{
	(void)arg;
	if (id == HIT_SCROLL) {
		Bar.Release();
	}
}


void VerifyResultDialogClass::Wheel(int id, int arg, int steps)
{
	(void)arg;
	if (id == HIT_WHEEL || id == HIT_SCROLL) {
		int const max_scroll = std::max(0, (int)Snap.verify_affected_files.size() - VISIBLE_ROWS);
		Scroll = std::clamp(Scroll - steps * 2, 0, max_scroll);
		Dirty = true;
	}
}


// Drives Update Available <-> Patch Notes -> Download Progress without ever nesting two HoloModals.
bool Run_Available_Flow(void)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(false);
	}
	if (UpdateService::Instance().Is_Match_Active()) {
		return(false);
	}

	bool start_download = false;
	for (;;) {
		int const avail_res = [&]() {
			UpdateAvailableDialogClass dialog;
			return(dialog.Run());
		}();
		if (avail_res == UPD_AVAIL_SHOW_NOTES) {
			int const notes_res = [&]() {
				PatchNotesDialogClass notes;
				return(notes.Run());
			}();
			if (notes_res == NOTES_BACK) {
				continue;
			}
			if (notes_res == NOTES_START_DOWNLOAD) {
				start_download = true;
			}
			break;
		}
		if (avail_res == UPD_AVAIL_START_DOWNLOAD) {
			start_download = true;
		}
		break;
	}

	if (start_download) {
		UpdateService::Instance().Start_Update_Download();
		UpdateProgressDialogClass progress(INTENT_DOWNLOAD);
		int const prog_res = progress.Run();
		return(prog_res == UPD_PROG_EXIT_FOR_UPDATE || UpdateService::Instance().Is_Exit_Requested());
	}
	return(UpdateService::Instance().Is_Exit_Requested());
}

} // namespace


float Shell_Update_Draw_Badge(
	ShellCanvasClass & canvas,
	float x,
	float y,
	float height,
	float max_width,
	bool holo,
	HoloPaletteType const * pal,
	bool hover,
	float * out_hit_x,
	float * out_hit_y,
	float * out_hit_w,
	float * out_hit_h)
{
	UpdateSnapshot const snap = UpdateService::Instance().Snapshot();
	if (!snap.show_menu_badge || !snap.has_update || snap.in_match || snap.latest_release_id.empty()) {
		return(0.0f);
	}
	if (max_width < 120.0f) {
		return(0.0f);
	}

	std::string label = "UPDATE " + Shell_Upper(snap.latest_release_id.c_str());
	float font_size = holo ? 23.0f : 21.0f;
	float const tracking = 0.11f;
	float const left_pad = 38.0f;
	float const right_pad = 20.0f;
	float const text_room = std::max(40.0f, max_width - left_pad - right_pad);

	if (holo) {
		HoloLineFitType const fit = Holo_Line_Fit(canvas, label.c_str(), SHELL_FONT_MONO, font_size, 17.0f, text_room, tracking);
		font_size = fit.Size;
		if (fit.Scrolls) {
			label = "UPDATE";
			font_size = holo ? 23.0f : 21.0f;
		}
	} else {
		float const measured = canvas.Measure(label.c_str(), SHELL_FONT_MONO, font_size, tracking);
		if (measured > text_room) {
			label = "UPDATE";
		}
	}

	float const tw = canvas.Measure(label.c_str(), SHELL_FONT_MONO, font_size, tracking);
	float const w = std::min(max_width, left_pad + tw + right_pad);
	float const ty = Holo_Css_Text(y + (height - font_size * 1.25f) * 0.5f, font_size);
	float const dot_cx = x + 21.0f;
	float const dot_cy = y + height * 0.5f;

	if (holo && pal != nullptr) {
		unsigned const signal = pal->Signal;
		unsigned const wash = pal->WashInk;
		canvas.Fill(x, y, w, height, pal->RowBg, hover ? 230 : 190);
		canvas.Fill_Linear_Gradient(x, y, w, height, wash, hover ? 156 : 86, wash, hover ? 48 : 20, false, 1.3f);
		canvas.Frame(x, y, w, height, 2.0f, signal, hover ? 245 : 165);
		canvas.Fill(x, y, 5.0f, height, signal, 255);
		canvas.Ellipse(dot_cx, dot_cy, 8.5f, 8.5f, signal, hover ? 104 : 68);
		canvas.Ellipse(dot_cx, dot_cy, 4.5f, 4.5f, signal, 255);
		canvas.Text(x + left_pad + 1.5f, ty + 1.5f, label.c_str(), SHELL_FONT_MONO, font_size, 0x000000, SHELL_ALIGN_LEFT, tracking, 185);
		canvas.Text(x + left_pad, ty, label.c_str(), SHELL_FONT_MONO, font_size, hover ? pal->White : signal, SHELL_ALIGN_LEFT, tracking, 255);
	} else {
		unsigned const accent = hover ? SHELL_WHITE : SHELL_AMBER;
		canvas.Fill(x, y, w, height, hover ? SHELL_PANEL2 : SHELL_PANEL);
		canvas.Frame(x, y, w, height, 2.0f, accent);
		canvas.Fill(x, y, 5.0f, height, SHELL_AMBER);
		canvas.Ellipse(dot_cx, dot_cy, 4.5f, 4.5f, SHELL_AMBER);
		canvas.Text(x + left_pad, ty, label.c_str(), SHELL_FONT_MONO, font_size, accent, SHELL_ALIGN_LEFT, tracking);
	}

	if (out_hit_x != nullptr) *out_hit_x = x - 6.0f;
	if (out_hit_y != nullptr) *out_hit_y = y - 6.0f;
	if (out_hit_w != nullptr) *out_hit_w = w + 12.0f;
	if (out_hit_h != nullptr) *out_hit_h = height + 12.0f;
	return(w);
}


bool Shell_Update_Run_Available(void)
{
	return(Run_Available_Flow());
}


bool Shell_Update_Run_Check(void)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(false);
	}
	if (UpdateService::Instance().Is_Match_Active()) {
		return(false);
	}
	UpdateService::Instance().Check_For_Updates();
	int const res = [&]() {
		UpdateProgressDialogClass progress(INTENT_CHECK);
		return(progress.Run());
	}();
	if (res == UPD_PROG_SHOW_AVAILABLE) {
		return(Run_Available_Flow());
	}
	return(res == UPD_PROG_EXIT_FOR_UPDATE || UpdateService::Instance().Is_Exit_Requested());
}


bool Shell_Update_Run_Verify(void)
{
	if (!Shell_Dialogs_Available() || !Shell_Menu_Available()) {
		return(false);
	}
	if (UpdateService::Instance().Is_Match_Active()) {
		return(false);
	}
	UpdateService::Instance().Start_Verify_And_Repair();
	int const res = [&]() {
		UpdateProgressDialogClass progress(INTENT_VERIFY);
		return(progress.Run());
	}();
	if (res == UPD_PROG_SHOW_VERIFY_RESULT) {
		int const vres = [&]() {
			VerifyResultDialogClass result;
			return(result.Run());
		}();
		if (vres == VERIFY_RES_START_REPAIR) {
			UpdateService::Instance().Start_Repair_Download();
			UpdateProgressDialogClass repair(INTENT_REPAIR);
			int const rres = repair.Run();
			return(rres == UPD_PROG_EXIT_FOR_UPDATE || UpdateService::Instance().Is_Exit_Requested());
		}
	}
	return(res == UPD_PROG_EXIT_FOR_UPDATE || UpdateService::Instance().Is_Exit_Requested());
}


void Shell_Update_Holo_Shoot(
	void (*shoot)(void * context, char const * state),
	void * context,
	UpdateSnapshot const * override_progress)
{
	if (!Shell_Menu_Available() || shoot == nullptr) {
		return;
	}
	{
		UpdateAvailableDialogClass avail;
		avail.Begin();
		avail.Shot_Modal_Frame();
		shoot(context, "available");
		avail.End();
	}
	{
		PatchNotesDialogClass notes;
		notes.Begin();
		notes.Shot_Modal_Frame();
		shoot(context, "patchnotes");
		notes.End();
	}
	if (override_progress != nullptr) {
		if (override_progress->phase == UpdatePhase::VerifyNeedsRepair) {
			VerifyResultDialogClass verify(override_progress);
			verify.Begin();
			verify.Shot_Modal_Frame();
			shoot(context, "verify");
			verify.End();
		} else {
			UpdateProgressDialogClass prog(INTENT_DOWNLOAD, override_progress);
			prog.Begin();
			prog.Shot_Modal_Frame();
			shoot(context, "progress");
			prog.End();
		}
	}
}
