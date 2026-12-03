"""Local scanner configuration and compile database regression tests."""
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "scripts/tools"))
import make_sonar as sonar


class ConfigurationTest(unittest.TestCase):
    def test_env_precedence_and_quotes(self):
        with tempfile.TemporaryDirectory() as folder, patch.dict(os.environ, {"SONAR_PROJECT_KEY": "environment"}, clear=True):
            root = Path(folder)
            self.assertEqual(sonar.configuration(root), {"SONAR_PROJECT_KEY": "environment"})
            (root / ".env").write_text(
                "# ignored=value\nmalformed\nSONAR_PROJECT_KEY=file\n"
                " SONAR_PROJECT_NAME = 'WebSocket tests' \nIGNORED=1\n"
            )
            (root / ".env.secret").write_text('SONAR_TOKEN="fixture=only"\nSONAR_PROJECT_NAME=wrong\n')
            self.assertEqual(sonar.configuration(root), {
                "SONAR_PROJECT_KEY": "environment", "SONAR_PROJECT_NAME": "WebSocket tests",
                "SONAR_TOKEN": "fixture=only",
            })
            (root / ".env").write_text("SONAR_TOKEN=fixture\n")
            with self.assertRaisesRegex(sonar.SonarError, "env.secret"):
                sonar.configuration(root)

    def test_scanner_settings(self):
        settings = {"SONAR_HOST_URL": "http://localhost:9000/", "SONAR_TOKEN": "fixture"}
        self.assertEqual(sonar.scanner_context(settings),
                         ("http://localhost:9000", "sm-ext-websocket", "sm-ext-websocket", "true", "300"))
        for key, value in [("SONAR_HOST_URL", "http://remote.example"),
                           ("SONAR_HOST_URL", "https://example.org/?query=1"),
                           ("SONAR_TOKEN", ""), ("SONAR_QUALITY_GATE_TIMEOUT", "0"),
                           ("SONAR_QUALITY_GATE_WAIT", "yes"), ("SONAR_PROJECT_KEY", " ")]:
            with self.subTest(key=key, value=value), self.assertRaises(sonar.SonarError):
                sonar.scanner_context({**settings, key: value})


class CompileDatabaseTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        directory = self.root / "extension"
        directory.mkdir()
        self.source = directory / "client.cpp"
        self.source.touch()
        self.entry = {"directory": str(directory), "file": self.source.name}

    def load(self, data):
        (self.root / "commands.json").write_text(json.dumps(data))
        return sonar.compilation_database(self.root, "commands.json")

    def test_uses_extension_x86_commands(self):
        command = "g++ -m32 -I 'include dir' -c client.cpp"
        entries = self.load([{**self.entry, "command": command},
                             {**self.entry, "arguments": ["g++", "-m64"]},
                             {**self.entry, "file": "../external.cpp"}])
        self.assertEqual(entries, [{**self.entry, "file": str(self.source),
                                   "arguments": ["g++", "-m32", "-I", "include dir", "-c", "client.cpp"]}])

    def test_rejects_incomplete_or_invalid_commands(self):
        with self.assertRaises(sonar.SonarError):
            sonar.compilation_database(self.root, "missing.json")
        for data in ({}, [], [{**self.entry, "directory": "."}],
                     [{**self.entry, "arguments": ["g++"]}],
                     [{**self.entry, "arguments": ["g++", "-m32"]},
                      {**self.entry, "file": "stale.cpp", "arguments": ["g++", "-m32"]}]):
            with self.subTest(data=data), self.assertRaises(sonar.SonarError):
                self.load(data)


class CompilerContextTest(unittest.TestCase):
    def test_effective_macros_include_order_and_shared_probe(self):
        with tempfile.TemporaryDirectory() as folder:
            cwd = Path(folder)
            def entry(filename, *options):
                return {"directory": folder, "file": str(cwd / filename),
                        "arguments": ["g++", "-m32", "-I", "include one", "-iquotetwo",
                                      "-idirafter", "three", "-isystemfour", *options,
                                      "-MD", "-MF", filename + ".d", "-c", filename, "-o", filename + ".o"]}
            entries = [entry("one.cpp", "-DFEATURE=1", "-Ulinux"),
                       entry("two.cpp", "-DFEATURE=1", "-Ulinux"), entry("three.cpp", "-DFEATURE=2")]
            with patch.object(sonar, "probe_compiler", wraps=sonar.probe_compiler) as probe:
                normalized, headers = sonar.compiler_identity(entries, os.environ)
            self.assertEqual(probe.call_count, 2)
            self.assertEqual(headers["defines"]["__SIZEOF_POINTER__"], "4")
            self.assertNotIn("FEATURE", headers["defines"])
            self.assertEqual(headers["includes"][:4], [str(cwd / d) for d in ("include one", "two", "three", "four")])
            self.assertTrue(any(a.startswith("-D__GNUC__=") for a in normalized[0]["arguments"]))
            self.assertNotIn("-Dlinux=1", normalized[0]["arguments"])
            self.assertEqual(list(cwd.iterdir()), [])

    def test_rejects_failed_and_unidentified_compilers(self):
        with tempfile.TemporaryDirectory() as folder:
            for command in (["false"], ["true"], ["echo", "#define __GNUC__ 12"]):
                with self.subTest(command=command), self.assertRaises(sonar.SonarError):
                    sonar.probe_compiler(command, folder, os.environ)
        with self.assertRaises(sonar.SonarError):
            sonar.compiler_identity([], os.environ)
