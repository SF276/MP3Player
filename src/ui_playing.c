#include <math.h>
#include <stdio.h>
#include <string.h>
#include "pd_globals.h"
#include "ui_common.h"
#include "player.h"

// ---------- waveform visualizer ----------

#define WF_NUM_BARS  15
#define WF_BAR_W      6
#define WF_GAP        2

// Smoothed bar heights (0..1). Persist across frames for decay effect.
static float wf_bars[WF_NUM_BARS] = {0};
static float wf_time = 0.0f;
static unsigned int wf_last_ms = 0;

static void waveform_update_and_draw(int x, int y, int w, int max_h)
{
	// Delta time.
	unsigned int now = pd->system->getCurrentTimeMilliseconds();
	float dt = (wf_last_ms == 0) ? 0.016f : (float)(now - wf_last_ms) / 1000.0f;
	if (dt > 0.1f) dt = 0.1f; // clamp after pauses
	wf_last_ms = now;

	// Only advance the animation clock while playing.
	if (player_is_playing()) {
		wf_time += dt;
	}
	float t = wf_time;

	// Global energy modulation — slow breathing.
	float energy = 0.65f + 0.25f * sinf(t * 0.5f) + 0.1f * sinf(t * 0.83f + 0.5f);

	// Centering within the provided width.
	int total_w = WF_NUM_BARS * (WF_BAR_W + WF_GAP) - WF_GAP;
	int start_x = x + (w - total_w) / 2;

	// Scroll speed — phase offset that makes the pattern drift right-to-left.
	float scroll = t * 2.5f;

	for (int i = 0; i < WF_NUM_BARS; i++) {
		float p = (float)i / (float)(WF_NUM_BARS - 1); // 0..1 across bars

		// Layered sine waves with scroll offset for right-to-left motion.
		// Adding time to the position-phase makes crests move leftward.
		float v = 0.0f;
		v += 0.30f * sinf(p * 13.0f + scroll * 1.7f);
		v += 0.25f * sinf(p * 7.5f  + scroll * 1.1f);
		v += 0.15f * sinf(p * 21.0f + scroll * 2.3f);
		v += 0.20f * sinf(p * 4.5f  + scroll * 0.7f);
		v += 0.10f * sinf(p * 30.0f + scroll * 3.5f); // fast shimmer

		// Normalize from [-1,1] to [0,1].
		v = (v + 1.0f) * 0.5f;

		float target = v * energy;

		// Clamp.
		if (target < 0.05f) target = 0.05f;
		if (target > 1.0f) target = 1.0f;

		if (player_is_playing()) {
			// Smooth toward target: fast attack, slower decay.
			float speed = (target > wf_bars[i]) ? 12.0f : 5.0f;
			float blend = speed * dt;
			if (blend > 1.0f) blend = 1.0f;
			wf_bars[i] += (target - wf_bars[i]) * blend;
		} else {
			// When paused, only decay toward zero.
			wf_bars[i] *= (1.0f - 3.0f * dt);
			if (wf_bars[i] < 0.01f) wf_bars[i] = 0.0f;
		}

		int bar_h = (int)(wf_bars[i] * (float)max_h);
		if (bar_h < 1) bar_h = 1;

		int bx = start_x + i * (WF_BAR_W + WF_GAP);
		int by = y + max_h - bar_h;
		pd->graphics->fillRect(bx, by, WF_BAR_W, bar_h, kColorBlack);
	}
}

// ---------- Now Playing view ----------

// Layout constants for two-panel split (~2:1 ratio).
#define DIVIDER_X   266
#define LEFT_PAD     12
#define RIGHT_PAD     8
#define LEFT_W      (DIVIDER_X - LEFT_PAD - 6)   // text width in left panel
#define RIGHT_X     (DIVIDER_X + 6)
#define RIGHT_W     (SCREEN_W - RIGHT_X - RIGHT_PAD)

