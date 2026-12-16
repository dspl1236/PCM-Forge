"""zoom-addon: the 3.43 zoom add-on (gd2map) stick. The shipped binary matches the build
zoom_addon.sh names, and its install / update / switch off / switch on / remove touch only
/HBpersistence/gd2map and the one start-up line in /HBpersistence/hdd_ready.sh, in the layout
the Map Update Check reads.

Runs zoom_addon.sh in a POSIX shell against a temporary unit (ZOOM_* point it there), with the
PCM's own commands (df, pidin, sync) replaced by stand-ins; skipped where no shell is installed.
A stand-in cp refuses to write over an existing gd2map binary, as the real unit does while it
runs ("Resource busy")."""
import hashlib
import json
import re
import shutil
import subprocess
import os
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[1]
MOD = REPO / "modules" / "zoom-addon"
RUN = MOD / "scripts" / "zoom_addon.sh"
BIN = MOD / "bin" / "gd2map"
SW343, SW476, SW247 = 22876160, 24682496, 22863872
SW135 = 22000000      # any other PCM3Reload size
HOOK = "[ -f /HBpersistence/gd2map/run.sh ] && /proc/boot/ksh /HBpersistence/gd2map/run.sh # gd2map"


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
needs_shell = pytest.mark.skipif(SH is None, reason="no usable POSIX shell")


def test_ver_names_the_shipped_binary():
    ver = re.search(r'^VER="[^"]*sha256:([0-9a-f]{12})"', RUN.read_text(encoding="utf-8"), re.M)
    assert ver, "zoom_addon.sh has no VER=\"... sha256:<12 hex>\""
    want = hashlib.sha256(BIN.read_bytes()).hexdigest()[:12]
    assert ver.group(1) == want, "bin/gd2map changed: set VER in zoom_addon.sh to sha256:" + want


def test_binary_is_the_fix2_247_sh4_build():
    # fix2_247: the bench-proven 3.43 size fix (fix_bench2, md5 9c72d5ff...) with a build table
    # for 3.43 and 2.47; for 3.43 every check and address is the same as fix_bench2's
    data = BIN.read_bytes()
    assert data[:4] == b"\x7fELF" and data[5] == 1 and int.from_bytes(data[18:20], "little") == 42
    assert hashlib.md5(data).hexdigest() == "c7f43beb335db91216b6d84e6e37213b"


def test_module_and_manifest():
    meta = json.loads((MOD / "module.json").read_text(encoding="utf-8"))
    assert [v["value"] for v in meta["options"]["mode"]["values"]] == ["install", "disable", "enable", "remove"]
    assert meta["options"]["mode"]["default"] == "install"
    assert meta["run_script"] == "zoom_addon.sh" and meta["installs_to_flash"] is True
    for f in meta["files"]:
        assert (MOD / f["path"]).is_file(), f["path"]
    man = json.loads((REPO / "docs" / "app" / "manifest.json").read_text(encoding="utf-8"))
    entry = man["modules"]["zoom-addon"]
    sizes = {f["path"]: f["size"] for f in entry["files"]}
    for f in meta["files"] + [{"path": "module.json"}]:
        b = (MOD / f["path"]).read_bytes()
        if not f["path"].startswith("bin/"):
            b = b.replace(b"\r\n", b"\n")
        assert sizes.get(f["path"]) == len(b), f["path"] + ": update the manifest"
    assert entry["options"] == meta["options"]
    html = (REPO / "docs" / "index.html").read_text(encoding="utf-8")
    assert "'zoom-addon': 'Map Zoom Support'" in html


def test_shipped_scripts_are_lf_and_parse():
    for p in (MOD / "scripts").glob("*.sh"):
        assert b"\r\n" not in p.read_bytes(), p.name
        if SH:
            out = subprocess.run([SH, "-n", str(p)], capture_output=True, text=True, timeout=30)
            assert out.returncode == 0, p.name + out.stderr


