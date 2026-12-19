"""forgebox: the commands the PCM 3.1 lacks, in one SH4 program
(tools/sh4-toolchain/forgebox.c, shipped as core/bin/forgebox).

- The host build (gcc -DFB_HOST; on Windows through WSL) runs against output
  worked out here, so each applet's behaviour is checked off the car.
- The shipped binary is checked the way the PCM loads it: a QNX SH4 program,
  loaded by /usr/lib/ldqnx.so.2, needing only libc.so.2, and importing only
  functions that the libc.so.2 of all four software versions exports.
- With the SH4 cross compiler it was built with, build.sh must make the shipped
  binary again, byte for byte.
"""
import hashlib
import os
import random
import re
import shutil
import struct
import subprocess
import time
from collections import namedtuple
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
TOOLCHAIN = ROOT / "tools" / "sh4-toolchain"
SRC = TOOLCHAIN / "forgebox.c"
BIN = ROOT / "core" / "bin" / "forgebox"
CROSS_VERSIONS = ("13.3.0", "2.42")     # sh4-linux-gnu-gcc and -ld the shipped binary was built with

# What forgebox may import: every one is exported by the libc.so.2 of 1.35,
# 2.47, 3.43 and 4.76 (each version's IFS1 /proc/boot/libc.so.2, checked 2026-12-14;
# lseek and devctlv 2026-12-19, in the Arabic 4.76 too).
LIBC_ALL_VERSIONS = {
    "__get_errno_ptr", "__set_fpscr", "_init_libc", "access", "alarm", "close", "devctl",
    "devctlv", "exit", "free", "getenv", "gmtime", "kill", "localtime", "lseek", "lstat", "malloc", "memcmp",
    "memcpy", "memmove", "memset", "open", "read", "readlink", "realloc", "rmdir", "signal",
    "spawnvp", "stat", "strerror", "strftime", "sync", "time", "uname", "usleep", "waitpid",
    "write",
}

APPLETS = ["basename", "cmp", "cut", "date", "dirname", "env", "head", "md5sum", "printf",
           "readlink", "reboot", "rmdir", "seq", "sha256sum", "smart", "sort", "stat", "strings", "sync",
           "tail", "tee", "timeout", "tr", "uname", "uniq", "wc", "which"]

Result = namedtuple("Result", "rc out err")


# ------------------------------------------------------------ the host build

def _wsl_path(p):
    p = str(Path(p).resolve())
    return "/mnt/%s%s" % (p[0].lower(), p[2:].replace("\\", "/"))


def _run(argv, timeout=120, **kw):
    try:
        return subprocess.run(argv, capture_output=True, timeout=timeout, **kw)
    except (OSError, subprocess.TimeoutExpired):
        return None


class Host:
    """forgebox built for this PC (WSL's gcc on Windows)."""

    def __init__(self, outdir):
        self.dir = Path(outdir)
        self.exe = self.dir / "forgebox_host"
        if os.name == "nt":
            wsl = shutil.which("wsl")
            probe = _run([wsl, "-e", "gcc", "--version"], timeout=60) if wsl else None
            if not probe or probe.returncode != 0:
                pytest.skip("no gcc (Windows: none in WSL)")
            self.prefix = [wsl, "-e"]
            self.path = _wsl_path
        else:
            cc = shutil.which("gcc") or shutil.which("cc")
            if not cc:
                pytest.skip("no C compiler")
            self.prefix = []
            self.path = str
        cc = "gcc" if os.name == "nt" else (shutil.which("gcc") or shutil.which("cc"))
        r = _run(self.prefix + [cc, "-DFB_HOST", "-O2", "-Wall", "-Wextra", "-o",
                                self.path(self.exe), self.path(SRC)], timeout=300)
        assert r is not None and r.returncode == 0, r and r.stderr.decode()
        assert not r.stderr.strip(), "compiler warnings:\n" + r.stderr.decode()

    def __call__(self, *args, stdin=b"", exe=None, env=None, cwd=None, timeout=60):
        if isinstance(stdin, str):
            stdin = stdin.encode()
        exe = self.path(exe or self.exe)
        if env and self.prefix:                    # WSL: Windows variables don't pass through
            argv = self.prefix + ["env"] + ["%s=%s" % kv for kv in env.items()] + [exe]
            env = None
        else:
            argv = self.prefix + [exe]
            if env:
                env = dict(os.environ, **env)
        r = subprocess.run(argv + [str(a) for a in args], input=stdin, capture_output=True,
                           timeout=timeout, env=env, cwd=cwd)
        return Result(r.returncode, r.stdout.decode("latin-1"), r.stderr.decode("latin-1"))

    def sh(self, script, cwd):
        """Run a shell line where the binary runs (symlinks, folders)."""
        r = subprocess.run(self.prefix + ["sh", "-c", script], capture_output=True, timeout=60, cwd=cwd)
        assert r.returncode == 0, r.stderr.decode()


@pytest.fixture(scope="module")
def fb(tmp_path_factory):
    return Host(tmp_path_factory.mktemp("forgebox"))


LINES = "".join("%d\n" % i for i in range(1, 31))
FRUIT = "banana 3\napple 10\ncherry 2\napple 10\n\nzeta -1\nalpha 2.5\n"


def _file(tmp_path, name, data):
    p = tmp_path / name
    p.write_bytes(data.encode() if isinstance(data, str) else data)
    return p


# --- head / tail

def test_head(fb):
    assert fb("head", stdin=LINES).out == "".join("%d\n" % i for i in range(1, 11))
    assert fb("head", "-n", "3", stdin=LINES).out == "1\n2\n3\n"
    assert fb("head", "-5", stdin=LINES).out == "1\n2\n3\n4\n5\n"
    assert fb("head", "-n2", stdin=LINES).out == "1\n2\n"
    assert fb("head", "-c", "7", stdin=LINES).out == LINES[:7]
    assert fb("head", "-n", "0", stdin=LINES).out == ""
    assert fb("head", "-n", "99", stdin="a\nb").out == "a\nb"


