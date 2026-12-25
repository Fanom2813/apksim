#!/usr/bin/env python3
"""The HWUI that Robolectric ships is the build native/hwuipatch.c was checked against. Another build is not patched: frames
are right and cost more (rendering.md "What HWUI's CPU pipeline drew again").

    scripts/hwui-patch-check.py [LIBRARY]    the one in work/lib's jar when not given; exits 1 when it is another build"""
from pathlib import Path
import re
import struct
import sys
import zipfile

ROOT = Path(__file__).resolve().parents[1]
NAMES = {"arm64": "native/mac/aarch64/libandroid_runtime.dylib", "x86_64": "native/mac/x86_64/libandroid_runtime.dylib"}


def uuid(library):
    """A 64-bit Mach-O file's LC_UUID, in hex."""
    count, at = struct.unpack_from("<I", library, 16)[0], 32
    for _ in range(count):
        command, size = struct.unpack_from("<II", library, at)
        if command == 0x1B:
            return library[at + 8:at + 24].hex().upper()
        at += size
    return None


if len(sys.argv) > 1:
    library = Path(sys.argv[1]).read_bytes()
    found = {"x86_64" if struct.unpack_from("<I", library, 4)[0] == 0x01000007 else "arm64": uuid(library)}
else:
    jars = sorted((ROOT / "work/lib").glob("android-all-instrumented-*.jar"))
    if not jars:
        print("hwui-patch-check: no android-all-instrumented jar in work/lib, skipped")
        sys.exit(0)
    with zipfile.ZipFile(jars[-1]) as jar:
        found = {cpu: uuid(jar.read(name)) for cpu, name in NAMES.items()}
lines = re.findall(r"LIBRARY\[16\] = \{([^}]*)\}", (ROOT / "native/hwuipatch.c").read_text())
known = dict(zip(("x86_64", "arm64"), ("".join(re.findall(r"0x(\w\w)", line)).upper() for line in lines)))
for cpu, is_now in found.items():
    if is_now != known[cpu]:
        sys.exit(f"hwui-patch-check: the {cpu} library's UUID is {is_now}, native/hwuipatch.c knows {known[cpu]}: read its filterMask and "
                 "vtables again, run scripts/shadow-check.py, then change LIBRARY")
print(f"hwui-patch-check: ok ({', '.join(found.values())})")
