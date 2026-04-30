#ifndef PLAYER_H
#define PLAYER_H

#include "library.h"

// Initialize the player subsystem. Call once at startup.
void player_init(void);

// Load and play a track. album_idx and track_idx index into the library.
// track_idx wraps around within the album.
// Returns 1 on success, 0 on failure.
int player_load_and_play(Library* lib, int album_idx, int track_idx);

// Toggle play/pause on the current track.
void player_toggle(void);

// Must be called each frame from the update loop.
// Handles deferred auto-advance when a track finishes.
void player_update(Library* lib);

// Query state.
int  player_is_playing(void);
float player_get_offset(void);
float player_get_length(void);
int  player_get_album_idx(void);
int  player_get_track_idx(void);
int  player_has_track(void);     // Is a track loaded?

#endif /* PLAYER_H */