def test_start_script_matches_what_the_map_check_reads():
    run = (MOD / "scripts" / "gd2map_run.sh").read_text(encoding="utf-8")
    assert "LOG=/dev/shmem/gd2map.log" in run and "/HBpersistence/gd2map/off" in run
    assert "rm -f $D/gd2map.old" in run          # an update's set-aside copy goes at the next boot
    check = (REPO / "modules" / "map-check" / "scripts" / "map_check.sh").read_text(encoding="utf-8")
    assert "'# gd2map$'" in check and "$GD/gd2map" in check and "$GD/off" in check


# -- dry runs ------------------------------------------------------------------------------
FAKES = {
    "df": 'echo "Filesystem 1K-blocks Used Available"; echo "/dev/fs0p1 15104 9609 5494 64% /HBpersistence"',
    "pidin": "return 0",
    "sync": "return 0",
    # the unit refuses to open a running binary for writing: never copy over gd2map itself
    "cp": 'for a; do last=$a; done; case "$last" in */gd2map/gd2map) [ -f "$last" ] && { echo "cp: Resource busy" >&2; return 1; };; esac; command cp "$@"',
}


class Unit:
    def __init__(self, tmp):
        self.t = Path(tmp)
        self.p, self.usb, self.nav, self.tmp = (self.t / d for d in ("HBpersistence", "usb", "nav", "tmp"))
        for d in (self.p, self.usb / "bin", self.usb / "scripts", self.tmp):
            d.mkdir(parents=True)
        shutil.copy(BIN, self.usb / "bin" / "gd2map")
        for s in ("zoom_addon.sh", "gd2map_run.sh", "gd2map_uninstall.sh"):
            shutil.copy(MOD / "scripts" / s, self.usb / "scripts" / s)
        self.exe = self.t / "PCM3Reload"
        self.software(SW343)
        self.split_gdb()

    def software(self, size):
        """size: the PCM3Reload file's size; None: the file cannot be listed (as on real units)."""
        if size is None:
            self.exe.unlink(missing_ok=True)
            return
        with open(self.exe, "wb") as f:
            f.truncate(size)

    def release(self, rel):
        """The update history's SystemReleaseID (None: no update history)."""
        uh = self.t / "UpdateHistory"
        uh.mkdir(exist_ok=True)
        if rel is None:
            (uh / "release.cfg").unlink(missing_ok=True)
        else:
            (uh / "release.cfg").write_text("VersionName=SystemReleaseID : Version=%s : Type=SYSTEM\n"
                                            "   VersionName=HeadunitReleaseID :   Version=0114181A : Type=SYSTEM\n" % rel)

    def split_gdb(self, on=True):
        for d, f in (("GDB_NA_6_24_0", "AJ031_v36a.gdb"), ("GDB2_NA_6_24_0", "AJ031_v36a.gd2")):
            path = self.nav / "pkgdb" / d / f
            if on:
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(b"x")
            elif path.exists():
                path.unlink()

    @property
    def d(self):
        return self.p / "gd2map"

    @property
    def hook(self):
        return self.p / "hdd_ready.sh"

    def run(self, mode, **fakes):
        pre = "".join("%s() { %s; }\n" % (k, v) for k, v in dict(FAKES, **fakes).items())
        env = dict(os.environ, ZOOM_P=str(self.p), ZOOM_NAV=str(self.nav), ZOOM_EXE=str(self.exe), ZOOM_UH=str(self.t / "UpdateHistory"),
                   ZOOM_TMP=str(self.tmp), ZOOM_LOG=str(self.tmp / "gd2map.log"))
        script = (self.usb / "scripts" / "zoom_addon.sh").as_posix()
        out = subprocess.run([SH, "-c", pre + '. "$0"', script, str(self.usb), mode],
                             capture_output=True, text=True, timeout=60, env=env)
        assert out.returncode == 0, out.stdout + out.stderr
        res = (self.tmp / "forge_result").read_text().splitlines()
        assert res[-1] == "Details: zoom_addon_report.txt"
        assert (self.usb / "zoom_addon_report.txt").is_file()
        return res[0], res[1]

    def snapshot(self):
        return {str(p.relative_to(self.p)): p.read_bytes() for p in self.p.rglob("*") if p.is_file()}


