#include <stdlib.h>
#include <string.h>
#include "pd_globals.h"
#include "id3.h"

// ---------- helpers ----------

static uint32_t read_synchsafe32(const uint8_t* b)
{
	return ((uint32_t)(b[0] & 0x7F) << 21)
	     | ((uint32_t)(b[1] & 0x7F) << 14)
	     | ((uint32_t)(b[2] & 0x7F) <<  7)
	     |  (uint32_t)(b[3] & 0x7F);
}

static uint32_t read_u32be(const uint8_t* b)
{
	return ((uint32_t)b[0] << 24)
	     | ((uint32_t)b[1] << 16)
	     | ((uint32_t)b[2] <<  8)
	     |  (uint32_t)b[3];
}

// Trim trailing whitespace + nulls in-place.
static void trim_inplace(char* s)
{
	if (!s) return;
	int len = (int)strlen(s);
	while (len > 0 && ((unsigned char)s[len - 1] <= ' ' || s[len - 1] == '\0'))
		len--;
	s[len] = '\0';

	// Trim leading whitespace.
	int start = 0;
	while (s[start] && (unsigned char)s[start] <= ' ')
		start++;
	if (start > 0)
		memmove(s, s + start, (size_t)(len - start + 1));
}

// Convert UTF-16 (BE or LE) bytes to a malloc'd UTF-8 string.
// nbytes is the byte length of the input (should be even).
static char* utf16_to_utf8(const uint8_t* data, int nbytes, int is_be)
{
	// Worst case: each UTF-16 code unit -> 3 UTF-8 bytes, plus null.
	char* out = malloc((size_t)(nbytes / 2) * 3 + 1);
	if (!out) return NULL;

	int o = 0;
	for (int i = 0; i + 1 < nbytes; i += 2) {
		uint16_t cp;
		if (is_be)
			cp = ((uint16_t)data[i] << 8) | data[i + 1];
		else
			cp = ((uint16_t)data[i + 1] << 8) | data[i];

		if (cp == 0) break;

		if (cp < 0x80) {
			out[o++] = (char)cp;
		} else if (cp < 0x800) {
			out[o++] = (char)(0xC0 | (cp >> 6));
			out[o++] = (char)(0x80 | (cp & 0x3F));
		} else {
			out[o++] = (char)(0xE0 | (cp >> 12));
			out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
			out[o++] = (char)(0x80 | (cp & 0x3F));
		}
	}
	out[o] = '\0';
	return out;
}

// Decode an ID3v2 text frame body (includes the encoding byte) to a malloc'd UTF-8 string.
static char* decode_frame(const uint8_t* data, int size)
{
	if (!data || size < 1) return NULL;

	uint8_t enc = data[0];
	const uint8_t* body = data + 1;
	int body_len = size - 1;

	if (enc == 0) {
		// Latin-1 / ISO-8859-1: replace non-ASCII with '?', strip trailing nulls.
		char* out = malloc((size_t)body_len + 1);
		if (!out) return NULL;
		int o = 0;
		for (int i = 0; i < body_len; i++) {
			if (body[i] == 0) break;
			out[o++] = (body[i] >= 0x80) ? '?' : (char)body[i];
		}
		out[o] = '\0';
		return out;
	}
	else if (enc == 3) {
		// UTF-8: copy, strip trailing nulls.
		int len = body_len;
		while (len > 0 && body[len - 1] == 0) len--;
		char* out = malloc((size_t)len + 1);
		if (!out) return NULL;
		memcpy(out, body, (size_t)len);
		out[len] = '\0';
		return out;
	}
	else if (enc == 1 || enc == 2) {
		// UTF-16 with BOM (enc=1) or UTF-16 BE (enc=2).
		int is_be = (enc == 2);
		const uint8_t* src = body;
		int src_len = body_len;

		if (enc == 1 && src_len >= 2) {
			if (src[0] == 0xFF && src[1] == 0xFE) {
				is_be = 0; src += 2; src_len -= 2;
			} else if (src[0] == 0xFE && src[1] == 0xFF) {
				is_be = 1; src += 2; src_len -= 2;
			}
		}
		return utf16_to_utf8(src, src_len, is_be);
	}

	return NULL;
}

