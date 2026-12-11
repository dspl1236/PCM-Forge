# Reverse-Engineered File Formats (MIB2 / QNX)

Format notes recovered while building the unpackers in `tools/`. Useful for anyone parsing
Harman MIB2 / QNX Neutrino 6.5 images. All offsets little-endian unless noted.

---

## 1. `app.img` (MMX application image)

- Custom header `EB 10 90 00 …` (looks like a FAT BPB but the values are garbage). **Not a
  standard filesystem** — do not try to mount it.
- Contains **788 uncompressed 32-bit ARM ELFs** back-to-back. Scan for
  `7F 45 4C 46 01 01 01` (`\x7fELF`, 32-bit LE) with `e_machine == 0x28` (ARM); compute size
  from `max(e_shoff + e_shnum*e_shentsize, e_phoff + e_phnum*e_phentsize)` and dump.
- Binaries are QNX (`interpreter /usr/lib/ldqnx.so.2`); version strings read
  `qnx-armv7-650sp1` → QNX Neutrino 6.5.0 SP1, ARMv7-LE.
- The GEM script library is plaintext shell in the region ~`0x16D90000–0x16E90000`.

See `tools/enumerate_elfs.py`.

---

## 2. QNX6 IFS (`ifs-root.ifs`) — LZO, block-framed

Layout: 8-byte ARM trampoline, then a `startup_header` at file offset `0x08`
(signature `EB 7E FF 00`). Field map (from the header, verified by
`ram_size == startup_size + imagefs_size`):

| off (from 0x08) | field | value (example) |
|-----|-------|-------|
| 0x00 | signature | `0x00FF7EEB` |
| 0x06 | flags1 | `0x09` (compression bits → LZO) |
| 0x0A | machine | `0x28` (ARM) |
| 0x20 | startup_size | `0x22108` |
| 0x24 | stored_size | `0x65DC08` (compressed, on-disk) |
| 0x2C | imagefs_size | `0xE86908` (uncompressed) |

The compressed **imagefs** begins right after the startup (`0x08 + startup_size = 0x22110`)
and is a series of **blocks**:

```
[ 2-byte BIG-ENDIAN compressed length ][ LZO1X stream → 0x10000 uncompressed ] ...
```

Each block decompresses to 64 KiB (last smaller); the stream ends with the LZO1X EOF marker.
Decompressed result is a standard QNX **image filesystem** (image_header `imagefs`, then
dirents with file offset/size). See `tools/ifs_extract.py`.

### LZO1X gotcha (the one that bites everyone)
A from-scratch LZO1X decoder must implement the **`state` machine** exactly. The trap: the
**post-literal-run short match (`state == 4`) copies 3 bytes, not 2.** Getting this wrong
silently corrupts output a few KB in (back-references drift). `tools/lzo1x.py` is a faithful
port of the Linux kernel `lib/lzo/lzo1x_decompress_safe.c`.

---

## 3. QNX EFS / F3S (`efs-system.efs`) — UCL/LZO, **little-endian**

QNX flash filesystem (`devf` driver). Magic **`QSSL_F3S`**. **Important:** the public
`efsdump.c` reference assumes **big-endian** (`ntohs`); the Harman/ARM images are
**little-endian** — read all metadata LE, no byte-swap.

- `boot_info` at file `0xC0` (`struct_size`, `rev`, `sig[8]="QSSL_F3S"`, `unit_index`,
  **`unit_total` @ +14**, `unit_spare` @ +16, `align_pow2` @ +18, `root extptr` @ +20).
- N units of `2^unit_pow2` (here 192 × `0x20000`). `extptr = { logi_unit:u16, index:u16 }`,
  `logi = physical+1` for a freshly-built image.
- **Heads** (32-byte extent records) grow **down** from each unit's end:
  `head[i] = unit_end − 32*(i+1)`. In the LE layout the **extent type is byte+1 of the
  status word** (`& 3`: FILE=3, DIR=2, SYS=1, XIP=0) — *not* the field the BE struct implies.
- Extent data: `data_offset = phys*unit_size + (hi*0x10000 + lo) << align_pow2`
  (`align_pow2 = 6` → ×0x40 here), length `text_size`, chained via `next`.
