#!/usr/bin/env python3
"""Builds the browser (WebAssembly) asset layout of SuperTux Remastered.

The game's data directory (about 320 MB) is not preloaded into the wasm build
as one blob. This tool splits it into tiers and writes a deployable directory:

  core   what is needed to reach the title screen (tools/web-core-files.txt, plus
         the small .music descriptors). Downloaded before the game starts.
  bulk   every other small file. Downloaded in the background once the first
         frame is drawn; a read that arrives earlier waits for it.
  lazy   music, translations, and files of 256 KiB and up (large backgrounds, CJK
         fonts, long sounds). One file each, fetched the first time the game
         opens them.

Everything is content-hashed (file names carry the hash), so a visitor's browser
cache stays valid until a file really changes. See docs/web-assets.md.

Usage:
  tools/web-assets.py package --build build.wasm --data data --shell web/supertux-shell.html \\
        --module web/supertux-assets.js --out build.wasm/dist [--website website/public] \\
        [--music-bitrate 96]
  tools/web-assets.py stats --data data
  tools/web-assets.py prune --dir publish/wasm       # drop files of older releases (hashed names)
  tools/web-assets.py core-list --strace trace.out --data data    # candidates for tools/web-core-files.txt
"""

import argparse
import fnmatch
import gzip
import hashlib
import io
import json
import os
import re
import shutil
import struct
import subprocess
import sys

PACK_MAGIC = b"STPACK1\n"
# Individual files at least this large are fetched on demand instead of being packed.
LAZY_THRESHOLD = 256 * 1024
MANIFEST_VERSION = 1
# The C++ side (src/util/lazy_assets.cpp) reads this file from the core pack.
CPP_MANIFEST_NAME = "web-assets.txt"
CPP_MANIFEST_HEADER = "supertux-assets-manifest 1"
# Where the page wants the inlined manifest and its preload hints.
BOOTSTRAP_MARKER = "<!--SUPERTUX-BOOTSTRAP-->"


def bootstrap_html(manifest, module_name):
    """The inline block that lets the downloads start while the page is parsed.

    The loader otherwise waits for its module, then for assets.json: three round
    trips before the first byte of the game arrives. The manifest content is the
    same one assets.json carries (a stale page falls back to it, see
    AssetStore.startBlocking in web/supertux-assets.js)."""
    # "</" cannot appear in JSON here, but an escape keeps the browser's parser
    # from ending the inline script early if a file name ever contains it.
    data = json.dumps(manifest, sort_keys=True).replace("</", "<\\/")
    return (
        '<script id="supertux-manifest" type="application/json">%s</script>\n'
        '  <link rel="modulepreload" href="./%s">\n'
        '  <link rel="preload" as="script" href="./%s">'
        % (data, module_name, manifest["js"]["url"])
    )


def short_hash(data, length=10):
    return hashlib.sha256(data).hexdigest()[:length]


def file_hash(path, length=10):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()[:length]


def read_core_patterns(path):
    """Core list: one glob (relative to data/) per line, '#' starts a comment."""
    patterns = []
    with open(path, "r", encoding="utf-8") as handle:
        for line in handle:
            line = line.split("#", 1)[0].strip()
            if line:
                patterns.append(line)
    return patterns


def matches_core(relpath, patterns):
    return any(fnmatch.fnmatchcase(relpath, pattern) for pattern in patterns)


def classify(relpath, size, patterns):
    """Returns "core", "bulk" or "lazy" for a data-relative path with forward slashes."""
    if matches_core(relpath, patterns):
        return "core"
    if relpath.startswith("music/") and relpath.endswith(".music"):
        return "core"  # a few hundred bytes each; reading one must never block
    if relpath.endswith(".ogg") and (relpath.startswith("music/") or relpath.startswith("speech/")):
        return "lazy"
    if relpath.startswith("locale/") and relpath.endswith(".po"):
        # Only the player's language is needed at startup; the page prefetches
        # that one (supertux-assets.js, localeCandidates) instead of waiting for bulk.
        return "lazy"
    if size >= LAZY_THRESHOLD:
        return "lazy"
    return "bulk"


