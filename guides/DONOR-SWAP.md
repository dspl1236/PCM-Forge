# Fitting a used PCM 3.1 from another car

A used PCM keeps three things from the car it came out of:

- the donor car's VIN, which every activation code is checked against;
- the donor car's variant coding: model, roof, steering side and hybrid type;
- the donor model's hardware type and software. A Cayenne PCM is a Cayenne unit, even in a 911.

This guide gets all three right using only PCM-Forge, the PCM's own screen and Porsche's own update
disc (or the same disc as a USB stick). You don't need a dealer tester.

The same guide with screenshots: [PCM31_Model_Switch_Guide.pdf](PCM31_Model_Switch_Guide.pdf).

| Step | What | Why |
|---|---|---|
| 1 | Run Diagnostic Mode and read the donor VIN | Codes must match the VIN stored in the PCM |
| 2 | Activate with the donor VIN and **your** car's model | Features, boot logo and the engineering menu |
| 3 | Donor from another model only: switch the hardware type and run Porsche's update (disc or USB stick) | The cluster map and the model's own software |
| 4 | Check the variant coding in the engineering menu | Hybrid screens, steering side, model |
| 5 | Check the result | Confirms each step took |

## 1. Read the donor VIN

On the **USB Stick** tab, tick **Diagnostic mode**, build the stick and run it on the PCM. It's
read-only. The VIN the PCM has stored is on the returned stick, in two places:

- `pcm_dump_<date>/vin`
- `pcm_debug_<date>.log`, under `=== VIN ===`

The **Read Stick** tab (or **Open returned stick…** in the offline app) reads that stick for you. It
shows the stored VIN and the features the PCM already has.

## 2. Activate with the donor VIN

Build an activation stick with:

- the **donor VIN** from step 1, not your car's VIN;
- **your car's model**. That sets the boot logo and the model identity. A hybrid gets the hybrid
  logo, for example *Cayenne S E-Hybrid*. A 911 gets a 911 logo, for example *911 (991)*. The
  boot logo needs PCM software 3.xx or later. On 1.35 and 2.47 the code can be accepted, but no
  start screen shows.
- **ENGINEERING** ticked, because steps 3 and 4 need the engineering menu.

