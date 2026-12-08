import { createServer } from "node:http";
import { createReadStream } from "node:fs";
import { readFile, stat, writeFile } from "node:fs/promises";
import { createRequire } from "node:module";
import path from "node:path";
import { createGzip } from "node:zlib";

const root = path.resolve(process.argv[2] ?? "build");
// playwright-core lives in <root>/node by default; SUPERTUX_WASM_NODE_DIR points elsewhere
// (the packaged web directory is a subdirectory of the build directory).
const require = createRequire(path.join(process.env.SUPERTUX_WASM_NODE_DIR ?? path.join(root, "node"), "package.json"));
const logDir = process.env.SUPERTUX_WASM_LOG_DIR ?? root;
const { chromium } = require("playwright-core");
const timeoutMs = Number(process.env.SUPERTUX_WASM_SMOKE_TIMEOUT_MS ?? 180000);
// Optional scene capture (all unset: plain startup smoke test):
//   SUPERTUX_WASM_LEVEL    game arguments (space separated), e.g.
//                          levels/world2/cave_patrol.stl or "--editor levels/...stl"
//   SUPERTUX_WASM_FRAMES   wait for this many animation frames after the first
//                          drawn frame, then capture
//   SUPERTUX_WASM_SHOT     output prefix; writes <prefix>.png (canvas as the
//                          browser composites it) and, with SUPERTUX_WASM_F12=1,
//                          <prefix>-f12.png (the game's own F12 screenshot)
//   SUPERTUX_WASM_STAGE    host:virtual,... files copied into the virtual
//                          file system before the game starts
//   SUPERTUX_WASM_KEYS     Playwright key names pressed (comma separated, 30
//                          frames after the first drawn frame), e.g. Space to
//                          dismiss the level intro card
//   SUPERTUX_WASM_KEY_FRAMES frames to wait after each key (default 10)
//   SUPERTUX_WASM_KEY_MS   wait this many milliseconds (not animation frames) after
//                          each key and for the final settle; needed on slow
//                          software rendering, where an animation frame is not
//                          a drawn game frame
//   SUPERTUX_WASM_KEY_HOLD_MS how long each key stays down (default 120); a tap shorter
//                          than one drawn frame is lost on slow software rendering
//   SUPERTUX_WASM_KEY_START_MS wait this long before the first key (a level can
//                          take seconds to load after the first frame of the title)
//   SUPERTUX_WASM_HIDE_LOADING=1 hide the loading-screen overlay (to see the
//                          first frames of a level)
//   SUPERTUX_WASM_BURST    after the keys, take this many extra screenshots
//                          back to back (<prefix>-bN.png), to catch fades
//   SUPERTUX_WASM_MEASURE  frames to measure after the capture (GL call counts
//                          with SUPERTUX_WASM_COUNT_GL=1, else timings only)
//   SUPERTUX_WASM_ENV      NAME=value,... set in the game's environment before it
//                          starts (e.g. SUPERTUX_GPU_STATS=60,SUPERTUX_FRAME_STATS=100;
//                          the game logs them at info level, so add --verbose
//                          to SUPERTUX_WASM_LEVEL)
//   SUPERTUX_WASM_CONFIG   host file with the game's config (sexp), put where the page
//                          restores a saved config from (localStorage), e.g.
//                          (supertux-config (video (fsr_mode 2) (use_hdr #t)))
//   SUPERTUX_WASM_DEVICE_LOST=1  after the first frame, crash Chromium's GPU process (a real
//                          WebGPU device loss) and require that the page reloads
//                          itself and the game ends up rendering on WebGL 2
//   SUPERTUX_WASM_VIEWPORT WIDTHxHEIGHT of the page (default 1280x720)
//   SUPERTUX_WASM_RENDERER auto (default) | webgpu | webgl2: the page's ?renderer=
//                          parameter
//   SUPERTUX_WASM_WEBGPU   on (default): Chromium gets the WebGPU-on-SwiftShader flags
//                          (see launch below);
//                          off: no WebGPU flags (navigator.gpu exists, the adapter is null);
//                          nogpu: no WebGPU flags and navigator.gpu is deleted;
//                          fail: WebGPU works but the page injects a pipeline
//                          validation error, exercising the in-process fallback
//   SUPERTUX_WASM_EXPECT   webgpu | webgl2: fail unless the game ends up on it
//                          (default: whatever the page picked, shown in the log)
//   SUPERTUX_WASM_RELOAD=1 after the first frame, reload the page in the same browser
//                          context and time the second start (warm cache: HTTP cache,
//                          Cache Storage). Every run logs TIMING and TRANSFER lines:
//                          milliseconds from navigation to the first drawn frame, and the
//                          bytes the local server sent before it (what a visitor downloads).
//   (always on)            a plain startup run (no SUPERTUX_WASM_LEVEL) fails if the game waits for a data
//                          file ("[assets] waiting for ...") before its first frame
//   SUPERTUX_WASM_NODE_DIR  directory holding node_modules/playwright-core (default <root>/node)
//   SUPERTUX_WASM_LOG_DIR   where browser-smoke.log/.png are written (default <root>)
//   SUPERTUX_WASM_SERVER_GZIP=0 do not gzip text-like files (js, html, json, wasm) for
//                          clients that accept it (default: gzip, like a typical static host)
//   SUPERTUX_WASM_MUSIC_CHECK=1 after the scene, decode every .ogg in the game's file system
//                          with WebAudio and log MUSIC lines (verifies lazily fetched tracks)
const sceneLevel = process.env.SUPERTUX_WASM_LEVEL ?? "";
const sceneFrames = Number(process.env.SUPERTUX_WASM_FRAMES ?? 0);
const scenePrefix = process.env.SUPERTUX_WASM_SHOT ?? "";
const sceneF12 = process.env.SUPERTUX_WASM_F12 === "1";
const measureFrames = Number(process.env.SUPERTUX_WASM_MEASURE ?? 0);
const sceneKeys = (process.env.SUPERTUX_WASM_KEYS ?? "").split(",").filter(Boolean);
const keyFrames = Number(process.env.SUPERTUX_WASM_KEY_FRAMES ?? 10);
const keyStartMs = Number(process.env.SUPERTUX_WASM_KEY_START_MS ?? 0);
const keyHoldMs = Number(process.env.SUPERTUX_WASM_KEY_HOLD_MS ?? 120);
const keyMs = Number(process.env.SUPERTUX_WASM_KEY_MS ?? 0);
const burstCount = Number(process.env.SUPERTUX_WASM_BURST ?? 0);
const countGl = process.env.SUPERTUX_WASM_COUNT_GL === "1";
const [viewWidth, viewHeight] = (process.env.SUPERTUX_WASM_VIEWPORT ?? "1280x720").split("x").map(Number);
const rendererParam = process.env.SUPERTUX_WASM_RENDERER ?? "auto";
const webgpuMode = process.env.SUPERTUX_WASM_WEBGPU ?? "on";
const expectRenderer = process.env.SUPERTUX_WASM_EXPECT ?? "";
if (!["on", "off", "nogpu", "fail"].includes(webgpuMode)) throw new Error(`bad SUPERTUX_WASM_WEBGPU=${webgpuMode}`);
const gameEnv = (process.env.SUPERTUX_WASM_ENV ?? "").split(",").filter(Boolean).map(pair => {
  const index = pair.indexOf("=");
  return [pair.slice(0, index), pair.slice(index + 1)];
});
const stagedFiles = [];
for (const pair of (process.env.SUPERTUX_WASM_STAGE ?? "").split(",").filter(Boolean)) {
  const index = pair.lastIndexOf(":");
  stagedFiles.push({ host: pair.slice(0, index), virtual: pair.slice(index + 1) });
}
const sceneMode = sceneFrames > 0 && scenePrefix !== "";
const output = [];
let lastPhase = "(C++ startup has not reported a phase)";
let browser;

