"""Every toolkit module tells the runner how it went. The runner (tkGenerateRunSh)
reads the first line of $TMPD/forge_result after each module; a module that writes
none counts as "ok" on the status screen and in pcm_ran.txt, whatever happened, and
the modules that need it run anyway. Flash Backup, USB Ethernet, Online Services and
System Info wrote none before December 2026."""
import json
import subprocess
from pathlib import Path

import pytest

from test_map_check import SH, needs_shell

REPO = Path(__file__).resolve().parents[1]
MODULES = REPO / "modules"
SYSINFO = MODULES / "sysinfo" / "scripts" / "sysinfo_dump.sh"


def module_scripts():
    for mj in sorted(MODULES.glob("*/module.json")):
        meta = json.loads(mj.read_text(encoding="utf-8"))
        yield mj.parent.name, mj.parent / "scripts" / meta["run_script"]


@pytest.mark.parametrize("name, script", list(module_scripts()), ids=lambda v: str(v)[-30:])
def test_every_module_writes_a_result(name, script):
    assert '"$TMPD/forge_result"' in script.read_text(encoding="utf-8"), name


def sysinfo_tail(tmp_path, bk):
    """The end of sysinfo_dump.sh (its result), with BK as the backup step left it."""
    text = SYSINFO.read_text(encoding="utf-8")
    tail = text[text.index("# the result for the toolkit's status screen"):]
    tmpd = tmp_path / "tmpd"
    tmpd.mkdir()
    subprocess.run([SH, "-c", 'TMPD="$1"; BK="$2"\n' + tail, "sh", tmpd.as_posix(), bk], check=True, timeout=30)
    res = (tmpd / "forge_result").read_text(encoding="utf-8").splitlines()
    assert len(res[1]) <= 23 and all(len(x) <= 40 for x in res[2:]) and len(res) <= 5, res
    assert res[-1] == "Details: sysinfo.log"
    return res


@needs_shell
def test_sysinfo_saved(tmp_path):
    assert sysinfo_tail(tmp_path, "/fs/usb0/HBpersistence_backup")[:2] == ["ok", "REPORT SAVED"]


@needs_shell
def test_sysinfo_with_an_incomplete_backup_fails(tmp_path):
    # the backup step empties BK when the copy came up short (the stick is full)
    res = sysinfo_tail(tmp_path, "")
    assert res[:2] == ["fail", "BACKUP INCOMPLETE"]
    assert res[2].startswith("sysinfo.log is saved")


def test_sysinfo_empties_bk_only_for_an_incomplete_backup():
    text = SYSINFO.read_text(encoding="utf-8")
    assert text.count('BK=""') == 1
    before = text[:text.index('BK=""')]
    assert before.rstrip().endswith('rm -rf "$BK" 2>/dev/null;')
    assert "*** BACKUP INCOMPLETE" in before[-400:]
