#!/usr/bin/env python3
"""Build a no100f-nx release zip from a staged SD layout.

Usage:
    python3 switch/scripts/make-release-zip.py <staged-dir> <out-zip>

<staged-dir> is a directory laid out like the SD card's switch/no100f-nx/
folder (as build-switch.sh --out stages it): no100f-nx.nro, dsp_coef.bin,
cacert.pem, initial_pipeline_cache.db, wii_bootstrap/, licenses/.

The zip carries those entries under the switch/no100f-nx/ prefix with
forward slashes, in sorted order. It carries NO UserData/ subtree (Brandon's
decided call 8, Nov 30): first-time players get the button icons in UserData
from the manual install, and the updater mostly concerns the NRO. The
updater's rule table denies UserData/ anyway, so a UserData subtree in the
zip would never be applied by it; if a bundled UserData asset is ever wanted,
this script is where that decision is revisited, not the updater.

The core normalizes backslashes in zip entries, but the publisher still
writes forward slashes; zipfile does that by construction.
"""
import os
import sys
import zipfile

PREFIX = "switch/no100f-nx/"
REQUIRED_FILES = [
    "no100f-nx.nro",
    "dsp_coef.bin",
    "cacert.pem",
    "initial_pipeline_cache.db",
]
REQUIRED_DIRS = [
    "wii_bootstrap",
    "licenses",
]


def collect(staged):
    entries = []
    for name in REQUIRED_FILES:
        path = os.path.join(staged, name)
        if not os.path.isfile(path):
            sys.exit(f"make-release-zip: missing required file: {path}")
        entries.append((PREFIX + name, path))
    for dirname in REQUIRED_DIRS:
        root = os.path.join(staged, dirname)
        if not os.path.isdir(root):
            sys.exit(f"make-release-zip: missing required directory: {root}")
        for dirpath, dirnames, filenames in os.walk(root):
            dirnames.sort()
            for filename in sorted(filenames):
                path = os.path.join(dirpath, filename)
                rel = os.path.relpath(path, staged).replace(os.sep, "/")
                entries.append((PREFIX + rel, path))
    entries.sort(key=lambda item: item[0])
    return entries


def main(argv):
    if len(argv) != 3:
        sys.exit("usage: make-release-zip.py <staged-dir> <out-zip>")
    staged, out_zip = argv[1], argv[2]
    if not os.path.isdir(staged):
        sys.exit(f"make-release-zip: no such directory: {staged}")
    entries = collect(staged)
    with zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED) as zf:
        for arcname, path in entries:
            zf.write(path, arcname)
    print(f"wrote {out_zip}: {len(entries)} entries under {PREFIX} (no UserData/)")


if __name__ == "__main__":
    main(sys.argv)
