# PCM 3.1 release history

What changed from one PCM 3.1 software release to the next, and how the model-specific
builds of each release differ. For which software a unit can take and which features each
version has, see [VERSIONS.md](VERSIONS.md). For how the update disc itself works, see
[research/UPDATE_DISC_FORMAT.md](research/UPDATE_DISC_FORMAT.md).

Where each finding comes from:

- **disc**: read from Porsche's 2015 update disc (`PCM_NA_20150721`), which carries all 13
  install lists (`*.def`) and every file they install.
- **unit**: seen in the flash of a real unit (3.43, 4.73 and 4.76). 4.73 is on no update
  disc, so everything about it comes from units.
- **emu**: seen in the PCM 3.1 emulator, which runs the unit's own software on emulated
  hardware. Not yet seen on a real PCM.

The per-hardware-ID tables behind this page come from
[`tools/firmware-re/def_matrix.py`](tools/firmware-re/def_matrix.py):
`python def_matrix.py <disc root> --md out.md`. The flash pictures come from
[`tools/firmware-re/flash_map.py`](tools/firmware-re/flash_map.py):
`python flash_map.py <disc root> --svg-dir guides/img`.

## Reading the numbers

### Module versions are build dates

`0114181A` is `01` + year `14` + ISO week `18` + weekday `1` (Monday) + variant `A`: Monday
28 April 2014. That is the 3.43 disc's own date (`DISCID = 28-APR-2014-R`) and the build
time inside its start-up image. `0115245A` is Friday 12 June 2015, the 4.76 build. *(disc)*

So the same number on two releases means "built the same day", not "same software". 1.35
and 2.47 both install `PCM31APP0114183A` (30 April 2014). The release is the disc folder
(`PCM31RDW100` = 1.35, `PCM31RDW200` = 2.47) and the install list's `SYSTEMRELEASEID`.

The 1.35, 2.47 and 3.43 builds on the 2015 disc were all rebuilt in the last week of April
2014. Their dates say when this disc's copy was built, not when the release first came out.

### The 13 install lists

| Install list | Release | Hardware IDs | Build |
|---|---|---|---|
| `HBUPDATE.DEF` | 1.35 for `G01`, 2.47 for `E01`/`G01` | `G01` `0828` (China folder) and `0829`; `E01`, `G01` `0919`/`0920` | `0114183A` (`0114183H` for `0828`) |
| `PCM31CHN150.def` | 1.51 China (DBv2) | `G01` `0828`/`0829` | `0114183O` |
| `PCM31RDW200.def` | 2.47 | `E01`, `G01` `0919`/`0920` | `0114183A` |
| `PCM31CHN200.def` | 2.47 China | same | `0114183B` |
| `PCM31CHN250.def` | 2.51 China (DBv2) | same | `0114183N` |
| `PCM31RDW300.def` | 3.43 | `E01`, `G01`, `S01` `0919`/`0920` | `0114181A` |
| `PCM31ARB300.def` | 3.43 Arabic | same | `0114181D` |
| `PCM31CHN300.def` | 3.43 China | same | `0114181E` |
| `PCM31CHN350.def` | 3.51 China (DBv2) | same | `0114183M` |
| `PCM31RDW400.def` | 4.76 | `C02`, `E02`, `G02`, `S02` `1221` | `0115245A` |
| `PCM31ARB400.def` | 4.76 Arabic | same | `0115245C` |
| `PCM31CHN400.def` | 4.76 China | same | `0115245D` |
| `PCM31LOW400.def` | 4.76 LOW (no hard drive) | `C02`, `E02`, `G02`, `S02` `1220` | `0115245B` |

### Software lines

The start-up image's `/mnt/ifs1/HBproject/version.txt` names the software line:

