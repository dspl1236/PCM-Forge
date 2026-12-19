"""The Read Stick tab: what a returned stick says. stickSummary (and the share
text) run here under node on made-up stick files, the way the browser runs them
on a picked folder. No real unit's data: the VIN is a dummy."""
import json
import os
import re
import shutil
import subprocess

import pytest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WEBAPP = os.path.join(ROOT, "docs", "index.html")
NODE = shutil.which("node")
needs_node = pytest.mark.skipif(NODE is None, reason="node not installed")

VIN = "WP1AA2A29ELA00000"
STAMP = "PCM-Forge stick\nbuilt: 2026-12-13 16:27 UTC\nbuilder: web (example.test)\nkind: toolkit\nmodules: %s\n"
MAP_REPORT = """PCM-Forge Map Update Check. The check only reads: no maps, settings or software were changed.
software: 4.76 (from the update history)
hardware ID: TESTHWID0000
current map: 6.24 update
VERDICT: UP TO DATE: the 6.24 update (4.xx set) is installed.
map check: done
"""
NAMES = {"map-check": "Map Update Check", "sysinfo": "System Info", "flash-backup": "Flash Backup",
         "usb-net": "USB Ethernet", "online-services": "Online Services", "zoom-addon": "Map Zoom Support"}


def html():
    with open(WEBAPP, encoding="utf-8") as f:
        return f.read()


def web_js():
    h = html()
    stamp = h[h.index("const STICK_STAMP_NAME"):h.index("// The activation / diagnostic stick's stamp")]
    start = h.index("// ===== Read Stick: what a returned stick says =====")
    end = h.index("// ===== end Read Stick (pure) =====")
    return stamp + "\n" + h[start:end]


def run(tmp_path, texts, entries=(), now=None, extra=None, paths=None):
    """stickSummary on {rel: text} + [(rel, size)]; the files in texts are listed too."""
    ents = [{"rel": k, "size": len(v)} for k, v in texts.items()] + [{"rel": r, "size": s} for r, s in entries]
    script = tmp_path / "rs.js"
    script.write_text("const location = {host: 'example.test'};\n" + web_js() + """
const a = JSON.parse(process.argv[2]);
const S = stickSummary(a.texts, a.entries, a.now, a.names);
process.stdout.write(JSON.stringify({S, share: stickShareText(S, a.extra || {}),
  root: a.paths ? stickRootOf(a.paths) : null}));
""", encoding="utf-8")
    arg = json.dumps({"texts": texts, "entries": ents, "now": now or {}, "names": NAMES,
                      "extra": extra, "paths": paths})
    r = subprocess.run([NODE, str(script), arg], capture_output=True, text=True, encoding="utf-8", check=True)
    return json.loads(r.stdout)


@needs_node
def test_a_finished_map_check_stick(tmp_path):
    out = run(tmp_path, {
        "pcm-forge-stick.txt": STAMP % "map-check 1.5.0",
        "pcm_ran.txt": "PCM-Forge Toolkit: map-check\n[1] Map Update Check: ok\nPCM-Forge Toolkit done\n",
        "map_check_report.txt": MAP_REPORT,
    }, now={"versions": {"map-check": "1.5.1"}, "generated": "2026-12-14"})
    S = out["S"]
    assert S["found"] and S["kind"] == "toolkit" and S["state"] == "done"
    assert S["items"] == [{"id": "map-check", "ver": "1.5.0"}]
    assert S["updates"] == [{"id": "map-check", "was": "1.5.0", "now": "1.5.1"}]
    m, = S["modules"]
    assert (m["title"], m["cls"]) == ("Map Update Check", "ok")
    assert m["report"]["verdict"] == "UP TO DATE: the 6.24 update (4.xx set) is installed."
    assert "software 4.76 (from the update history)" in m["report"]["lines"]
    assert m["report"]["problems"] == [] and S["private"] == []
    share = out["share"]
    assert "[1] Map Update Check: OK | UP TO DATE" in share and "map-check 1.5.0 -> 1.5.1" in share
    assert "TESTHWID" not in share


