#ifndef UI_COMMON_H
#define UI_COMMON_H

#include "library.h"

#define SCREEN_W 400
#define SCREEN_H 240
#define ROW_H    28

// The three views.
typedef enum {
	VIEW_ALBUMS,
	VIEW_TRACKS,
	VIEW_PLAYING
} View;

// Shared UI state.
typedef struct {
	View  view;
	int   selected_album;
	int   selected_track;
	int   album_scroll;
	int   track_scroll;
} UIState;

// Must be called once at startup to load the font.
void ui_init(void);

// Draw a header bar with a title string.
void ui_draw_header(const char* title);

// Format seconds into "M:SS" in the provided buffer (must be >= 8 bytes).
void ui_format_time(float seconds, char* buf, int buf_size);

// Get the body font (14px bold — lists, labels, hints).
LCDFont* ui_get_font(void);

// Get the title font (Roobert 11 Medium — song titles on Now Playing).
LCDFont* ui_get_title_font(void);

// Get the subtitle font (Roobert 11 Medium — artist/album on Now Playing).
LCDFont* ui_get_subtitle_font(void);

// Get the list font (Roobert 11 Medium — album and track list rows).
LCDFont* ui_get_list_font(void);

// Get the small font (Roobert 10 Bold — secondary info on Now Playing).
LCDFont* ui_get_small_font(void);

// Each view's draw + input functions.
void ui_albums_draw(Library* lib, UIState* ui);
void ui_albums_input(Library* lib, UIState* ui, PDButtons pushed);

void ui_tracks_draw(Library* lib, UIState* ui);
void ui_tracks_input(Library* lib, UIState* ui, PDButtons pushed);

void ui_playing_draw(Library* lib, UIState* ui);
void ui_playing_input(Library* lib, UIState* ui, PDButtons pushed);

#endif /* UI_COMMON_H */
