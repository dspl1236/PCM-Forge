"""map-check: the read-only pre-check for the North America 6.24 map update.

Runs modules/map-check/scripts/map_check.sh in a POSIX shell against a temporary unit
(MAPCHECK_* point the checks at it), with the PCM's hexdump replaced by a stand-in.
Covers every verdict, that nothing on the "unit" changes, and that the report carries
only the named fields (no drive serial, no VIN-like string). Skipped where no shell is
installed."""
import hashlib
import json
import os
import random
import re
import shutil
import subprocess
import sys
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[1]
MOD = REPO / "modules" / "map-check"
RUN = MOD / "scripts" / "map_check.sh"

SW247, SW343, SW476, SW476_ARB = 22863872, 22876160, 24682496, 24956928
SW473 = 24580096     # PCM3Reload of 4.73 (0114173A), from a 4.73 unit's flash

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


def real_pack_table():
    """The pack table embedded in map_check.sh: [(rel, folder, datafile, size, disc)]."""
    text = RUN.read_text(encoding="utf-8")
    body = text.split("<<'EOF'\n", 1)[1].split("\nEOF\n", 1)[0]
    return [tuple(line.split()) for line in body.splitlines()]


# the stand-in units use the real table with small sizes (the real files are up to 2 GB)
TABLE = [(r, d, f, str(1000 + i), disc) for i, (r, d, f, s, disc) in enumerate(real_pack_table())]
PORSCHE = {"N311": "PCM31_NA_N311_1212_P%d_4.4.3", "N314": "PCM31_NA_N314_1511_P%d_4.7.4"}


class Unit:
    """A throwaway PCM: stock 3.43 with Porsche's 2012 map (+ terrain, satellite) on a 36.9 GB nav partition."""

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
        self.packs_file = self.t / "packs.txt"
        self.packs_file.write_text("".join(" ".join(r) + "\n" for r in TABLE), encoding="utf-8", newline="\n")
        self.porsche("N311")
        self.folders("T")
        self.satellite()
        self.software(SW343)
        self.navbytes = 36859543552
        self.navdev = None

    def pkg(self, name):
        (self.pkgdb / (name + ".pkg")).write_text("x\n", encoding="utf-8")

    def folders(self, rel):
        for r, d, f, s, disc in TABLE:
            if r == rel:
                (self.pkgdb / d).mkdir(exist_ok=True)
                (self.pkgdb / d / (d + ".conf")).write_text("conf\n", encoding="utf-8")
                (self.pkgdb / d / f).write_bytes(b"\0" * int(s))

    def drop(self, rel):
        """Remove a release's package files and folders (terrain stays, as the unit leaves it)."""
        names = {d for r, d, f, s, disc in TABLE if r == rel}
        for d in names:
            if (self.pkgdb / d).exists():
                shutil.rmtree(self.pkgdb / d)
        pat = {"N311": "PCM31_NA_N311*", "N314": "PCM31_NA_N314*"}.get(rel)
        for f in self.pkgdb.glob(pat) if pat else []:
            f.unlink()

    def porsche(self, rel):
        for p in range(1, 7):
            self.pkg(PORSCHE[rel] % p)
        self.folders(rel)

    def satellite(self):
        self.pkg("PCM31_World_0925_1.0.4")
        self.folders("SAT")

    def software(self, size):
        with open(self.exe, "wb") as f:
            f.truncate(size)

    def v6(self, fam, two_file=False, usb=False):
        """Our 6.24 update over the Porsche map: the old release goes, the terrain stays."""
        for rel in ("N311", "N314"):
            self.drop(rel)
        for rel in ("U3", "U3G", "U4", "SH"):
            self.drop(rel)
        for f in self.pkgdb.glob("PCM31_NA_N324*"):
            f.unlink()
        for p in range(1, 4 if usb else 5):
            self.pkg("PCM31_NA_N324_%sX_P%d_6.24.%s" % (fam, p, "7" if fam == "4" else "6"))
        self.pkg("PCM31_NA_N324_SH_P1_6.24.6")
        self.pkg("PCM31_NA_N324_SH_P2_6.24.6")
        self.folders("U4" if fam == "4" else ("U3G" if two_file else "U3"))
        self.folders("SH")

    def gd2map(self, off=False, hook=True, log=None):
        """The 3.43 zoom add-on as its install leaves it; log = this boot's /dev/shmem/gd2map.log lines."""
        d = self.hbp / "gd2map"
        d.mkdir(exist_ok=True)
        for f in ("gd2map", "run.sh", "uninstall.sh"):
            (d / f).write_text("x\n", encoding="utf-8")
        if off:
            (d / "off").write_text("", encoding="utf-8")
        if hook:
            (self.hbp / "hdd_ready.sh").write_text(
                "#!/bin/ksh\n[ -f /HBpersistence/gd2map/run.sh ] && /proc/boot/ksh /HBpersistence/gd2map/run.sh # gd2map\n",
                encoding="utf-8", newline="\n")
        if log is not None:
            (self.t / "gd2map.log").write_text("".join(l + "\n" for l in log), encoding="utf-8", newline="\n")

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
                   MAPCHECK_EXE=px(self.exe), MAPCHECK_NAVDEV=px(self.navdev or self.t / "no_such_device"),
                   MAPCHECK_HD=px(sys.executable) + " " + px(self.t / "hd.py"),
                   MAPCHECK_TMP=px(self.tmp), MAPCHECK_HOLD="0", MAPCHECK_PACKS=px(self.packs_file),
                   MAPCHECK_GDLOG=px(self.t / "gd2map.log"))
        if self.navbytes is not None:
            env["MAPCHECK_NAVBYTES"] = str(self.navbytes)
        if getattr(self, "bin", None):
            # stand-in commands, ahead of the unit's own; in the shell's own path form (no "C:")
            env["MAPCHECK_BIN"] = subprocess.run([SH, "-c", 'cd "$1" && pwd', "x", px(self.bin)],
                                                 capture_output=True, text=True).stdout.strip()
        if getattr(self, "sums_file", None):
            env["MAPCHECK_SUMS"] = px(self.sums_file)
        if getattr(self, "fb", None):
            env["MAPCHECK_FB"] = subprocess.run([SH, "-c", 'cd "$1" && echo "$(pwd)/$2"', "x", px(self.fb.parent),
                                                 self.fb.name], capture_output=True, text=True).stdout.strip()
        rep = self.usb / "map_check_report.txt"
        if rep.exists():
            rep.unlink()
        # 300 s: the file check's forgebox stand-in starts Python once per piece, slow on a busy Windows box
        out = subprocess.run([SH, px(RUN), px(self.usb)], capture_output=True, text=True, timeout=300, env=env)
        assert out.returncode == 0, out.stderr
        text = rep.read_text(encoding="utf-8")
        self.screen = out.stdout.strip().splitlines()[-1]
        self.progress = (self.tmp / "forge_progress").read_text(encoding="utf-8").strip()
        verdict = [l for l in text.splitlines() if l.startswith("VERDICT: ")]
        assert len(verdict) == 1, text
        self.result = (self.tmp / "forge_result").read_text(encoding="utf-8").splitlines()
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
    assert set(re.findall(r"\brm\s+(.*)", code)) == {'-f "$TMPD/mapcheck_vl.txt"', '-f "$TMPD/mapcheck_ls.txt"',
                                                       '-f "$TMPD/mapcheck_slog.txt" "$TMPD/mapcheck_slognav.txt"'}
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
    assert sorted(p.name for p in unit.tmp.iterdir()) == ["forge_progress", "forge_result"]
    assert unit.result == ["ok", "READY: use 3.xx set", "Software 3.43.", "Map: North America 2012",
                           "Details: map_check_report.txt"]
    # every pack of the 2012 map, the terrain and the satellite is checked, and all are OK
    for r, d, f, s, disc in TABLE:
        if r in ("N311", "T", "SAT"):
            assert "  %s: OK\n" % d in text
    assert "_6_24_0" not in text and "fix:" not in text
    assert "satellite view (optional): installed" in text