@needs_node
def test_a_map_check_that_found_a_damaged_map_file(tmp_path):
    report = MAP_REPORT.replace("current map: 6.24 update\n", (
        "current map: 6.24 update\n"
        "map files (the map installer's own check: three 100 KB pieces of each file, against the released file):\n"
        "  LIT3_NA_6_24_0_A/AJ031Pa_L1.DB3: OK\n"
        "  XAC_NA_6_24_0_A/kN203NAx01_0.db: DAMAGED (it does not match the released file)\n"
        "    middle piece: MD5 0123456789abcdef0123456789abcdef\n"
        "  PIT_NA_6_24_0/AJ031a.PIT: NOT READABLE (a read failed)\n"
        "map files: 3 checked, 1 OK, 1 damaged, 1 not readable; 0 incomplete (in 7 s)\n")).replace(
        "VERDICT: UP TO DATE: the 6.24 update (4.xx set) is installed.",
        "VERDICT: DAMAGED MAP FILES: 1 map file on the drive does not match the released files.")
    out = run(tmp_path, {"pcm-forge-stick.txt": STAMP % "map-check 1.8.0",
                         "pcm_ran.txt": "PCM-Forge Toolkit: map-check\n[1] Map Update Check: ok\nPCM-Forge Toolkit done\n",
                         "map_check_report.txt": report})
    m, = out["S"]["modules"]
    assert m["report"]["verdict"].startswith("DAMAGED MAP FILES: 1 map file")
    assert "map files: 3 checked, 1 OK, 1 damaged, 1 not readable; 0 incomplete (in 7 s)" in m["report"]["lines"]
    assert m["report"]["problems"] == [
        "XAC_NA_6_24_0_A/kN203NAx01_0.db is damaged: it does not match the released file "
        "(the PCM\u2019s installer stops on such a file with Error code 1036).",
        "PIT_NA_6_24_0/AJ031a.PIT could not be read."]


@needs_node
def test_a_stick_pulled_during_system_info(tmp_path):
    out = run(tmp_path, {
        "pcm-forge-stick.txt": STAMP % "flash-backup 1.2.0, sysinfo 3.4.1",
        "pcm_ran.txt": ("PCM-Forge Toolkit: flash-backup, sysinfo\n"
                        "  flash-backup: copying /dev/fs0 to pcm_flash.bin (64 MB)\n"
                        "  flash-backup: OK: pcm_flash.bin is 67108864 bytes in 70s.\n"
                        "[1] Flash Backup: ok\n  sysinfo: started\n  sysinfo: 1. Firmware\n  sysinfo: 3. Disk Space\n"),
        "flash_backup.log": "=== PCM-Forge Flash Backup ===\nOK: pcm_flash.bin is 67108864 bytes in 70s.\n",
        "sysinfo.log": "=== PCM-Forge System Info ===\n--- 1. Firmware ---\nx\n--- 2. Processes ---\n--- 3. Disk Space ---\n",
    }, entries=[("pcm_flash.bin", 67108864), ("sysinfo_dump/vin", 17)])
    S = out["S"]
    assert S["state"] == "stopped"
    fb, si = S["modules"]
    assert fb["cls"] == "ok" and fb["report"]["verdict"].startswith("OK: pcm_flash.bin")
    assert any("64 MB, the full size" in l for l in fb["report"]["lines"])
    assert si["cls"] == "stopped"
    assert any("section 3. Disk Space" in p for p in si["report"]["problems"])
    labels = [p["label"] for p in S["private"]]
    assert labels == ["pcm_flash.bin", "sysinfo.log", "sysinfo_dump/"]
    assert "did not finish" in out["share"]


@needs_node
def test_a_short_flash_copy_is_flagged(tmp_path):
    out = run(tmp_path, {
        "pcm-forge-stick.txt": STAMP % "flash-backup",
        "pcm_ran.txt": "PCM-Forge Toolkit: flash-backup\n[1] Flash Backup: ok\nPCM-Forge Toolkit done\n",
    }, entries=[("pcm_flash.bin", 1048576)])
    fb, = out["S"]["modules"]
    assert any("not 64 MB" in p for p in fb["report"]["problems"])


@needs_node
def test_a_module_failure_in_its_own_log_wins_over_the_runners_ok(tmp_path):
    # Flash Backup writes no result for the runner, so pcm_ran.txt says ok even when it failed.
    out = run(tmp_path, {
        "pcm-forge-stick.txt": STAMP % "flash-backup 1.2.0",
        "pcm_ran.txt": ("PCM-Forge Toolkit: flash-backup\n  flash-backup: FAILED: /dev/fs0 not found -- nothing copied\n"
                        "[1] Flash Backup: ok\nPCM-Forge Toolkit done\n"),
        "flash_backup.log": "=== PCM-Forge Flash Backup ===\nFAILED: /dev/fs0 not found -- nothing copied\n",
    })
    fb, = out["S"]["modules"]
    assert fb["cls"] == "fail"
    assert "[1] Flash Backup: FAILED | FAILED: /dev/fs0 not found" in out["share"]


