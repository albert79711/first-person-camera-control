#!/usr/bin/env python3
"""Configure, build, test and verify First Person Camera Control.

Cross-platform helper used by CI and local builds. Requires Python 3.8+, CMake
3.24+ and the VISE SDK headers (vise.h + vise.hpp).
"""

from __future__ import annotations

import argparse
import os
import pathlib
import shutil
import struct
import subprocess
import sys
from typing import List, NoReturn, Optional, Sequence, Set, Tuple


ROOT = pathlib.Path(__file__).resolve().parent.parent
PLUGIN_STEM = "first-person-camera-control"
REQUIRED_EXPORTS = ("vise_plugin_init", "vise_plugin_shutdown")
ALLOWED_IMPORT_DLLS = {"kernel32.dll"}


def fail(message: str) -> NoReturn:
    print(f"error: {message}", file=sys.stderr)
    raise SystemExit(1)


def run(command: Sequence[str], *, cwd: pathlib.Path = ROOT) -> None:
    printable = " ".join(str(part) for part in command)
    print(f"+ {printable}", flush=True)
    subprocess.run(command, cwd=str(cwd), check=True)


def is_multi_config(generator: str) -> bool:
    lowered = generator.lower()
    return (
        "visual studio" in lowered
        or lowered == "xcode"
        or "multi-config" in lowered
        or lowered == "ninja multi-config"
    )


def resolve_build_dir(value: str) -> pathlib.Path:
    path = pathlib.Path(value)
    return path if path.is_absolute() else (ROOT / path)


def resolve_sdk(value: Optional[str]) -> pathlib.Path:
    if value:
        path = pathlib.Path(value)
        if not path.is_absolute():
            path = (pathlib.Path.cwd() / path).resolve()
        return path
    sibling = ROOT.parent / "VISE" / "sdk" / "include"
    if sibling.is_dir():
        return sibling
    nested = ROOT / "VISE" / "sdk" / "include"
    if nested.is_dir():
        return nested
    return sibling


def validate_sdk(include_dir: pathlib.Path) -> None:
    if not (include_dir / "vise.hpp").is_file() or not (include_dir / "vise.h").is_file():
        fail(
            f"VISE SDK headers were not found under {include_dir}. "
            "Pass --vise-sdk /path/to/VISE/sdk/include."
        )


def rva_to_offset(sections: Sequence[Tuple[int, int, int]], rva: int) -> Optional[int]:
    for virtual_address, virtual_size, raw_pointer in sections:
        if virtual_address <= rva < virtual_address + max(virtual_size, 1):
            return raw_pointer + (rva - virtual_address)
    return None


def read_cstring(data: bytes, offset: int) -> str:
    end = data.find(b"\0", offset)
    if end < 0:
        end = len(data)
    return data[offset:end].decode("utf-8", errors="replace")


def verify_windows_plugin(path: pathlib.Path) -> None:
    data = path.read_bytes()
    if len(data) < 0x40 or data[:2] != b"MZ":
        fail(f"{path} is not a PE file")
    pe_offset = struct.unpack_from("<I", data, 0x3C)[0]
    if pe_offset + 24 > len(data) or data[pe_offset : pe_offset + 4] != b"PE\0\0":
        fail(f"{path} has no PE header")
    machine = struct.unpack_from("<H", data, pe_offset + 4)[0]
    if machine != 0x8664:
        fail(f"{path} is not x86-64 (machine 0x{machine:04x})")
    section_count = struct.unpack_from("<H", data, pe_offset + 6)[0]
    optional_size = struct.unpack_from("<H", data, pe_offset + 20)[0]
    optional = pe_offset + 24
    if optional + optional_size > len(data):
        fail(f"{path} has a truncated optional header")
    magic = struct.unpack_from("<H", data, optional)[0]
    if magic != 0x20B:
        fail(f"{path} is not a PE32+ image (magic 0x{magic:04x})")
    section_table = optional + optional_size
    sections: List[Tuple[int, int, int]] = []
    for i in range(section_count):
        at = section_table + i * 40
        if at + 40 > len(data):
            fail(f"{path} has a truncated section table")
        virtual_size = struct.unpack_from("<I", data, at + 8)[0]
        virtual_address = struct.unpack_from("<I", data, at + 12)[0]
        raw_size = struct.unpack_from("<I", data, at + 16)[0]
        raw_pointer = struct.unpack_from("<I", data, at + 20)[0]
        sections.append((virtual_address, max(virtual_size, raw_size), raw_pointer))

    data_dirs = optional + 112
    export_rva, _export_size = struct.unpack_from("<II", data, data_dirs + 0)
    import_rva, _import_size = struct.unpack_from("<II", data, data_dirs + 8)

    exports: Set[str] = set()
    if export_rva == 0:
        fail(f"{path} has no export table")
    export_offset = rva_to_offset(sections, export_rva)
    if export_offset is None or export_offset + 40 > len(data):
        fail(f"{path} has an unreadable export directory")
    name_count = struct.unpack_from("<I", data, export_offset + 24)[0]
    names_rva = struct.unpack_from("<I", data, export_offset + 32)[0]
    names_offset = rva_to_offset(sections, names_rva)
    if names_offset is None:
        fail(f"{path} has an unreadable export-name table")
    for i in range(min(name_count, 4096)):
        name_rva = struct.unpack_from("<I", data, names_offset + i * 4)[0]
        name_offset = rva_to_offset(sections, name_rva)
        if name_offset is not None:
            exports.add(read_cstring(data, name_offset))

    missing = [name for name in REQUIRED_EXPORTS if name not in exports]
    if missing:
        fail(f"{path} is missing required export(s): {', '.join(missing)}")

    imports: Set[str] = set()
    if import_rva != 0:
        import_offset = rva_to_offset(sections, import_rva)
        if import_offset is None:
            fail(f"{path} has an unreadable import directory")
        for i in range(4096):
            entry = import_offset + i * 20
            if entry + 20 > len(data):
                break
            original_first_thunk, timestamp, forwarder, name_rva, first_thunk = struct.unpack_from(
                "<IIIII", data, entry
            )
            if original_first_thunk == 0 and timestamp == 0 and forwarder == 0 and name_rva == 0 and first_thunk == 0:
                break
            name_offset = rva_to_offset(sections, name_rva)
            if name_offset is not None:
                imports.add(read_cstring(data, name_offset).lower())

    unexpected = sorted(dll for dll in imports if dll not in ALLOWED_IMPORT_DLLS)
    if unexpected:
        fail(f"{path} imports unexpected DLL(s): {', '.join(unexpected)}")
    print(
        f"verified {path.name}: exports {', '.join(sorted(exports))}; "
        f"imports {', '.join(sorted(imports)) or 'none'}"
    )