@needs_shell
@pytest.mark.parametrize("size,want", [
    (SW476, "READY: use the 4.xx set (this PCM runs software 4.76)"),
    (SW476_ARB, "READY: use the 4.xx set (this PCM runs software 4.76 (Arabic release))"),
    (SW247, "READY: use the 3.xx set (this PCM runs software 2.47), then the zoom add-on"),
    (SW473, "READY (emulator only): use the 4.xx set (this PCM runs software 4.73)."),
    (15000000, "NOT TESTED: software 3.43, PCM3Reload 15000000 bytes. "),
])
def test_software_decides_the_set(unit, size, want):
    unit.software(size)
    assert unit.run()[1].startswith(want)


@needs_shell
@pytest.mark.parametrize("release, want", [
    ("V3.43", "READY: use the 3.xx set (this PCM runs software 3.43)."),
    ("V4.76", "READY: use the 4.xx set (this PCM runs software 4.76)."),
    ("V2.47", "READY: use the 3.xx set (this PCM runs software 2.47), then the zoom add-on"),
    ("V4.73", "READY (emulator only): use the 4.xx set (this PCM runs software 4.73)."),
    ("V4.63", "NOT TESTED: software 4.63. "),
    ("V1.35", "NOT TESTED: software 1.35. "),
])
def test_update_history_decides_when_the_program_cannot_be_listed(unit, release, want):
    """A real 4.76 unit (958.2, 2026-12-10) listed no PCM3Reload at either path; its
    update history named the release."""
    unit.exe.unlink()
    (unit.uh / "release.cfg").write_text(RELEASE_CFG.replace("V3.43", release), encoding="utf-8", newline="\n")
    text, verdict = unit.run()[:2]
    assert verdict.startswith(want)
    assert "(from the update history)" in text
    assert "PCM3Reload: not listed" in text


@needs_shell
def test_a_listed_program_of_unknown_size_is_not_overruled_by_the_update_history(unit):
    unit.software(12345678)
    assert unit.run()[1].startswith("NOT TESTED: software 3.43, PCM3Reload 12345678 bytes.")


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
def test_other_software_is_checked_and_named(unit):
    """Any software is checked; only 3.43 / 4.76 (and 2.47 / 4.73 in the emulator) are tested."""
    unit.exe.unlink()
    cfg = unit.uh / "release.cfg"
    cfg.write_text(RELEASE_CFG.replace("V3.43", "V4.63"), encoding="utf-8", newline="\n")
    text, verdict = unit.run()
    assert "the tested way is to update the PCM to 4.76 with Porsche's update disc first" in verdict
    assert "NOTE: the map sets are tested on software 3.43 and 4.76 (and 2.47 on one real unit, 4.73 in the emulator), not on 4.63." in text
    assert "current map: Porsche North America 2012" in text          # the drive is still checked
    assert unit.screen == "NOT TESTED: send the report"
    assert unit.result[:3] == ["notready", "NOT TESTED", "No map set is tested on this software."]
    cfg.write_text(RELEASE_CFG.replace("V3.43", "V1.35"), encoding="utf-8", newline="\n")
    verdict = unit.run()[1]
    assert "neither is known to work on this software" in verdict and "nearest" not in verdict
    assert "Porsche's update disc takes this unit (PCME01XX0920) to software 2.47" in verdict
    assert unit.result[3] == "Porsche's disc takes it to 2.47."
    (unit.uh / "versioninfolist").write_bytes(VERSIONINFOLIST.replace(b"PCME01XX0920", b"PCMG01XX0829"))
    verdict = unit.run()[1]
    assert "This unit (PCMG01XX0829) is a 2008 unit: Porsche's update discs stop at 1.35 for it." in verdict


@needs_shell
def test_247_is_ready_for_the_3xx_set(unit):
    """2.47: the 3.xx set and the zoom add-on run on one real 2.47 unit (installed while it ran 3.43)."""
    unit.software(SW247)
    text, verdict = unit.run()
    assert "NOTE: software 2.47: the 3.xx set and the zoom add-on run on one real 2.47 unit" in text
    assert "to 3.43" not in text            # the stick route to 3.43 stays off the web app for now
    assert unit.screen == "READY: 3.xx set (2.47)"
    assert unit.result[:3] == ["ok", "READY: 3.xx set (2.47)", "Software 2.47: one real unit tested."]
    unit.v6("3", two_file=True)
    # like 3.43, the two-file set needs the zoom add-on (on 2.47: experimental, one real unit)
    assert unit.run()[1] == ("ZOOM ADD-ON NEEDED: the 6.24 update (3.xx set) is installed, but the zoom add-on "
                             "(experimental on 2.47) is not installed, so the map is blank when zoomed out. See the Maps tab.")
    unit.gd2map(log=GD2MAP_WORKING)
    assert unit.run()[1] == "UP TO DATE: the 6.24 update (3.xx set) is installed."


@needs_shell
@pytest.mark.parametrize("how", ["size", "history"])
def test_473_is_ready_for_the_4xx_set_in_the_emulator_only(unit, how):
    """4.73: the 4.xx set installed and worked in an emulator of a 4.73 unit (discs and USB stick)."""
    unit.drop("N311")
    unit.porsche("N314")
    if how == "size":
        unit.software(SW473)
    else:
        unit.exe.unlink()
        (unit.uh / "release.cfg").write_text(RELEASE_CFG.replace("V3.43", "V4.73"), encoding="utf-8", newline="\n")
    text, verdict = unit.run()
    assert verdict.startswith("READY (emulator only): use the 4.xx set (this PCM runs software 4.73).")
    assert "Updating to 4.76 first with Porsche's update disc is the tested way." in verdict
    assert "NOTE: on software 4.73 the 4.xx set is tested in the emulator only" in text
    assert unit.screen == "READY: 4.xx set (4.73, untested)"
    assert unit.result[:4] == ["ok", "READY: 4.xx set (4.73)", "Software 4.73: emulator-tested only.",
                               "Map: North America 2015"]
    for usb in (False, True):
        unit.v6("4", usb=usb)
        assert unit.run()[1] == "UP TO DATE: the 6.24 update (4.xx set) is installed."
        assert unit.result[:2] == ["ok", "UP TO DATE"]