@pytest.fixture
def unit(tmp_path):
    return Unit(tmp_path)


@needs_shell
def test_install_on_a_clean_343(unit):
    assert unit.run("install") == ("restart", "ZOOM ADD-ON INSTALLED")
    assert (unit.d / "gd2map").read_bytes() == BIN.read_bytes()
    assert (unit.d / "run.sh").read_bytes() == (MOD / "scripts" / "gd2map_run.sh").read_bytes()
    assert (unit.d / "uninstall.sh").is_file() and (unit.d / "hook.created").is_file()
    assert (unit.d / "version").read_text().strip().endswith(hashlib.sha256(BIN.read_bytes()).hexdigest()[:12])
    lines = unit.hook.read_text().splitlines()
    assert lines[0] == "#!/bin/ksh" and lines[-1] == HOOK
    assert not (unit.d / "off").exists()
    # the same stick again: nothing changes
    before = unit.snapshot()
    assert unit.run("install") == ("restart", "ALREADY INSTALLED")
    assert unit.snapshot() == before
    # and while it runs
    assert unit.run("install", pidin='echo "  86053 /HBpersistence/gd2map/gd2map serve a b c"') == ("ok", "ALREADY INSTALLED")


@needs_shell
def test_install_keeps_an_existing_hdd_ready_and_remove_restores_it(unit):
    own = "#!/bin/ksh\necho mine > /dev/shmem/mine\n"
    unit.hook.write_text(own, newline="\n")
    assert unit.run("install")[1] == "ZOOM ADD-ON INSTALLED"
    assert unit.hook.read_text() == own + HOOK + "\n"
    assert (unit.d / "hdd_ready.sh.orig").read_text() == own
    assert unit.run("remove") == ("restart", "ZOOM ADD-ON REMOVED")
    assert unit.hook.read_text() == own
    assert not unit.d.exists()


@needs_shell
def test_remove_takes_out_a_hook_file_it_created(unit):
    unit.run("install")
    assert unit.run("remove") == ("restart", "ZOOM ADD-ON REMOVED")
    assert not unit.hook.exists() and not unit.d.exists()
    assert unit.run("remove") == ("ok", "NOT INSTALLED")


@needs_shell
def test_update_over_an_older_running_copy_sets_it_aside(unit):
    # Round 7 as on the bench: other binary, no version file, the old hook layout
    unit.d.mkdir()
    (unit.d / "gd2map").write_bytes(b"\x7fELF old build" * 100)
    (unit.d / "run.sh").write_text("#!/bin/ksh\necho old\n", newline="\n")
    (unit.d / "hook.created").write_text("created\n")
    unit.hook.write_text("#!/bin/ksh\n" + HOOK + "\n", newline="\n")
    assert unit.run("install") == ("restart", "ZOOM ADD-ON UPDATED")
    assert (unit.d / "gd2map").read_bytes() == BIN.read_bytes()
    assert (unit.d / "gd2map.old").read_bytes().startswith(b"\x7fELF old build")
    assert (unit.d / "run.sh").read_bytes() == (MOD / "scripts" / "gd2map_run.sh").read_bytes()
    assert unit.hook.read_text().count("# gd2map") == 1
    # a second update before the restart: the first set-aside copy may still be running
    (unit.d / "version").write_text("older\n")
    assert unit.run("install")[1] == "ZOOM ADD-ON UPDATED"
    assert (unit.d / "gd2map").read_bytes() == BIN.read_bytes()


@needs_shell
@pytest.mark.parametrize("size,head", [(SW476, "NOT NEEDED ON 4.xx"), (SW135, "NOT SOFTWARE 3.43")])
def test_refuses_other_software_and_writes_nothing(unit, size, head):
    unit.software(size)
    for mode in ("install", "disable", "enable"):
        assert unit.run(mode) == ("notready", head)
    assert unit.snapshot() == {}


