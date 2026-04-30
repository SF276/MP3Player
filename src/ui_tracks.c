#include <string.h>
#include "pd_globals.h"
#include "ui_common.h"
#include "player.h"

void ui_tracks_draw(Library* lib, UIState* ui)
{
	if (ui->selected_album < 0 || ui->selected_album >= lib->album_count) return;

	Album* a = &lib->albums[ui->selected_album];
	ui_draw_header(a->name);

	int visible_rows = (SCREEN_H - 40) / ROW_H;

	// Adjust scroll to keep selection visible.
	if (ui->selected_track - ui->track_scroll >= visible_rows)
		ui->track_scroll = ui->selected_track - visible_rows + 1;
	if (ui->selected_track - ui->track_scroll < 0)
		ui->track_scroll = ui->selected_track;

	pd->graphics->setFont(ui_get_list_font());

	for (int i = 0; i < visible_rows; i++) {
		int idx = ui->track_scroll + i;
		if (idx >= a->track_count) break;

		Track* t = &a->tracks[idx];
		int y = 40 + i * ROW_H;

		if (idx == ui->selected_track) {
			pd->graphics->fillRect(0, y - 2, SCREEN_W, ROW_H, kColorBlack);
			pd->graphics->setDrawMode(kDrawModeInverted);
		}

		const char* title = t->title ? t->title : "(unknown)";
		pd->graphics->drawText(title, strlen(title), kUTF8Encoding, 12, y);

		pd->graphics->setDrawMode(kDrawModeCopy);
	}

	pd->graphics->setFont(ui_get_font());
}

void ui_tracks_input(Library* lib, UIState* ui, PDButtons pushed)
{
	if (ui->selected_album < 0 || ui->selected_album >= lib->album_count) return;
	Album* a = &lib->albums[ui->selected_album];

	if (pushed & kButtonA) {
		if (a->track_count > 0) {
			if (player_load_and_play(lib, ui->selected_album, ui->selected_track)) {
				ui->view = VIEW_PLAYING;
			}
		}
	}
	else if (pushed & kButtonB) {
		ui->view = VIEW_ALBUMS;
	}
	else if (pushed & kButtonUp) {
		if (a->track_count > 0) {
			ui->selected_track--;
			if (ui->selected_track < 0)
				ui->selected_track = a->track_count - 1;
		}
	}
	else if (pushed & kButtonDown) {
		if (a->track_count > 0) {
			ui->selected_track++;
			if (ui->selected_track >= a->track_count)
				ui->selected_track = 0;
		}
	}
}
