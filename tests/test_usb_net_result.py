"""usb-net tells the toolkit runner how it went (forge_result, from 1.5.3). Before,
the runner counted every run as ok: no adapter, no internet or a failed every-boot
setup all read "ok" in pcm_ran.txt and DONE on the status screen, and a module that
needs USB Ethernet (Online Services) ran anyway.

These run the real usb_net_run.sh in a POSIX shell. The PCM's commands (ifconfig,
route, mount, slay, ...) are shell functions defined before the script is sourced;
the copy under test has its RAM paths (/tmp, /dev/shmem) and inetd moved into the
test folder. nettest is a small stand-in script that passes or fails."""
import os
import subprocess
from pathlib import Path

import pytest

from test_map_check import SH, needs_shell

REPO = Path(__file__).resolve().parents[1]
SCRIPT = REPO / "modules" / "usb-net" / "scripts" / "usb_net_run.sh"
TMPD_LINE = "TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs"
TELNET = "Telnet: port 23 (root) or 2323."

# state (the address and the default route a run sets) lives in $FAKE_DIR
FAKES = r'''
ifconfig() {
    if [ $# -gt 1 ]; then echo "$2" > "$FAKE_DIR/ip"; return 0; fi
    if [ $# -eq 0 ]; then [ -n "$FAKE_IF" ] && echo "$FAKE_IF: flags=8843<UP,RUNNING> mtu 1500"; return 0; fi
    [ -n "$FAKE_IF" ] && [ "$1" = "$FAKE_IF" ] || return 1
    echo "$FAKE_IF: flags=8843<UP,RUNNING> mtu 1500"
    echo "	address: 00:00:00:00:00:00"
    a="$FAKE_IP"; [ -f "$FAKE_DIR/ip" ] && a=$(cat "$FAKE_DIR/ip")
    [ -n "$a" ] && echo "	inet $a netmask 0xffffff00 broadcast 10.0.0.255"
    return 0
}
route() {
    case "$1 $2" in
        "-n show") g="$FAKE_GW"; [ -f "$FAKE_DIR/gw" ] && g=$(cat "$FAKE_DIR/gw")
                   [ -n "$g" ] && echo "default            $g         UGS"; return 0 ;;
        "add default") echo "$3" > "$FAKE_DIR/gw" ;;
        "delete default") rm -f "$FAKE_DIR/gw" ;;
    esac
    return 0
}
ksh() { echo "$FAKE_BOOT"; }
mount() { return 0; }
slay() { return 0; }
pidin() { return 0; }
sloginfo() { i=1; while [ $i -le ${FAKE_SLOG_N:-0} ]; do echo "devn-asix: line $i"; i=$((i + 1)); done; return 0; }
sleep() { return 0; }
ln() { return 0; }
inetd() { return 0; }
'''
NETTEST = '#!/bin/sh\nif [ "$FAKE_NET" = ok ]; then echo "OK -- internet works"; exit 0; fi\necho "FAILED (no DNS answer)"; exit 2\n'


