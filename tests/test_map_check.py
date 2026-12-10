"""map-check: the read-only pre-check for the North America 6.24 map update.

Runs modules/map-check/scripts/map_check.sh in a POSIX shell against a temporary unit
(MAPCHECK_* point the checks at it), with the PCM's hexdump replaced by a stand-in.
Covers every verdict, that nothing on the "unit" changes, and that the report carries
only the named fields (no drive serial, no VIN-like string). Skipped where no shell is
installed."""
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[1]
MOD = REPO / "modules" / "map-check"
RUN = MOD / "scripts" / "map_check.sh"

SW343, SW476, SW476_ARB = 22876160, 24682496, 24956928

# the unit's /proc/boot/hd: 16 bytes a line, ASCII column from column 56, NUL and space as '.'
HD_STANDIN = r'''
import sys
args = [a for a in sys.argv[1:] if not a.startswith('-')]
d = open(args[0], 'rb').read()
for o in range(0, len(d), 16):
    c = d[o:o + 16]
    hx = ' '.join('%02x' % b for b in c)
    print('%07X %-47s %s' % (o, hx, ''.join(chr(b) if 32 < b < 127 else '.' for b in c)))
print('%07X ' % len(d))
'''

VERSIONINFOLIST = (b"\x00e;HWID_PCM3\x00;PCME01XX0920\x00;\x00\x03;HWID_DVDS\x00;UNDEFINED\x00;"
                   b"\x00\x03;HDD_MODEL\x00;TOSHIBA MK4050GAC\x00;\x00\x03;HDD_SERIAL\x00;X1SERIAL\x00;"
                   b"\x00\x03;NavDB_NA_SWID (active)\x00;05D21212\x00;\x00\x03;AMFMTuner_SW\x00;100422\x00;\x00")
RELEASE_CFG = ("VersionName=SystemReleaseID : Version=V3.43 : Type=SYSTEM\n"
               "   VersionName=HeadunitReleaseID :   Version=0114181A : Type=SYSTEM\n")


def _posix_shell():
    """A shell that passes positional arguments through (on Windows, bash.exe from
    WindowsApps/System32 is the WSL launcher, which loses $1...)."""
    for name in ("sh", "bash"):
        path = shutil.which(name)
        if not path:
            continue
        try:
            out = subprocess.run([path, "-c", 'echo "$1"', "x", "ok"],
                                 capture_output=True, text=True, timeout=30)
        except (OSError, subprocess.TimeoutExpired):
            continue
        if out.stdout.strip() == "ok":
            return path
    return None


SH = _posix_shell()
needs_shell = pytest.mark.skipif(SH is None, reason="no POSIX shell")


class Unit:
    """A throwaway PCM: stock 3.43 with Porsche's 2012 map on a 36.9 GB nav partition."""

    def __init__(self, tmp):
        self.t = Path(tmp)
        self.usb, self.hbp, self.uh = self.t / "usb", self.t / "HBP", self.t / "UH"
        self.nav, self.exe, self.tmp = self.t / "nav", self.t / "PCM3Reload", self.t / "tmp"
        self.pkgdb = self.nav / "pkgdb"
        for d in (self.usb, self.hbp, self.uh, self.pkgdb, self.tmp):
            d.mkdir(parents=True)
        (self.t / "hd.py").write_text(HD_STANDIN, encoding="utf-8")
        (self.uh / "release.cfg").write_text(RELEASE_CFG, encoding="utf-8", newline="\n")
        (self.uh / "versioninfolist").write_bytes(VERSIONINFOLIST)
        (self.hbp / "CVALUE0002032d.CVA").write_bytes(b"\n\x00\x9b\x94\x04\x00\x00\x00USA\x00")
        for p in range(1, 7):
            self.pkg("PCM31_NA_N311_1212_P%d_4.4.3" % p)
        self.pkg("PCM31_World_0925_1.0.4")
        for x in "ABC":
            (self.pkgdb / ("Terrain_NA_4_0_2" + x)).mkdir()
        self.software(SW343)
        self.navbytes = 36859543552

    def pkg(self, name):
        (self.pkgdb / (name + ".pkg")).write_text("x\n", encoding="utf-8")

    def software(self, size):
        with open(self.exe, "wb") as f:
            f.truncate(size)

    def v6(self, fam):
        for f in self.pkgdb.glob("PCM31_NA_N311*"):
            f.unlink()
        for p in range(1, 5):
            self.pkg("PCM31_NA_N324_%sX_P%d_6.24.6" % (fam, p))
        self.pkg("PCM31_NA_N324_SH_P1_6.24.6")
        self.pkg("PCM31_NA_N324_SH_P2_6.24.6")

    def snapshot(self):
        out = {}
        for root in (self.hbp, self.uh, self.nav):
            for f in sorted(root.rglob("*")):
                out[str(f.relative_to(self.t))] = hashlib.md5(f.read_bytes()).hexdigest() if f.is_file() else "dir"
        out["exe"] = self.exe.stat().st_size if self.exe.exists() else None
        return out

    def run(self):
        px = lambda p: Path(p).as_posix()
        env = dict(os.environ,
                   MAPCHECK_P=px(self.hbp), MAPCHECK_UH=px(self.uh), MAPCHECK_NAV=px(self.nav),
                   MAPCHECK_EXE=px(self.exe), MAPCHECK_NAVDEV=px(self.t / "no_such_device"),
                   MAPCHECK_HD=px(sys.executable) + " " + px(self.t / "hd.py"),
                   MAPCHECK_TMP=px(self.tmp), MAPCHECK_HOLD="0")
        if self.navbytes is not None:
            env["MAPCHECK_NAVBYTES"] = str(self.navbytes)
        rep = self.usb / "map_check_report.txt"
        if rep.exists():
            rep.unlink()
        out = subprocess.run([SH, px(RUN), px(self.usb)], capture_output=True, text=True, timeout=120, env=env)
        assert out.returncode == 0, out.stderr
        text = rep.read_text(encoding="utf-8")
        self.screen = out.stdout.strip().splitlines()[-1]
        self.progress = (self.tmp / "forge_progress").read_text(encoding="utf-8").strip()
        verdict = [l for l in text.splitlines() if l.startswith("VERDICT: ")]
        assert len(verdict) == 1, text
        return text, verdict[0][len("VERDICT: "):]


