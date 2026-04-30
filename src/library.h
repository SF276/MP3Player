#ifndef LIBRARY_H
#define LIBRARY_H

// A single track in the library.
typedef struct {
	char* path;     // Playdate filesystem path (e.g. "music/AlbumName/01 Song.mp3")
	char* title;    // From ID3 tag or filename fallback
	char* artist;   // From ID3 tag, or NULL
} Track;

// An album (folder) containing tracks.
typedef struct {
	char* name;         // Folder name, or "Singles" for root-level files
	Track* tracks;      // Dynamic array
	int track_count;
	int track_capacity;
} Album;

// The full library.
typedef struct {
	Album* albums;
	int album_count;
	int album_capacity;
} Library;

// Discover all MP3s under the music/ directory.
// Call library_free() when done.
void library_discover(Library* lib);

// Free all library data.
void library_free(Library* lib);

#endif /* LIBRARY_H */