def music_dependencies(text):
    """The .ogg a .music descriptor plays, as written in its (file "...") field."""
    match = re.search(r'\(\s*file\s+"([^"]+)"', text)
    return match.group(1) if match else None


def normalize_path(path):
    """Collapses '.', '..' and duplicate slashes; the result has no leading slash."""
    parts = []
    for part in path.replace("\\", "/").split("/"):
        if part in ("", "."):
            continue
        if part == "..":
            if parts:
                parts.pop()
            continue
        parts.append(part)
    return "/".join(parts)


def scan_data(data_dir):
    """All data files as sorted (relpath, size) pairs."""
    result = []
    for dirpath, dirnames, filenames in os.walk(data_dir):
        dirnames.sort()
        for name in sorted(filenames):
            full = os.path.join(dirpath, name)
            rel = os.path.relpath(full, data_dir).replace(os.sep, "/")
            result.append((rel, os.path.getsize(full)))
    result.sort()
    return result


def build_pack(entries, stubs=()):
    """entries: [(path, bytes)]. Returns the pack bytes (uncompressed).

    Layout: magic, u32 little-endian index length, UTF-8 JSON index
    {"files": [{"path", "size", "offset"}], "stubs": [path]}, then the file
    contents back to back; offsets are relative to the end of the index.
    """
    files = []
    offset = 0
    for path, data in entries:
        files.append({"path": path, "size": len(data), "offset": offset})
        offset += len(data)
    index = json.dumps({"files": files, "stubs": list(stubs)}, separators=(",", ":")).encode("utf-8")
    out = io.BytesIO()
    out.write(PACK_MAGIC)
    out.write(struct.pack("<I", len(index)))
    out.write(index)
    for _, data in entries:
        out.write(data)
    return out.getvalue()


def read_pack(blob):
    """Inverse of build_pack: returns (files: {path: bytes}, stubs: [path])."""
    if blob[:len(PACK_MAGIC)] != PACK_MAGIC:
        raise ValueError("not a SuperTux pack")
    (index_length,) = struct.unpack_from("<I", blob, len(PACK_MAGIC))
    start = len(PACK_MAGIC) + 4
    index = json.loads(blob[start:start + index_length].decode("utf-8"))
    base = start + index_length
    files = {}
    for entry in index["files"]:
        files[entry["path"]] = blob[base + entry["offset"]:base + entry["offset"] + entry["size"]]
    return files, index["stubs"]


def gzip_bytes(data):
    # mtime 0 keeps the output (and so its name and hash) reproducible.
    out = io.BytesIO()
    with gzip.GzipFile(fileobj=out, mode="wb", compresslevel=9, mtime=0) as handle:
        handle.write(data)
    return out.getvalue()


def cpp_manifest(bulk, lazy, deps):
    """Text read by the game (LazyAssets::parse): tab separated, one record per line."""
    lines = [CPP_MANIFEST_HEADER]
    lines += ["bulk\t%s\t%d" % (path, size) for path, size in sorted(bulk)]
    lines += ["lazy\t%s\t%d" % (path, size) for path, size in sorted(lazy)]
    lines += ["dep\t%s\t%s" % (path, needs) for path, needs in sorted(deps.items())]
    return "\n".join(lines) + "\n"


def maybe_reencode_music(src, dst, bitrate_kbps):
    subprocess.run(
        ["ffmpeg", "-v", "error", "-y", "-i", src, "-vn", "-c:a", "libvorbis",
         "-b:a", "%dk" % bitrate_kbps, "-map_metadata", "0", dst],
        check=True)


def write_file(path, data):
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    with open(path, "wb") as handle:
        handle.write(data)


