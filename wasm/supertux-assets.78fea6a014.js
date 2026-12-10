// SuperTux Remastered: loading of the browser build's game data.
//
// tools/web-assets.py splits the data directory into a core pack (needed before
// the first frame), a bulk pack (fetched in the background) and individual lazy
// files (music, translations, large images), and describes them in assets.json.
// This module downloads them, keeps them in Cache Storage under content-hashed
// URLs, and writes them into the game's in-memory file system. See
// docs/web-assets.md.
//
// The functions at the top are pure and covered by tests/web/assets.test.mjs;
// AssetStore at the bottom needs a browser (fetch, caches, DecompressionStream).

export const PACK_MAGIC = 'STPACK1\n';
export const CACHE_NAME = 'supertux-assets-v1';
export const MANIFEST_NAME = 'assets.json';
export const MANIFEST_VERSION = 1;

// Collapses '.', '..' and duplicate slashes; the result has no leading slash.
// Mirrors LazyAssets::normalize in src/util/lazy_assets.cpp.
export function normalizePath(path) {
  const parts = [];
  for (const part of String(path).replace(/\\/g, '/').split('/')) {
    if (part === '' || part === '.') continue;
    if (part === '..') { parts.pop(); continue; }
    parts.push(part);
  }
  return parts.join('/');
}

// Reads the index of a decompressed pack (see build_pack in tools/web-assets.py):
// magic, u32 little-endian index length, JSON index, then the file contents.
export function parsePack(bytes) {
  const magic = new TextDecoder().decode(bytes.subarray(0, PACK_MAGIC.length));
  if (magic !== PACK_MAGIC) throw new Error('Not a SuperTux data pack');
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const indexLength = view.getUint32(PACK_MAGIC.length, true);
  const indexStart = PACK_MAGIC.length + 4;
  const index = JSON.parse(new TextDecoder().decode(bytes.subarray(indexStart, indexStart + indexLength)));
  const base = indexStart + indexLength;
  const files = index.files.map(file => ({ path: file.path, size: file.size, start: base + file.offset }));
  for (const file of files) {
    if (file.start + file.size > bytes.byteLength) throw new Error('Truncated data pack: ' + file.path);
  }
  return { files, stubs: index.stubs || [] };
}

// Every URL the manifest refers to; anything else in the cache is stale.
export function manifestUrls(manifest) {
  const urls = new Set();
  for (const key of ['wasm', 'js', 'core', 'bulk']) {
    if (manifest[key] && manifest[key].url) urls.add(manifest[key].url);
  }
  for (const entry of Object.values(manifest.lazy || {})) urls.add(entry.url);
  return urls;
}

// Which cached requests to delete after an update. `cachedKeys` are the paths of
// the cache's requests relative to the page; the manifest itself is always kept.
export function staleCacheKeys(cachedKeys, manifest) {
  const wanted = manifestUrls(manifest);
  wanted.add(MANIFEST_NAME);
  return cachedKeys.filter(key => !wanted.has(key));
}

// Candidate translation files for the browser's languages, best first, limited to
// those the manifest lists: ['de-AT', 'en'] -> ['locale/de_AT.po', 'locale/de.po'].
export function localeCandidates(languages, lazyFiles) {
  const result = [];
  for (const language of languages || []) {
    const [lang, region] = String(language).split(/[-_]/);
    if (!lang) continue;
    const names = region ? [lang.toLowerCase() + '_' + region.toUpperCase(), lang.toLowerCase()] : [lang.toLowerCase()];
    for (const name of names) {
      const path = 'locale/' + name + '.po';
      if (lazyFiles[path] && !result.includes(path)) result.push(path);
    }
  }
  return result;
}

export function formatBytes(bytes) {
  if (bytes >= 1048576) return (bytes / 1048576).toFixed(1) + ' MB';
  if (bytes >= 1024) return Math.round(bytes / 1024) + ' KB';
  return bytes + ' B';
}

// Total of the downloads that block the first frame, for the progress bar.
export function blockingBytes(manifest) {
  return (manifest.wasm ? manifest.wasm.size : 0) + (manifest.core ? manifest.core.size : 0);
}

async function gunzip(bytes) {
  if (typeof DecompressionStream === 'undefined') {
    throw new Error('This browser cannot decompress the game data (DecompressionStream is missing). Please update it.');
  }
  const stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'));
  return new Uint8Array(await new Response(stream).arrayBuffer());
}

