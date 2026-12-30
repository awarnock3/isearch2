#!/usr/bin/env python3
"""Regression tests for the top-level Makefile."""

import pathlib
import shutil
import subprocess
import tempfile
import unittest


ROOT = pathlib.Path(__file__).resolve().parent.parent


class MakefileTests(unittest.TestCase):
    def test_cleanup_preserves_config_template(self):
        for target in ("realclean", "distclean"):
            with self.subTest(target=target), tempfile.TemporaryDirectory() as tmp:
                root = pathlib.Path(tmp)
                shutil.copy(ROOT / "Makefile", root)
                shutil.copy(ROOT / "config.mk.in", root)
                template = (root / "config.mk.in").read_bytes()
                (root / "tests").mkdir()
                for directory in ("src", "doctype", "Isearch-cgi"):
                    child = root / directory
                    child.mkdir()
                    (child / "Makefile").write_text(
                        ".PHONY: clean realclean distclean\n"
                        "clean realclean distclean:\n\t@:\n"
                    )
                for name in ("config.mk", "config.log", "config.status", "config.cache"):
                    (root / name).write_text("# generated\n")

                subprocess.run(
                    ["make", target], cwd=root, check=True, capture_output=True, text=True
                )

                self.assertTrue((root / "config.mk.in").exists())
                self.assertEqual((root / "config.mk.in").read_bytes(), template)
                for name in ("config.mk", "config.log", "config.status", "config.cache"):
                    self.assertFalse((root / name).exists(), name)

    def test_help_lists_public_targets(self):
        result = subprocess.run(
            ["make", "help"], cwd=ROOT, capture_output=True, text=True
        )
        self.assertEqual(result.returncode, 0, result.stderr)
        for target in (
            "all", "isearch", "isearch-cgi", "isearch-tui", "clean",
            "realclean", "distclean", "binclean", "build", "install",
            "dist", "srcdist", "bindist", "tests", "tests-asan",
            "smoke-test", "mcp-test", "docs", "help",
        ):
            with self.subTest(target=target):
                self.assertRegex(result.stdout, rf"(?m)^\s+{target}\s")


if __name__ == "__main__":
    unittest.main()
