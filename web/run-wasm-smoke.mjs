import { createServer } from "node:http";
import { createReadStream } from "node:fs";
import { readFile, stat, writeFile } from "node:fs/promises";
import { createRequire } from "node:module";
import path from "node:path";

const root = path.resolve(process.argv[2] ?? "build");
const require = createRequire(path.join(root, "node", "package.json"));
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
//   SUPERTUX_WASM_HIDE_LOADING=1 hide the loading-screen overlay (to see the
//                          first frames of a level)
//   SUPERTUX_WASM_BURST    after the keys, take this many extra screenshots
//                          back to back (<prefix>-bN.png), to catch fades
//   SUPERTUX_WASM_MEASURE  frames to measure after the capture (GL call counts
//                          with SUPERTUX_WASM_COUNT_GL=1, else timings only)
//   SUPERTUX_WASM_VIEWPORT WIDTHxHEIGHT of the page (default 1280x720)
const sceneLevel = process.env.SUPERTUX_WASM_LEVEL ?? "";
const sceneFrames = Number(process.env.SUPERTUX_WASM_FRAMES ?? 0);
const scenePrefix = process.env.SUPERTUX_WASM_SHOT ?? "";
const sceneF12 = process.env.SUPERTUX_WASM_F12 === "1";
const measureFrames = Number(process.env.SUPERTUX_WASM_MEASURE ?? 0);
const sceneKeys = (process.env.SUPERTUX_WASM_KEYS ?? "").split(",").filter(Boolean);
const keyFrames = Number(process.env.SUPERTUX_WASM_KEY_FRAMES ?? 10);
const burstCount = Number(process.env.SUPERTUX_WASM_BURST ?? 0);
const countGl = process.env.SUPERTUX_WASM_COUNT_GL === "1";
const [viewWidth, viewHeight] = (process.env.SUPERTUX_WASM_VIEWPORT ?? "1280x720").split("x").map(Number);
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
  ".wasm": "application/wasm",
  ".map": "application/json",
  ".png": "image/png",
  ".webp": "image/webp",
};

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
    res.writeHead(200, {
      "Content-Type": mime[path.extname(filename)] ?? "application/octet-stream",
      "Content-Length": details.size,
      "Cache-Control": "no-store",
      "Access-Control-Allow-Origin": "*",
    });
    createReadStream(filename).pipe(res);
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
      for (const key of sceneKeys) {
        await page.keyboard.press(key, { delay: 120 });
        await waitForFrames(page, keyFrames);
      }
    }
    await waitForFrames(page, sceneFrames);
    for (let i = 0; i < burstCount; ++i) {
      await page.screenshot({ path: `${scenePrefix}-b${i}.png` });
    }
    await page.screenshot({ path: `${scenePrefix}.png` });
    log(`SCENE: wrote ${scenePrefix}.png after ${sceneFrames} frames`);
    if (sceneF12) {
      await page.keyboard.press("F12");
      await waitForFrames(page, 5);
      const shot = await readGameScreenshot(page);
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

await new Promise(resolve => server.listen(0, "127.0.0.1", resolve));
const url = `http://127.0.0.1:${server.address().port}/supertux2.html`;

try {
  browser = await chromium.launch({
    headless: true,
    args: [
      "--no-sandbox",
      "--use-gl=angle",
      "--use-angle=swiftshader",
      "--enable-webgl",
      "--enable-unsafe-swiftshader",
      "--ignore-gpu-blocklist",
    ],
  });
  const page = await browser.newPage({ viewport: { width: viewWidth, height: viewHeight } });

  if (sceneMode || measureFrames > 0) {
    const staged = [];
    for (const file of stagedFiles) {
      staged.push({ path: file.virtual, data: (await readFile(file.host)).toString("base64") });
    }
    await page.addInitScript(({ level, staged, countGl, hideLoading }) => {
      window.__supertuxTest = {
        arguments: level ? level.split(" ").filter(Boolean) : [],
        preRun: () => {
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
    }, { level: sceneLevel, staged, countGl, hideLoading: process.env.SUPERTUX_WASM_HIDE_LOADING === "1" });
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

  page.on("console", message => {
    const text = message.text();
    log(`[browser:${message.type()}] ${text}`);
    const phase = text.match(/^\[superTux\]\[phase\] (.+)$/);
    if (phase) {
      lastPhase = phase[1];
      if (lastPhase === "FIRST_FRAME_RENDERED") {
        settle({ ok: true, reason: "SuperTux rendered its first frame." });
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
  const navigation = page.goto(url, { waitUntil: "domcontentloaded" }).catch(error => {
    settle({ ok: false, reason: `Navigation failed: ${error.message}` });
  });
  const timeout = new Promise(resolve => setTimeout(() => {
    resolve({ ok: false, reason: `Timed out after ${timeoutMs} ms; last startup phase: ${lastPhase}` });
  }, timeoutMs));

  let result = await Promise.race([verdict, timeout]);
  if (result.ok) {
    const webgl = await page.evaluate(() => {
      const gl = document.getElementById("canvas")?.getContext("webgl2");
      if (!gl) return null;
      return { version: gl.getParameter(gl.VERSION), renderer: gl.getParameter(gl.RENDERER) };
    });
    if (!webgl) {
      result = { ok: false, reason: "The game presented a frame, but the canvas has no WebGL 2 context." };
    } else {
      log(`WEBGL2: ${webgl.version}; renderer: ${webgl.renderer}`);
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
  if (result.ok && sceneMode) {
    result = await captureScene(page, result);
  }
  log(`RESULT: ${result.ok ? "PASS" : "FAIL"} — ${result.reason}`);
  if (!result.ok) {
    log(`LAST STARTUP PHASE: ${lastPhase}`);
  }

  await navigation;
  try {
    await page.screenshot({ path: path.join(root, "browser-smoke.png"), fullPage: true });
  } catch (error) {
    log(`Screenshot failed: ${error.message}`);
  }

  await writeFile(path.join(root, "browser-smoke.log"), output.join("\n") + "\n");
  await browser.close();
  await new Promise(resolve => server.close(resolve));
  process.exit(result.ok ? 0 : 1);
} catch (error) {
  log(`Harness error: ${error.stack ?? error.message}`);
  await writeFile(path.join(root, "browser-smoke.log"), output.join("\n") + "\n").catch(() => {});
  if (browser) await browser.close().catch(() => {});
  await new Promise(resolve => server.close(resolve));
  process.exit(1);
}
