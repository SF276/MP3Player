# MP3 Player — Playdate

A Lua app that lists folders of MP3 files copied to the device's Data directory and plays them through the standard sound system (which routes to the analog headphone jack automatically when one is connected).

## Build & run

```sh
# Compile
/Users/daniel/Developer/PlaydateSDK/bin/pdc Source MP3Player.pdx

# Run in simulator
open -a "/Users/daniel/Developer/PlaydateSDK/bin/Playdate Simulator.app" MP3Player.pdx
```

The bundle ID is `com.ri604.mp3player` ([Source/pdxinfo](Source/pdxinfo)).

## Where MP3s live

Music is **never bundled** in the .pdx — it's always read from the per-game Data directory. This keeps the bundle tiny (~40K) and avoids accidentally duplicating albums by both bundling and sideloading them.

- **On hardware**: reboot the device into Data Disk mode and copy album folders into `/Data/com.ri604.mp3player/music/`.
- **On the simulator**: album folders live at `/Users/daniel/Developer/PlaydateSDK/Disk/Data/com.ri604.mp3player/music/`. Playdate merges the bundle and the Data directory at runtime, so `listFiles("music/")` finds them even though `music/` doesn't exist in the .pdx.

A folder under `music/` becomes one album. Loose MP3s at the root of `music/` are grouped under a synthetic "Singles" album (which is pruned if empty).

## Architecture

Single source file: [Source/main.lua](Source/main.lua). Sections, top to bottom:

1. **ID3v2 parser** — reads the first ~10-byte header, then the synchsafe-sized tag body, and walks frames looking for `TIT2` (title), `TPE1` (artist), `TALB` (album). Supports v2.3 (regular 4-byte frame sizes) and v2.4 (synchsafe). All four text encodings are decoded: Latin-1, UTF-16+BOM, UTF-16BE, UTF-8. UTF-16 is converted to UTF-8 for rendering. **Don't strip trailing nulls before decoding UTF-16** — UTF-16 LE encodes ASCII as `byte 0x00`, so `\0+$` greedily eats the high byte of the last character (this was the "Sherp" / "Sherpa" bug). Strip trailing nulls only for 1-byte encodings.

2. **Discovery** — `discoverIn(dir, albumName)` recurses directories. The recursion key insight: each subfolder of `music/` becomes its own album, and tracks inside it are grouped accordingly. Tracks are stored as `{ path, title, artist }` records, with `title` falling back to the filename if no ID3 tag exists.

3. **Playback** — `loadAndPlay(albumIdx, trackIdx)` is the single entry point for starting any track. It:
   - Guards against re-entry with a `loading` flag.
   - **Clears the previous player's finish callback before stopping it.** Without this, the old player's stop fires its finish callback synchronously, which recurses through `loadAndPlay` and produces a "rapid track-skipping" loop. This is the critical fix that made album switching reliable.
   - **Defers the auto-advance via `performAfterDelay(0, ...)`.** This moves the next-track call out of the audio callback context onto the main loop, so the callback chain can't recurse synchronously inside the audio engine.
   - Caches `getLength()` once per track (with a 250ms retry for MP3s whose length isn't immediately known) into `cachedLength`. Used by both display and (when re-enabled) scrub clamping.

4. **Drawing** — three views (`"albums"`, `"tracks"`, `"playing"`) with `drawHeader` + `drawListRows` shared between the two list views. Now Playing draws title, `artist | album` subtitle (using `|` because the system font has no em-dash glyph), elapsed/total time, a progress bar, and button hints. The system font is set to its **bold variant** at startup (`gfx.setFont(gfx.getSystemFont(gfx.font.kVariantBold))`) — the regular weight is too thin to read on the Playdate's reflective screen. This is why the inline `*...*` markers in headers became redundant once the bold variant was global.

5. **Input** — `playdate.AButtonDown` / `BButtonDown` / `up/down/left/rightButtonDown`. Up/down navigates the current list. Left/right on Now Playing skips tracks (within the current album). B unwinds Playing → Tracks → Albums.

## Implemented

- Two-level navigation: Albums → Tracks → Now Playing.
- Recursive discovery of nested album folders.
- ID3v2 (v2.3 + v2.4) tag parsing for track titles and artists with filename fallback.
- MP3 streaming via `playdate.sound.fileplayer`.
- Play/pause (A), back (B), in-album track skip (left/right), auto-advance to next track on natural end of file.
- `setAutoLockDisabled(true)` while playing, restored on pause.
- Empty-state screen pointing the user at the Data directory path.
- Defensive playback (`loading` re-entry guard, callback clearing, deferred auto-advance, length caching, display clamping).
- Bold system font as the default for legibility on the Playdate's reflective screen.
- **Verified on hardware**: device launches the .pdx, discovers albums from `/Data/com.ri604.mp3player/music/`, and plays MP3s through the headphone jack as expected. Bundle size is ~40K since music is never bundled.

## Currently disabled

**Crank scrubbing** is commented out in [Source/main.lua](Source/main.lua) (search for `scrubByCrank` and `crankIndicator`). It worked in the simulator at one point but produced bogus offsets (≥400 minutes) on certain transitions — likely related to MP3 length not being stable immediately after load and/or accumulated `getCrankChange()` deltas during view transitions. To revisit:

- Drain `getCrankChange()` when entering the playing view.
- Per-frame clamp on the change (already coded, in the commented block).
- Use cached length for the upper bound, not live `getLength()`.
- The mapping target was 10 seconds per full revolution: `SCRUB_SECS_PER_DEG = 10/360`, applied to *raw* (not accelerated) crank change for a fixed feel. Still revisit on hardware before trusting the simulator's behavior.

## Next steps

- Re-enable crank scrubbing and validate on hardware (target: 10 seconds per full revolution, raw degrees).
- **Persist last-played track and offset** with `playdate.datastore` so the app resumes where the user left off.
- Volume control via the system menu (`playdate.getSystemMenu():addMenuItem`) is the planned route per the user's preference.
- ID3 album art (APIC frame) — the Playdate display is 1-bit so any artwork would need to be dithered down. Optional polish.
- ID3v2.2 support (3-byte frame IDs `TT2`/`TP1`/`TAL`, 3-byte sizes). Most modern files use v2.3+, but older rips may need this.
- Progress bar scrubbing via D-pad as a fallback while crank is disabled (e.g., hold left/right to seek).
- Larger libraries: cache parsed ID3 tags in a datastore file so boot doesn't re-parse every MP3 each launch.