function log(message) {
  const line = String(message);
  output.push(line);
  console.log(line);
}

const mime = {
  ".html": "text/html; charset=utf-8",
  ".js": "text/javascript; charset=utf-8",
  ".mjs": "text/javascript; charset=utf-8",
  ".json": "application/json",
  ".wasm": "application/wasm",
  ".map": "application/json",
  ".png": "image/png",
  ".webp": "image/webp",
  ".ogg": "audio/ogg",
  ".gz": "application/gzip",
};
// Text-like files a static host compresses on the fly for clients that send Accept-Encoding: gzip.
const hostCompresses = new Set([".html", ".js", ".mjs", ".json", ".wasm", ".map"]);
const serverGzip = process.env.SUPERTUX_WASM_SERVER_GZIP !== "0";
// Bytes of response bodies sent, per URL path, for the TRANSFER report.
const transfer = new Map();
let transferStart = 0;

const server = createServer(async (req, res) => {
  try {
    const pathname = decodeURIComponent(new URL(req.url, "http://localhost").pathname);
    const relative = pathname === "/" ? "supertux2.html" : pathname.replace(/^\/+/, "");
    const filename = path.resolve(root, relative);
    if (!filename.startsWith(root + path.sep)) {
      res.writeHead(403).end("Forbidden");
      return;
    }
    const details = await stat(filename);
    if (!details.isFile()) {
      res.writeHead(404).end();
      return;
    }
    const extension = path.extname(filename);
    const headers = {
      "Content-Type": mime[extension] ?? "application/octet-stream",
      // GitHub Pages sends max-age=600; the HTTP cache then serves a repeat visit within ten minutes.
      "Cache-Control": process.env.SUPERTUX_WASM_SERVER_CACHE ?? "max-age=600",
      "Last-Modified": details.mtime.toUTCString(),
      "ETag": `"${details.size.toString(16)}-${Math.floor(details.mtimeMs).toString(16)}"`,
      "Access-Control-Allow-Origin": "*",
    };
    if (req.headers["if-none-match"] === headers.ETag) {
      res.writeHead(304, headers).end();
      return;
    }
    const gzip = serverGzip && hostCompresses.has(extension) && /\bgzip\b/.test(req.headers["accept-encoding"] ?? "");
    const account = bytes => transfer.set(pathname, (transfer.get(pathname) ?? 0) + bytes);
    if (gzip) {
      headers["Content-Encoding"] = "gzip";
      res.writeHead(200, headers);
      const sink = createGzip({ level: 6 });
      sink.on("data", chunk => account(chunk.length));
      createReadStream(filename).pipe(sink).pipe(res);
    } else {
      headers["Content-Length"] = details.size;
      res.writeHead(200, headers);
      account(details.size);
      createReadStream(filename).pipe(res);
    }
  } catch {
    res.writeHead(404).end();
  }
});

