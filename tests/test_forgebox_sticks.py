"""Every stick PCM-Forge builds carries forgebox (bin/forgebox), and its scripts use it.

forgebox (tools/sh4-toolchain/forgebox.c, shipped as core/bin/forgebox) holds the commands no
PCM 3.1 has. A stick's run.sh copies it to RAM and checks that it runs. The activation and
diagnostic run.sh use it themselves; the Toolkit run.sh hands it to the modules as $FORGEBOX.
The scripts call "$FB" APPLET, where FB is ":" (which does nothing) when the stick has no
forgebox or it does not run, so a stick without it works as before.

What it is used for:
- date: the names of the activation backup and of the reports. Without it they were all
  "nodate", so a second run overwrote the first run's backup of the car's own activation file.
- sync: the scripts' "sync" never ran (no PCM has it); now it writes the files out.
- md5sum: System Info's amplifier check had no checksum tool on a stock unit, and then it
  reported a MISMATCH it had not checked.

The behaviour tests run the scripts in a POSIX shell with a stand-in forgebox (a shell script).
"""
import json
import subprocess
import sys
from pathlib import Path

import pytest

from test_map_check import SH, needs_shell

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO))
import generate_codes as gc  # noqa: E402
HTML = REPO / "docs" / "index.html"
MANIFEST = REPO / "docs" / "app" / "manifest.json"
FORGEBOX = REPO / "core" / "bin" / "forgebox"
PAYLOADS = REPO / "payloads"
TMPD_LINE = "TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs"

# A stand-in forgebox. It writes each call to <itself>.calls; date +FORMAT counts up, so
# every run gets its own stamp (20261211_120000, 20261212_120000, ...).
FAKE_FB = b"""#!/bin/sh
echo "$*" >> "$0.calls"
case "$1" in
basename) echo "${2##*/}" ;;
date) case "$2" in
      +*) n=$(cat "$0.n" 2>/dev/null || echo 0); n=$((n + 1)); echo $n > "$0.n"; echo "2026121${n}_120000" ;;
      *) echo "Tue Dec 15 12:00:00 UTC 2026" ;;
      esac ;;
md5sum) shift; for f; do echo "$(cat "$f")  $f"; done ;;
esac
exit 0
"""
# one that is on the stick but does not run (as a build the unit could not load)
BROKEN_FB = b"#!/bin/sh\nexit 1\n"


def calls(fb):
    p = Path(str(fb) + ".calls")
    return p.read_text(encoding="utf-8").splitlines() if p.exists() else []


# --- the builders -------------------------------------------------------------------------

def test_forgebox_is_an_sh4_program():
    elf = FORGEBOX.read_bytes()
    assert elf[:4] == b"\x7fELF" and elf[5] == 1 and int.from_bytes(elf[18:20], "little") == 0x2a  # SH, LE


def test_the_web_app_puts_forgebox_on_every_stick():
    html = HTML.read_text(encoding="utf-8")
    # the activation and diagnostic sticks (USB Stick Builder tab)
    assert "GITHUB_RAW + '/bin/forgebox'" in html
    assert "binDir.getFileHandle('forgebox', {create:true})" in html
    # the Toolkit sticks
    build = html.split("async function tkBuild() {", 1)[1]
    assert "rawBase + 'core/bin/forgebox'" in build and "path: 'bin/forgebox'" in build
    assert json.loads(MANIFEST.read_text(encoding="utf-8"))["core_files"]["forgebox"] == "core/bin/forgebox"


def test_the_cli_and_the_offline_app_put_forgebox_on_the_stick(tmp_path):
    assert ("bin", "forgebox") in gc.STICK_ASSETS
    gc.write_usb(str(tmp_path), gc.RUN_DIAG, builder="test")
    assert (tmp_path / "bin" / "forgebox").read_bytes() == FORGEBOX.read_bytes()
    # the offline exe bundles it, and its build runs again when it changes
    assert "('core/bin/forgebox', 'core/bin')" in (REPO / "pcm_forge_offline.spec").read_text(encoding="utf-8")
    wf = (REPO / ".github" / "workflows" / "build-offline.yml").read_text(encoding="utf-8")
    assert wf.count('- "core/bin/forgebox"') == 2


# --- the activation and diagnostic sticks -------------------------------------------------

