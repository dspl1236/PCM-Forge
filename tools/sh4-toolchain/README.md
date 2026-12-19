# sh4-toolchain — build & run your own code on a PCM 3.1 (no QNX SDK)

The PCM 3.1 head unit is a **Renesas SH4A running QNX 6.3.2**. Harman never
shipped an SDK, and the on-unit libraries are symbol-stripped — so historically
you couldn't build a binary that runs on it. This toolchain solves that with
nothing but the stock Linux `sh4-linux-gnu` cross-compiler.

## How it works

Three pieces:

1. **`crt.S`** — a minimal C runtime. Provides `_start`: reads `argc`/`argv` off
   the stack, calls `main`, then `_exit(main())`. No glibc startup needed.
   **`crt_libc.S`** is the full one, for programs that use stdio, the heap or the
   environment: it does what a real PCM binary's `_start` does (`__set_fpscr`,
   `_init_libc(argc, argv, envp, auxv, exit hook)`, then `exit(main(...))`, so
   stdout is flushed). `build.sh` picks it by itself when the source calls
   `printf`, `snprintf`, `puts`, `fflush`, `malloc`, `calloc`, `realloc`, `getenv`
   or `fopen`.
2. **`stub_libc.c` / `stub_libgf.c`** — tiny **SONAME stub** shared objects. They
   export just the *names* of the libc / libgf functions we call (plus the right
   `SONAME`). You link against these. At load time the PCM's own `ldqnx.so.2`
   rebinds every import to the **real** `libc.so.2` / `libgf.so.1` on the unit —
   so the stubs never actually run; they only satisfy the static linker.
3. **`build.sh`** — wires it together: builds the stub(s), compiles your `.c`
   `-ffreestanding`, assembles `crt.S`, and links a QNX SH4 LE ELF with the
   `/usr/lib/ldqnx.so.2` interpreter.

The result is a real, dynamically-linked QNX executable that calls the unit's
actual system libraries — built entirely off-target.

## Build

```sh
# one-time: apt install gcc-sh4-linux-gnu   (Debian/Ubuntu/WSL)
./build.sh hello_libc.c     # -> ./hello_libc (QNX SH4 LE ELF): start here
./build.sh app_oil.c        # -> ./app_oil
./build.sh bt_fix.c
```

**Start with `hello_raw.c` and `hello_libc.c`.** `hello_raw` is freestanding (raw
`write`, `getpid`, `time`). `hello_libc` uses the unit's own stdio, heap and
environment (`snprintf`, `strlen`, a 64 KB `malloc`/`free` check, `printf`,
`getenv`, `envp`), announcing each stage with a raw `write()` first, so a failure
names its stage. Both passed on a Porsche PCM 3.1 (958.2, 4.76) and on an
**Audi MMI 3G+** (K0942_3, MU9411) on 2026-11-26, the same binaries on both,
built with Ubuntu 24.04's `gcc-sh4-linux-gnu` 13.3. Neither writes anything.

`build.sh` auto-adds the libgf stub when your source calls `gf_*`. Copy the
output to a FAT32 USB, then run it from the PCM shell (telnet/serial) as root.
Everything here is **RAM-only** — nothing writes to flash, a reboot is always a
clean slate.

## What's here

**Framework**
| file | purpose |
|------|---------|
| `crt.S` | minimal SH4 `_start` runtime |
| `crt_libc.S` | full `_start` that initialises libc first; chosen automatically for stdio/heap/environment |
| `stub_libc.c` | SONAME stub for `libc.so.2` (open/read/write/devctl/IPC…) |
| `stub_libc_stdio.c` | the rest of the `libc.so.2` stub: stdio, heap, strings, `getenv`, the start-up calls. Added only with `crt_libc.S`, so the freestanding tools (and the shipped `forge_splash`, `fcopy`, `nettest`) still build byte for byte as before. Add a line for any other libc function you call |
| `hello_raw.c`, `hello_libc.c` | the two test programs above |
| `stub_libgf.c` | SONAME stub for `libgf.so.1` (the `gf_*` graphics API, incl. surface‑attach + blit) |
| `build.sh` | one-command cross-build + deploy hint. Links the compiler's own `libgcc` last, for helpers such as 64-bit division; a program that needs none of them links exactly as before |
| `font8x16.h`, `font12x24.h`, `font8x16b.h`, `font12x24b.h`, `font24x48.h` | the bitmap fonts the status screens draw text with (8×16 and 12×24 regular and bold, 24×48 bold), made from Cascadia Mono v2407.24 by `gen_fonts.py`. Cascadia Mono is © Microsoft and licensed under the SIL Open Font License 1.1, so these derived fonts are too: see `FONTS-OFL.txt`. Make them from the font in Microsoft's GitHub release (`CascadiaCode-2407.24.zip`, `ttf/static/CascadiaMono-Regular.ttf` and `-Bold.ttf`), not from the copy that comes with Windows |
| `make_img.py` | host-side baker: PNG → raw `PFIM` blob for `showimg` (Pillow, CLI) |
| `pfim_tool.py` | desktop **GUI** (Tkinter + Pillow) to view *and* create `PFIM` blobs — see below |

