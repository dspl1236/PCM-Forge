PCM 3.1 NORTH AMERICA MAP UPDATE 2021/2022 (NAR 6.24) - 4.xx SET (for software 4.76)
=====================================================================================
From PCM-Forge: https://pages.hausofdub.com/dspl1236/PCM-Forge/  (Maps tab: read every step)
Questions and results: https://github.com/dspl1236/PCM-Forge/issues

WHAT THIS IS
The United States, Canada and Mexico, map year 2021/2022, for a Porsche PCM 3.1 with
software 4.76. The data is Audi's MMI 3G release of the same map (NAR 6.24.0), converted to
the PCM's format. It installs from DVD like a Porsche map update: no flashing, and the PCM
software is not changed.

FOR SOFTWARE 4.76 (4.73 IN THE EMULATOR)
Check with the Map Update Check (PCM-Forge Toolkit tab) or INFO > Option > Show System
Version. Software 3.43 needs the 3.xx set. North America map only.
On 4.73 the set installed and worked in the emulator, but no real 4.73 has run it yet:
updating to 4.76 first is the tested way. The Map Update Check says NOT TESTED on 4.73,
as expected.
The PCM must have a working North America map today: the update reuses Porsche's terrain
data. A blank or replaced drive needs Porsche's terrain discs first (Maps tab, "No map on
the PCM").

FILES (all six go in one folder for the checksum check)
  4xx/PCM31_NA624_v6_FOR_SW4XX_D1of6.iso .. D4of6.iso   discs 1-4, 4.xx set only
  shared/PCM31_NA624_v6_SHARED_D5of6.iso, D6of6.iso     discs 5-6, the same for both sets
  SHA256SUMS                                             check every ISO before burning
Disc 4 is 4.41 GB, the others up to 4.29 GB: all fit a single-layer DVD (4.7 GB).
Burn each .iso as a disc image, slowly (4x), with verify ticked, and number the discs 1 to 6.

INSTALL (engine running or a battery charger connected; it takes a while)
  1. Unplug everything from the PCM's USB port and switch the audio to the radio.
  2. Switch the PCM on and wait about two minutes for navigation to start.
  3. Insert disc 1 and confirm. The screen should read "PCM31 NA 6.24 v6 for 4.xx (1/6)".
     If it names 3.xx, eject: wrong set.
  4. The PCM restarts once and removes the old map. Insert each next disc when asked and do
     not eject while it is copying. Best not to switch the car off during the update, but if
     it happens, the install carries on: the PCM waits for the next disc.
  5. After disc 6, confirm the success message and let navigation finish its first start.
  6. Check: an address and a route, POI search, and zooming all the way out.
"Error 3000: Unexpected system reset": hold the power knob in until the PCM restarts, then
insert the same disc: it carries on where it stopped. A disc refused: stop and take a photo
of the screen. Nothing is removed until disc 1 starts copying.

TESTED
On a real 2016 Cayenne with software 4.76: all six discs (one of them while driving, with a
stop and restart in between), then every zoom step, address entry, routes and POI search.
Also in an emulator of the 4.76 unit, and of a 4.73 unit (from the discs and from the USB
stick). Please report how it went on yours.

GOING BACK
Porsche's own 2015 map for 4.76 is posted as a restore set (Maps tab, "No map on the PCM, or
going back to Porsche's maps").

CREDITS
DrGER - published the NAR 6.24.0 (2021/2022) map data for Audi MMI 3G / 3G+.
AudiAllTheWay - the MMI 3G High parts of that release.
Darepoole - RNS-850 / MMI 3G research this work builds on.
Map data (c) its respective owners. A hobby project with no connection to Porsche, Audi or
the map supplier. Use it at your own risk.