// Reads a response body completely, reporting the bytes as they arrive.
async function readBody(response, onBytes) {
  if (!response.body || !response.body.getReader) {
    const bytes = new Uint8Array(await response.arrayBuffer());
    onBytes(bytes.byteLength);
    return bytes;
  }
  const reader = response.body.getReader();
  const chunks = [];
  let length = 0;
  for (;;) {
    const { done, value } = await reader.read();
    if (done) break;
    chunks.push(value);
    length += value.byteLength;
    onBytes(value.byteLength);
  }
  const bytes = new Uint8Array(length);
  let offset = 0;
  for (const chunk of chunks) { bytes.set(chunk, offset); offset += chunk.byteLength; }
  return bytes;
}

export class AssetStore {
  // options: base (URL the asset paths are relative to), dataRoot (directory in
  // the game's file system), getFS (returns Emscripten's FS), onProgress({loaded,
  // total, fromCache}) for the blocking downloads, onBlocked(label | null) while
  // the game waits for a file, log(message).
  constructor(options) {
    this.base = options.base;
    this.dataRoot = (options.dataRoot || '/data').replace(/\/+$/, '');
    this.getFS = options.getFS;
    this.onProgress = options.onProgress || (() => {});
    this.onBlocked = options.onBlocked || (() => {});
    this.log = options.log || (() => {});
    this.manifest = null;
    this.cache = null;
    this.blockingLoaded = 0;
    this.blockingFromCache = true;
    this.bulkPromise = null;
    this.bulkSettled = false;
    this.bulkOk = false;
    this.lazy = new Map();       // path -> { promise, settled, ok }
    this.waiting = 0;
  }

  url(path) { return new URL(path, this.base).href; }

  async openCache() {
    if (this.cache) return this.cache;
    try {
      if (typeof caches !== 'undefined') this.cache = await caches.open(CACHE_NAME);
    } catch (error) {
      this.log('Cache Storage unavailable: ' + error);
    }
    return this.cache;
  }

  // assets.json is always revalidated; the copy in Cache Storage lets the game
  // start offline once it has been loaded.
  async loadManifest() {
    const cache = await this.openCache();
    const url = this.url(MANIFEST_NAME);
    let manifest = null;
    try {
      const response = await fetch(url, { cache: 'no-cache' });
      if (!response.ok) throw new Error('HTTP ' + response.status);
      const text = await response.text();
      manifest = JSON.parse(text);
      if (cache) await cache.put(url, new Response(text, { headers: { 'Content-Type': 'application/json' } })).catch(() => {});
    } catch (error) {
      const cached = cache ? await cache.match(url) : null;
      if (!cached) throw new Error('Could not load ' + MANIFEST_NAME + ': ' + error.message);
      this.log('Offline: using the cached asset manifest (' + error.message + ')');
      manifest = await cached.json();
    }
    if (manifest.version !== MANIFEST_VERSION) throw new Error('Unsupported asset manifest version ' + manifest.version);
    this.manifest = manifest;
    this.inlined = false;
    return manifest;
  }

  // Uses the manifest that tools/web-assets.py inlined into the page, so the
  // downloads can start before assets.json has made its round trip. A page older
  // than the published files is caught by startBlocking().
  adoptManifest(manifest) {
    if (!manifest || manifest.version !== MANIFEST_VERSION) return false;
    this.manifest = manifest;
    this.inlined = true;
    return true;
  }

  // Runs one of the downloads that block the first frame. When the page was
  // served from a cache and names files that a later release pruned, fall back
  // to the published manifest and try once more.
  async startBlocking(start) {
    try {
      return await start();
    } catch (error) {
      if (!this.inlined) throw error;
      this.log('The page inlined an outdated asset manifest (' + error.message + '); reloading it');
      this.inlined = false;
      await this.loadManifest();
      return start();
    }
  }

  // The cached response for an entry, or a fresh one that is also stored.
  async openEntry(entry, blocking) {
    const cache = await this.openCache();
    const url = this.url(entry.url);
    if (cache) {
      const hit = await cache.match(url);
      if (hit) return { response: hit, fromCache: true };
    }
    const response = await fetch(url);
    if (!response.ok) throw new Error('HTTP ' + response.status + ' for ' + entry.url);
    if (blocking) this.blockingFromCache = false;
    if (cache) {
      // Store a copy; a failure (quota, private mode) only costs the next visit.
      const copy = response.clone();
      cache.put(url, copy).catch(error => this.log('Could not cache ' + entry.url + ': ' + error));
    }
    return { response, fromCache: false };
  }