**Probes & runtime tools**
| file | purpose |
|------|---------|
| `lmgr_probe.c` | reverse-engineered layermanager connect/register probe — proves the cross-build runs and whether a 2nd display layer is free |
| `bt_fix.c` | universal self-locating BT/AUX boot patcher (retired; see `../bt-aux-fix` for the revert script and `research/BT_AUX_BOOT_FIX.md`) |
| `ch8read.c` | reads the raw Harman input stream off `/dev/ipc/ioc/ch8` |
| `dsi_probe.c` | attaches to the `KeyInput.SPHKeyInput` service via the DSI servicebroker |
| `dsi_client.c` | full staged DSI input listener (touch/key), diagnostic-first |

**Graphics / custom UI**
| file | purpose |
|------|---------|
| `lmgr_draw.c` | connect → register → getvfb → paint a rect on our own layer |
| `lmgr_overlay_safe.c` | small cooperative overlay + **clean teardown** (the anti-snow lifecycle) |
| `app_oil.c` | first real on-glass UI — an "oil service" screen drawn entirely from `gf_draw_rect` + the bitmap font |
| `app_forge.c` | multi-page toolkit shell (home/oil/info), Show-once + UpdateVfb page switching |
| `showimg.c` | display a raw image (PNG→`PFIM` blob) on the glass via `gf_surface_attach` + `gf_draw_blit2` — the Porsche-native `showScreen` replacement (`research/SHOWSCREEN_PORSCHE_COMPAT.md`) |
| `forge_splash.c` | the RUNNING → DONE status splash USB sticks showed before v3 (`core/bin/forge_splash`; sticks now ship `forge_splash3`, and their run.sh still falls back to this one). v2 animates: pulsing dots, the current step, real elapsed time and a progress bar fed from `forge_progress` next to the done-flag (`n/m label`, `a-b/m label` for a long step the bar creeps across, `m`=100 shows a percentage; SysInfo writes time-weighted percentages). Restores the OEM screen with no black. `./build.sh forge_splash.c` reproduces the shipped binary byte for byte. **MMI 3G+ build:** `EXTRA_CFLAGS=-DFORGE_MMI ./build.sh forge_splash.c mmi_splash` gives the MMI3G-Toolkit's `mmi_splash`: a full-screen 800x480 layer with the 480x240 panel's live band centred, the toolkit's red/green/amber palette, the MMI's LayermanagerV2 state format (`Displayable id: N`), surface id 0 as a real buffer, and a FAILED screen (6th argument `fail.bin`, shown when the done-flag starts with `F`), and a module's note on DONE (`forge_note` beside the flag: one line, e.g. "GEM on: restart the MMI, then CAR + BACK"). Car-tested on an Audi A6 (K0942_3), 2026-11-26. Everything MMI-only is under `#ifdef FORGE_MMI`, so the PCM build is unchanged |
| `forge_splash3.c` | the full-screen status screen of every stick (`core/bin/forge_splash3`, v3): Toolkit, activation (one row, ends on RESTART NEEDED) and diagnostic (one row, ends on DONE). Same command line as v2; on an 800x480 layer it lists the stick's modules (`forge_modules`, written by run.sh before it starts), ticks them off (`forge_current`, each module's `forge_progress` / `forge_detail`), keeps each module's result (`forge_result.<n>`: `ok` / `session` / `notready` / `restart` / `fail`, or run.sh's `skip` for a module whose required module failed) and ends on the worst one: DONE, ACTIVE UNTIL RESTART, NOT READY (amber: a check that worked and found something to do first, such as the Map Update Check on older software), RESTART NEEDED (waits for the stick to be pulled) or FAILED. Falls back to the 480x240 v2 page when the unit refuses the big layer. The protocol is in the comment at the top of the file. Fonts: `font8x16.h`, `font12x24.h`, their bold forms `font8x16b.h`, `font12x24b.h` (bold text uses the real bold font, not a doubled regular one), and `font24x48.h` (Cascadia Mono, see above). `./build.sh forge_splash3.c` reproduces the shipped binary byte for byte. Car-tested on a 2016 Cayenne (4.76), 2026-12-10 |
| `fcopy.c` | copy with a chosen block size and time it (`fcopy SRC DST BLOCK_KB MAX_SECONDS [MAX_KB]`). Flash Backup ships it (`modules/flash-backup/bin/fcopy`): 1 MB writes make USB-stick writes ~30x faster than `cp`. `./build.sh fcopy.c` reproduces the shipped binary byte for byte. `../usb-speed-test/` is the test that measured it |
| `ping.c` | ICMP echo: `ping [-c n] HOST` (default 4, 2 s per reply), one line per reply, then loss and min/avg/max ms (the PCM's clock ticks in ms, so `<1 ms` is possible). Raw socket, so run as root. Exit 0 any reply, 2 no DNS answer, 5 no socket, 6 no replies. USB Ethernet ships it (`modules/usb-net/bin/ping`). `gcc -DHOST_TEST` builds it for Linux to test against a real network |
| `fetch.c` | HTTP GET: `fetch URL [FILE]` prints the status line (and `Location`/`Content-Length`), then bytes, ms and kbit/s; saves the body to FILE (`-` = the screen), or discards it as a speed test. HTTP/1.0, no HTTPS. 10 s to connect, 15 s of silence while reading. Exit 0 for 2xx, 2 no DNS, 3 timeout, 4 connect failed, 7 not 2xx, 8 cannot write. USB Ethernet ships it (`modules/usb-net/bin/fetch`); `gcc -DHOST_TEST` builds it for Linux |
| `nettest.c` | internet check, as the PCM has no working `ping`/telnet/nslookup: `nettest HOST [PORT]` looks the name up (through `/etc/resolv.conf`) and opens a TCP connection (5 s timeout). Exit 0 connected, 2 no DNS answer, 3 timeout, 4 refused. USB Ethernet ships it (`modules/usb-net/bin/nettest`). Uses the `libsocket.so.2` stub, which `build.sh` adds when a source calls `socket(`/`gethostbyname` |
| `forgebox.c` | the commands a PCM 3.1 lacks, or has only on some software versions, in one program (`core/bin/forgebox`, 71 KB): `basename cmp cut date dirname env head md5sum printf readlink rmdir seq sha256sum sort stat strings sync tail tee timeout tr uname uniq wc which`, plus `reboot` and `smart`. Run `forgebox APPLET ARGS`, or call a copy or link named after the applet; `forgebox --list` lists them. Every stick the web app, `generate_codes.py` and the offline app build carries it as `bin/forgebox`: the stick's `run.sh` copies it to RAM and checks that it runs, and the scripts call it as `"$FB" APPLET` (`FB=:`, which does nothing, on a stick without it). They use `date` for the backup's and the reports' names (no longer all `nodate`, so a second run keeps the first run's backup), `sync` after writing (the scripts' `sync` never ran: no PCM has one), `md5sum` for System Info's amplifier check and, with `-s SKIP -n BYTES`, for the Map Update Check's three pieces of each map file, and `smart` for System Info's drive health; the Toolkit's `run.sh` hands it to the modules as `$FORGEBOX`. No stick calls `reboot` yet. Each takes the everyday options of the GNU tool and prints the same output; `tests/test_forgebox.py` checks them against output worked out in Python, and `date` shows the time but never sets the clock. It imports only functions that the `libc.so.2` of 1.35, 2.47, 3.43 and 4.76 all export, and it ran on all four in the emulator and on a real 3.43 unit. `timeout` stops a command that hangs (SIGTERM, then SIGKILL 2 s later; exit 124), so a script can call something that might not come back. **`reboot`** restarts the unit the way its own software does at the end of an update: it tells the IOC on `/dev/ipc/ioc/ch2` that the main CPU is ready for a reset and asks for a system reset. Before that it syncs and holds the NOR flash quiet with devf-generic's lockdown (the call memifs makes at every boot), so the reset does not land in the middle of a flash write. If the IOC does not reset the unit within `-w` seconds (1 to 15, default 10), it puts everything back. `-t` opens what it needs and sends nothing; `-u FILE` waits until a file on the stick is gone, so a stick's script restarts the unit only once the stick is pulled. Use it with the screen on. In the emulator it restarted 3.43 and 4.76 (PCM3Root, dev-ipc and devf-generic are the real programs there, the IOC is a model). On a real 3.43 unit it restarted the unit as well (run over telnet; the next boot gave the IOC's system-reset wake-up reason). **It has not run on a real 4.76 unit, or from a stick with `-u`, yet**. **`smart`** reads the drive's own health record (SMART) from any drive, a replacement SSD too, where the PCM's `readsmart` reads only the factory hard drives it knows. It asks the same way `readsmart` does: through the disk driver's SCSI pass-through (`devctlv`, `DCMD_CAM_PASS_THRU`), one ATA PASS-THROUGH (16) command each, and only reads: IDENTIFY DEVICE, SMART RETURN STATUS, READ DATA, READ THRESHOLDS and READ LOG 01h/06h. It prints the model, SSD or hard drive, the transfer mode in use (a real 3.43 unit runs its hard drive in multiword DMA 2), whether it is a SATA drive (on the PCM's IDE port, an adapter), the drive's own verdict, every attribute, and the last errors in the drive's error log with the command and sector each failed on; never the serial number. `-o DIR` keeps the raw sectors as `smart_*.bin` with the serial number and world wide name blanked; `-f DIR` reads them instead of a drive. It ran on the real 3.43 unit's Toshiba MK4050GAC; `tests/data/smart/` holds that drive's sectors. `gcc -DFB_HOST forgebox.c` builds it for Linux, where `reboot` only reads its options and `smart` reads only `-f DIR`. `./build.sh forgebox.c` reproduces the shipped binary byte for byte |