@needs_shell
@pytest.mark.parametrize("cva",[None, b"EUR"])
def test_other_region_is_not_ready(unit, cva):
    f = unit.hbp / "CVALUE0002032d.CVA"
    f.unlink()
    if cva:
        f.write_bytes(cva)
    assert unit.run()[1].startswith("NOT READY: the map region is not North America")


@needs_shell
def test_missing_terrain_is_not_ready(unit):
    shutil.rmtree(unit.pkgdb / "Terrain_NA_4_0_2B")
    text, verdict = unit.run()
    assert verdict.startswith("NOT READY: Porsche's terrain data is missing")
    assert "Terrain_NA_4_0_2 A/B/C): MISSING" in text
    assert "  Terrain_NA_4_0_2B: MISSING\n    fix: install the Porsche terrain discs (disc 1 of 2)\n" in text
    assert "The terrain discs install from disc 1" in text
    assert "A restore set installs from its disc 1" not in text
    # on 4.76 the 2015 restore set brings it back; terrain C sits on other discs
    unit.software(SW476)
    shutil.rmtree(unit.pkgdb / "Terrain_NA_4_0_2C")
    text = unit.run()[0]
    assert "  Terrain_NA_4_0_2B: MISSING\n    fix: install the Porsche terrain discs (disc 1 of 2)\n" in text
    assert "  Terrain_NA_4_0_2C: MISSING\n    fix: install the Porsche terrain discs (disc 2 of 2)\n" in text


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
    assert verdict.startswith("WRONG SET: the 4.xx set is installed on software 3.43. On 3.43 it works")
    assert unit.screen == "WRONG SET: see the Maps tab"


@needs_shell
def test_status_screen_lines_fit(unit):
    """forge_splash cuts the label at about 37 characters next to 'n/m  m:ss'."""
    text = RUN.read_text(encoding="utf-8")
    lines = re.findall(r'^\s*S="([^"]*)"', text, re.M)
    assert len(lines) >= 14
    for s in lines:
        assert len(s.replace("$FAM", "4").replace("$SET", "4")) <= 36, s

    def worst(s):
        for k, v in (("${MAP#Porsche }", "North America 2015"), ("$SW", "4.76 (Arabic release)"),
                     ("$FAM", "4"), ("$SET", "4"), ("$T", "4.76"), ("$V6", "4"), ("$BADU", "12"), ("$BADP", "12"),
                     ("$PW", "packs"), ("$AR", "are"), ("$FDAM", "52"), ("$FW", "files")):
            s = s.replace(k, v)
        assert "$" not in s, s
        return len(s)

    # status screen v3 result: headline <= 23 characters, text lines <= 40
    heads = re.findall(r'\bH="([^"]*)"', text)
    texts = re.findall(r'\bF[12]="([^"]*)"', text)
    assert len(heads) >= 5 and len(texts) >= 20
    for s in heads:
        assert worst(s) <= 23, s
    for s in texts:
        assert worst(s) <= 40, s


def test_pack_table_is_complete_and_well_formed():
    """The table in map_check.sh, built from the real sets (Porsche 2012/2015 as installed,
    the restore sets' media.json, our 6.24 sets' DVD and USB layouts, the satellite disc)."""
    rows = real_pack_table()
    assert all(len(r) == 5 for r in rows)
    per = {}
    for rel, folder, datafile, size, disc in rows:
        per.setdefault(rel, []).append(folder)
        assert size.isdigit() and int(size) > 0
        assert not datafile.endswith(".conf")
    assert {k: len(v) for k, v in per.items()} == {
        "N311": 11, "N314": 15, "T": 3, "SAT": 2, "U3": 5, "U3G": 6, "U4": 10, "SH": 10,
        "TE": 2, "E3": 5, "E4": 6, "ESH": 13}
    for rel, folders in per.items():
        assert len(set(folders)) == len(folders), rel
    discs = {"N311": 3, "N314": 5, "SAT": 1, "U3": 4, "U3G": 4, "U4": 4, "E3": 3, "E4": 3}
    for rel, folder, datafile, size, disc in rows:
        if rel == "T":
            assert disc in ("1", "2")
        elif rel == "SH":
            assert disc in ("5", "6")
        elif rel == "ESH":
            assert disc in ("4", "5", "6")
        elif rel == "TE":
            assert disc == "0"                 # not on our discs: Porsche's own Europe map
        else:
            assert 1 <= int(disc) <= discs[rel], (rel, folder, disc)
    # the 3.xx two-file set differs from the 3.xx set only in its GDB files
    u3 = {r[1]: r[2:] for r in rows if r[0] == "U3"}
    u3g = {r[1]: r[2:] for r in rows if r[0] == "U3G"}
    assert {k for k in u3g if u3g[k] != u3.get(k)} == {"GDB_NA_6_24_0", "GDB2_NA_6_24_0"}


@needs_shell
@pytest.mark.parametrize("fam,two_file,usb", [("3", False, False), ("3", True, False), ("3", True, True),
                                              ("4", False, False), ("4", False, True)])
def test_installed_update_with_every_pack_is_up_to_date(unit, fam, two_file, usb):
    unit.v6(fam, two_file=two_file, usb=usb)
    if fam == "4":
        unit.software(SW476)
    if two_file:
        unit.gd2map(log=GD2MAP_WORKING)
    text, verdict = unit.run()
    assert verdict == "UP TO DATE: the 6.24 update (%s.xx set) is installed." % fam
    rel = "U4" if fam == "4" else ("U3G" if two_file else "U3")
    for r, d, f, s, disc in TABLE:
        if r in (rel, "SH", "T", "SAT"):
            assert "  %s: OK\n" % d in text
    assert "fix:" not in text and "PCM31_NA_N311" not in text
    assert unit.result[:2] == ["ok", "UP TO DATE"]


GD2MAP_WORKING = [
    "gd2map: hook started",
    "41.2 gd2map-serve[123]: serving /mnt/nav/pkgdb/GDB_NA_6_24_0/AJ031_v36a.gdb: .gdb 0x7ffe15cc + .gd2 0x2ea1a12e",
    "58.9 gd2map-serve[123]: PCM3Reload (pid 77 thread 12) opens the .gdb through gd2map",
    "59.0 gd2map-serve[123]: size fix: GDB resource 0x8a1b2c0 (sp+0xc58, administrator 0x8a1b000): size 0x7ffe15cc -> 0xae9f36fa",
]