- A DIR head's text points to a `dirent` (`struct_size, moves, namelen, first extptr,
  name[4-aligned], stat{struct_size, mode, uid, gid, mtime, ctime}`); `mode & 0xF000`:
  dir `0x4000`, file `0x8000`.

### Per-file compression
File data may start with magic **`iwlyfmbp`** + `deflate_filehdr { sig[8], usize:u32,
blksize:u16, cmptype:u8 (0=LZO,1=UCL), flags }`, then blocks framed by
`cmphdr { prev, next, pusize, usize }` (all LE); compressed length = `next − 8`, decode to
the block's `usize`. The MHI2 RCC EFS uses **UCL (NRV2B)**. `tools/efs_extract.py` includes
a pure-Python `ucl_nrv2b_8` decompressor.

---

## 4. Software-update `metainfo` (SWDL)

INI-style, section names case-folded to lowercase. Key sections:

- `[common]` — release/variant/region metadata + **`MetafileChecksum`** (SHA1).
- per-device/`[…\File]` sections — `Source`, `Destination`, `FileSize`, `CheckSumSize`,
  `CheckSum`/`CheckSum1…` (SHA1 per `CheckSumSize` chunk).
- `[Signature]` — `signature1…8`, each 16 hex bytes → concatenated **128-byte = RSA-1024**
  signature over the metainfo SHA1, verified with the per-OEM Metainfo public key.

**Integrity quirk (CVE-2020-28656):** the metainfo checksum is computed over only
`[start → MetafileChecksum line]` + `[next line → "[Signature]" line]`. Since `[Signature]`
is the last section, **anything appended after it is parsed but unsigned.** See
[`FINDINGS.md` §5](FINDINGS.md#5-sd-card-delivery--cve-2020-28656-confirmed-on-this-firmware).

---

### Package layout (Porsche/MHI2)
The SD/USB update is **not** a 7-zip archive (the Polo/MIB2-STD used 7z). The card root holds
`metainfo2.txt` plus a set of `update61852-*.dat` containers with a custom magic
**`UPD\x00`** (`55 50 44 00`, then a small version/size header). The metainfo's `[…\File]`
sections describe the payloads via `FileName` / `Source` / `Destination`. The append-after-
`[Signature]` technique (above) adds an unsigned `[…\File]` section pointing at a file you
place on the card.

---

## 5. FEC / Data / Metainfo public-key blob (`*_public_signed.bin`, 288 bytes)

```
[ modulus n : 128 bytes (RSA-1024, big-endian) ]
[ exponent  : 32 bytes  (big-endian, == 3) ]
[ signature : 128 bytes (the blob signed by a VAG root key) ]
```

One per trust chain (FEC / DK / MI) per OEM (AU, BY, PO, SE, SK, VW, + generic). Public
halves only — not factorable in practice, and verification is OpenSSL-strict (see FINDINGS §2).

---

## 6. Navigation database package (MIB1/MIB2 High, `.psf`) — surveyed, not decoded

Looked over a VW-group **NAR 2024/2025** navigation update (`DevVersion
P376_N60S5MIBH3_NAR_NT_Q3.23`, ~15 GB unpacked) to judge whether it could ever feed the PCM 3.1.
Notes only, no map data is distributed here.

- **`metainfo2.txt`:** `vendor = "ESO"`, `region = "USA"`; two releases:
  - `./Mib1` for variant `FMU-H-*-*-*` (MIB1 High);
  - `./Mib2` for `FM2-*-*-*-*` / `QC2-*` / `FMQ-*`. The `FM2` wildcard covers Porsche PCM 4 (`FM2-P-N-EU-PO-MLE`, above).
  - Signed like any SWDL metainfo (`[Signature]` 1..8, §4).
- **`Mib2/NavDB/DBInfo/0/default/DBInfo.txt`:** `PartNumber1..7`, `ApplicationSoftwareVersionNumber="0376"`,
  `SystemName="NAR 2024/2025"`.
- **Layout:** `<Mib1|Mib2>/NavDB/<RegionNN_..._nar>/0/default/*.psf`, plus `Models/*.cff`, `common_nar`, `mapStyles_nar/0/default/<n>/navigation_styles_<OEM>_NAR.iso`, `SpeechResVDE/NAR_<state>/.../<state>.iso` and `TrufflesSpeech`.
  - The OEM style packs are numbered 1 AU, 2 VW, 5 BY, 7 **PO**, so the same DB ships Porsche map styles.
  - Mib1 also carries `Eggnog` (`EggnogDBVersion`).
- **`.psf` files** (per region: `_Basic`, `_StreetFirst`, `_StreetFirstZIP`,
  `_GeocodingBasenamesAndCompleteExtensions`, `_GlobalPOIIndices`, `_AdvancedRouting`, `_Landmark`,
  `_CityModel`, `_ADAS`; `common_nar`: `DTM_NAR_Texture`, `Topomap_NAR_Texture`, `CountryBorders_*`).
  - Every file starts `00 00 3C 00 00 00 F2 00`, followed by size/count fields and what look like two signed int32 pairs (possibly coordinates; unverified).
  - **Not whole-file encrypted:** `_StreetFirst` zips to ~63% (block entropy 6.2–7.5 bits/byte), so it is a bit-packed proprietary layout.
  - `_GlobalPOIIndices` sits at 7.9–8.0 bits/byte and does not compress: packed or encrypted, unknown.
- **Per-region `content.pkg` + `content.sig`** (Mib2 side, beside the `.psf` files):
  - `content.pkg` is JSON: `"FSC": "02310036,09310012,06310036,03310036"`, `"PSF_Version": "60"`,
    `"PSF_Detailed_Version"`, `countries`, `region`, `creationTime`, and a `file` list with per-file checksums.
    `02310036` is also the suffix of the package name; reading the four IDs as one per brand is a guess.
  - `content.sig` (~600 bytes) signs it.
- **On-unit gate (FEC):** this is the map licence described in [`FINDINGS.md`](FINDINGS.md).
  - The content package names FSC-IDs, and `Checker_FecChecker` only accepts the DB if that FSID is activated on the unit.
  - **One FSC per brand.** The unit turns its configured brand into a two-digit code and checks the FSC
    that starts with it: `02` Audi, `03` Bentley, `06` Porsche, `09` VW. In the NAR 2024–2025 package
    (`"FSC": "02310036,09310012,06310036,03310036"`) **a Porsche checks FSID `0x06310036`**; the
    `02310036` in the file name is the Audi one. An enabled entry E covers a requested F when
    `(E & 0xFFFFFF00) <= F <= E`, so a later `0x063100xx` (xx ≥ 0x36) also covers it.
  - A genuine map FSC is VIN-bound and RSA-signed with Porsche's own FEC key, so it can't be forged.
    No FSID table is built into the firmware.
  - **The factory FEC scripts are not a way round it** (checked on MU1416 US and MU1417 EU, whose
    navigation libraries are byte-identical):
    - `fec_off.sh` removes `/navigation/USE_FEC` and `USE_FEC_SIG`, but no binary reads those files
      (searched in `app.img`, the MMX IFS and both RCC IFS images, as ASCII and UTF-16). The
      navigation's "FEC active" flag is set to 1 in its constructor and nothing else writes it.
      `fec_off.sh` and `fec_on.sh` change nothing.
    - `disablesigcheck.sh` moves `content.sig` aside and touches `/navigation/NO_FEC_SIG`. With the
      flag on, a missing `content.sig` counts as a bad signature, so this makes the map check
      **fail**. `enablesigcheck.sh` undoes it.
    - Both scripts first remount `/mnt/system` and `/mnt/app` read-write, so they are not free to run.
  - The enabled-FEC list comes from the RCC FecManager (`/mnt/efs-persist/FEC/ExceptionList.txt`).
    Earlier notes say that list is protected only by MD5; that is **not verified**, and changing it
    would affect every feature on the unit, not just maps.

**PCM 3.1 relevance:** none directly. PCM 3.1 reads the Becker LIT/GDB/XAC family; the PCM 3.1
North America port used Audi MMI 3G+ / RNS-850 data, which is that same family. Using `.psf` data on a
PCM 3.1 would mean:
1. decoding the format, realistically by reverse-engineering the MMX nav reader in a MIB2 High image;
2. writing a full Becker map compiler (drawing, address index, POI, routing, speech).
Open.