## Images — the PFIM blob tool

`showimg` displays a raw **PFIM** blob: a 24-byte little-endian header
(`magic 'PFIM' | W | H | gf_format | stride | bpp`) then raw pixels. `make_img.py`
bakes one from the command line; **`pfim_tool.py`** is a small desktop GUI for the
same job, plus inspection:

```sh
python pfim_tool.py          # needs: pip install pillow  (Tkinter ships with Python)
```

- **Create** — open a PNG, set the size (default 480×240) and channel order, get a
  live WYSIWYG preview (the bytes decoded back, so it shows exactly what you write),
  then **Save .bin**. *Save all 4* writes every 8888 order at once.
- **Inspect** — open a `.bin` to read its header and render it. **Compare all
  formats** shows the same bytes under every channel order at once: if the car
  shows swapped colors, whichever panel looks right is the `--format` you need, and
  **Save-as** re-bakes to it with no original PNG required.

Because `gf_format` travels *in the header*, trying another order is a re-bake, not
a recompile — and `pfim_tool.py`'s output is byte-identical to `make_img.py`.

## Safety notes

- **Cooperative layers only.** Register a component-sized layer (480×240),
  never full-screen — fighting PCM3Root's layer 0 causes the oil/media/snow
  rotation. The examples probe down from 480×240.
- **Always tear down cleanly.** Unregister your displayable *before* exit so the
  compositor stops scanning your freed surface (a dirty exit leaves CRT "snow"
  that survives a soft power-off). `lmgr_overlay_safe.c` documents the ordering;
  the apps install a fault handler that unregisters on SIGSEGV/BUS/FPE/ILL.
- Nothing here touches read-only flash. Worst case is a reboot.

Built and validated on a Cayenne (958) PCM 3.1. Input (`dsi_*`, `ch8read`) is
diagnostic — protocol documented, on-car decode calibration ongoing.

**Audi MMI 3G+ / VW RNS-850:** the same Harman platform (SH7785, QNX 6.3.2,
`ldqnx.so.2`, `libc.so.2`), and the test programs above run there unchanged. The
graphics and input tools talk to PCM-specific services and have not been tried
on an MMI.