void ui_playing_draw(Library* lib, UIState* ui)
{
	ui_draw_header("Now Playing");

	// Vertical divider.
	pd->graphics->drawLine(DIVIDER_X, 32, DIVIDER_X, SCREEN_H, 1, kColorBlack);

	int album_idx = player_get_album_idx();
	int track_idx = player_get_track_idx();

	// --- Left panel: song info ---
	if (album_idx >= 0 && album_idx < lib->album_count) {
		Album* a = &lib->albums[album_idx];
		if (track_idx >= 0 && track_idx < a->track_count) {
			Track* t = &a->tracks[track_idx];

			const char* title = t->title ? t->title : "(unknown)";
			const char* artist = (t->artist && t->artist[0] != '\0') ? t->artist : "";

			// Measure the lockup height to vertically center it.
			// Title: 20px, album: 16px, artist: 16px (if present), 6px gaps.
			int title_h = 20;
			int album_h = 16;
			int gap = 6;
			int lockup_h = title_h + gap + album_h;
			if (artist[0] != '\0') {
				lockup_h += gap + 16;
			}

			// Center within the left panel content area (y=32 to y=210).
			int panel_top = 32;
			int panel_bot = 210;
			int lockup_y = panel_top + (panel_bot - panel_top - lockup_h) / 2;

			// Song title — Roobert 11 Bold, single line, truncated.
			pd->graphics->setFont(ui_get_title_font());
			pd->graphics->drawTextInRect(title, strlen(title), kUTF8Encoding,
				LEFT_PAD, lockup_y, LEFT_W, title_h, kWrapClip, kAlignTextLeft);

			// Album name — Roobert 10 Bold, single line, truncated.
			pd->graphics->setFont(ui_get_small_font());
			pd->graphics->drawTextInRect(a->name, strlen(a->name), kUTF8Encoding,
				LEFT_PAD, lockup_y + title_h + gap, LEFT_W, album_h, kWrapClip, kAlignTextLeft);

			// Artist name — Roobert 10 Bold, single line, truncated.
			if (artist[0] != '\0') {
				pd->graphics->drawTextInRect(artist, strlen(artist), kUTF8Encoding,
					LEFT_PAD, lockup_y + title_h + gap + album_h + gap, LEFT_W, 16, kWrapClip, kAlignTextLeft);
			}

			pd->graphics->setFont(ui_get_font());
		}
	}

	// Button hints — bottom of left panel.
	const char* b_hint = "B: Back";
	pd->graphics->drawText(b_hint, strlen(b_hint), kUTF8Encoding, LEFT_PAD, 216);

	const char* a_hint = player_is_playing() ? "A: Pause" : "A: Play";
	int a_hint_w = pd->graphics->getTextWidth(ui_get_font(), a_hint, strlen(a_hint), kUTF8Encoding, 0);
	pd->graphics->drawText(a_hint, strlen(a_hint), kUTF8Encoding,
		DIVIDER_X - 6 - a_hint_w, 216);

	// --- Right panel: waveform + time ---

	// Waveform — tall, filling most of the right panel.
	waveform_update_and_draw(RIGHT_X, 40, RIGHT_W, 140);

	// Progress bar with flanking times below the waveform.
	float offset = player_get_offset();
	float length = player_get_length();

	char off_buf[8], len_buf[8];
	ui_format_time(offset, off_buf, sizeof(off_buf));
	ui_format_time(length, len_buf, sizeof(len_buf));

	// Elapsed time.
	pd->graphics->drawText(off_buf, strlen(off_buf), kUTF8Encoding, RIGHT_X, 190);

	// Total time — right-aligned.
	int len_text_w = pd->graphics->getTextWidth(ui_get_font(), len_buf, strlen(len_buf), kUTF8Encoding, 0);
	pd->graphics->drawText(len_buf, strlen(len_buf), kUTF8Encoding,
		RIGHT_X + RIGHT_W - len_text_w, 190);

	// Progress bar between the times.
	int off_text_w = pd->graphics->getTextWidth(ui_get_font(), off_buf, strlen(off_buf), kUTF8Encoding, 0);
	int bar_x = RIGHT_X + off_text_w + 6;
	int bar_w = RIGHT_W - off_text_w - len_text_w - 12;
	int bar_y = 196;
	if (bar_w > 10) {
		pd->graphics->drawRect(bar_x, bar_y, bar_w, 4, kColorBlack);
		if (length > 0.0f) {
			int fill = (int)((float)bar_w * offset / length);
			if (fill < 0) fill = 0;
			if (fill > bar_w) fill = bar_w;
			pd->graphics->fillRect(bar_x, bar_y, fill, 4, kColorBlack);
		}
	}
}

void ui_playing_input(Library* lib, UIState* ui, PDButtons pushed)
{
	if (pushed & kButtonA) {
		player_toggle();
	}
	else if (pushed & kButtonB) {
		ui->view = VIEW_TRACKS;
	}
	else if (pushed & kButtonRight) {
		int aidx = player_get_album_idx();
		int tidx = player_get_track_idx();
		if (aidx >= 0) {
			player_load_and_play(lib, aidx, tidx + 1);
		}
	}
	else if (pushed & kButtonLeft) {
		int aidx = player_get_album_idx();
		int tidx = player_get_track_idx();
		if (aidx >= 0) {
			player_load_and_play(lib, aidx, tidx - 1);
		}
	}
}