def test_head_several_files_get_headers(fb, tmp_path):
    a = _file(tmp_path, "a", LINES)
    b = _file(tmp_path, "b", FRUIT)
    r = fb("head", "-n", "2", fb.path(a), fb.path(b))
    assert r.out == "==> %s <==\n1\n2\n\n==> %s <==\nbanana 3\napple 10\n" % (fb.path(a), fb.path(b))


def test_head_missing_file(fb, tmp_path):
    r = fb("head", fb.path(tmp_path / "nope"))
    assert r.rc == 1 and r.out == "" and "nope" in r.err


def test_tail(fb):
    assert fb("tail", stdin=LINES).out == "".join("%d\n" % i for i in range(21, 31))
    assert fb("tail", "-n", "3", stdin=LINES).out == "28\n29\n30\n"
    assert fb("tail", "-3", stdin=LINES).out == "28\n29\n30\n"
    assert fb("tail", "-n", "+28", stdin=LINES).out == "28\n29\n30\n"
    assert fb("tail", "+29", stdin=LINES).out == "29\n30\n"
    assert fb("tail", "-c", "5", stdin=LINES).out == LINES[-5:]
    assert fb("tail", "-c", "+80", stdin=LINES).out == LINES[79:]
    assert fb("tail", "-n", "0", stdin=LINES).out == ""
    assert fb("tail", "-n", "1", stdin="no newline at end").out == "no newline at end"
    assert fb("tail", "-n", "2", stdin="a\nb\nc").out == "b\nc"
    assert fb("tail", "-n", "5", stdin="a\nb\n").out == "a\nb\n"


def test_tail_of_a_long_stream_keeps_only_the_end(fb):
    big = "".join("line %d\n" % i for i in range(1, 300001))      # 3.8 MB: trimmed while reading
    assert fb("tail", "-n", "3", stdin=big).out == "line 299998\nline 299999\nline 300000\n"
    assert fb("tail", "-c", "12", stdin=big).out == big[-12:]


# --- wc / cut / tr

def test_wc(fb, tmp_path):
    assert fb("wc", "-l", stdin=LINES).out == "30\n"
    assert fb("wc", "-c", stdin=LINES).out == "%d\n" % len(LINES)
    assert fb("wc", "-w", stdin=FRUIT).out == "12\n"
    assert fb("wc", stdin=FRUIT).out == "7 12 %d\n" % len(FRUIT)
    a = _file(tmp_path, "a", LINES)
    b = _file(tmp_path, "b", "x y\n")
    r = fb("wc", "-l", fb.path(a), fb.path(b))
    assert r.out == "30 %s\n1 %s\n31 total\n" % (fb.path(a), fb.path(b))


@pytest.mark.parametrize("args,stdin,out", [
    (["-d", " ", "-f", "2"], FRUIT, "3\n10\n2\n10\n\n-1\n2.5\n"),
    (["-c", "2-4"], "abcdef\nxy\n", "bcd\ny\n"),
    (["-c", "-2,5"], "abcdef\n", "abe\n"),
    (["-d", ":", "-f", "1,3-"], "a:b:c:d\n", "a:c:d\n"),
    (["-d", ":", "-f", "-2"], "a:b:c\n", "a:b\n"),
    (["-d", ":", "-f", "2"], "plain\ny:z\n", "plain\nz\n"),
    (["-s", "-d", ":", "-f", "2"], "plain\ny:z\n", "z\n"),
    (["-f", "2"], "a\tb\tc\n", "b\n"),
    (["-d", ",", "-f", "3"], "a,b\n", "\n"),
])
def test_cut(fb, args, stdin, out):
    assert fb("cut", *args, stdin=stdin).out == out


def test_cut_needs_a_list(fb):
    assert fb("cut", stdin="x").rc == 2
    assert fb("cut", "-f", "0", stdin="x").rc == 2
    assert fb("cut", "-f", "3-1", stdin="x").rc == 2
    assert fb("cut", "-d", "ab", "-f", "1", stdin="x").rc == 2


@pytest.mark.parametrize("args,stdin,out", [
    (["a-z", "A-Z"], "Hello, world 42\n", "HELLO, WORLD 42\n"),
    (["[:lower:]", "[:upper:]"], "abc XyZ\n", "ABC XYZ\n"),
    (["-d", "0-9"], "a1b22c333\n", "abc\n"),
    (["-s", " "], "a   b    c\n", "a b c\n"),
    (["-cd", "a-z\\n"], "Hi, there! 1\n", "ithere\n"),
    (["\\n", ","], "1\n2\n3\n", "1,2,3,"),
    (["abc", "x"], "aabbcc-d\n", "xxxxxx-d\n"),
    (["-s", "a-z", "A-Z"], "aabbcc\n", "ABC\n"),
    (["-d", "[:space:]"], " a \tb\n", "ab"),
    (["\\101-\\103", "x"], "ABCD\n", "xxxD\n"),
])
def test_tr(fb, args, stdin, out):
    assert fb("tr", *args, stdin=stdin).out == out


def test_tr_needs_two_sets_to_translate(fb):
    assert fb("tr", "a-z", stdin="x").rc == 2
    assert fb("tr", "z-a", "x", stdin="x").rc == 2


# --- sort / uniq / cmp

def _lines(s):
    return s.split("\n")[:-1]


def test_sort_bytes(fb):
    want = sorted(_lines(FRUIT), key=lambda s: s.encode())
    assert fb("sort", stdin=FRUIT).out == "\n".join(want) + "\n"
    assert fb("sort", "-r", stdin=FRUIT).out == "\n".join(reversed(want)) + "\n"
    assert fb("sort", "-u", stdin=FRUIT).out == "\n".join(sorted(set(want), key=lambda s: s.encode())) + "\n"
    assert fb("sort", stdin="b\na").out == "a\nb\n"           # a last line without a newline
    assert fb("sort", "-f", stdin="b\nA\na\nB\n").out == "A\na\nB\nb\n"


