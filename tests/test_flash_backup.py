"""flash_backup.sh tells the toolkit runner how it went. Before 1.2.1 it wrote no
forge_result, so the runner (and pcm_ran.txt, and the status screen's end page)
counted a failed copy as ok. These run the real script in a POSIX shell with a
stand-in flash device (FLASH_DEV), on the copy path without bin/fcopy."""
import subprocess
from pathlib import Path

from test_map_check import SH, needs_shell

REPO = Path(__file__).resolve().parents[1]
SCRIPT = REPO / "modules" / "flash-backup" / "scripts" / "flash_backup.sh"
FULL = 67108864
TMPD_LINE = "TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs"


def run(tmp_path, dev, hold_lock=False):
    stick = tmp_path / "stick"
    tmpd = tmp_path / "tmpd"
    stick.mkdir()
    tmpd.mkdir()
    text = SCRIPT.read_text(encoding="utf-8")
    assert text.count(TMPD_LINE) == 1
    script = tmp_path / "flash_backup.sh"
    script.write_text(text.replace(TMPD_LINE, "TMPD='%s'" % tmpd.as_posix()), encoding="utf-8", newline="\n")
    cmd = 'FLASH_DEV="$1" exec "$2" "$3" "$4"'
    if hold_lock:
        # the lock names this very process (exec keeps the pid): "another copy is running"
        cmd = 'echo $$ > "$5/.forge_flash_backup.pid"; ' + cmd
    r = subprocess.run([SH, "-c", cmd, "fb", dev, SH, script.as_posix(), stick.as_posix(), tmpd.as_posix()],
                       capture_output=True, timeout=300)
    res = tmpd / "forge_result"
    lines = res.read_text(encoding="utf-8").splitlines() if res.exists() else None
    log = (stick / "flash_backup.log").read_text(encoding="utf-8", errors="replace")
    return r.returncode, lines, log, stick


def check_limits(lines):
    # the status screen: a headline of at most 23 characters, lines of at most 40
    assert len(lines[1]) <= 23 and all(len(l) <= 40 for l in lines[2:])
    assert lines[-1] == "Details: flash_backup.log"


@needs_shell
def test_no_flash_device_is_a_failure(tmp_path):
    rc, lines, log, _ = run(tmp_path, (tmp_path / "nothing").as_posix())
    assert rc == 1 and "FAILED:" in log
    assert lines[:2] == ["fail", "FAILED"] and lines[2] == "The flash device was not found."
    check_limits(lines)


@needs_shell
def test_a_short_copy_is_a_failure(tmp_path):
    dev = tmp_path / "fs0"
    dev.write_bytes(b"\xff" * 1048576)
    rc, lines, log, stick = run(tmp_path, dev.as_posix())
    assert rc == 1 and "FAILED: the copy" in log
    assert lines[:3] == ["fail", "FAILED", "The copy is incomplete (stick full?)."]
    assert not (stick / "pcm_flash.bin").exists()
    check_limits(lines)


@needs_shell
def test_a_full_copy_is_ok(tmp_path):
    dev = tmp_path / "fs0"
    with open(dev, "wb") as f:
        f.truncate(FULL)
    rc, lines, log, stick = run(tmp_path, dev.as_posix())
    assert rc == 0 and "OK: pcm_flash.bin is %d bytes" % FULL in log
    assert lines[:2] == ["ok", "BACKUP SAVED"] and lines[2].startswith("pcm_flash.bin: 64 MB in ")
    assert (stick / "pcm_flash.bin").stat().st_size == FULL
    check_limits(lines)


@needs_shell
def test_a_second_copy_while_one_runs_is_not_ready(tmp_path):
    dev = tmp_path / "fs0"
    dev.write_bytes(b"\xff")
    rc, lines, log, stick = run(tmp_path, dev.as_posix(), hold_lock=True)
    assert rc == 0 and "already running" in log
    assert lines[:2] == ["notready", "ALREADY RUNNING"]
    assert not list(stick.glob("pcm_flash*.bin"))
    check_limits(lines)


def test_every_exit_reports_a_result():
    # every exit command (after result() is defined) has a result line just before it
    lines = SCRIPT.read_text(encoding="utf-8").splitlines()
    start = next(i for i, l in enumerate(lines) if l.startswith("result() {"))
    exits = [i for i, l in enumerate(lines) if i > start and l.strip().startswith("exit ")]
    assert len(exits) == 5
    for i in exits:
        assert any(l.strip().startswith("result ") for l in lines[i - 4:i]), lines[i - 4:i + 1]
