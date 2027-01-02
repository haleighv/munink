#!/usr/bin/env python3
"""
Decode a munink flash log image (the "log" partition) into text.

Usage:
    logs.py <image.bin> [--boot N | --last-boot] [--tail N] [--utc]

Each line:  boot  time (uptime ms)  level  tag: message
    b12  2027-01-01 21:42:07.123 (8477)  I  wifi: got ip 192.168.4.33

Time is local (San Francisco) unless --utc. Lines logged before the clock
was set that boot get a time worked out from a later line of the same
boot, marked with "~". "-" means that boot never learned the time.

The format is in firmware/lib/flashlog.h; keep the two in step.
"""
import argparse
import datetime as dt
import struct
import sys
import zoneinfo

SECTOR = 4096
MAGIC = 0x474F4C4D
VERSION = 1
SECTOR_HDR = 16
REC_MAGIC = 0xA5
REC_HDR = 24
ALIGN = 16
TEXT_MAX = 200


def crc16(data, crc=0xFFFF):
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def pad(n):
    return (n + ALIGN - 1) & ~(ALIGN - 1)


def sector_seq(img, s):
    h = img[s * SECTOR:s * SECTOR + SECTOR_HDR]
    if len(h) < SECTOR_HDR:
        return None
    magic, seq = struct.unpack_from("<II", h)
    if magic != MAGIC or h[8] != VERSION:
        return None
    return seq


def records(img):
    """Every valid record, oldest first (same walk as flashlog_walk)."""
    sectors = len(img) // SECTOR
    seqs = {s: sector_seq(img, s) for s in range(sectors)}
    valid = {s: q for s, q in seqs.items() if q is not None}
    if not valid:
        return
    cur = max(valid, key=lambda s: (valid[s] - valid[min(valid)]) & 0xFFFFFFFF)
    cur_seq = valid[cur]
    for i in range(1, sectors + 1):
        s = (cur + i) % sectors
        q = valid.get(s)
        if q is None or ((cur_seq - q) & 0xFFFFFFFF) >= sectors:
            continue
        base = s * SECTOR
        off = SECTOR_HDR
        while off + REC_HDR <= SECTOR:
            hdr = img[base + off:base + off + REC_HDR]
            if hdr == b"\xff" * REC_HDR:
                break
            n = struct.unpack_from("<H", hdr, 2)[0]
            if hdr[0] != REC_MAGIC or n < REC_HDR or n > REC_HDR + TEXT_MAX or off + pad(n) > SECTOR:
                break
            rec = bytearray(img[base + off:base + off + n])
            want = struct.unpack_from("<H", rec, 10)[0]
            rec[10:12] = b"\x00\x00"
            if crc16(rec) == want:
                seq, boot, _, up, utc = struct.unpack_from("<IHHIq", rec, 4)
                text = bytes(rec[REC_HDR:]).decode("utf-8", "replace")
                yield dict(level=chr(rec[1]), seq=seq, boot=boot, uptime=up, utc=utc, text=text)
            off += pad(n)


def fill_times(recs):
    """Give each boot's early lines a time from the first line that had one."""
    offset = {}
    for r in recs:
        if r["utc"] and r["boot"] not in offset:
            offset[r["boot"]] = r["utc"] - r["uptime"]
    for r in recs:
        r["guess"] = False
        if not r["utc"] and r["boot"] in offset:
            r["utc"] = offset[r["boot"]] + r["uptime"]
            r["guess"] = True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("image")
    ap.add_argument("--boot", type=int, help="only this boot")
    ap.add_argument("--last-boot", action="store_true", help="only the newest boot")
    ap.add_argument("--tail", type=int, help="only the last N lines")
    ap.add_argument("--utc", action="store_true", help="times in UTC, not local")
    a = ap.parse_args()

    with open(a.image, "rb") as f:
        img = f.read()
    recs = list(records(img))
    if not recs:
        print("no log records", file=sys.stderr)
        return 1
    fill_times(recs)
    if a.last_boot:
        a.boot = recs[-1]["boot"]
    if a.boot is not None:
        recs = [r for r in recs if r["boot"] == a.boot]
    if a.tail:
        recs = recs[-a.tail:]

    tz = dt.timezone.utc if a.utc else zoneinfo.ZoneInfo("America/Los_Angeles")
    for r in recs:
        if r["utc"]:
            t = dt.datetime.fromtimestamp(r["utc"] / 1000, tz)
            when = ("~" if r["guess"] else " ") + t.strftime("%Y-%m-%d %H:%M:%S.") + f"{t.microsecond // 1000:03d}"
        else:
            when = " " + "-".ljust(23)
        print(f"b{r['boot']:<4} {when} ({r['uptime']:>8})  {r['level']}  {r['text']}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
