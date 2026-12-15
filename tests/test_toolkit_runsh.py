"""The run.sh the Toolkit builder writes, and the status screen v3 (forge_splash3) it drives.

The generator is tkGenerateRunSh in docs/index.html; tests/gen_toolkit_runsh.js runs it under node.
The behaviour tests run the generated script in a POSIX shell with stand-in module scripts and
check the protocol files the status screen reads (forge_modules, forge_result.<n>) and the
dependency rule: a module is not run when a module it requires failed or was not run; every
other module runs, whatever happened before it.
"""
import json
import os
import shutil
import subprocess
from pathlib import Path

import pytest

from test_map_check import SH, needs_shell

REPO = Path(__file__).resolve().parents[1]
HTML = REPO / "docs" / "index.html"
MANIFEST = REPO / "docs" / "app" / "manifest.json"
GEN = Path(__file__).with_name("gen_toolkit_runsh.js")
SPLASH = REPO / "core" / "bin" / "forge_splash3"
NODE = shutil.which("node")
needs_node = pytest.mark.skipif(NODE is None, reason="node is not installed")


def runsh(mods):
    out = subprocess.run([NODE, str(GEN), str(HTML), str(MANIFEST), ",".join(mods)],
                         capture_output=True, text=True, encoding="utf-8", check=True)
    return out.stdout


@needs_node
def test_module_list_numbers_and_requirements():
    text = runsh(["online-services", "map-check", "usb-net"])
    assert "\r" not in text and text.startswith("#!/bin/ksh\n")
    # run order puts a required module first; the list for the screen is written before it starts
    rows = text.split('{\n', 1)[1].split('} > "${TMPD}/forge_modules"', 1)[0]
    assert rows == '    echo "USB Ethernet"\n    echo "Online Services"\n    echo "Map Update Check"\n'
    assert text.index('> "${TMPD}/forge_modules"') < text.index('"${TMPD}/forge_splash" "${USBROOT}/lib/running.bin"')
    calls = [line for line in text.splitlines() if line.startswith("run_module ")]
    assert calls[0].startswith('run_module 1 "USB Ethernet" usb_net_run.sh "" ')
    assert calls[1] == 'run_module 2 "Online Services" online_run.sh "1" "install"'
    assert calls[2] == 'run_module 3 "Map Update Check" map_check.sh ""'
    assert 'TITLE_1="USB Ethernet"\nTITLE_2="Online Services"\nTITLE_3="Map Update Check"\n' in text
    # the full-screen status screen first, the old one only on a stick that has nothing else
    assert "for B in forge_splash3 forge_splash; do" in text


@needs_node
def test_a_required_module_that_is_not_selected_is_no_requirement():
    text = runsh(["online-services"])
    assert 'run_module 1 "Online Services" online_run.sh "" "install"' in text


def test_builder_ships_the_full_screen_status_screen():
    html = HTML.read_text(encoding="utf-8")
    build = html.split("async function tkBuild() {", 1)[1]
    assert "rawBase + 'core/bin/forge_splash3'" in build and "path: 'bin/forge_splash3'" in build
    man = json.loads(MANIFEST.read_text(encoding="utf-8"))
    assert man["core_files"]["forge_splash3"] == "core/bin/forge_splash3"
    elf = SPLASH.read_bytes()
    assert elf[:4] == b"\x7fELF" and elf[5] == 1 and int.from_bytes(elf[18:20], "little") == 0x2a  # SH, LE
    assert (REPO / "tools" / "sh4-toolchain" / "forge_splash3.c").exists()


STANDIN = {
    # writes its arguments and the result given by the test (or none)
    "ok": "",
    "fail": 'printf "fail\\nNo USB Ethernet adapter\\n" > "$T/forge_result"\n',
    "text": 'printf "ok\\nREADY: use 4.xx set\\nSoftware 4.76.\\n" > "$T/forge_result"\n',
}


