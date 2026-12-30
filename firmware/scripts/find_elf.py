#!/usr/bin/env python3
"""Find the ELF that matches a crash.

The firmware stores the first 16 hex digits of its ELF's SHA-256 in the
app header (CONFIG_APP_RETRIEVE_LEN_ELF_SHA). The core dump records them,
and "flash coredump" prints them as "app <hex>". This script hashes each
candidate ELF and prints the path of the one that matches.

Usage:
  find_elf.py --dump <coredump.bin> <elf>...   match the hash inside a dump
  find_elf.py --sha <hex> <elf>...             match a hash you have

Exit code 1 if nothing matches.
"""
import argparse
import hashlib
import re
import sys


def sha_hex(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    ap = argparse.ArgumentParser()
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--dump")
    g.add_argument("--sha")
    ap.add_argument("elfs", nargs="+")
    a = ap.parse_args()

    hashes = {}
    for e in a.elfs:
        try:
            hashes[e] = sha_hex(e)
        except OSError:
            pass

    if a.sha:
        want = a.sha.lower()
        if not re.fullmatch(r"[0-9a-f]{8,64}", want):
            sys.exit("not a hex hash: " + a.sha)
        for e, h in hashes.items():
            if h.startswith(want):
                print(e)
                return
        sys.exit(1)

    # In the dump the hash is an ASCII hex string (the version note)
    data = open(a.dump, "rb").read()
    for e, h in hashes.items():
        if h[:16].encode() in data:
            print(e)
            return
    sys.exit(1)


if __name__ == "__main__":
    main()