async function framesSeen(page) {
  return await page.evaluate(() => window.__supertuxFrames?.length ?? 0);
}

async function waitForFrames(page, count) {
  const start = await framesSeen(page);
  while ((await framesSeen(page)) - start < count) {
    await new Promise(resolve => setTimeout(resolve, 50));
  }
}

async function readGameScreenshot(page) {
  return await page.evaluate(() => {
    const dir = "/home/web_user/.local/share/supertux2/screenshots/";
    let names;
    try { names = FS.readdir(dir).filter(n => n.endsWith(".png")).sort(); } catch { return null; }
    if (names.length === 0) return null;
    const data = FS.readFile(dir + names[names.length - 1]);
    let binary = "";
    for (let i = 0; i < data.length; i += 0x8000) binary += String.fromCharCode(...data.subarray(i, i + 0x8000));
    return { name: names[names.length - 1], base64: btoa(binary), count: names.length };
  });
}

function median(values) {
  const sorted = [...values].sort((a, b) => a - b);
  return sorted.length ? sorted[Math.floor(sorted.length / 2)] : 0;
}

async function captureScene(page, result) {
  try {
    if (sceneKeys.length > 0) {
      await waitForFrames(page, 30);
      if (keyStartMs > 0) await new Promise(resolve => setTimeout(resolve, keyStartMs));
      for (const key of sceneKeys) {
        await page.keyboard.press(key, { delay: keyHoldMs });
        if (keyMs > 0) await new Promise(resolve => setTimeout(resolve, keyMs));
        else await waitForFrames(page, keyFrames);
      }
    }
    if (keyMs > 0) await new Promise(resolve => setTimeout(resolve, keyMs));
    else await waitForFrames(page, sceneFrames);
    for (let i = 0; i < burstCount; ++i) {
      await page.screenshot({ path: `${scenePrefix}-b${i}.png` });
    }
    await page.screenshot({ path: `${scenePrefix}.png` });
    const geometry = await page.evaluate(() => {
      const c = document.getElementById("canvas");
      const r = c?.getBoundingClientRect();
      return c ? `canvas ${c.width}x${c.height} css ${Math.round(r.width)}x${Math.round(r.height)} at ${Math.round(r.left)},${Math.round(r.top)}; window ${innerWidth}x${innerHeight} dpr ${devicePixelRatio}` : "no canvas";
    });
    log(`SCENE: ${geometry}`);
    log(`SCENE: wrote ${scenePrefix}.png after ${sceneFrames} frames`);
    const memory = await page.evaluate(() => ({
      wasm: typeof HEAPU8 !== "undefined" ? HEAPU8.length : null,
      js: performance.memory ? performance.memory.usedJSHeapSize : null,
    }));
    log(`MEMORY: wasm heap ${memory.wasm === null ? "n/a" : (memory.wasm / 1048576).toFixed(0) + " MiB"}` +
        `, js heap ${memory.js === null ? "n/a" : (memory.js / 1048576).toFixed(0) + " MiB"} (limit 512 MiB wasm)`);
    if (sceneF12) {
      await page.keyboard.press("F12");
      // The readback finishes a few event-loop turns later (more on slow GPUs): poll for the file.
      let shot = null;
      for (const deadline = Date.now() + 15000; !shot && Date.now() < deadline;) {
        await new Promise(resolve => setTimeout(resolve, 100));
        shot = await readGameScreenshot(page);
      }
      if (!shot) {
        log("SCENE: F12 produced no screenshot file");
        return { ok: false, reason: "F12 produced no screenshot file" };
      }
      await writeFile(`${scenePrefix}-f12.png`, Buffer.from(shot.base64, "base64"));
      log(`SCENE: wrote ${scenePrefix}-f12.png (${shot.name})`);
    }
    if (measureFrames > 0) {
      const from = await framesSeen(page);
      await waitForFrames(page, measureFrames);
      const frames = await page.evaluate(from => window.__supertuxFrames.slice(from), from);
      const total = {};
      for (const frame of frames) {
        for (const [name, n] of Object.entries(frame.counts)) total[name] = (total[name] ?? 0) + n;
      }
      const per = name => ((total[name] ?? 0) / frames.length).toFixed(1);
      const calls = Object.values(total).reduce((a, b) => a + b, 0) / frames.length;
      log(`MEASURE: ${frames.length} frames; cpu_ms median ${median(frames.map(f => f.cpu)).toFixed(2)} ` +
          `mean ${(frames.reduce((a, f) => a + f.cpu, 0) / frames.length).toFixed(2)}; ` +
          `interval_ms median ${median(frames.map(f => f.interval)).toFixed(2)}`);
      if (countGl) {
        log(`MEASURE-GL: calls/frame ${calls.toFixed(1)} drawArrays ${per("drawArrays")} ` +
            `bufferData ${per("bufferData")} bufferSubData ${per("bufferSubData")} ` +
            `bindTexture ${per("bindTexture")} useProgram ${per("useProgram")} ` +
            `uniform ${(Object.entries(total).filter(([n]) => n.startsWith("uniform")).reduce((a, [, n]) => a + n, 0) / frames.length).toFixed(1)} ` +
            `upload_bytes/frame ${Math.round(frames.reduce((a, f) => a + f.bytes, 0) / frames.length)} ` +
            `readPixels ${per("readPixels")} getError ${per("getError")}`);
      }
    }
  } catch (error) {
    return { ok: false, reason: `Scene capture failed: ${error.stack ?? error.message}` };
  }
  return result;
}

