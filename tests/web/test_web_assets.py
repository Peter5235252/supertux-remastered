"""Tests for tools/web-assets.py (tier classification, pack format, manifests)."""

import importlib.util
import json
import os
import shutil
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.join(HERE, "..", "..", "tools", "web-assets.py")
spec = importlib.util.spec_from_file_location("web_assets", TOOL)
web_assets = importlib.util.module_from_spec(spec)
spec.loader.exec_module(web_assets)

CORE = ["images/engine/menu/frame.png", "scripts/*", "shader/*"]
KIB = 1024


class ClassifyTest(unittest.TestCase):
    def test_core_list_wins_over_size(self):
        self.assertEqual(web_assets.classify("images/engine/menu/frame.png", 705 * KIB, CORE), "core")
        self.assertEqual(web_assets.classify("scripts/default.nut", 100, CORE), "core")
        self.assertEqual(web_assets.classify("shader/a/b.spv", 100, CORE), "core")  # '*' crosses '/'

    def test_music_tracks_are_lazy_but_descriptors_are_core(self):
        self.assertEqual(web_assets.classify("music/antarctic/a.ogg", 10, CORE), "lazy")
        self.assertEqual(web_assets.classify("speech/x.ogg", 10, CORE), "lazy")
        self.assertEqual(web_assets.classify("music/antarctic/a.music", 100, CORE), "core")

    def test_translations_are_lazy(self):
        self.assertEqual(web_assets.classify("locale/de.po", 90 * KIB, CORE), "lazy")
        self.assertEqual(web_assets.classify("locale/README", 100, CORE), "bulk")

    def test_size_threshold(self):
        limit = web_assets.LAZY_THRESHOLD
        self.assertEqual(web_assets.classify("images/background/x.png", limit - 1, CORE), "bulk")
        self.assertEqual(web_assets.classify("images/background/x.png", limit, CORE), "lazy")
        self.assertEqual(web_assets.classify("fonts/big.otf", 16 * 1024 * KIB, CORE), "lazy")

    def test_small_sound_effects_stay_in_bulk(self):
        self.assertEqual(web_assets.classify("sounds/jump.ogg", 20 * KIB, CORE), "bulk")


class PathTest(unittest.TestCase):
    def test_normalize(self):
        n = web_assets.normalize_path
        self.assertEqual(n("/music//a/./b/../c.ogg"), "music/a/c.ogg")
        self.assertEqual(n("../x"), "x")
        self.assertEqual(n("a\\b"), "a/b")
        self.assertEqual(n(""), "")

    def test_music_dependency(self):
        text = '(supertux-music\n  (title "T")\n  (file "chipdisko.ogg")\n  (loop-at 1.0))'
        self.assertEqual(web_assets.music_dependencies(text), "chipdisko.ogg")
        self.assertIsNone(web_assets.music_dependencies("(supertux-music)"))

    def test_core_patterns_ignore_comments(self):
        with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as handle:
            handle.write("# comment\nscripts/*  # trailing\n\n  images/a.png\n")
        try:
            self.assertEqual(web_assets.read_core_patterns(handle.name), ["scripts/*", "images/a.png"])
        finally:
            os.unlink(handle.name)


class PackTest(unittest.TestCase):
    def test_round_trip(self):
        entries = [("a/b.txt", b"hello"), ("c.bin", bytes(range(256))), ("empty", b"")]
        blob = web_assets.build_pack(entries, stubs=["later/big.ogg"])
        files, stubs = web_assets.read_pack(blob)
        self.assertEqual(files, dict(entries))
        self.assertEqual(stubs, ["later/big.ogg"])

    def test_pack_starts_with_magic_and_rejects_garbage(self):
        blob = web_assets.build_pack([("x", b"1")])
        self.assertTrue(blob.startswith(b"STPACK1\n"))
        with self.assertRaises(ValueError):
            web_assets.read_pack(b"nope" + blob)

    def test_gzip_is_reproducible(self):
        data = b"abc" * 1000
        self.assertEqual(web_assets.gzip_bytes(data), web_assets.gzip_bytes(data))

    def test_names_change_with_content(self):
        self.assertNotEqual(web_assets.short_hash(b"a"), web_assets.short_hash(b"b"))
        self.assertEqual(len(web_assets.short_hash(b"a")), 10)