  noteBlocking(bytes) {
    this.blockingLoaded += bytes;
    this.onProgress({ loaded: this.blockingLoaded, total: blockingBytes(this.manifest), fromCache: this.blockingFromCache });
  }

  // The decompressed bytes of a gzip-compressed pack or file.
  async fetchGzip(entry, blocking) {
    const { response } = await this.openEntry(entry, blocking);
    const packed = await readBody(response, bytes => { if (blocking) this.noteBlocking(bytes); });
    return gunzip(packed);
  }

  async fetchRaw(entry) {
    const { response } = await this.openEntry(entry, false);
    return readBody(response, () => {});
  }

  // Compiles the game's WebAssembly while it downloads and decompresses.
  compileWasm() {
    const entry = this.manifest.wasm;
    return (async () => {
      if (typeof DecompressionStream === 'undefined') {
        throw new Error('This browser cannot decompress the game (DecompressionStream is missing). Please update it.');
      }
      const { response } = await this.openEntry(entry, true);
      let body = response.body;
      if (!body) body = new Blob([await response.arrayBuffer()]).stream();
      const counted = body.pipeThrough(new TransformStream({
        transform: (chunk, controller) => { this.noteBlocking(chunk.byteLength); controller.enqueue(chunk); },
      }));
      const wasm = new Response(counted.pipeThrough(new DecompressionStream('gzip')),
                                { headers: { 'Content-Type': 'application/wasm' } });
      return WebAssembly.compileStreaming(wasm);
    })();
  }

  // The decompressed core pack, ready for installCore().
  fetchCore() {
    return this.fetchGzip(this.manifest.core, true);
  }

  // Writes a pack's files into the file system. Placeholders stand in for the
  // files that arrive later, so exists() and directory listings see the whole
  // tree (an existing file is never replaced by a placeholder). With a
  // `yieldMs` budget the work is cut into slices of that many milliseconds with
  // the browser getting a turn in between, so a large pack installed while the
  // game runs does not freeze it (the result is then a promise).
  installPack(bytes, replacePlaceholders = false, yieldMs = 0) {
    const FS = this.getFS();
    const pack = parsePack(bytes);
    const made = new Set();
    const ensureDir = path => {
      const dir = path.slice(0, path.lastIndexOf('/'));
      if (dir && !made.has(dir)) { FS.mkdirTree(dir); made.add(dir); }
    };
    const split = target => [target.slice(0, target.lastIndexOf('/')), target.slice(target.lastIndexOf('/') + 1)];
    const work = [];
    for (const file of pack.files) work.push({ stub: false, file });
    for (const stub of pack.stubs) work.push({ stub: true, path: stub });
    const step = item => {
      if (item.stub) {
        const target = this.dataRoot + '/' + item.path;
        if (FS.analyzePath(target).exists) return;
        ensureDir(target);
        const [dir, name] = split(target);
        FS.createDataFile(dir, name, new Uint8Array(0), true, true, false);
        return;
      }
      const file = item.file;
      const target = this.dataRoot + '/' + file.path;
      ensureDir(target);
      // The bulk pack replaces the empty placeholders the core pack made for it.
      if (replacePlaceholders) { try { FS.unlink(target); } catch (error) { /* not there */ } }
      // canOwn: the file system keeps this view of the pack's buffer, no copy.
      const [dir, name] = split(target);
      FS.createDataFile(dir, name, bytes.subarray(file.start, file.start + file.size), true, true, true);
    };
    if (!yieldMs) {
      for (const item of work) step(item);
      return pack.files.length;
    }
    return (async () => {
      let sliceStart = performance.now();
      for (const item of work) {
        step(item);
        if (performance.now() - sliceStart > yieldMs) {
          await new Promise(resolve => setTimeout(resolve, 0));
          sliceStart = performance.now();
        }
      }
      return pack.files.length;
    })();
  }

  // The runtime script defines FS as soon as it is parsed, but the file system
  // only works after FS.init(). Files prefetched before that (the player's
  // translation) wait here instead of failing halfway, and are written as soon
  // as it is ready.
  async waitForFS() {
    const ready = () => {
      const FS = this.getFS();
      return FS && FS.initialized ? FS : null;
    };
    for (let waited = 0; !ready() && waited < 30000; waited += 25) {
      await new Promise((resolve) => setTimeout(resolve, 25));
    }
    if (!ready()) throw new Error('The game file system did not start');
  }