// Decodes every track that has been fetched into the game's file system with WebAudio:
// proves the lazily fetched music is intact, not just present.
async function checkMusic(page, result) {
  const report = await page.evaluate(async () => {
    const found = [];
    const walk = dir => {
      for (const name of FS.readdir(dir)) {
        if (name === "." || name === "..") continue;
        const full = dir + "/" + name;
        const stat = FS.stat(full);
        if (FS.isDir(stat.mode)) walk(full);
        else if (name.endsWith(".ogg") && stat.size > 0) found.push({ path: full, size: stat.size });
      }
    };
    walk("/data/music");
    const context = new OfflineAudioContext(2, 44100, 44100);
    const decoded = [];
    for (const file of found) {
      try {
        const buffer = await context.decodeAudioData(FS.readFile(file.path).slice().buffer);
        decoded.push({ ...file, seconds: buffer.duration, ok: buffer.duration > 1 });
      } catch (error) {
        decoded.push({ ...file, ok: false, error: String(error) });
      }
    }
    return decoded;
  });
  for (const track of report) {
    log(`MUSIC: ${track.path} ${track.size} bytes ${track.ok ? `decoded, ${track.seconds.toFixed(1)} s` : `DECODE FAILED ${track.error ?? ""}`}`);
  }
  if (report.length === 0) return { ok: false, reason: "MUSIC: no music track has been fetched into the file system" };
  if (report.some(track => !track.ok)) return { ok: false, reason: "MUSIC: a fetched track did not decode" };
  return result;
}