def test_sort_numeric(fb):
    assert fb("sort", "-n", stdin="10\n9\n-3\n2.5\n0\n-0.5\n007\n").out == "-3\n-0.5\n0\n2.5\n007\n9\n10\n"
    assert fb("sort", "-rn", stdin=LINES).out == "".join("%d\n" % i for i in range(30, 0, -1))
    assert fb("sort", "-n", stdin="123456789012345678901234567890\n99\n").out == \
        "99\n123456789012345678901234567890\n"


def test_sort_keys(fb):
    assert fb("sort", "-n", "-k", "2", stdin=FRUIT).out == \
        "zeta -1\n\ncherry 2\nalpha 2.5\nbanana 3\napple 10\napple 10\n"   # no number = 0
    assert fb("sort", "-t", ":", "-k", "2", stdin="a:3\nb:1\nc:2\n").out == "b:1\nc:2\na:3\n"
    assert fb("sort", "-t", ":", "-k", "2,2", "-n", stdin="x:10:z\ny:9:a\n").out == "y:9:a\nx:10:z\n"
    assert fb("sort", "-k", "0", stdin="x").rc == 2


def test_sort_several_files(fb, tmp_path):
    a = _file(tmp_path, "a", "c\na")                          # no newline at the end
    b = _file(tmp_path, "b", "b\n")
    assert fb("sort", fb.path(a), fb.path(b)).out == "a\nb\nc\n"


def test_uniq(fb):
    s = "a\na\nb\nc\nc\nc\n\n\nd"
    assert fb("uniq", stdin=s).out == "a\nb\nc\n\nd\n"
    assert fb("uniq", "-c", stdin=s).out == "      2 a\n      1 b\n      3 c\n      2 \n      1 d\n"
    assert fb("uniq", "-d", stdin=s).out == "a\nc\n\n"
    assert fb("uniq", "-u", stdin=s).out == "b\nd\n"
    assert fb("uniq", stdin="").out == ""


def test_cmp(fb, tmp_path):
    a = _file(tmp_path, "a", "abc\ndef\n")
    b = _file(tmp_path, "b", "abc\ndxf\n")
    c = _file(tmp_path, "c", "abc\n")
    e = _file(tmp_path, "e", "")
    pa, pb, pc, pe = (fb.path(p) for p in (a, b, c, e))
    assert fb("cmp", pa, pa) == Result(0, "", "")
    assert fb("cmp", pa, pb) == Result(1, "%s %s differ: byte 6, line 2\n" % (pa, pb), "")
    assert fb("cmp", "-s", pa, pb) == Result(1, "", "")
    assert fb("cmp", pc, pa) == Result(1, "", "cmp: EOF on %s after byte 4, line 1\n" % pc)
    assert fb("cmp", pe, pa) == Result(1, "", "cmp: EOF on %s which is empty\n" % pe)
    assert fb("cmp", pa, fb.path(tmp_path / "nope")).rc == 2
    assert fb("cmp", pa).rc == 2


# --- checksums

@pytest.mark.parametrize("n", [0, 1, 55, 56, 57, 63, 64, 65, 119, 120, 1000, 32768, 100003])
def test_md5sum_and_sha256sum_match_hashlib(fb, n):
    data = random.Random(n).randbytes(n)
    assert fb("md5sum", stdin=data).out == hashlib.md5(data).hexdigest() + "  -\n"
    assert fb("sha256sum", stdin=data).out == hashlib.sha256(data).hexdigest() + "  -\n"


def test_checksum_files_and_check_mode(fb, tmp_path):
    a = _file(tmp_path, "a.bin", random.Random(1).randbytes(70000))
    b = _file(tmp_path, "b.bin", "hello\n")
    pa, pb = fb.path(a), fb.path(b)
    r = fb("md5sum", pa, pb)
    assert r.out == "%s  %s\n%s  %s\n" % (hashlib.md5(a.read_bytes()).hexdigest(), pa,
                                           hashlib.md5(b.read_bytes()).hexdigest(), pb)
    good = _file(tmp_path, "good.md5", r.out)
    assert fb("md5sum", "-c", fb.path(good)) == Result(0, "%s: OK\n%s: OK\n" % (pa, pb), "")
    assert fb("md5sum", "-c", "-q", fb.path(good)) == Result(0, "", "")
    wrong = ("1" if r.out[0] == "0" else "0") + r.out[1:]          # a's checksum, changed
    bad = _file(tmp_path, "bad.md5", wrong + "%s  %s\n" % ("0" * 32, fb.path(tmp_path / "gone")) + "junk line\n")
    r = fb("md5sum", "-c", fb.path(bad))
    assert r.rc == 1
    assert r.out == "%s: FAILED\n%s: OK\n%s: FAILED open or read\n" % (pa, pb, fb.path(tmp_path / "gone"))
    assert "1 computed checksum(s) did NOT match" in r.err and "1 listed file(s) could not be read" in r.err
    assert "1 line(s) not in the checksum format" in r.err
    s = fb("sha256sum", pb)
    assert s.out == hashlib.sha256(b"hello\n").hexdigest() + "  " + pb + "\n"
    assert fb("sha256sum", "-c", fb.path(_file(tmp_path, "s.sha", s.out))).out == pb + ": OK\n"
    assert fb("md5sum", "-c", fb.path(_file(tmp_path, "empty.md5", ""))).rc == 1


def _part(data, skip, n):
    return data[skip:] if n is None else data[skip:skip + n]


# the Map Update Check's three pieces of a file (start, middle, end: 102400 bytes at
# 0, size/2 and size - 102401), and the edges: past the end, nothing, one byte
@pytest.mark.parametrize("skip,n", [(0, 102400), (150000, 102400), (197599, 102400), (299999, 5),
                                    (299999, 102400), (300000, 10), (400000, 10), (0, 0),
                                    (7, None), (0, 1)])
