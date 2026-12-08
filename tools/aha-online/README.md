# aha-online: the PCM 3.1's Aha app, on the PCM

Source of `modules/online-services/bin/aha_online` (the toolkit's **Online Services** module).

The PCM 3.1's online weather and NAVI online POI search are requests in Harman's **Aha**
protocol to the Aha app on the driver's phone (stock: over Bluetooth SPP, registered as
`/dev/spp1`; the HMI starts an Aha session when that name appears). `aha_online` is the app,
on the unit itself:

1. it takes a free pseudo-terminal of `devc-pty`, sets it raw and registers `/dev/spp1` for it
   (`pathmgr_link`), so the HMI opens it as it opens the phone's link;
2. `aha_core.c` answers the HMI's frames: session start, ping, weather (`0x1C`), local search
   (`0x15`, then `0x07` / `0x08` for the list and the details), images (`0x09`);
3. `net.c` fetches over the unit's network: Open-Meteo (plain HTTP) for the forecast,
   OpenStreetMap's Nominatim (HTTPS, BearSSL, TLS 1.2) for places;
4. with no frame for two minutes it registers the name again on a new pseudo-terminal, which
   starts a new HMI session.

Freestanding C: no libc headers, no floating point, no variable division (the PCM's libc is
reached through stub libraries, `../sh4-toolchain`'s method). Doubles for the HMI are built
from integers (`aha_e7_dbl`, bit-exact against the host's conversion).

| File | |
|---|---|
| `aha_online.c` | main: the pty + `/dev/spp1`, paced writes, options `-d` (demo, no network), `-w host[:port]` (forecast), `-s host[:port]` (search), `-n name` |
| `aha_core.c/.h` | the protocol: frames, sessions, weather, search (JSON parsing, distances, titles) |
| `net.c/.h` | HTTP / HTTPS GET; trust anchors in `tls_anchors.h` (`gen_anchors.sh`) |
| `icons.c/.h` | the weather icons and the search logo, as PNG (`gen_icons.py`, drawn in code) |
| `stub_libc.c`, `stub_libsocket.c` | the names the unit's `libc.so.2` / `libsocket.so.2` give |
| `tlstest.c` | one HTTPS GET from the unit (default: a Nominatim search), to check TLS on a car |
| `test_core.c`, `test.sh` | host test of `aha_core` (gcc, ASan + UBSan) |

## Build

Linux or WSL with `gcc-sh4-linux-gnu`, and BearSSL's source
(`git clone https://www.bearssl.org/git/BearSSL ~/src/BearSSL`, or set `$BEARSSL`):

```sh
bash tools/aha-online/build.sh     # -> tools/aha-online/build/aha_online, build/tlstest
bash tools/aha-online/test.sh      # host test: "all OK"
```

After a rebuild, copy `build/aha_online` to `modules/online-services/bin/`, set `VER` in
`modules/online-services/scripts/online_run.sh` to the new SHA-256 (first 12 hex digits;
`tests/test_online_services.py` says the value) and regenerate the manifest
(`python builder/generate_manifest.py`).

## Notes

- The unit has no `/dev/urandom` or `/dev/random`: TLS is seeded from clock jitter (and
  `/dev/urandom` where one exists). Better entropy is a to-do.
- A clock that was never set (before 2025) is taken as a fixed fallback date for certificate
  checks, and logged.
- The HMI sends the VIN in its session start; it is neither logged nor forwarded.
- Nominatim's usage policy: at most one request a second and an identifying User-Agent
  (`PCM-Forge-online-services/1.1`, pointing at this repo). A repeated search at the same
  place within 60 s is answered from memory; a forecast is reused for 10 minutes.

BearSSL is © Thomas Pornin, MIT licence; it is built from its own source, not copied here.
