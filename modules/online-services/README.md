# Online Services (PCM 3.1)

**Software 4.76 only, for now.** Older software (1.xx-3.xx) has no Online Services feature: on a real 3.43 unit the HMI never opened the link, so `aha_online` only waited. Other 4.xx versions have not been tried.

Brings the PCM 3.1's own online services back, with no phone:

- **NAVI › POI › Online search**: type a name ("Starbucks", "fuel"), get the nearest places
  with their street, city, phone and distance, and *Calculate routes* to one. Places come from
  OpenStreetMap (Nominatim), searched within about 40 km of the car; the ten nearest are listed,
  titled "name - street" so branches of one chain can be told apart.
  Roads are left out of the list. The speller has no apostrophe key, so when a search finds
  few places it is also tried with one ("LOWES" as "LOWE'S", "WENDYS" as "WENDY'S"), a second
  later, and the answer with more places is shown.
- **Online weather** (INFO): current conditions and a three-day forecast from Open-Meteo.

## Why it was dead, and what this does

The PCM never fetched these itself. It sent them as requests in Harman's **Aha** protocol to
the Aha app on the driver's phone, over Bluetooth, and the app answered from Aha's servers.
The app and the servers are gone, so the Online search button stays greyed out.

`aha_online` is a stand-in for that app that runs **on the PCM**. It gives the HMI the same
serial link the phone's would (`/dev/spp1`, on a pseudo-terminal), answers its requests, and
fetches the data over the PCM's own internet: the **USB Ethernet** module (a router, or a
Wi-Fi bridge such as Iris). HTTPS (BearSSL, TLS 1.2) for the search; the forecast is plain HTTP.

## Needs

- **USB Ethernet with internet** (the usb-net module). For *Every boot*, set up usb-net's
  *Every boot* too, on this stick or an earlier one: without it there is no internet after a
  restart and aha_online waits for nothing.
- **The Online Services activation** (SWID `0x0111`; the Codes tab or `generate_codes.py`),
  on firmware that has the feature (v4.76).
- Not with a phone's own Aha link at the same time (both want `/dev/spp1`).

## Modes

| Mode | What it does |
|---|---|
| **Every boot** (default) | Copies `aha_online` (~150 KB) and `aha_hook.sh` to `/HBpersistence`, adds one line to `debugTools.sh` (a script the PCM runs late in every boot; backup `debugTools.sh.aha-orig`), and starts it now. A first install wants 768 KB free there. An existing line that runs `aha_hook.sh` is kept. |
| **This session only** | Copies both to `/dev/shmem` (RAM) and starts them. Nothing is written to the PCM; a restart undoes it. |
| **Remove** | Stops `aha_online`, deletes its files and its line in `debugTools.sh` (only that line: usb-net's stays). |

At boot, `aha_hook.sh` waits up to 10 minutes for an address on the adapter (`en5`, `en0`,
`en1` or `en2`) and a default route, then starts `aha_online`. With no internet it does not
start, so the PCM stays exactly as stock (XM weather, greyed online search).

The stick writes `pcm_online.txt` (what it did and what it found: internet now, usb-net
every-boot present, free space) and a line in `pcm_ran.txt`. The Toolkit's end page shows
**DONE** (*INSTALLED*), **ACTIVE UNTIL RESTART** (*STARTED*, this session only), **NOT READY**
(*WAITING FOR INTERNET*, or installed while USB Ethernet is not set up for every boot, so a
restart leaves it without internet) or **FAILED**. On the PCM, `aha_online` logs
to `/dev/shmem/aha_online.log` (RAM).

## Privacy and fair use

What you search for and the car's rough position (to about 10 m) go to OpenStreetMap's
Nominatim over HTTPS; the same position, for the forecast, to Open-Meteo over plain HTTP.
Never the VIN: the HMI sends it at session start, and aha_online neither logs nor forwards it.
Both are free public services: Nominatim asks for at most one request a second (a person
typing searches is far below that, and a repeated search at the same place within a minute is
answered from memory). Their data: © OpenStreetMap contributors (ODbL); weather data by
Open-Meteo.com (CC BY 4.0).

## Tested

958.2 Cayenne, PCM 3.1 v4.76, Iris Wi-Fi dongle (usb-net *Every boot · Iris*), installed by
hand with the same files: cold boot → aha_online up, NAVI online search lists ten places with
streets, details, route calculation and guidance; online weather shown. HTTPS to Nominatim in
0.6–2 s. Stick install (Every boot) tested on the same car on 12-08: it replaced the hand-installed copy, kept the hand-made boot line, and the new copy answered searches. The 1.2 upgrade (roads out, apostrophe retry) went on through the same script.

The screens still say "powered by Google" (the HMI's own artwork). The search logo the HMI
asks for is served but was not seen on screen.

## Source

`tools/aha-online/` (C, built with the Linux `sh4-linux-gnu` toolchain and stub libraries, no
QNX SDK; BearSSL from source). `bin/aha_online` is that build; `online_run.sh`'s `VER` names
its SHA-256 (the test suite checks they match).