def package(args):
    patterns = read_core_patterns(args.core_list)
    data_dir = args.data
    out = args.out
    shutil.rmtree(out, ignore_errors=True)
    os.makedirs(out)

    files = scan_data(data_dir)
    core, bulk, lazy = [], [], []
    for rel, size in files:
        tier = classify(rel, size, patterns)
        {"core": core, "bulk": bulk, "lazy": lazy}[tier].append((rel, size))

    # Music descriptors name the track they play, so the game can start fetching
    # it (and play silence until it arrives) without parsing the descriptor itself.
    lazy_paths = {path for path, _ in lazy}
    deps = {}
    for rel, _ in core:
        if rel.endswith(".music"):
            with open(os.path.join(data_dir, rel), "r", encoding="utf-8", errors="replace") as handle:
                name = music_dependencies(handle.read())
            if name:
                target = normalize_path(os.path.dirname(rel) + "/" + name)
                if target in lazy_paths:
                    deps[rel] = target

    reencode_dir = None
    if args.music_bitrate:
        reencode_dir = os.path.join(out, ".reencode")
        os.makedirs(reencode_dir)

    def source_path(rel):
        full = os.path.join(data_dir, rel)
        if reencode_dir and rel.endswith(".ogg") and rel.startswith("music/"):
            target = os.path.join(reencode_dir, rel.replace("/", "_"))
            maybe_reencode_music(full, target, args.music_bitrate)
            return target
        return full

    manifest = {"version": MANIFEST_VERSION, "lazy": {}}

    # Lazy files: one file each, uncompressed (audio and images do not compress).
    lazy_sizes = []
    for rel, _ in lazy:
        src = source_path(rel)
        digest = file_hash(src)
        base, ext = os.path.splitext(rel)
        url = "lazy/%s.%s%s" % (base, digest, ext)
        os.makedirs(os.path.dirname(os.path.join(out, url)), exist_ok=True)
        shutil.copyfile(src, os.path.join(out, url))
        size = os.path.getsize(src)
        manifest["lazy"][rel] = {"url": url, "size": size}
        lazy_sizes.append((rel, size))

    # Core and bulk packs. Stubs (empty files) for everything fetched later make
    # exists()/directory listings in the game's file system see the full tree.
    stubs = [rel for rel, _ in bulk] + [rel for rel, _ in lazy]
    cpp_text = cpp_manifest(bulk, lazy_sizes, deps).encode("utf-8")
    core_entries = [(rel, open(os.path.join(data_dir, rel), "rb").read()) for rel, _ in core]
    core_entries.append((CPP_MANIFEST_NAME, cpp_text))
    bulk_entries = [(rel, open(os.path.join(data_dir, rel), "rb").read()) for rel, _ in bulk]

    for name, entries, entry_stubs in (("core", core_entries, stubs), ("bulk", bulk_entries, ())):
        raw = build_pack(entries, entry_stubs)
        packed = gzip_bytes(raw)
        digest = short_hash(raw)
        url = "%s.%s.pack.gz" % (name, digest)
        write_file(os.path.join(out, url), packed)
        manifest[name] = {"url": url, "size": len(packed), "rawSize": len(raw), "files": len(entries)}

    # The game itself.
    wasm_path = os.path.join(args.build, "supertux2.wasm")
    js_path = os.path.join(args.build, "supertux2.js")
    with open(wasm_path, "rb") as handle:
        wasm = handle.read()
    packed = gzip_bytes(wasm)
    url = "supertux2.%s.wasm.gz" % short_hash(wasm)
    write_file(os.path.join(out, url), packed)
    manifest["wasm"] = {"url": url, "size": len(packed), "rawSize": len(wasm)}
    with open(js_path, "rb") as handle:
        js = handle.read()
    url = "supertux2.%s.js" % short_hash(js)
    write_file(os.path.join(out, url), js)
    manifest["js"] = {"url": url, "size": len(js)}

    # The page and its loader module (the module's name carries its hash too, so
    # a cached page can never meet a different module).
    with open(args.module, "rb") as handle:
        module = handle.read()
    module_name = "supertux-assets.%s.js" % short_hash(module)
    write_file(os.path.join(out, module_name), module)
    with open(args.shell, "r", encoding="utf-8") as handle:
        html = handle.read()
    if "./supertux-assets.js" not in html:
        raise SystemExit("shell does not import ./supertux-assets.js")
    html = html.replace("./supertux-assets.js", "./" + module_name)
    manifest["build"] = short_hash(json.dumps(manifest, sort_keys=True).encode("utf-8"), 12)
    if BOOTSTRAP_MARKER in html:
        html = html.replace(BOOTSTRAP_MARKER, bootstrap_html(manifest, module_name))
    else:
        print("warning: %s has no %s marker; the page will wait for assets.json before downloading"
              % (args.shell, BOOTSTRAP_MARKER), file=sys.stderr)
    write_file(os.path.join(out, "supertux2.html"), html.encode("utf-8"))

    write_file(os.path.join(out, "assets.json"), json.dumps(manifest, indent=1, sort_keys=True).encode("utf-8"))

    # Loading-page artwork, logo and the game's menu font the page links.
    if args.website:
        for sub, names in (("shots", ["night-chill.webp", "crystal-mine.webp", "journey-begins.webp", "ancient-ruin.webp"]),
                           ("brand", ["supertux-logo.png"]),
                           ("fonts", ["SuperTux-Medium.ttf"])):
            os.makedirs(os.path.join(out, sub), exist_ok=True)
            for name in names:
                shutil.copyfile(os.path.join(args.website, sub, name), os.path.join(out, sub, name))
    if reencode_dir:
        shutil.rmtree(reencode_dir)
    report(out, manifest, core, bulk, lazy)