class Stick:
    """A stand-in stick, RAM folder and /HBpersistence; runs payloads/<name> on them."""

    def __init__(self, tmp_path, fb=FAKE_FB):
        self.stick, self.tmpd, self.hbp = (tmp_path / d for d in ("stick", "tmpd", "hbp"))
        for d in (self.stick, self.tmpd, self.hbp):
            d.mkdir()
        if fb is not None:
            (self.stick / "bin").mkdir()
            (self.stick / "bin" / "forgebox").write_bytes(fb)

    def run(self, name):
        text = (PAYLOADS / name).read_text(encoding="utf-8")
        assert text.count(TMPD_LINE) == 1
        text = text.replace(TMPD_LINE, "TMPD='%s'" % self.tmpd.as_posix())
        text = text.replace("/HBpersistence", self.hbp.as_posix())
        (self.stick / "run.sh").write_text(text, encoding="utf-8", newline="\n")
        subprocess.run([SH, (self.stick / "run.sh").as_posix(), self.stick.as_posix()], check=True,
                       timeout=120, capture_output=True)

    def names(self, pattern):
        return sorted(p.name for p in self.stick.glob(pattern))


@needs_shell
def test_each_activation_run_keeps_its_own_backup(tmp_path):
    s = Stick(tmp_path)
    (s.hbp / "PagSWAct.002").write_bytes(b"O" * 28)           # the car's own file
    (s.stick / "PagSWAct.002").write_bytes(b"N" * 56)
    s.run("run_activate.sh")
    s.run("run_activate.sh")                                   # plugged in again
    # the first backup still holds the car's own file; the second, what the first run wrote
    assert s.names("PagSWAct_backup_*.002") == ["PagSWAct_backup_20261211_120000.002",
                                                 "PagSWAct_backup_20261212_120000.002"]
    assert (s.stick / "PagSWAct_backup_20261211_120000.002").read_bytes() == b"O" * 28
    assert (s.stick / "PagSWAct_backup_20261212_120000.002").read_bytes() == b"N" * 56
    # run from its copy in RAM, after checking that it runs
    fb = s.tmpd / "forgebox"
    assert fb.read_bytes() == FAKE_FB
    assert calls(fb) == ["basename /x/ok", "date +%Y%m%d_%H%M%S"] * 2


@needs_shell
@pytest.mark.parametrize("fb", [None, BROKEN_FB], ids=["no forgebox", "forgebox does not run"])
def test_activation_without_a_working_forgebox_names_the_backup_nodate(tmp_path, fb):
    s = Stick(tmp_path, fb)
    (s.hbp / "PagSWAct.002").write_bytes(b"O" * 28)
    (s.stick / "PagSWAct.002").write_bytes(b"N" * 28)
    s.run("run_activate.sh")
    assert s.names("PagSWAct_backup_*.002") == ["PagSWAct_backup_nodate.002"]
    assert (s.hbp / "PagSWAct.002").read_bytes() == b"N" * 28    # the activation itself is unchanged


@needs_shell
def test_each_diagnostic_run_keeps_its_own_report(tmp_path):
    s = Stick(tmp_path)
    (s.hbp / "PagSWAct.002").write_bytes(b"O" * 28)
    s.run("run_diag.sh")
    s.run("run_diag.sh")
    assert s.names("pcm_debug_*.log") == ["pcm_debug_20261211_120000.log", "pcm_debug_20261212_120000.log"]
    assert s.names("pcm_dump_*") == ["pcm_dump_20261211_120000", "pcm_dump_20261212_120000"]
    assert s.names("PagSWAct_backup_*.002") == ["PagSWAct_backup_20261211_120000.002",
                                                 "PagSWAct_backup_20261212_120000.002"]
    assert (s.tmpd / "forge_result").read_text(encoding="utf-8").splitlines()[:2] == ["ok", "REPORT SAVED"]


@needs_shell
def test_diagnostic_without_forgebox_names_the_report_nodate(tmp_path):
    s = Stick(tmp_path, None)
    s.run("run_diag.sh")
    assert s.names("pcm_debug_*.log") == ["pcm_debug_nodate.log"]
    assert not (s.tmpd / "forgebox").exists()


# --- the Toolkit sticks -------------------------------------------------------------------

@pytest.fixture
def toolkit(monkeypatch):
    import test_toolkit_runsh as trs
    # a module that writes down the forgebox run.sh handed to it
    monkeypatch.setitem(trs.STANDIN, "fbenv", 'echo "FORGEBOX=[$FORGEBOX]" >> "$1/fbenv.txt"\n')
    return trs


@needs_shell
@pytest.mark.parametrize("fb,handed", [(FAKE_FB, True), (None, False), (BROKEN_FB, False)],
                         ids=["forgebox", "no forgebox", "forgebox does not run"])
def test_toolkit_run_sh_hands_forgebox_to_the_modules(tmp_path, toolkit, fb, handed):
    if toolkit.NODE is None:
        pytest.skip("node is not installed")
    files = {"bin/forgebox": fb} if fb is not None else {}
    ran, _args, _results, tmpd = toolkit.run_stick(tmp_path, ["map-check", "flash-backup"],
                                                   {"map_check.sh": "fbenv", "flash_backup.sh": "fbenv"},
                                                   stick_files=files)
    want = "FORGEBOX=[%s]" % ((tmpd / "forgebox").as_posix() if handed else "")
    assert (tmp_path / "stick" / "fbenv.txt").read_text(encoding="utf-8").splitlines() == [want, want]
    assert ran.splitlines()[-1] == "PCM-Forge Toolkit done"


