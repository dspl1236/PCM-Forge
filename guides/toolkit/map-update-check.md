# Map Update Check

**Status: experimental.** Toolkit module `map-check`. Runs on any PCM 3.1 software.

## What it's for

Run it before the North America 2021/2022 map update (see the Maps tab), and again afterwards.
It reports what is installed and tells you which set fits this PCM:

- the **3.xx set** (software 3.43) or the **4.xx set** (software 4.76), or
- why the PCM isn't ready: no navigation drive, not a North America map, Porsche's terrain data
  missing, or a navigation partition that is too small.

It also checks every map pack of the installed map (Porsche's map, the terrain data, the
2021/2022 update and the optional satellite view). A pack that is missing or incomplete is listed
with the disc that brings it back.

## Map files

It also checks the map files themselves, the way the PCM's own map installer checks a file right
after copying it: the MD5 of three 100 KB pieces of each file (its start, its middle and its end),
here against the released file. When a copied file fails that check, the installer stops with
**Error code 1036 (Data error)**, and running the same install again may not copy that file again.

The report lists every map file it checks as OK, DAMAGED (with the piece that differs) or NOT
READABLE, and names any other file in a pack folder and the map installer's checkpoint files (a
copy it did not finish). A damaged file makes the verdict DAMAGED MAP FILES: please send
`map_check_report.txt` to the project before installing again.

It covers every pack of the released sets (the 2021/2022 update, Porsche's 2012 and 2015 maps,
the terrain and satellite discs), checked or not by a package: after an install stopped with 1036
the update's packs are on the drive but not registered. It reads 300 KB of each file, so it takes
seconds (6 seconds for a whole map on a real 3.43 unit). The sums come from the released discs
(`tools/map-check/make_pack_sums.py`).

## Other software

- **2.47:** it names the 3.xx set. The set and Map Zoom Support work on a real 2.47 unit (both were
  installed while it ran 3.43); installing the set on 2.47 has run in the emulator only.
- **4.73:** it names the 4.xx set, which is tested on 4.73 in the emulator only (from the discs
  and from the USB stick). Updating to 4.76 first is the tested way.
- **Any other version:** it says NOT TESTED and names the tested way. Owners of those units can
  help by sending the report.
- **3.43 and 2.47:** it also reports Map Zoom Support (the *zoom add-on* in the report). The
  two-file 3.xx set needs it, or the map is blank when zoomed out.

## Europe

On a PCM with Porsche's Europe map it checks for the coming Europe update instead (in testing, not
released yet): the Europe terrain packs it builds on, the Europe activation level and the space it
needs, and it lists the terrain and pack folders on the drive. Owners of European cars can help by
running it and sharing the report (it holds no VIN).

## Result

The verdict shows on the status screen for 20 seconds and is written to `map_check_report.txt`
on the stick, with the details.

The check only reads. It changes no maps, settings or software, and it never reads the VIN or the
activation file.

## Tested

It has run on two real cars (software 4.76 and 4.73), on a real 3.43 unit (from its service
console, not a stick), on a real 2.47 unit (from a stick), and in an emulator of the 2.47,
3.43, 4.73 and 4.76 units.

The map file check (1.8.0) has run on a real 3.43 unit with the 2021/2022 map (21 files, all OK),
and on images of two factory drives (Porsche's 2012 and 2015 maps: every file matches the released
discs).
