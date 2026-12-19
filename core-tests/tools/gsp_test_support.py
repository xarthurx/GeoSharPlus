"""Shared helpers for the tests of core/tools/gsp.py.

The test modules in this directory import this module. The tests make
temporary repositories and packages. They do not read the files of the core,
apart from the tool.
"""

from __future__ import annotations

import hashlib
import importlib.util
import os
import subprocess
import sys
import tempfile
import types
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
TOOL = REPO / "core" / "tools" / "gsp.py"
V1_OUTPUT = REPO / "bin" / "net8.0"
GSP_NAMES = ["gsp_abi_version", "gsp_call", "gsp_free"]


def load_tool() -> types.ModuleType:
    """Import gsp.py as a module. Do not write a __pycache__ directory in core/."""
    spec = importlib.util.spec_from_file_location("gsp_tool", TOOL)
    assert spec is not None
    assert spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    previous = sys.dont_write_bytecode
    sys.dont_write_bytecode = True
    try:
        spec.loader.exec_module(module)
    finally:
        sys.dont_write_bytecode = previous
    return module


gsp = load_tool()


def run_tool(
    *arguments: object,
    cwd: Path | None = None,
    tool: Path = TOOL,
    env: dict[str, str] | None = None,
    encoding: str | None = None,
) -> subprocess.CompletedProcess[str]:
    """Run the tool in a new process. Return the exit code and the output.

    The process does not get GSP_RECORD_DIR from the environment of the test run,
    because the command check does not start with it. `env` adds variables.
    `encoding` decodes the output. The default is the encoding of the locale. Give
    "utf-8" for a command that writes UTF-8 bytes, for example interface --stdout.
    """
    command = [sys.executable, str(tool), *(str(argument) for argument in arguments)]
    environment = {
        name: value for name, value in os.environ.items() if name != "GSP_RECORD_DIR"
    }
    environment.update(env or {})
    return subprocess.run(
        command,
        capture_output=True,
        text=True,
        encoding=encoding,
        cwd=cwd,
        check=False,
        env=environment,
    )


def write_files(folder: Path, files: dict[str, bytes]) -> None:
    """Write files. A key is a path relative to the folder."""
    for relative, content in files.items():
        path = folder / relative
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(content)


def make_core(root: Path, version: str, extra: dict[str, bytes] | None = None) -> Path:
    """Make root/core with a small set of files. Return the core directory."""
    files = {
        "VERSION": f"{version}\n".encode(),
        "SPEC.md": b"# Spec\n\nText.\n",
        "cpp/include/gsp/gsp.h": b"#pragma once\nint gsp_abi_version(void);\n",
        "cs/Bundle.cs": b"namespace Gsp { }\n",
        "tools/gsp.py": b"print('tool')\n",
    }
    files.update(extra or {})
    write_files(root / "core", files)
    return root / "core"


def snapshot(root: Path) -> dict[str, bytes | None]:
    """Return the content of each file below root. A directory has the value None."""
    return {
        path.relative_to(root).as_posix(): path.read_bytes() if path.is_file() else None
        for path in sorted(root.rglob("*"))
    }


def sha256(data: bytes) -> str:
    """Return the SHA-256 of the data as hexadecimal text."""
    return hashlib.sha256(data).hexdigest()


class TempDirTest(unittest.TestCase):
    """A test with a temporary directory in self.tmp."""

    def setUp(self) -> None:
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.tmp = Path(scratch.name).resolve()

    def assert_no_traceback(self, result: subprocess.CompletedProcess[str]) -> None:
        self.assertNotIn("Traceback", result.stderr)
        self.assertNotIn("Traceback", result.stdout)
