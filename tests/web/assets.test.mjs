// Tests for web/supertux-assets.js (run with: node --test tests/web).
import test from 'node:test';
import assert from 'node:assert/strict';
import { execFileSync } from 'node:child_process';
import { mkdtempSync, writeFileSync, mkdirSync, readFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import {
  normalizePath, parsePack, manifestUrls, staleCacheKeys, localeCandidates,
  formatBytes, blockingBytes, MANIFEST_NAME, AssetStore,
} from '../../web/supertux-assets.js';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');

function packBytes(files, stubs = []) {
  // Same layout as build_pack in tools/web-assets.py.
  let offset = 0;
  const index = { files: [], stubs };
  for (const [name, data] of files) { index.files.push({ path: name, size: data.length, offset }); offset += data.length; }
  const json = new TextEncoder().encode(JSON.stringify(index));
  const header = new Uint8Array(8 + 4);
  header.set(new TextEncoder().encode('STPACK1\n'));
  new DataView(header.buffer).setUint32(8, json.length, true);
  return Buffer.concat([header, json, ...files.map(([, data]) => data)]);
}

test('normalizePath matches the C++ rules', () => {
  assert.equal(normalizePath('/music//a/./b/../c.ogg'), 'music/a/c.ogg');
  assert.equal(normalizePath('../x'), 'x');
  assert.equal(normalizePath('a\\b'), 'a/b');
  assert.equal(normalizePath(''), '');
});

test('parsePack reads files and stubs', () => {
  const bytes = new Uint8Array(packBytes([['a/b.txt', Buffer.from('hello')], ['c', Buffer.from([1, 2, 3])]], ['later.ogg']));
  const pack = parsePack(bytes);
  assert.deepEqual(pack.stubs, ['later.ogg']);
  assert.equal(pack.files.length, 2);
  const [a, c] = pack.files;
  assert.equal(new TextDecoder().decode(bytes.subarray(a.start, a.start + a.size)), 'hello');
  assert.deepEqual([...bytes.subarray(c.start, c.start + c.size)], [1, 2, 3]);
});

test('parsePack rejects garbage and truncated packs', () => {
  assert.throws(() => parsePack(new Uint8Array(32)), /Not a SuperTux/);
  const bytes = new Uint8Array(packBytes([['a', Buffer.from('hello')]]));
  assert.throws(() => parsePack(bytes.subarray(0, bytes.length - 2)), /Truncated/);
});

const manifest = {
  version: 1,
  wasm: { url: 'supertux2.aaaa.wasm.gz', size: 100 },
  js: { url: 'supertux2.bbbb.js', size: 10 },
  core: { url: 'core.cccc.pack.gz', size: 50 },
  bulk: { url: 'bulk.dddd.pack.gz', size: 500 },
  lazy: {
    'music/a.ogg': { url: 'lazy/music/a.1111.ogg', size: 3 },
    'locale/de.po': { url: 'lazy/locale/de.2222.po', size: 3 },
    'locale/de_AT.po': { url: 'lazy/locale/de_AT.3333.po', size: 3 },
    'locale/pt_BR.po': { url: 'lazy/locale/pt_BR.4444.po', size: 3 },
  },
};

test('manifestUrls lists everything the manifest references', () => {
  const urls = manifestUrls(manifest);
  assert.equal(urls.size, 8);
  assert.ok(urls.has('lazy/music/a.1111.ogg'));
  assert.ok(urls.has('core.cccc.pack.gz'));
});

test('staleCacheKeys keeps current files and the manifest, drops old releases', () => {
  const cached = [MANIFEST_NAME, 'core.cccc.pack.gz', 'core.old0.pack.gz', 'lazy/music/a.1111.ogg', 'lazy/music/a.0000.ogg', 'supertux2.aaaa.wasm.gz'];
  assert.deepEqual(staleCacheKeys(cached, manifest), ['core.old0.pack.gz', 'lazy/music/a.0000.ogg']);
  assert.deepEqual(staleCacheKeys([], manifest), []);
});

test('a changed file gets a new url, so the old cache entry is stale', () => {
  const next = structuredClone(manifest);
  next.core.url = 'core.eeee.pack.gz';
  assert.deepEqual(staleCacheKeys(['core.cccc.pack.gz', 'core.eeee.pack.gz'], next), ['core.cccc.pack.gz']);
});

test('localeCandidates prefers the region, then the language, only for listed files', () => {
  assert.deepEqual(localeCandidates(['de-AT', 'en-US'], manifest.lazy), ['locale/de_AT.po', 'locale/de.po']);
  assert.deepEqual(localeCandidates(['pt-BR', 'pt'], manifest.lazy), ['locale/pt_BR.po']);
  assert.deepEqual(localeCandidates(['en-US', 'xx'], manifest.lazy), []);
  assert.deepEqual(localeCandidates(undefined, manifest.lazy), []);
});

test('adoptManifest takes the inlined manifest only when versions match', () => {
  const store = new AssetStore({});
  assert.equal(store.adoptManifest({ version: 1, core: { url: 'core.x.pack.gz' } }), true);
  assert.equal(store.manifest.core.url, 'core.x.pack.gz');
  store.manifest = null;
  assert.equal(store.adoptManifest({ version: 2 }), false);
  assert.equal(store.manifest, null);
  assert.equal(store.adoptManifest(undefined), false);
});

test('formatBytes and blockingBytes', () => {
  assert.equal(formatBytes(512), '512 B');
  assert.equal(formatBytes(2048), '2 KB');
  assert.equal(formatBytes(5 * 1048576), '5.0 MB');
  assert.equal(blockingBytes(manifest), 150);
});

test('a pack written by tools/web-assets.py is readable here', () => {
  const dir = mkdtempSync(path.join(tmpdir(), 'st-pack-'));
  const script = `
import importlib.util, sys
spec = importlib.util.spec_from_file_location("w", ${JSON.stringify(path.join(root, 'tools', 'web-assets.py'))})
w = importlib.util.module_from_spec(spec); spec.loader.exec_module(w)
open(sys.argv[1], "wb").write(w.build_pack([("x/y.txt", b"payload"), ("z", b"")], ["stub.ogg"]))
`;
  execFileSync('python3', ['-I', '-c', script, path.join(dir, 'p.bin')]);
  const bytes = new Uint8Array(readFileSync(path.join(dir, 'p.bin')));
  const pack = parsePack(bytes);
  assert.deepEqual(pack.stubs, ['stub.ogg']);
  const file = pack.files.find(f => f.path === 'x/y.txt');
  assert.equal(new TextDecoder().decode(bytes.subarray(file.start, file.start + file.size)), 'payload');
});
