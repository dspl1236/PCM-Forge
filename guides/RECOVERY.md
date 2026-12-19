# Back up, check, recover — PCM 3.1 flash

Everything a PCM 3.1 runs from lives in **64 MB of NOR flash** on two Spansion S29GL256N
chips: the bootloader, the operating system images, and `/HBpersistence` (your VIN,
activations and coding). An update that goes wrong, or a failing flash sector, can leave
the unit boot-looping at the logo. This page is what we know about getting it back, most
of it worked out with **@Auto1**, who recovered a boot-looping unit himself and shared
every step ([issue #11](https://github.com/dspl1236/PCM-Forge/issues/11)). Thank you.

> **Read this before you write anything to a PCM.** Backing up and checking are
> read-only and safe. Writing flash is not: a mistake in the wrong place needs a
> chip programmer and soldering to undo.

## Flash map

| Address | Region | Notes |
|---|---|---|
| `0x0000000` | IPL | the bootloader — **never write here** |
| `0x0100000` | FPGA | emergency FPGA bitstream |
| `0x01C0000` | IFS1 | QNX boot image (kernel, drivers, PCM3Root) |
| `0x0BC0000` | EMERGENCY | the recovery image (see below) |
| `0x0FC0000` | IFS2 | HMI, navigation core, languages (`PCM3Reload`) |
| `0x3000000` | HBpersistence | **this unit's** VIN, activations, coding |
| `0x3F00000` | UpdateHistory | update records, software IDs |

The same addresses are the `ADR…` folder names on a Porsche update disc.

## 1. Back up first

Do this on a working unit, **before** any update or experiment.

**With a PCM-Forge stick (easiest, beta).** In the web app's **Toolkit** tab, pick
**Flash Backup**, save to a FAT32 stick with 70 MB free, plug it into the running PCM and
**leave it until the screen says DONE** — about **1–2 minutes**. The screen shows
*"Copying flash: 12 of 64 MB"* with the bar moving, so you can see it working.
(The PCM writes to USB sticks slowly in small pieces; the stick copies the flash in
1 MB writes with the stick set to `commit=low` for the copy, about 1 MB/s on a 958.2.
A stick without `bin/fcopy` falls back to `cp`, which takes 30–40 minutes.)

**Keep the PCM on until DONE.** If the car switches the PCM off part-way, the copy is cut
short and you have to start again (the cut-short file is deleted on the next run).

You get `pcm_flash.bin` (the whole 64 MB flash) plus your
activation file and stored VIN next to it. It is read-only — the same read as the menu
option below — and needs no activation. It never overwrites an earlier backup; a copy
cut short (stick pulled, stick full) is deleted on the next run and reported in
`flash_backup.log`.

**From the engineering menu (built into the PCM).** Activate **ENGINEERING** with
PCM-Forge, open the menu with **SOUND + SOURCE**, then **System → CustomerService**
with a FAT32 USB stick inserted:

- **05 Copy 64MB flash contents to USB** — the whole flash, as one 64 MB file ending
  `_flashcontent.bin`. This is the backup that matters. (The PCM runs
  `cp /dev/fs0 /fs/usb0/…`.)
- **04 Write SW Activation info to USB** — your activations decoded to a text file
  (`PCM3UnlockInfo_<date>.txt`: each feature, its code, and whether it is active).
- **06 Copy HBpersistence & UpdHistory to USB** — your persistence and update
  history as plain files.

Keep the stick's files somewhere safe. They contain your VIN — don't post them.

**With a chip programmer** (a unit that no longer boots): read both chips. Programmers
differ in how they lay the two chips out and some add a few bytes; the tools below work
that out for you.

## 2. Check the backup

[PCM-Explorer](https://github.com/dspl1236/PCM-Explorer) checks every region of a flash
dump on its own terms — no update disc needed:

```
python explorer.py nor.bin check                     # a 64 MB dump (e.g. _flashcontent.bin)
python explorer.py nor chipA.bin chipB.bin check     # two chip files from a programmer
python explorer.py nor.bin check "D:/update-disc"    # ...and match each region to a disc
```

IFS1, EMERGENCY and IFS2 should say **OK**. A damaged IFS2 is reported the way the PCM
itself fails: on @Auto1's unit the check said *"decompresses to its end marker but 32
bytes short (68,505,572 of 68,505,604)"*, the exact numbers from his boot log
(`memifs2: Decompression failed: dsize 68505572 dstlen0 68505604`), and it named the file
the damage was in. The desktop app does the same with **Open NOR chips…** / **Open
image…**.

## 3. Restore one region

The PCM carries Harman's own flash writer, **`flashit`** (`/proc/boot/flashit`, also in
the EMERGENCY image). Cut the region you need from your backup and write only that:

```
python explorer.py nor.bin save IFS2 ifs2.bin        # on your computer
flashit -p /dev/fs0 -a 0xFC0000 -d -f /fs/usb0/ifs2.bin   # on the PCM, from a shell
```

`-d` erases the sectors the file covers; it verifies after writing. Rules:

- **Never write below `0x40000`.** That is the IPL. Harman's own flash service warns
  about it, and a bad write there is the one mistake that does need the programmer.
- **Don't raw-write HBpersistence or UpdateHistory on a running unit** — they are
  live filesystems.
- **Restore only what is damaged**, from a backup of **the same unit**. Another
  unit's persistence region carries that unit's VIN, activations and coding.
- Keep the power stable while it writes.

From a programmer instead: `tools/nor_repair.py` can splice one region into a chip dump
and split it back into chip files — see `python tools/nor_repair.py --help`.

## 4. A unit that won't boot

What @Auto1 used, from the PCM's serial console (UART). At the IPL (bootloader) you can
tell it which image to start:

- **`boot 801c0000`** — start IFS1 directly. The flash is mapped at `0x80000000`, so this
  is flash address `0x1C0000`. This got his unit out of a dark-screen emergency loop.
- **`boot 80bc0000`** — start the EMERGENCY image, the factory recovery. It brings up
  the display, the DVD drive, USB and the network, then looks for an update (the code
  checks for a disc in the drive first, then USB), reads its `.def`, checks your unit's
  hardware ID, and flashes it (*"Emergency update successfully finished"*). Which `.def`
  it reads is covered at the end of the next section.

### Connecting to the serial console

The console is on the 10-finger gold **edge connector** on the main board, next to the
ST10 chip. The fingers are numbered 1 to 10 on both faces: **LS** is the solder side
(*Lötseite*), **BS** the component side (*Bestückungsseite*).

| Finger | Signal | Connect to |
|---|---|---|
| LS 10 | GND | adapter GND |
| LS 5 | PCM TX | adapter RX |
| BS 5 | PCM RX | adapter TX (through the switch below) |

- **3.3 V TTL, 57600 baud, 8N1, no flow control.** Leave the adapter's 3.3 V/VCC pin
  unconnected. A 5 V adapter needs a voltage divider on the line into the PCM's RX
  (listening alone is safe without one).
- **Counting:** find LS 10 with a continuity tester to ground. TX is the sixth finger
  from it (10, 9, 8, 7, 6, 5). BS 5 sits directly behind LS 5 on the other face.
- A card-edge clip may not make good contact; thin wires soldered to the fingers are
  more reliable.

**Getting the IPL prompt.** The IPL only waits for commands if the PCM's RX is held at
GND at power-on; otherwise it boots the images in flash. Wire BS 5 to the middle pin of
a small changeover (SPDT) switch, with one side to GND and the other to the adapter's
TX. Power on with the switch at GND, then flip it to TX: the IPL answers with `=>`.
`help` lists its commands, `scan` lists the images in flash (application IFS at
`0x801c0000`, EMERGENCY at `0x80bc0000`), and `boot <address>` starts one (above).

**The QNX shell.** Without the GND trick the same line becomes the QNX console once the
unit is up: wait about a minute after power-on, then press Enter for the prompt. Type
slowly, or paste with a delay between characters. A long line sent in one go can arrive
garbled, and a garbled shell line can do something you didn't type (a stray `>` turns
it into a command that overwrites a file).

Audi's MMI 3G recovery guides describe the same pinout on the same Harman platform.

### Updating from a USB stick instead of the disc

@Auto1 reinstalled 4.76 on a running unit from a stick. Since then we traced what the
engineering menu's update items do, and ran stick updates in the emulator (pcm-emu) on
4.73, 4.76 and 3.43. *Through item 01, a real 3.43 unit has reinstalled 3.43 from the
ready-made stick below. Updating to a newer release from a stick (4.73 to 4.76) has run in
the emulator only.*

**The ready-made stick.** The whole 2015 update disc, file for file, as one image for an
8 GB or larger stick: https://dl.hausofdub.com/PCM/Update/PCM_NA_20150721_USB.zip (3.2 GB).
Unzip it and write `PCM_NA_20150721_USB.img` to the stick with balenaEtcher or Rufus (DD
image mode); this erases the stick. Every unit finds its own `.def` on it, as on the DVD.
On a real 3.43 unit it reinstalled 3.43 in about 2 minutes: like the DVD, it rewrote only
the configuration and ran the drive check. In the emulator it also took a 4.73 unit to 4.76.

| File | SHA-256 |
|---|---|
| `PCM_NA_20150721_USB.zip` | `1add619c66d41f2446aa7f05e7ed201f25c712e6415ba822b3aa166c6a017f50` |
| `PCM_NA_20150721_USB.img` | `add5bab7701e0ead6efbc9da1aa58019bac4c0aadd9babcb327012cb12ec5504` |

**Or build the stick yourself.** FAT32 (the PCM can't read NTFS or exFAT). Copy two things
from the update disc (`PCM_20150721`) to its **root**, unchanged:

| Software on the unit now | `.def` file | Folder |
|---|---|---|
| 4.73 or 4.76 | `PCM31RDW400.def` | `PCM31RDW400` |
| 3.43 | `PCM31RDW300.def` | `PCM31RDW300` |

The PCM only looks for the `.def` named for the release it is running. Other releases
and markets follow the same pattern (e.g. `PCM31RDW200.def` on 2.47, `PCM31ARB400.def`
on ARB 4.x), but only the rows above have been run. `HBUPDATE.DEF` and
`pcm_update.disc` are not needed on a stick; extra files do no harm.

**On the unit.** Activate **ENGINEERING**, then hold **SOURCE** and press **SOUND**, and
open **SoftwareDownload**:

1. Wait until the list shows **05 Versions of PCM…** (your unit's hardware ID). Pressed
   before that, 01 only shows *"Please wait..."*.
2. **01 Start USB-SoftwareUpdate**, confirm the warning, then confirm *"Update to version …?"*.
3. Leave the stick in. The PCM restarts twice and ends with *"System successfully updated
   to version …"*. It only reads the stick, never writes to it.

**You don't need item 04.** All **04 Activate HBUPDATE.def on USB** does is copy the
`.def` you pick onto the name your release looks for, byte for byte. Picking
`HBUPDATE.DEF` there on a 4.x unit is a trap: that file lists only the older `01` units
(1.35/2.47), so the update restarts, finds nothing for your hardware ID and stops with
*"System update aborted due to error 3000"* (nothing is flashed). **03 Remove
HBUPDATE.def from USB** renames `HBUPDATE.DEF` to `HBUPDATE.def.backup` and deletes
`pcm_update.disc`, so the PCM plays the stick as music again. *"Wrong update medium!"*
comes only from a disc in the drive, never from a stick.

**Leave the engineering menu's Harddisk > "3 init" alone** ("initialize partitions &
format"). On a production unit it formats nothing, but it unmounts the whole drive, the map
included, until the next restart ([details](../RELEASES.md#updating-across-releases)).

To install a different release than the one running, its `.def` still has to sit under
the name your current release looks for (that is what 04 does), and it must list your
hardware ID from item 05. 4.x releases list only `02` units.

**Reinstalling the same version won't repair a damaged image.** The update skips every
part recorded as already at that version, without checking what is actually in flash. Only
the configuration is always rewritten (on 3.43 the drive check runs too; in the emulator,
4.76 also rewrote the I/O controller).

**For the EMERGENCY image.** It opens the `.def` named by the last update (item 01
records it), or `HBUPDATE.DEF` on a unit that has never been updated. So a recovery stick
should carry your `.def` twice: under its own name, and a copy renamed to `HBUPDATE.DEF`.
*(Read from the code; the emergency image has not been run yet.)*

### From 2.47 to 3.43 by USB stick

Porsche's 2015 disc can't do this: a 2.47 unit reads only `PCM31RDW200.def`, 2.47's own
install list, so the disc just reinstalls 2.47. **Experimental:** a stick can, because the
unit installs whatever list sits under that name, as long as it lists the unit's hardware
ID. Two real units so far (December 2026): one went from 3.43 down to 2.47 and back up to
3.43; one car that came with 2.47 reached 3.43 but ended with error 2302 (the speech data).
Running the same stick again should clear that error; so far that is shown in the emulator.
Results from more cars are welcome ([issues](https://github.com/dspl1236/PCM-Forge/issues)).

**Step by step, with screenshots:** [PCM31_247_to_343_USB_Guide.pdf](PCM31_247_to_343_USB_Guide.pdf).

**The stick.** FAT32. From the 2015 update disc (`PCM_NA_20150721.ISO`; Windows opens an ISO
with a double click), copy to the stick's root:

- the `PCM31RDW300` folder, unchanged;
- `PCM31RDW300.def`, unchanged;
- a second copy of `PCM31RDW300.def`, renamed to `PCM31RDW200.def`.

Keep both names. A 2.47 unit reads `PCM31RDW200.def`, so that copy does the upgrade. If the
upgrade ends with an error, the unit may be on 3.43 already and reads `PCM31RDW300.def`, so the
same stick runs again. To check the stick: `PCM31RDW300` holds 614 files in 166 folders
(560,851,921 bytes), and both lists have the SHA-256
`8413d610c17b62fe3fe3745071fa530887066888e2bda52f1f542decca4cd801`. A ready-made image of
this stick exists for testers: ask in the [issues](https://github.com/dspl1236/PCM-Forge/issues).

3.43's list covers every Rest of World unit 2.47 runs on (`PCME` and `PCMG`, `01XX0919` and
`01XX0920`). China and Arabic units read their own lists; those haven't been tried.

**Before you start:** run the Flash Backup stick (the update rewrites most of the flash), keep
the engine running or a charger connected, switch the audio to the radio with nothing else in
the USB port, and activate **ENGINEERING**.

**On the unit**, as for any stick update above: SOURCE + SOUND, **SoftwareDownload**, wait for
**05 Versions of PCM…**, then **01 Start USB-SoftwareUpdate**. The prompt offers
`PCM31_V343_RDW`. All six modules go in (emergency image, I/O controller, drive check,
application, hard-disk module, configuration) in about 12 minutes of flashing; the PCM
restarts twice and ends with the success message. Instead of the normal update screen, the
blue *Emergency Update* screen may come up; one car did that. Let it run.

**If it ends with an error:** photograph it, confirm it, and run the same stick again. The
version screen can still say V2.47 after an error even though the software is 3.43: it shows
the last update that ended without one.

**The drive needs nothing.** 2.47 reads only QNX4 partitions, so a 2.47 car's drive is QNX4
already, and 3.43 reads QNX4 too. (Going the other way, from 3.43 to 2.47, needs QNX4 data
and share partitions; see [RELEASES.md](../RELEASES.md#updating-across-releases).)

**You may not need 3.43 for the new maps:** the 3.xx map set and Map Zoom Support also work on
2.47 (one real unit so far). A car still on its first map may need Porsche's terrain discs
first: run the Map Update Check.

## 5. After an update

- **The release must list your unit.** Every update disc names the hardware IDs it
  installs on (e.g. `PCME02XX1221`). 4.x releases only list `02` units.
- **Check the result**: the PCM's system-info screen lists each software part with
  **VALID / INVALID**. One INVALID line means a half-applied update.
- **An update deletes some of your files**: custom boot screens, audio-mixer settings,
  trace profiles (the disc's `clean_up_app` script). Back them up first (step 1).
- **Coding may need redoing.** After @Auto1 moved a unit from 4.73 to 4.76, AUX
  (Bluetooth) and Jukebox were gone — those are coding entries (`Auxiliary_Input`,
  `Bluetooth`, `Mehrausstattung`, `Variantencodierung`), written with PIWIS or a tool
  that can code the PCM.
- **An update also rewrites factory files in `/HBpersistence`.** The 4.x application
  module installs its own copies of `debugTools.sh`, `audiomixer-settings.txt`,
  `TouchCalib.bin`, the coding defaults (`CVALUE*.CVA`), trace profiles and more.
  Anything you added to `debugTools.sh` (the start-up script some tools hook into) is
  gone afterwards, and the touch-screen calibration goes back to the factory file, so
  put your own changes back after an update. The activation file (`PagSWAct.002`) and
  the VIN are not on the list: activations survive an update.

## Credits

- **@Auto1** — the IPL boot commands, the emergency-update route, the engineering-menu
  flash backup, and the first real flash dump our tools were tested on.
- **umlautian** (Rennlist, "PCM3.1 reboot problem repair attempt") — the console pinout
  and the RX-to-GND switch that gets the IPL prompt.
