#!/usr/bin/env python3
"""Turn an NVS partition image into a CSV that esp_idf_nvs_partition_gen
can build back into an image.

Every written key in every namespace is exported, except the radio
calibration and driver namespaces ESP-IDF fills in by itself (they are
rebuilt on the next boot). Strings stay strings, integers keep their
width and sign, blobs come out as hex.

Usage: nvs_export.py <nvs.bin> [--skip ns,ns,...] [--only ns,ns,...]
Writes the CSV to stdout.
"""
import argparse
import csv
import os
import sys

sys.path.insert(0, os.path.join(os.environ.get("IDF_PATH", ""),
                                "components", "nvs_flash", "nvs_partition_tool"))
import nvs_parser  # noqa: E402  (from ESP-IDF)

# Filled in by ESP-IDF on its own; restoring them can only do harm
SYSTEM_NS = {"phy", "nvs.net80211", "misc", "nvs.ot"}

INT_TYPES = {
    "uint8_t": "u8", "int8_t": "i8", "uint16_t": "u16", "int16_t": "i16",
    "uint32_t": "u32", "int32_t": "i32", "uint64_t": "u64", "int64_t": "i64",
}


def entry_bytes(entry):
    raw = b"".join(bytes(c.raw) for c in entry.children)
    return raw[: entry.data["size"]]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("image")
    ap.add_argument("--skip", default="")
    ap.add_argument("--only", default="")
    a = ap.parse_args()
    skip = SYSTEM_NS | {s for s in a.skip.split(",") if s}
    only = {s for s in a.only.split(",") if s}

    data = bytearray(open(a.image, "rb").read())
    part = nvs_parser.NVS_Partition(os.path.basename(a.image), data)

    entries = [e for p in part.pages for e in p.entries if e.state == "Written"]
    ns_names = {e.data["value"]: e.key for e in entries if e.metadata["namespace"] == 0}

    # namespace -> {key: (encoding, value)}; later pages win, like NVS itself
    out = {}
    blobs = {}      # (ns, key) -> {chunk_index: bytes}
    for e in entries:
        ns_idx = e.metadata["namespace"]
        if ns_idx == 0 or ns_idx not in ns_names:
            continue
        ns = ns_names[ns_idx]
        if ns in skip or (only and ns not in only):
            continue
        t = e.metadata["type"]
        if t in INT_TYPES:
            out.setdefault(ns, {})[e.key] = (INT_TYPES[t], str(e.data["value"]))
        elif t == "string":
            out.setdefault(ns, {})[e.key] = ("string", entry_bytes(e).rstrip(b"\0").decode("utf-8"))
        elif t == "blob_data":
            idx = e.metadata["chunk_index"]
            blobs.setdefault((ns, e.key), {})[idx] = entry_bytes(e)
            out.setdefault(ns, {})[e.key] = ("hex2bin", None)   # filled below
        elif t == "blob":   # legacy single-entry blob
            out.setdefault(ns, {})[e.key] = ("hex2bin", entry_bytes(e).hex())

    for (ns, key), chunks in blobs.items():
        joined = b"".join(chunks[i] for i in sorted(chunks))
        out[ns][key] = ("hex2bin", joined.hex())

    w = csv.writer(sys.stdout, lineterminator="\n")
    w.writerow(["key", "type", "encoding", "value"])
    for ns in sorted(out):
        w.writerow([ns, "namespace", "", ""])
        for key in sorted(out[ns]):
            enc, val = out[ns][key]
            w.writerow([key, "data", enc, val])


if __name__ == "__main__":
    main()