def test_checksum_of_a_part_of_a_file(fb, tmp_path, skip, n):
    data = random.Random(skip).randbytes(300000)
    p = fb.path(_file(tmp_path, "piece.bin", data))
    args = ["-s", skip] + ([] if n is None else ["-n", n])
    want = _part(data, skip, n)
    assert fb("md5sum", *args, p) == Result(0, "%s  %s\n" % (hashlib.md5(want).hexdigest(), p), "")
    assert fb("sha256sum", *args, p).out == "%s  %s\n" % (hashlib.sha256(want).hexdigest(), p)
    # from a pipe it reads past the skipped bytes instead of seeking
    assert fb("md5sum", *args, stdin=data).out == hashlib.md5(want).hexdigest() + "  -\n"


def test_checksum_part_options_are_checked(fb, tmp_path):
    p = fb.path(_file(tmp_path, "x", "hello\n"))
    assert fb("md5sum", "-n", "3", p).out == hashlib.md5(b"hel").hexdigest() + "  " + p + "\n"
    assert fb("md5sum", "-s", "0", "-n", "0", p).out == hashlib.md5(b"").hexdigest() + "  " + p + "\n"
    for bad in (["-s", "-1"], ["-n", "x"], ["-s", "1k"], ["-s"], ["-c", "-s", "1"], ["-c", "-n", "1"]):
        r = fb("md5sum", *(bad + [p]))
        assert r.rc == 2 and "usage: md5sum|sha256sum" in r.err, (bad, r)


# --- smart: the drive's own health record

SMART_DIR = ROOT / "tests" / "data" / "smart" / "toshiba_mk4050gac"   # the 3.43 bench unit's drive (serial blanked)


def _ata_str(text, words):
    text = text.ljust(2 * words)
    return b"".join(bytes([ord(text[2 * i + 1]), ord(text[2 * i])]) for i in range(words))


def _identify(model, fw, serial, sata=False, rpm=0, udma=None, mwdma=None, sectors=250069680):
    """An IDENTIFY DEVICE sector (ATA words, little endian, checksum made good)."""
    w = [0] * 256
    w[0], w[49], w[53] = 0x0040, 0x0F00, 0x0007
    w[60], w[61] = sectors & 0xFFFF, (sectors >> 16) & 0xFFFF
    w[63] = 0x0007 | ((0x100 << mwdma) if mwdma is not None else 0)
    w[76] = 0x010E if sata else 0
    w[80], w[82], w[83], w[84], w[85], w[87] = 0x01F0, 0x746B, 0x7400, 0x4163, 0x7469, 0x4163
    w[88] = 0x007F | ((0x100 << udma) if udma is not None else 0)
    for i in range(4):
        w[100 + i] = (sectors >> (16 * i)) & 0xFFFF
    w[106] = 0x4000
    w[108:112] = [0x5002, 0x538E, 0x40A0, 0xB0C1]
    w[217] = rpm
    b = bytearray(b"".join(struct.pack("<H", x) for x in w))
    b[20:40], b[46:54], b[54:94] = _ata_str(serial, 10), _ata_str(fw, 4), _ata_str(model, 20)
    b[510] = 0xA5
    b[511] = (-sum(b[:511])) & 0xFF
    return bytes(b)


def _attrs(rows, thresholds=False):
    """SMART READ DATA (or THRESHOLDS) sector: rows of (id, value, worst, raw) or (id, threshold)."""
    b = bytearray(512)
    b[0] = 0x10
    for i, r in enumerate(rows):
        o = 2 + 12 * i
        if thresholds:
            b[o], b[o + 1] = r
        else:
            b[o], b[o + 3], b[o + 4] = r[0], r[1], r[2]
            b[o + 5:o + 11] = r[3].to_bytes(6, "little")
    return bytes(b)


def _error_log(errors, total):
    """SMART READ LOG 01h: errors = [(hours, command, error, status, lba)], oldest first."""
    b = bytearray(512)
    b[0], b[1] = 1, len(errors)
    for n, (hours, cmd, err, status, lba) in enumerate(errors):
        e = 2 + 90 * n
        for j, t in enumerate((1000, 2000, 3000)):          # three commands before, the failing one last
            k = e + 12 * j
            b[k + 7] = 0xEC if j < 2 else cmd
            b[k + 8:k + 12] = t.to_bytes(4, "little")
        d = e + 60
        b[d + 1], b[d + 3], b[d + 4], b[d + 5] = err, lba & 0xFF, (lba >> 8) & 0xFF, (lba >> 16) & 0xFF
        b[d + 6], b[d + 7] = 0xE0 | ((lba >> 24) & 0x0F), status
        b[d + 28:d + 30] = hours.to_bytes(2, "little")
    b[452:454] = total.to_bytes(2, "little")
    return bytes(b)


def _selftest_log(tests):
    """SMART READ LOG 06h: tests = [(kind, result, hours)], oldest first."""
    b = bytearray(512)
    b[0] = 1
    for n, (kind, result, hours) in enumerate(tests):
        t = 2 + 24 * n
        b[t], b[t + 1] = kind, result << 4
        b[t + 2:t + 4] = hours.to_bytes(2, "little")
    b[508] = len(tests)
    return bytes(b)


def _fixed_sense(mid, high):
    s = bytearray(22)
    s[0], s[9], s[10] = 0x70, high, mid
    return bytes(s)


