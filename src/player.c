#include <stdlib.h>
#include "pd_globals.h"
#include "player.h"

static FilePlayer* fp = NULL;
static int playing_album  = -1;
static int playing_track  = -1;
static int loading = 0;
static float cached_length = 0.0f;

// Deferred advance: set by the finish callback (audio thread),
// serviced in player_update() (main thread).
static volatile int advance_pending = 0;

// Millisecond timestamp for a deferred length retry (some MP3s report 0 length immediately).
static unsigned int length_retry_time = 0;

// ---------- finish callback ----------

static void on_finish(SoundSource* source, void* userdata)
{
	(void)source;
	(void)userdata;
	// Don't call loadAndPlay from the audio callback.
	// Set a flag and let the main-thread update handle it.
	advance_pending = 1;
}

// ---------- public API ----------

void player_init(void)
{
	fp = NULL;
	playing_album = -1;
	playing_track = -1;
	loading = 0;
	cached_length = 0.0f;
	advance_pending = 0;
	length_retry_time = 0;
}

int player_load_and_play(Library* lib, int album_idx, int track_idx)
{
	if (loading) return 0;
	loading = 1;

	if (album_idx < 0 || album_idx >= lib->album_count) {
		loading = 0;
		return 0;
	}
	Album* a = &lib->albums[album_idx];
	if (a->track_count == 0) {
		loading = 0;
		return 0;
	}

	// Wrap track index.
	track_idx = ((track_idx % a->track_count) + a->track_count) % a->track_count;

	Track* track = &a->tracks[track_idx];

	// Tear down previous player — clear callback first to prevent recursive finish-fire.
	if (fp) {
		pd->sound->fileplayer->setFinishCallback(fp, NULL, NULL);
		pd->sound->fileplayer->stop(fp);
		pd->sound->fileplayer->freePlayer(fp);
		fp = NULL;
	}

	advance_pending = 0;

	fp = pd->sound->fileplayer->newPlayer();
	if (!fp) {
		pd->system->logToConsole("player: newPlayer failed");
		loading = 0;
		return 0;
	}

	if (!pd->sound->fileplayer->loadIntoPlayer(fp, track->path)) {
		pd->system->logToConsole("player: loadIntoPlayer failed for %s", track->path);
		pd->sound->fileplayer->freePlayer(fp);
		fp = NULL;
		loading = 0;
		return 0;
	}

	playing_album = album_idx;
	playing_track = track_idx;

	pd->sound->fileplayer->setFinishCallback(fp, on_finish, NULL);

	if (!pd->sound->fileplayer->play(fp, 1)) {
		pd->system->logToConsole("player: play() failed for %s", track->path);
	}

	cached_length = pd->sound->fileplayer->getLength(fp);
	if (cached_length <= 0.0f) {
		// Schedule a retry: check again in ~250ms.
		length_retry_time = pd->system->getCurrentTimeMilliseconds() + 250;
	} else {
		length_retry_time = 0;
	}

	pd->system->setAutoLockDisabled(1);

	loading = 0;
	return 1;
}

void player_toggle(void)
{
	if (!fp) return;

	if (pd->sound->fileplayer->isPlaying(fp)) {
		pd->sound->fileplayer->pause(fp);
		pd->system->setAutoLockDisabled(0);
	} else {
		pd->sound->fileplayer->play(fp, 1);
		pd->system->setAutoLockDisabled(1);
	}
}

void player_update(Library* lib)
{
	// Deferred length retry.
	if (length_retry_time != 0 && fp) {
		if (pd->system->getCurrentTimeMilliseconds() >= length_retry_time) {
			cached_length = pd->sound->fileplayer->getLength(fp);
			length_retry_time = 0;
		}
	}

	// Deferred auto-advance.
	if (advance_pending) {
		advance_pending = 0;
		if (playing_album >= 0) {
			player_load_and_play(lib, playing_album, playing_track + 1);
		}
	}
}

int player_is_playing(void)
{
	return fp && pd->sound->fileplayer->isPlaying(fp);
}

float player_get_offset(void)
{
	if (!fp) return 0.0f;
	float off = pd->sound->fileplayer->getOffset(fp);
	if (off < 0.0f) off = 0.0f;
	if (cached_length > 0.0f && off > cached_length) off = cached_length;
	return off;
}

float player_get_length(void)
{
	return cached_length;
}

int player_get_album_idx(void)
{
	return playing_album;
}

int player_get_track_idx(void)
{
	return playing_track;
}

int player_has_track(void)
{
	return fp != NULL && playing_album >= 0;
}