class CppManifestTest(unittest.TestCase):
    def test_format(self):
        text = web_assets.cpp_manifest(
            bulk=[("b/z.png", 5), ("a/y.png", 7)],
            lazy=[("music/m.ogg", 900)],
            deps={"music/m.music": "music/m.ogg"})
        self.assertEqual(text.splitlines(), [
            "supertux-assets-manifest 1",
            "bulk\ta/y.png\t7",
            "bulk\tb/z.png\t5",
            "lazy\tmusic/m.ogg\t900",
            "dep\tmusic/m.music\tmusic/m.ogg",
        ])


class PruneTest(unittest.TestCase):
    def test_only_generated_files_of_older_releases_are_removed(self):
        manifest = {"wasm": {"url": "supertux2.aaaaaaaaaa.wasm.gz"}, "js": {"url": "supertux2.bbbbbbbbbb.js"},
                    "core": {"url": "core.cccccccccc.pack.gz"}, "bulk": {"url": "bulk.dddddddddd.pack.gz"},
                    "lazy": {"music/a.ogg": {"url": "lazy/music/a.1111111111.ogg"}}}
        html = "import './supertux-assets.eeeeeeeeee.js'"
        listing = [
            "assets.json", "supertux2.html", "supertux-assets.eeeeeeeeee.js", "supertux-assets.ffffffffff.js",
            "supertux2.aaaaaaaaaa.wasm.gz", "supertux2.9999999999.wasm.gz", "supertux2.bbbbbbbbbb.js",
            "core.cccccccccc.pack.gz", "core.0000000000.pack.gz", "bulk.dddddddddd.pack.gz",
            "lazy/music/a.1111111111.ogg", "lazy/music/a.2222222222.ogg", "lazy/locale/de.3333333333.po",
            "supertux2.data.partaa", "supertux2.data.parts", "supertux2.wasm", "supertux2.js",
            "index.html", "assets/site.css", "shots/x.webp", "supertux2.ico"]
        self.assertEqual(web_assets.files_to_prune(listing, manifest, html), sorted([
            "supertux-assets.ffffffffff.js", "supertux2.9999999999.wasm.gz", "core.0000000000.pack.gz",
            "lazy/music/a.2222222222.ogg", "lazy/locale/de.3333333333.po",
            "supertux2.data.partaa", "supertux2.data.parts", "supertux2.wasm", "supertux2.js"]))


class StraceTest(unittest.TestCase):
    def test_core_list_from_strace(self):
        with tempfile.TemporaryDirectory() as root:
            data = os.path.join(root, "data")
            os.makedirs(os.path.join(data, "images"))
            for name in ("images/a.png", "images/b.png"):
                open(os.path.join(data, name), "wb").close()
            trace = os.path.join(root, "trace.out")
            with open(trace, "w") as handle:
                handle.write('1 openat(AT_FDCWD, "%s/images/a.png", O_RDONLY) = 5\n' % data)
                handle.write('1 openat(AT_FDCWD, "%s/images/missing.png", O_RDONLY) = -1 ENOENT (No such file)\n' % data)
                handle.write('1 openat(AT_FDCWD, "%s/images", O_RDONLY|O_DIRECTORY) = 6\n' % data)
                handle.write('1 openat(AT_FDCWD, "/etc/passwd", O_RDONLY) = 7\n')
            self.assertEqual(web_assets.core_list_from_strace(trace, data), ["images/a.png"])


class BootstrapTest(unittest.TestCase):
    def test_marker_is_replaced_with_manifest_and_hints(self):
        manifest = {"version": 1, "js": {"url": "supertux2.aaaaaaaaaa.js"},
                    "core": {"url": "core.bbbbbbbbbb.pack.gz"}}
        block = web_assets.bootstrap_html(manifest, "supertux-assets.cccccccccc.js")
        self.assertIn('<script id="supertux-manifest" type="application/json">', block)
        self.assertIn('"core": {"url": "core.bbbbbbbbbb.pack.gz"}', block)
        self.assertIn('rel="modulepreload" href="./supertux-assets.cccccccccc.js"', block)
        self.assertIn('rel="preload" as="script" href="./supertux2.aaaaaaaaaa.js"', block)
        self.assertNotIn("</script></script>", block)