def _ssd_dir(tmp_path, serial="SSD-SERIAL-0042"):
    d = tmp_path / "ssd"
    d.mkdir()
    files = {
        "smart_identify.bin": _identify("Test SSD 128GB", "T1.0", serial, sata=True, rpm=1, udma=5),
        "smart_status.bin": _fixed_sense(0xF4, 0x2C),
        "smart_data.bin": _attrs([(5, 5, 5, 220), (9, 99, 99, 1234), (12, 99, 99, 456),
                                  (174, 100, 100, 17), (194, 70, 60, 30 | (20 << 16) | (55 << 32)),
                                  (199, 100, 100, 37), (241, 100, 100, 70000000)]),
        "smart_thresholds.bin": _attrs([(5, 10), (9, 0), (12, 0), (174, 0), (194, 0), (199, 0), (241, 0)],
                                       thresholds=True),
        "smart_log01.bin": _error_log([(1000, 0xC8, 0x40, 0x51, 1234), (1001, 0xCA, 0x84, 0x51, 98765432)], 2),
        "smart_log06.bin": _selftest_log([(1, 0, 900), (2, 7, 950)]),
    }
    for name, data in files.items():
        (d / name).write_bytes(data)
    return d


def test_smart_reads_a_real_drives_sectors(fb):
    r = fb("smart", "-f", fb.path(SMART_DIR))
    assert r.rc == 0, r
    out = r.out
    assert "drive: TOSHIBA MK4050GAC, firmware TG104A\n" in out
    assert "capacity: 40 GB (78140160 sectors of 512 bytes)\n" in out
    assert "interface: parallel ATA (IDE)\n" in out
    assert "transfer mode: multiword DMA 2 in use (the drive can do up to UDMA 5)\n" in out
    assert "health: PASSED (the drive's own verdict)\n" in out
    assert "    9 Power-on hours ........................  82  82   0  7207\n" in out
    assert "  194 Temperature ........................... 100 100   0  43 C now, lowest -16 C, highest 64 C\n" in out
    assert "  199 Interface CRC errors .................. 200 200   0  0\n" in out
    assert "error log: no errors recorded\n" in out and "self-test log: no test run\n" in out
    assert "THRESHOLD" not in out


def test_smart_on_an_ssd_behind_an_adapter(fb, tmp_path):
    out = fb("smart", "-f", fb.path(_ssd_dir(tmp_path))).out
    assert "drive: Test SSD 128GB, firmware T1.0\n" in out
    assert "capacity: 128 GB (250069680 sectors of 512 bytes)\n" in out
    assert "type: SSD (no spinning disk)\n" in out
    assert "interface: SATA (on the PCM's IDE port that means an IDE-to-SATA adapter)\n" in out
    assert "transfer mode: UDMA 5 in use (the drive can do up to UDMA 6)\n" in out
    assert "health: FAILING: the drive says an attribute is past its threshold\n" in out
    assert "    5 Reallocated sectors ...................   5   5  10  220  AT OR BELOW THRESHOLD\n" in out
    assert "  174 Unexpected power losses ............... 100 100   0  17\n" in out
    assert "  194 Temperature ...........................  70  60   0  30 C now, lowest 20 C, highest 55 C\n" in out
    assert "  199 Interface CRC errors .................. 100 100   0  37\n" in out
    assert "error log: the drive counted 2 error(s) since it was made; the last ones:\n" in out
    assert ("  at power-on hour 1001: WRITE DMA (0xca) at sector 98765432: error 0x84 interface CRC "
            "(ICRC: cable or adapter) aborted (ABRT), status 0x51\n") in out
    assert "  at power-on hour 1000: READ DMA (0xc8) at sector 1234: error 0x40 unreadable (UNC), status 0x51\n" in out
    assert out.index("hour 1001") < out.index("hour 1000")          # the most recent first
    assert ("self-test log:\n  at power-on hour 950: extended test, read failure\n"
            "  at power-on hour 900: short test, completed without error\n") in out
    assert "SSD-SERIAL" not in out


def test_smart_keeps_the_sectors_without_the_serial_number(fb, tmp_path):
    src = _ssd_dir(tmp_path)
    keep = tmp_path / "keep"
    keep.mkdir()
    first = fb("smart", "-f", fb.path(src), "-o", fb.path(keep))
    assert first.rc == 0
    assert sorted(os.listdir(keep)) == sorted(os.listdir(src))
    ident = (keep / "smart_identify.bin").read_bytes()
    assert ident[20:40] == b" " * 20                            # the serial number
    assert ident[216:224] == bytes(8)                           # the world wide name
    assert ident[510] == 0xA5 and sum(ident) % 256 == 0         # the checksum adds up again
    assert _ata_str("SSD-SERIAL-0042", 10) in (src / "smart_identify.bin").read_bytes()   # it was there
    for name in os.listdir(src):
        if name != "smart_identify.bin":
            assert (keep / name).read_bytes() == (src / name).read_bytes()
    again = fb("smart", "-f", fb.path(keep)).out
    assert again.replace(fb.path(keep), "X") == first.out.replace(fb.path(src), "X")


def test_smart_blanks_the_serial_number_in_what_it_keeps():
    # the bench fixture went through -o on the PCM: its serial number is spaces, its WWN zero,
    # and the sector's checksum still adds up
    d = (SMART_DIR / "smart_identify.bin").read_bytes()
    assert d[20:40] == b" " * 20 and d[216:224] == bytes(8) and d[352:412] == b" " * 60
    assert d[510] == 0xA5 and sum(d) % 256 == 0


def test_smart_usage(fb, tmp_path):
    assert fb("smart", "-x").rc == 2
    assert fb("smart", "extra").rc == 2
    r = fb("smart", "-f", fb.path(tmp_path))                    # nothing there
    assert r.rc == 1 and "drive: no answer to IDENTIFY DEVICE (no smart_identify.bin)" in r.out
    r = fb("smart", "-d", fb.path(tmp_path / "nodisk"))         # off the PCM: no such device
    assert r.rc == 1 and "smart: " in r.err


def test_smart_source_only_reads():
    """The applet sends only IDENTIFY DEVICE (0xEC) and SMART (0xB0) with the read
    features: RETURN STATUS (DA), READ DATA (D0), READ THRESHOLDS (D1), READ LOG (D5)."""
    src = SRC.read_text(encoding="utf-8")
    body = src[src.index("static int ap_smart("):src.index("------ main */")]
    calls = re.findall(r"sm_ata\(fd, (0x[0-9A-F]+), (0x[0-9A-F]+|0)", body)
    assert sorted(set(calls)) == [("0xB0", "0xD0"), ("0xB0", "0xD1"), ("0xB0", "0xD5"), ("0xB0", "0xDA"), ("0xEC", "0")]
    assert "O_RDONLY" in body and "O_RDWR" not in body