@needs_shell
@pytest.mark.parametrize("how,log,want,line", [
    ("none", None, "is not installed", "3.43 zoom add-on (gd2map): not installed"),
    ("off", GD2MAP_WORKING[:1] + ["gd2map: /HBpersistence/gd2map/off present, not started"], "is switched off",
     "installed, but switched off"),
    ("nohook", None, "is installed but not working this boot (the report says why)", "start-up line"),
    ("nolog", None, "is installed but not working this boot (the report says why)", "  this boot: no log, so it did not start"),
    ("failed", GD2MAP_WORKING[:3] + ["59.0 gd2map-serve[123]: size fix: PCM3Reload is not the 3.43 build (code at 0x1000 differs): nothing written"],
     "is installed but not working this boot (the report says why)", "  this boot: NOT working (PCM3Reload is not the 3.43 build"),
])
def test_two_file_3xx_set_on_343_needs_the_zoom_add_on(unit, how, log, want, line):
    unit.v6("3", two_file=True)
    if how != "none":
        unit.gd2map(off=how == "off", hook=how != "nohook", log=log)
    text, verdict = unit.run()
    assert verdict == ("ZOOM ADD-ON NEEDED: the 6.24 update (3.xx set) is installed, but the 3.43 zoom add-on %s, "
                       "so the map is blank when zoomed out. See the Maps tab." % want), text
    assert line in text
    assert unit.result[:2] == ["notready", "ZOOM ADD-ON NEEDED"]
    assert unit.screen == "ZOOM ADD-ON NEEDED: see the report"


@needs_shell
def test_zoom_add_on_working_or_waiting_for_the_map_is_up_to_date(unit):
    unit.v6("3", two_file=True)
    unit.gd2map(log=GD2MAP_WORKING)
    text, verdict = unit.run()
    assert verdict == "UP TO DATE: the 6.24 update (3.xx set) is installed."
    assert "3.43 zoom add-on (gd2map): installed and switched on\n  this boot: working (GDB resource" in text
    unit.gd2map(log=GD2MAP_WORKING[:2])
    text, verdict = unit.run()
    assert verdict == "UP TO DATE: the 6.24 update (3.xx set) is installed."
    assert "  this boot: running; the map has not opened its data yet" in text


@needs_shell
def test_single_file_3xx_set_needs_no_zoom_add_on(unit):
    unit.v6("3")
    text, verdict = unit.run()
    assert verdict == "UP TO DATE: the 6.24 update (3.xx set) is installed."
    assert "3.43 zoom add-on (gd2map): not installed" in text


@needs_shell
def test_zoom_add_on_on_476_is_a_warning(unit):
    unit.v6("4")
    unit.software(SW476)
    unit.gd2map(log=["gd2map: hook started"])
    text, verdict = unit.run()
    assert verdict == "UP TO DATE: the 6.24 update (4.xx set) is installed."
    assert "WARNING: the zoom add-on is built for software 3.43 and 2.47 only and must not be on this PCM." in text


@needs_shell
def test_the_check_only_reads_the_zoom_add_on(unit):
    unit.v6("3", two_file=True)
    unit.gd2map(log=GD2MAP_WORKING)
    before = unit.snapshot()
    log_before = (unit.t / "gd2map.log").read_bytes()
    unit.run()
    assert unit.snapshot() == before
    assert (unit.t / "gd2map.log").read_bytes() == log_before


@needs_shell
def test_stock_476_with_the_2015_map_is_ready(unit):
    unit.drop("N311")
    unit.porsche("N314")
    unit.software(SW476)
    text, verdict = unit.run()
    assert verdict.startswith("READY: use the 4.xx set")
    for r, d, f, s, disc in TABLE:
        if r in ("N314", "T", "SAT"):
            assert "  %s: OK\n" % d in text
    assert unit.result[:2] == ["ok", "READY: use 4.xx set"]


@needs_shell
def test_a_missing_porsche_pack_is_not_ready_and_names_its_disc(unit):
    shutil.rmtree(unit.pkgdb / "City_NA_4_4_1")
    text, verdict = unit.run()
    assert verdict.startswith("NOT READY: 1 pack of the Porsche map is missing or incomplete. "
                              "Install the Porsche 2012 restore set first, then the 3.xx set.")
    assert "  City_NA_4_4_1: MISSING\n    fix: install the Porsche 2012 restore set (disc 2 of 3)\n" in text
    assert unit.screen == "NOT READY: map packs missing"
    assert unit.result[:3] == ["notready", "NOT READY", "1 Porsche map pack is missing."]
    shutil.rmtree(unit.pkgdb / "SDS_NA_4_4_1")
    assert unit.run()[1].startswith("NOT READY: 2 packs of the Porsche map are missing or incomplete. ")
    assert unit.result[2] == "2 Porsche map packs are missing."


@needs_shell
def test_a_missing_update_pack_says_install_the_set_again(unit):
    unit.v6("4")
    unit.software(SW476)
    shutil.rmtree(unit.pkgdb / "LIT3_NA_6_24_0_D")
    (unit.pkgdb / "PCM31_NA_N324_SH_P2_6.24.6.pkg").unlink()
    text, verdict = unit.run()
    assert verdict.startswith("MAP PACKS MISSING: the 6.24 update (4.xx set) is installed, but 2 of its packs")
    assert "  LIT3_NA_6_24_0_D: MISSING\n    fix: install the 4.xx set again (disc 4 of 6, or its USB stick)\n" in text
    assert "  package file PCM31_NA_N324_SH_P2: MISSING\n    fix: install the 4.xx set again\n" in text
    assert unit.screen == "MAP PACKS MISSING: see the report"
    assert unit.result[:3] == ["notready", "MAP PACKS MISSING", "2 map packs missing or incomplete."]


@needs_shell
def test_a_file_of_the_wrong_size_is_incomplete(unit):
    unit.v6("3")
    row = [r for r in TABLE if r[0] == "SH" and r[1] == "XAC_NA_6_24_0_A"][0]
    (unit.pkgdb / row[1] / row[2]).write_bytes(b"\0" * 10)
    text, verdict = unit.run()
    assert "  XAC_NA_6_24_0_A: INCOMPLETE (%s has 10 bytes, should have %s)\n" % (row[2], row[3]) in text
    assert "    fix: install the 3.xx set again (disc 5 of 6, or its USB stick)\n" in text
    assert verdict.startswith("MAP PACKS MISSING: the 6.24 update (3.xx set) is installed, but 1 of its packs is missing")
    assert unit.result[2] == "1 map pack missing or incomplete."
    (unit.pkgdb / row[1] / row[2]).unlink()
    assert "  XAC_NA_6_24_0_A: INCOMPLETE (%s is not there)\n" % row[2] in unit.run()[0]


