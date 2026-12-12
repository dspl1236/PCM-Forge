PCM 3.1 NORTH AMERICA MAP RESTORE - PORSCHE 2015 SET (for software 4.76)
==========================================================================
From PCM-Forge: https://pages.hausofdub.com/dspl1236/PCM-Forge/  (Maps tab)
Questions and results: https://github.com/dspl1236/PCM-Forge/issues

WHAT THIS IS
Porsche's own 2015 North America map (set N314_1511) on 5 discs, and Porsche's world
satellite image package on a 6th disc. The map data is Porsche's, file for file. Only the
package version (6.24.9), the disc numbering and the on-screen text
"PCM31 NA 2015 RESTORE (n/5)" differ from Porsche's discs. Terrain is included.

WHO NEEDS IT
A PCM 3.1 with software 4.76 whose navigation never finishes loading ("Loading map"
forever, NAVI entries grey): the hard drive was replaced, or the maps were deleted.
Also a PCM where the 2021/2022 update stopped with "Error code 1023, Resource not found".
If your PCM shows a map today, you do not need this: install the 2021/2022 update directly.
Not sure? Run the Map Update Check from the PCM-Forge Toolkit first.

FILES
  PCM31_NA_2015_RESTORE_D1of5.iso .. D5of5          the map, 5 single-layer DVDs (4.7 GB)
  PCM31_WORLD_SATELLITE_1_0_4_RESTORE_D1of1.iso     satellite image view, optional, 1 DVD
  SHA256SUMS                                         check every ISO before burning
Burn at a slow speed (4x), verify after burning, and write the disc number on each disc.

ORDER
  1. Restore discs 1 to 5.
  2. Let the PCM restart and confirm the success message.
  3. Optional: the satellite disc.
  4. Then the 2021/2022 update (4.xx set, folder Maps-NA-2021-2022).
Never install the 2021/2022 update first on a PCM with no maps: it needs Porsche's terrain
data from this set and stops with "Error code 1023" without it.

INSTALL (car parked, engine running or a battery charger connected: it takes a while)
  1. Switch the PCM on. With no maps the navigation never finishes loading: wait about
     two minutes after the PCM has started, then insert disc 1.
  2. Confirm the update question and the version screen ("PCM31 NA 2015 RESTORE (1/5)").
     The PCM restarts once and starts copying.
  3. Insert the next disc whenever the PCM asks for it. Do not switch off or eject during
     copying.
  4. After the last disc the PCM activates the maps and restarts navigation.
  5. Check: address entry, a route, POI search, and zoom out to the widest scale.
If the PCM refuses a disc, take a photo of the screen and stop.

ERROR CODE 1038 AT DISC 1 (only on a PCM with no maps)
On a PCM whose navigation has no maps at all, disc 1 (or the satellite disc) can stop with
"Error code 1038, Read/write error". It is a timing race at start-up. Nothing is written,
and the PCM works as before. Confirm the message, eject the disc and insert disc 1 again:
the next attempt usually goes through. If it fails three times in a row, please report it
on the issues page. A PCM that still has maps does not get this error.

SATELLITE DISC
Adds the "Satellite image" map view (MAP > OPTION > SET MAP > Map view). It is Porsche's
world satellite package 1.0.4, the same file on every PCM 3.1. It does not give a PCM a map
on its own: install the restore discs as well.

TESTED
In an emulator of the 4.76 PCM only: the restore on a drive with no maps, the satellite disc
before or after it, and the 2021/2022 update afterwards, each followed by address entry,
routes, POI search and zoom checks. Also an Error 1038 at disc 1 followed by disc 1 again,
which then installed completely. Not yet on a real PCM: please report how it went.
