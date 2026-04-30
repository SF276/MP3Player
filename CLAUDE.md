# MP3 Player — Playdate

A C app that lists folders of MP3 files copied to the device's Data directory and plays them through the standard sound system (which routes to the analog headphone jack automatically when one is connected).

The original Lua implementation is preserved on the `archive/lua` branch.

## Build & run

```sh
make                # builds ARM device binary + simulator dylib, then runs pdc
open -a "/Users/daniel/Developer/PlaydateSDK/bin/Playdate Simulator.app" MP3Player.pdx
```

Both `Makefile` and `CMakeLists.txt` are provided. The Makefile build produces both `pdex.bin` (ARM device) and `pdex.dylib` (macOS simulator) then packages into `MP3Player.pdx`.

The bundle ID is `com.ri604.mp3player` ([Source/pdxinfo](Source/pdxinfo)).

## Where MP3s live

Music is **never bundled** in the .pdx — it's always read from the per-game Data directory. This keeps the bundle tiny and avoids accidentally duplicating albums by both bundling and sideloading them.

- **On hardware**: reboot the device into Data Disk mode and copy album folders into `/Data/com.ri604.mp3player/music/`.
- **On the simulator**: album folders live at `/Users/daniel/Developer/PlaydateSDK/Disk/Data/com.ri604.mp3player/music/`.

Folder structure: `music/ArtistName/AlbumName/*.mp3`. The deepest folder containing MP3s becomes the album name. Loose MP3s at the root of `music/` are grouped under a synthetic "Singles" album (which is pruned if empty).

## Architecture

The C port is split across modules in `src/`:

| File | Purpose |
|---|---|
| `main.c` | `eventHandler`, update loop, button polling, view dispatch |
| `pd_globals.c/h` | Stores the `PlaydateAPI*` pointer set once at init |
| `id3.c/h` | ID3v2 parser (v2.2 + v2.3 + v2.4), all four text encodings, UTF-16→UTF-8 |
| `library.c/h` | Recursive discovery via callback-based `listfiles`, Album/Track arrays, qsort |
| `player.c/h` | FilePlayer lifecycle, finish-callback→flag→main-thread advance, length retry, autolock |
| `ui_common.c/h` | Multi-font system (5 fonts), header drawing, time formatting |
| `ui_albums.c` | Albums list view + input (empty-state message, scrolling, inverted selection) |
| `ui_tracks.c` | Tracks list view + input |
| `ui_playing.c` | Now Playing: two-panel layout (song info left, scrolling waveform right), progress bar, button hints |

### Key design decisions

1. **`kFileReadData` for ID3 parsing.** The C API's `kFileRead` does not reliably fall through to the Data directory the way the Lua API's equivalent does. Since MP3s always live in the Data directory, the ID3 parser opens files with `kFileReadData`. The FilePlayer's `loadIntoPlayer` handles this internally and works with regular paths.

2. **ID3v2.2 support.** Many MP3 rips use ID3v2.2 (3-byte frame IDs: `TT2`/`TP1`/`TAL`, 3-byte sizes, 6-byte frame headers) rather than v2.3/v2.4. The parser handles all three versions.

3. **Finish-callback safety.** Clear the old player's finish callback before stopping it (prevents recursive skip-loop), then defer the auto-advance to the next `update()` tick via a `volatile int advance_pending` flag. The C audio finish callback runs on the audio thread, so this flag-based deferral is essential.

4. **No `CoreLibs` or Lua runtime.** Setting `setUpdateCallback` in `kEventInit` tells the system this is a pure C game — no Lua VM is loaded. Timer functionality (deferred length retry) is implemented with a simple millisecond timestamp check each frame. Button input uses `getButtonState` polling for edge detection (the "pushed" bitmask).

5. **Memory management.** Uses `malloc`/`free` which the SDK's `setup.c` shim redirects to Playdate's allocator on-device. All strings in Album/Track structs are heap-allocated and freed via `library_free()`.

## Implemented

- Two-level navigation: Albums → Tracks → Now Playing.
- Recursive discovery of nested album folders (artist/album/tracks structure).
- ID3v2 tag parsing (v2.2 + v2.3 + v2.4) for track titles and artists with filename fallback.
- MP3 streaming via `pd->sound->fileplayer`.
- Play/pause (A), back (B), in-album track skip (left/right), auto-advance to next track on natural end of file.
- `setAutoLockDisabled` while playing, restored on pause.
- Empty-state screen pointing the user at the Data directory path.
- Defensive playback (re-entry guard, callback clearing, deferred auto-advance, length caching, display clamping).
- **Two-panel Now Playing layout.** Left panel: song title, album, artist (vertically centered). Right panel: scrolling waveform visualizer with progress bar and times beneath.
- **Scrolling waveform visualizer**: 15 bars driven by layered sine waves with a time-based scroll offset. Fast attack / slow decay smoothing, global energy modulation. Bars decay to zero on pause and resume on play. Purely decorative — not real audio analysis.
- **Multi-font type hierarchy** (5 fonts): Roobert 11 Bold (song title), Roobert 11 Medium (list rows), Roobert 10 Bold (album/artist on Now Playing), Asheville Sans 14 Bold (headers, times, button hints).
- Both Makefile and CMake build systems.

## Currently disabled

**Crank scrubbing** is not yet implemented in the C version. To revisit:

- Drain `getCrankChange()` when entering the playing view.
- Per-frame clamp on the change.
- Use cached length for the upper bound.
- Target: 10 seconds per full revolution, raw degrees.

## Next steps

- **Hardware test of the C version.**
- **Further animated UI work.** Remaining pieces: tween/animation helpers, view-stack with slide transitions, smooth list scrolling, additional Now Playing decoration (rotating vinyl, dithered backgrounds, progress bar animation).
- Persist last-played track and offset (via `pd->file` + `pd->json`, since `playdate.datastore` is Lua-only).
- Volume control via the system menu.
- Crank scrubbing (implement and validate on hardware).
- ID3 album art (APIC frame) — would need 1-bit dithering for the Playdate display.
- Tag caching for larger libraries (avoid re-parsing every MP3 on each launch).

## Known platform constraints

- **No background audio.** When the Playdate locks (manual or auto-lock), the game suspends and FilePlayer stops. `setAutoLockDisabled(1)` keeps the screen on during playback to prevent this. There is no background audio API.
