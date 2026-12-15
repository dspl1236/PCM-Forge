"""The activation and diagnostic sticks' run.sh (payloads/), and the status screen they drive.

Both start the full-screen status screen (forge_splash3) the Toolkit sticks use, as a one-row
list ("Activation" / "Diagnostic"), and end it with a result the screen turns into its end page:
an activation stick ends on RESTART NEEDED (the screen shows the two steps) or FAILED, a
diagnostic stick on DONE. The behaviour tests run each script in a POSIX shell, with
/HBpersistence and the RAM folder moved to temporary folders.
"""
import subprocess
from pathlib import Path

import pytest

from test_map_check import SH, needs_shell

REPO = Path(__file__).resolve().parents[1]
PAYLOADS = REPO / "payloads"
TMPD_LINE = "TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs"


@pytest.mark.parametrize("name,row", [("run_activate.sh", "Activation"), ("run_diag.sh", "Diagnostic")])
def test_scripts_prefer_the_full_screen_status_screen(name, row):
    text = (PAYLOADS / name).read_text(encoding="utf-8")
    assert "for B in forge_splash3 forge_splash; do" in text
    assert 'echo "%s" > "${TMPD}/forge_modules"' % row in text
    # the list is written before the screen starts, as on a Toolkit stick
    assert text.index('> "${TMPD}/forge_modules"') < text.index('"${TMPD}/forge_splash" "${USBROOT}/lib/running.bin"')
    assert text.count(TMPD_LINE) == 1


def run_payload(tmp_path, name, stick_files=None, hbp_files=None, hbp=True):
    """Run payloads/<name> on a stand-in stick; returns (stick, hbp, tmpd)."""
    stick, tmpd, hbpdir = tmp_path / "stick", tmp_path / "tmpd", tmp_path / "hbp"
    stick.mkdir()
    tmpd.mkdir()
    if hbp:
        hbpdir.mkdir()
    for rel, data in (stick_files or {}).items():
        (stick / rel).write_bytes(data)
    for rel, data in (hbp_files or {}).items():
        (hbpdir / rel).write_bytes(data)
    text = (PAYLOADS / name).read_text(encoding="utf-8")
    text = text.replace(TMPD_LINE, "TMPD='%s'" % tmpd.as_posix())
    text = text.replace("/HBpersistence", hbpdir.as_posix())
    (stick / "run.sh").write_text(text, encoding="utf-8", newline="\n")
    subprocess.run([SH, (stick / "run.sh").as_posix(), stick.as_posix()], check=True, timeout=120,
                   capture_output=True)
    return stick, hbpdir, tmpd


def lines(path):
    return path.read_text(encoding="utf-8").splitlines()


@needs_shell
def test_activation_with_a_boot_logo_ends_on_restart_needed(tmp_path):
    new, old = b"N" * 364, b"O" * 336
    stick, hbp, tmpd = run_payload(
        tmp_path, "run_activate.sh",
        stick_files={"PagSWAct.002": new, "CustomBootscreen_086.bin": b"PNG86",
                     # a diagnostic run's pcm_ran.txt, left on a stick rebuilt with --from-backup
                     "pcm_ran.txt": b"PCM-Forge diag done\n"},
        hbp_files={"PagSWAct.002": old, "CustomBootscreen_057.bin": b"PNG57"})
    assert (hbp / "PagSWAct.002").read_bytes() == new
    assert (hbp / "PagSWAct.002.bak").read_bytes() == old
    assert (hbp / "CustomBootscreen_086.bin").read_bytes() == b"PNG86"
    assert (hbp / "DBGModeActive").exists()
    backups = list(stick.glob("PagSWAct_backup_*.002"))
    assert len(backups) == 1 and backups[0].read_bytes() == old
    assert (stick / "CustomBootscreen_057.bin.bak").read_bytes() == b"PNG57"
    assert lines(tmpd / "forge_modules") == ["Activation"]
    assert lines(tmpd / "forge_result")[:2] == ["restart", "ACTIVATION + BOOT LOGO SAVED"]
    assert lines(stick / "pcm_ran.txt") == ["PCM-Forge done"]


@needs_shell
def test_activation_only(tmp_path):
    stick, hbp, tmpd = run_payload(tmp_path, "run_activate.sh", stick_files={"PagSWAct.002": b"N" * 28})
    assert (hbp / "PagSWAct.002").read_bytes() == b"N" * 28
    assert lines(tmpd / "forge_result")[:2] == ["restart", "ACTIVATION SAVED"]
    assert lines(stick / "pcm_ran.txt") == ["PCM-Forge done"]


@needs_shell
def test_a_failed_copy_ends_on_failed_and_says_so_in_pcm_ran(tmp_path):
    # no /HBpersistence to copy into
    stick, _hbp, tmpd = run_payload(tmp_path, "run_activate.sh", stick_files={"PagSWAct.002": b"N" * 28}, hbp=False)
    res = lines(tmpd / "forge_result")
    assert res[:3] == ["fail", "NOT SAVED", "PagSWAct.002 could not be copied into the PCM."]
    assert all(len(l) <= 55 for l in res)
    assert lines(stick / "pcm_ran.txt") == [
        "PCM-Forge activation failed: PagSWAct.002 could not be copied into the PCM.", "PCM-Forge done"]


@needs_shell
def test_a_stick_with_nothing_to_write_fails(tmp_path):
    _stick, hbp, tmpd = run_payload(tmp_path, "run_activate.sh", hbp_files={"PagSWAct.002": b"O" * 28})
    assert lines(tmpd / "forge_result")[:3] == ["fail", "NOT SAVED", "There is no PagSWAct.002 on the stick."]
    assert (hbp / "PagSWAct.002").read_bytes() == b"O" * 28


@needs_shell
def test_diagnostic_ends_on_done_with_the_backup_saved(tmp_path):
    old = b"O" * 364
    stick, hbp, tmpd = run_payload(tmp_path, "run_diag.sh", hbp_files={"PagSWAct.002": old})
    assert (hbp / "PagSWAct.002").read_bytes() == old           # read-only
    logs = list(stick.glob("pcm_debug_*.log"))
    assert len(logs) == 1
    stamp = logs[0].name[len("pcm_debug_"):-len(".log")]
    assert (stick / ("PagSWAct_backup_%s.002" % stamp)).read_bytes() == old
    assert lines(tmpd / "forge_modules") == ["Diagnostic"]
    assert lines(tmpd / "forge_progress") == ["4/4 CAN / IOC probe"]
    res = lines(tmpd / "forge_result")
    assert res[:2] == ["ok", "REPORT SAVED"] and all(len(l) <= 55 for l in res)
    assert lines(stick / "pcm_ran.txt") == ["PCM-Forge diag done"]