def run(tmp_path, mode, *args, iface="en5", ip="", gw="", net="ok", boot="installed",
        driver=True, nettest=True, rc=0, slog=0):
    usb, tmpd, fake = tmp_path / "usb", tmp_path / "tmpd", tmp_path / "fake"
    for d in (usb / "scripts", usb / "bin", tmpd, fake):
        d.mkdir(parents=True)
    if driver:
        (usb / "devn-asix-universal.so").write_bytes(b"\x7fELF stand-in")
    if nettest:
        (usb / "bin" / "nettest").write_text(NETTEST, encoding="utf-8", newline="\n")
    text = SCRIPT.read_text(encoding="utf-8")
    for old, new in ((TMPD_LINE, "TMPD='%s'" % tmpd.as_posix()), ("/dev/shmem", fake.as_posix()),
                     ("/usr/sbin/inetd", "inetd")):
        assert old in text, old
        text = text.replace(old, new)
    script = tmp_path / "usb_net_run.sh"
    script.write_text(text, encoding="utf-8", newline="\n")
    env = dict(os.environ, **{"FAKE_DIR": fake.as_posix(), "FAKE_IF": iface,
           "FAKE_IP": ip, "FAKE_GW": gw, "FAKE_NET": net, "FAKE_BOOT": boot,
           "FAKE_SLOG_N": str(slog)})
    r = subprocess.run([SH, "-c", FAKES + '. "$0"', script.as_posix(), usb.as_posix(), mode, *args],
                       capture_output=True, text=True, timeout=120, env=env)
    assert r.returncode == rc, r.stdout + r.stderr
    res = (tmpd / "forge_result").read_text(encoding="utf-8").splitlines()
    ran = (usb / "pcm_ran.txt").read_text(encoding="utf-8").splitlines()
    assert len(ran) == 1 and ran[0].startswith("usb-net: ") and not ran[0].startswith("usb-net: usb-net")
    # the status screen: the word, a headline of at most 23 characters, at most three
    # lines of at most 40
    assert res[0] in ("ok", "session", "notready", "restart", "fail") and len(res) <= 5
    assert len(res[1]) <= 23 and all(len(x) <= 40 for x in res[2:]), res
    return res, ran[0]


@needs_shell
def test_no_driver_on_the_stick_fails(tmp_path):
    res, ran = run(tmp_path, "dhcp", driver=False, rc=1)
    assert res[:3] == ["fail", "FAILED", "The network driver is not on the stick."]
    assert ran == "usb-net: FAILED: devn-asix-universal.so is not on the stick"


@needs_shell
def test_no_adapter_fails_so_online_services_is_not_run(tmp_path):
    res, ran = run(tmp_path, "dhcp", iface="")
    assert res[:3] == ["fail", "NO ADAPTER", "No USB Ethernet adapter was found."]
    assert res[-1].startswith("Details: pcm_usbnet_")
    assert ran.startswith("usb-net: NO ADAPTER FOUND -- ")


@needs_shell
def test_iris_with_internet_is_on_until_a_restart(tmp_path):
    res, ran = run(tmp_path, "iris")
    assert res[:4] == ["session", "CONNECTED", "en5 10.42.0.2, internet works.", TELNET]
    assert ran == "usb-net: done (mode=static, en5): internet works"


@needs_shell
def test_no_internet_is_not_ready(tmp_path):
    res, ran = run(tmp_path, "iris", net="fail")
    assert res[:4] == ["notready", "NO INTERNET", "Network up: en5 10.42.0.2.", "No internet: check the router/gateway."]
    assert ran == "usb-net: done (mode=static, en5): no internet: the check failed"


@needs_shell
def test_static_without_a_gateway_is_a_local_network(tmp_path):
    res, ran = run(tmp_path, "static", "172.16.42.1", "255.255.255.0", "")
    assert res[:4] == ["session", "LOCAL NETWORK", "en5 172.16.42.1, no gateway.", TELNET]
    assert ran.endswith("no gateway: local network only")


@needs_shell
def test_no_dhcp_lease_falls_back_and_is_not_ready(tmp_path):
    res, ran = run(tmp_path, "dhcp", iface="en0")
    assert res[:3] == ["notready", "NO DHCP ADDRESS", "The router gave no address (DHCP)."]
    assert (tmp_path / "fake" / "ip").read_text().strip() == "172.16.42.1"
    assert ran == "usb-net: done (mode=dhcp, en0): no DHCP lease: fell back to 172.16.42.1, no internet"


@needs_shell
def test_a_lease_without_nettest_is_connected_but_unchecked(tmp_path):
    res, ran = run(tmp_path, "dhcp", iface="en0", ip="192.168.1.20", gw="192.168.1.1", nettest=False)
    assert res[:3] == ["session", "CONNECTED", "en0 192.168.1.20, internet unchecked."]


