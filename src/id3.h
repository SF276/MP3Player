#ifndef ID3_H
#define ID3_H

// Parsed ID3v2 tag results.
// All strings are heap-allocated (caller must free).
// NULL means the tag was not found.
typedef struct {
	char* title;   // TIT2
	char* artist;  // TPE1
	char* album;   // TALB
} ID3Tags;

// Parse ID3v2 tags from an MP3 file at the given path (Playdate filesystem).
// Returns 1 on success (tags populated — fields may still be NULL if absent).
// Returns 0 if no ID3v2 header found or on error.
// Caller must call id3_free() on the result regardless.
int id3_parse(const char* path, ID3Tags* out);

// Free heap strings inside an ID3Tags struct.
void id3_free(ID3Tags* tags);

#endif /* ID3_H */