@pytest.fixture
def unit(tmp_path):
    return Unit(tmp_path)


def test_module_json_and_manifest():
    meta = json.loads((MOD / "module.json").read_text(encoding="utf-8"))
    assert meta["run_script"] == "map_check.sh" and meta["installs_to_flash"] is False
    assert meta["status"] == "experimental"          # until it has run on a real PCM
    manifest = json.loads((REPO / "docs" / "app" / "manifest.json").read_text(encoding="utf-8"))
    entry = manifest["modules"]["map-check"]
    assert sorted(f["path"] for f in entry["files"]) == ["module.json", "scripts/map_check.sh"]
    size = {f["path"]: f["size"] for f in entry["files"]}["scripts/map_check.sh"]
    assert size == RUN.stat().st_size, "run python builder/generate_manifest.py"


def test_script_is_lf_and_writes_only_to_the_stick_and_tmp():
    raw = RUN.read_bytes()
    assert b"\r" not in raw
    text = raw.decode("utf-8")
    code = "\n".join(re.sub(r"(^|\s)#.*$", "", line) for line in text.splitlines())
    # every redirection goes to the report ($R), the temp dir or /dev/null
    targets = re.findall(r'(?<!-)>>?\s*("?[^\s;|&)]+)', code)
    assert len(targets) > 10
    for target in targets:
        t = target.strip('"')
        assert t.startswith(("$R", "$TMPD/", "/dev/null")), "writes to " + t
    # no command that changes the unit; rm only on its own two temp files
    assert not re.search(r"(^|[;&|(]|\s)(cp|mv|dd|mount|umount|slay|kill|chmod|touch|mkdir|ln)\s", code)
    assert set(re.findall(r"\brm\s+(.*)", code)) == {'-f "$TMPD/mapcheck_vl.txt"', '-f "$TMPD/mapcheck_ls.txt"'}
    assert "PagSWAct" not in text and "/HBpersistence/vin" not in text and "PCM3VINA" not in text


@needs_shell
def test_stock_343_is_ready_for_the_3xx_set_and_nothing_changes(unit):
    before = unit.snapshot()
    text, verdict = unit.run()
    assert verdict.startswith("READY: use the 3.xx set (this PCM runs software 3.43)")
    assert unit.snapshot() == before
    assert "hardware ID: PCME01XX0920\n" in text
    assert "hard disk model: TOSHIBA MK4050GAC\n" in text
    assert "active map code (NavDB North America): 05D21212\n" in text
    assert "update history: SystemReleaseID V3.43, HeadunitReleaseID 0114181A" in text
    assert "current map: Porsche North America 2012" in text
    assert "nav partition: 36859 MB" in text
    assert "X1SERIAL" not in text                      # the drive serial is not a named field
    assert not re.search(r"WP[0-9A-Z]{15}", text)      # nothing VIN-like
    assert unit.screen == "READY: use the 3.xx map set"
    assert unit.progress == "3/3 READY: use the 3.xx map set"
    assert sorted(p.name for p in unit.usb.iterdir()) == ["map_check_report.txt"]
    assert sorted(p.name for p in unit.tmp.iterdir()) == ["forge_progress"]


