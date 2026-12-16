# Map Zoom Support (software 3.43 / 2.47, 6.24+ maps)

**Status: experimental.** Toolkit module `zoom-addon`. The stick's status screen, its report and
the Map Update Check still call it the *zoom add-on*.

## What it's for

The North America 2021/2022 map update (the 3.xx set, see the Maps tab, step 5) stores the road
map in two files. Software 3.43 and 2.47 can't read the second file by themselves, so the road
map is blank when you zoom out past about 2 mi (or shows only satellite imagery, if that pack is
installed). This module adds a small program (gd2map, about 70 KB) that starts at every boot and
lets the PCM read it. After the next restart the map has full detail at every zoom step.

Software 4.76 draws the full map by itself and doesn't need it.

## Modes

- **Install** copies the program to `/HBpersistence/gd2map` and adds one start-up line to
  `/HBpersistence/hdd_ready.sh`. It never touches the firmware. It also updates an older install.
- **Switch off** / **Switch on** keep the files and only turn it off or on.
- **Remove** takes everything out again.

Every change works from the next restart: pull the stick, then hold **INFO + CAR** together until
the screen goes black.

## Checks

It refuses, and changes nothing, on any other software and on a PCM without the two-file 3.xx set.
The result shows on the status screen and in `zoom_addon_report.txt` on the stick. The Map Update
Check reports whether it is working.

An official Porsche software update rewrites files in `/HBpersistence`; if one is ever installed,
check with the Map Update Check and install this again if needed.

## Tested

- **3.43:** proven on a real 3.43 unit, installed there through the service console: several cold
  starts, every zoom step out to 500 mi, and a 190 mi route. The stick itself has run in an
  emulator of the 3.43 unit, not yet in a car.
- **2.47:** works on a real 2.47 unit. The add-on was installed while that unit ran 3.43 and kept
  working after the unit was taken down to 2.47: the map draws when zoomed out. The stick itself
  has run on 2.47 only in the emulator. Owners of a 2.47 unit can help by sending the report
  ([issues](https://github.com/dspl1236/PCM-Forge/issues)).
