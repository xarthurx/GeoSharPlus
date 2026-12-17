"""Tests for the command check-package of core/tools/gsp.py.

Run all tool tests from the repository root:

    python3 -m unittest discover -s core-tests/tools -v

The tests use three sources of binary files:

- PE files that the test builds byte by byte (make_pe).
- macOS libraries that clang builds when the test runs. If clang is not
  installed, these tests are skipped.
- Files of this machine: the GeoSharPlus v1 output in bin/net8.0, and a native
  Windows DLL of the .NET SDK. If a file is not there, its test is skipped.
"""

from __future__ import annotations

import random
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
import zipfile
from pathlib import Path
from typing import ClassVar
from unittest import mock

from gsp_test_support import (
    GSP_NAMES,
    V1_OUTPUT,
    TempDirTest,
    gsp,
    run_tool,
    write_files,
)

DOTNET_SDK = Path("/usr/local/share/dotnet/sdk")
REAL_DLLS = sorted(DOTNET_SDK.glob("*/TestHostNetFramework/x64/msdia140.dll"))
AMD64, X86, ARM64 = 0x8664, 0x14C, 0xAA64


def make_pe(
    exports: list[str],
    machine: int = AMD64,
    managed: bool = False,
    pe32: bool = False,
) -> bytes:
    """Build a small PE DLL image. One section holds the export table."""
    section_address, raw_offset, alignment = 0x1000, 0x200, 0x200
    names = sorted(exports)
    count = len(names)
    functions_at = 40
    pointers_at = functions_at + 4 * count
    ordinals_at = pointers_at + 4 * count
    strings_at = ordinals_at + 2 * count
    strings = b"test.dll\0"
    name_addresses = []
    for name in names:
        name_addresses.append(section_address + strings_at + len(strings))
        strings += name.encode("ascii") + b"\0"
    export_size = strings_at + len(strings)
    # The functions are after the export table. If not, they are forwarders.
    function_address = section_address + export_size
    table = (0, 0, 0, 0, section_address + strings_at, 1, count, count)
    table += (section_address + functions_at, section_address + pointers_at)
    body = struct.pack("<IIHHIIIIIII", *table, section_address + ordinals_at)
    body += struct.pack(f"<{count}I", *[function_address] * count)
    body += struct.pack(f"<{count}I", *name_addresses)
    body += struct.pack(f"<{count}H", *range(count))
    body += strings + b"\xc3" * 16
    raw_size = -(-len(body) // alignment) * alignment
    body = body.ljust(raw_size, b"\0")
    directories = [(0, 0)] * 16
    if exports:
        directories[0] = (section_address, export_size)
    if managed:
        directories[14] = (section_address + 8, 72)
    versions = (6, 0, 0, 0, 6, 0)
    sizes = (0, section_address + 0x1000, raw_offset, 0)
    reserve = (0x100000, 0x1000, 0x100000, 0x1000)
    if pe32:
        optional = struct.pack(
            "<HBB6I", 0x10B, 14, 0, 0, raw_size, 0, 0, 0x1000, 0x1000
        )
        optional += struct.pack("<3I", 0x10000000, 0x1000, alignment)
        optional += struct.pack("<6H4IHH4I", *versions, *sizes, 3, 0x0140, *reserve)
    else:
        optional = struct.pack("<HBB5I", 0x20B, 14, 0, 0, raw_size, 0, 0, 0x1000)
        optional += struct.pack("<QII", 0x180000000, 0x1000, alignment)
        optional += struct.pack("<6H4IHH4Q", *versions, *sizes, 3, 0x0160, *reserve)
    optional += struct.pack("<II", 0, 16)
    optional += b"".join(struct.pack("<II", *entry) for entry in directories)
    flags = 0x2102 if pe32 else 0x2022
    coff = struct.pack("<HHIIIHH", machine, 1, 0, 0, 0, len(optional), flags)
    section = (b".rdata", len(body), section_address, raw_size, raw_offset)
    section_header = struct.pack("<8sIIIIIIHHI", *section, 0, 0, 0, 0, 0x40000040)
    dos = b"MZ" + b"\0" * 58 + struct.pack("<I", 0x40)
    headers = dos + b"PE\0\0" + coff + optional + section_header
    return headers.ljust(raw_offset, b"\0") + body


def objdump_exports(path: Path) -> set[str] | None:
    """Return the export names that objdump prints, or None if objdump cannot help."""
    if shutil.which("objdump") is None:
        return None
    command = ["objdump", "-p", str(path)]
    done = subprocess.run(command, capture_output=True, text=True, check=False)
    if done.returncode != 0 or "Export Table:" not in done.stdout:
        return None
    table = done.stdout.split("Export Table:", 1)[1]
    return set(re.findall(r"(?m)^\s*\d+\s+0x[0-9a-fA-F]+\s+(\S+)\s*$", table))


def parse_quietly(parse, data: bytes) -> None:
    """Call a parser. ParseError is permitted. Each other exception fails the test."""
    try:
        parse(data)
    except gsp.ParseError:
        pass


class PackageTest(TempDirTest):
    """A test that checks a package directory in self.package."""

    def setUp(self) -> None:
        super().setUp()
        self.package = self.tmp / "package"
        self.package.mkdir()

    def check(self, *options: object, code: int, path: Path | None = None) -> str:
        result = run_tool("check-package", path or self.package, *options)
        self.assertEqual(result.returncode, code, result.stdout + result.stderr)
        self.assert_no_traceback(result)
        self.assertEqual(result.stderr, "")
        lines = result.stdout.splitlines()
        self.assertRegex(lines[-1], r"^(OK|FAILED): \d+ errors?, \d+ warnings? in ")
        for line in lines[:-1]:
            self.assertRegex(line, r"^(ERROR|WARN): ")
        self.assertEqual(lines[-1].startswith("FAILED"), code == 1)
        return result.stdout

    def zipped(self, name: str = "package.yak") -> Path:
        """Return an archive that has the files of the package directory."""
        archive_path = self.tmp / name
        with zipfile.ZipFile(archive_path, "w", zipfile.ZIP_DEFLATED) as archive:
            for path in sorted(self.package.rglob("*")):
                if path.is_file():
                    archive.write(path, path.relative_to(self.package).as_posix())
        return archive_path


class CheckPackageTests(PackageTest):
    """check-package with files that the test builds byte by byte."""

    def test_package_without_binaries_is_ok(self) -> None:
        write_files(self.package, {"manifest.yml": b"name: demo\n"})
        out = self.check(code=0)
        self.assertEqual(out, "OK: 0 errors, 0 warnings in 1 file\n")

    def test_host_owned_assembly_with_any_bytes_is_an_error(self) -> None:
        write_files(self.package, {"Ed.Eto.dll": b"these bytes are not a PE image"})
        out = self.check(code=1)
        self.assertIn("ERROR: Ed.Eto.dll: Rhino supplies this file at run time", out)
        self.assertNotIn("cannot parse", out)
        self.assertIn("FAILED: 1 error, 0 warnings in 1 file", out)

    def test_all_host_owned_names_are_found_without_case(self) -> None:
        names = [
            "RhinoCommon.dll",
            "Grasshopper.dll",
            "GH_IO.dll",
            "GH_Util.dll",
            "Eto.dll",
            "Ed.Eto.dll",
            "Eto.Wpf.dll",
            "Eto.macOS.dll",
            "Rhino.UI.dll",
            "RhinoWindows.dll",
            "Rhino.Runtime.Code.dll",
            "Microsoft.macOS.dll",
        ]
        files = {f"upper/{name.upper()}": b"" for name in names}
        files.update({f"lower/{name.lower()}": b"" for name in names})
        files.update({f"exact/{name}": b"" for name in names})
        write_files(self.package, files)
        out = self.check(code=1)
        for name in names:
            for path in (
                f"upper/{name.upper()}",
                f"lower/{name.lower()}",
                f"exact/{name}",
            ):
                self.assertIn(f"ERROR: {path}: Rhino supplies this file", out)
        self.assertNotIn("cannot parse", out)

    def test_v1_leftover_names_are_errors(self) -> None:
        managed = make_pe([], machine=X86, managed=True, pe32=True)
        files = {
            "GeoSharPlusNET.dll": managed,
            "google.flatbuffers.DLL": managed,
            "GeoSharPlusCPP.dll": make_pe(["serializeMesh"]),
        }
        write_files(self.package, files)
        out = self.check(code=1)
        for name in files:
            self.assertIn(f"ERROR: {name}: GeoSharPlus v1 file", out)
        self.assertIn("collides when two plugins load in one Rhino process", out)
        self.assertIn("plugin-specific name", out)
        self.assertIn("ERROR: GeoSharPlusCPP.dll: missing exports: gsp_abi", out)
        self.assertIn("ERROR: GeoSharPlusCPP.dll: 1 unexpected export: serialize", out)
        self.assertIn("FAILED: 5 errors, 0 warnings in 3 files", out)

    def test_native_dll_with_the_three_exports_passes(self) -> None:
        managed = make_pe([], machine=X86, managed=True, pe32=True)
        files = {"Foo.dll": make_pe(GSP_NAMES), "FooPlugin.gha": managed}
        write_files(self.package, files)
        out = self.check("--require", "win", "--native", "Foo", code=0)
        self.assertEqual(out, "OK: 0 errors, 0 warnings in 2 files\n")

    def test_managed_assembly_is_not_checked_as_a_native_library(self) -> None:
        files = {
            "AnyCpu.dll": make_pe([], machine=X86, managed=True, pe32=True),
            "Plugin.gha": make_pe(["odd_export"], machine=ARM64, managed=True),
        }
        write_files(self.package, files)
        self.assertEqual(self.check(code=0), "OK: 0 errors, 0 warnings in 2 files\n")
        out = self.check("--require", "win", code=1)
        self.assertIn("ERROR: no GeoSharPlus native library for win", out)

    def test_extra_and_missing_exports_are_errors(self) -> None:
        many = [f"extra_{index:02d}" for index in range(12)]
        files = {
            "a/Extra.dll": make_pe([*GSP_NAMES, "gsp_extra", "other"]),
            "b/Missing.dll": make_pe(["gsp_call"]),
            "c/Many.dll": make_pe(GSP_NAMES + many),
        }
        write_files(self.package, files)
        out = self.check(code=1)
        self.assertIn("ERROR: a/Extra.dll: 2 unexpected exports: gsp_extra, other", out)
        missing = "ERROR: b/Missing.dll: missing exports: gsp_abi_version, gsp_free"
        self.assertIn(missing, out)
        line = next(line for line in out.splitlines() if "c/Many.dll" in line)
        self.assertIn("12 unexpected exports (the first 10 of 12)", line)
        self.assertIn("extra_09", line)
        self.assertNotIn("extra_10", line)
        self.assertIn("FAILED: 3 errors", out)

    def test_native_dll_for_another_machine_is_an_error(self) -> None:
        files = {
            "arm/Foo.dll": make_pe(GSP_NAMES, machine=ARM64),
            "x86/Bar.dll": make_pe(GSP_NAMES, machine=X86, pe32=True),
        }
        write_files(self.package, files)
        out = self.check("--require", "win", code=1)
        self.assertIn("ERROR: arm/Foo.dll: machine is ARM64. AMD64 is necessary.", out)
        self.assertIn("ERROR: x86/Bar.dll: machine is x86. AMD64 is necessary.", out)
        self.assertIn("ERROR: no GeoSharPlus native library for win", out)

    def test_native_dll_without_gsp_exports_is_a_warning(self) -> None:
        files = {"Other.dll": make_pe(["do_work"]), "NoExports.dll": make_pe([])}
        write_files(self.package, files)
        out = self.check(code=0)
        for name in files:
            line = (
                f"WARN: {name} is not a GeoSharPlus native library (no gsp_call export)"
            )
            self.assertIn(line, out)
        self.assertIn("OK: 0 errors, 2 warnings in 2 files", out)

    def test_native_option_checks_the_dll_name(self) -> None:
        write_files(self.package, {"Bar.dll": make_pe(GSP_NAMES)})
        self.check("--native", "Bar", code=0)
        out = self.check("--native", "Foo", code=1)
        self.assertIn("ERROR: Bar.dll: the GeoSharPlus native library must have", out)
        self.assertIn("the name Foo.dll", out)
        self.assertIn("the name bar.dll", self.check("--native", "bar", code=1))

    def test_require_reports_each_missing_platform(self) -> None:
        write_files(self.package, {"readme.txt": b"no library"})
        out = self.check("--require", "win,mac", code=1)
        self.assertIn("ERROR: no GeoSharPlus native library for win", out)
        self.assertIn("ERROR: no GeoSharPlus native library for mac", out)
        self.assertIn("FAILED: 2 errors", out)
        result = run_tool("check-package", self.package, "--require", "linux")
        self.assertEqual(result.returncode, 2)

    def test_same_binary_name_two_times_is_an_error(self) -> None:
        dll = make_pe(GSP_NAMES)
        files = {
            "net48/Foo.dll": dll,
            "net8.0/foo.DLL": dll,
            "a/readme.txt": b"1",
            "b/readme.txt": b"2",
            "a/Plugin.gha": make_pe([], managed=True),
            "b/Plugin.gha": make_pe([], managed=True),
        }
        write_files(self.package, files)
        out = self.check(code=1)
        prefix = "ERROR: 2 files have the same name: "
        self.assertIn(prefix + "net48/Foo.dll, net8.0/foo.DLL", out)
        self.assertIn(prefix + "a/Plugin.gha, b/Plugin.gha", out)
        self.assertNotIn("readme.txt", out)
        self.assertIn("FAILED: 2 errors", out)

    def test_corrupt_binaries_give_a_parse_error_and_no_traceback(self) -> None:
        good = make_pe(GSP_NAMES)
        files = {
            "empty.dll": b"",
            "text.gha": b"this is not an assembly",
            "cut.dll": good[:300],
            "cut-exports.dll": good[: 0x200 + 20],
            "garbage.dylib": bytes(range(256)) * 4,
            "empty.dylib": b"",
            "cut-fat.dylib": struct.pack(">II", 0xCAFEBABE, 3),
        }
        write_files(self.package, files)
        out = self.check(code=1)
        for name in files:
            self.assertRegex(
                out, rf"(?m)^ERROR: {re.escape(name)}: cannot parse \(.+\)$"
            )
        self.assertIn("FAILED: 7 errors, 0 warnings in 7 files", out)

    def test_yak_archive_gives_the_same_findings_as_the_directory(self) -> None:
        files = {
            "manifest.yml": b"name: demo\n",
            "Ed.Eto.dll": b"any bytes",
            "win/Foo.dll": make_pe([*GSP_NAMES, "extra"]),
            "win/Other.dll": make_pe(["do_work"]),
            "win/Plugin.gha": make_pe([], managed=True),
            "win/cut.dll": make_pe(GSP_NAMES)[:100],
            "mac/libFoo.dylib": b"not a Mach-O file",
        }
        write_files(self.package, files)
        options = ("--require", "win,mac", "--native", "Foo")
        from_directory = self.check(*options, code=1)
        self.assertIn("FAILED: 5 errors, 1 warning in 7 files", from_directory)
        for name in ("package.yak", "package.zip"):
            archive = self.zipped(name)
            self.assertEqual(self.check(*options, code=1, path=archive), from_directory)

    def test_path_that_is_not_a_package_exits_with_2(self) -> None:
        text_file = self.tmp / "notes.txt"
        text_file.write_text("not an archive")
        for path in (text_file, self.tmp / "no-such-package"):
            result = run_tool("check-package", path)
            self.assertEqual(result.returncode, 2, path)
            self.assertEqual(result.stdout, "")
            self.assert_no_traceback(result)

    def test_bad_min_macos_value_exits_with_2(self) -> None:
        for value in ("twelve", "12.4.1.0", ""):
            result = run_tool("check-package", self.package, "--min-macos", value)
            self.assertEqual(result.returncode, 2, value)


class BinaryParserTests(unittest.TestCase):
    """The PE and Mach-O helpers must raise ParseError only."""

    def test_hand_built_pe_is_parsed(self) -> None:
        machine, managed, exports = gsp.read_pe(make_pe([*GSP_NAMES, "zeta", "alpha"]))
        self.assertEqual(machine, AMD64)
        self.assertFalse(managed)
        self.assertEqual(exports, {*GSP_NAMES, "zeta", "alpha"})
        machine, managed, exports = gsp.read_pe(make_pe(["one"], X86, pe32=True))
        self.assertEqual((machine, managed, exports), (X86, False, {"one"}))
        machine, managed, exports = gsp.read_pe(make_pe(["one"], managed=True))
        self.assertEqual((machine, managed, exports), (AMD64, True, set()))
        self.assertEqual(gsp.read_pe(make_pe([]))[2], set())

    def test_objdump_reads_the_same_exports_from_the_hand_built_pe(self) -> None:
        names = [*GSP_NAMES, "another_export"]
        for pe32 in (False, True):
            with tempfile.TemporaryDirectory() as scratch:
                path = Path(scratch) / "built.dll"
                path.write_bytes(make_pe(names, X86 if pe32 else AMD64, pe32=pe32))
                reference = objdump_exports(path)
            if reference is None:
                self.skipTest("objdump cannot print a PE export table here")
            self.assertEqual(reference, set(names))

    def test_truncated_pe_raises_parse_error_only(self) -> None:
        for image in (make_pe([*GSP_NAMES, "extra"]), make_pe(GSP_NAMES, pe32=True)):
            for length in range(len(image)):
                parse_quietly(gsp.read_pe, image[:length])
            for length in range(0x200 + 40):
                with self.assertRaises(gsp.ParseError):
                    gsp.read_pe(image[:length])

    def test_damaged_pe_raises_parse_error_only(self) -> None:
        image = make_pe([*GSP_NAMES, "extra"])
        generator = random.Random(20261217)
        for _ in range(4000):
            data = bytearray(image)
            for _ in range(generator.randint(1, 4)):
                data[generator.randrange(len(data))] = generator.randrange(256)
            parse_quietly(gsp.read_pe, bytes(data))
        for value in (0, 0xFF):
            for start in range(0, len(image), 4):
                data = bytearray(image)
                data[start : start + 4] = bytes([value]) * 4
                parse_quietly(gsp.read_pe, bytes(data))

    def test_garbage_raises_parse_error(self) -> None:
        generator = random.Random(7)

        def noise(length: int) -> bytes:
            return bytes(generator.randrange(256) for _ in range(length))

        samples = [b"", b"M", b"MZ", b"MZ" + b"\0" * 70, bytes(range(256))]
        samples += [noise(300) for _ in range(200)]
        samples += [b"MZ" + noise(400) for _ in range(200)]
        for data in samples:
            with self.assertRaises(gsp.ParseError):
                gsp.read_pe(data)
        magics = (b"\xcf\xfa\xed\xfe", b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf")
        for magic in magics:
            for _ in range(300):
                data = magic + noise(generator.randint(0, 600))
                parse_quietly(gsp.read_macho, data)
        for data in (b"", b"abc", b"\xfe\xed\xfa\xcf" + b"\0" * 64, bytes(4096)):
            with self.assertRaises(gsp.ParseError):
                gsp.read_macho(data)

    def test_export_trie_helper(self) -> None:
        # The trie has the symbols _a and _b. A node is: size of the export
        # data, the export data, the child count, then (edge text, child offset).
        root = b"\x00\x01_\x00\x05"
        branch = b"\x00\x02a\x00\x0db\x00\x11"
        leaf_a = b"\x02\x00\x10\x00"
        leaf_b = b"\x02\x00\x20\x00"
        trie = root + branch + leaf_a + leaf_b
        self.assertEqual(gsp.trie_exports(trie), {"a", "b"})
        self.assertEqual(gsp.trie_exports(b""), set())
        for length in range(1, len(trie)):
            with self.assertRaises(gsp.ParseError):
                gsp.trie_exports(trie[:length])
        loop = root + b"\x00\x01a\x00\x00"
        with self.assertRaisesRegex(gsp.ParseError, "loop"):
            gsp.trie_exports(loop)
        generator = random.Random(3)
        for _ in range(3000):
            damaged = bytearray(trie)
            for _ in range(generator.randint(1, 3)):
                damaged[generator.randrange(len(damaged))] = generator.randrange(256)
            parse_quietly(gsp.trie_exports, bytes(damaged))
        self.assertEqual(gsp.read_uleb(b"\xe5\x8e\x26", 0), (624485, 3))
        with self.assertRaises(gsp.ParseError):
            gsp.read_uleb(b"\x80" * 12 + b"\x01", 0)

    @unittest.skipUnless(REAL_DLLS, "no native Windows DLL on this machine")
    def test_real_native_dll_from_the_dotnet_sdk(self) -> None:
        path = REAL_DLLS[-1]
        data = path.read_bytes()
        machine, managed, exports = gsp.read_pe(data)
        self.assertEqual(machine, AMD64)
        self.assertFalse(managed)
        self.assertLessEqual({"DllCanUnloadNow", "DllGetClassObject"}, exports)
        reference = objdump_exports(path)
        if reference is not None:
            self.assertEqual(exports, reference)
        for length in range(0, len(data), 997):
            parse_quietly(gsp.read_pe, data[:length])

    @unittest.skipUnless(REAL_DLLS, "no native Windows DLL on this machine")
    def test_real_native_dll_in_a_package_is_a_third_party_library(self) -> None:
        with tempfile.TemporaryDirectory() as scratch:
            shutil.copyfile(REAL_DLLS[-1], Path(scratch) / "msdia140.dll")
            result = run_tool("check-package", scratch)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        warning = "WARN: msdia140.dll is not a GeoSharPlus native library"
        self.assertIn(warning, result.stdout)
        self.assertIn("OK: 0 errors, 1 warning in 1 file", result.stdout)


@unittest.skipUnless(
    V1_OUTPUT.is_dir(), "bin/net8.0 (a GeoSharPlus v1 build) is not there"
)
class V1OutputTests(unittest.TestCase):
    """check-package with the real build output of GeoSharPlus v1."""

    def test_v1_output_fails_with_the_expected_findings(self) -> None:
        result = run_tool("check-package", V1_OUTPUT)
        self.assertEqual(result.returncode, 1, result.stdout + result.stderr)
        self.assertEqual(result.stderr, "")
        out = result.stdout
        leftovers = (
            "GeoSharPlusNET.dll",
            "Google.FlatBuffers.dll",
            "libGeoSharPlusCPP.dylib",
        )
        for name in leftovers:
            self.assertIn(f"ERROR: {name}: GeoSharPlus v1 file", out)
        dylib = "ERROR: libGeoSharPlusCPP.dylib: "
        version = r"minimum macOS version is [\d.]+, higher than 12\.4"
        self.assertRegex(out, re.escape(dylib) + version)
        self.assertRegex(out, re.escape(dylib) + r"\d+ unexpected exports")
        self.assertIn(
            dylib + "missing exports: gsp_abi_version, gsp_call, gsp_free", out
        )
        self.assertTrue(out.splitlines()[-1].startswith("FAILED: "), out)

    def test_managed_files_of_v1_have_no_machine_or_export_findings(self) -> None:
        out = run_tool("check-package", V1_OUTPUT).stdout
        for line in out.splitlines()[:-1]:
            name = line.split(": ")[1]
            if name.lower().endswith((".dll", ".gha")):
                self.assertIn("GeoSharPlus v1 file", line)
        self.assertNotIn(".gha", out)
        self.assertNotIn("machine is", out)
        self.assertNotIn("cannot parse", out)
        for path in sorted(V1_OUTPUT.iterdir()):
            if path.suffix.lower() in (".dll", ".gha"):
                _, managed, exports = gsp.read_pe(path.read_bytes())
                self.assertTrue(managed, path.name)
                self.assertEqual(exports, set(), path.name)

    def test_v1_dylib_exports_agree_with_nm(self) -> None:
        dylib = V1_OUTPUT / "libGeoSharPlusCPP.dylib"
        if not dylib.is_file() or shutil.which("nm") is None:
            self.skipTest("the v1 dylib or nm is not there")
        architectures, minimum, exports = gsp.read_macho(dylib.read_bytes())
        self.assertEqual(architectures, ["arm64"])
        self.assertIsNotNone(minimum)
        command = ["nm", "-gU", str(dylib)]
        done = subprocess.run(command, capture_output=True, text=True, check=True)
        reference = {line.split()[-1][1:] for line in done.stdout.splitlines() if line}
        self.assertEqual(exports, reference)


C_API = """\
#include <stdint.h>
#define API __attribute__((visibility("default")))
API int32_t gsp_abi_version(void) { return 2; }
API int32_t gsp_call(const char* name, const uint8_t* in, uint64_t in_len,
                     uint8_t** out, uint64_t* out_len) {
  (void)name; (void)in; (void)in_len;
  *out = 0; *out_len = 0;
  return 2;
}
API void gsp_free(uint8_t* buffer) { (void)buffer; }
int hidden_helper(void) { return 1; }
static int local_helper(void) { return 2; }
int use_local(void) { return local_helper(); }
"""
C_EXTRA = C_API + "API int extra_door(void) { return 7; }\nAPI int extra_data = 1;\n"
C_OTHER = """\
#define API __attribute__((visibility("default")))
API int other_function(void) { return 3; }
"""
# name: (C source, minimum macOS version, architectures)
VARIANTS = {
    "good": (C_API, "12.4", ("arm64",)),
    "extra": (C_EXTRA, "12.4", ("arm64",)),
    "new": (C_API, "14.0", ("arm64",)),
    "other": (C_OTHER, "12.4", ("arm64",)),
    "fat": (C_API, "12.4", ("arm64", "x86_64")),
    "intel": (C_API, "12.4", ("x86_64",)),
    "intel_old": (C_API, "10.13", ("x86_64",)),
    "arm64e": (C_API, "12.4", ("arm64e",)),
}


def build_dylib(source: str, output: Path, minimum: str, architectures: tuple) -> bool:
    """Build a macOS shared library with clang. Return False if clang fails."""
    c_file = output.with_suffix(".c")
    c_file.write_text(source)
    command = ["clang", "-shared", "-fvisibility=hidden"]
    command.append(f"-mmacosx-version-min={minimum}")
    for architecture in architectures:
        command += ["-arch", architecture]
    command += ["-o", str(output), str(c_file)]
    done = subprocess.run(command, capture_output=True, check=False)
    return done.returncode == 0 and output.is_file()


@unittest.skipUnless(shutil.which("clang"), "clang is not installed")
class ClangPackageTests(PackageTest):
    """check-package with small native libraries that clang builds."""

    built: ClassVar[dict[str, Path]]

    @classmethod
    def setUpClass(cls) -> None:
        scratch = tempfile.TemporaryDirectory()
        cls.addClassCleanup(scratch.cleanup)
        cls.built = {}
        for name, (source, minimum, architectures) in VARIANTS.items():
            output = Path(scratch.name) / f"{name}.dylib"
            if build_dylib(source, output, minimum, architectures):
                cls.built[name] = output
        if "good" not in cls.built:
            raise unittest.SkipTest("clang cannot build an arm64 macOS library here")
        # 'strip' removes all symbols from LC_SYMTAB. The export trie stays.
        for name in ("good", "extra"):
            if shutil.which("strip") is None or name not in cls.built:
                continue
            output = Path(scratch.name) / f"{name}_stripped.dylib"
            shutil.copyfile(cls.built[name], output)
            command = ["strip", str(output)]
            if (
                subprocess.run(command, capture_output=True, check=False).returncode
                == 0
            ):
                cls.built[f"{name}_stripped"] = output

    def library(self, variant: str) -> bytes:
        """Return the bytes of a built library. Skip the test if clang did not build it."""
        if variant not in self.built:
            self.skipTest(f"clang cannot build the variant '{variant}' here")
        return self.built[variant].read_bytes()

    def add(self, variant: str, relative: str) -> None:
        """Put a built library into the package."""
        write_files(self.package, {relative: self.library(variant)})

    def test_library_with_the_three_exports_passes(self) -> None:
        self.add("good", "libFoo.dylib")
        out = self.check("--require", "mac", "--native", "Foo", code=0)
        self.assertEqual(out, "OK: 0 errors, 0 warnings in 1 file\n")
        architectures, minimum, exports = gsp.read_macho(self.library("good"))
        self.assertEqual(architectures, ["arm64"])
        self.assertEqual(minimum, (12, 4, 0))
        self.assertEqual(exports, set(GSP_NAMES))

    def test_extra_export_is_an_error(self) -> None:
        self.add("extra", "libFoo.dylib")
        out = self.check("--require", "mac", "--native", "Foo", code=1)
        expected = "ERROR: libFoo.dylib: 2 unexpected exports: extra_data, extra_door"
        self.assertIn(expected, out)
        self.assertIn("FAILED: 1 error, 0 warnings in 1 file", out)

    def test_minimum_macos_14_is_an_error(self) -> None:
        self.add("new", "libFoo.dylib")
        out = self.check("--require", "mac", "--native", "Foo", code=1)
        expected = (
            "ERROR: libFoo.dylib: minimum macOS version is 14.0, higher than 12.4"
        )
        self.assertIn(expected, out)
        self.assertIn("FAILED: 1 error", out)
        self.check("--min-macos", "14.0", code=0)
        self.check("--min-macos", "14", code=0)
        self.check("--min-macos", "15.1.2", code=0)
        out = self.check("--min-macos", "13.6.9", code=1)
        self.assertIn("is 14.0, higher than 13.6.9", out)

    def test_wrong_name_for_the_native_option_is_an_error(self) -> None:
        self.add("good", "libBar.dylib")
        self.check("--native", "Bar", code=0)
        out = self.check("--require", "mac", "--native", "Foo", code=1)
        self.assertIn(
            "ERROR: libBar.dylib: the GeoSharPlus native library must have", out
        )
        self.assertIn("the name libFoo.dylib", out)
        self.assertIn("FAILED: 1 error", out)

    def test_library_without_gsp_exports_is_a_warning_only(self) -> None:
        self.add("good", "libFoo.dylib")
        self.add("other", "libOther.dylib")
        out = self.check("--require", "mac", "--native", "Foo", code=0)
        warning = "WARN: libOther.dylib is not a GeoSharPlus native library"
        expected = (
            f"{warning} (no gsp_call export)\nOK: 0 errors, 1 warning in 2 files\n"
        )
        self.assertEqual(out, expected)

    def test_library_without_gsp_exports_does_not_satisfy_require(self) -> None:
        self.add("other", "libFoo.dylib")
        out = self.check("--require", "mac", "--native", "Foo", code=1)
        self.assertIn("WARN: libFoo.dylib is not a GeoSharPlus native library", out)
        self.assertIn("ERROR: no GeoSharPlus native library for mac", out)

    def test_require_win_is_not_satisfied_by_a_mac_library(self) -> None:
        self.add("good", "libFoo.dylib")
        out = self.check("--require", "win,mac", code=1)
        self.assertIn("ERROR: no GeoSharPlus native library for win", out)
        self.assertNotIn("for mac", out)
        write_files(self.package, {"Foo.dll": make_pe(GSP_NAMES)})
        self.check("--require", "win,mac", "--native", "Foo", code=0)

    def test_fat_library_with_x86_64_slice_is_a_warning(self) -> None:
        self.add("fat", "libFoo.dylib")
        out = self.check("--require", "mac", "--native", "Foo", code=0)
        self.assertIn("WARN: libFoo.dylib: has an x86_64 slice", out)
        self.assertIn("OK: 0 errors, 1 warning in 1 file", out)
        architectures, minimum, exports = gsp.read_macho(self.library("fat"))
        self.assertEqual(sorted(architectures), ["arm64", "x86_64"])
        self.assertEqual(minimum, (12, 4, 0))
        self.assertEqual(exports, set(GSP_NAMES))

    def test_library_without_arm64_slice_is_an_error(self) -> None:
        self.add("intel", "libFoo.dylib")
        out = self.check("--require", "mac", code=1)
        self.assertIn("ERROR: libFoo.dylib: no arm64 slice (found: x86_64)", out)
        self.assertIn("ERROR: no GeoSharPlus native library for mac", out)

    def test_arm64e_slice_has_the_cpu_type_arm64(self) -> None:
        # An arm64 process can load an arm64e library, thus it is not an error.
        architectures, minimum, exports = gsp.read_macho(self.library("arm64e"))
        self.assertEqual(architectures, ["arm64e"])
        self.assertEqual(minimum, (12, 4, 0))
        self.assertEqual(exports, set(GSP_NAMES))
        self.add("arm64e", "libFoo.dylib")
        out = self.check("--require", "mac", "--native", "Foo", code=0)
        self.assertEqual(out, "OK: 0 errors, 0 warnings in 1 file\n")

    def test_old_version_load_command_is_read(self) -> None:
        minimum, exports = gsp.macho_image(self.library("intel_old"))
        self.assertEqual(minimum, (10, 13, 0))
        self.assertEqual(exports, set(GSP_NAMES))

    def edit_build_version(self, command: int, *fields: int) -> bytes:
        """Return the good library with a changed LC_BUILD_VERSION load command."""
        data = bytearray(self.library("good"))
        offset = 32
        for _ in range(struct.unpack_from("<I", data, 16)[0]):
            current, size = struct.unpack_from("<II", data, offset)
            if current == 0x32:
                struct.pack_into("<I", data, offset, command)
                struct.pack_into(f"<{len(fields)}I", data, offset + 8, *fields)
            offset += size
        return bytes(data)

    def test_library_without_version_command_is_an_error(self) -> None:
        unknown_command, ios = 0x7F000001, 2
        files = {
            "a/libFoo.dylib": self.edit_build_version(unknown_command),
            "b/libBar.dylib": self.edit_build_version(0x32, ios),
        }
        write_files(self.package, files)
        out = self.check(code=1)
        for name in files:
            self.assertIn(f"ERROR: {name}: no minimum macOS version", out)
        self.assertIn("FAILED: 2 errors, 0 warnings in 2 files", out)

    def test_old_version_command_in_an_arm64_slice_is_read(self) -> None:
        version_min_macosx = 0x24
        old = self.edit_build_version(version_min_macosx, 11 << 16 | 3 << 8, 0)
        self.assertEqual(gsp.read_macho(old)[1], (11, 3, 0))
        new = self.edit_build_version(version_min_macosx, 13 << 16 | 1 << 8 | 2, 0)
        files = {"a/libFoo.dylib": old, "b/libBar.dylib": new}
        write_files(self.package, files)
        out = self.check(code=1)
        expected = "ERROR: b/libBar.dylib: minimum macOS version is 13.1.2, higher than"
        self.assertIn(expected, out)
        self.assertIn("FAILED: 1 error, 0 warnings in 2 files", out)

    def test_same_library_name_in_two_directories_is_an_error(self) -> None:
        self.add("good", "a/libFoo.dylib")
        self.add("good", "b/LIBFOO.dylib")
        out = self.check(code=1)
        expected = "ERROR: 2 files have the same name: a/libFoo.dylib, b/LIBFOO.dylib"
        self.assertIn(expected, out)

    def test_truncated_library_gives_a_parse_error(self) -> None:
        data = self.library("good")
        files = {"libFoo.dylib": data[:100], "libBar.dylib": data[:5000]}
        write_files(self.package, files)
        out = self.check(code=1)
        for name in files:
            self.assertRegex(
                out, rf"(?m)^ERROR: {re.escape(name)}: cannot parse \(.+\)$"
            )

    def test_stripped_library_is_read_through_the_export_trie(self) -> None:
        stripped = self.library("good_stripped")
        self.assertEqual(gsp.read_macho(stripped)[2], set(GSP_NAMES))
        with mock.patch.object(gsp, "trie_exports", return_value=set()):
            # Without the trie, the stripped library shows no export.
            self.assertEqual(gsp.read_macho(stripped)[2], set())
            self.assertEqual(gsp.read_macho(self.library("good"))[2], set(GSP_NAMES))
        self.add("good_stripped", "libFoo.dylib")
        out = self.check("--require", "mac", "--native", "Foo", code=0)
        self.assertEqual(out, "OK: 0 errors, 0 warnings in 1 file\n")
        self.add("extra_stripped", "libFoo.dylib")
        out = self.check("--require", "mac", "--native", "Foo", code=1)
        expected = "ERROR: libFoo.dylib: 2 unexpected exports: extra_data, extra_door"
        self.assertIn(expected, out)

    def test_truncated_and_damaged_libraries_raise_parse_error_only(self) -> None:
        generator = random.Random(42)
        for variant in ("good", "fat", "extra_stripped"):
            data = self.library(variant)
            for length in [*range(2048), *range(2048, len(data), 61)]:
                parse_quietly(gsp.read_macho, data[:length])
            for _ in range(1500):
                damaged = bytearray(data)
                for _ in range(generator.randint(1, 4)):
                    limit = generator.choice((64, 2048, len(damaged)))
                    damaged[generator.randrange(limit)] = generator.randrange(256)
                parse_quietly(gsp.read_macho, bytes(damaged))

    def test_yak_archive_gives_the_same_findings_as_the_directory(self) -> None:
        self.add("extra", "mac/libFoo.dylib")
        self.add("new", "mac/libNew.dylib")
        self.add("other", "mac/libOther.dylib")
        files = {"manifest.yml": b"name: demo\n", "win/Ed.Eto.dll": b"any bytes"}
        write_files(self.package, files)
        options = ("--require", "win,mac", "--native", "Foo")
        from_directory = self.check(*options, code=1)
        self.assertIn("ERROR: mac/libFoo.dylib: 2 unexpected exports", from_directory)
        self.assertIn("ERROR: mac/libNew.dylib: minimum macOS version", from_directory)
        self.assertIn("WARN: mac/libOther.dylib is not a GeoSharPlus", from_directory)
        self.assertIn("ERROR: win/Ed.Eto.dll: Rhino supplies", from_directory)
        from_archive = self.check(*options, code=1, path=self.zipped())
        self.assertEqual(from_archive, from_directory)


if __name__ == "__main__":
    unittest.main()
