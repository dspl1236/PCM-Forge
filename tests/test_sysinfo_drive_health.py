"""System Info's drive health section (22) runs the PCM's own SMART reader.

readsmart lives in /HBbin on every PCM 3.1 version (1.35, 2.47, 3.43, 4.76); the old search
missed it, so the section never ran. The firmware runs it with no arguments (it opens /dev/hd0
itself), and so does System Info, with a time limit so a drive that doesn't answer can't hold up
the report. These run that block of sysinfo_dump.sh in a POSIX shell, with a stand-in readsmart.
"""
import os
import subprocess
from pathlib import Path

import pytest

from test_map_check import SH, needs_shell

REPO = Path(__file__).resolve().parents[1]
SCRIPT = REPO / "modules" / "sysinfo" / "scripts" / "sysinfo_dump.sh"
START, END = 'SMART=""', "ls -la /HBpersistence/HBProdSMARTData"


def block():
    text = SCRIPT.read_text(encoding="utf-8")
    i, j = text.index(START), text.index(END)
    return text[i:j]


def run(tmp_path, smart=None, drive=True, limit=None):
    """smart: the stand-in readsmart's body (None: no readsmart at all)."""
    tmpd, hb = tmp_path / "tmpd", tmp_path / "HBbin"
    tmpd.mkdir()
    hb.mkdir()
    hd0 = tmp_path / "hd0"
    if drive:
        hd0.write_text("", encoding="utf-8")
    code = block()
    assert "/HBbin/readsmart" in code and "/dev/hd0" in code
    code = code.replace("/HBbin/readsmart", (hb / "readsmart").as_posix())
    code = code.replace("[ -e /dev/hd0 ]", "[ -e %s ]" % hd0.as_posix())
    for gone in ("/mnt/data/tools/readsmart", "/usr/sbin/readsmart", "/proc/boot/readsmart"):
        code = code.replace(gone, (tmp_path / "none").as_posix())
    if limit:
        code = code.replace("-lt 20", "-lt %d" % limit).replace("-ge 20", "-ge %d" % limit)
    if smart is not None:
        (hb / "readsmart").write_text("#!/bin/sh\n" + smart + "\n", encoding="utf-8", newline="\n")
        os.chmod(hb / "readsmart", 0o755)
    log = tmp_path / "sysinfo.log"
    subprocess.run([SH, "-c", 'LOG="$1"; TMPD="$2"\n' + code, "sh", log.as_posix(), tmpd.as_posix()],
                   check=True, timeout=60)
    assert not (tmpd / ".forge_smart").exists()
    return log.read_text(encoding="utf-8") if log.exists() else ""


@needs_shell
def test_readsmart_is_run_with_no_arguments_and_its_report_kept(tmp_path):
    out = run(tmp_path, smart='echo "args=[$*]"; echo "Power-on Hours.................... 1234 hours"')
    assert "args=[]" in out
    assert "Power-on Hours.................... 1234 hours" in out


@needs_shell
def test_no_drive_says_so(tmp_path):
    out = run(tmp_path, smart='echo never', drive=False)
    assert "never" not in out
    assert "(no drive at /dev/hd0)" in out


@needs_shell
def test_no_readsmart_says_so(tmp_path):
    assert "(no readsmart on this build" in run(tmp_path)


@needs_shell
def test_a_drive_that_does_not_answer_does_not_hold_up_the_report(tmp_path):
    out = run(tmp_path, smart='echo started; sleep 30; echo late', limit=2)
    assert "started" in out and "late" not in out
    assert "(readsmart gave no answer in 20 s)" in out