async function testDeviceLost(page, result) {
  const before = await page.evaluate(() => window.__supertuxActiveRenderer ?? null);
  if (before !== "webgpu") return { ok: false, reason: `device-lost test needs the webgpu renderer, the game uses ${before}` };
  const framesBefore = output.filter(line => line.includes("[superTux][phase] FIRST_FRAME_RENDERED")).length;
  const cdp = await browser.newBrowserCDPSession();
  log("DEVICE-LOST: crashing the GPU process");
  await cdp.send("Browser.crashGpuProcess").catch(error => log(`DEVICE-LOST: crash request: ${error.message}`));
  const deadline = Date.now() + 120000;
  while (Date.now() < deadline) {
    await new Promise(resolve => setTimeout(resolve, 500));
    const frames = output.filter(line => line.includes("[superTux][phase] FIRST_FRAME_RENDERED")).length;
    if (frames <= framesBefore) continue;
    try {
      const after = await page.evaluate(() => window.__supertuxActiveRenderer ?? null);
      const flag = await page.evaluate(() => sessionStorage.getItem("supertux_webgpu_lost"));
      if (after === "webgl2") {
        log(`DEVICE-LOST: reloaded into webgl2 (sessionStorage flag ${flag})`);
        return result;
      }
      if (after) return { ok: false, reason: `after the device loss the game uses ${after}, expected webgl2` };
    } catch { /* page is navigating */ }
  }
  return { ok: false, reason: "no reload into WebGL 2 within 120 s of the GPU process crash" };
}

await new Promise(resolve => server.listen(0, "127.0.0.1", resolve));
const url = `http://127.0.0.1:${server.address().port}/supertux2.html?renderer=${encodeURIComponent(rendererParam)}`;