| Release | `System_CD` | Built |
|---|---|---|
| 1.35 | `Porsche_PCM3.1_128MB_VRam_VR_G1_17.6_14183AGI` | 2014-04-30 |
| 2.47 | `Porsche_PCM3.1_iPod1wire_VR_E2_12.8_14183AEN` | 2014-04-30 |
| 3.43 | `Porsche_PCM3.1_iPod1wire_VR_9X1_13.4_14181A9K` | 2014-04-28 |
| 4.73 | `Porsche_PCM3.1_MOPF_SOP_STEP9.3_14173AS9` | 2014-04-23 *(unit)* |
| 4.76 | `Porsche_PCM3.1_MOPF_SOP_STEP9.6_15245AS9` | 2015-06-12 |

Each line carries a model code: G1 Panamera, E2 Cayenne, 9X1 911/Boxster/Cayman, MOPF the
`02` hardware. **The code names the software line, not the image it sits in.** Every 3.43
image reads `9X1`, the Cayenne and Panamera one included, and every 4.7x image reads
`MOPF`. Which image a unit runs is in an `IFS-Type` line in the same file on 4.7x
(`IFS_G1_E2`, `IFS_9X1`, `IFS_MACAN`), and in a marker file from 3.43 on
(`/mnt/ifs1/etc/pcm31_g1_e2`, `pcm31_9x1`, `pcm31_mopf_g1_e2`, `pcm31_mopf_9x1`,
`pcm31_mopf_macan`). *(disc, unit)*

## Releases at a glance (Rest of World)

| | 1.35 | 2.47 | 3.43 | 4.73 | 4.76 |
|---|---|---|---|---|---|
| Hardware | `G01` `0828`/`0829` | `E01`, `G01` | `E01`, `G01`, `S01` | `02` units | `C02`, `E02`, `G02`, `S02` |
| Start-up image | `PCM3_IFS1` | `PCM3_IFS1` | `PCM3_IFS1`; `_9x1` for S | MOPF G1/E2 (seen) | `_MOPF`; `_MOPF_9x1` for S; `_MOPF_Macan` for C |
| I/O controller | `0110214A` (9600) | `0111194A` G (9600), `0111195A` E (9608) | `0111211A` G (9600), `0112054A` E (9608), `0112105A` S (9612) | `0114124A` | `0115201A`: G 9600, E/S/C 9612 |
| FPGA bitstream (`0x40000`) | `D_08393A` | `D_09285A` | `D_10395A` | `D_13104A` | `D_13104A` |
| Emergency module | `0110191E` | `0110191E` (same image as 1.35) | `0110196E` (new image) | `0113155E` | `0113155E` (+ a LOW image) |
| Emergency FPGA (`0x100000`) | `D_09285A` | `D_09285A` | `D_09285A` | `D_13104A` | `D_13104A` |
| Newest FPGA version accepted | `0x00020000` | `0x00020100` | `0x00020200` | `0x00020300` | `0x00020300` |
| QNX 6.3.2 build | `PSP3_08432A` | `PSP3_09292A` | `PSP3_11505A` | `PSP3_11505A` | `PSP3_11505A` |
| Hard disk mounted by | `hdd_mount.sh` | `hdd_mount.sh` | `hddmounter` | `hddmounter` | `hddmounter` |
| Drive-check module (`HDDCHECK`) | no | yes | yes | | no |
| Source | disc | disc | disc, unit | unit | disc, unit |

FPGA bitstreams are named `PL_PORSCHE_PCM3.1_9600_FPGA_D_<build>`. The FPGA versions
come from each start-up image's `sysregs-pcm31-9600.cfg`. The 4.73 column is from two
units' flash images; both match.

## The 911 (9x1) build

S units (911, Boxster, Cayman) get their own start-up image: the same software, set up for
the high-resolution instrument cluster and with these cars' pictures. *(disc)*

| | 2.47 | 3.43 | 4.76 |
|---|---|---|---|
| File | `PCM3_IFS1_9x1.ifs` | `PCM3_IFS1_9x1.ifs` | `PCM3_IFS1_MOPF_9x1.ifs` |
| Installed by the disc | **no**: no 2.47 install list has an S unit | yes, `PCMS01XX0919`/`0920` | yes, `PCMS02XX1221` (LOW: `1220`) |
| Cluster display layer | 448 x 448 | 448 x 448 | 448 x 448 |
| `HIGH_RESOLUTION_KOMBI=TRUE` in the boot script | no | yes | yes |
| Map style archives | "Hi" set | "Hi" set | "Hi" set |
| Car pictures (parking display) | the Cayenne/Panamera set | 981, 981c, 991, 991c | 981, 981c, 991, 991c, 991t, 991top, 991topc |
| I/O controller | none for S | 9612 (`IOC_9x1_D1`) | 9612 (`IOC_9x1`) |

