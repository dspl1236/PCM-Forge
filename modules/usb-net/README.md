# usb-net — Universal ASIX USB-Ethernet for HN+ (PCM 3.1 / MMI3G+ / RNS-850)

Gets a **USB-to-Ethernet adapter working** on the Harman HN+ head units (Porsche PCM 3.1,
Audi MMI3G+, VW RNS-850) so you can reach the unit over the network (telnet/qconn) for
diagnostics, coding, and LTE/router connectivity — **without modifying the read-only
firmware**.

## What's new here
Older units' built-in `devn-asix.so` only recognizes **AX88772 / 772A**. Modern cheap
adapters are **AX88772B / 772C**, which fail to initialize on the old driver (they attach,
the link comes up, but **transmit is broken** — RX works, ping doesn't).

This module ships **`devn-asix-universal.so`** — taken from a *later* HN+ firmware (MU9498)
that contains Harman's **own `ax_enable_88772B` init code**, with its dormant 772B match
**activated**. One driver now covers:

| Chip | USB ID | Status |
|------|--------|--------|
| AX88772  | `0b95:7720` | ✅ |
| AX88772A | `0b95:772a` | ✅ |
| **AX88772B / 772C** | `0b95:772b` | ✅ (the fix — proper TX/medium-mode init) |
| AX88178 + Linksys/NetGear rebadges | various | ✅ (carried over) |
| AX88172 (USB 1.1) | `0b95:1720` | ❌ dropped (obsolete; its table slot was reused for 772B) |
| AX88772D / AX88179 (gigabit) | `0b95:772d` / `179x` | ❌ not yet (different init; needs a source build) |

Confirmed working on a real Porsche **PCM 3.1 (io-net)** with an AX88772C adapter — and the
same driver loads on MMI3G+/RNS-850 (identical QNX 6.3 io-net SH4 ABI).

## Why it's brick-safe
The driver is **loaded from the USB stick into the running io-net** (`mount -T io-net
/tmp/...`). It **never touches the read-only flash/IFS** — so if anything misbehaves, a
reboot returns the unit to bone stock. (This is the *opposite* of editing the RO filesystem,
which is how units get bricked.)

## Use
1. Build the USB stick with the PCM-Forge web app (or copy these three to a FAT32 stick root):
   `copie_scr.sh` (autorun trigger) + `usb_net_run.sh` (renamed to `run.sh`) +
   `devn-asix-universal.so`.
2. Plug the USB-Ethernet adapter into the unit (to your router/switch for DHCP, or straight to
   a PC for static).
3. **Boot the unit fully**, then **insert the stick** (it must be an insert *event* after boot).
4. Wait ~60–90 s. With the PCM-Forge Toolkit, the end page says how it went:
   **ACTIVE UNTIL RESTART** with *CONNECTED* (internet works) or *LOCAL NETWORK* (static, no
   gateway); **NOT READY** with *NO INTERNET* or *NO DHCP ADDRESS* (the network is up, the
   internet is not); **FAILED** with *NO ADAPTER*; **DONE** with *SET UP FOR EVERY BOOT*; or
   **RESTART NEEDED** (every boot, no adapter plugged in yet). Pull the stick and read
   `pcm_usbnet_<timestamp>.txt` for the details.
5. If it shows an `inet` address: `telnet <that IP>` — port 23 (login `root`) or 2323 (raw shell).
   If the PCM already had the adapter up (a 772 / 772A, which it loads itself), the stick uses
   that interface and doesn't load the universal driver over it.

**One USB port?** The adapter has to be plugged in while the stick runs. Use a small USB hub
(adapter + stick together). If the stick finds no adapter, `pcm_ran.txt` says
`NO ADAPTER FOUND`. Or use *Every boot*, which installs without the adapter: run the stick,
then plug the adapter in and restart the PCM.

## This session, or every boot

In the web app's Toolkit, **What to do** picks one of:

| Choice | What it does |
|---|---|
| **This session only**: DHCP / Static / Iris | Loads from the stick, nothing written to the PCM. A restart undoes it; insert the stick again after each restart. |
| **Every boot**: Auto adapter · DHCP / static / Iris (beta, PCM 3.1) | The same, and it stays after every restart with no stick. |
| **Remove the boot setup** | Undoes *Every boot* and puts the PCM's own settings back. |

Static shows the IP address, netmask and an optional gateway. **Iris** is a fixed static profile for the Iris Wi-Fi dongle (see [Wi-Fi bridges](#wi-fi-bridges)): `10.42.0.2/24`, gateway `10.42.0.1`, DNS `1.1.1.1`. Under **Advanced**, the adapter
driver can be forced (Auto-detect is the default).

With Auto-detect, the stick checks the adapter that's plugged in. If none is, it installs with
the universal driver, which covers every supported adapter (see below), and `pcm_ran.txt` says
to plug the adapter in and restart.

**Internet in every mode.** Once the address is up, every mode sets a default route through
the gateway and DNS, so an LTE router (or any home router) gives the PCM internet:
- DHCP: the gateway comes from the router; `dhcp.client -m` also keeps the router's DNS servers
  in memory.
- Static: fill in the **gateway** (your router). Left empty, the PCM stays on the local network.
- DNS: `/etc` is read-only, so `/dev/shmem/forge_resolv.conf` (the router, then 8.8.8.8) is put at
  `/etc/resolv.conf` with a pathname link (`ln -sP`). It lives in RAM: a restart removes it, and
  *Every boot* makes it again. The old separate LTE choice is now just DHCP.
- The log on the stick ends with an internet check: `bin/nettest` looks up www.google.com and
  opens a connection to it (the PCM has no working `ping`; source in `tools/sh4-toolchain/nettest.c`).

**How *Every boot* works.** The PCM runs `/HBpersistence/debugTools.sh` on every boot. The
stick (`scripts/net_boot_setup.sh`) adds one line to it that starts `forge_net.sh`, and keeps
the settings in `forge_net.conf`. At each boot, `forge_net.sh` waits up to 5 minutes for the
adapter, sets the address, opens the 2323 shell, and exits.
- **772 / 772A:** the PCM loads its own driver on plug-in, as en5.
  - Static: the PCM first gives it 192.168.0.90, then `forge_net.sh` sets your address in its
    place. The PCM also adds its in-car address 172.16.250.252, which stays, so `ifconfig en5`
    lists yours as `inet alias`.
  - DHCP: the PCM asks the router itself.
  - The `/HBpersistence/incar` flag decides between the two, so the stick sets or clears it.
- **772B / 772C:** the PCM doesn't recognise these, so the stick also copies the universal
  driver to `/HBpersistence`, and `forge_net.sh` loads it when no adapter has come up after a
  minute. These need the adapter plugged in at boot. A boot setup installed with the
  universal driver also works with a 772 / 772A: the PCM's own driver brings it up first, so
  the universal one is never loaded.
- **Network tools and a check at boot:** the PCM has no `ping`, `telnet` client or `wget`, so the stick also leaves
  three small tools (about 67 KB each; one is skipped if `/HBpersistence` has less than 512 KB free) in
  `/HBpersistence/forge_bin/`. At every boot `forge_net.sh` copies them to `/dev/shmem` and, after setting the
  address, pings the gateway and checks DNS + a connection to www.google.com. The results are in
  `/dev/shmem/forge_net.log`. Over telnet:
  - `/dev/shmem/nettest <host> [port]`: name lookup + TCP connection (the internet check);
  - `/dev/shmem/ping [-c n] <host>`: ICMP echo with times (some networks drop ping, so it is not an internet test);
  - `/dev/shmem/fetch <url> [file]`: HTTP GET (no HTTPS). With a file it saves there; without one it is a download
    speed test (bytes, ms, kbit/s).

  *This session* sticks copy the same tools to `/tmp` (or `/fs/tmpfs`) and list them in the log. Remove deletes
  `forge_bin`. Sources: `tools/sh4-toolchain/{nettest,ping,fetch}.c`.
- **Telnet at boot:** the stick creates `/HBpersistence/DBGModeActive` if it's missing. That
  flag is what makes the PCM start telnet.
- **Writes only what changed:** inserting the stick again with the same settings rewrites
  nothing. With new settings it updates in place.
- **Remove puts it back:** the first install records how `DBGModeActive` and `incar` were
  (`forge_net.orig`), and Remove restores them that way.

### When a second module needs a boot hook

Today usb-net is the only PCM-Forge feature that runs at boot, and it owns the setup: one line
in `debugTools.sh`, its own files, and the `DBGModeActive` / `incar` flags. Its Remove deletes
only lines that mention `forge_net.sh`, so a line another module adds would survive. But Remove
also puts `DBGModeActive` back the way it found it, which would turn off telnet for a module
that needs it, and it deletes the shared backup `debugTools.sh.forge-orig`.

So the first time another module needs to run at boot, move to a shared layout:
- **One hook line for all of PCM-Forge**: `debugTools.sh` runs every script in
  `/HBpersistence/forge_boot.d/`.
- **Each module owns one file there** (usb-net: `forge_boot.d/net.sh`). Install drops it in;
  Remove deletes only that file.
- **The last module out takes the hook line with it**: when `forge_boot.d/` is empty, the line
  comes out, and `debugTools.sh` is back to factory.
- **Shared flags have owners**: each module records which flags it needed (`DBGModeActive`
  for telnet). A flag goes only when no installed module still needs it, and goes back to the
  car's own original state.

Moving existing usb-net installs over is a normal reinstall: `net_boot_setup.sh` already writes
only what changed. Teach it to replace the old `forge_net.sh` line with the shared one.

**online-services** (the second boot feature) does not need that yet: it adds its own line
(`aha_hook.sh`) with its own backup (`debugTools.sh.aha-orig`), needs no flag (no telnet), and
each module's Remove strips only its own line, so neither undoes the other. The shared layout is
still the plan for the first module that needs a shared flag.

Only the firmware images are never touched. **Every boot leaves telnet (23) and a root shell
(2323) open with no password** on whatever network the adapter is cabled to; use it only on a
network you trust.

Tested on a 958.2 (PCM 3.1, 15245AS9) with an AX88772A: cold boots with no stick bring up the
static address, telnet at ~30 s and 2323 at ~60 s after the screen.

## Wi-Fi bridges
A device that presents itself as a plain **AX88772** (`0b95:7720`), such as a Wi-Fi-to-USB bridge, is driven like
any adapter: the PCM's own driver already knows that ID. Use **DHCP** (this session or *Every boot*); the module
takes the default route and DNS from the bridge. The bridge has to serve DHCP with a router and a DNS server, on a
subnet that differs from the network it joins.

One such bridge is **Iris-AirASIX**, an ESP32-S3 dongle (car side `10.42.0.1/24`, so the unit gets `10.42.0.2`): [web installer](https://pages.hausofdub.com/dspl1236/Iris-AirASIX/) (Chrome or Edge on a computer), [user guide](https://pages.hausofdub.com/dspl1236/Iris-AirASIX/guide.html) and [source](https://github.com/dspl1236/Iris-AirASIX). Tested online in a Porsche PCM 3.1 (958.2 Cayenne) with **Every boot · Iris**: ping 1.1.1.1 about 18 ms, HTTP OK, about 4 Mbit/s to the LAN.

The **Iris** choice (this session or *Every boot*) sets that fixed address: `10.42.0.2/24` with Iris as the
gateway (`10.42.0.1`) and `1.1.1.1` for DNS, as Iris has no DNS server of its own (`8.8.8.8` is the fallback).
DHCP works with Iris too; the fixed `.2` also keeps Iris's remote telnet forward working.

## Blank-EEPROM clones
A few ultra-cheap clones ship with **no MAC programmed**, so *any* driver reads a garbage MAC
(no ARP). For those, use the **MAC-fix variant** (`devn-asix-772b-macfix.so`), which forces a
valid MAC. Adapters with a real MAC (the vast majority, incl. genuine D-Link/Apple) don't
need it.

## Rebuild it yourself
`tools/asix_universal_patch.py` regenerates this driver from any 772B-capable HN+
`devn-asix.so` (e.g. extracted from MU9498/8R0906961FE firmware) — no proprietary binary
required if you have your own firmware. It auto-locates the match table and activates 772B.

## Credit
Reverse-engineered and validated via PCM-Forge issue #7 (thanks to **dougie996** for the
on-car testing). Right-to-repair / owner-diagnostics use on hardware you own.
