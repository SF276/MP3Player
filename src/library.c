#include <stdlib.h>
#include <string.h>
#include "pd_globals.h"
#include "id3.h"
#include "library.h"

#define MUSIC_DIR "music/"

// ---------- string helpers ----------

static char* str_dup(const char* s)
{
	if (!s) return NULL;
	size_t len = strlen(s);
	char* d = malloc(len + 1);
	if (d) memcpy(d, s, len + 1);
	return d;
}

// Return pointer to the last path component (no allocation).
static const char* basename_ptr(const char* path)
{
	const char* p = strrchr(path, '/');
	return p ? p + 1 : path;
}

// Strip .mp3 extension (case-insensitive) from a malloc'd copy.
static char* strip_mp3_ext(const char* name)
{
	char* s = str_dup(name);
	if (!s) return NULL;
	size_t len = strlen(s);
	if (len >= 4) {
		char* ext = s + len - 4;
		if ((ext[0] == '.' || ext[0] == '.') &&
		    (ext[1] == 'm' || ext[1] == 'M') &&
		    (ext[2] == 'p' || ext[2] == 'P') &&
		    (ext[3] == '3'))
		{
			ext[0] = '\0';
		}
	}
	return s;
}

// Case-insensitive check for .mp3 extension.
static int ends_with_mp3(const char* s)
{
	size_t len = strlen(s);
	if (len < 4) return 0;
	const char* ext = s + len - 4;
	return (ext[0] == '.') &&
	       (ext[1] == 'm' || ext[1] == 'M') &&
	       (ext[2] == 'p' || ext[2] == 'P') &&
	       (ext[3] == '3');
}

// Check if a string ends with '/'.
static int ends_with_slash(const char* s)
{
	size_t len = strlen(s);
	return len > 0 && s[len - 1] == '/';
}

// ---------- library building ----------

static Album* find_or_create_album(Library* lib, const char* name)
{
	for (int i = 0; i < lib->album_count; i++) {
		if (strcmp(lib->albums[i].name, name) == 0)
			return &lib->albums[i];
	}

	// Grow if needed.
	if (lib->album_count >= lib->album_capacity) {
		int new_cap = lib->album_capacity ? lib->album_capacity * 2 : 8;
		Album* new_arr = realloc(lib->albums, sizeof(Album) * (size_t)new_cap);
		if (!new_arr) return NULL;
		lib->albums = new_arr;
		lib->album_capacity = new_cap;
	}

	Album* a = &lib->albums[lib->album_count++];
	memset(a, 0, sizeof(*a));
	a->name = str_dup(name);
	return a;
}

static void album_add_track(Album* a, const char* path, const char* title, const char* artist)
{
	if (a->track_count >= a->track_capacity) {
		int new_cap = a->track_capacity ? a->track_capacity * 2 : 16;
		Track* new_arr = realloc(a->tracks, sizeof(Track) * (size_t)new_cap);
		if (!new_arr) return;
		a->tracks = new_arr;
		a->track_capacity = new_cap;
	}

	Track* t = &a->tracks[a->track_count++];
	t->path = str_dup(path);
	t->title = str_dup(title);
	t->artist = str_dup(artist);
}

static void build_track(const char* path, const char* album_name, Library* lib)
{
	ID3Tags tags;
	id3_parse(path, &tags);

	const char* title = tags.title;
	char* fallback_title = NULL;

	if (!title || title[0] == '\0') {
		const char* base = basename_ptr(path);
		fallback_title = strip_mp3_ext(base);
		title = fallback_title;
	}

	Album* a = find_or_create_album(lib, album_name);
	if (a) {
		album_add_track(a, path, title, tags.artist);
	}

	free(fallback_title);
	id3_free(&tags);
}

// Context for the listfiles callback.
typedef struct {
	Library* lib;
	const char* dir;        // Current directory path (e.g. "music/" or "music/AlbumName/")
	const char* album_name; // Album name for tracks found here
} DiscoverCtx;

static void listfiles_callback(const char* filename, void* userdata)
{
	DiscoverCtx* ctx = (DiscoverCtx*)userdata;

	// Build full path: dir + filename
	size_t dir_len = strlen(ctx->dir);
	size_t name_len = strlen(filename);
	char* full_path = malloc(dir_len + name_len + 1);
	if (!full_path) return;
	memcpy(full_path, ctx->dir, dir_len);
	memcpy(full_path + dir_len, filename, name_len + 1);

	if (ends_with_slash(filename)) {
		// It's a subdirectory — recurse. The folder name (minus trailing slash) becomes the album name.
		char* sub_album = str_dup(filename);
		if (sub_album) {
			sub_album[strlen(sub_album) - 1] = '\0'; // strip trailing '/'
		}

		DiscoverCtx sub_ctx;
		sub_ctx.lib = ctx->lib;
		sub_ctx.dir = full_path;
		sub_ctx.album_name = sub_album ? sub_album : "Unknown";

		pd->file->listfiles(full_path, listfiles_callback, &sub_ctx, 0);

		free(sub_album);
	}
	else if (ends_with_mp3(filename)) {
		build_track(full_path, ctx->album_name, ctx->lib);
	}

	free(full_path);
}

// qsort comparators.
static int compare_albums(const void* a, const void* b)
{
	return strcmp(((const Album*)a)->name, ((const Album*)b)->name);
}

static int compare_tracks(const void* a, const void* b)
{
	return strcmp(((const Track*)a)->path, ((const Track*)b)->path);
}

void library_discover(Library* lib)
{
	memset(lib, 0, sizeof(*lib));

	DiscoverCtx ctx;
	ctx.lib = lib;
	ctx.dir = MUSIC_DIR;
	ctx.album_name = "Singles";

	pd->file->listfiles(MUSIC_DIR, listfiles_callback, &ctx, 0);

	// Prune empty albums.
	int write = 0;
	for (int i = 0; i < lib->album_count; i++) {
		if (lib->albums[i].track_count > 0) {
			if (write != i)
				lib->albums[write] = lib->albums[i];
			write++;
		} else {
			free(lib->albums[i].name);
			free(lib->albums[i].tracks);
		}
	}
	lib->album_count = write;

	// Sort albums by name.
	if (lib->album_count > 1)
		qsort(lib->albums, (size_t)lib->album_count, sizeof(Album), compare_albums);

	// Sort tracks within each album by path.
	for (int i = 0; i < lib->album_count; i++) {
		Album* a = &lib->albums[i];
		if (a->track_count > 1)
			qsort(a->tracks, (size_t)a->track_count, sizeof(Track), compare_tracks);
	}
}

void library_free(Library* lib)
{
	if (!lib) return;
	for (int i = 0; i < lib->album_count; i++) {
		Album* a = &lib->albums[i];
		for (int j = 0; j < a->track_count; j++) {
			free(a->tracks[j].path);
			free(a->tracks[j].title);
			free(a->tracks[j].artist);
		}
		free(a->tracks);
		free(a->name);
	}
	free(lib->albums);
	memset(lib, 0, sizeof(*lib));
}