The Cayenne/Panamera image in the same releases uses a 240 x 257 cluster layer, the normal
map style archives (`MapPCM31euArchive.xar`, `MapPCM31usArchive.xar` instead of
`...euHiArchive.xar`, `...usHiArchive.xar`) and the Cayenne (E2) and Panamera (G1)
pictures. 4.76 adds the facelift Cayenne (E2II) and Panamera (G1II) pictures and top-view
camera masks.

- **2.47 already had a 9x1 image**, 4 bytes bigger than the standard one. It changes only
  the boot banner, the cluster layer size and the map archives. It has no
  `HIGH_RESOLUTION_KOMBI` flag and no 911 pictures, and no install list on the disc uses it.
- **3.43 is the first release the disc installs on S units**, with the flag, the pictures
  and the 9612 I/O controller.
- **Macan** (`PCM3_IFS1_MOPF_Macan.ifs`, 4.76): the same high-resolution cluster setup as
  the 9x1 image, with Macan pictures and top-view masks. Both images' display config reads
  `9x1/Cajun HIGH` (Cajun = Macan).
- Which image an update installs follows the unit's hardware letter. Switching the letter
  is covered in [guides/DONOR-SWAP.md](guides/DONOR-SWAP.md#3-switch-the-hardware-type-donor-from-another-model).

## On the disc but not installed

- **64 MB video RAM (1.35, 2.47, 3.43).** `PCM3_IFS1_64MB_VRam.ifs` differs from the
  standard image only in the display driver config (`carmine-pcm31-96xx-800x480.conf`
  instead of `..._128mb.conf`), the boot banner and the version string. 3.43 even has a
  CRC record for it (`CRC/IFS1_64MB_VRam.CRC32`). 4.76 has no such image. *(disc)*
- **Older FPGA board.** The 1.35 to 3.43 folders hold `9600_B1_FPGA.hbbin`
  (`C0_08112A`); the 4.76 folder doesn't. *(disc)*
- **4.76 without MOPF.** Next to the MOPF images, the 4.76 folder holds
  `PCM3_IFS1.ifs`, `PCM3_IFS1_9x1.ifs` and `PCM3_IFS1_Macan.ifs`. The plain one differs
  from `PCM3_IFS1_MOPF.ifs` in its start-up list (`pcm3_sop_starter.cfg` instead of
  `pcm3_mopf_starter.cfg`), its marker file (`pcm31_g1_e2`, not `pcm31_mopf_g1_e2`) and
  its Bluetooth chip settings (CSR BC04 instead of BC06). That looks like 4.76 built for
  the `01` hardware. Porsche also signed 4.76 modules for `01` units (see
  [VERSIONS.md](VERSIONS.md#update-discs)), but nobody has run the full 4.76 on one. *(disc)*
- **A disk-format flag.** The 1.xx to 3.xx folders hold
  `HBpersistence/emergencyPartitionHDD`. Its text says it tells the emergency image to
  partition and format the hard disk during an emergency update. No install list writes
  it. *(disc)*
- **Games without their pictures.** The 3.43 and 4.76 Rest of World application
  (`PCM3Reload`) has a hidden "special application" screen with tetris, tic-tac-toe,
  snake and a game called "pipupu", and 4.76 adds a German number-plate lookup. Its
  pictures load from `/mnt/data/specapp`, which no disc installs, and we haven't found
  what opens the screen. The 4.76 Arabic and China builds strip it out. *(disc)*
- **Signed module types that no install list uses.** Nearly every folder carries
  signatures for `PCM31IPL`, `PCM31PWC` and `PCM3KILL` modules, and the China folders for
  `PCM31APN` (the Navis start-up image). No install list on the disc names them. Going by
  its name, `PCM31IPL` would update the boot loader, which no release has done. *(disc)*

## What changed in the standard start-up image

### 1.35 to 2.47 *(disc)*

- Parking display: car pictures per model (Cayenne E2, Panamera G1) replace one generic
  set. The boot logo and the warning triangle become JPEGs.
- USB storage gets an enumeration config (`umass-enum.cfg`).
- New: an I2C driver (`dev-i2c-hbfpga`), zlib, crash backtrace and malloc-debug
  libraries, `prepare_phone_db.sh`.
- QNX build `PSP3_08432A` to `PSP3_09292A`. Accepts FPGA `0x00020100`, new bitstream
  `D_09285A`.

### 2.47 to 3.43 *(disc)*

- **Hard disk mounting:** the `hdd_mount.sh` script (mount nav, share and data, then check
  data and share) is replaced by the `hddmounter` program, and a QNX6 filesystem driver
  (`fs-qnx6.so`) arrives. `hddmounter` mounts share and data as QNX6 or QNX4, but the
  maps partition (nav) only as QNX4. The 1.35 and 2.47 start-up and application images
  have no QNX6 driver, and their shell's `emount` mounts QNX4 only. (Their emergency
  images do have one.)
- The marker file `/etc/pcm31_g1_e2` appears (*"PCM3.1 SOP Hardware - G1/E2 (Low-Kombi)"*).
- S units are installed for the first time (above).
- QNX build `PSP3_09292A` to `PSP3_11505A`. Accepts FPGA `0x00020200`, new bitstream
  `D_10395A`, new emergency image (`0110196E`).
- The HD Radio activation appears ([VERSIONS.md](VERSIONS.md#features-by-software-version)).

### 3.43 to 4.7x, the `02` hardware *(disc, unit)*

- DAB radio driver (`dev-tuner-dab`, `start-dev-dabpnp.sh`).
- A TI DSP boot image (`TI_DSP_BOOT.bin`, 1.2 MB).
- Phone and Bluetooth settings in two versions, Siri on and Siri off
  (`pss.siri-enabled.cfg`, `pss.siri-disabled.cfg`).
- Aha (online services) cover-art placeholders.
- USB: two enumeration configs, 500 mA and 1000 mA.
- Parking display: facelift Cayenne (E2II) and Panamera (G1II) pictures, top-view camera
  masks for all four.
- A service broker (`servicebroker`); the start-up list becomes `pcm3_mopf_starter.cfg`.
- The disk mounter now takes a QNX6 maps partition (`/mnt/nav`) too, and mounts two new
  partitions, `/mnt/media` (the jukebox) and `/mnt/pv-cache`, QNX6 only.
- Accepts FPGA `0x00020300`, new bitstream `D_13104A`, now also the emergency copy.

All of these are already in 4.73.

### 4.73 to 4.76 *(unit, disc)*

- **The start-up image barely changes:** the same 177 files, 17 of them rebuilt, and only
  `PCM3Root` changes size (+4 KB). Whatever else 4.76 changed is in the application image,
  which isn't compared here yet.
- Same emergency module (`0113155E`) and the same FPGA bitstream (`D_13104A`). The I/O
  controller moves from `0114124A` to `0115201A`.

## Flash layout

The unit's 64 MB flash is laid out the same way in every release from 1.35 to 4.76, the
Arabic and China folders included. Only the LOW build differs (below). The disc's folder
names are the addresses (`ADR01C0000` holds the start-up image, `FPG0040000` the FPGA
bitstream), and the flash of real units matches them. *(disc, unit)*

![The 64 MB flash drawn to scale. Every folder except LOW: boot loader and FPGA copies, start-up image, emergency image, application image, /HBpersistence, update history and BIOSCTRL. LOW: a shorter application slot, a debug filesystem at 0x2B40000 and /HBpersistence at 0x2E00000. Below, the first 1.75 MB and the last 1 MB enlarged.](guides/img/releases-flash-map.svg)

| Address | What | Size |
|---|---|---|
| `0x0000000` | Boot loader (IPL) | 256 KB |
| `0x0040000` | FPGA bitstream | 768 KB |
| `0x0100000` | Emergency copy of the FPGA bitstream | 768 KB |
| `0x01C0000` | Start-up image (`PCM3_IFS1*.ifs`) | 10 MB |
| `0x0BC0000` | Emergency image | 4 MB |
| `0x0FC0000` | Application image (`PCM3_IFS2.ifs`) | 32.25 MB |
| `0x3000000` | `/HBpersistence` (flash filesystem) | 15 MB |
| `0x3F00000` | Update history (flash filesystem) | 512 KB |
| `0x3F80000` | `BIOSCTRL` | 512 KB |

How full the slots are in every release on the disc (amber: 97% or more):

![How full the start-up, emergency and application slots are in every release and market, with each release's FPGA build. The Rest of World and Arabic 4.7x application images, the 4.76 China and LOW start-up images and the LOW application image are 97% full or more.](guides/img/releases-slot-fill.svg)

How much of each slot the Rest of World images take:

| | 1.35 | 2.47 | 3.43 | 4.73 | 4.76 |
|---|---|---|---|---|---|
| Start-up image | 6.5 MB (65%) | 6.8 MB (68%) | 6.9 MB (69%) | 8.9 MB (89%) | 8.9 MB (89%) |
| 911 start-up image | none | 6.8 MB (68%) | 7.2 MB (72%) | not seen | 9.1 MB (91%) |
| Emergency image | 3.5 MB (88%) | 3.5 MB (88%) | 3.5 MB (88%) | 3.6 MB (90%) | 3.6 MB (90%) |
| Application image | 25.8 MB (80%) | 22.7 MB (70%) | 22.9 MB (71%) | 31.9 MB (99%) | 32.0 MB (99%) |

The boot loader (62 KB) and the FPGA bitstreams (729 KB) are the same size in every
release. The 4.73 sizes come from the image headers in unit flash, which match the disc
files wherever both exist.

- **The boot loader has never changed.** `ipl-pcm31_9600.bin` is the same file in every
  folder on the disc and in every unit flash we've compared (3.43, 4.73 and two 4.76). It
  was built on 18 June 2008. *(disc, unit)*
- **4.7x nearly fills the application slot:** 32.0 of 32.25 MB, about 236 KB to spare. Up
  to 3.43 the slot was 70 to 80% full, and 2.47's application image is about 3 MB smaller
  than 1.35's. *(disc, unit)*
- **The LOW build (no hard drive) has its own layout.** Its application slot ends at
  `0x2B40000` (27.5 MB), a 2.75 MB debug flash filesystem (`PCM3_Debug.efs`) follows, and
  `/HBpersistence` moves down to `0x2E00000` and grows to 17 MB. The update history and
  `BIOSCTRL` stay where they are. So the slot boundaries are not fixed by the hardware.
  *(disc)*
- **Nothing guards the end of a slot.** The disc holds no partition table. The flash
  driver takes the whole 64 MB, the two flash filesystems carry their own size, and the
  start-up image fixes only where the application image starts (`memifs ... -o
  0x00FC0000`, in LOW too); its length comes from its own header. The updaters take each
  file's address from its `ADR` folder name, and the only bound check we found is that
  address plus size fits in the 64 MB. An application image that outgrew its slot would
  most likely be written over the start of `/HBpersistence`. *(disc; read from the files,
  not tested)*
- **An update erases only the blocks it writes.** After the emulated 3.43 to 2.47 update,
  2.47's application image sat at `0x0FC0000` as it should, but the last 153 KB of 3.43's
  longer one was still in flash past it. The image's header gives its length, so the
  leftover should do no harm, but a flash backup from a downgraded unit carries part of
  the newer image. *(emu)*

### Arabic, China and LOW

All eight Arabic and China folders use the Rest of World addresses. Their boot loader,
both FPGA copies and emergency image are byte for byte the Rest of World ones of the same
generation. Of the flash files, only the start-up and application images and the two
factory flash filesystems differ. *(disc)*

| Folder | Software line (`System_CD`) | Start-up image | 911 start-up image | Application image |
|---|---|---|---|---|
| 3.43 Arabic | `..._ARABIC_VR_9X1_13.4_14181D9K` | 7.0 MB (70%) | 7.2 MB (72%) | 23.2 MB (72%) |
| 4.76 Arabic | `..._ARABIC_MOPF_SOP_STEP9.6_15245CS9` | 8.9 MB (89%) | 9.1 MB (91%) | 32.2 MB (99.9%) |
| 1.35 China | `..._G1_17.6_CHINA_DB1_14183HFC` | 7.9 MB (79%) | none | 30.1 MB (93%) |
| 1.51 China | `..._G1_17.6_CHINA_DB2_14183OFD` | 7.9 MB (79%) | none | 30.1 MB (93%) |
| 2.47 China | `..._ASIA_VR_E2_12.8_DB1_14183BEN` | 8.2 MB (82%) | 8.2 MB (82%) | 26.8 MB (83%) |
| 2.51 China | `..._ASIA_VR_E2_12.8_DB2_14183NEO` | 8.2 MB (82%) | 8.2 MB (82%) | 26.8 MB (83%) |
| 3.43 China | `..._ASIA_VR_9X1_13.4_DB1_14181E9K` | 8.3 MB (83%) | 8.5 MB (85%) | 26.9 MB (83%) |
| 3.51 China | `..._ASIA_VR_9X1_13.4_DB2_14183M9L` | 8.3 MB (83%) | 8.5 MB (85%) | 26.8 MB (83%) |
| 4.76 China | `..._ASIA_MOPF_SOP_STEP9.6_15245DS9` | 9.8 MB (98%) | 9.97 MB (99.7%) | 30.7 MB (95%) |
| 4.76 LOW | `..._LOW_MOPF_SOP_STEP9.6_15245BS9` | 9.7 MB (97%) | 9.9 MB (99%) | 27.0 of 27.5 MB (98%) |

The 4.76 rows are the `_MOPF` images. The number at the end of each line is the install
list's build: `14181D` in `14181D9K` is `0114181D`.

- **China carries one more start-up image,** `PCM3_IFS1_Navis.ifs`, in every China
  folder. China start-up images are about 1.4 MB bigger than Rest of World up to 3.51 and
  0.9 MB bigger on 4.76. Its application images are about 4 MB bigger up to 3.51, but
  1.3 MB smaller on 4.76.
- **The fullest slots on the disc** are the 4.76 Arabic application image and the 4.76
  China 911 start-up image, with about 34 KB to spare each.

What the market builds change inside *(disc)*:

- **Arabic** is the Rest of World build with Arabic text support: no extra features, and
  the same activations and factory settings except one. The start-up image's system font
  is "HB Univers Arabic 420" instead of "Linotype Univers 420 Condensed". The application
  (`PCM3Reload`) gains a right-to-left text-shaping engine (424 KB on 3.43, 268 KB on
  4.76). The two `eu` map-style archives on the hard disk hold a Middle East style
  (`PCM31me*` fonts), and 4.76 picks the `_arabic` speech-dialog configs, which Rest of
  World installs too. The one factory setting that differs (`CVALUE000203b3.CVA`) asks
  for navigation database 5.0.0 exactly, with a seventh part called `CITY`; Rest of World
  accepts 4.0.0 to 6.0.0.
- **China** swaps the navigation for a Harman/Navis engine (`/mnt/ifs_app/HNbin`) and
  drops the map styles, text-to-speech, XM, the browser and the DAB driver. Its hard-disk
  module adds a Chinese font and a pinyin dictionary (`/mnt/share/asianspeller`).
- **`PCM3_IFS1_Navis.ifs`** (marker `pcm31_navis`, "Navis Build Variant") is a debug-style
  China start-up image: its serial shell isn't behind the debug-mode check, processes that
  die no longer shut the system down, and the nav engine logs verbosely. Signatures for it
  (module type `PCM31APN`) are in every China folder, but no install list uses it.
- **China DBv2** (1.51, 2.51, 3.51) is a China-branch rebuild with a newer Navis engine
  that needs navigation database 2.0.0 instead of 1.0.0. The hard-disk files and flash
  layout are the same as DBv1. Each DBv2 build reads only its own install list and 1.35
  China units are sent to DBv1, so nothing on this disc moves a unit from DBv1 to DBv2.
- **China's "64 MB video RAM" images** are copies of its 128 MB ones (identical file for
  file up to 2.51; 3.43 and 3.51 differ only in the marker text). The real 64 MB build is
  LOW.
- **LOW** is the hardware without a hard disk or navigation. Its emergency image's display
  config calls it "G1/E2 LOW", with 64 MB video RAM (the standard one says "HIGH"). Its
  start-up image uses a Chinese system font ("Becker Univers Chinese"), its application
  image carries the Chinese language file and pinyin dictionary, and its bigger
  `/HBpersistence` holds the 68 custom boot screens that hard-disk units keep on the disk.
  The extra flash filesystem at `0x2B40000` mounts as `/mnt/debug`. All four 4.76 folders
  carry both emergency images; LOW's install list writes `PCM3_Emergency_LOW.ifs`.

## The FPGA and the updater

- The FPGA bitstream (flash `0x40000`) travels in the I/O-controller module, and on 2.47
  and 3.43 also in the drive-check module. The emergency module carries its own copy at
  `0x100000`. *(disc)*
- **The updater erases the FPGA early and writes it last.** Its job list puts the FPGA
  erase among the first jobs and the program and verify among the last. An update that
  stops partway therefore leaves the FPGA area blank. The emergency module goes first and
  keeps its own FPGA copy, which is presumably what lets the unit come back for another
  try. *(emu: the unit's own update code, seen when an emulated update stopped)* Every
  release folder also carries the erase as a script, `SCR/erase_FPGA`
  (`flashit -v -x -a0x00040000 -e0x000C0000`), though no install list names it. *(disc)*
- Up to 4.73, each release accepts one more FPGA version than the one before and brings a
  new bitstream. Pairing them one to one (`D_09285A` = `0x00020100` and so on) is our
  reading of the order, not something read from the bitstream. It is also why writing an
  older release's start-up image alone over a newer one is riskier than a proper update:
  the older image may not accept the newer FPGA, while an update writes the matching
  bitstream too.

## Updating across releases

| From | To | How | Result |
|---|---|---|---|
| 3.43 | 2.47 | USB stick, 2.47's install list under 3.43's name | Done on a real unit and in the emulator. Six modules and 2.47's FPGA bitstream (`D_09285A`), about 12 minutes of flashing; 2.47 then started and mounted the drive. Needs QNX4 data and share partitions (below). |
| 2.47 | 3.43 | USB stick, 3.43's install list under 2.47's name | Done on a real unit: six modules (emergency, I/O controller, drive check, application, hard-disk, configuration) and 3.43's FPGA bitstream (`D_10395A`), about 12 minutes. In the emulator it stopped at the drive check (error 3019, with the FPGA area left blank) only because the emulator doesn't run 2.47's mount script. |
| 4.73 | 4.76 | Stock 4.76 disc | Done. Emergency module skipped (same version); I/O controller, application, hard-disk and configuration modules installed. The start-up, application, FPGA and emergency areas then match the 4.76 disc's files byte for byte. *(emu)* |

Both moves between 2.47 and 3.43 ran on a real PCM in December 2026, by USB stick, on a drive
with QNX4 data and share partitions. On 2.47 the unit started with a white Porsche screen;
the 3.xx map set, Map Zoom Support and the Toolkit sticks all worked. While 2.47's updater
flashes, its flash driver prints an `f3s_recover_boot` line for `/HBpersistence` and the
update history about once a second on the service console; that's normal. 4.73 to 4.76 is
Porsche's own update; the emulator run started from a real 4.73 unit's flash. How to put
one release's install list under another's name is in
[guides/RECOVERY.md](guides/RECOVERY.md#from-247-to-343-by-usb-stick).

**Which install list a unit reads** is set by its running software. The media rules in
the application image (`mcd.cfg`, section `[SW_UPDATE]`) look for one file name at the
disc's root: 1.35 looks for `HBUPDATE.DEF`, and from 1.51 and 2.xx on each build looks
only for its own list (`PCM31RDW300.def`, `PCM31ARB400.def` and so on). The Arabic, China
and Rest of World lists of one generation accept the same hardware IDs, so the file name
is what keeps them apart. The hardware ID only splits 1.xx China units (`0828`) from the
rest (`0829`), and LOW (`1220`) from the other 4.76 units (`1221`). *(disc)*

**Going back to 1.35 or 2.47 needs QNX4 data and share partitions.** Those releases can't
mount QNX6 (above), and no script in the 2.47 or 3.43 update reformats a partition. The
trip down finishes either way, because 3.43's own updater runs it; on a QNX6 disk, 2.47
would then run without `/mnt/share` and `/mnt/data`, and the trip back up would most
likely stop at the drive-check module, with the FPGA erased. A unit updated up from 2.x
most likely still has QNX4 there; a drive set up by 3.xx or later may not (see
[Hard drive](VERSIONS.md#hard-drive)). A QNX4 partition has `.bitmap` and `.inodes` files
at its top, so `ls -a /mnt/data /mnt/share` tells you before you start.

The real unit's data and share partitions were QNX6. They were reformatted as QNX4 on the
running 3.43 unit, from the service console with the drive's own `dinit` (in
`/mnt/data/tools`), after unmounting them; the map partition was left alone. 3.43 runs on
QNX4 data and share, and the next update's hard-disk module filled them again.

The engineering menu's **Harddisk > 3 init** item ("initialize partitions & format") can't
do this on a production unit, and it isn't harmless either. It asks nothing; it first
force-unmounts `/mnt/data`, `/mnt/share` and `/mnt/nav`, then looks for `fdisk` and
`dinit` only in `/sbin` and on a Harman development path, where no production unit has
them. It stops with "dinit not found!" and leaves the whole drive, the map included,
unmounted until the next restart. Where the tools exist it would repartition the whole drive
to a fixed layout and format all three partitions, the map included, so it couldn't do the
data-and-share-only reformat above either. Its **2 HD** item remounts the partitions as QNX4
only, so on a drive with QNX6 data and share only a restart brings those back. *(3.43 and
2.47 read from the code, 3.43 also run in the emulator; 4.76's Harddisk page has no such
item.)*

Each release's hard-disk module carries a `clean_up_hdd` script. The Rest of World copy is
the same from 1.35 to 3.43 (dated 2009); 4.76's (dated 2011) also removes two measurement
scripts from `/mnt/data/tools`. It deletes the map style archives
(`/mnt/share/MapStyles/Map*Archive.xar`; the module brings new ones as `*_precopy.xar`),
core dumps, traces and `*.txt` files in `/mnt/data` and `/mnt/data/log`, and, under the
comment "at old location", `/mnt/nav/acios*` and `/mnt/nav/SDS.iso`. It leaves the map
database (`/mnt/nav/pkgdb`) and the voice data under `/mnt/share/acios` alone. *(disc)*

The China copies delete more: files named like the China map database (`HEADER.ISO`,
`MAP.map` and seven others) from the top of `/mnt/nav`, an old Navis backup
(`/mnt/share/Backup.dat`) and `/mnt/share/HBdata`, which on Rest of World units holds the
speech image (`sss_tts.iso`, 414 MB). LOW has no hard-disk module and so no clean-up.
*(disc)*

## Not covered yet

- The application image (`PCM3_IFS2.ifs`) from release to release (the market builds
  of one release are compared above).
- What opens the hidden games screen, and what installs the unused signed module types.
- What the Arabic navigation database's `CITY` part is; no Arabic map database is on the
  disc.
- Releases that aren't on the 2015 disc, apart from 4.73 (4.63, for example).

Seen something here on a unit that doesn't match? Please
[open an issue](https://github.com/dspl1236/PCM-Forge/issues).