// ---------- public API ----------

int id3_parse(const char* path, ID3Tags* out)
{
	memset(out, 0, sizeof(*out));

	SDFile* f = pd->file->open(path, kFileReadData);
	if (!f) return 0;

	uint8_t header[10];
	if (pd->file->read(f, header, 10) != 10) {
		pd->file->close(f);
		return 0;
	}

	// Check "ID3" magic.
	if (header[0] != 'I' || header[1] != 'D' || header[2] != '3') {
		pd->file->close(f);
		return 0;
	}

	uint8_t version_major = header[3];
	uint32_t tag_size = read_synchsafe32(header + 6);

	if (tag_size == 0 || tag_size > 4 * 1024 * 1024) {
		pd->file->close(f);
		return 0;
	}

	uint8_t* body = malloc(tag_size);
	if (!body) {
		pd->file->close(f);
		return 0;
	}

	int bytes_read = pd->file->read(f, body, tag_size);
	pd->file->close(f);

	if (bytes_read < (int)tag_size) {
		free(body);
		return 0;
	}

	// Walk frames.
	// v2.2: 3-byte frame IDs, 3-byte sizes, 6-byte header per frame.
	// v2.3/v2.4: 4-byte frame IDs, 4-byte sizes, 10-byte header per frame.
	int id_len = (version_major == 2) ? 3 : 4;
	int hdr_len = (version_major == 2) ? 6 : 10;

	uint32_t pos = 0;
	while (pos + (uint32_t)hdr_len <= tag_size) {
		// Frame ID must be uppercase letters/digits.
		int valid_id = 1;
		for (int i = 0; i < id_len; i++) {
			uint8_t c = body[pos + i];
			if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) {
				valid_id = 0;
				break;
			}
		}
		if (!valid_id) break;

		uint32_t frame_size;
		if (version_major == 2) {
			// v2.2: 3-byte big-endian size (no synchsafe).
			frame_size = ((uint32_t)body[pos + 3] << 16)
			           | ((uint32_t)body[pos + 4] <<  8)
			           |  (uint32_t)body[pos + 5];
		} else if (version_major == 4) {
			frame_size = read_synchsafe32(body + pos + 4);
		} else {
			frame_size = read_u32be(body + pos + 4);
		}

		if (frame_size == 0 || pos + (uint32_t)hdr_len + frame_size > tag_size)
			break;

		const uint8_t* frame_data = body + pos + hdr_len;

		// Match frame IDs we care about.
		// v2.2: TT2 (title), TP1 (artist), TAL (album)
		// v2.3/v2.4: TIT2, TPE1, TALB
		int is_title  = (version_major == 2) ? (memcmp(body + pos, "TT2", 3) == 0)
		                                     : (memcmp(body + pos, "TIT2", 4) == 0);
		int is_artist = (version_major == 2) ? (memcmp(body + pos, "TP1", 3) == 0)
		                                     : (memcmp(body + pos, "TPE1", 4) == 0);
		int is_album  = (version_major == 2) ? (memcmp(body + pos, "TAL", 3) == 0)
		                                     : (memcmp(body + pos, "TALB", 4) == 0);

		if (is_title) {
			free(out->title);
			out->title = decode_frame(frame_data, (int)frame_size);
			if (out->title) trim_inplace(out->title);
		}
		else if (is_artist) {
			free(out->artist);
			out->artist = decode_frame(frame_data, (int)frame_size);
			if (out->artist) trim_inplace(out->artist);
		}
		else if (is_album) {
			free(out->album);
			out->album = decode_frame(frame_data, (int)frame_size);
			if (out->album) trim_inplace(out->album);
		}

		pos += (uint32_t)hdr_len + frame_size;
	}

	free(body);
	return 1;
}

void id3_free(ID3Tags* tags)
{
	if (!tags) return;
	free(tags->title);
	free(tags->artist);
	free(tags->album);
	tags->title = tags->artist = tags->album = NULL;
}