def core_list_from_strace(strace_path, data_dir):
    """Data-relative files a native run opened, from `strace -f -e trace=openat` output."""
    prefix = os.path.abspath(data_dir).rstrip("/") + "/"
    seen = set()
    pattern = re.compile(r'openat\([^"]*"([^"]+)".*= (\d+)\s*$')
    with open(strace_path, "r", errors="replace") as handle:
        for line in handle:
            match = pattern.search(line)
            if match and int(match.group(2)) >= 0 and match.group(1).startswith(prefix):
                rel = match.group(1)[len(prefix):]
                if os.path.isfile(os.path.join(data_dir, rel)):
                    seen.add(rel)
    return sorted(seen)


def core_list(args):
    for rel in core_list_from_strace(args.strace, args.data):
        print(rel)


GENERATED_PATTERNS = [
    r"supertux2\.[0-9a-f]{10}\.js", r"supertux2\.[0-9a-f]{10}\.wasm\.gz",
    r"core\.[0-9a-f]{10}\.pack\.gz", r"bulk\.[0-9a-f]{10}\.pack\.gz",
    r"supertux-assets\.[0-9a-f]{10}\.js", r"lazy/.*",
    # Layout of releases before the web assets were split (docs/web-assets.md).
    r"supertux2\.data(\.part[a-z]{2}|\.parts)?", r"supertux2\.(js|wasm|map)",
]


def files_to_prune(listing, manifest, html):
    """Which generated files of an older release can be deleted from a published
    directory. `listing` is relative paths; only names that this tool generates
    (GENERATED_PATTERNS) are ever candidates, everything else is left alone."""
    keep = set(manifest_urls(manifest))
    keep.update(["assets.json", "supertux2.html"])
    keep.update(re.findall(r"supertux-assets\.[0-9a-f]{10}\.js", html))
    return sorted(path for path in listing
                  if path not in keep and any(re.fullmatch(pattern, path) for pattern in GENERATED_PATTERNS))


def manifest_urls(manifest):
    urls = set()
    for key in ("wasm", "js", "core", "bulk"):
        if key in manifest:
            urls.add(manifest[key]["url"])
    urls.update(entry["url"] for entry in manifest.get("lazy", {}).values())
    return urls


