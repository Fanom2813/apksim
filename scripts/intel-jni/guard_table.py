"""Build the Intel preview's read-only TLS metadata from trusted NDK libraries."""
import argparse
import hashlib
import re
import subprocess
from pathlib import Path

# Keep access to the narrow DataStore mmap/errno adapters pinned to the
# reviewed binary. Recognizing a stack guard grants no extra host imports.
COUNTER = "537b910d1601ba234dfe17228bf22a48e5336529cf00796213bcc1a7e0e8367a"
READ = re.compile(r"64 48 8b (?:04|0c) 25 28 00 00 00")
ROW = re.compile(r"^\s*([a-f0-9]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$")


def layout(objdump, path):
    data = path.read_bytes()
    if data[:6] != b"\x7fELF\x02\x01" or data[16:20] != b"\x03\0\x3e\0":
        raise ValueError(f"{path}: expected a little-endian x86_64 shared library")
    text = subprocess.check_output([objdump, "-d", str(path.resolve())], text=True)
    sites = []
    for line in text.splitlines():
        if "<unknown>" in line:
            raise ValueError(f"{path}: undecoded instruction at {line.strip()}")
        if "%fs:" not in line and "%gs:" not in line:
            continue
        row = ROW.match(line.expandtabs())
        if not row or not READ.fullmatch(row[2].strip()) or not row[3].startswith("movq"):
            raise ValueError(f"{path}: unsupported TLS instruction at {line.strip()}")
        sites.append(int(row[1], 16))
    if not sites or any(site > 0xffffffff - 9 for site in sites):
        raise ValueError(f"{path}: no usable stack guard reads")
    return len(data), hashlib.sha256(data).digest(), sites


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("objdump")
    parser.add_argument("libraries", type=Path, nargs="+")
    args = parser.parse_args()
    entries = sorted(layout(args.objdump, p) for p in args.libraries)
    for i, (_, _, sites) in enumerate(entries):
        print(f"static const uint32_t reads_{i}[] = {{" + ", ".join(map(hex, sites)) + "};")
    print("static const GuardLayout layouts[] = {")
    for i, (size, digest, sites) in enumerate(entries):
        octets = ",".join(f"0x{n:02x}" for n in digest)
        print(f"  {{{size}, {{{octets}}}, reads_{i}, {len(sites)}, {int(digest.hex() == COUNTER)}}},")
    print("};")


if __name__ == "__main__":
    main()