# --- strings

def _strings(data, n, radix=None):
    out, run, start = [], bytearray(), 0
    for i, c in enumerate(data + b"\0"):
        if 32 <= c < 127 or c == 9:
            if not run:
                start = i
            run.append(c)
            continue
        if len(run) >= n:
            pre = ""
            if radix:
                pre = ("%7" + {10: "d", 8: "o", 16: "x"}[radix] + " ") % start
            out.append(pre + run.decode())
        run = bytearray()
    return "".join(s + "\n" for s in out)


def test_strings(fb, tmp_path):
    rnd = random.Random(7)
    data = bytearray(rnd.randbytes(90000))
    for off, s in ((100, b"PCM3Root /HBpersistence"), (32750, b"across the 32 KB read boundary"),
                   (65530, b"second\tboundary string"), (89990, b"at the end")):
        data[off:off + len(s)] = s
        if off + len(s) < len(data):
            data[off + len(s)] = 0
    data = bytes(data[:90000])
    f = _file(tmp_path, "blob", data)
    assert fb("strings", fb.path(f)).out == _strings(data, 4)
    assert fb("strings", "-n", "10", "-t", "x", fb.path(f)).out == _strings(data, 10, 16)
    assert fb("strings", "-8", "-t", "d", fb.path(f)).out == _strings(data, 8, 10)
    assert fb("strings", "-t", "o", stdin=data[:5000]).out == _strings(data[:5000], 4, 8)


# --- small ones

@pytest.mark.parametrize("args,out", [
    (["5"], "1\n2\n3\n4\n5\n"),
    (["2", "3", "11"], "2\n5\n8\n11\n"),
    (["3", "-1", "-2"], "3\n2\n1\n0\n-1\n-2\n"),
    (["-w", "8", "11"], "08\n09\n10\n11\n"),
    (["-w", "-3", "1"], "-3\n-2\n-1\n00\n01\n"),
    (["-s", ",", "1", "4"], "1,2,3,4\n"),
    (["-s:", "1", "3"], "1:2:3\n"),
    (["5", "1"], ""),
])
def test_seq(fb, args, out):
    assert fb("seq", *args).out == out


def test_seq_errors(fb):
    assert fb("seq").rc == 2
    assert fb("seq", "1", "0", "5").rc == 2
    assert fb("seq", "x").rc == 2


@pytest.mark.parametrize("args,out", [
    (["/a/b/c.txt", ".txt"], "c\n"),
    (["/a/b/"], "b\n"),
    (["/"], "/\n"),
    (["c.txt", "c.txt"], "c.txt\n"),
    (["name"], "name\n"),
    (["//a//"], "a\n"),
])
def test_basename(fb, args, out):
    assert fb("basename", *args).out == out


@pytest.mark.parametrize("arg,out", [
    ("/a/b/c", "/a/b\n"), ("c", ".\n"), ("/c", "/\n"), ("a/b/", "a\n"), ("/", "/\n"),
    ("//a//b//", "//a\n"), ("a/", ".\n"),
])
def test_dirname(fb, arg, out):
    assert fb("dirname", arg).out == out


@pytest.mark.parametrize("args,out", [
    (["%s=%d\\n", "a", "5", "b", "6"], "a=5\nb=6\n"),
    (["[%5s][%-5s][%05d][%x][%X][%o]\\n", "ab", "cd", "42", "255", "255", "8"],
     "[   ab][cd   ][00042][ff][FF][10]\n"),
    (["%d %+d %.3d %i\\n", "-7", "7", "7", "-0"], "-7 +7 007 0\n"),
    (["a\\tb\\\\c\\101\\x42\\n"], "a\tb\\cAB\n"),
    (["%b|\\n", "x\\ty\\0101"], "x\tyA|\n"),
    (["%d %d %d\\n", "0x1f", "010", "'A"], "31 8 65\n"),
    (["%c%c\\n", "hello", "world"], "hw\n"),
    (["[%*d][%-*d]\\n", "6", "42", "4", "7"], "[    42][7   ]\n"),
    (["%.2s|%5.1s|\\n", "abcdef", "xyz"], "ab|    x|\n"),
    (["%u %x\\n", "-1", "-1"], "18446744073709551615 ffffffffffffffff\n"),
    (["%#x %#o\\n", "255", "8"], "0xff 010\n"),
    (["no conversions\\n", "extra"], "no conversions\n"),
    (["stop\\cnever"], "stop"),
    (["%b-%s\\n", "a\\cb", "x"], "a"),
    (["%s,"], ","),
    (["%%|%s\\n"], "%|\n"),
])
def test_printf(fb, args, out):
    r = fb("printf", *args)
    assert r.out == out and r.rc == 0


def test_printf_bad_number(fb):
    r = fb("printf", "%d\\n", "12x")
    assert r.rc == 1 and r.out == "12\n" and "12x" in r.err
    assert fb("printf", "%q", "1").rc == 1
    assert fb("printf").rc == 2


@pytest.mark.parametrize("t", [0, 1, 951782400, 1797307772, 2147483647])
def test_date_formats_a_given_time(fb, t):
    fmt = "%Y-%m-%d %H:%M:%S|%a %b %d|%j|%y|%%|%s"
    want = time.strftime(fmt.replace("%s", str(t)), time.gmtime(t))
    assert fb("date", "-u", "-d", "@%d" % t, "+" + fmt).out == want + "\n"


def test_date_now_and_errors(fb):
    r = fb("date", "-u", "+%s")
    assert r.rc == 0 and abs(int(r.out) - time.time()) < 120
    assert fb("date", "-d", "yesterday").rc == 2
    assert fb("date", "now").rc == 2


