"""usb-net: the Iris profile maps to Iris's fixed car side (10.42.0.2/24, gateway
10.42.0.1, DNS 1.1.1.1: Iris has no DNS server of its own), in both the
this-session and every-boot forms, and the every-boot settings keep the DNS.

The argument handling at the top of usb_net_run.sh is run in a POSIX shell; the
test is skipped where none is installed."""
import json
import re
import shutil
import subprocess
from pathlib import Path

import pytest

MOD = Path(__file__).resolve().parents[1] / "modules" / "usb-net"
RUN = MOD / "scripts" / "usb_net_run.sh"


def _posix_shell():
    """A shell that passes positional arguments through. (On Windows, bash.exe
    from WindowsApps/System32 is the WSL launcher, which re-parses the command
    line and loses $1...: probe for that instead of trusting the name.)"""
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


def parse(*args):
    """Run usb_net_run.sh's argument handling (up to USBROOT) and return the result."""
    text = RUN.read_text(encoding="utf-8")
    head = text[text.index('MODE="${2:-dhcp}"'):text.index('USBROOT="$1"')]
    script = head + '\necho "$MODE|$BOOT|$STATIC_IP|$STATIC_MASK|$STATIC_GW|$DNS"\n'
    out = subprocess.run([SH, "-c", script, "usb_net_run.sh", "/fs/usb0", *args],
                         capture_output=True, text=True, timeout=30)
    assert out.returncode == 0, out.stderr
    return out.stdout.strip().split("|")


@pytest.mark.skipif(SH is None, reason="no usable POSIX shell")
@pytest.mark.parametrize("mode,boot", [("iris", ""), ("boot-iris", "static")])
def test_iris_modes_use_the_fixed_car_side(mode, boot):
    # the web app also passes the hidden static fields: Iris must override them
    got = parse(mode, "192.168.0.95", "255.255.0.0", "192.168.0.1", "auto")
    assert got == ["static", boot, "10.42.0.2", "255.255.255.0", "10.42.0.1", "1.1.1.1"]


@pytest.mark.skipif(SH is None, reason="no usable POSIX shell")
def test_plain_static_keeps_its_fields_and_dns_follows_the_gateway():
    got = parse("boot-static", "192.168.0.95", "255.255.255.0", "192.168.0.1", "auto")
    assert got == ["static", "static", "192.168.0.95", "255.255.255.0", "192.168.0.1", ""]


def test_dns_reaches_the_resolver_and_the_boot_settings():
    run = RUN.read_text(encoding="utf-8")
    assert 'net_internet "$STATIC_GW" "$DNS"' in run
    assert re.search(r'net_boot_setup\.sh" install .*"\$TMPD/forge_boot" "\$DNS"', run)
    setup = (MOD / "scripts" / "net_boot_setup.sh").read_text(encoding="utf-8")
    assert 'DNS="$9"' in setup and "\nDNS=$DNS\n" in setup
    boot = (MOD / "scripts" / "forge_net.sh").read_text(encoding="utf-8")
    assert 'N="${DNS:-$G}"' in boot


def test_the_web_app_offers_both_iris_choices():
    meta = json.loads((MOD / "module.json").read_text(encoding="utf-8"))
    vals = {v["value"]: v for v in meta["options"]["mode"]["values"]}
    for v in ("iris", "boot-iris"):
        assert "10.42.0.2" in vals[v]["label"] and "1.1.1.1" in vals[v]["label"]
        assert "pages.hausofdub.com/dspl1236/Iris-AirASIX/" in vals[v]["note"]
        assert "not tested" in vals[v]["note"]
    assert vals["boot-iris"]["group"] == vals["boot-static"]["group"]
    assert "boot-iris" in meta["options"]["adapter"]["show_when"]["mode"]