@needs_shell
def test_missing_satellite_is_still_ready(unit):
    shutil.rmtree(unit.pkgdb / "Satellite_World_1_0_4A")
    shutil.rmtree(unit.pkgdb / "Satellite_World_1_0_4B")
    (unit.pkgdb / "PCM31_World_0925_1.0.4.pkg").unlink()
    text, verdict = unit.run()
    assert verdict.startswith("READY: use the 3.xx set")
    assert "satellite view (optional): not installed. The satellite disc adds it." in text
    # package there, a folder gone: incomplete, but it does not block the update
    unit.satellite()
    shutil.rmtree(unit.pkgdb / "Satellite_World_1_0_4B")
    text, verdict = unit.run()
    assert verdict.startswith("READY: use the 3.xx set")
    assert "  Satellite_World_1_0_4B: MISSING\n    fix: install the satellite disc\n" in text
    assert "satellite view (optional): INCOMPLETE" in text


@needs_shell
@pytest.mark.parametrize("how", ["empty", "no_folder"])
def test_a_drive_without_maps_is_named_plainly(unit, how):
    for p in list(unit.pkgdb.iterdir()):
        shutil.rmtree(p) if p.is_dir() else p.unlink()
    if how == "no_folder":
        unit.pkgdb.rmdir()
        unit.navdev = unit.t / "hd0t79"          # the drive is there, its map folder is not
        unit.navdev.write_bytes(b"")
    unit.software(SW476)
    text, verdict = unit.run()
    assert verdict == ("NOT READY: no map is installed. Install the Porsche terrain discs first, then the 4.xx set. "
                       "(the Porsche 2015 restore set puts Porsche's own map back instead.)")
    assert unit.screen == "NOT READY: no map installed"
    assert "(no North America or Europe map package)" in text and "Only the Porsche terrain packs are checked" in text
    assert "  Terrain_NA_4_0_2A: MISSING\n    fix: install the Porsche terrain discs (disc 1 of 2)\n" in text


@needs_shell
def test_update_copied_without_terrain_did_not_finish(unit):
    """As after 'Error code 1023': the update's packages are on the drive, Porsche's terrain is not."""
    unit.v6("3")
    for x in "ABC":
        shutil.rmtree(unit.pkgdb / ("Terrain_NA_4_0_2" + x))
    text, verdict = unit.run()
    assert verdict.startswith("NOT READY: Porsche's terrain data is missing or incomplete, and the 6.24 update "
                              "cannot work without it. Install the Porsche terrain discs; after the restart the "
                              "3.xx set activates (tested on 3.43).")
    assert "    fix: install the Porsche terrain discs (disc 1 of 2)\n" in text
    assert unit.screen == "NOT READY: terrain data missing"


@needs_shell
def test_packages_of_two_maps_are_mixed(unit):
    unit.pkg("PCM31_NA_N324_3X_P1_6.24.6")
    text, verdict = unit.run()
    assert verdict.startswith("NOT READY: packages of two North America maps are installed.")
    assert "NOTE: packages of more than one North America map are installed." in text
    assert unit.screen == "NOT READY: two maps mixed"


@needs_shell
def test_only_the_shared_discs_installed_is_an_unfinished_update(unit):
    unit.v6("4")
    unit.software(SW476)
    for f in unit.pkgdb.glob("PCM31_NA_N324_4X*"):
        f.unlink()
    for r, d, f, s, disc in TABLE:
        if r == "U4" and (unit.pkgdb / d).exists():
            shutil.rmtree(unit.pkgdb / d)
    text, verdict = unit.run()
    assert "current map: 6.24 update (part of it)" in text
    assert verdict.startswith("MAP PACKS MISSING: the 6.24 update (4.xx set) is installed, but 13 of its packs")


def standin_commands(unit, mounted=True, slog_lines=10, df=True):
    """df / sloginfo as a real 4.76 answers them, ahead of the unit's own commands."""
    b = unit.t / "bin"
    b.mkdir()
    nav = unit.nav.as_posix()
    cmds = {
        "df": "" if not df else 'echo "Filesystem 1k-blocks Used Available Use% Mounted on"\n'
              + ('echo "/dev/hd0t79  51383902  22198603  29185299  44%%  %s/"\n' % nav if mounted else "echo \"/dev/fs0p0  1000  1000  0  100%  /\"\n"),
        "sloginfo": "".join('echo "Dec 10 16:%02d:00 3 19 0 hddmounter: mount /mnt/nav line %d"\necho "Dec 10 16:%02d:01 3 19 0 other line"\n'
                            % (i, i, i) for i in range(1, slog_lines + 1))
                    + 'echo "        wrapped part of a long line"\necho ""\n',   # the unit's log ends like this too
    }
    for name, body in cmds.items():
        f = b / name
        f.write_text("#!/bin/sh\n" + body, encoding="utf-8", newline="\n")
        f.chmod(0o755)
    unit.bin = b


@needs_shell
def test_nav_mount_state_is_recorded(unit):
    """Evidence for the 4.76 Error code 1038 question: is /mnt/nav mounted when the check runs."""
    standin_commands(unit)
    text, verdict = unit.run()
    lines = text.splitlines()
    assert "nav mount: mounted from /dev/hd0t79, writable" in lines
    assert "system log, newest line: Dec 10 16:10:01" in lines
    i = lines.index("system log, /mnt/nav (10 lines, the last 8):")
    assert lines[i + 1:i + 9] == ["  Dec 10 16:%02d:00 3 19 0 hddmounter: mount /mnt/nav line %d" % (n, n) for n in range(3, 11)]
    assert verdict.startswith("READY")


@needs_shell
def test_nav_not_mounted_is_recorded(unit):
    standin_commands(unit, mounted=False, slog_lines=0)
    text, verdict = unit.run()
    assert "nav mount: NOT mounted" in text.splitlines()
    assert "system log, /mnt/nav: no lines" in text.splitlines()
    assert "system log, newest line: none" in text.splitlines()


# ---- Europe (Porsche's Europe map, PCM31_ECE_* packages) ----

def europe(unit, sw=SW476, level="03D21035", region=None):
    """Porsche's 2010 Europe map instead of the North America one: ECE packages, the Europe terrain,
    the Europe activation level in the update history, no North America terrain."""
    unit.drop("N311")
    unit.drop("T")
    for p in range(1, 6):
        unit.pkg("PCM31_ECE_N110_1035_P%d_4.3.4" % p)
    unit.folders("TE")
    (unit.pkgdb / "City_GER_4_3_1").mkdir()
    vil = VERSIONINFOLIST.replace(b"NavDB_NA_SWID (active)\x00;05D21212", b"NavDB_ECE_SWID (active)\x00;" + level.encode())
    (unit.uh / "versioninfolist").write_bytes(vil)
    cva = unit.hbp / "CVALUE0002032d.CVA"
    if region is None:
        cva.unlink()
    else:
        cva.write_bytes(b"\n\x00\x9b\x94\x04\x00\x00\x00" + region + b"\x00")
    unit.software(sw)