try {
  browser = await chromium.launch({
    headless: true,
    args: [
      "--no-sandbox",
      "--enable-webgl",
      "--enable-unsafe-swiftshader",
      "--ignore-gpu-blocklist",
      // Software rendering. WebGPU needs ANGLE on SwiftShader's Vulkan and the
      // Vulkan feature: --enable-unsafe-webgpu alone hands out an adapter, but
      // the canvas has no swap chain ("Could not find SharedImageBackingFactory")
      // and the device is lost at the first present. WebGL 2 works with either set.
      ...(webgpuMode === "off" || webgpuMode === "nogpu"
        ? ["--use-gl=angle", "--use-angle=swiftshader"]
        : ["--enable-unsafe-webgpu", "--enable-features=Vulkan", "--use-angle=vulkan", "--use-vulkan=swiftshader"]),
    ],
  });
  const page = await browser.newPage({ viewport: { width: viewWidth, height: viewHeight } });
  if (process.env.SUPERTUX_WASM_CONFIG) {
    const configText = (await readFile(process.env.SUPERTUX_WASM_CONFIG)).toString("utf8");
    await page.addInitScript(text => { localStorage.setItem("supertux2_config", text); }, configText);
  }
  if (webgpuMode === "nogpu") {
    await page.addInitScript(() => {
      Object.defineProperty(Navigator.prototype, "gpu", { get: () => undefined, configurable: true });
    });
  } else if (webgpuMode === "fail") {
    await page.addInitScript(() => { window.__supertuxTestFailWebGPU = true; });
  }

  if (sceneMode || measureFrames > 0 || gameEnv.length > 0) {
    const staged = [];
    for (const file of stagedFiles) {
      staged.push({ path: file.virtual, data: (await readFile(file.host)).toString("base64") });
    }
    await page.addInitScript(({ level, staged, countGl, hideLoading, gameEnv }) => {
      window.__supertuxTest = {
        arguments: level ? level.split(" ").filter(Boolean) : [],
        preRun: () => {
          for (const [name, value] of gameEnv) ENV[name] = value;
          for (const file of staged) {
            const dir = file.path.slice(0, file.path.lastIndexOf("/"));
            if (dir) FS.mkdirTree(dir);
            FS.writeFile(file.path, Uint8Array.from(atob(file.data), c => c.charCodeAt(0)));
          }
        },
      };

      // Per animation frame bookkeeping: callback CPU time, interval, and
      // (optionally) every WebGL 2 call with the bytes uploaded to buffers.
      const counts = {};
      let bytes = 0;
      if (countGl) {
        const proto = WebGL2RenderingContext.prototype;
        for (const name of Object.getOwnPropertyNames(proto)) {
          const descriptor = Object.getOwnPropertyDescriptor(proto, name);
          const original = descriptor.value;
          if (typeof original !== "function" || name === "constructor") continue;
          proto[name] = function (...args) {
            counts[name] = (counts[name] ?? 0) + 1;
            // WebGL 2 forms from Emscripten: (target, heap, usage, srcOffset, length)
            // and (target, offset, heap, srcOffset, length); length counts elements.
            if (name === "bufferData")
              bytes += typeof args[1] === "number" ? args[1] : (args.length >= 5 ? args[4] : (args[1]?.byteLength ?? 0));
            if (name === "bufferSubData")
              bytes += args.length >= 5 ? args[4] : (args[2]?.byteLength ?? 0);
            return original.apply(this, args);
          };
        }
      }
      if (hideLoading) {
        document.addEventListener("DOMContentLoaded", () => {
          const style = document.createElement("style");
          style.textContent = ".loading-screen{display:none!important}";
          document.head.appendChild(style);
        });
      }
      const frames = [];
      let last = 0;
      const rAF = window.requestAnimationFrame.bind(window);
      window.requestAnimationFrame = callback => rAF(time => {
        for (const key of Object.keys(counts)) delete counts[key];
        bytes = 0;
        const start = performance.now();
        callback(time);
        const cpu = performance.now() - start;
        frames.push({ cpu, interval: last ? time - last : 0, counts: { ...counts }, bytes });
        last = time;
      });
      window.__supertuxFrames = frames;
    }, { level: sceneLevel, staged, countGl, hideLoading: process.env.SUPERTUX_WASM_HIDE_LOADING === "1", gameEnv });
  }

  let finish;
  const verdict = new Promise(resolve => { finish = resolve; });
  let finished = false;
  const settle = result => {
    if (!finished) {
      finished = true;
      finish(result);
    }
  };

  let navigationStart = 0;
  let firstFrameCount = 0;
  const blockedAtStartup = [];
  const reportFirstFrame = () => {
    const elapsed = Math.round(performance.now() - navigationStart);
    let total = 0;
    for (const bytes of transfer.values()) total += bytes;
    const top = [...transfer.entries()].sort((a, b) => b[1] - a[1]).slice(0, 6)
      .map(([name, bytes]) => `${name} ${(bytes / 1048576).toFixed(2)} MiB`).join(", ");
    ++firstFrameCount;
    log(`TIMING: start #${firstFrameCount}: first frame ${elapsed} ms after navigation`);
    log(`TRANSFER: start #${firstFrameCount}: ${(total / 1048576).toFixed(2)} MiB (${total} bytes) in ${transfer.size} files before the first frame; largest: ${top}`);
  };

  page.on("console", message => {
    const text = message.text();
    log(`[browser:${message.type()}] ${text}`);
    // The game waits for a data file that is not in the first download: before the
    // first frame this means tools/web-core-files.txt misses a file the title opens.
    const waited = text.match(/\[assets\] waiting for (\S+ ?[^(]*) \((bulk|lazy)\)/);
    if (waited && firstFrameCount === 0 && sceneLevel === "") {
      blockedAtStartup.push(waited[1].trim());
    }
    const phase = text.match(/^\[superTux\]\[phase\] (.+)$/);
    if (phase) {
      lastPhase = phase[1];
      if (lastPhase === "FIRST_FRAME_RENDERED") {
        reportFirstFrame();
        if (blockedAtStartup.length > 0 && firstFrameCount === 1) {
          settle({ ok: false, reason: `The game waited for data files before its first frame; add them to tools/web-core-files.txt: ${blockedAtStartup.join(", ")}` });
        } else {
          settle({ ok: true, reason: "SuperTux rendered its first frame." });
        }
      }
    }
    if (/Unhandled startup rejection|RuntimeError:|WebGL initialization failed|WebGL shader compilation failed|WebGL shader linking failed/i.test(text)) {
      settle({ ok: false, reason: text });
    }
  });

  page.on("pageerror", error => {
    log(`[pageerror] ${error.stack ?? error.message}`);
    settle({ ok: false, reason: error.message });
  });

  page.on("requestfailed", request => {
    log(`[requestfailed] ${request.url()} — ${request.failure()?.errorText ?? "unknown error"}`);
  });

  log(`Opening ${url}`);
  log(`Timeout: ${timeoutMs} ms`);
  navigationStart = performance.now();
  const navigation = page.goto(url, { waitUntil: "domcontentloaded" }).catch(error => {
    settle({ ok: false, reason: `Navigation failed: ${error.message}` });
  });
  const timeout = new Promise(resolve => setTimeout(() => {
    resolve({ ok: false, reason: `Timed out after ${timeoutMs} ms; last startup phase: ${lastPhase}` });
  }, timeoutMs));

  let result = await Promise.race([verdict, timeout]);
  if (result.ok) {
    const active = await page.evaluate(() => {
      const canvas = document.getElementById("canvas");
      const renderer = window.__supertuxActiveRenderer ?? null;
      let context = null;
      if (renderer === "webgl2") {
        const gl = canvas?.getContext("webgl2");
        if (gl) context = `${gl.getParameter(gl.VERSION)}; renderer: ${gl.getParameter(gl.RENDERER)}`;
      } else if (renderer === "webgpu") {
        // getContext returns the context the game already created, or null if
        // the canvas holds a different kind.
        if (canvas?.getContext("webgpu")) context = "WebGPU canvas context";
      }
      return { renderer, context, requested: window.__supertuxRenderer, reason: window.__supertuxRendererReason };
    });
    if (!active.renderer || !active.context) {
      result = { ok: false, reason: `The game presented a frame, but the canvas has no context for renderer ${active.renderer}.` };
    } else if (expectRenderer && active.renderer !== expectRenderer) {
      result = { ok: false, reason: `Expected the ${expectRenderer} renderer but the game uses ${active.renderer} (page selected ${active.requested}${active.reason ? ": " + active.reason : ""}).` };
    } else {
      log(`RENDERER: ${active.renderer} (${active.context}); page selected ${active.requested}${active.reason ? " because: " + active.reason : ""}`);
      const artwork = await page.evaluate(async () => {
        const images = Array.from(document.querySelectorAll("#loading img"));
        return await Promise.all(images.map(async image => {
          try {
            await image.decode();
            return { src: image.getAttribute("src"), loaded: image.naturalWidth > 0 };
          } catch {
            return { src: image.getAttribute("src"), loaded: false };
          }
        }));
      });
      const missingArtwork = artwork.filter(image => !image.loaded);
      if (missingArtwork.length > 0) {
        result = {
          ok: false,
          reason: "Loading-screen artwork failed to load: " + missingArtwork.map(image => image.src).join(", "),
        };
      } else {
        log(`LOADING ARTWORK: ${artwork.length} images loaded.`);
      }
    }
  }
  if (result.ok && process.env.SUPERTUX_WASM_DEVICE_LOST === "1") {
    result = await testDeviceLost(page, result);
  }
  if (result.ok && sceneMode) {
    result = await captureScene(page, result);
  }
  if (result.ok && process.env.SUPERTUX_WASM_MUSIC_CHECK === "1") {
    result = await checkMusic(page, result);
  }
  if (result.ok && process.env.SUPERTUX_WASM_RELOAD === "1") {
    // A returning visitor has let the first visit finish: wait for the background
    // package to be installed (and so cached) before the second start.
    for (const deadline = Date.now() + 90000; Date.now() < deadline;) {
      if (output.some(line => line.includes("Bulk data installed"))) break;
      await new Promise(resolve => setTimeout(resolve, 100));
    }
    await new Promise(resolve => setTimeout(resolve, 1000));
    transfer.clear();
    const before = firstFrameCount;
    navigationStart = performance.now();
    await page.reload({ waitUntil: "domcontentloaded" });
    const deadline = Date.now() + timeoutMs;
    while (firstFrameCount === before && Date.now() < deadline) {
      await new Promise(resolve => setTimeout(resolve, 50));
    }
    if (firstFrameCount === before) result = { ok: false, reason: "no first frame after reloading the page" };
  }
  log(`RESULT: ${result.ok ? "PASS" : "FAIL"} — ${result.reason}`);
  if (!result.ok) {
    log(`LAST STARTUP PHASE: ${lastPhase}`);
  }

  await navigation;
  try {
    await page.screenshot({ path: path.join(logDir, "browser-smoke.png"), fullPage: true });
  } catch (error) {
    log(`Screenshot failed: ${error.message}`);
  }

  await writeFile(path.join(logDir, "browser-smoke.log"), output.join("\n") + "\n");
  await browser.close();
  await new Promise(resolve => server.close(resolve));
  process.exit(result.ok ? 0 : 1);
} catch (error) {
  log(`Harness error: ${error.stack ?? error.message}`);
  await writeFile(path.join(logDir, "browser-smoke.log"), output.join("\n") + "\n").catch(() => {});
  if (browser) await browser.close().catch(() => {});
  await new Promise(resolve => server.close(resolve));
  process.exit(1);
}
