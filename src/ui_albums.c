#include <stdio.h>
#include <string.h>
#include "pd_globals.h"
#include "ui_common.h"
#include "player.h"

void ui_albums_draw(Library* lib, UIState* ui)
{
	ui_draw_header("Albums");

	if (lib->album_count == 0) {
		const char* msg = "No MP3s found.\n\nReboot Playdate to Data Disk\nand copy files to:\n/Data/com.ri604.mp3player/music/";
		pd->graphics->drawTextInRect(msg, strlen(msg), kUTF8Encoding,
			20, 60, SCREEN_W - 40, SCREEN_H - 60, kWrapWord, kAlignTextLeft);
		return;
	}

	int visible_rows = (SCREEN_H - 40) / ROW_H;

	// Adjust scroll to keep selection visible.
	if (ui->selected_album - ui->album_scroll >= visible_rows)
		ui->album_scroll = ui->selected_album - visible_rows + 1;
	if (ui->selected_album - ui->album_scroll < 0)
		ui->album_scroll = ui->selected_album;

	pd->graphics->setFont(ui_get_list_font());

	for (int i = 0; i < visible_rows; i++) {
		int idx = ui->album_scroll + i;
		if (idx >= lib->album_count) break;

		Album* a = &lib->albums[idx];
		int y = 40 + i * ROW_H;

		if (idx == ui->selected_album) {
			pd->graphics->fillRect(0, y - 2, SCREEN_W, ROW_H, kColorBlack);
			pd->graphics->setDrawMode(kDrawModeInverted);
		}

		pd->graphics->drawText(a->name, strlen(a->name), kUTF8Encoding, 12, y);

		pd->graphics->setDrawMode(kDrawModeCopy);
	}

	pd->graphics->setFont(ui_get_font());
}

void ui_albums_input(Library* lib, UIState* ui, PDButtons pushed)
{
	if (lib->album_count == 0) return;

	if (pushed & kButtonA) {
		ui->selected_track = 0;
		ui->track_scroll = 0;
		ui->view = VIEW_TRACKS;
	}
	else if (pushed & kButtonUp) {
		ui->selected_album--;
		if (ui->selected_album < 0)
			ui->selected_album = lib->album_count - 1;
	}
	else if (pushed & kButtonDown) {
		ui->selected_album++;
		if (ui->selected_album >= lib->album_count)
			ui->selected_album = 0;
	}
}
