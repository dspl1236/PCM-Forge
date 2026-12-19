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


# --- forgebox smart (forgebox 1.2): any drive, SSDs too, with the drive's own logs

FB_START, FB_END = "# Our own reader as well", "\nesac\n"


def fb_block():
    text = SCRIPT.read_text(encoding="utf-8")
    i = text.index(FB_START)
    return text[i:text.index(FB_END, i) + len(FB_END)]


def run_fb(tmp_path, applets=True, drive=True, smart_rc=0, forgebox=True):
    """The forgebox smart block with a stand-in forgebox: its --list, timeout (runs the command) and smart."""
    dump, hd0 = tmp_path / "sysinfo_dump", tmp_path / "hd0"
    dump.mkdir()
    if drive:
        hd0.write_text("", encoding="utf-8")
    fb = tmp_path / "forgebox"
    listing = "  md5sum [-c [-q]] [FILE...]\\n" + ("  smart [-d DEVICE | -f DIR] [-o DIR]\\n" if applets else "") + \
              "  timeout [-k KILL_AFTER] SECONDS COMMAND [ARG...]\\n"
    fb.write_text("#!/bin/sh\n"
                  "case \"$1\" in\n"
                  "  --list) printf '" + listing + "';;\n"
                  "  timeout) shift 2; exec \"$@\";;\n"
                  "  smart) echo \"args=[$*]\"; echo \"drive: Test SSD 128GB, firmware T1.0\"; "
                  ": > \"$3/smart_identify.bin\"; exit " + str(smart_rc) + ";;\n"
                  "esac\n", encoding="utf-8", newline="\n")
    os.chmod(fb, 0o755)
    code = fb_block()
    assert "[ -e /dev/hd0 ]" in code
    code = code.replace("[ -e /dev/hd0 ]", "[ -e %s ]" % hd0.as_posix())
    log = tmp_path / "sysinfo.log"
    subprocess.run([SH, "-c", 'LOG="$1"; DUMPDIR="$2"; FB="$3"\n' + code, "sh", log.as_posix(), dump.as_posix(),
                    fb.as_posix() if forgebox else ":"], check=True, timeout=60)
    return (log.read_text(encoding="utf-8") if log.exists() else ""), dump


@needs_shell
def test_forgebox_smart_runs_with_a_time_limit_and_keeps_the_sectors(tmp_path):
    out, dump = run_fb(tmp_path)
    assert "  -- forgebox smart (any drive, with its error and self-test logs) --\n" in out
    assert "args=[smart -o %s]" % dump.as_posix() in out
    assert "drive: Test SSD 128GB, firmware T1.0" in out
    assert (dump / "smart_identify.bin").exists()
    assert "no full answer" not in out


@needs_shell
def test_forgebox_smart_without_an_answer_says_so(tmp_path):
    out, _ = run_fb(tmp_path, smart_rc=1)
    assert "(forgebox smart: no full answer from the drive)" in out


@needs_shell
@pytest.mark.parametrize("how", ["old forgebox", "no forgebox"])
def test_a_stick_without_forgebox_smart_says_build_it_again(tmp_path, how):
    out, dump = run_fb(tmp_path, applets=False, forgebox=(how == "old forgebox"))
    assert "(forgebox smart: not in this stick's forgebox; build the stick again for it)" in out
    assert "args=" not in out and not list(dump.iterdir())


@needs_shell
def test_forgebox_smart_with_no_drive_says_nothing(tmp_path):
    out, _ = run_fb(tmp_path, drive=False)
    assert out == ""


def test_forgebox_smart_is_called_only_to_read():
    code = fb_block()
    assert '"$FB" timeout 20 "$FB" smart -o "$DUMPDIR" < /dev/null' in code
    assert "smart -d" not in code and "-f " not in code
