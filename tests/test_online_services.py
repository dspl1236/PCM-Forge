"""online-services: the shipped binary matches the build online_run.sh names, the module
needs usb-net, and online_run.sh's every-boot install / remove touch only their own files and
their own debugTools.sh line (usb-net's line and a by-hand aha_hook.sh line survive).

The install / remove cases run online_run.sh in a POSIX shell against a temporary
/HBpersistence (FORGE_P / FORGE_TMP), with the PCM's own commands (ifconfig, route, df,
slay, pidin, sleep) replaced by stand-ins; skipped where no shell is installed."""
import hashlib
import json
import os
import re
import shutil
import subprocess
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parents[1]
MOD = REPO / "modules" / "online-services"
RUN = MOD / "scripts" / "online_run.sh"
BIN = MOD / "bin" / "aha_online"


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


def test_ver_names_the_shipped_binary():
    ver = re.search(r'^VER="[^"]*sha256:([0-9a-f]{12})"', RUN.read_text(encoding="utf-8"), re.M)
    assert ver, "online_run.sh has no VER=\"... sha256:<12 hex>\""
    want = hashlib.sha256(BIN.read_bytes()).hexdigest()[:12]
    assert ver.group(1) == want, "bin/aha_online changed: set VER in online_run.sh to sha256:" + want


def test_binary_is_sh4_elf():
    head = BIN.read_bytes()[:20]
    assert head[:4] == b"\x7fELF" and head[5] == 1          # little-endian
    assert int.from_bytes(head[18:20], "little") == 42        # EM_SH


def test_module_needs_usb_net_and_is_in_the_manifest():
    meta = json.loads((MOD / "module.json").read_text(encoding="utf-8"))
    assert meta["requires"] == ["usb-net"]
    assert [v["value"] for v in meta["options"]["mode"]["values"]] == ["install", "session", "remove"]
    for f in meta["files"]:
        assert (MOD / f["path"]).is_file(), f["path"]
    man = json.loads((REPO / "docs" / "app" / "manifest.json").read_text(encoding="utf-8"))
    entry = man["modules"]["online-services"]
    assert entry["requires"] == ["usb-net"]
    sizes = {f["path"]: f["size"] for f in entry["files"]}
    assert sizes.get("bin/aha_online") == BIN.stat().st_size, "run builder/generate_manifest.py"


def test_shipped_scripts_are_lf():
    for p in (MOD / "scripts").glob("*.sh"):
        assert b"\r\n" not in p.read_bytes(), p.name


# -- dry runs ------------------------------------------------------------------------------
# The PCM's commands, as shell functions defined before the script is sourced: functions win
# over PATH in every shell, where a PATH of stand-in files did not on every CI runner.
FAKES = {
    "ifconfig": "return 1",               # no adapter: the script logs a hint, nothing more
    "route": "return 0",
    "df": 'echo "Filesystem 1K-blocks Used Available"; echo "/dev/fs0p1 15104 5000 10104 34% /HBpersistence"',
    "slay": "return 0",
    "pidin": "return 0",
    "sleep": "return 0",
}
TMPD_LINE = "TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs"
# internet now: an address on en5 and a default route
ONLINE = {"ifconfig": '[ "$1" = en5 ] && echo "inet 10.42.0.2 netmask 0xffffff00"',
          "route": 'echo "default 10.42.0.1 UGS"'}
USB_NET_LINE = "[ -f /HBpersistence/forge_net.sh ] && /bin/ksh /HBpersistence/forge_net.sh > /dev/null 2>&1 &   # PCM-Forge usb-net"
FACTORY = "#!/bin/ksh\nsleep 40\nsloginfo -t > /dev/shmem/startup.slog\n"


@pytest.fixture
def car(tmp_path):
    p, t, usb = (tmp_path / d for d in ("HBpersistence", "shmem", "usb"))
    for d in (p, t, usb / "bin", usb / "scripts"):
        d.mkdir(parents=True)
    shutil.copy(BIN, usb / "bin" / "aha_online")
    shutil.copy(MOD / "scripts" / "aha_hook.sh", usb / "scripts" / "aha_hook.sh")
    # the status screen's files go to a test folder, not the shell's /tmp
    tmpd = tmp_path / "tmpd"
    tmpd.mkdir()
    text = RUN.read_text(encoding="utf-8")
    assert text.count(TMPD_LINE) == 1
    (usb / "scripts" / "online_run.sh").write_text(text.replace(TMPD_LINE, "TMPD='%s'" % tmpd.as_posix()),
                                                   encoding="utf-8", newline="\n")
    (p / "debugTools.sh").write_bytes((FACTORY + USB_NET_LINE + "\n").encode())

    def run(mode, rc=0, **fakes):
        pre = "".join("%s() { %s; }\n" % (k, v) for k, v in dict(FAKES, **fakes).items())
        env = dict(os.environ, FORGE_P=str(p), FORGE_TMP=str(t))
        script = (usb / "scripts" / "online_run.sh").as_posix()
        out = subprocess.run([SH, "-c", pre + '. "$0"', script, str(usb), mode],
                             capture_output=True, text=True, timeout=60, env=env)
        assert out.returncode == rc, out.stdout + out.stderr
        res = (tmpd / "forge_result").read_text(encoding="utf-8").splitlines()
        # the status screen: the word, a headline of at most 23 characters, lines of at most 40
        assert res[0] in ("ok", "session", "notready", "fail") and len(res) <= 5
        assert len(res[1]) <= 23 and all(len(x) <= 40 for x in res[2:]), res
        assert res[-1] == "Details: pcm_online.txt"
        run.result = res[:2]
        return (usb / "pcm_ran.txt").read_text().splitlines()[-1]
    return p, usb, run