def test_stat(fb, tmp_path):
    f = _file(tmp_path, "f", "12345")
    d = tmp_path / "d"
    d.mkdir()
    fb.sh("ln -s f link", cwd=tmp_path)
    assert fb("stat", "-c", "%s %F", fb.path(f)).out == "5 regular file\n"
    assert fb("stat", "-c", "%F", fb.path(d)).out == "directory\n"
    assert fb("stat", "-c", "%n %F", "link", cwd=tmp_path).out == "link symbolic link\n"
    assert fb("stat", "-L", "-c", "%F %s", "link", cwd=tmp_path).out == "regular file 5\n"
    r = fb("stat", "-c", "%Y", fb.path(f))
    assert abs(int(r.out) - time.time()) < 600
    r = fb("stat", fb.path(f))
    assert r.out.startswith(fb.path(f) + ": regular file, 5 bytes, mode ")
    assert fb("stat", fb.path(tmp_path / "nope")).rc == 1
    assert fb("readlink", "link", cwd=tmp_path) == Result(0, "f\n", "")
    assert fb("readlink", fb.path(f)).rc == 1


def test_which(fb, tmp_path):
    r = fb("which", "sh")
    assert r.rc == 0 and r.out.endswith("/sh\n") and r.out.count("\n") == 1
    assert fb("which", "-a", "sh").out.count("\n") >= 1
    assert fb("which", "no_such_command_zz") == Result(1, "", "")
    r = fb("which", "sh", "no_such_command_zz")
    assert r.rc == 1 and r.out.endswith("/sh\n")
    tool = _file(tmp_path, "mytool", "#!/bin/sh\n")
    fb.sh("chmod +x mytool; mkdir sub", cwd=tmp_path)
    assert fb("which", "mytool", env={"PATH": fb.path(tmp_path)}).out == fb.path(tool) + "\n"
    assert fb("which", "sub", env={"PATH": fb.path(tmp_path)}).rc == 1       # a folder is not a command


def test_tee(fb, tmp_path):
    a, b = tmp_path / "a", tmp_path / "b"
    assert fb("tee", fb.path(a), fb.path(b), stdin="hi\n") == Result(0, "hi\n", "")
    assert a.read_text() == b.read_text() == "hi\n"
    fb("tee", "-a", fb.path(a), stdin="more\n")
    assert a.read_text() == "hi\nmore\n"
    fb("tee", fb.path(a), stdin="new\n")
    assert a.read_text() == "new\n"
    assert fb("tee", fb.path(tmp_path / "no" / "such"), stdin="x").rc == 1


def test_rmdir(fb, tmp_path):
    (tmp_path / "empty").mkdir()
    (tmp_path / "full").mkdir()
    (tmp_path / "full" / "x").write_text("x")
    assert fb("rmdir", fb.path(tmp_path / "empty")).rc == 0
    assert not (tmp_path / "empty").exists()
    r = fb("rmdir", fb.path(tmp_path / "full"))
    assert r.rc == 1 and "full" in r.err and (tmp_path / "full").exists()


def test_timeout(fb):
    assert fb("timeout", "5", "sh", "-c", "exit 3").rc == 3
    assert fb("timeout", "5", "sh", "-c", "echo out").out == "out\n"
    t = time.time()
    assert fb("timeout", "1", "sleep", "20").rc == 124
    assert time.time() - t < 10
    t = time.time()
    assert fb("timeout", "-k", "1", "0.5", "sh", "-c", "trap '' TERM; exec sleep 20").rc == 124  # ignores TERM
    assert time.time() - t < 10
    assert fb("timeout", "5", "no_such_program_zz").rc == 127
    assert fb("timeout", "x", "true").rc == 2


def test_reboot_does_nothing_off_the_pcm(fb):
    """The host build only reads its options: the restart itself is PCM-only."""
    for args in ([], ["-t"], ["-n", "-w", "15", "-d", "0"], ["-u", "/no/such/stick"]):
        r = fb("reboot", *args)
        assert r.rc == 1 and r.out == "" and "nothing done" in r.err, args


@pytest.mark.parametrize("args", [["-w", "0"], ["-w", "16"], ["-w", "x"], ["-d", "-1"],
                                  ["-d", "3601"], ["-u"], ["-x"], ["now"]])
def test_reboot_usage(fb, args):
    r = fb("reboot", *args)
    assert r.rc == 2 and "usage: reboot " in r.err


def test_reboot_source_keeps_its_safety():
    """What the restart relies on, as reviewed: the unit's own frames, the
    devf-generic lockdown with its release, ch2 opened write-only, -w capped,
    and the no-request test frame only in a build nobody ships."""
    src = SRC.read_text(encoding="utf-8")
    body = src[src.index("static int ap_reboot("):]
    body = body[:body.index("\nbad:")]
    assert "0x14, 0x05, 0x01, 0, 0, 0, 0x01, 0x01, 0x01, 0x02, 0" in src     # READY_FOR_RESET, type 2
    assert "0x14, 0x01, 0x01, 0, 0, 0, 0x01, 0x01, 0x01, 0x00, 0" in src     # the normal status
    assert "0x800c0911" in src and "0x800c0912" in src
    assert "open(RB_CH2, O_WRONLY)" in body and "O_RDWR" not in body
    assert "v >= 1 && v <= 15" in body
    assert body.count("RB_DCMD_UNLOCKDOWN") == 2                            # both ways out release it
    assert "#ifndef FB_REBOOT_NOREQUEST" in src


def test_readlink_leaves_out_a_counted_nul():
    """On a real 3.43 unit readlink() returned "/proc/boot/mkdir" plus its NUL
    for /bin/mkdir (2026-12-15). No host libc does that, so this checks the
    source drops it."""
    src = SRC.read_text(encoding="utf-8")
    body = src[src.index("static int ap_readlink("):]
    body = body[:body.index("\n}\n")]
    assert "while (n > 0 && b[n - 1] == 0) n--;" in body
    assert body.index("b[n - 1] == 0") < body.index("owrite(b, n)")


