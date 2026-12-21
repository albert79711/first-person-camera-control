#!/usr/bin/env python3
"""Package release assets for First Person Camera Control.

Builds a clean release zip from the built .asi and documentation, copies the raw
.asi alongside it, verifies the PE exports/imports, and writes SHA256SUMS.txt.
"""

from __future__ import annotations

import argparse
import hashlib
import re
import shutil
import sys
import tempfile
import zipfile
from pathlib import Path
from typing import List, NoReturn, Optional, Sequence

SCRIPTS_DIR = Path(__file__).resolve().parent
ROOT = SCRIPTS_DIR.parent
sys.path.insert(0, str(SCRIPTS_DIR))
from build import verify_windows_plugin  # noqa: E402

PLUGIN_STEM = "first-person-camera-control"


def fail(message: str) -> NoReturn:
    print(f"error: {message}", file=sys.stderr)
    raise SystemExit(1)


def repo_version() -> str:
    text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(
        r"project\(\s*first_person_camera_control\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)",
        text,
    )
    if not match:
        fail("could not read the project version from CMakeLists.txt")
    return match.group(1)


def plugin_version() -> Optional[str]:
    text = (ROOT / "src" / "plugin.cpp").read_text(encoding="utf-8")
    match = re.search(r'kPluginVersion\s*=\s*"([^"]+)"', text)
    return match.group(1) if match else None


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def add_tree_to_zip(zip_file: zipfile.ZipFile, source: Path, arc_root: str) -> None:
    entries = sorted(p for p in source.rglob("*") if p.is_file())
    for path in entries:
        arcname = f"{arc_root}/{path.relative_to(source).as_posix()}"
        zip_file.write(path, arcname)


def parse_args(argv: Optional[Sequence[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--artifact",
        default=str(ROOT / "build" / "modules" / f"{PLUGIN_STEM}.asi"),
        help="path to the built Windows .asi plugin",
    )
    parser.add_argument(
        "--tag",
        default=None,
        help="release tag (for example 0.8.0); defaults to the project version",
    )
    parser.add_argument(
        "--out-dir",
        default=str(ROOT / "dist"),
        help="output directory for release assets (default: dist)",
    )
    parser.add_argument(
        "--allow-version-mismatch",
        action="store_true",
        help="allow packaging a tag that does not match the project version",
    )
    return parser.parse_args(argv)


def main(argv: Optional[Sequence[str]] = None) -> int:
    args = parse_args(argv)
    artifact = Path(args.artifact)
    if not artifact.is_absolute():
        artifact = (Path.cwd() / artifact).resolve()
    if not artifact.is_file():
        fail(f"plugin artifact was not found: {artifact}")
    if artifact.suffix.lower() != ".asi":
        fail(f"expected a Windows .asi artifact, got: {artifact}")

    version = repo_version()
    embedded = plugin_version()
    if embedded is not None and embedded != version:
        fail(f"src/plugin.cpp version {embedded} does not match CMake version {version}")

    tag = args.tag if args.tag is not None else version
    normalized_tag = tag[1:] if tag.startswith("v") else tag
    if not re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+(?:[-.+][0-9A-Za-z.-]+)?", normalized_tag):
        fail(f"invalid release tag/version: {tag!r}")
    if normalized_tag != version and not args.allow_version_mismatch:
        fail(
            f"release tag {tag!r} does not match project version {version!r} "
            "(pass --allow-version-mismatch to override)"
        )

    verify_windows_plugin(artifact)

    out_dir = Path(args.out_dir)
    if not out_dir.is_absolute():
        out_dir = (Path.cwd() / out_dir).resolve()
    out_dir.mkdir(parents=True, exist_ok=True)

    zip_name = f"{PLUGIN_STEM}-{version}-windows-x64.zip"
    raw_asi = out_dir / f"{PLUGIN_STEM}.asi"
    zip_path = out_dir / zip_name
    sums_path = out_dir / "SHA256SUMS.txt"

    package_docs = [
        "README.md",
        "LICENSE",
        "screenshot.png",
        "docs/development.md",
        "docs/exploration.md",
        "RELEASE_NOTES.md",
    ]

    with tempfile.TemporaryDirectory(prefix="fpcc-package-") as temp_dir:
        staging = Path(temp_dir) / PLUGIN_STEM
        staging.mkdir(parents=True, exist_ok=True)
        shutil.copy2(artifact, staging / f"{PLUGIN_STEM}.asi")
        for relative in package_docs:
            source = ROOT / relative
            if not source.is_file():
                if relative == "screenshot.png":
                    continue
                fail(f"required package file is missing: {source}")
            destination = staging / relative
            destination.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, destination)

        if zip_path.exists():
            zip_path.unlink()
        with zipfile.ZipFile(
            zip_path, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9
        ) as archive:
            add_tree_to_zip(archive, staging, PLUGIN_STEM)

    shutil.copy2(artifact, raw_asi)
    assets = [raw_asi, zip_path]
    sums_lines: List[str] = []
    for asset in sorted(assets, key=lambda p: p.name):
        sums_lines.append(f"{sha256_file(asset)}  {asset.name}\n")
    sums_path.write_text("".join(sums_lines), encoding="utf-8")

    print(f"packaged version: {version}")
    for asset in [*assets, sums_path]:
        print(f"asset: {asset}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except Exception as exc:  # keep CLI failures concise and non-zero
        if isinstance(exc, SystemExit):
            raise
        fail(str(exc))