Run it. When the stick says **RESTART NEEDED**, pull it and hold **INFO + CAR** together until the
screen goes black. A long press on the power knob is not a restart: it only puts the PCM in standby,
so the new activations and boot logo don't load. The README's
[Replacement / Used PCMs](../README.md#replacement--used-pcms) section explains why the donor VIN is
the recommended route.

## 3. Switch the hardware type (donor from another model)

Skip this step if the donor came from the same model as your car.

Every PCM 3.1 is built for one model. The letter after "PCM" in its name is that type:

| Letter | Model |
|---|---|
| **E** | Cayenne |
| **S** | 911, Boxster and Cayman |
| **G** | Panamera |
| **C** | Macan (4.76 only) |

A Cayenne or Panamera PCM in a 911 draws the cluster map for the wrong screen, so the map fills only
part of the 911's cluster ([issue #87](https://github.com/dspl1236/PCM-Forge/issues/87)). The fix
has two parts. You change the type in the engineering menu. Porsche's own update, from the disc or a
USB stick, then installs the software that matches the new type.

This step comes after step 2 because the engineering menu needs the ENGINEERING activation. It comes
before step 4 because the Vehicle Type coding belongs to the new model.

### What you need

- Porsche's PCM 3.1 update disc,
  [PCM_NA_20150721.ISO](https://dl.hausofdub.com/PCM/Update/PCM_NA_20150721.ISO) (4.6 GB), burned
  to a single-layer DVD. **No DVD burner?** The same disc as a USB stick image:
  [PCM_NA_20150721_USB.zip](https://dl.hausofdub.com/PCM/Update/PCM_NA_20150721_USB.zip) (3.2 GB,
  for a stick of 8 GB or more; see [Run Porsche's disc](#run-porsches-disc)). It takes 02 units to
  software 4.76, 01 units on 3.x to 3.43, and older 01 units to 2.47.
- Steady power for the whole job: a battery charger on the car, or a bench supply that can't drop out.
- If you can, a backup of the PCM's flash (NOR) first.

### Engineering menu: touch only 04

The Eeprom page can make a PCM unable to start. Touch **Load E2Prom-File** and **04** only:

- never 01 E2P-Structure (it can change any EEPROM value), 02, 03, 05, 06, 07 or 08, and never
  08's *Save changes to E2P*;
- never GlobalSettings/ 06 Store or 07 Load;
- on SoftwareDownload/ only read 05, and press 01 only to start the USB stick. Never touch 04, 06,
  07, 08 or 09.

If you touch something by mistake, press **BACK** and don't confirm anything.

### Look first

1. Press **SOUND + SOURCE** to open the engineering menu. Open **Eeprom/**. It is its own folder on
   the first page (5th line on 3.43, 6th on 4.76), not part of GlobalSettings/.
2. Press **Load E2Prom-File 96xx.txt**. It only reads. The numbered items appear.
3. Open **04 Hardware Type** (4.76) or **04 HW Type** (3.43). The top line is the type now, for
   example *Hardware Type: 'E' (0x45) - Cayenne E2* on 4.76, or *Hardware Type: 9621 (PCM3.1 E2
   HD-Radio)* on 3.43. Photograph it: that's the value for the way back.
4. Back on the first page, open **SoftwareDownload/** and read **05 Versions of PCM…**: for example
   PCM**E**01XX0920. 01 after the letter means a 3.43 unit, 02 a 4.76 unit.
5. Open **Kombi/** and photograph **04 Kombi-Type**, **10 Kombi-Mode** and **11 High Resolution
   Kombi**. A Cayenne PCM shows G1/E2 and false.

### Set the new type

**4.76** sets a letter. In 04 Hardware Type, choose **Set 'S' (0x53) - SportsCar 9x1**. The status
line shows *Setting '0x53' at address '0x1696'...*

**3.43** sets a type number. Choose the 911 number with the same variant as your current one:

| Variant | Cayenne (E2) | 911 (9x1) | Panamera (G1) |
|---|---|---|---|
| Standard | 9608 | 9612 | 9600 |
| China | 9610 | 9614 | 9604 |
| Arabic | 9618 | 9619 | 9617 |
| HD-Radio | **9621** | **9622** | 9620 |

The status line shows, for example, *Setting '0x9622' at address '0x169B'...*

![04 HW Type on 3.43 with Set 9622 selected](img/hw-type-343-set-9622.png)

On 3.43, only **9621 → 9622** has been done on a real PCM. The other numbers come from the PCM's own menu
and are not tested. The menu also offers Panamera (G) and, on 4.76, Macan (C). Nobody has tested
those.

Then switch the PCM off and on, and check:

- 04 shows the new value (on 3.43: *Hardware Type: 9622 (PCM3.1 9x1 HD-Radio)*);
- SoftwareDownload/ 05 shows the new letter (PCM**S**…).

Still the old value or the old letter? The change didn't take. Stop there and don't run the update.

### Run Porsche's disc

1. With the PCM on and the radio playing, insert the disc. After about a minute it warns *Avoid
   interrupting the update process...* Press **Confirm**.
2. It asks *Update to version …?* Press **Yes**.
3. The progress screen must say **Device 1 of 1 PCMS…**. On 3.43 the first module is the IOC
   firmware, **PCM31IOC** to version **0112105A** (the 911 one; the Cayenne one is 0112054A). On
   4.76 the Cayenne and 911 use the same IOC firmware, so the IOC keeps its version.
4. Never switch off during the update, above all during the IOC module. After a restart the screen
   can stay black: press the power knob once.
5. Press **Confirm** on *System successfully updated…*.

![A real 3.43 PCM during the update: Device 1 of 1 PCMS01XX0920, Module 1 of 3 PCM31IOC](img/disc-progress-pcms-real.jpg)

Afterwards Kombi/ shows **04 Kombi-Type 9x1** and **11 High Resolution Kombi true**:

![Kombi page after the switch](img/kombi-after-switch.png)

**No DVD burner? The USB stick instead.** Write `PCM_NA_20150721_USB.img` from the zip to a stick of
8 GB or more with balenaEtcher or Rufus (DD image mode); this erases the stick. With the PCM on, plug
it in, press **SOUND + SOURCE**, open **SoftwareDownload/** and wait until line 05 shows the PCM's
name. Then press **01 Start USB-SoftwareUpdate**, confirm the warning and answer **Yes**. From there
it runs like the disc: the same progress screens (check the name: PCM**S**…), restarts and success
message. Leave the stick in until the end. A real 3.43 PCM went from 911 back to Cayenne this way.
More about the stick: [Updating from a USB stick](RECOVERY.md#updating-from-a-usb-stick-instead-of-the-disc).

The ENGINEERING activation survived the update on the real PCM: the engineering menu opened again
afterwards. The other activations (boot logo, navigation and so on) probably survive too, but that
isn't confirmed. If anything is missing after the update, run the activation stick from step 2
again.

The map stays. The same PCM had the 2021/2022 map (3.xx set) and Map Zoom Support installed. After
the update the Map Update Check found every map pack in place and the zoom add-on still working. The
disc changes the PCM's software, not the map.

### The way back

Set the old value from your photo (4.76: **Set 'E' (0x45) - Cayenne E2**; 3.43: for example **Set
9621**), restart, check 04 and SoftwareDownload/ 05, then run the same disc (or the USB stick)
again. It names the PCM PCM**E**… and puts the Cayenne software back.

### What's tested and what isn't

- **Tested, on a real 3.43 Cayenne PCM (E2 HD-Radio) on the bench:**
  - Set 9622 in the menu, and 9622 still there after a restart;
  - the disc named the PCM PCMS01XX0920, flashed the 911 IOC firmware (0112105A) and finished with
    the success message;
  - the Kombi page then showed 9x1 and High Resolution Kombi true;
  - the engineering menu still opened after the update;
  - the 2021/2022 map and Map Zoom Support were still in place and working (Map Update Check);
  - an activation stick for a 911 ran after the switch, and the 911 boot logo showed after a
    restart with INFO + CAR.
  - the way back by USB stick: the Cayenne type set again, a restart, then the ready-made stick
    through item 01. It named the PCM PCME01XX0920 and flashed the Cayenne IOC firmware (0112054A).
- **Tested on a real 4.76 PCM in a 911** (reported in [#87](https://github.com/dspl1236/PCM-Forge/issues/87)):
  - a Cayenne PCM: Set 'S', and after a restart SoftwareDownload/ 05 named it PCMS02XX1221;
  - after Porsche's 4.76 disc, the map filled the 911's cluster screen.
- **Tested in an emulator, on 4.76:**
  - Set 'S' and the disc: PCMS02XX1221 and the 911 start-up software, byte for byte;
  - the way back: Set 'E' and the same disc put the Cayenne start-up software back, byte for byte.
- **Not tested yet:**
  - Panamera (G) and Macan (C), and any 3.43 number except 9621 → 9622;
  - a model switch by USB stick on 4.76 hardware.

Reports are welcome; open an issue.

## 4. Match the variant coding

Press **SOUND + SOURCE** to open the engineering menu, then open **PAG.Diagnosis**. It shows the
PCM's variant coding:

![PAG.Diagnosis variant coding page](img/pag-diagnosis-variant-coding.jpg)

| Field | Set it to |
|---|---|
| a. Vehicle Type | your car's platform, e.g. **(4) E2 Cayenne**. A 911 (991) needs **(1) 991 Carrera**, a Boxster or Cayman (981) **(0) 981 Boxster** *(not tested)* |
| b. Roof Type | leave as it is, unless you know your car needs another value |
| c. Steering Position | **(0) left** or **(1) right**, matching your car |
| d. Hybrid | see the table below |

The Vehicle Type values the menu offers: (0) 981 Boxster, (1) 991 Carrera, (4) E2 Cayenne, (6) G1
Panamera. 4.76 adds (5) E2 II Cayenne II, (7) G1 II Panamera II and (8) Cajun Macan.

To change a field:

1. Select the field and choose the new value. The top entry then shows **(changed)**.
2. Select **1. Writing Variant Coding**. It answers **ok**.

The change takes effect straight away, with no restart, and it stays after the PCM is powered off.

### If you use PIWIS

Porsche's own routine for a replacement PCM writes the car's VIN and data into the unit, runs
automatic coding, enters the enabling codes and loads the maps. None of that changes the model the
PCM is built for: a dealer simply orders the part number for the right model. So PIWIS automatic
coding with your car's VIN can set the Vehicle Type, but it won't fix the cluster map. That takes
step 3.

If a code entry ends in *negative response*, the PCM often holds only a short VIN after the
write-data step. Put the complete VIN into Extended identification and try again.

### Hybrid

| Value | Meaning | Car |
|---|---|---|
| 0 Off | not a hybrid | every non-hybrid car |
| 1 Two Wheel | full hybrid, rear-wheel drive | Panamera S Hybrid *(expected, not tested)* |
| 2 Four Wheel | full hybrid, all-wheel drive | **Cayenne S Hybrid 2011–2014** *(tested)* |
| 3 Plugin Two Wheel | plug-in, rear-wheel drive | Panamera S E-Hybrid *(expected, not tested)* |
| 4 Plugin Four Wheel | plug-in, all-wheel drive | Cayenne S E-Hybrid 2015–2018 *(expected, not tested)* |

What the hybrid setting changes:

- **Off → Four Wheel** adds two pages at the start of the CAR menu: **Hybrid energy flow** and
  **Engine-off Mode**.
- The **plug-in values** should also add the E-range and charging pages.
- The data on these pages comes from the car's hybrid modules over CAN. On a bench, or in a car
  without them, the pages show up empty.

**The values a PCM accepts depend on its software.** The 958.1-era PCM we tested (2011–2014
software) accepted up to **2** and refused **4**, the plug-in value. A donor from an older car going
into a plug-in hybrid will probably need a newer PCM software before it accepts **4**.

### What's tested and what isn't

- **Tested, on a 958.1 Cayenne PCM on the bench:**
  - Hybrid Off → Four Wheel and back, both over diagnostics and from this menu;
  - nothing else in the PCM's coding changed;
  - the value survived a power cycle.
- **Not tested yet:**
  - the plug-in values on 958.2 software;
  - the Steering Position and Vehicle Type fields;
  - Panamera units.

Reports are welcome; open an issue.

## 5. Check

- The boot logo matches your car.
- **SOUND + SOURCE** opens the engineering menu, which shows the activation worked.
- A hybrid shows the hybrid pages in the **CAR** menu, filled in once the car is running.
- After a model switch:
  - SoftwareDownload/ 05 shows the new letter, for example PCM**S**01XX0920;
  - Kombi/ shows **04 Kombi-Type 9x1** and **11 High Resolution Kombi true**;
  - the navigation map fills the cluster screen;
  - every activation you had is still there. If not, run the activation stick from step 2 again.

## Notes

- `/HBpersistence/hybrid.bin`, which you may see on a Diagnostic Mode stick, is only the trip
  computer's saved hybrid history. A swapped PCM starts its own; there is nothing to copy.
- Other coding (AUX input, sound system, units, tuner region, and so on) is outside this menu and
  still needs a diagnostic tester.
- If the disc update stops with error 3000 (*Unexpected system reset*), hold the power knob until the
  PCM restarts, then insert the same disc again. It carries on.
- The model switch was worked out in pcm-emu, an emulator of the PCM 3.1 running Porsche's own
  software, then done on a real 3.43 PCM on the bench.