def europe_update(unit, fam):
    """Our Europe 6.36 set over it: the old Europe packages go, the terrain stays."""
    for f in unit.pkgdb.glob("PCM31_ECE_*"):
        f.unlink()
    for p in range(1, 4):
        unit.pkg("PCM31_ECE_N636_%sX_P%d_6.36.%s" % (fam, p, "7" if fam == "4" else "6"))
        unit.pkg("PCM31_ECE_N636_SH_P%d_6.36.6" % p)
    unit.folders("E4" if fam == "4" else "E3")
    unit.folders("ESH")


@needs_shell
@pytest.mark.parametrize("sw,fam", [(SW476, "4"), (SW343, "3")])
def test_europe_factory_map_is_ready_for_the_europe_set(unit, sw, fam):
    europe(unit, sw=sw)
    before = unit.snapshot()
    text, verdict = unit.run()
    assert verdict.startswith("READY: the Europe %s.xx set fits this PCM" % fam), verdict
    assert "still in testing" in verdict
    assert unit.snapshot() == before
    assert "active map code (NavDB Europe): 03D21035 (level 03)" in text
    assert "NOTE: the map code is level 03; the Europe update is level 05." in text
    assert "map region: none" in text
    assert "current map: Porsche Europe" in text
    assert "Porsche Europe terrain data (Terrain_ECE_4_1_0 A/B): present" in text
    assert "  Terrain_ECE_4_1_0A/72_Europe.4_2.0.ATLAS: " in text
    assert "City_GER_4_3_1" in text                         # the pack folder list
    assert "Terrain_NA_4_0_2" not in text                   # no North America terrain check
    assert unit.result[:2] == ["ok", "READY: Europe %s.xx set" % fam]
    assert unit.screen == "READY: Europe %s.xx set" % fam


@needs_shell
def test_europe_terrain_of_another_version_is_not_ready(unit):
    europe(unit)
    unit.drop("TE")
    (unit.pkgdb / "Terrain_ECE_4_2_0A").mkdir()
    (unit.pkgdb / "Terrain_ECE_4_2_0A" / "72_Europe.4_2.0.ATLAS").write_bytes(b"\0" * 7)
    text, verdict = unit.run()
    assert verdict.startswith("NOT READY: Porsche's Europe terrain packs (Terrain_ECE_4_1_0 A and B) are missing")
    assert "  Terrain_ECE_4_2_0A/72_Europe.4_2.0.ATLAS: 7 bytes" in text
    assert "Terrain_ECE_4_1_0A: MISSING" in text
    assert unit.result[:3] == ["notready", "NOT READY", "The Europe terrain packs differ."]


@needs_shell
def test_europe_other_region_text_is_reported(unit):
    europe(unit, region=b"EUR")
    text, verdict = unit.run()
    assert "map region: other" in text and "map region file (text): " in text and "EUR" in text
    assert verdict.startswith("READY: the Europe 4.xx set")


@needs_shell
def test_europe_partition_too_small(unit):
    europe(unit)
    unit.navbytes = 30000000000
    assert unit.run()[1] == "NOT READY: the nav partition has 30000 MB, the Europe 4.xx set needs about 32100 MB."


@needs_shell
@pytest.mark.parametrize("sw,fam", [(SW476, "4"), (SW343, "3")])
def test_europe_update_installed_is_up_to_date_and_a_missing_pack_is_named(unit, sw, fam):
    europe(unit, sw=sw, level="05D22203")
    europe_update(unit, fam)
    text, verdict = unit.run()
    assert verdict == "UP TO DATE: the Europe 6.36 update (%s.xx set) is installed." % fam
    assert "NOTE: the map code is level" not in text
    assert "current map: Europe 6.36 update" in text
    shutil.rmtree(unit.pkgdb / "XAC_ECE_6_36_0_B")
    text, verdict = unit.run()
    assert verdict.startswith("MAP PACKS MISSING: the Europe 6.36 update (%s.xx set) is installed, but 1 of its packs is missing" % fam)
    assert "XAC_ECE_6_36_0_B: MISSING" in text
    assert "fix: install the Europe %s.xx set again (disc 5 of 6)" % fam in text


@needs_shell
def test_europe_3xx_set_on_476_is_the_wrong_set(unit):
    europe(unit, level="05D22203")
    europe_update(unit, "3")
    text, verdict = unit.run()
    assert verdict.startswith("WRONG SET: the Europe 3.xx set is installed, but this PCM runs software 4.76.")


def test_europe_pack_table_matches_the_built_sets():
    """The Europe rows: the 3.xx and 4.xx sets have the same shared packs, and each data file is a known size."""
    rows = [r for r in real_pack_table() if r[0] in ("TE", "E3", "E4", "ESH")]
    assert len([r for r in rows if r[0] == "ESH"]) == 13
    assert {r[1] for r in rows if r[0] == "E3"} == {"LIT_ECE_6_36_0_%s" % c for c in "ABCDE"}
    assert {r[4] for r in rows if r[0] == "ESH"} == {"4", "5", "6"}


@needs_shell
@pytest.mark.parametrize("sw,name", [(SW247, "2.47"), (SW473, "4.73")])
def test_europe_on_emulator_only_software_is_not_tested(unit, sw, name):
    europe(unit, sw=sw)
    assert unit.run()[1].startswith("NOT TESTED: software %s." % name)


@needs_shell
def test_nav_mount_unknown_when_df_gives_no_answer(unit):
    """df lives on the drive: on software 2.47 in the emulator it gave no answer, which is not "not mounted"."""
    standin_commands(unit, df=False)
    text = unit.run()[0]
    assert "nav mount: not known (df gave no answer); the map folder can be read" in text.splitlines()


# --- map files: the map installer's own check (three 100 KB pieces of each file)

def _load_make_pack_sums():
    import importlib.util
    spec = importlib.util.spec_from_file_location(
        "make_pack_sums", REPO / "tools" / "map-check" / "make_pack_sums.py")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


MPS = _load_make_pack_sums()

# the forgebox calls map_check.sh makes, off the PCM: md5sum [-s SKIP] [-n BYTES] FILE, date +%s
FB_STANDIN = r'''
import hashlib, os, sys, time
a = sys.argv[1:]
if a[:1] == ["date"]:
    print(int(time.time()))
    sys.exit(0)
if a[:1] != ["md5sum"]:
    sys.exit(2)
a, skip, n = a[1:], 0, None
if OLD and any(x in ("-s", "-n") for x in a):          # forgebox 1.0 takes no part of a file
    sys.stderr.write("md5sum: unknown option: s\nusage: md5sum|sha256sum [-c [-q]] [FILE...]\n")
    sys.exit(2)
while a and a[0] in ("-s", "-n"):
    if a[0] == "-s":
        skip = int(a[1])
    else:
        n = int(a[1])
    a = a[2:]
path = a[0]
data = b"" if path in ("/dev/null", "nul") or not os.path.exists(path) and path.endswith("null") else open(path, "rb").read()
part = data[skip:] if n is None else data[skip:skip + n]
print(hashlib.md5(part).hexdigest() + "  " + path)
'''