@needs_node
def test_a_failed_module_and_the_one_that_needed_it(tmp_path):
    out = run(tmp_path, {
        "pcm-forge-stick.txt": STAMP % "usb-net 1.5.1, online-services 1.2.0",
        "pcm_ran.txt": ("PCM-Forge Toolkit: usb-net, online-services\n"
                        "usb-net: NO ADAPTER FOUND\n[1] USB Ethernet: fail\n"
                        "[2] Online Services: not run (needs USB Ethernet)\nPCM-Forge Toolkit done\n"),
    })
    a, b = out["S"]["modules"]
    assert (a["cls"], a["report"]["verdict"]) == ("fail", "NO ADAPTER FOUND")
    assert (b["cls"], b["res"]) == ("skip", "not run (needs USB Ethernet)")


@needs_node
def test_an_old_stick_without_versions_or_stamp(tmp_path):
    # built before the stamp carried versions: only "the toolkit has changed"
    out = run(tmp_path, {"pcm-forge-stick.txt": STAMP % "map-check",
                         "pcm_ran.txt": "PCM-Forge Toolkit: map-check\n[1] Map Update Check: ok\nPCM-Forge Toolkit done\n"},
              now={"versions": {"map-check": "1.5.1"}, "generated": "2026-12-20"})
    assert out["S"]["older"] and out["S"]["updates"] == []
    # no stamp at all: the kind comes from pcm_ran.txt
    out = run(tmp_path, {"pcm_ran.txt": "PCM-Forge Toolkit: map-check\n[1] Map Update Check: ok\n"})
    S = out["S"]
    assert S["stamp"] is None and S["kind"] == "toolkit" and S["state"] == "stopped"
    assert "no pcm-forge-stick.txt" in out["share"]
    # a toolkit stick that never ran
    out = run(tmp_path, {"pcm-forge-stick.txt": STAMP % "map-check 1.5.1"})
    assert out["S"]["state"] == "notrun" and out["S"]["modules"][0]["cls"] == "notrun"


@needs_node
def test_activation_and_diagnostic_sticks(tmp_path):
    out = run(tmp_path, {"pcm_ran.txt": "PCM-Forge done\n"},
              entries=[("PagSWAct.002", 280), ("PagSWAct_backup_20261213.002", 252)])
    S = out["S"]
    assert (S["kind"], S["state"]) == ("activation", "done")
    assert S["backups"] == ["PagSWAct_backup_20261213.002"]
    assert S["private"][0]["label"] == "PagSWAct.002, PagSWAct_backup_20261213.002"
    out = run(tmp_path, {"pcm_ran.txt": "PCM-Forge diag starting\n"},
              entries=[("pcm_debug_20261213.log", 900), ("pcm_dump_20261213/vin", 17)])
    S = out["S"]
    assert (S["kind"], S["state"]) == ("diagnostic", "stopped")
    assert {p["label"] for p in S["private"]} == {"pcm_dump_…/", "pcm_debug_20261213.log"}


@needs_node
def test_a_failed_activation_is_not_reported_as_copied(tmp_path):
    why = "PagSWAct.002 could not be copied into the PCM."
    out = run(tmp_path, {"pcm_ran.txt": "PCM-Forge activation failed: %s\nPCM-Forge done\n" % why},
              entries=[("PagSWAct.002", 280), ("PagSWAct_backup_nodate.002", 252)])
    S = out["S"]
    assert (S["kind"], S["state"]) == ("activation", "failed")
    assert S["ran"]["failed"] == why
    assert "Run: FAILED: the activation was not saved" in out["share"]


@needs_node
def test_single_report_files_still_read(tmp_path):
    out = run(tmp_path, {"map_check_report.txt": MAP_REPORT})
    S = out["S"]
    assert S["found"] and S["kind"] == "" and S["modules"][0]["id"] == "map-check"


@needs_node
def test_the_share_text_blanks_vins_codes_and_addresses(tmp_path):
    out = run(tmp_path, {
        "pcm-forge-stick.txt": STAMP % "usb-net 1.5.1",
        "pcm_ran.txt": ("PCM-Forge Toolkit: usb-net\nusb-net: boot setup installed (asix driver, "
                        "192.168.0.90, 00:11:22:aa:bb:cc) for " + VIN + "\n[1] USB Ethernet: ok\nPCM-Forge Toolkit done\n"),
    }, extra={"build": "PCM31_TEST", "features": "2 features: code 0123456789abcdef"})
    share = out["share"]
    assert VIN not in share and "192.168" not in share and "00:11:22" not in share
    assert "0123456789abcdef" not in share
    assert "<VIN>" in share and "<IP>" in share and "<MAC>" in share and "<code>" in share