@needs_shell
@pytest.mark.parametrize("size,want", [
    (SW476, "READY: use the 4.xx set (this PCM runs software 4.76)"),
    (SW476_ARB, "READY: use the 4.xx set (this PCM runs software 4.76 (Arabic release))"),
    (15000000, "NOT READY: the software is not 3.43 or 4.76"),
])
def test_software_decides_the_set(unit, size, want):
    unit.software(size)
    assert unit.run()[1].startswith(want)


@needs_shell
@pytest.mark.parametrize("release, want", [
    ("V3.43", "READY: use the 3.xx set (this PCM runs software 3.43)."),
    ("V4.76", "READY: use the 4.xx set (this PCM runs software 4.76)."),
    ("V2.47", "NOT READY: the software is not 3.43 or 4.76."),
])
def test_update_history_decides_when_the_program_cannot_be_listed(unit, release, want):
    """A real 4.76 unit (958.2, 2026-12-10) listed no PCM3Reload at either path; its
    update history named the release."""
    unit.exe.unlink()
    (unit.uh / "release.cfg").write_text(RELEASE_CFG.replace("V3.43", release), encoding="utf-8", newline="\n")
    text, verdict = unit.run()[:2]
    assert verdict.startswith(want)
    if release != "V2.47":
        assert "(from the update history)" in text
    assert "PCM3Reload: not listed" in text


@needs_shell
def test_a_listed_program_of_unknown_size_is_not_overruled_by_the_update_history(unit):
    unit.software(12345678)
    assert unit.run()[1].startswith("NOT READY: the software is not 3.43 or 4.76.")


@needs_shell
def test_not_ready_cases(unit):
    # PCM3Reload cannot be listed and there is no update history either
    unit.exe.unlink()
    cfg = unit.uh / "release.cfg"
    cfg.unlink()
    assert unit.run()[1].startswith("NOT READY: unknown software")
    cfg.write_text(RELEASE_CFG, encoding="utf-8", newline="\n")
    unit.software(SW343)

    shutil.rmtree(unit.pkgdb)
    assert unit.run()[1].startswith("NOT READY: no navigation drive")
    assert unit.screen == "NOT READY: no navigation drive"


@needs_shell
@pytest.mark.parametrize("cva", [None, b"EUR"])
def test_other_region_is_not_ready(unit, cva):
    f = unit.hbp / "CVALUE0002032d.CVA"
    f.unlink()
    if cva:
        f.write_bytes(cva)
    assert unit.run()[1].startswith("NOT READY: the map region is not North America")


@needs_shell
def test_missing_terrain_is_not_ready(unit):
    (unit.pkgdb / "Terrain_NA_4_0_2B").rmdir()
    text, verdict = unit.run()
    assert verdict.startswith("NOT READY: Porsche's terrain data is missing")
    assert "Terrain_NA_4_0_2 A/B/C): MISSING" in text


@needs_shell
def test_nav_partition_size(unit):
    unit.navbytes = 20000000000
    assert unit.run()[1].startswith("NOT READY: the nav partition has 20000 MB, the 3.xx set needs about 26700 MB")
    unit.navbytes = 30000000000                       # enough for 3.xx, not for 4.xx
    assert unit.run()[1].startswith("READY: use the 3.xx set")
    unit.software(SW476)
    assert unit.run()[1].startswith("NOT READY: the nav partition has 30000 MB, the 4.xx set needs about 34300 MB")
    unit.navbytes = None                              # size not readable: does not block
    text, verdict = unit.run()
    assert verdict.startswith("READY: use the 4.xx set") and "nav partition: size not readable" in text


@needs_shell
def test_installed_update_and_wrong_set(unit):
    unit.v6("3")
    text, verdict = unit.run()
    assert verdict == "UP TO DATE: the 6.24 update (3.xx set) is installed."
    assert "current map: 6.24 update" in text
    unit.software(SW476)                               # 3.xx set on a 4.76 unit
    assert unit.run()[1].startswith("WRONG SET: the 3.xx set is installed, but this PCM runs software 4.76. Install the 4.xx set")
    assert unit.screen == "WRONG SET: install the 4.xx set"

    for f in unit.pkgdb.glob("PCM31_NA_N324*"):
        f.unlink()
    unit.v6("4")
    assert unit.run()[1] == "UP TO DATE: the 6.24 update (4.xx set) is installed."
    unit.software(SW343)                               # 4.xx set on a 3.43 unit: works, so no "install"
    verdict = unit.run()[1]
    assert verdict.startswith("WRONG SET: the 4.xx set is installed on software 3.43. It works")
    assert unit.screen == "WRONG SET: see the Maps tab"


@needs_shell
def test_status_screen_lines_fit(unit):
    """forge_splash cuts the label at about 37 characters next to 'n/m  m:ss'."""
    text = RUN.read_text(encoding="utf-8")
    lines = re.findall(r'^\s*S="([^"]*)"', text, re.M)
    assert len(lines) >= 10
    for s in lines:
        assert len(s.replace("$FAM", "4")) <= 36, s