def parse_args(argv: Optional[Sequence[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--build-dir", default="build", help="build directory (default: build)")
    parser.add_argument("--config", default="Release", help="build configuration (default: Release)")
    parser.add_argument(
        "--vise-sdk",
        default=None,
        help="path to VISE sdk/include (default: ../VISE/sdk/include)",
    )
    parser.add_argument("--generator", default=None, help="CMake generator")
    parser.add_argument("--arch", default="x64", help="architecture for Visual Studio generators")
    parser.add_argument("--toolchain", default=None, help="CMake toolchain file")
    parser.add_argument(
        "--cmake-arg",
        action="append",
        default=[],
        metavar="KEY=VALUE",
        help="extra CMake -D argument; may be repeated",
    )
    parser.add_argument("--no-tests", action="store_true", help="build the plugin without tests")
    parser.add_argument("--no-verify", action="store_true", help="skip PE export/import checks")
    parser.add_argument("--clean", action="store_true", help="delete the build directory first")
    parser.add_argument("--jobs", type=int, default=None, help="parallel build jobs")
    return parser.parse_args(argv)


def main(argv: Optional[Sequence[str]] = None) -> int:
    args = parse_args(argv)
    root = ROOT
    build_dir = resolve_build_dir(args.build_dir)
    sdk = resolve_sdk(args.vise_sdk)
    validate_sdk(sdk)

    if shutil.which("cmake") is None:
        fail("cmake was not found on PATH")

    generator = args.generator
    if generator is None:
        if os.name == "nt":
            if shutil.which("ninja") and shutil.which("cl"):
                generator = "Ninja"
            else:
                generator = "Visual Studio 17 2022"
        elif shutil.which("ninja"):
            generator = "Ninja"
        else:
            generator = "Unix Makefiles"

    if args.clean and build_dir.exists():
        shutil.rmtree(build_dir)

    multi_config = is_multi_config(generator)
    configure: List[str] = [
        "cmake",
        "-S",
        str(root),
        "-B",
        str(build_dir),
        "-G",
        generator,
    ]
    if "visual studio" in generator.lower() and args.arch:
        configure.extend(["-A", args.arch])
    if not multi_config:
        configure.append(f"-DCMAKE_BUILD_TYPE={args.config}")
    configure.append(f"-DVISE_SDK_INCLUDE_DIR={sdk}")
    configure.append(
        f"-DFIRST_PERSON_CAMERA_CONTROL_BUILD_TESTS={'OFF' if args.no_tests else 'ON'}"
    )
    if args.toolchain:
        toolchain = pathlib.Path(args.toolchain)
        if not toolchain.is_absolute():
            toolchain = (pathlib.Path.cwd() / toolchain).resolve()
        configure.append(f"-DCMAKE_TOOLCHAIN_FILE={toolchain}")
    for extra in args.cmake_arg:
        configure.append(f"-D{extra}")

    run(configure)

    build: List[str] = ["cmake", "--build", str(build_dir)]
    if multi_config:
        build.extend(["--config", args.config])
    if args.jobs is not None:
        build.extend(["--parallel", str(args.jobs)])
    else:
        build.append("--parallel")
    run(build)

    if not args.no_tests:
        if shutil.which("ctest") is None:
            fail("ctest was not found on PATH")
        test: List[str] = ["ctest", "--test-dir", str(build_dir), "--output-on-failure"]
        if multi_config:
            test.extend(["-C", args.config])
        run(test)

    candidates = [
        build_dir / "modules" / f"{PLUGIN_STEM}.asi",
        build_dir / "modules" / f"{PLUGIN_STEM}.so",
    ]
    artifact = next((candidate for candidate in candidates if candidate.is_file()), None)
    if artifact is None:
        fail(f"expected plugin artifact was not produced under {build_dir / 'modules'}")

    if artifact.suffix.lower() == ".asi" and not args.no_verify:
        verify_windows_plugin(artifact)

    print(f"plugin: {artifact}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except subprocess.CalledProcessError as exc:
        print(f"error: command failed with exit code {exc.returncode}", file=sys.stderr)
        raise SystemExit(exc.returncode)
