#!/usr/bin/env python3
"""Build and validate the two public Dusklight addon packages."""

from __future__ import annotations

import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile


PACKAGE_NAMES = ("ra-core", "tp-gz2e01-ra")


def run(command: list[str]) -> None:
    print("$ " + " ".join(command), flush=True)
    subprocess.run(command, check=True)


def expected_library(platform: str) -> str:
    extension = "dll" if platform.startswith("windows-") else "so"
    return f"lib/{platform}/mod.{extension}"


def validate_package(path: Path, platform: str) -> None:
    expected = expected_library(platform)
    with zipfile.ZipFile(path) as archive:
        names = set(archive.namelist())
        if "mod.json" not in names or expected not in names:
            raise RuntimeError(
                f"{path} does not contain mod.json and the expected native library {expected}"
            )
        for name in names:
            if name.startswith("/") or ".." in Path(name).parts:
                raise RuntimeError(f"unsafe archive path in {path}: {name}")
        try:
            metadata = json.loads(archive.read("mod.json"))
        except (OSError, ValueError) as exc:
            raise RuntimeError(f"invalid mod.json in {path}") from exc
        if not isinstance(metadata, dict) or not isinstance(metadata.get("id"), str):
            raise RuntimeError(f"mod.json in {path} has no string id")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dusk-dir", type=Path, required=True)
    parser.add_argument("--rcheevos-dir", type=Path, required=True)
    parser.add_argument("--build-dir", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    parser.add_argument("--platform", required=True)
    parser.add_argument("--version", required=True)
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    parser.add_argument("--cmake-arg", action="append", default=[])
    args = parser.parse_args()

    root = Path(__file__).resolve().parents[1]
    for dependency in (args.dusk_dir, args.rcheevos_dir):
        if not dependency.is_dir():
            raise SystemExit(f"dependency directory does not exist: {dependency}")

    configure = [
        "cmake",
        "-S",
        str(root / "src" / "ra-integration"),
        "-B",
        str(args.build_dir),
        "-G",
        "Ninja",
        f"-DDUSK_DIR={args.dusk_dir}",
        f"-DRCHEEVOS_ROOT={args.rcheevos_dir}",
        "-DBUILD_TESTING=OFF",
        "-DCMAKE_BUILD_TYPE=Release",
        *args.cmake_arg,
    ]
    run(configure)
    run(
        [
            "cmake",
            "--build",
            str(args.build_dir),
            "--target",
            "ra-core_package",
            "tp-gz2e01-ra_package",
            "--parallel",
            str(max(1, args.jobs)),
        ]
    )

    source_dir = args.build_dir / "mods"
    args.output_dir.mkdir(parents=True, exist_ok=True)
    for package_name in PACKAGE_NAMES:
        source = source_dir / f"{package_name}.dusk"
        if not source.is_file():
            raise RuntimeError(f"CMake did not produce {source}")
        validate_package(source, args.platform)
        destination = args.output_dir / f"{package_name}-{args.version}-{args.platform}.dusk"
        shutil.copy2(source, destination)
        print(f"created {destination}")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (OSError, RuntimeError, subprocess.CalledProcessError) as exc:
        print(f"build-mods: {exc}", file=sys.stderr)
        raise SystemExit(1) from exc