# --- the modules --------------------------------------------------------------------------

@needs_shell
def test_usb_net_dates_its_log_and_syncs(tmp_path, monkeypatch):
    import test_usb_net_result as unr
    fb = tmp_path / "fb"
    fb.write_bytes(FAKE_FB)
    fb.chmod(0o755)
    monkeypatch.setenv("FORGEBOX", fb.as_posix())
    res, _ran = unr.run(tmp_path, "dhcp", iface="")
    assert res[-1] == "Details: pcm_usbnet_20261211_120000.txt"
    log = tmp_path / "usb" / "pcm_usbnet_20261211_120000.txt"
    assert log.read_text(encoding="utf-8").splitlines()[0] == \
        "PCM-Forge usb-net (universal) -- Tue Dec 15 12:00:00 UTC 2026"
    assert calls(fb)[-1] == "sync"


@needs_shell
def test_zoom_addon_syncs_what_it_wrote(tmp_path, monkeypatch):
    import test_zoom_addon as tz
    fb = tmp_path / "fb"
    fb.write_bytes(FAKE_FB)
    fb.chmod(0o755)
    monkeypatch.setenv("FORGEBOX", fb.as_posix())
    unit = tz.Unit(tmp_path / "unit")
    assert unit.run("install")[0] == "restart"
    assert calls(fb).count("sync") >= 2          # after the files went in, and with the report
    del_calls = len(calls(fb))
    assert unit.run("disable")[0] == "restart"
    assert calls(fb)[del_calls:].count("sync") >= 1


# System Info's amplifier check (section 17), run on its own
SYSINFO = REPO / "modules" / "sysinfo" / "scripts" / "sysinfo_dump.sh"


def amp_check(tmp_path, files, fb):
    """Run section 17 on a stand-in /HBpersistence holding `files` {name: text}; fb: forgebox or None."""
    hbp = tmp_path / "hbp"
    hbp.mkdir()
    for name, text in files.items():
        (hbp / name).write_text(text, encoding="utf-8", newline="\n")
    text = SYSINFO.read_text(encoding="utf-8")
    i = text.index('echo "--- 17. Audio / amplifier ---" >> "$LOG"')
    code = text[i:text.index("# === 18. VEHICLE DATA")]
    # no cksum on the unit (nor the host's /usr/bin/cksum)
    for c in ("/HBpersistence/QNXTools/cksum", "/mnt/data/tools/cksum", "/usr/bin/cksum"):
        assert c in code
        code = code.replace(c, (tmp_path / "none").as_posix())
    code = code.replace("/HBpersistence", hbp.as_posix())
    log = tmp_path / "sysinfo.log"
    if fb is None:
        fbpath = ":"
    else:
        fbpath = (tmp_path / "fb").as_posix()
        (tmp_path / "fb").write_bytes(fb)
        (tmp_path / "fb").chmod(0o755)
    subprocess.run([SH, "-c", 'LOG="$1"; FB="$2"\n' + code, "sh", log.as_posix(), fbpath],
                   check=True, timeout=60)
    return log.read_text(encoding="utf-8")


@needs_shell
def test_amp_check_compares_with_forgebox_md5sum(tmp_path):
    out = amp_check(tmp_path, {"audioAmpBOSE": "", "audiomixer.txt": "bose1",
                               "audiomixer_BOSE.txt": "bose1", "audiomixer_BURMESTER.txt": "burm1"}, FAKE_FB)
    assert "  [checksums (md5) -- active file should match one of the per-type files]" in out
    assert "    active mixer matches: BOSE" in out
    assert "    -> consistent: the live audio matches the flag." in out
    assert "    per-type sources are distinct (stock)." in out


@needs_shell
def test_amp_check_finds_a_real_mismatch(tmp_path):
    out = amp_check(tmp_path, {"audioAmpBURMESTER": "", "audiomixer.txt": "bose1",
                               "audiomixer_BOSE.txt": "bose1", "audiomixer_BURMESTER.txt": "burm1"}, FAKE_FB)
    assert "    active mixer matches: BOSE" in out
    assert "    *** MISMATCH: the flag and the live audio profile disagree." in out


@needs_shell
def test_amp_check_without_a_checksum_tool_says_so_rather_than_mismatch(tmp_path):
    out = amp_check(tmp_path, {"audioAmpBOSE": "", "audiomixer.txt": "bose1",
                               "audiomixer_BOSE.txt": "bose1"}, None)
    assert "    flag file says      : BOSE" in out
    assert "    not compared: no bin/forgebox on the stick, and the unit has no checksum tool" in out
    assert "MISMATCH" not in out and "[checksums" not in out