class PackageTest(unittest.TestCase):
    def package(self, shell_text):
        root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, root, True)
        data = os.path.join(root, "data")
        for rel, content in {
            "scripts/default.nut": b"// core",
            "images/small.png": b"x" * 100,
            "images/background/huge.png": b"y" * (web_assets.LAZY_THRESHOLD + 1),
            "music/m.music": b'(supertux-music (file "m.ogg"))',
            "music/m.ogg": b"OggS" + b"z" * 500,
        }.items():
            path = os.path.join(data, rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "wb") as handle:
                handle.write(content)
        build = os.path.join(root, "build")
        os.makedirs(build)
        open(os.path.join(build, "supertux2.wasm"), "wb").write(b"\0asm" + b"\1" * 64)
        open(os.path.join(build, "supertux2.js"), "wb").write(b"// glue")
        core_list = os.path.join(root, "core.txt")
        open(core_list, "w").write("scripts/*\n")
        shell = os.path.join(root, "shell.html")
        open(shell, "w").write(shell_text)
        module = os.path.join(root, "supertux-assets.js")
        open(module, "w").write("export {}")
        out = os.path.join(root, "out")
        web_assets.main(["package", "--build", build, "--data", data, "--shell", shell,
                         "--module", module, "--out", out, "--core-list", core_list])
        return out

    def test_package_layout(self):
        out = self.package("<script type=module>import './supertux-assets.js'</script>")

        manifest = json.load(open(os.path.join(out, "assets.json")))
        self.assertEqual(sorted(manifest["lazy"]), ["images/background/huge.png", "music/m.ogg"])
        for entry in manifest["lazy"].values():
            self.assertTrue(os.path.isfile(os.path.join(out, entry["url"])), entry)
        # The hash is part of every name, so a changed file can never be served stale.
        self.assertRegex(manifest["lazy"]["music/m.ogg"]["url"], r"^lazy/music/m\.[0-9a-f]{10}\.ogg$")
        self.assertRegex(manifest["core"]["url"], r"^core\.[0-9a-f]{10}\.pack\.gz$")

        import gzip
        core_files, core_stubs = web_assets.read_pack(gzip.decompress(open(os.path.join(out, manifest["core"]["url"]), "rb").read()))
        self.assertIn("scripts/default.nut", core_files)
        self.assertIn("music/m.music", core_files)  # descriptors are always core
        self.assertNotIn("images/small.png", core_files)
        self.assertEqual(sorted(core_stubs), ["images/background/huge.png", "images/small.png", "music/m.ogg"])
        cpp = core_files["web-assets.txt"].decode()
        self.assertIn("bulk\timages/small.png\t100", cpp)
        self.assertIn("lazy\tmusic/m.ogg\t504", cpp)
        self.assertIn("dep\tmusic/m.music\tmusic/m.ogg", cpp)

        bulk_files, _ = web_assets.read_pack(gzip.decompress(open(os.path.join(out, manifest["bulk"]["url"]), "rb").read()))
        self.assertEqual(sorted(bulk_files), ["images/small.png"])

        html = open(os.path.join(out, "supertux2.html")).read()
        self.assertRegex(html, r"\./supertux-assets\.[0-9a-f]{10}\.js")

    def test_package_inlines_the_manifest(self):
        out = self.package("<head>\n<!--SUPERTUX-BOOTSTRAP-->\n</head>\n"
                           "<script type=module>import './supertux-assets.js'</script>")
        html = open(os.path.join(out, "supertux2.html")).read()
        manifest = json.load(open(os.path.join(out, "assets.json")))
        self.assertIn('<script id="supertux-manifest" type="application/json">', html)
        self.assertIn('"url": "%s"' % manifest["core"]["url"], html)
        self.assertIn('rel="preload" as="script" href="./%s"' % manifest["js"]["url"], html)
        self.assertNotIn(web_assets.BOOTSTRAP_MARKER, html)


if __name__ == "__main__":
    unittest.main()
