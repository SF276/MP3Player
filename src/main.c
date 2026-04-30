#include <stdio.h>
#include <stdlib.h>

#include "pd_api.h"
#include "pd_globals.h"
#include "library.h"
#include "player.h"
#include "ui_common.h"

static Library lib;
static UIState ui;

static int update(void* userdata)
{
	(void)userdata;

	// Poll buttons: we need "just pushed" edges.
	PDButtons pushed;
	pd->system->getButtonState(NULL, &pushed, NULL);

	// Per-frame player housekeeping (deferred advance, length retry).
	player_update(&lib);

	// Dispatch to current view.
	switch (ui.view) {
	case VIEW_ALBUMS:
		ui_albums_draw(&lib, &ui);
		ui_albums_input(&lib, &ui, pushed);
		break;
	case VIEW_TRACKS:
		ui_tracks_draw(&lib, &ui);
		ui_tracks_input(&lib, &ui, pushed);
		break;
	case VIEW_PLAYING:
		ui_playing_draw(&lib, &ui);
		ui_playing_input(&lib, &ui, pushed);
		break;
	}

	return 1; // 1 =
}

#ifdef _WINDLL
__declspec(dllexport)
#endif
int eventHandler(PlaydateAPI* playdate, PDSystemEvent event, uint32_t arg)
{
	(void)arg;

	if (event == kEventInit) {
		pd_globals_init(playdate);

		// Load font, set up drawing.
		ui_init();

		// Initialize player subsystem.
		player_init();

		// Discover library.
		library_discover(&lib);
		pd->system->logToConsole("MP3Player: found %d albums", lib.album_count);
		for (int i = 0; i < lib.album_count; i++) {
			pd->system->logToConsole("  [%d] %s (%d tracks)",
				i, lib.albums[i].name, lib.albums[i].track_count);
		}

		// Initialize UI state.
		ui.view = VIEW_ALBUMS;
		ui.selected_album = 0;
		ui.selected_track = 0;
		ui.album_scroll = 0;
		ui.track_scroll = 0;

		// Setting the update callback tells the system this is a pure C game
		// (no Lua runtime will be loaded).
		pd->system->setUpdateCallback(update, NULL);
	}

	return 0;
}