def prune(args):
    with open(os.path.join(args.dir, "assets.json"), "r", encoding="utf-8") as handle:
        manifest = json.load(handle)
    with open(os.path.join(args.dir, "supertux2.html"), "r", encoding="utf-8") as handle:
        html = handle.read()
    listing = []
    for dirpath, _, names in os.walk(args.dir):
        for name in names:
            listing.append(os.path.relpath(os.path.join(dirpath, name), args.dir).replace(os.sep, "/"))
    doomed = files_to_prune(listing, manifest, html)
    for path in doomed:
        if not args.dry_run:
            os.remove(os.path.join(args.dir, path))
    print("%s %d stale files from %s" % ("would remove" if args.dry_run else "removed", len(doomed), args.dir))


def human(n):
    return "%.2f MiB" % (n / 1048576.0)


def report(out, manifest, core, bulk, lazy):
    total = 0
    for dirpath, _, names in os.walk(out):
        for name in names:
            total += os.path.getsize(os.path.join(dirpath, name))
    print("web assets written to", out)
    print("  core : %5d files, %s raw, %s gzip" % (len(core), human(manifest["core"]["rawSize"] - 0), human(manifest["core"]["size"])))
    print("  bulk : %5d files, %s raw, %s gzip" % (len(bulk), human(manifest["bulk"]["rawSize"]), human(manifest["bulk"]["size"])))
    print("  lazy : %5d files, %s" % (len(lazy), human(sum(v["size"] for v in manifest["lazy"].values()))))
    print("  wasm : %s raw, %s gzip; js %s" % (human(manifest["wasm"]["rawSize"]), human(manifest["wasm"]["size"]), human(manifest["js"]["size"])))
    print("  before first frame (wasm + js + core, compressed): %s" %
          human(manifest["wasm"]["size"] + manifest["js"]["size"] + manifest["core"]["size"]))
    print("  total deployed: %s" % human(total))


def stats(args):
    patterns = read_core_patterns(args.core_list)
    tiers = {"core": [0, 0], "bulk": [0, 0], "lazy": [0, 0]}
    for rel, size in scan_data(args.data):
        tier = classify(rel, size, patterns)
        tiers[tier][0] += 1
        tiers[tier][1] += size
    for name, (count, size) in tiers.items():
        print("%-5s %5d files %s" % (name, count, human(size)))


def main(argv=None):
    here = os.path.dirname(os.path.abspath(__file__))
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    pkg = sub.add_parser("package", help="write the deployable web directory")
    pkg.add_argument("--build", required=True, help="Emscripten build directory (supertux2.js, supertux2.wasm)")
    pkg.add_argument("--data", required=True, help="the game's data directory")
    pkg.add_argument("--shell", required=True, help="web/supertux-shell.html")
    pkg.add_argument("--module", required=True, help="web/supertux-assets.js")
    pkg.add_argument("--out", required=True, help="output directory (replaced)")
    pkg.add_argument("--website", help="website/public, for the loading-page artwork")
    pkg.add_argument("--core-list", default=os.path.join(here, "web-core-files.txt"))
    pkg.add_argument("--music-bitrate", type=int, default=0,
                     help="re-encode music/*.ogg with libvorbis at this bitrate (kbit/s); needs ffmpeg. Default: keep the originals")
    pkg.set_defaults(func=package)
    st = sub.add_parser("stats", help="show how the data directory splits into tiers")
    st.add_argument("--data", required=True)
    st.add_argument("--core-list", default=os.path.join(here, "web-core-files.txt"))
    st.set_defaults(func=stats)
    pr = sub.add_parser("prune", help="delete files of older releases from a published web directory")
    pr.add_argument("--dir", required=True)
    pr.add_argument("--dry-run", action="store_true")
    pr.set_defaults(func=prune)
    cl = sub.add_parser("core-list", help="print the data files a native run opened (strace -f -e trace=openat output)")
    cl.add_argument("--strace", required=True)
    cl.add_argument("--data", required=True)
    cl.set_defaults(func=core_list)
    args = parser.parse_args(argv)
    args.func(args)


if __name__ == "__main__":
    main()
