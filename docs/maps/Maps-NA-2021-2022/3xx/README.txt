PCM 3.1 NORTH AMERICA MAP UPDATE 2021/2022 (NAR 6.24) - 3.xx SET (for software 3.43)
=====================================================================================
From PCM-Forge: https://pages.hausofdub.com/dspl1236/PCM-Forge/  (Maps tab: read every step)
Questions and results: https://github.com/dspl1236/PCM-Forge/issues

WHAT THIS IS
The United States, Canada and Mexico, map year 2021/2022, for a Porsche PCM 3.1 with
software 3.43. The data is Audi's MMI 3G release of the same map (NAR 6.24.0), converted to
the PCM's format. It installs from DVD like a Porsche map update: the PCM software is not
changed. After the discs, a 3.43 unit also needs the zoom add-on (below).

FOR SOFTWARE 3.43 (2.47 ON ONE REAL UNIT)
Check with the Map Update Check (PCM-Forge Toolkit tab) or INFO > Option > Show System
Version. Software 4.76 needs the 4.xx set. North America map only.
On 2.47 the set and the zoom add-on work on a real unit (both were installed while it ran
3.43); installing the discs on 2.47 has run in the emulator only.
The PCM must have a working North America map today: the update reuses Porsche's terrain
data. A blank or replaced drive needs Porsche's terrain discs first (Maps tab, "No map on
the PCM").

FILES (all six go in one folder for the checksum check)
  3xx/PCM31_NA624_v6_FOR_SW3XX_D1of6.iso .. D4of6.iso   discs 1-4, 3.xx set only
  shared/PCM31_NA624_v6_SHARED_D5of6.iso, D6of6.iso     discs 5-6, the same for both sets
  SHA256SUMS                                             check every ISO before burning
Every disc fits a single-layer DVD (4.7 GB).
Burn each .iso as a disc image, slowly (4x), with verify ticked, and number the discs 1 to 6.

INSTALL (engine running or a battery charger connected; it takes a while)
  1. Unplug everything from the PCM's USB port and switch the audio to the radio.
  2. Switch the PCM on and wait about two minutes for navigation to start.
  3. Insert disc 1 and confirm. The screen should read "PCM31 NA 6.24 v6 for 3.xx (1/6)".
     If it names 4.xx, eject: wrong set.
  4. The PCM restarts once and removes the old map. Insert each next disc when asked and do
     not eject while it is copying. Best not to switch the car off during the update, but if
     it happens, the install carries on: the PCM waits for the next disc.
  5. After disc 6, confirm the success message and let navigation finish its first start.
  6. Install the zoom add-on (next section), then check: an address and a route, POI
     search, and zooming all the way out.
"Error 3000: Unexpected system reset": hold the power knob in until the PCM restarts, then
insert the same disc: it carries on where it stopped. A disc refused: stop and take a photo
of the screen. Nothing is removed until disc 1 starts copying.

THE ZOOM ADD-ON (software 3.43 and 2.47, required)
Software 3.43 and 2.47 cannot read the new map's second file by themselves, so after the
discs the road map draws only when zoomed in (to about the 2 mi step); further out it is
blank. A USB stick from the PCM-Forge Maps tab (step 5) installs a small add-on that reads
it; after the next restart the map has full detail at every zoom step. It adds a small
start-up file to the PCM's memory, and a second stick removes it again. The Map Update
Check reports whether the add-on is installed and working.

TESTED
On a real PCM 3.1 with software 3.43 on the bench: all six discs from burned DVDs, then the
zoom add-on over several cold starts, zoom steps from 2 mi out to 500 mi, and a 190 mi route
with guidance. On the bench the add-on went in through the service console (that unit's USB
port is faulty); the USB sticks themselves ran in an emulator of the 3.43 unit. Not yet in a
car: please report how it went on yours.
Also on a real 2.47 unit: the bench unit was taken down to 2.47 by USB stick with the set
and the add-on in place, and the map kept drawing when zoomed out.

GOING BACK
Porsche's own 2012 map for 3.43 is posted as a restore set (Maps tab, "No map on the PCM, or
going back to Porsche's maps"). Remove the zoom add-on first, with its removal stick.

CREDITS
DrGER - published the NAR 6.24.0 (2021/2022) map data for Audi MMI 3G / 3G+.
AudiAllTheWay - the MMI 3G High parts of that release.
Darepoole - RNS-850 / MMI 3G research this work builds on.
Map data (c) its respective owners. A hobby project with no connection to Porsche, Audi or
the map supplier. Use it at your own risk.
