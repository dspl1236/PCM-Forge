#!/usr/bin/env python3
"""The sums table of the Map Update Check (modules/map-check/scripts/map_check.sh).

The PCM's map installer checks every map file it has copied: its size, then the
MD5 of three 100 KB pieces of it (the start, the middle and the end). A file
that fails is "Error code 1036, Data error". This prints the same three MD5s for
every pack file of the check's pack table, so the check can test the files on a
PCM's drive the way the installer does, without the scrambled pack definitions.

The pieces (from the installer, vdev-logvolmgr, and every released pack
definition): 102400 bytes at offset 0, at size/2 (rounded down) and at
size - 102401; a file of 102400 bytes or less is hashed whole, three times.

Usage:  python make_pack_sums.py SOURCE [SOURCE...] > sums.txt
        SOURCE = a disc image (.iso), or a folder that holds pkgdb/ (the top of
        a USB stick, a mounted nav partition or an extracted disc).
Output: FOLDER DATAFILE SIZE START MIDDLE END, one line per pack file of the
table that a source has at that size, in the table's order, with the lines of
one folder together (GDB_NA_6_24_0 has two sizes). Pack files it cannot find
are listed on stderr. Paste the lines into sums() in map_check.sh.

Every released disc was checked against this rule on 2026-12-19: the pieces of
all 62 files with a quick check in their pack definition match it (the 2009
satellite packs have none), and a factory 2015 drive matches the table.
"""
import hashlib
import os
import struct
import sys

PIECE = 102400
TABLE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..",
                     "modules", "map-check", "scripts", "map_check.sh")


def piece_offsets(size):
    """Where the installer takes its three pieces: (offset, length) each."""
    if size <= PIECE:
        return [(0, size)] * 3
    return [(0, PIECE), (size // 2, PIECE), (size - PIECE - 1, PIECE)]


def pieces(read, size):
    """The three MD5s of a file of this size; read(offset, length) -> bytes."""
    return [hashlib.md5(read(off, n)).hexdigest() for off, n in piece_offsets(size)]


class Folder:
    """A folder that holds pkgdb/."""

    def __init__(self, path):
        self.path = path

    def find(self, rel):
        """(reader, size) of pkgdb/... or None."""
        p = os.path.join(self.path, *rel.split("/"))
        if not os.path.isfile(p):
            return None
        f = open(p, "rb")

        def read(off, n):
            f.seek(off)
            return f.read(n)
        return read, os.path.getsize(p)


class Iso:
    """An ISO 9660 disc image (one extent per file, as the map discs have). The
    full file names are in its Joliet tree (the primary tree shortens them)."""

    def __init__(self, path):
        self.f = open(path, "rb")
        pvd = self._sector(16, 2048)
        if pvd[0] != 1 or pvd[1:6] != b"CD001":
            raise ValueError("%s: not an ISO 9660 image" % path)
        self.root, self.joliet = pvd[156:190], False
        for lba in range(17, 32):
            vd = self._sector(lba, 2048)
            if vd[1:6] != b"CD001" or vd[0] == 255:
                break
            if vd[0] == 2 and vd[88:91] in (b"%/@", b"%/C", b"%/E"):
                self.root, self.joliet = vd[156:190], True
                break

    def _sector(self, lba, n):
        self.f.seek(lba * 2048)
        return self.f.read(n)

    def _entries(self, rec):
        lba, size = struct.unpack_from("<I", rec, 2)[0], struct.unpack_from("<I", rec, 10)[0]
        data = self._sector(lba, size)
        i = 0
        while i < len(data):
            n = data[i]
            if n == 0:                      # records never cross a sector: on to the next one
                i = (i // 2048 + 1) * 2048
                continue
            r = data[i:i + n]
            i += n
            name = r[33:33 + r[32]]
            if name not in (b"\0", b"\1"):
                name = name.decode("utf-16-be" if self.joliet else "latin-1")
                yield name.split(";")[0].upper(), r

    def find(self, rel):
        rec = self.root
        for part in rel.upper().split("/"):
            for name, r in self._entries(rec):
                if name == part:
                    rec = r
                    break
            else:
                return None
        if rec[25] & 2:                     # a folder
            return None
        base = struct.unpack_from("<I", rec, 2)[0] * 2048
        size = struct.unpack_from("<I", rec, 10)[0]

        def read(off, n):
            self.f.seek(base + off)
            return self.f.read(max(0, min(n, size - off)))
        return read, size


def source(path):
    return Iso(path) if os.path.isfile(path) else Folder(path)


def pack_table(path=TABLE):
    """[(rel, folder, datafile, size)] from the script's pack table, in its order."""
    with open(path, encoding="utf-8") as f:
        text = f.read()
    body = text.split("<<'EOF'\n", 1)[1].split("\nEOF\n", 1)[0]
    rows = []
    for line in body.splitlines():
        rel, folder, datafile, size = line.split()[:4]
        rows.append((rel, folder, datafile, int(size)))
    return rows


def main(argv):
    if len(argv) < 2:
        sys.stderr.write(__doc__)
        return 2
    sources = [source(p) for p in argv[1:]]
    seen = set()
    missing = []
    lines = {}                  # folder -> its lines: a folder's variants stay together
    for rel, folder, datafile, size in pack_table():
        key = (folder, datafile, size)
        if key in seen:
            continue
        seen.add(key)
        for src in sources:
            hit = src.find("pkgdb/%s/%s" % (folder, datafile))
            if hit and hit[1] == size:
                lines.setdefault(folder, []).append(" ".join([folder, datafile, str(size)] + pieces(hit[0], size)))
                break
        else:
            missing.append("%s %s/%s %d" % (rel, folder, datafile, size))
    for group in lines.values():
        for line in group:
            print(line)
    for m in missing:
        sys.stderr.write("not found: %s\n" % m)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