@needs_shell
def test_a_lease_without_a_gateway_is_not_ready(tmp_path):
    res, ran = run(tmp_path, "dhcp", iface="en0", ip="192.168.1.20")
    assert res[:4] == ["notready", "NO INTERNET", "Network up: en0 192.168.1.20.", "The router gave no gateway (DHCP)."]
    assert ran == "usb-net: done (mode=dhcp, en0): no internet: the router gave no gateway"


@needs_shell
def test_every_boot_without_an_adapter_needs_a_restart(tmp_path):
    res, ran = run(tmp_path, "boot-iris", iface="")
    assert res[:3] == ["restart", "SAVED FOR EVERY BOOT", "Plug the adapter in before the restart."]
    assert ran.startswith("usb-net: boot setup installed (universal driver, static 10.42.0.2)")


@needs_shell
def test_every_boot_with_internet_is_done(tmp_path):
    res, ran = run(tmp_path, "boot-dhcp", iface="en0", ip="192.168.1.20", gw="192.168.1.1")
    assert res[:3] == ["ok", "SET UP FOR EVERY BOOT", "en0 192.168.1.20, internet works."]
    assert ran.startswith("usb-net: boot setup installed (universal driver, DHCP)")
    assert ran.endswith(" -- now: internet works")


@needs_shell
def test_every_boot_saved_but_no_internet_says_both(tmp_path):
    res, ran = run(tmp_path, "boot-dhcp", iface="en0", ip="192.168.1.20", gw="192.168.1.1",
                   net="fail", boot="unchanged")
    assert res == ["notready", "NO INTERNET", "Saved for every boot.", "Network up: en0 192.168.1.20.",
                   "No internet: check the router/gateway."]
    assert ran.startswith("usb-net: boot setup already installed")


@needs_shell
def test_a_failed_every_boot_setup_fails(tmp_path):
    res, ran = run(tmp_path, "boot-dhcp", iface="en0", ip="192.168.1.20", gw="192.168.1.1",
                   boot="FAILED: no room")
    assert res[:3] == ["fail", "FAILED", "The every-boot setup was not saved."]
    assert ran.startswith("usb-net: boot setup FAILED: FAILED: no room")


@needs_shell
@pytest.mark.parametrize("boot, want", [
    ("removed", ["ok", "REMOVED", "Back to stock after the next restart."]),
    ("notinstalled", ["ok", "NOTHING TO REMOVE", "No every-boot setup on this PCM."]),
    ("FAILED: read-only", ["fail", "FAILED", "The every-boot setup was not removed."]),
])
def test_remove(tmp_path, boot, want):
    res, ran = run(tmp_path, "remove", boot=boot, driver=False)
    assert res[:3] == want


def test_the_log_is_ascii():
    # the header and three log lines carried a mangled dash ("â€”") into the log
    assert all(ord(ch) < 128 for ch in SCRIPT.read_text(encoding="utf-8"))


def driver_log(tmp_path):
    """The '--- driver log ---' section of the run's log on the stick."""
    logs = sorted((tmp_path / "usb").glob("pcm_usbnet_*.txt"))
    assert logs, list((tmp_path / "usb").iterdir())
    text = logs[-1].read_text(encoding="utf-8")
    sec = text.split("--- driver log ---\n", 1)[1].split("--- connectivity ---", 1)[0]
    return [x for x in sec.splitlines() if x]


@needs_shell
@pytest.mark.parametrize("n, first", [(30, 6), (25, 1), (3, 1), (0, None)])
def test_the_driver_log_keeps_the_last_25_lines_without_tail(tmp_path, n, first):
    """tail is on 4.76 only: on 1.35-3.43 '| tail -25' left this section empty."""
    run(tmp_path, "iris", slog=n)
    lines = driver_log(tmp_path)
    if first is None:
        assert lines == []
    else:
        assert lines == ["devn-asix: line %d" % i for i in range(first, n + 1)]
    assert not (tmp_path / "fake" / ".forge_drvlog").exists()