def dt(p):
    return (p / "debugTools.sh").read_text()


@pytest.mark.skipif(SH is None, reason="no usable POSIX shell")
def test_install_reinstall_remove(car):
    p, usb, run = car
    assert run("install").startswith("online-services: installed for every boot")
    # usb-net's every-boot setup is not there (no forge_net.sh): no internet after a restart
    assert run.result == ["notready", "INSTALLED"]
    assert (p / "aha_online").read_bytes() == BIN.read_bytes()
    assert (p / "aha_hook.sh").is_file()
    assert (p / "debugTools.sh.aha-orig").read_text() == FACTORY + USB_NET_LINE + "\n"
    assert dt(p).count("aha_hook.sh") == 2          # one line: the test and the run
    assert USB_NET_LINE in dt(p)
    log = (usb / "pcm_online.txt").read_text()
    assert "no internet right now" in log and "usb-net Every boot is NOT set up" in log

    assert run("install").startswith("online-services: already installed (nothing changed)")
    assert run.result == ["notready", "ALREADY INSTALLED"]
    assert dt(p).count("aha_hook.sh") == 2

    assert run("remove").startswith("online-services: removed")
    assert run.result == ["ok", "REMOVED"]
    assert dt(p) == FACTORY + USB_NET_LINE + "\n"   # usb-net's line stays
    for f in ("aha_online", "aha_online.ver", "aha_hook.sh", "debugTools.sh.aha-orig"):
        assert not (p / f).exists(), f
    assert run("remove").startswith("online-services: not installed")
    assert run.result == ["ok", "NOTHING TO REMOVE"]


@pytest.mark.skipif(SH is None, reason="no usable POSIX shell")
def test_a_line_made_by_hand_is_kept_and_a_new_build_is_copied(car):
    p, usb, run = car
    hand = "/bin/ksh /HBpersistence/aha_hook.sh > /dev/null 2>&1 &   # aha_online: by hand"
    (p / "debugTools.sh").write_bytes((FACTORY + hand + "\n").encode())
    (p / "aha_online").write_bytes(b"an older build")
    assert run("install").startswith("online-services: installed")
    assert dt(p) == FACTORY + hand + "\n"           # no second line
    assert (p / "aha_online").read_bytes() == BIN.read_bytes()
    assert not (p / "debugTools.sh.aha-orig").exists()


@pytest.mark.skipif(SH is None, reason="no usable POSIX shell")
def test_session_writes_nothing_to_hbpersistence(car):
    p, usb, run = car
    before = sorted(x.name for x in p.iterdir())
    assert run("session").startswith("online-services: started from RAM; waiting for internet")
    assert run.result == ["notready", "WAITING FOR INTERNET"]
    assert sorted(x.name for x in p.iterdir()) == before
    assert (p.parent / "shmem" / "aha_online").read_bytes() == BIN.read_bytes()


@pytest.mark.skipif(SH is None, reason="no usable POSIX shell")
def test_install_refuses_when_hbpersistence_is_nearly_full(car):
    p, usb, run = car
    last = run("install", rc=1, df='echo "/dev/fs0p1 15104 14800 300 98% /HBpersistence"')
    assert last.startswith("online-services: FAILED: only 300 KB free")
    assert run.result == ["fail", "FAILED"]
    assert not (p / "aha_online").exists() and "aha_hook" not in dt(p)


@pytest.mark.skipif(SH is None, reason="no usable POSIX shell")
def test_with_internet_and_usb_net_every_boot_it_is_done(car):
    p, usb, run = car
    (p / "forge_net.sh").write_text("# usb-net every boot\n")
    assert run("install", **ONLINE) == "online-services: installed for every boot"
    assert run.result == ["ok", "INSTALLED"]
    assert run("session", **ONLINE).startswith("online-services: started from RAM: NAVI > POI")
    assert run.result == ["session", "STARTED"]


@pytest.mark.skipif(SH is None, reason="no usable POSIX shell")
def test_every_boot_without_internet_now_is_still_done(car):
    p, usb, run = car
    (p / "forge_net.sh").write_text("# usb-net every boot\n")
    assert "no internet right now" in run("install")
    assert run.result == ["ok", "INSTALLED"]


@pytest.mark.skipif(SH is None, reason="no usable POSIX shell")
def test_files_missing_from_the_stick_fail(car):
    p, usb, run = car
    (usb / "bin" / "aha_online").unlink()
    assert run("install", rc=1) == "online-services: FAILED: aha_online or aha_hook.sh not on the stick"
    assert run.result == ["fail", "FAILED"]