def with_forgebox(unit, old=False):
    """A forgebox stand-in for the check (old: one that takes no part of a file, as 1.0)."""
    px = lambda p: Path(p).as_posix()
    (unit.t / "fb.py").write_text("OLD = %r\n" % old + FB_STANDIN, encoding="utf-8")
    unit.fb = unit.t / "fb"
    unit.fb.write_text('#!/bin/sh\nexec "%s" -I -S "%s" "$@"\n' % (px(sys.executable), px(unit.t / "fb.py")),
                       encoding="utf-8", newline="\n")
    os.chmod(unit.fb, 0o755)


def unit_table(unit):
    return [tuple(l.split()) for l in unit.packs_file.read_text(encoding="utf-8").splitlines() if l.strip()]


def grow(unit, folder, size, seed=0):
    """Give a pack a data file of SIZE random bytes (more than the 100 KB pieces), the pack table along."""
    rows = unit_table(unit)
    datafile = [r for r in rows if r[1] == folder][0][2]
    (unit.pkgdb / folder / datafile).write_bytes(random.Random(seed).randbytes(size))
    rows = [(r, d, f, str(size) if d == folder else s, disc) for r, d, f, s, disc in rows]
    unit.packs_file.write_text("".join(" ".join(r) + "\n" for r in rows), encoding="utf-8", newline="\n")
    return datafile


def write_sums(unit):
    """MAPCHECK_SUMS as make_pack_sums.py makes it from the released files, which here are the
    files the stand-in unit holds now (a test damages them afterwards), or zero bytes."""
    groups = {}
    for r, d, f, s, disc in unit_table(unit):
        p = unit.pkgdb / d / f
        data = p.read_bytes() if p.is_file() and p.stat().st_size == int(s) else bytes(int(s))
        line = " ".join([d, f, s] + MPS.pieces(lambda off, n, b=data: b[off:off + n], len(data)))
        group = groups.setdefault(d, [])
        if line not in group:
            group.append(line)
    unit.sums_file = unit.t / "sums.txt"
    unit.sums_file.write_text("".join(l + "\n" for g in groups.values() for l in g), encoding="utf-8",
                              newline="\n")


def file_section(text):
    return text.split("map files (the map installer's own check", 1)[1].split("\nmap files: ", 1)[0] + "\n"


@needs_shell
def test_map_files_of_an_installed_update_are_checked_like_the_installer_does(unit):
    unit.v6("4")
    unit.software(SW476)
    grow(unit, "LIT3_NA_6_24_0_A", 300001, seed=1)     # odd size: the middle piece starts at size // 2
    grow(unit, "GDB_NA_6_24_0", 250000, seed=2)
    write_sums(unit)
    with_forgebox(unit)
    before = unit.snapshot()
    text, verdict = unit.run()
    assert verdict == "UP TO DATE: the 6.24 update (4.xx set) is installed."
    assert unit.snapshot() == before
    sec = file_section(text)
    n = 0
    for r, d, f, s, disc in unit_table(unit):
        if r in ("U4", "SH", "T", "SAT"):
            assert "  %s/%s: OK\n" % (d, f) in sec
            n += 1
    m = re.search(r"\nmap files: (\d+) checked, (\d+) OK, 0 damaged, 0 not readable; 0 incomplete \(in \d+ s\)\n", text)
    assert m and m.group(1) == m.group(2) == str(n) == "25", text
    assert "map installer checkpoints: none\n" in text
    assert "_4_4_1" not in sec                         # the 2012 map is gone: its folders are not there


@needs_shell
def test_a_damaged_file_is_named_with_the_piece_that_differs(unit):
    unit.v6("4")
    unit.software(SW476)
    f = grow(unit, "LIT3_NA_6_24_0_A", 300001, seed=1)
    write_sums(unit)
    with_forgebox(unit)
    p = unit.pkgdb / "LIT3_NA_6_24_0_A" / f
    data = bytearray(p.read_bytes())
    data[150000 + 10] ^= 1                              # in the middle piece (from 300001 // 2)
    data[300001 - 102401:300001 - 1] = bytes(102400)    # the end piece, never written
    p.write_bytes(bytes(data))
    text, verdict = unit.run()
    mid = hashlib.md5(bytes(data[150000:150000 + 102400])).hexdigest()
    assert ("  LIT3_NA_6_24_0_A/%s: DAMAGED (it does not match the released file)\n"
            "    middle piece: MD5 %s\n"
            "    end piece: MD5 4c6426ac7ef186464ecbb0d81cbfcb1e, all zero bytes\n" % (f, mid)) in text
    assert "  LIT3_NA_6_24_0_A: OK\n" in text           # its size is right: the pack check passes it
    assert re.search(r"\nmap files: \d+ checked, \d+ OK, 1 damaged, 0 not readable; 0 incomplete", text)
    assert verdict.startswith("DAMAGED MAP FILES: 1 map file on the drive does not match the released files "
                              "(the report names them). The PCM's map installer stops an install with Error code "
                              "1036 (Data error)")
    assert verdict.endswith("Please send map_check_report.txt to the project before installing again.")
    assert unit.screen == "DAMAGED MAP FILES: see the report"
    assert unit.result == ["notready", "DAMAGED MAP FILES", "1 map file damaged (error 1036).",
                           "Send the report to the project.", "Details: map_check_report.txt"]
    # a second one, under 100 KB: the installer hashes it whole
    small = [r for r in unit_table(unit) if r[1] == "TMC_NA_6_24_0"][0]
    sp = unit.pkgdb / small[1] / small[2]
    sp.write_bytes(b"\1" * int(small[3]))
    text, verdict = unit.run()
    assert ("  TMC_NA_6_24_0/%s: DAMAGED (it does not match the released file)\n    whole file: MD5 %s\n"
            % (small[2], hashlib.md5(sp.read_bytes()).hexdigest())) in text
    assert verdict.startswith("DAMAGED MAP FILES: 2 map files on the drive do not match the released files")
    assert unit.result[2] == "2 map files damaged (error 1036)."