@needs_node
def test_the_stick_root_is_found_under_the_picked_folder(tmp_path):
    paths = ["PCM-FORGE/HBpersistence_backup/gd2map/run.sh", "PCM-FORGE/run.sh",
             "PCM-FORGE/pcm_ran.txt", "PCM-FORGE/scripts/map_check.sh"]
    assert run(tmp_path, {}, paths=paths)["root"] == "PCM-FORGE/"
    assert run(tmp_path, {}, paths=["pcm_ran.txt"])["root"] == ""
    assert run(tmp_path, {}, paths=["copy/a.txt", "copy/b.txt"])["root"] == "copy/"


def test_the_web_app_wiring():
    h = html()
    assert "<span class=\"tab-icon\">&#128194;</span>Read Stick</button>" in h
    # the toolkit stamp names each module with its version...
    assert "stickStamp('toolkit', stampItems)" in h
    assert "m + ' ' + manifest.modules[m].version" in h
    # ...which the manifest carries from module.json
    with open(os.path.join(ROOT, "docs", "app", "manifest.json"), encoding="utf-8") as f:
        man = json.load(f)
    for mod, entry in man["modules"].items():
        with open(os.path.join(ROOT, "modules", mod, "module.json"), encoding="utf-8") as f:
            assert entry["version"] == json.load(f)["version"], mod


def test_usb_net_adds_its_line_to_pcm_ran():
    # It used to overwrite the file, wiping the toolkit's header and the other modules' results.
    with open(os.path.join(ROOT, "modules", "usb-net", "scripts", "usb_net_run.sh"), encoding="utf-8") as f:
        sh = f.read()
    assert not re.search(r'[^>]> "\$\{USBROOT\}/pcm_ran\.txt"', sh)
    assert sh.count('>> "${USBROOT}/pcm_ran.txt"') == 3       # remove, no driver, the run
    assert 'echo "usb-net: $DONE" >> "${USBROOT}/pcm_ran.txt"' in sh
    # ...so no message carries the prefix itself ("usb-net: usb-net: ...")
    assert not [l for l in sh.splitlines() if 'DONE="usb-net' in l]


def test_module_texts_name_the_read_stick_tab():
    for rel in ("modules/map-check/scripts/map_check.sh", "modules/sysinfo/scripts/sysinfo_dump.sh"):
        with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
            t = f.read()
        assert "Backup tab" not in t and "Read Stick tab" in t, rel


def test_no_page_still_calls_it_the_backup_tab():
    # The tab is Read Stick since #84.
    for rel in ("docs/index.html", "README.md"):
        with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
            t = f.read()
        assert not re.search(r"Backup(</strong>)? tab", t), rel


@needs_node
def test_results_on_until_a_restart_and_not_ready(tmp_path):
    # usb-net 1.5.3 and online-services 1.2.1 report "session" (on until the PCM restarts)
    # and "notready" (it worked, but is not ready yet: no internet)
    out = run(tmp_path, {
        "pcm-forge-stick.txt": STAMP % "usb-net 1.5.3, online-services 1.2.1",
        "pcm_ran.txt": ("PCM-Forge Toolkit: usb-net, online-services\n"
                        "usb-net: done (mode=static, en5): internet works\n[1] USB Ethernet: session\n"
                        "online-services: started from RAM; waiting for internet (plug in the USB Ethernet"
                        " adapter). A restart undoes it.\n[2] Online Services: notready\nPCM-Forge Toolkit done\n"),
    })
    a, b = out["S"]["modules"]
    assert (a["cls"], a["report"]["verdict"]) == ("session", "done (mode=static, en5): internet works")
    assert b["cls"] == "notready"
    assert "  [1] USB Ethernet: on until a restart | done (mode=static, en5): internet works" in out["share"]
    assert "  [2] Online Services: not ready | started from RAM; waiting for internet" in out["share"]


def test_the_page_shows_the_session_result():
    h = html()
    assert "session:['green','✓']" in h
    assert "A restart of the PCM switches it off again." in h


@needs_node
def test_sysinfo_with_an_incomplete_backup(tmp_path):
    # sysinfo 3.4.2 reports "fail" when the /HBpersistence copy came up short
    out = run(tmp_path, {
        "pcm_ran.txt": "PCM-Forge Toolkit: sysinfo\n  sysinfo: complete\n[1] System Info: fail\nPCM-Forge Toolkit done\n",
        "sysinfo.log": ("--- 15. Full /HBpersistence backup ---\n"
                        "  *** BACKUP INCOMPLETE: only 10 of ~400 files copied -- USB likely FULL. ***\n"
                        "=== END OF REPORT -- if you do not see this line, the run was cut short ===\n"),
    })
    (m,) = out["S"]["modules"]
    assert (m["cls"], m["report"]["verdict"]) == ("fail", "The report is complete, but the /HBpersistence copy is not.")
    assert m["report"]["problems"] == ["The /HBpersistence copy was incomplete (stick full?) and was removed."]