  // Replaces a placeholder (or creates the file) with downloaded contents.
  writeFile(path, bytes) {
    const FS = this.getFS();
    const target = this.dataRoot + '/' + path;
    FS.mkdirTree(target.slice(0, target.lastIndexOf('/')));
    FS.writeFile(target, bytes);
  }

  startBulk() {
    if (!this.bulkPromise) {
      const started = performance.now();
      this.bulkPromise = (async () => {
        try {
          const bytes = await this.fetchGzip(this.manifest.bulk, false);
          const count = await this.installPack(bytes, true, 8);
          this.log('Bulk data installed: ' + count + ' files in ' + Math.round(performance.now() - started) + ' ms');
          this.bulkOk = true;
          return true;
        } catch (error) {
          console.error('[superTux] Background game data failed to load:', error);
          return false;
        } finally {
          this.bulkSettled = true;
        }
      })();
    }
    return this.bulkPromise;
  }

  fetchLazy(path) {
    path = normalizePath(path);
    let state = this.lazy.get(path);
    if (!state) {
      const entry = this.manifest.lazy[path];
      state = { settled: false, ok: false, promise: null };
      this.lazy.set(path, state);
      state.promise = (async () => {
        try {
          if (!entry) throw new Error('not in the manifest');
          const bytes = await this.fetchRaw(entry);
          await this.waitForFS();
          this.writeFile(path, bytes);
          state.ok = true;
        } catch (error) {
          console.error('[superTux] Could not fetch ' + path + ':', error);
        } finally {
          state.settled = true;
        }
        return state.ok;
      })();
    }
    return state;
  }

  // Non-blocking: has the file's download finished? Starts it if it has not started.
  settled(path) {
    path = normalizePath(path);
    if (this.manifest.lazy[path]) return this.fetchLazy(path).settled;
    this.startBulk();
    return this.bulkSettled;
  }

  // Runs `promise` while telling the page the game is waiting (it shows the
  // loading screen again); several waits at once count as one.
  async waitFor(label, promise) {
    this.waiting++;
    if (this.waiting === 1) this.onBlocked(label);
    try {
      return await promise;
    } finally {
      if (--this.waiting === 0) this.onBlocked(null);
    }
  }

  // What the game calls (src/port/web_assets.cpp): resolves true once the file is in the file system.
  async ensure(path, kind) {
    path = normalizePath(path);
    if (kind === 'lazy') {
      const state = this.fetchLazy(path);
      return state.settled ? state.ok : this.waitFor(path, state.promise);
    }
    const bulk = this.startBulk();
    return this.bulkSettled ? this.bulkOk : this.waitFor(path, bulk);
  }

  async ensurePrefix(prefix) {
    prefix = normalizePath(prefix);
    const states = Object.keys(this.manifest.lazy).filter(path => path.startsWith(prefix)).map(path => this.fetchLazy(path));
    if (states.every(state => state.settled)) return;
    await this.waitFor(prefix, Promise.all(states.map(state => state.promise)));
  }

  // Starts fetching the player's translation without waiting for the game to ask.
  prefetchLocale(languages) {
    for (const path of localeCandidates(languages, this.manifest.lazy)) this.fetchLazy(path);
  }

  // The object the game talks to (window.supertuxAssets).
  facade() {
    return {
      ensure: (path, kind) => this.ensure(path, kind),
      settled: path => this.settled(path),
      ensurePrefix: prefix => this.ensurePrefix(prefix),
    };
  }

  // Deletes cached files that no current manifest entry refers to.
  async pruneCache() {
    const cache = await this.openCache();
    if (!cache) return 0;
    const base = new URL('./', this.base).href;
    const keys = await cache.keys();
    const relative = keys.map(request => request.url.startsWith(base) ? request.url.slice(base.length) : request.url);
    const stale = new Set(staleCacheKeys(relative, this.manifest));
    let removed = 0;
    for (let i = 0; i < keys.length; i++) {
      if (stale.has(relative[i])) { await cache.delete(keys[i]); removed++; }
    }
    if (typeof caches !== 'undefined') {
      for (const name of await caches.keys()) {
        if (name.startsWith('supertux-assets-') && name !== CACHE_NAME) await caches.delete(name);
      }
    }
    return removed;
  }
}