def run_stick(tmp_path, mods, behaviour, missing=(), stick_files=None):
    """Run the generated run.sh on a stand-in stick. behaviour: script name -> STANDIN key;
    stick_files: more files on the stick, {path on the stick: bytes}."""
    stick = tmp_path / "stick"
    tmpd = tmp_path / "tmpd"
    (stick / "scripts").mkdir(parents=True)
    tmpd.mkdir()
    for rel, data in (stick_files or {}).items():
        (stick / rel).parent.mkdir(parents=True, exist_ok=True)
        (stick / rel).write_bytes(data)
    text = runsh(mods)
    line = "TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs"
    assert text.count(line) == 1
    text = text.replace(line, "TMPD='%s'" % tmpd.as_posix())
    (stick / "run.sh").write_text(text, encoding="utf-8", newline="\n")
    for script, kind in behaviour.items():
        if script in missing:
            continue
        body = 'T="%s"\necho "%s $*" >> "$1/args.txt"\n%s' % (tmpd.as_posix(), script, STANDIN[kind])
        (stick / "scripts" / script).write_text(body, encoding="utf-8", newline="\n")
    # run.sh starts each module with "ksh" (the PCM's shell); here a ksh that is the test's shell
    shim = tmp_path / "shim"
    shim.mkdir()
    (shim / "ksh").write_text('#!/bin/sh\nexec "%s" "$@"\n' % Path(SH).as_posix(), encoding="utf-8", newline="\n")
    (shim / "ksh").chmod(0o755)
    env = dict(os.environ, PATH=str(shim) + os.pathsep + os.environ.get("PATH", ""))
    subprocess.run([SH, "-c", 'export PATH="%s:$PATH"; "%s" "$1" "$2"' % (shim.as_posix(), Path(SH).as_posix()),
                    "run", (stick / "run.sh").as_posix(), stick.as_posix()], check=True, timeout=120,
                   capture_output=True, env=env)
    ran = (stick / "pcm_ran.txt").read_text(encoding="utf-8")
    args = (stick / "args.txt").read_text(encoding="utf-8") if (stick / "args.txt").exists() else ""
    results = {p.name: p.read_text(encoding="utf-8").splitlines() for p in sorted(tmpd.glob("forge_result.*"))}
    return ran, args, results, tmpd


@needs_node
@needs_shell
def test_failed_module_stops_only_the_modules_that_need_it(tmp_path):
    ran, args, results, tmpd = run_stick(
        tmp_path, ["usb-net", "online-services", "map-check"],
        {"usb_net_run.sh": "fail", "online_run.sh": "ok", "map_check.sh": "text"})
    assert ran.splitlines()[1:] == ["[1] USB Ethernet: fail", "[2] Online Services: not run (needs USB Ethernet)",
                                    "[3] Map Update Check: ok", "PCM-Forge Toolkit done"]
    assert "online_run.sh" not in args and "map_check.sh" in args
    assert results == {"forge_result.1": ["fail", "No USB Ethernet adapter"],
                       "forge_result.2": ["skip", "needs USB Ethernet"],
                       "forge_result.3": ["ok", "READY: use 4.xx set", "Software 4.76."]}
    assert (tmpd / "forge_modules").read_text().splitlines() == ["USB Ethernet", "Online Services", "Map Update Check"]
    assert not list(tmpd.glob("*.pid")) and (tmpd / "forge_done").exists()


@needs_node
@needs_shell
def test_every_module_runs_when_nothing_fails(tmp_path):
    ran, args, results, tmpd = run_stick(
        tmp_path, ["usb-net", "online-services", "map-check"],
        {"usb_net_run.sh": "ok", "online_run.sh": "ok", "map_check.sh": "ok"})
    assert ran.splitlines()[1:4] == ["[1] USB Ethernet: ok", "[2] Online Services: ok", "[3] Map Update Check: ok"]
    assert args.splitlines()[1].endswith("online_run.sh %s install" % (tmp_path / "stick").as_posix())
    assert results == {}  # no module wrote a result: the screen shows ok without text


@needs_node
@needs_shell
def test_a_script_missing_from_the_stick_fails_and_its_dependents_are_not_run(tmp_path):
    ran, args, results, tmpd = run_stick(
        tmp_path, ["usb-net", "online-services", "sysinfo"],
        {"usb_net_run.sh": "ok", "online_run.sh": "ok", "sysinfo_dump.sh": "ok"}, missing=("usb_net_run.sh",))
    assert results["forge_result.1"] == ["fail", "usb_net_run.sh is not on the stick"]
    assert results["forge_result.2"] == ["skip", "needs USB Ethernet"]
    assert "[3] System Info: ok" in ran