def test_env_uname_sync(fb):
    r = fb("env", env={"FB_TEST_VAR": "forge"})
    assert "FB_TEST_VAR=forge\n" in r.out
    s = fb("uname").out
    assert s.strip() and fb("uname", "-a").out.startswith(s.strip() + " ")
    assert fb("sync") == Result(0, "", "")


# --- the program itself

def test_list_version_and_unknown(fb):
    r = fb("--list")
    assert r.rc == 0 and all(("\n  %s" % a) in r.out for a in APPLETS)
    assert fb().rc == 2
    assert fb("--version").out.startswith("forgebox ")
    r = fb("nosuch")
    assert r.rc == 2 and "no such applet" in r.err


def test_usage_lines_name_the_applet_once(fb):
    r = fb("wc", "-x")
    assert r.rc == 2 and "usage: wc [-l]" in r.err and "wc wc" not in r.err


def test_called_through_a_link_named_after_the_applet(fb, tmp_path):
    exe = tmp_path / "head"
    shutil.copy2(fb.exe, exe)
    assert fb("-n", "2", stdin=LINES, exe=exe).out == "1\n2\n"


def test_every_applet_is_listed_in_the_source_table():
    src = SRC.read_text(encoding="utf-8")
    for a in APPLETS:
        assert '{ "%s",' % a in src


# ------------------------------------------------------- the shipped binary

def _cstr(b, off):
    return b[off:b.index(b"\0", off)].decode("latin-1")


def _elf(path):
    b = path.read_bytes()
    assert b[:4] == b"\x7fELF", "not an ELF file"
    e_type, e_machine = struct.unpack_from("<HH", b, 16)
    e_phoff, e_shoff = struct.unpack_from("<II", b, 28)
    e_phentsize, e_phnum, e_shentsize, e_shnum = struct.unpack_from("<HHHH", b, 42)
    interp, dyn, loads = None, None, []
    for i in range(e_phnum):
        p_type, p_off, p_vaddr, _pa, p_filesz = struct.unpack_from("<5I", b, e_phoff + i * e_phentsize)
        if p_type == 3:
            interp = b[p_off:p_off + p_filesz].rstrip(b"\0").decode()
        elif p_type == 2:
            dyn = (p_off, p_filesz)
        elif p_type == 1:
            loads.append((p_vaddr, p_off, p_filesz))

    def v2o(v):
        return next(off + v - va for va, off, sz in loads if va <= v < va + sz)

    tags = []
    for i in range(0, dyn[1], 8):
        t, v = struct.unpack_from("<iI", b, dyn[0] + i)
        if t == 0:
            break
        tags.append((t, v))
    strtab = v2o(dict(tags)[5])
    needed = [_cstr(b, strtab + v) for t, v in tags if t == 1]
    imports = set()
    shdrs = [struct.unpack_from("<10I", b, e_shoff + i * e_shentsize) for i in range(e_shnum)]
    for sh in shdrs:
        if sh[1] == 11:                                     # SHT_DYNSYM
            off, size, link, entsize = sh[4], sh[5], sh[6], sh[9]
            names = shdrs[link][4]
            for i in range(1, size // entsize):
                name, _v, _s, _info, _o, shndx = struct.unpack_from("<IIIBBH", b, off + i * entsize)
                if shndx == 0:
                    imports.add(_cstr(b, names + name))
    return dict(cls=b[4], data=b[5], type=e_type, machine=e_machine, interp=interp,
                needed=needed, imports=imports)


def test_shipped_binary_is_a_qnx_sh4_program():
    e = _elf(BIN)
    assert (e["cls"], e["data"], e["type"], e["machine"]) == (1, 1, 2, 42)   # ELF32, LE, EXEC, SH
    assert e["interp"] == "/usr/lib/ldqnx.so.2"
    assert e["needed"] == ["libc.so.2"]


def test_shipped_binary_imports_only_what_every_version_exports():
    e = _elf(BIN)
    assert e["imports"] <= LIBC_ALL_VERSIONS, sorted(e["imports"] - LIBC_ALL_VERSIONS)


def _cross():
    """(argv prefix, (gcc version, ld version)) for the SH4 cross toolchain, or None."""
    prefix = []
    if os.name == "nt":
        wsl = shutil.which("wsl")
        if not wsl:
            return None
        prefix = [wsl, "-e"]
    elif not shutil.which("sh4-linux-gnu-gcc"):
        return None
    gcc = _run(prefix + ["sh4-linux-gnu-gcc", "-dumpfullversion"], timeout=60)
    ld = _run(prefix + ["sh4-linux-gnu-ld", "--version"], timeout=60)
    if not gcc or gcc.returncode != 0 or not ld or ld.returncode != 0:
        return None
    ld_version = ld.stdout.decode().splitlines()[0].split()[-1]        # "GNU ld (...) 2.42"
    return prefix, (gcc.stdout.decode().strip(), ld_version)


def test_build_sh_makes_the_shipped_binary(tmp_path):
    cross = _cross()
    if not cross:
        pytest.skip("no sh4-linux-gnu-gcc")
    prefix, versions = cross
    if versions != CROSS_VERSIONS:
        pytest.skip("the shipped binary was built with sh4-linux-gnu gcc %s + ld %s, this PC has %s + %s"
                    % (CROSS_VERSIONS + versions))
    path = _wsl_path if prefix else str
    r = subprocess.run(prefix + ["bash", path(TOOLCHAIN / "build.sh"), path(SRC), "forgebox"],
                       capture_output=True, timeout=300, cwd=tmp_path)
    assert r.returncode == 0, r.stderr.decode()
    assert (tmp_path / "forgebox").read_bytes() == BIN.read_bytes(), \
        "core/bin/forgebox is not what forgebox.c builds: rebuild it with ./build.sh forgebox.c"
