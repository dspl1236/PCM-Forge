<p align="center">
  <img src="docs/brand/banner.png" alt="PCM-Forge" width="640">
</p>

<p align="center"><b>Open-source activation code generator and toolkit for Porsche PCM 3.1 infotainment systems.</b></p>

<p align="center">
  <a href="https://pcm-forge.com/"><img alt="web tool" src="https://img.shields.io/badge/web%20tool-open-c8a44e"></a>
  <a href="#offline-app-windows"><img alt="offline" src="https://img.shields.io/badge/offline-Windows%20exe-f59e0b"></a>
  <img alt="unit" src="https://img.shields.io/badge/unit-PCM%203.1-ea7b1c">
  <img alt="license" src="https://img.shields.io/badge/license-MIT-7c8aa0">
</p>

---

🔓 **Algorithm fully cracked** — 64-bit RSA modular exponentiation, reverse-engineered from QNX firmware via Ghidra SH4 decompilation. Generate activation codes for any VIN, for free.

🌐 **Web tool:** [pcm-forge.com](https://pcm-forge.com/) — activation codes, USB stick builder, the modular toolkit and the North America map update.

💻 **Offline (Windows):** [PCM-Forge-Offline.exe](https://github.com/dspl1236/PCM-Forge/releases/download/offline-latest/PCM-Forge-Offline.exe) — codes and USB sticks with no internet. See [Offline App](#offline-app-windows).

📋 **What can I activate?** → See [FEATURES.md](FEATURES.md) for the full list of 28 features with descriptions, retail costs, and hardware requirements.

## Supported Vehicles

All Porsche models with **PCM 3.1** (Harman Becker, SH4A QNX 6.3):

| Model | Years | Notes |
|-------|-------|-------|
| Cayenne (958) | 2011–2018 | Primary development target |
| Panamera (970) | 2011–2016 | Compatible |
| 911 (991.1) | 2012–2016 | Compatible |
| Boxster/Cayman (981) | 2013–2016 | Compatible |
| Macan (95B) | 2014–2018 | Compatible (pre-refresh) |

**Not compatible with:** PCM 3.0 (Cayenne 957, 997, 987 — older hardware, different activation algorithm), PCM 4 / MIB2 (991.2+, 718, Panamera 971, refreshed Macan — ARM platform, different architecture).

### Hardware Revisions & Firmware

The update disc reads your PCM's hardware ID and installs the newest software for it; it won't install software meant for other hardware. The `01` / `02` in the ID is what decides it:

| Hardware ID | Newest software |
|-------------|-----------------|
| `PCMG01XX0828` / `0829` (2008 design) | v1.35 |
| `PCM{G,E,S}01XX0919` / `0920` (2009 design) | v3.43 |
| `PCM{C,E,G,S}02XX1221` (facelift) | v4.76 |
| `PCM{C,E,G,S}02XX1220` (facelift, no hard drive) | v4.76 LOW |

Full chart, hard drive sizes, SSD swaps, the phone, and which features each version supports: [VERSIONS.md](VERSIONS.md).
What changed from release to release, the flash layout, and the Arabic, China and LOW builds: [RELEASES.md](RELEASES.md).

Check your version: press **INFO** → **Option** → **Show System Version**.

**Firmware update ISO (v4.76 / v3.43 / v2.47 — all in one):** [dl.hausofdub.com/PCM/Update/PCM_NA_20150721.ISO](https://dl.hausofdub.com/PCM/Update/PCM_NA_20150721.ISO) (4.58 GB) — burn to DVD-R (Verbatim recommended, 4x speed). North America region, also confirmed working on ROW units.

**Wiring diagrams:** [hausofdub.com/wireview](https://hausofdub.com/wireview/) — browse by model, year and system. Each sheet shows its connector pinout alongside the drawing, and prints or exports to SVG and PNG. The PCM and gateway connectors this project works against are in [research/CAYENNE_958_PINOUTS.md](research/CAYENNE_958_PINOUTS.md).

**PCM-Forge activation compatibility:** tested on v4.76 (PCMS02XX) and v3.43 (a `01` unit). The codes don't depend on the software version, but older versions handle fewer features: 23 on v1.35 and v2.47, 24 on v3.43, all 28 on v4.76, and the Siri and Google/Bing options need v4.76. See [VERSIONS.md](VERSIONS.md). If you're on another version, run the diagnostic USB and [open an issue](https://github.com/dspl1236/PCM-Forge/issues).

## Web App

The web app at [pcm-forge.com](https://pcm-forge.com/) has five tabs:

### Tab 1: Activation Codes
Enter your VIN → generates all 28 activation codes instantly. No server, no account, runs entirely in your browser.

Four features have a setting, picked from a dropdown under the feature: the Video in Motion and Speller speed limits, Siri on or off for voice control, and Google or Bing search for Online Services. See [FEATURES.md](FEATURES.md#feature-options).

### Tab 2: USB Stick Builder
Builds a ready-to-use USB stick with activation codes and optional diagnostic probe. The USB stick uses the same `copie_scr.sh` autorun mechanism as Audi MMI3G — `proc_scriptlauncher` runs the script automatically when the USB stick is inserted.

Includes an enhanced diagnostic mode that dumps 29+ system tests to the USB stick without modifying the car.

### Tab 3: Toolkit
Modular USB toolkit for PCM 3.1 diagnostics and utilities. Select modules and build a USB stick — each module is fetched from `modules/` at build time, so the list stays in sync with the repo:

| Module | Status | Description |
|--------|--------|-------------|
| **System Info** | ✅ Ready | Full PCM dump: version, VIN, mounts, processes, network, partitions, IPC, engineering screens |
| **Flash Backup** | 🧪 Beta | Copies the whole 64 MB flash to the stick in about a minute; check it with PCM-Explorer. Read-only |
| **USB Ethernet** | ✅ Tested | Universal ASIX driver (AX88772 / 772A / 772B / 772C) + telnet (23) and a root shell (2323). DHCP / static for this session (internet included: default route + DNS), or *Every boot* (beta) to keep it after restarts, with a Remove option |
| **Online Services** | 🧪 Beta | PCM 3.1 with software **4.76 only** for now (older software has no Online Services). Brings back **NAVI › POI › Online search** (places from OpenStreetMap, with routes) and the online weather with no phone. A small stand-in for the retired Aha phone app runs on the PCM and answers over USB Ethernet's internet. Needs USB Ethernet and the Online Services activation. Every boot, this session only, or Remove ([details](modules/online-services/README.md)) |
| **Map Update Check** | 🧪 Experimental | Read-only check before the North America 2021/2022 map update (Maps tab): says which set fits the PCM (3.xx or 4.xx) or why it is not ready, on screen and in `map_check_report.txt`. It also checks the map files the way the PCM's map installer does after a copy, and names a file that fails (the check behind Error code 1036). On a car with Porsche's Europe map it checks for the coming Europe update instead (in testing, not released): the Europe terrain packs, the activation level and the space it needs. Has run on two real cars (4.76 and 4.73), real 3.43 and 2.47 units, and in an emulator of the 2.47, 3.43, 4.73 and 4.76 units. Run it first: the Maps tab starts with it |
| **Map Zoom Support** | 🧪 Experimental | For software 3.43 and 2.47 with the 2021/2022 3.xx map set: without it the roads disappear when you zoom out past about 2 mi. Adds one small program and one start-up line in `/HBpersistence`, never the firmware; **Switch off** and **Remove** undo it. Proven on a real 3.43 unit (installed there through its service console); the stick itself so far in the emulator. 2.47: works on a real 2.47 unit (installed while it ran 3.43) |

Each module's notes are in [guides/toolkit/](guides/toolkit/). **Retired:** BT / AUX Fix (measured inert at boot; revert steps in [tools/bt-aux-fix/](tools/bt-aux-fix/)), LTE Setup and Telnet Enabler (both part of USB Ethernet now), Service Reset (dev source in `tools/service-reset/`) and IOC Probe (a research tool, in `tools/ioc-probe/`).

### Tab 4: Read Stick
Pick a stick that has been in the car. Everything is read in the browser; nothing is uploaded. It shows which build made the stick and whether newer modules are out, what ran and what each module reported (and where a run stopped, if the stick was pulled early), and which files on the stick hold your VIN or personal data, with a redacted summary to paste into a GitHub issue. If the stick carries the `PagSWAct_backup.002` that Diagnostic mode (or System Info) pulls off the PCM, it also shows exactly what's activated (and, for the four features above, which setting each has); add features on top and download a **merged** `PagSWAct.002`, so you keep every existing activation instead of overwriting them.

### Tab 5: Maps
The North America 2021/2022 map update (NAR 6.24: the United States, Canada and Mexico) for PCM 3.1 units with a hard drive, with the download links. Start with the Toolkit's **Map Update Check** stick: it names the set that fits your software (the 3.xx set for 3.43 or 2.47, the 4.xx set for 4.76 or 4.73) or says why the PCM isn't ready. Each set installs from six DVDs like a Porsche map update, or from one USB stick through the engineering menu ([USB guide, PDF](docs/maps/Maps-NA-2021-2022/PCM31_NA624_USB_Install_Guide.pdf)). Nothing is flashed and the PCM software isn't changed. Software 3.43 then needs **Map Zoom Support** for full detail when zoomed out. The tab also covers older software (Porsche's update disc first), known limits, a wrong set, a blank drive, and going back to Porsche's maps.

Tested on real hardware: the 4.xx set from DVD on a 4.76 car, and its USB stick on the same car; the 3.xx set from DVD on a 3.43 unit, with Map Zoom Support. A first install from USB has not been timed on a real PCM yet.

## Data Connectivity & LTE Restoration

The PCM 3.1's built-in **Cinterion AC75i** modem (2G GPRS/EDGE) is dead after the 2G/3G network shutdown (US 2022, EU ongoing). Internet can be restored via USB ethernet:

```
USB port → AX88772 adapter → LTE router → internet
Driver: devn-asix.so (already in PCM firmware)
Interface: en5 (same as Audi MMI3G+)
```

**Compatible chipsets:** ASIX AX88772, AX88772A, AX88772B. The AX88772D is not auto-detected but works with a device ID override: `io-pkt-v4-hc -d asix did=0x772D,vid=0x0B95` ([QNX documentation](https://qnx.com/developers/docs/6.4.0/neutrino/utilities/d/devn-asix.so.html)).

**Wi-Fi instead of a router:** a Wi-Fi-to-USB bridge that presents itself as a plain AX88772 (`0b95:7720`) and hands out addresses by DHCP is handled like any other adapter. It joins a phone hotspot or home Wi-Fi, in place of the adapter, LTE router and SIM. Use the **USB Ethernet** module in DHCP mode; the bridge's car-side subnet must differ from the network it joins. One such bridge is **Iris-AirASIX**, an ESP32-S3 dongle (car side `10.42.0.1/24`, so the unit gets `10.42.0.2`): [web installer](https://pages.hausofdub.com/dspl1236/Iris-AirASIX/) (Chrome or Edge on a computer), [user guide](https://pages.hausofdub.com/dspl1236/Iris-AirASIX/guide.html) and [source](https://github.com/dspl1236/Iris-AirASIX). Tested online in a Porsche PCM 3.1 (958.2 Cayenne) with **Every boot · Iris**: ping 1.1.1.1 about 18 ms, HTTP OK, about 4 Mbit/s to the LAN.

See [research/PCM31_CONNECTIVITY.md](research/PCM31_CONNECTIVITY.md) for the full LTE restoration guide including hardware list, network architecture, and what online services may still work.

**Online services:** with internet on the PCM, the **Online Services** module brings back the NAVI online POI search and the online weather (they were requests to Harman's Aha phone app, now gone): see [modules/online-services](modules/online-services/README.md).

## Choosing a USB Stick

**The stick itself is the most common reason nothing happens.** If you insert the stick and
the PCM shows no status screen and writes no `pcm_ran.txt`, the stick is the first thing to
suspect — not your files.

**What works:** an ordinary USB 2.0 flash drive, FAT32, MBR partitioning. **Capacity does not
matter** — a 2 GB drive works as well as a 64 GB one. Neither does cluster size, and you do
not need to format it in any special way. Any plain stick you would put music on is fine.

**What does not work:** a drive that announces itself as more than one device — SanDisk's
old U3 sticks are the classic example, presenting a virtual CD-ROM for their auto-start
software alongside the data partition — because this generation's QNX mass-storage driver
appears to stop at the first unit it finds and never mounts the one your files are on. The
symptom is silence: the stick may not even show up as a media source, and nothing is written
back to it. Reformatting cannot help, since the problem sits below the file system; use a
plain drive instead.

### Dead ends — don't waste time on these

All of the following were tested on the car and made **no** difference:

- **Drive capacity.** A 2 GB drive triggers the autorun just fine.
- **Cluster size.** 4 KB works; you do not need 32 KB.
- **MBR partition type.** The PCM mounts both `0x0B` and `0x0C` (it names the device
  `/dev/umass/usb…t11` and `…t12` respectively).
- **Partition offset.** 128 sectors and 2048 sectors both work.
- **macOS metadata.** `._*` AppleDouble files, `.Spotlight-V100`, `.Trashes` and
  `System Volume Information` are harmless — a drive full of them works.
- **Other files on the stick.** Music, photos and unrelated folders do not interfere.

### Which build made a stick

Every stick built by the web app, the offline app or `generate_codes.py` carries a small
`pcm-forge-stick.txt` at its root: when and by what it was built, what kind of stick it is
(activation, diagnostic or toolkit), which features or modules it carries, and where to
read the stick once it has run in the car. It never holds the VIN or a code. Drop a returned stick's folder on the **Read Stick** tab, or open it
with **Open returned stick…** in the offline app, and it says which build made the stick, so
the logs on it can be matched to it. A stick built before this file existed has no such
line (the offline app says "unknown").

### If you build the stick on macOS

Everything works out of the box, but two conveniences:

```sh
dot_clean -m /Volumes/YOUR_STICK   # removes the ._* companion files
diskutil eject /Volumes/YOUR_STICK
```

Insert the stick **only after the PCM has finished booting** (home screen visible). A drive
already present at power-on is treated as plain media storage and the script never runs.

## ⚡ Quick Start

> **Important:** Always build your USB stick with the [web app](https://pcm-forge.com/) (or the [offline app](#offline-app-windows) / `generate_codes.py`, which write the same bytes). Do NOT download `copie_scr.sh` directly from GitHub — the PCM requires a special XOR-encoded version that only the web app generates. Raw files from the repo will not trigger the autorun.

### Step 1: Run Diagnostics First
1. Open [pcm-forge.com](https://pcm-forge.com/)
2. Go to the **USB Stick** tab
3. Enter your 17-digit VIN
4. Leave **Diagnostic mode** checked (default)
5. Click **Build USB stick** and pick your FAT32 USB stick (Chrome or Edge write straight to it; other browsers download the files, which you copy to the stick's root)
6. Plug the stick in **after the PCM has fully booted** (home screen showing; a stick already in at power-on is ignored). Leave it in until the screen says **DONE**
7. Put the stick back in your computer and open the **Read Stick** tab: it shows what is active now and what the run found (the details are in the `pcm_debug` log and the `pcm_dump` folder on the stick)

### Step 2: Activate Features
1. Review your diagnostic results to see what's currently active
2. Go back to the **USB Stick** tab
3. Uncheck Diagnostic mode
4. Click **Select all** to keep all existing features (or pick individual ones)
5. Click **Build USB stick** and pick your FAT32 USB stick
6. Plug it in after the PCM has booted and leave it until the screen says **RESTART NEEDED**. Then pull it and restart the PCM: hold **INFO + CAR** until the screen goes black (the screen shows both steps). The new features work after the restart. A long press on the power knob is not a restart: it only puts the PCM in standby, so the new activations and boot logo don't load

⚠️ The activation file (`PagSWAct.002`) **replaces all existing activations**. Only the features you select will be active — anything not selected gets deactivated. Always use **Select all** and then add new features on top.

### Step 3: Verify
Press **SOUND + SOURCE** together — if the ENGINEERING feature is activated, the hidden engineering menu will appear. This confirms your activation codes are working. If the menu is not enabled, SOUND just opens the SOUND menu.

### Just Need Codes? (for PIWIS / manual entry)
Use the **Codes** tab — enter your VIN, get all 28 activation codes instantly. No USB stick needed — enter codes manually via PIWIS or the engineering menu.

## Replacement / Used PCMs

If you installed a used PCM from another car, codes made for your own VIN won't work: the PCM checks every code against the VIN stored inside it, which is still the donor car's. Fix this with PCM-Forge alone — no dealer needed.

**1. Find the donor VIN.** Run **Diagnostic Mode** via USB. When the stick comes back, the VIN the PCM has stored is in:
- `pcm_dump_<date>/vin` — a copy of the PCM's `/HBpersistence/vin`, the 17 characters on their own
- `pcm_debug_<date>.log`, under `=== VIN ===`

`PagSWAct_backup_<date>.002` on the same stick is the activation file already on the PCM. `python generate_codes.py <VIN> --show PagSWAct_backup_<date>.002` tells you whether its codes were made for that VIN.

**2. Activate with the donor VIN (recommended).** Build the activation stick as above, but enter the **donor VIN** instead of your car's, and choose **your car's model**. The codes then match what the PCM has stored and the features activate. Nothing on the unit has to change.

**Or move the PCM to your own VIN (not yet bench-verified).** Activate **ENGINEERING** (GEM) with the donor VIN, open the menu with **SOUND + SOURCE**, change the stored VIN to your car's, then re-run PCM-Forge with your real VIN. We have not confirmed the VIN-change step on a bench yet, so prefer the route above. The PCM holds more than one VIN field, and only one of them counts for activation codes: on a bench PCM whose second VIN field had been changed to the car's VIN, codes made for the car's VIN were refused, and codes for the unit's original VIN still worked.

Units without a hard drive (the factory `LOW` build, e.g. Korean-market cars) work the same way: the VIN and the activation file live in the PCM's flash, not on the drive.

**Hybrid screens, steering side, model.** A used PCM also keeps the donor car's variant coding, so a non-hybrid PCM in a hybrid shows no hybrid screens. The engineering menu can change it on the unit itself (PAG.Diagnosis → Writing Variant Coding), with no tester. Step by step: [guides/DONOR-SWAP.md](guides/DONOR-SWAP.md).

**A PCM from another model** (for example a Cayenne PCM in a 911) also keeps the donor model's software, so the 911's cluster shows the map at a quarter size. Switching the PCM's hardware type in the engineering menu and running Porsche's own update (the disc, or the same disc as a USB stick) fixes that. It's step 3 of the same guide, with a [PDF with screenshots](guides/PCM31_Model_Switch_Guide.pdf). Tested on a real 3.43 PCM (Cayenne to 911) on the bench, and on a real 4.76 PCM in a 911, where the map then filled the cluster ([#87](https://github.com/dspl1236/PCM-Forge/issues/87)).

## Offline App (Windows)

**[Download PCM-Forge-Offline.exe](https://github.com/dspl1236/PCM-Forge/releases/download/offline-latest/PCM-Forge-Offline.exe)**
([release page](https://github.com/dspl1236/PCM-Forge/releases/tag/offline-latest), with its SHA256)
— the USB Stick tab as a desktop program, for a workshop PC or a laptop in the garage with
no internet. Nothing is sent anywhere.

- Enter the VIN and pick the model: every activation code appears, double-click to copy.
- **Options** — the same four settings as the web app (speed limits, Siri, search provider).
- **Build activation stick…** — tick the features, pick the USB stick: `copie_scr.sh`,
  `run.sh`, `PagSWAct.002` and the progress splash, exactly as the web app writes them.
- **Build diagnostic stick…** — read-only; the PCM writes its stored VIN and a backup of
  its activations to the stick.
- **Open returned stick…** — shows what the PCM has activated and the VIN it stores, and
  with one click uses that VIN and ticks those features (and sets the options to match),
  so a new stick keeps them.

It covers codes and the activation/diagnostic sticks; the Toolkit modules, and the Read
Stick tab's module reports, stay in the web app. The exe is unsigned, so SmartScreen warns on first run: **More
info → Run anyway**. From source: `python pcm_forge_offline.py` (Python 3 with Tk).

## Back Up, Check, Recover

Before any update or experiment, back up the PCM's whole 64 MB flash — the engineering menu can write it to a USB stick, no programmer needed. **[guides/RECOVERY.md](guides/RECOVERY.md)** covers backing up (the Toolkit's **Flash Backup** stick does it without the menu; about 1–2 minutes), checking a backup or a chip dump with [PCM-Explorer](https://github.com/dspl1236/PCM-Explorer), restoring one region with the PCM's own `flashit`, and bringing back a unit that boot-loops at the logo — worked out with **@Auto1**.

## Command Line

`generate_codes.py` does everything the web app does, from a terminal. Same algorithm, same
files, same bytes — the test suite checks that byte for byte. Useful for scripting, for
inspecting a stick that came back from the car, and for anything you would rather not do by
clicking. Python 3 and the standard library, nothing to install.

```sh
python generate_codes.py <VIN>                              # print all 28 codes
python generate_codes.py <VIN> <USB_PATH>                   # build an activation stick
python generate_codes.py --diag <USB_PATH>                  # build a diagnostic stick
python generate_codes.py --show <PATH>                      # decode a PagSWAct.002
python generate_codes.py <USB_PATH> --from-backup           # rebuild from the car's own backup
python generate_codes.py --list-models                      # model keys for --model
python generate_codes.py --list-features                    # feature names
```

| Flag | What it does |
|------|--------------|
| `--model KEY` | Sets the FeatureLevel, which is the boot logo and model identity |
| `--featlevel-subid HEX` | The same thing by number, for a model the table does not list |
| `--add`, `--remove` | Edit features in an existing `PagSWAct.002`; comma-separated, repeatable |
| `--from-backup` | Rebuild an activation stick from what the car reported, using the `<USB_PATH>` the diagnostic run wrote — its backup and its VIN. Takes no argument; only when that stick holds several backups, name the one to use: `--from-backup PagSWAct_backup_1234.002` |
| `--subid NAME=HEX` | Pick a non-default variant of a feature: a map index, a speed limit (`TVINF=0x0109`), Siri (`SSS=0x0001`), the search provider (`OnlineServices=0x0002`). `--list-features` shows every choice |
| `--no-xor` | Write `copie_scr.sh` unencoded — for inspection only, the PCM will not run it |
| `--quiet` | Codes only, no headings |

The usual round trip, once per car:

```sh
python generate_codes.py --diag /Volumes/STICK        # 1. pull the car's current state
python generate_codes.py --show /Volumes/STICK        # 2. read what came back
python generate_codes.py /Volumes/STICK --from-backup --add SDARS,KOMP         # 3. add to it
```

None of those three needs you to type a VIN. The diagnostic run copies the car's own VIN onto
the stick, and step 3 reads it back from there — which matters with a used head unit, where
the diagnostic run is how you find out what VIN it holds in the first place. Pass one
explicitly if you want to override it; either way it is checked against the backup, so codes
from two different cars cannot end up in one file. `--from-backup` keeps everything the car already had and
adds to it, instead of replacing the lot.

A VIN is checked against ISO 3779/3780 before anything is generated: 17 characters, no I, O or
Q, numeric tail. Anything that is merely suspicious — a non-Porsche WMI, a check digit that
does not add up, a model year outside the PCM 3.1 era — is reported and then ignored, because
none of those is reliable enough to refuse work over.

### Running the tests

Only needed if you change something. `pytest` is the sole dependency and only the tests use it.

```sh
pip install pytest
python -m pytest tests/ -q                                   # all of it (about 15 minutes)
python -m pytest tests/test_generate_codes.py -q             # codes + web-app parity, seconds
python -m pytest tests/ -k factory -v                        # one group
python -m pytest tests/test_generate_codes.py::TestShow -v   # one class
```

What the suite is actually guarding:

- **Real factory codes.** `research/firmware/PagSWAct.csv` holds 487 genuine activation codes
  from 22 cars. The tests decrypt each one with the public exponent — the same operation the
  head unit performs — and require it to yield its own SWID and VIN hash. This is the only
  check in the project that does not share the code's own assumptions, so treat a failure here
  as the algorithm being wrong rather than the test.
- **Parity with the web app.** Feature names, hex values, the ksh payloads and the encoded
  bootstrap are compared against `docs/index.html`. Changing one side without the other fails
  the suite on purpose: the two must emit identical sticks.
- **Line endings.** `payloads/*.sh` must stay LF. A CRLF that reaches the head unit's shell
  stops the script dead, and the failure on the car is silent.

If you add a check, sabotage it once before you trust it: break the thing it is meant to catch
and confirm the test fails. Several tests here passed at first for the wrong reason — a VIN
whose forbidden letter sat where a different rule caught it first, an assertion that matched
the temporary directory's name rather than the output.

## How It Works

### Activation Algorithm
The PCM 3.1 uses a 64-bit RSA scheme to validate activation codes:

```
VIN → 8-position extraction → weighted sum → mod 2^16
Feature SWID + SubID → 4-byte record key
Record key → RSA encrypt with private key → 8-byte activation code
PCM verifies: RSA decrypt with public key → matches record key
```

The RSA keys (N, E, D) were extracted from `CPPorscheEncrypter::verify` in the QNX firmware binary via Ghidra SH4 decompilation. The 64-bit key size makes factorization trivial — the private exponent was recovered in seconds.

### Script Execution
The PCM 3.1 uses the same autorun mechanism as Audi MMI3G: `proc_scriptlauncher` monitors the USB port for `copie_scr.sh`, which is XOR-encoded with a known PRNG seed. The web app handles encoding automatically.

## Platform Architecture

PCM 3.1 shares the Harman Becker HN+ platform with Audi MMI3G+ and VW RNS-850:

| Component | Details |
|-----------|---------|
| CPU | Renesas SH4A (SH7786/SH7785) |
| OS | QNX 6.3.2 (PSP3) |
| Application | `PCM3Root` (native C++ binary, ~6MB) |
| IOC | Renesas V850 with CMX-RTX RTOS |
| Display | 7" touchscreen, 800×480 |
| Storage | Internal SATA HDD |
| Modem | Cinterion AC75i (2G, dead after network shutdown) |
| USB ethernet | `devn-asix.so` (ASIX AX88772) in firmware |
| Autorun | `proc_scriptlauncher` + `copie_scr.sh` via USB |

Note: Unlike Audi MMI3G+ which uses Java/J9 for the UI, PCM 3.1 uses a native C++ application (`PCM3Root`). The IFS images use LZO1X compression inside Harman's `hbcifs` container — decompressible back to a standard QNX IFS with the repo's tooling.

## Project Structure

```
PCM-Forge/
├── docs/                        # The web app's site, pcm-forge.com (client-side, no build)
│   ├── index.html               #   Web app (Codes, USB stick, Toolkit, Read Stick, Maps)
│   ├── guides/                  #   PDF guides the site links (fitting a used PCM)
│   ├── maps/                    #   Map set READMEs, checksums, USB guide PDF (sets download from dl.hausofdub.com)
│   ├── app/manifest.json        #   Auto-generated module index (built from modules/)
│   ├── bootscreens/             #   Boot-logo PNGs offered in the USB builder
│   └── fonts/                   #   Self-hosted webfonts
├── modules/                     # Toolkit modules — each a self-contained USB tool
│   ├── usb-net/                 #   universal ASIX USB-ethernet
│   ├── online-services/         #   online POI search + weather (aha_online)
│   ├── map-check/ zoom-addon/   #   Map Update Check, Map Zoom Support
│   └── sysinfo/ flash-backup/
├── builder/generate_manifest.py # Regenerates docs/app/manifest.json from modules/
├── core/                        # Shared USB payload assets
│   ├── bin/                     #   SH4 helpers (forge_splash3 status screen, forgebox, forge_splash, showScreen, ndr_probe)
│   └── lib/                     #   status images (running/done/activating .png + .bin)
├── guides/                      # DONOR-SWAP.md (used PCM, model switch + PDF), RECOVERY.md, toolkit/ notes
├── generate_codes.py            # CLI code generator — byte-for-byte parity with the web app
├── payloads/                    # ksh scripts the CLI writes to the stick (run_*.sh)
├── tests/                       # pytest: factory codes, web-app parity, stick scripts, Read Stick
├── research/                    # 30+ reverse engineering docs (+ firmware/ Ghidra output)
│   ├── ALGORITHM_CRACKED.md     #   RSA-64 key recovery
│   ├── DISCOVERY_NARRATIVE.md   #   Full RE story
│   └── PCM31_CONNECTIVITY.md    #   LTE restoration guide
├── tools/                       # Host-side RE & firmware-analysis utilities
├── PCM4/                        # Separate PCM 4 / MIB2 research subtree (own README)
├── CLAUDE.md                    # Repo guide & safety conventions for contributors
├── FEATURES.md                  # Feature quick reference
└── LICENSE
```

## Research Highlights

- **64-bit RSA cracked** from QNX SH4 firmware via Ghidra decompilation
- **28 features mapped** with retail costs ($150–$3,500 each)
- **USB autorun mechanism** identical to Audi MMI3G+ (`proc_scriptlauncher`)
- **V850 IOC** reverse engineered (CMX-RTX RTOS, CAN gateway)
- **LTE restoration path** confirmed — `devn-asix.so` driver present in firmware
- **AX88772D workaround** — QNX driver supports USB device ID override
- **Why the unit boots to FM** — not because Bluetooth is slow, but because package 20 `PHONE_AND_BLUETOOTH` ships `RequestState=STOP` and is demand-started. **No Harman platform of this era starts Bluetooth at boot** (the Audi MMI does the same), so A2DP genuinely does not exist when the source is chosen. Which means every decision-layer patch is inert — including [the byte patch we shipped](research/BT_AUX_BOOT_FIX.md), now measured dead on a car and paused. The fix has to ride the connect event. Also explains why `debugTools.sh` does not run at boot: [research/BOOT_ORDER_AND_STARTER.md](research/BOOT_ORDER_AND_STARTER.md)
- **Update discs decoded** — the version ceilings are a dispatch table keyed on hardware ID, not a check; modules are **RSA-1024 signed**, so custom firmware cannot be installed by the OEM updater; and an official update *wipes* amplifier-profile edits and custom bootscreens: [research/UPDATE_DISC_FORMAT.md](research/UPDATE_DISC_FORMAT.md)
- **The HMI is data, not code** — 34 `HBM5` `.mmi` files hold every screen and **44,100 strings in ten languages**; the compressed payloads are stock **LZRW2**; screens resolve to real geometry on an 800×480 display: [research/HMI_MMI_FORMAT.md](research/HMI_MMI_FORMAT.md)
- **PCM 3.0 vs 3.1** — different hardware generations, tools are PCM 3.1 only

## Related Projects

- **[MMI3G-Toolkit](https://github.com/dspl1236/MMI3G-Toolkit)** — Sister project for Audi MMI 3G/3G+ and VW RNS-850. Same Harman Becker platform, SD card delivery. Includes Google Earth restoration, 20+ modules, complete firmware reverse engineering.
- **[DrGER2/MMI3GP-LAN-Setup](https://github.com/DrGER2/MMI3GP-LAN-Setup)** — Original Audi LTE setup method (same adapter works on PCM 3.1)
- **[WillCoder/PCM_31_AUX-BT](https://github.com/WillCoder/PCM_31_AUX-BT)** — Found the BT/AUX boot fix and the `/proc/as` runtime-patch method that our **BT / AUX Fix** module built on (since retired)

## Support

The tools are free and stay free. If one saved you a trip to the dealer, you can [leave a tip](https://hausofdub.com/products/buy-us-a-coffee/).

## Disclaimer

PCM-Forge modifies your PCM 3.1 head unit. The activation tool rewrites `PagSWAct.002` (the original is backed up automatically). The toolkit modules go further: for example **USB Ethernet** loads a network driver and opens telnet and a root shell, and **Map Zoom Support** adds a start-up file to `/HBpersistence`. All of it is designed to be **brick-safe**: everything runs from USB or a live `/proc` / `/HBpersistence` patch, nothing modifies the read-only firmware, and a reboot reverts runtime changes. Still, **use at your own risk**. This project is not affiliated with Porsche, Volkswagen Group, or Harman Becker.

## License

MIT
