# Web asset layout and loading flow

The WebAssembly build does not preload the game's data directory (about 320 MB) into one
Emscripten `.data` blob. `tools/web-assets.py` splits `data/` into tiers; the page
(`web/supertux-shell.html` with `web/supertux-assets.js`) downloads, caches and unpacks them; the
game (`src/port/web_assets.cpp`) asks for the rest when it needs it. Native and Android builds are
not affected by any of this.

## Tiers

| Tier | What | How it arrives |
| --- | --- | --- |
| core | what the title screen, its level and its menus open (`tools/web-core-files.txt`), plus the few-hundred-byte `.music` descriptors | one gzip pack, downloaded before the game starts |
| bulk | every other file under 256 KiB (sprites, tiles, levels, sound effects, scripts) | one gzip pack, fetched in the background once the first frame is drawn |
| lazy | music and speech `.ogg`, translations (`locale/*.po`), and any file of 256 KiB or more (large backgrounds, CJK fonts, long sounds) | one file each, fetched the first time the game opens it |

Placeholders (empty files) for every bulk and lazy file are created with the core pack, so
`exists()`, `stat()` and directory listings (the editor's file browsers, the language list) see the
whole tree. The game links with `-Wl,--wrap=PHYSFS_openRead`: before any data file is opened,
`web_assets::ensure()` checks the list in `web-assets.txt` (parsed by `LazyAssets`,
`src/util/lazy_assets.cpp`) and, for a file that has not arrived, suspends the game with Asyncify
until the page has put it into the file system. While it waits, the page shows the loading screen
again with the text "Fetching more of the world".

Two cases avoid that stall:

- Music: `SoundManager::play_music` asks `web_assets::music_ready()` first. If the track is still
  downloading it plays silence and starts the track when `update()` sees it arrive. A `dep` line in
  `web-assets.txt` links each `.music` descriptor to its `.ogg`.
- Translations: the page starts fetching the player's language (`navigator.languages`) in parallel
  with the core download, and the language menu fetches all of them in parallel when it opens.

`tools/web-core-files.txt` is an optimization, not a correctness list. A file missing from it still
works (it comes with the bulk pack); but the game then waits for the bulk pack before the first
frame, and the console shows `[assets] waiting for <path> (bulk)` before `FIRST_FRAME_RENDERED`.
`tools/local-build.sh wasm-smoke` fails on such a line, so the list cannot rot unnoticed.

## Files in the deployed directory

`tools/web-assets.py package` writes (names carry the first 10 hex digits of the SHA-256 of the
content, so a changed file always has a new URL):

```
supertux2.html                  the page (web/supertux-shell.html, import path rewritten)
supertux-assets.<h>.js          the loader module (web/supertux-assets.js)
assets.json                     manifest: URL, compressed and raw size of every file below
supertux2.<h>.js                Emscripten glue
supertux2.<h>.wasm.gz           the engine, gzip
core.<h>.pack.gz                core tier, gzip
bulk.<h>.pack.gz                bulk tier, gzip
lazy/<path>.<h>.<ext>           lazy tier, one file each, not compressed (audio and images do not shrink)
```

A pack is `STPACK1\n`, a little-endian u32 index length, a JSON index (`files`: path, size,
offset; `stubs`: paths that get placeholders), then the file contents back to back, all gzip
compressed as a whole. `web-assets.txt` inside the core pack is the list the game reads
(`bulk`/`lazy`/`dep` lines, tab separated).

No file is above GitHub Pages' 100 MiB limit, so nothing is chunked (the old
`supertux2.data.part??` scheme is gone). Compression is done at build time and decoded in the
browser with `DecompressionStream`, so it does not depend on what the host compresses on the fly.
The engine is compiled with `WebAssembly.compileStreaming` while it downloads and decompresses.

## Cache and updates

Everything the page downloads is stored in Cache Storage (`supertux-assets-v1`) under its hashed
URL. A returning visitor fetches only `assets.json` (revalidated every start; a copy in the cache
lets the game start offline), finds every URL already cached and downloads nothing. After a
release the new manifest names new files; unchanged files keep their URL and stay cached; the
page deletes cache entries the new manifest no longer lists (`AssetStore.pruneCache`). If Cache
Storage is unavailable (private mode, quota) the game still works and downloads every visit.

CI (`wasm.yml`) publishes `build/dist` to `wasm/` on GitHub Pages and then deletes files of older
releases from the `gh-pages` branch (`web-assets.py prune`; the hashed names would otherwise
accumulate because the publish step uses `keep_files`).

## Music size

Tracks are shipped as they are in `data/music` (Vorbis, 100 to 260 kbit/s, 150 MB in total, 112
files). Because each track is fetched when first played, the total only matters for the Pages
size; the size of one track decides how long the silence before it lasts. `web-assets.py package
--music-bitrate 96` re-encodes `music/` with libvorbis at that bitrate (needs `ffmpeg`) and was
not made the default because it is a lossy-to-lossy transcode; see the numbers in `progress.md`.

## Measurements

Headless Chromium against the local harness server (gzip for text types, `Cache-Control:
max-age=600`, ETag), software GL, title screen, `SUPERTUX_WASM_RENDERER=webgl2`. Numbers vary a
few hundred milliseconds from run to run; no real network, so download time is not included.

| | Before (single `.data` blob) | After |
| --- | --- | --- |
| Bytes needed before the first frame | 309.5 MiB (15 files) | 13.1 MiB (core 9.3, wasm.gz 3.4, page and artwork) |
| First frame, cold cache | 14.8 s | 1.8 s |
| First frame, warm cache | 14.7 s (blob not cached) | 1.0 s, 0 bytes transferred |
| Deployed size | about 325 MB (311 MB data, 13 MB wasm, js) | 288 MiB (301.9 MB): core 9.3, bulk 60.6, lazy 213.8, wasm.gz 3.4 |

Native startup (xvfb plus lavapipe, 3 frames, median of 3 wall-clock runs): 8.3 s before, about
1.2 s after (lazy tile and sprite textures, batched uploads).

## Testing

- `tests/unit/lazy_assets_test.cpp`: manifest parsing, path normalization, prefix and dependency
  lookups (ctest).
- `tests/web/test_web_assets.py`: tier classification, pack format, manifest, prune, a full
  `package` run on a toy data directory (ctest `web_assets_python`).
- `tests/web/assets.test.mjs`: pack parsing, cache keys and invalidation, locale selection (ctest
  `web_assets_js`).
- `web/run-wasm-smoke.mjs`: `TIMING:` and `TRANSFER:` lines (time to first frame, bytes served
  before it), `SUPERTUX_WASM_RELOAD=1` for the warm-cache start, `SUPERTUX_WASM_MUSIC_CHECK=1` to
  decode every fetched track with WebAudio. See [building-locally.md](building-locally.md).
