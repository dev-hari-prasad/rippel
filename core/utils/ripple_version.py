#!/usr/bin/env python3

# Copyright 2025 The Helium Authors
# You can use, redistribute, and/or modify this source code under
# the terms of the GPL-3.0 license that can be found in the LICENSE file.
"""
Script to generate Ripple version numbers
and inject them into the Chromium build tree.
"""

import argparse
from pathlib import Path

def read_version_numbers(path):
    """Reads the dot-separated version numbers on the first line of a file."""
    with open(path, "r", encoding="utf-8") as file:
        return [int(part) for part in file.readline().strip().split(".")]


def append_version(file, name, version):
    """Appends a version part to the chromium VERSION file"""
    file.write(f"{name}={version}\n")


def check_existing_version(path):
    """Verifies that the version has not yet been added to the build tree"""
    with open(path, "r", encoding="utf-8") as file:
        if "RIPPLE" in file.read():
            raise ValueError("file already contains ripple versioning")


def parse_args():
    """Argument parsing"""
    parser = argparse.ArgumentParser()
    parser.add_argument("--tree", type=Path, required=True)
    parser.add_argument("--platform-tree", type=Path)
    parser.add_argument("--chromium-tree", type=Path)
    parser.add_argument("--print", action=argparse.BooleanOptionalAction)
    args = parser.parse_args()
    return (args.tree, args.platform_tree, args.chromium_tree, args.print)


def get_version_parts(tree, platform_tree):
    """Compiles all the version parts into the full version"""
    # version.txt holds the Ripple MAJOR.MINOR version. The Chromium version
    # (chromium_version.txt) is separate and is not part of it.
    major, minor = (read_version_numbers(tree / "version.txt") + [0])[:2]
    version_parts = {
        "RIPPLE_MAJOR": str(major),
        "RIPPLE_MINOR": str(minor),
        "RIPPLE_PATCH": str(read_version_numbers(tree / "revision.txt")[0]),
    }

    if platform_tree is not None:
        version_parts["RIPPLE_PLATFORM"] = str(
            read_version_numbers(platform_tree / "revision.txt")[0])
    return version_parts


def main():
    """CLI entrypoint"""
    tree, platform_tree, chromium_tree, should_print = parse_args()

    version_parts = get_version_parts(tree, platform_tree)
    if should_print:
        print('.'.join(version_parts.values()))
    else:
        chrome_version_path = chromium_tree / "chrome/VERSION"
        check_existing_version(chrome_version_path)
        with open(chrome_version_path, "a", encoding="utf-8") as file:
            for name, version in version_parts.items():
                append_version(file, name, version)


if __name__ == "__main__":
    main()