@needs_shell
def test_an_install_stopped_by_1036_is_checked_without_its_packages(unit):
    """As on a 4.76 after Error code 1036: the update's packs are on the drive, but none of its
    packages is registered, and Porsche's map went with the same-type packages ('Loading map')."""
    unit.v6("4")
    unit.software(SW476)
    f = grow(unit, "XAC_NA_6_24_0_A", 220000, seed=3)
    write_sums(unit)
    with_forgebox(unit)
    for pkg in unit.pkgdb.glob("PCM31_NA_*.pkg"):
        pkg.unlink()
    p = unit.pkgdb / "XAC_NA_6_24_0_A" / f
    data = bytearray(p.read_bytes())
    data[5] ^= 0xff
    p.write_bytes(bytes(data))
    text, verdict = unit.run()
    assert "(no North America or Europe map package)" in text
    assert "  XAC_NA_6_24_0_A/%s: DAMAGED (it does not match the released file)\n    start piece: MD5 " % f in text
    assert "  LIT3_NA_6_24_0_B/" in file_section(text)   # every pack folder there is checked
    assert verdict.startswith("DAMAGED MAP FILES: 1 map file")   # not "no map is installed"


@needs_shell
def test_marker_files_and_checkpoints_are_listed(unit):
    unit.v6("4")
    unit.software(SW476)
    write_sums(unit)
    with_forgebox(unit)
    city = [r for r in unit_table(unit) if r[1] == "City_NA_6_24_0"][0]
    (unit.pkgdb / city[1] / "lvm.unclean").write_text("x\n", encoding="utf-8")
    cps = unit.hbp / "lvm" / "checkpoints"
    cps.mkdir(parents=True)
    (cps / "hash_0x1A.checkpoint").write_bytes(b"x")
    text, verdict = unit.run()
    assert "  City_NA_6_24_0/%s: OK\n    also in the folder: lvm.unclean\n" % city[2] in text
    assert "map installer checkpoints: 1, of a copy it did not finish: hash_0x1A.checkpoint\n" in text
    assert verdict == "UP TO DATE: the 6.24 update (4.xx set) is installed."   # they alone change nothing
    (unit.pkgdb / city[1] / city[2]).write_bytes(b"\1" * int(city[3]))
    verdict = unit.run()[1]
    assert verdict.startswith("DAMAGED MAP FILES: 1 map file")
    assert verdict.endswith("The map installer also keeps 1 checkpoint file(s) of a copy it did not finish, "
                            "so a damaged file may be one it has not finished copying.")


@needs_shell
def test_a_pack_file_of_another_size_or_missing_is_incomplete_in_the_file_check(unit):
    unit.v6("3")
    write_sums(unit)
    with_forgebox(unit)
    row = [r for r in unit_table(unit) if r[0] == "SH" and r[1] == "XAC_NA_6_24_0_A"][0]
    (unit.pkgdb / row[1] / row[2]).write_bytes(b"\0" * 10)
    text = unit.run()[0]
    assert "  XAC_NA_6_24_0_A/%s: INCOMPLETE (10 bytes, not the size of a released file)\n" % row[2] in text
    assert re.search(r"\nmap files: \d+ checked, \d+ OK, 0 damaged, 0 not readable; 1 incomplete", text)
    (unit.pkgdb / row[1] / row[2]).unlink()
    assert "  XAC_NA_6_24_0_A/%s: INCOMPLETE (not there)\n" % row[2] in unit.run()[0]


@needs_shell
@pytest.mark.parametrize("fb", ["none", "old"])
def test_without_forgebox_1_1_the_file_check_is_skipped(unit, fb):
    unit.v6("4")
    unit.software(SW476)
    write_sums(unit)
    if fb == "old":
        with_forgebox(unit, old=True)
    text, verdict = unit.run()
    assert ("map files: not checked (the stick's forgebox cannot hash a part of a file: build the stick again)\n"
            in text)
    assert "map files (" not in text
    assert verdict == "UP TO DATE: the 6.24 update (4.xx set) is installed."


def real_sums_table():
    """The sums table embedded in map_check.sh: [(folder, datafile, size, start, middle, end)]."""
    text = RUN.read_text(encoding="utf-8")
    body = text.split("<<'SUMS'\n", 1)[1].split("\nSUMS\n", 1)[0]
    return [tuple(line.split()) for line in body.splitlines()]


def test_sums_table_covers_every_released_pack_file():
    """Made by tools/map-check/make_pack_sums.py from the released discs (the 6.24 sets, the 2012
    and 2015 restore sets, the terrain and satellite discs); the Europe sets are not released."""
    rows = real_sums_table()
    assert all(len(r) == 6 for r in rows) and len(rows) == 52
    released = {(d, f, s) for r, d, f, s, disc in real_pack_table()
                if r in ("N311", "N314", "T", "SAT", "U3", "U3G", "U4", "SH")}
    assert {r[:3] for r in rows} == released
    for d, f, s, a, b, c in rows:
        assert all(re.fullmatch(r"[0-9a-f]{32}", h) for h in (a, b, c)), d
        if int(s) <= 102400:
            assert a == b == c, d                       # hashed whole
    # the lines of one folder together: the check reads the table once
    order = [r[0] for r in rows]
    starts = [d for i, d in enumerate(order) if i == 0 or order[i - 1] != d]
    assert len(starts) == len(set(starts))
    assert [r[2] for r in rows if r[0] == "GDB_NA_6_24_0"] == ["2133257978", "2147358156"]
    # the 6.24 set's own pack definitions hold these pieces (check=qa,100,... of TMC and LABEL)
    assert ("TMC_NA_6_24_0", "kN203NAx01t01.db", "10115072", "6b0a002406e4bb42ec4f55d6bba9c4bc",
            "5b7bf65cce2f932ce413b7390381cac7", "61252a00b269919211d9f5d606efe29d") in rows
    assert ("LABEL_NA_6_24_0", "LABELdata.DB", "2048") + ("e2a09b032b493fb2f7f96098e4f97083",) * 3 in rows


def test_make_pack_sums_takes_the_installers_pieces(tmp_path, capsys):
    big = random.Random(5).randbytes(300001)
    small = random.Random(6).randbytes(2048)
    reader = lambda b: (lambda off, n: b[off:off + n])
    assert MPS.pieces(reader(small), len(small)) == [hashlib.md5(small).hexdigest()] * 3
    assert MPS.pieces(reader(big), len(big)) == [hashlib.md5(big[o:o + 102400]).hexdigest()
                                                 for o in (0, 150000, 300001 - 102401)]
    assert MPS.piece_offsets(102400) == [(0, 102400)] * 3
    assert MPS.piece_offsets(102401) == [(0, 102400), (51200, 102400), (0, 102400)]
    # a folder that holds pkgdb/ (a stick, a nav partition)
    d = tmp_path / "pkgdb" / "LABEL_NA_6_24_0"
    d.mkdir(parents=True)
    (d / "LABELdata.DB").write_bytes(small)
    assert MPS.main(["make_pack_sums.py", str(tmp_path)]) == 0
    out, err = capsys.readouterr()
    h = hashlib.md5(small).hexdigest()
    assert out == "LABEL_NA_6_24_0 LABELdata.DB 2048 %s %s %s\n" % (h, h, h)
    assert "not found: U4 LIT3_NA_6_24_0_A/AJ031Pa_L1.DB3 2146977792\n" in err
