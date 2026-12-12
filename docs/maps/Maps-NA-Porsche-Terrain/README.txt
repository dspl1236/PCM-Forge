PCM 3.1 NORTH AMERICA TERRAIN DISCS - PORSCHE TERRAIN 4.0.2 (for software 3.43 and 4.76)
==========================================================================================
From PCM-Forge: https://pages.hausofdub.com/dspl1236/PCM-Forge/  (Maps tab)
Questions and results: https://github.com/dspl1236/PCM-Forge/issues

WHAT THIS IS
Porsche's North America terrain data (Terrain_NA_4_0_2, parts A, B and C) on 2 discs. The
terrain files are Porsche's, byte for byte, the same on every PCM 3.1. The package names,
the disc numbering and the on-screen text "PCM31 NA TERRAIN 4.0.2 (n/2)" are ours. One set
serves both 3.43 and 4.76 units. The discs remove nothing that is already installed.

WHO NEEDS IT
A PCM 3.1 that should get the 2021/2022 update but has no Porsche map on the drive:
navigation never finishes loading ("Loading map" forever, NAVI entries grey) because the
hard drive was replaced or the maps were deleted. The 2021/2022 update needs this terrain
and stops with "Error code 1023, Resource not found" without it.
If your PCM shows a map today, you do not need this: install the 2021/2022 update directly.
To go back to Porsche's own maps instead, use the restore sets (folder
Maps-NA-Porsche-Restore). Not sure? Run the Map Update Check from the PCM-Forge Toolkit.

FILES
  PCM31_NA_TERRAIN_4_0_2_D1of2.iso      disc 1, single-layer DVD (4.2 GB)
  PCM31_NA_TERRAIN_4_0_2_D2of2.iso      disc 2, single-layer DVD (1.2 GB)
  SHA256SUMS                            check every ISO before burning
Burn at a slow speed (4x), verify after burning, and write the disc number on each disc.

ORDER (PCM with no map)
  1. Terrain discs 1 and 2.
  2. Let the PCM restart and confirm the success message. "Loading map" still showing
     afterwards is normal: terrain alone is not a map.
  3. Optional: Porsche's satellite disc (folder Maps-NA-Porsche-Restore).
  4. The 2021/2022 update (your 3.xx or 4.xx set), and on 3.43 its zoom add-on stick.

ALREADY SAW "Error code 1023" DURING THE 2021/2022 UPDATE
Confirm the message, then insert terrain disc 1 and install both terrain discs. After the
restart the update activates without burning or inserting its six discs again (tested on
3.43).

INSTALL (car parked, engine running or a battery charger connected)
  1. Switch the PCM on. With no maps the navigation never finishes loading: wait about
     two minutes after the PCM has started, then insert disc 1.
  2. Confirm the update question and the version screen ("PCM31 NA TERRAIN 4.0.2 (1/2)").
  3. Insert disc 2 when the PCM asks for it. Do not switch off or eject during copying.
  4. Let the PCM restart and confirm the success message.
If the PCM refuses a disc, take a photo of the screen and stop.

4.76 UNITS
In the emulator, a 4.76 with no map at all can stop at disc 1 with "Error code 1038,
Read/write error". Nothing is written when that happens and the PCM works as before. The
same applies to the 2021/2022 update and to the restore set on such a unit. What a real 4.76
does is not known yet: if yours shows 1038, please report it.

TESTED
In an emulator of the 3.43 and 4.76 PCMs only:
  - no map: terrain discs, then the 2021/2022 update; route, POI search and every zoom step
    draw, with terrain relief (4.76: only with the drive behaving as noted above);
  - after an "Error code 1023": terrain discs only, the update activates (3.43);
  - a PCM that still has Porsche's maps: the discs remove nothing and copy no data again;
  - satellite disc, terrain discs and the update together (3.43).
Not yet on a real PCM: please report how it went.