@needs_shell
def test_real_unit_without_a_listable_pcm3reload_uses_the_update_history(unit):
    # the 3.43 bench unit (2026-12-12): /HBproject/PCM3Reload links to a file that is gone
    unit.software(None)
    unit.release("V3.43")
    assert unit.run("install") == ("restart", "ZOOM ADD-ON INSTALLED")
    assert "update history: V3.43" in (unit.usb / "zoom_addon_report.txt").read_text()
    assert (unit.d / "gd2map").read_bytes() == BIN.read_bytes()


@needs_shell
@pytest.mark.parametrize("rel,head", [("V4.76", "NOT NEEDED ON 4.xx"), ("V1.35", "NOT SOFTWARE 3.43"),
                                      (None, "NOT SOFTWARE 3.43")])
def test_update_history_of_other_software_is_refused(unit, rel, head):
    unit.software(None)
    unit.release(rel)
    for mode in ("install", "disable", "enable"):
        assert unit.run(mode) == ("notready", head)
    assert unit.snapshot() == {}


@needs_shell
@pytest.mark.parametrize("how", ["size", "update history"])
def test_installs_on_247_as_experimental(unit, how):
    # 2.47 (one real unit; this stick not yet on 2.47): by the program size, or on a real unit by the update history
    if how == "size":
        unit.software(SW247)
    else:
        unit.software(None)
        unit.release("V2.47")
    assert unit.run("install") == ("restart", "ZOOM ADD-ON INSTALLED")
    rep = (unit.usb / "zoom_addon_report.txt").read_text()
    assert "software: 2.47" in rep and "NOTE: software 2.47: the add-on works on one real 2.47 unit" in rep
    assert (unit.d / "gd2map").read_bytes() == BIN.read_bytes()
    assert unit.hook.read_text().splitlines()[-1] == HOOK
    assert unit.run("disable")[1] == "ZOOM ADD-ON SWITCHED OFF" and (unit.d / "off").exists()
    assert unit.run("remove")[1] == "ZOOM ADD-ON REMOVED" and not unit.d.exists()


@needs_shell
def test_remove_works_on_any_software(unit):
    unit.run("install")
    unit.software(SW476)
    assert unit.run("remove")[1] == "ZOOM ADD-ON REMOVED"
    assert not unit.d.exists() and not unit.hook.exists()


@needs_shell
def test_refuses_without_the_two_file_set(unit):
    unit.split_gdb(False)
    assert unit.run("install") == ("notready", "3.xx MAP SET NEEDED")
    assert unit.snapshot() == {}


@needs_shell
def test_switch_off_and_on(unit):
    assert unit.run("disable") == ("notready", "NOT INSTALLED")
    unit.run("install")
    assert unit.run("disable") == ("restart", "ZOOM ADD-ON SWITCHED OFF")
    assert (unit.d / "off").is_file()
    assert unit.run("enable") == ("restart", "ZOOM ADD-ON SWITCHED ON")
    assert not (unit.d / "off").exists()
    unit.run("disable")
    assert unit.run("install")[0] == "restart"      # install switches it back on too
    assert not (unit.d / "off").exists()


@needs_shell
def test_install_refuses_when_hbpersistence_is_nearly_full(unit):
    df = 'echo "Filesystem 1K-blocks Used Available"; echo "/dev/fs0p1 15104 14900 204 99% /HBpersistence"'
    assert unit.run("install", df=df) == ("fail", "FAILED")
    assert unit.snapshot() == {}


@needs_shell
def test_report_names_no_vin(unit):
    unit.run("install")
    text = (unit.usb / "zoom_addon_report.txt").read_text()
    assert not re.search(r"\b[A-HJ-NPR-Z0-9]{17}\b", text)
    assert "/vin" not in text.lower()
