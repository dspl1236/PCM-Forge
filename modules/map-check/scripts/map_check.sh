#!/bin/ksh
# ============================================================
# PCM-Forge Toolkit: Map Update Check  (READ ONLY)
# ============================================================
# Checks a PCM 3.1 before the North America 2021/2022 (NAR 6.24) map update and
# says which of the two sets fits: the 3.xx set (software 3.43) or the 4.xx set
# (software 4.76; 4.73 in the emulator). See the Maps tab of the web app. It also checks every map pack
# of the installed map (its folder, its data file and that file's size) and says
# which disc brings back a pack that is missing or incomplete.
#
# Europe: on a PCM with Porsche's Europe map (PCM31_ECE_* packages) it checks for the
# Europe 6.36 update (in testing) instead: the Europe terrain packs that update builds
# on, the Europe activation level, the space it needs, and its own packs once installed.
# It lists the terrain folders and pack folders it finds, so a drive with another
# version of Porsche's Europe map can be compared with the one the update was tested on.
#
# It also checks the map files themselves the way the PCM's map installer does after a copy:
# the MD5 of three 100 KB pieces of each file (its start, middle and end) against the
# released file. A file that fails there stops an install with "Error code 1036, Data
# error"; the report names it. That takes seconds: it reads 300 KB of each file.
#
# It writes map_check_report.txt to the stick and shows the verdict on the
# status screen for 20 seconds. The check only reads: it changes no maps, settings
# or software. (The PCM's own stick launcher keeps a copy of the stick's 82-byte
# start file, as it does for every Toolkit stick.)
#
# What it reads: the size of PCM3Reload and the release named in /UpdateHistory
# (which software), named fields of /UpdateHistory (hardware ID, hard disk
# model, active map code level), /HBpersistence/CVALUE0002032d.CVA (map
# region), the file list of /mnt/nav, the sizes of the map pack files and the
# partition size from df, and whether the 3.43 zoom add-on (gd2map) is installed: its folder
# /HBpersistence/gd2map, its start-up line in /HBpersistence/hdd_ready.sh and its log
# /dev/shmem/gd2map.log; for the file check, three 100 KB pieces of each map file it
# knows, the names of the files in the pack folders and the names of the map installer's
# checkpoint files (/HBpersistence/lvm). It never reads the VIN, the activation file or
# any personal data.
#
# Usage (the Toolkit's run.sh calls it):  ksh map_check.sh <stick path>
# MAPCHECK_* variables point the checks at a test tree (tests/test_map_check.py).

U="${1:-/fs/usb0}"
export PATH="${MAPCHECK_BIN:+$MAPCHECK_BIN:}/proc/boot:/mnt/ifs_app/bin:/mnt/ifs_app/usr/bin:/mnt/ifs_app/usr/sbin:/bin:/usr/bin:/sbin:/usr/sbin:$PATH"
P=${MAPCHECK_P:-/HBpersistence}
UH=${MAPCHECK_UH:-/UpdateHistory}
N=${MAPCHECK_NAV:-/mnt/nav}
EXE=${MAPCHECK_EXE:-/HBproject/PCM3Reload}
NAVDEV=${MAPCHECK_NAVDEV:-/dev/hd0t79}
HD=${MAPCHECK_HD:-hd}          # the unit's hexdump (/proc/boot/hd); the tests pass a stand-in
HOLD=${MAPCHECK_HOLD:-20}      # seconds the verdict stays on the status screen
GLOG=${MAPCHECK_GDLOG:-/dev/shmem/gd2map.log}   # the zoom add-on's log (this boot only)
FB=:; [ -x "$FORGEBOX" ] && FB="$FORGEBOX"     # forgebox in RAM (run.sh puts it there), or a no-op
[ -n "$MAPCHECK_FB" ] && FB=$MAPCHECK_FB
R=$U/map_check_report.txt
TMPD=${MAPCHECK_TMP:-/tmp}; [ -z "$MAPCHECK_TMP" ] && [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs
NEED3=26700      # MB the nav partition needs for the 3.xx set (installed size + 1 GB)
NEED4=34300      # MB for the 4.xx set
NEEDE3=29900     # MB for the Europe 3.xx set (installed with terrain and satellite + 1 GB)
NEEDE4=32100     # MB for the Europe 4.xx set

prog() { echo "$1" > "$TMPD/forge_progress" 2>/dev/null; }
rep()  { echo "$*" >> "$R"; }
size_of() { set -- $(ls -lL "$1" 2>/dev/null); echo "${5:-0}"; }
oneline() { set -- $("$@" 2>&1); echo "$*"; }      # a command's output on one line (the unit has no tr)
mb() { s=$1; [ ${#s} -gt 6 ] && echo ${s%??????} || echo 0; }    # bytes -> decimal MB (ksh ints are 32-bit)
val() { sed -n "s/.*VersionName=$1 *: *Version=\([^ :]*\).*/\1/p" "$UH/release.cfg" 2>/dev/null; }
has() { for f in "$@"; do [ -f "$f" ] && return 0; done; return 1; }      # has <glob>: a file matches

prog "1/3 Reading the software version"
echo "PCM-Forge Map Update Check. The check only reads: no maps, settings or software were changed." > "$R"
rep "stick: $U"

# --- software ---
# 1. The size of PCM3Reload identifies the release exactly, when the file can be
#    listed. On a real 4.76 unit (958.2, 2026-12-10) it could not be, at either path.
# 2. Only then the update history names the release (SystemReleaseID V3.43 / V4.76).
#    FAM: 3 / 4 = 3.43 / 4.76 (tested on real units), 2 = 2.47 (the 3.xx set: runs on one real
#    2.47 unit, its install from the discs only in the emulator), 5 = 4.73 (the 4.xx set, tested in the emulator only: discs and USB stick),
#    1 = any other software (checked and reported, but no set is tested on it),
#    0 = unknown. SET = the map set for the software: 3 or 4, empty for 1.xx.
sz=$(size_of "$EXE")
[ "$sz" = 0 ] && sz=$(size_of /mnt/ifs_app/HBproject/PCM3Reload)
REL=$(val SystemReleaseID)
HOW="program size"
case $sz in
  22863872) SW=2.47; FAM=2;;
  22876160) SW=3.43; FAM=3;;
  24580096) SW=4.73; FAM=5;;
  24682496) SW=4.76; FAM=4;;
  24956928) SW="4.76 (Arabic release)"; FAM=4;;
  0) HOW="update history"
     case $REL in
       V2.47) SW=2.47; FAM=2;;
       V3.43) SW=3.43; FAM=3;;
       V4.73) SW=4.73; FAM=5;;
       V4.76) SW=4.76; FAM=4;;
       "")    SW="unknown (no update history, PCM3Reload not found)"; FAM=0; HOW="";;
       *)     SW="${REL#V}"; FAM=1;;
     esac;;
  *) SW="${REL:+${REL#V}, }PCM3Reload $sz bytes"; FAM=1;;
esac
SET=""
case $FAM in
  2|3) SET=3;;
  4|5) SET=4;;
  1)   case $REL in V2*|V3*) SET=3;; V4*) SET=4;; esac;;
esac
rep "software: $SW${HOW:+ (from the $HOW)}"
case $FAM in
  1) rep "NOTE: the map sets are tested on software 3.43 and 4.76 (and 2.47 on one real unit, 4.73 in the emulator), not on $SW.";;
  5) rep "NOTE: on software 4.73 the 4.xx set is tested in the emulator only: it installs from the discs and from the USB stick, and the map, address entry, POI search and routes work. It has not run on a real 4.73 yet.";;
  2) rep "NOTE: software 2.47: the 3.xx set and the zoom add-on run on one real 2.47 unit (both were installed while it ran 3.43); installing the set on 2.47 has run in the emulator only. Like 3.43 it needs the zoom add-on, or the map is blank when zoomed out (it drew to the 750 m step).";;
esac
rep "update history: SystemReleaseID $REL, HeadunitReleaseID $(val HeadunitReleaseID)"
if [ "$sz" = 0 ]; then
  rep "PCM3Reload: not listed at $EXE or /mnt/ifs_app/HBproject"
  rep "  folders: $(oneline ls -ld /HBproject /mnt/ifs_app/HBproject)"
  rep "  files: $(oneline ls -l /HBproject/PCM3Reload /mnt/ifs_app/HBproject/PCM3Reload)"
fi

# versioninfolist holds binary "NAME\0;VALUE\0;" records. The unit's sed and grep
# stop at NUL bytes, so take the ASCII column of hd -v (from column 56, where NUL
# and space print as '.') and join the lines. Only the named fields are copied.
VL=$UH/versioninfolist
VLT=""
if [ -f "$VL" ]; then
  $HD -v "$VL" 2>/dev/null | sed 's/^.\{56\}//' > "$TMPD/mapcheck_vl.txt"
  while IFS= read -r l; do VLT="$VLT$l"; done < "$TMPD/mapcheck_vl.txt"
  rm -f "$TMPD/mapcheck_vl.txt"
fi
vl() { echo "$VLT" | sed -n "s/.*$1\.;\([^;]*\)\.;.*/\1/p"; }
HW=$(vl HWID_PCM3)
rep "hardware ID: ${HW:-not readable}"
rep "hard disk model: $(vl HDD_MODEL | sed 's/\./ /g')"
SWID=$(vl 'NavDB_NA_SWID.(active)')
rep "active map code (NavDB North America): ${SWID:-not listed}"
ESWID=$(vl 'NavDB_ECE_SWID.(active)')
[ -n "$ESWID" ] && rep "active map code (NavDB Europe): $ESWID (level ${ESWID%??????})"

# --- navigation drive and partition ---
prog "2/3 Reading the installed map"
# df (1 KB blocks: device, total, used, free). A /dev/hd line means the nav partition is mounted.
DFL=$(df -k "$N" 2>/dev/null | grep "$N")
HDD=0
[ -d "$N/pkgdb" ] && HDD=1
[ -e "$NAVDEV" ] && HDD=1
case $DFL in /dev/hd*) HDD=1;; esac
psz=${MAPCHECK_NAVBYTES:-$(size_of "$NAVDEV")}; PMB=$(mb "$psz")
# the device node gave no size on a real unit: take it from df
if [ "$PMB" = 0 ] && [ -z "$MAPCHECK_NAVBYTES" ]; then
  set -- $DFL
  case $2 in ''|*[!0-9]*) ;; *) [ ${#2} -gt 3 ] && PMB=${2%???};; esac
fi
used=0
if [ $HDD = 1 ]; then
  ls -lR "$N" > "$TMPD/mapcheck_ls.txt" 2>/dev/null
  while read a b c d e rest; do
    case $a in -*) used=$((used + $(mb $e)));; esac
  done < "$TMPD/mapcheck_ls.txt"
  rm -f "$TMPD/mapcheck_ls.txt"
  # a partition cannot be smaller than the files on it: then the size was misread, do not judge by it
  [ "$PMB" -gt 0 ] && [ "$PMB" -lt "$used" ] && PMB=0
  if [ -d "$N/pkgdb" ]; then rep "navigation drive: present ($N/pkgdb)"
  else rep "navigation drive: present, but it has no map folder ($N/pkgdb)"; fi
  if [ "$PMB" -gt 0 ]; then rep "nav partition: $PMB MB, used by files about $used MB, free about $((PMB - used)) MB"
  else rep "nav partition: size not readable; used by files about $used MB"; fi
  [ -n "$DFL" ] && rep "df: $DFL"
  [ "$PMB" = 0 ] && rep "disk devices: $(oneline ls /dev/hd0 /dev/hd0t*)"
else
  rep "navigation drive: NOT FOUND ($N/pkgdb missing)"
fi

# --- nav partition mount state, read only. Evidence for the 4.76 "Error code 1038" question: on a
#     PCM with no map, an update stops with 1038 (nothing written) when /mnt/nav is not yet mounted at
#     the moment the update starts. The check runs at about the time an owner inserts disc 1. ---
case $DFL in
  /dev/hd*) set -- $DFL; NM="mounted from $1"
            if [ -w "$N" ]; then NM="$NM, writable"; else NM="$NM, read-only"; fi;;
  *)        NM="NOT mounted"
            # df lives on the drive (/mnt/data/tools): no answer at all is not proof of anything
            [ -z "$(df -k "$N" 2>/dev/null)" ] && NM="not known (df gave no answer)"
            [ "$NM" != "NOT mounted" ] && [ -d "$N/pkgdb" ] && NM="$NM; the map folder can be read";;
esac
rep "nav mount: $NM"
# the unit's own log (a RAM ring buffer, read once): its newest line gives the time now (the unit's
# boot time and date are not set that early), then its lines about the nav partition, at most 8
sloginfo < /dev/null > "$TMPD/mapcheck_slog.txt" 2>/dev/null
# (the newest line that starts with a time: the log also holds wrapped and blank lines)
LT=""
while read a b c d; do case $c in [0-9][0-9]:[0-9][0-9]:[0-9][0-9]) LT="$a $b $c";; esac; done < "$TMPD/mapcheck_slog.txt"
rep "system log, newest line: ${LT:-none}"
grep -i "mnt/nav" "$TMPD/mapcheck_slog.txt" > "$TMPD/mapcheck_slognav.txt" 2>/dev/null
I=0
while read l; do I=$((I + 1)); done < "$TMPD/mapcheck_slognav.txt"
if [ $I = 0 ]; then rep "system log, /mnt/nav: no lines"
else
  rep "system log, /mnt/nav ($I lines, the last 8):"
  J=0
  while read l; do J=$((J + 1)); [ $J -gt $((I - 8)) ] && rep "  $l"; done < "$TMPD/mapcheck_slognav.txt"
fi
rm -f "$TMPD/mapcheck_slog.txt" "$TMPD/mapcheck_slognav.txt"

# --- map region (navigation writes it from the installed map) ---
C=$P/CVALUE0002032d.CVA
if [ -f "$C" ]; then
  # binary file (... "USA" 00): grep stops at the NUL bytes on the unit, so look at the hex dump too
  if $HD "$C" 2>/dev/null | grep -q "55 53 41" || grep -q USA "$C" 2>/dev/null; then REG=USA; else REG=other; fi
else REG="none"; fi
rep "map region: $REG"
# another region: its readable text (a small region object, no personal data)
if [ "$REG" = other ]; then
  RTX=$($HD -v "$C" 2>/dev/null | sed -n '1,3s/^.\{56\}//p')
  rep "map region file (text): $(echo $RTX)"
fi

# --- installed map packages ---
MAP="none"; V6=""; TER=0
H311=0; H314=0; H324=0; HOTH=0; HSAT=0
EMAP="none"; E6=""; HE636=0; HECE=0
if [ $HDD = 1 ]; then
  rep "installed packages:"
  for f in "$N"/pkgdb/*.pkg; do
    [ -f "$f" ] || continue
    b=${f##*/}
    case $b in
      PCM31_NA_N311_1212_*) w="Porsche North America 2012"; MAP="Porsche North America 2012"; H311=1;;
      PCM31_NA_N314_1511_*) w="Porsche North America 2015"; MAP="Porsche North America 2015"; H314=1;;
      PCM31_NA_N324_3X_*)   w="6.24 update, 3.xx set";      MAP="6.24 update"; V6=3; H324=1;;
      PCM31_NA_N324_4X_*)   w="6.24 update, 4.xx set";      MAP="6.24 update"; V6=4; H324=1;;
      PCM31_NA_N324_SH_*)   w="6.24 update, shared discs";  H324=1;;
      PCM31_ECE_N636_3X_*)  w="Europe 6.36 update, 3.xx set"; EMAP="Europe 6.36 update"; E6=3; HE636=1;;
      PCM31_ECE_N636_4X_*)  w="Europe 6.36 update, 4.xx set"; EMAP="Europe 6.36 update"; E6=4; HE636=1;;
      PCM31_ECE_N636_SH_*)  w="Europe 6.36 update, shared discs"; HE636=1;;
      PCM31_ECE_*)          w="Porsche Europe";             HECE=1; [ "$EMAP" = none ] && EMAP="Porsche Europe";;
      PCM31_NA_*)           w="North America, other";       HOTH=1; [ "$MAP" = none ] && MAP="North America, other";;
      PCM31_World_*)        w="satellite (world)";          HSAT=1;;
      *)                    w="other";;
    esac
    rep "  $b  ($w)"
  done
  [ $((H311 + H314 + H324 + HOTH + HE636 + HECE)) = 0 ] && rep "  (no North America or Europe map package)"
  # only the update's shared-disc packages: an update that stopped part way
  if [ $H324 = 1 ] && [ -z "$V6" ] && [ -n "$SET" ]; then V6=$SET; MAP="6.24 update (part of it)"; fi
  if [ $HE636 = 1 ] && [ -z "$E6" ] && [ -n "$SET" ]; then E6=$SET; EMAP="Europe 6.36 update (part of it)"; fi
  [ "$MAP" = none ] && MAP=$EMAP
  rep "current map: $MAP"
fi
NREL=$((H311 + H314 + H324))
EU=0; [ $((HE636 + HECE)) -gt 0 ] && EU=1
NOMAPS=0; [ $HDD = 1 ] && [ $((NREL + HOTH + HE636 + HECE)) = 0 ] && NOMAPS=1

# --- map packs ---
# One line per pack folder of the known releases: REL FOLDER DATAFILE SIZE DISC, from the
# real sets (Porsche's 2012 and 2015 maps as installed by the factory, our 6.24 sets, the
# satellite package). REL: N311 / N314 = Porsche 2012 / 2015, T = Porsche terrain (both),
# U3 / U3G / U4 = the 6.24 3.xx set, its two-file variant, the 4.xx set, SH = its discs 5-6,
# SAT = satellite. DISC = the DVD of that release's own set that carries the folder
# (T: the 2-disc Porsche terrain set). Every folder holds its data file and FOLDER.conf.
# Europe: TE = Porsche's Europe terrain (as on a 2010 Panamera drive; DISC 0 = not on
# our discs), E3 / E4 = the Europe 6.36 3.xx / 4.xx set, ESH = its shared discs 4-6.
packs() {
  if [ -n "$MAPCHECK_PACKS" ]; then while read a b c d e; do pk "$a" "$b" "$c" "$d" "$e"; done < "$MAPCHECK_PACKS"; return; fi
  while read a b c d e; do pk "$a" "$b" "$c" "$d" "$e"; done <<'EOF'
N311 Attention_NA_4_4_1 PN1109NA00A1141A490.5_1.ATLAS 584926240 2
N311 Attention_NA_OLD_4_4_1 NA_Q3_2011_R0.lwd 1005568 2
N311 City_NA_4_4_1 PN1109NA00A11403487.4_2.ATLAS 310797232 2
N311 GDB_NA_4_4_2 AN131_v36c.gdb 1302584635 1
N311 LABEL_PCM3_4_0_2 LABELdata.DB 2048 1
N311 LIT_NA_4_4_1_A AN131_a_L1.DB 1999992832 2
N311 LIT_NA_4_4_1_B AN131_a_L2.DB 1081276416 2
N311 SDB_PCM3_4_0_2 SP_1884WP_01.DB 11812864 1
N311 SDS_NA_4_4_1 SDS_Data.iso 116883456 2
N311 TMC_NA_4_4_1 kN113NAx01t01t01.DB 5955584 2
N311 XAC_NA_4_4_1 kN113NAx01t01.db 1992142848 1
N314 Attention_NA_4_7_1 APN143NA1510P30961b.5_1.ATLAS 641166112 3
N314 Attention_NA_OLD_4_7_1 NA_Q314_PCM31_DBX00738.lwd 1112064 3
N314 City_NA_4_7_0 3PN143NA1443P30960a.4_2.ATLAS 1145013264 4
N314 GDB_NA_4_7_1 AN432_v36b.gdb 1834008906 1
N314 LABEL_NA_4_5_1 LABELdata.DB 2048 1
N314 LIT3_NA_4_7_2_A AN432a_L1.DB3 1999978496 2
N314 LIT3_NA_4_7_2_B AN432a_L2.DB3 1999992832 2
N314 LIT3_NA_4_7_2_C AN432a_L3.DB3 456749056 2
N314 LIT_NA_4_7_2_A AN432z_L1.DB_LIT 1999992832 4
N314 LIT_NA_4_7_2_B AN432z_L2.DB_LIT 1422721024 4
N314 SDB_NA_4_5_1 SP_1884WP_01.DB 11812864 1
N314 SDS_NA_4_7_1 SDS_Data.iso 128497664 2
N314 TMC_NA_4_7_1 kN143NAx12t01.db 6275072 2
N314 XAC_NA_4_7_1_A kN143NAx12_0.db 2141562880 1
N314 XAC_NA_4_7_1_B kN143NAx12_1.db 195035136 1
T Terrain_NA_4_0_2A 86_DTM_3G_NT_NAR.4_4.0.ATLAS 2097143696 1
T Terrain_NA_4_0_2B 86_DTM_3G_NT_NAR.4_4.1.ATLAS 2097149808 1
T Terrain_NA_4_0_2C 86_DTM_3G_NT_NAR.4_4.2.ATLAS 1202786576 2
TE Terrain_ECE_4_1_0A 72_Europe.4_2.0.ATLAS 1999994640 0
TE Terrain_ECE_4_1_0B 72_Europe.4_2.1.ATLAS 214194880 0
E3 LIT_ECE_6_36_0_A EJ211Pa_L1.DB_LIT 2146975744 1
E3 LIT_ECE_6_36_0_B EJ211Pa_L2.DB_LIT 2146983936 1
E3 LIT_ECE_6_36_0_C EJ211Pa_L3.DB_LIT 2146988032 2
E3 LIT_ECE_6_36_0_D EJ211Pa_L4.DB_LIT 2147000320 2
E3 LIT_ECE_6_36_0_E EJ211Pa_L5.DB_LIT 1249980416 3
E4 LIT3_ECE_6_36_0_A EJ211Pa_L1.DB3 2146975744 1
E4 LIT3_ECE_6_36_0_B EJ211Pa_L2.DB3 2146983936 1
E4 LIT3_ECE_6_36_0_C EJ211Pa_L3.DB3 2146988032 2
E4 LIT3_ECE_6_36_0_D EJ211Pa_L4.DB3 2147000320 2
E4 LIT3_ECE_6_36_0_E EJ211Pa_L5.DB3 1249980416 3
E4 LIT_ECE_6_36_0_A EJ211Pa_L1.DB_LIT 2146975744 3
ESH GDB_ECE_6_36_0 EJ211_v37a.gdb 2147371105 4
ESH XAC_ECE_6_36_0_A kN221EUx01_0.db 2143248384 4
ESH SDS_ECE_6_36_0 SDS_Data.iso 263061504 4
ESH TMC_ECE_6_36_0 kN221EUx01t01.db 18790400 4
ESH LABEL_ECE_6_36_0 LABELdata.DB 2048 4
ESH SDB_ECE_6_36_0 SP_1884WP_01.DB 11812864 4
ESH PIT_ECE_6_36_0 EJ211a.PIT 8869262 4
ESH XAC_ECE_6_36_0_B kN221EUx01_1.db 2142963712 5
ESH Attention_ECE_6_36_0_B APN221EU22093P1664a.5_1.1.ATLAS 2097146768 5
ESH XAC_ECE_6_36_0_C kN221EUx01_2.db 254181376 5
ESH Attention_ECE_6_36_0_A APN221EU22093P1664a.5_1.0.ATLAS 2097139040 6
ESH GDB2_ECE_6_36_0 EJ211_v37a.gd2 1483073869 6
ESH Attention_ECE_6_36_0_C APN221EU22093P1664a.5_1.2.ATLAS 842777616 6
SAT Satellite_World_1_0_4A PN0809WO00B0926I263.4_4.0.ATLAS 2097122496 1
SAT Satellite_World_1_0_4B PN0809WO00B0926I263.4_4.1.ATLAS 1240262752 1
U3 GDB_NA_6_24_0 AJ031_v36a.gdb 2133257978 4
U3 LIT_NA_6_24_0_A AJ031Ga_L1.DB_LIT 2146977792 1
U3 LIT_NA_6_24_0_B AJ031Ga_L2.DB_LIT 2146981888 2
U3 LIT_NA_6_24_0_C AJ031Ga_L3.DB_LIT 2146998272 3
U3 LIT_NA_6_24_0_D AJ031Ga_L4.DB_LIT 328812544 2
U3G GDB2_NA_6_24_0 AJ031_v36a.gd2 782338350 4
U3G GDB_NA_6_24_0 AJ031_v36a.gdb 2147358156 4
U3G LIT_NA_6_24_0_A AJ031Ga_L1.DB_LIT 2146977792 1
U3G LIT_NA_6_24_0_B AJ031Ga_L2.DB_LIT 2146981888 2
U3G LIT_NA_6_24_0_C AJ031Ga_L3.DB_LIT 2146998272 3
U3G LIT_NA_6_24_0_D AJ031Ga_L4.DB_LIT 328812544 2
U4 GDB2_NA_6_24_0 AJ031_v36a.gd2 782338350 4
U4 GDB_NA_6_24_0 AJ031_v36a.gdb 2147358156 4
U4 LIT3_NA_6_24_0_A AJ031Pa_L1.DB3 2146977792 1
U4 LIT3_NA_6_24_0_B AJ031Pa_L2.DB3 2146985984 1
U4 LIT3_NA_6_24_0_C AJ031Pa_L3.DB3 2147002368 2
U4 LIT3_NA_6_24_0_D AJ031Pa_L4.DB3 1151293440 4
U4 LIT_NA_6_24_0_A AJ031Ga_L1.DB_LIT 2146977792 3
U4 LIT_NA_6_24_0_B AJ031Ga_L2.DB_LIT 2146981888 3
U4 LIT_NA_6_24_0_C AJ031Ga_L3.DB_LIT 2146998272 2
U4 LIT_NA_6_24_0_D AJ031Ga_L4.DB_LIT 328812544 4
SH Attention_NA_6_24_0_A APN203NA20343P1595a.5_1.0.ATLAS 2097141456 5
SH Attention_NA_6_24_0_B APN203NA20343P1595a.5_1.1.ATLAS 684799712 6
SH City_NA_6_24_0 3PN203NA20343H1596a.4_2.ATLAS 950208160 6
SH LABEL_NA_6_24_0 LABELdata.DB 2048 6
SH PIT_NA_6_24_0 AJ031a.PIT 11290519 6
SH SDB_NA_6_24_0 SP_1884WP_01.DB 11812864 6
SH SDS_NA_6_24_0 SDS_Data.iso 464660480 6
SH TMC_NA_6_24_0 kN203NAx01t01.db 10115072 6
SH XAC_NA_6_24_0_A kN203NAx01_0.db 2141927424 5
SH XAC_NA_6_24_0_B kN203NAx01_1.db 837376000 6
EOF
}

# which disc brings a pack back, in the owner's terms
R12="the Porsche 2012 restore set"; R15="the Porsche 2015 restore set"; RT="the Porsche terrain discs"
fix() {   # fix REL DISC
  case $1 in
    N311) echo "$R12 (disc $2 of 3)";;
    N314) echo "$R15 (disc $2 of 5)";;
    T)    echo "$RT (disc $2 of 2)";;
    U3|U3G) echo "the 3.xx set again (disc $2 of 6, or its USB stick)";;
    U4)     echo "the 4.xx set again (disc $2 of 6, or its USB stick)";;
    SH)     echo "the ${V6:-$SET}.xx set again (disc $2 of 6, or its USB stick)";;
    SAT)    echo "the satellite disc";;
    TE)     echo "Porsche's own Europe map discs (they carry the terrain packs)";;
    E3)     echo "the Europe 3.xx set again (disc $2 of 6)";;
    E4)     echo "the Europe 4.xx set again (disc $2 of 6)";;
    ESH)    echo "the Europe ${E6:-$SET}.xx set again (disc $2 of 6)";;
  esac
}

# which releases to check
if [ $EU = 1 ]; then CHK=" TE "; else CHK=" T "; fi
[ $H311 = 1 ] && CHK="$CHK N311 "
[ $H314 = 1 ] && CHK="$CHK N314 "
[ $HSAT = 1 ] && CHK="$CHK SAT "
if [ $H324 = 1 ]; then
  if [ "$V6" = 4 ]; then CHK="$CHK U4 SH "
  # the 3.xx set comes in two forms: the two-file one has GDB2 and a larger GDB
  elif [ -d "$N/pkgdb/GDB2_NA_6_24_0" ] || [ "$(size_of "$N/pkgdb/GDB_NA_6_24_0/AJ031_v36a.gdb")" = 2147358156 ]; then CHK="$CHK U3G SH "
  else CHK="$CHK U3 SH "; fi
fi
if [ $HE636 = 1 ]; then
  if [ "$E6" = 4 ]; then CHK="$CHK E4 ESH "; else CHK="$CHK E3 ESH "; fi
fi
BADP=0; BADU=0; BADT=0; BADS=0; RESTORE=0; TERFIX=0
pk() {   # pk REL FOLDER DATAFILE SIZE DISC: one pack
  case "$CHK" in *" $1 "*) ;; *) return;; esac
  d="$N/pkgdb/$2"
  if [ ! -d "$d" ]; then st="MISSING"
  elif [ ! -f "$d/$3" ]; then st="INCOMPLETE ($3 is not there)"
  elif s=$(size_of "$d/$3"); [ "$s" != "$4" ]; then st="INCOMPLETE ($3 has $s bytes, should have $4)"
  elif [ ! -f "$d/$2.conf" ]; then st="INCOMPLETE ($2.conf is not there)"
  else st=OK; fi
  rep "  $2: $st"
  [ "$st" = OK ] && return
  rep "    fix: install $(fix "$1" "$5")"
  case $1 in
    N311|N314) BADP=$((BADP + 1)); RESTORE=1;;
    T) BADT=$((BADT + 1)); TERFIX=1;;
    TE) BADT=$((BADT + 1));;
    SAT) BADS=$((BADS + 1));;
    *) BADU=$((BADU + 1));;
  esac
}
if [ $HDD = 1 ]; then
  if [ $NOMAPS = 1 ]; then
    rep "map packs: no North America map is installed. Only the Porsche terrain packs are checked:"
  else
    rep "map packs (folder, data file and its size):"
  fi
  packs
  # the package files themselves (the unit lists a map by them)
  pkm() { has "$N"/pkgdb/$1_*.pkg && return; rep "  package file $1: MISSING"; rep "    fix: install $2"; eval "$3=\$(($3 + 1))"; [ "$3" = BADP ] && RESTORE=1; }
  for p in 1 2 3 4 5 6; do
    [ $H311 = 1 ] && pkm PCM31_NA_N311_1212_P$p "$R12" BADP
    [ $H314 = 1 ] && pkm PCM31_NA_N314_1511_P$p "$R15" BADP
  done
  if [ $H324 = 1 ]; then
    for p in 1 2 3; do pkm PCM31_NA_N324_${V6:-$SET}X_P$p "the ${V6:-$SET}.xx set again" BADU; done
    for p in 1 2; do pkm PCM31_NA_N324_SH_P$p "the ${V6:-$SET}.xx set again" BADU; done
  fi
  if [ $HE636 = 1 ]; then
    for p in 1 2 3; do pkm PCM31_ECE_N636_${E6:-$SET}X_P$p "the Europe ${E6:-$SET}.xx set again" BADU; done
    for p in 1 2 3; do pkm PCM31_ECE_N636_SH_P$p "the Europe ${E6:-$SET}.xx set again" BADU; done
  fi
  [ $BADT = 0 ] && TER=1
  if [ $EU = 1 ]; then
    [ $TER = 1 ] && rep "Porsche Europe terrain data (Terrain_ECE_4_1_0 A/B): present" || rep "Porsche Europe terrain data (Terrain_ECE_4_1_0 A/B): MISSING, incomplete or another version"
    # every terrain folder and its files: other versions of Porsche's Europe map name or size them differently
    rep "terrain folders on this drive:"
    for d in "$N"/pkgdb/Terrain_*; do
      [ -d "$d" ] || continue
      for f in "$d"/*; do [ -f "$f" ] && rep "  ${d##*/}/${f##*/}: $(size_of "$f") bytes"; done
    done
    rep "pack folders and package files: $(oneline ls "$N/pkgdb")"
    [ -z "$ESWID" ] && rep "active map code (NavDB Europe): not listed"
    case $ESWID in 0[1-4]*) rep "NOTE: the map code is level ${ESWID%??????}; the Europe update is level 05. Whether a PCM activated at a lower level takes it is not tested on a real car yet.";; esac
  else
    [ $TER = 1 ] && rep "Porsche terrain data (Terrain_NA_4_0_2 A/B/C): present" || rep "Porsche terrain data (Terrain_NA_4_0_2 A/B/C): MISSING or incomplete"
  fi
  if [ $HSAT = 0 ]; then rep "satellite view (optional): not installed. The satellite disc adds it."
  elif [ $BADS = 0 ]; then rep "satellite view (optional): installed"
  else rep "satellite view (optional): INCOMPLETE. Install the satellite disc again."; fi
  [ $NREL -gt 1 ] && rep "NOTE: packages of more than one North America map are installed."
  [ $RESTORE = 1 ] && rep "A restore set installs from its disc 1, whichever disc holds the pack."
  [ $TERFIX = 1 ] && rep "The terrain discs install from disc 1, whichever disc holds the pack. They are on the Maps tab of the web app (No map on the PCM)."
fi

# --- map files: the map installer's own check ---
# After it copies a pack, the PCM's map installer (vdev-logvolmgr, started with -Q) checks the
# file against the pack's definition: its size, then the MD5 of three 100 KB pieces (102400
# bytes at 0, at size/2 and at size - 102401; a file of 100 KB or less whole, three times).
# A file that fails stops the install with "Error code 1036, Data error". The same check here,
# against the released files (the sums below, from tools/map-check/make_pack_sums.py), for every
# pack folder on the drive that the table knows, its package installed or not: an install
# that stopped with 1036 never registers its packages. It needs forgebox 1.1 (md5sum -s -n).
Z100=4c6426ac7ef186464ecbb0d81cbfcb1e   # the MD5 of 100 KB of zero bytes
FCHK=0; FOK=0; FDAM=0; FUNR=0; FINC=0; LVMCP=0; FD=""; FDF=""; FST=none; FMSG=""
pc() {   # pc FILE OFFSET LENGTH: the MD5 of LENGTH bytes of FILE from OFFSET, or "unreadable"
  set -- $("$FB" md5sum -s "$2" -n "$3" "$1" < /dev/null 2>/dev/null)
  echo "${1:-unreadable}"
}
others() {   # others FOLDER DATAFILE: any file in a pack folder besides its definition and data
  x=""
  for g in "$N/pkgdb/$1"/*; do
    [ -e "$g" ] || continue
    case ${g##*/} in "$1.conf"|"$2") ;; *) x="$x ${g##*/}";; esac
  done
  [ -n "$x" ] && rep "    also in the folder:$x"
}
fc_end() {   # the folder before had no data file of a released size
  [ "$FST" = open ] || return
  rep "  $FD/$FDF: INCOMPLETE ($FMSG)"
  FINC=$((FINC + 1))
  others "$FD" "$FDF"
}
fc() {   # fc FOLDER DATAFILE SIZE START MIDDLE END: one line of the sums table
  if [ "$1" != "$FD" ]; then
    fc_end
    FD=$1; FDF=$2; FST=none
    [ -d "$N/pkgdb/$1" ] || return
    FST=open; FMSG="not there"
  fi
  [ "$FST" = open ] && [ -f "$N/pkgdb/$1/$2" ] || return
  f="$N/pkgdb/$1/$2"; s=$(size_of "$f")
  if [ "$s" != "$3" ]; then FMSG="$s bytes, not the size of a released file"; return; fi
  FST=done; FCHK=$((FCHK + 1))
  prog "2/3 Checking map file $FCHK"
  if [ "$3" -le 102400 ]; then p1=$(pc "$f" 0 "$3"); p2=$p1; p3=$p1
  else p1=$(pc "$f" 0 102400); p2=$(pc "$f" $(($3 / 2)) 102400); p3=$(pc "$f" $(($3 - 102401)) 102400); fi
  bad=""
  if [ "$3" -le 102400 ]; then [ "$p1" = "$4" ] || bad=" whole:$p1"
  else
    [ "$p1" = "$4" ] || bad="$bad start:$p1"
    [ "$p2" = "$5" ] || bad="$bad middle:$p2"
    [ "$p3" = "$6" ] || bad="$bad end:$p3"
  fi
  case "$p1$p2$p3" in
    *unreadable*) rep "  $1/$2: NOT READABLE (a read failed)"; FUNR=$((FUNR + 1));;
    *) if [ -z "$bad" ]; then rep "  $1/$2: OK"; FOK=$((FOK + 1))
       else
         rep "  $1/$2: DAMAGED (it does not match the released file)"
         for b in $bad; do
           l="${b%%:*} piece"; [ "$l" = "whole piece" ] && l="whole file"
           z=""; [ "${b#*:}" = "$Z100" ] && z=", all zero bytes"
           rep "    $l: MD5 ${b#*:}$z"
         done
         FDAM=$((FDAM + 1))
       fi;;
  esac
  others "$1" "$2"
}
# FOLDER DATAFILE SIZE and the MD5s of its start, middle and end pieces: every pack file of the
# released sets (the 6.24 sets, Porsche's 2012 and 2015 maps and terrain from the restore discs,
# the satellite disc), the lines of one folder together
sums() {
  if [ -n "$MAPCHECK_SUMS" ]; then while read a b c d e g; do fc "$a" "$b" "$c" "$d" "$e" "$g"; done < "$MAPCHECK_SUMS"; return; fi
  while read a b c d e g; do fc "$a" "$b" "$c" "$d" "$e" "$g"; done <<'SUMS'
Attention_NA_4_4_1 PN1109NA00A1141A490.5_1.ATLAS 584926240 a954ecadcf4d372b47ca9e40591acd34 f8d1e052b0c6870af84b9d5e0676fc77 34f7ed5f4460daf8de9b81b37bad3243
Attention_NA_OLD_4_4_1 NA_Q3_2011_R0.lwd 1005568 3b19b845bc0e19e0d604001d2ff30923 30ee5034a2d148a5e6add87ba056ed49 b5ea0ec671830f5e2e04b389261d8b3b
City_NA_4_4_1 PN1109NA00A11403487.4_2.ATLAS 310797232 d92117bb6702110f8f0307bd4ed7ecaa c1c250d1c3b045b5e391920e06ae3581 8814ede28669ee6551d330e64155e534
GDB_NA_4_4_2 AN131_v36c.gdb 1302584635 a966ac68bdb6d6c4f61e73f77635b0c5 278ca9675d14040c098ad58976a8d258 195cf9a7446a0de41acd4cb724863706
LABEL_PCM3_4_0_2 LABELdata.DB 2048 e2a09b032b493fb2f7f96098e4f97083 e2a09b032b493fb2f7f96098e4f97083 e2a09b032b493fb2f7f96098e4f97083
LIT_NA_4_4_1_A AN131_a_L1.DB 1999992832 c7ea6e32901d56add1af5aab9da578f2 4c1c252b4800e2ab0f5427b9d0ce4da9 c2b647cfad6abfc5a4b17f047f9f8b8c
LIT_NA_4_4_1_B AN131_a_L2.DB 1081276416 8a4af4f15afac9de9e96db4fd212be95 645d70bd1b9119150d29b11a564c1496 6cd52f1c28849661f486d44d7a67077e
SDB_PCM3_4_0_2 SP_1884WP_01.DB 11812864 cc8e7b96cbd360bde34c2eb5539d4c3e 15f6594a1fdf8387624f4a2c6eb7b554 9a02bb9a541b126823286c70cf19d587
SDS_NA_4_4_1 SDS_Data.iso 116883456 85482be6002f916083bf31519e0517bf 73ae0e7e029d3ae013f0e87679e87871 4c6426ac7ef186464ecbb0d81cbfcb1e
TMC_NA_4_4_1 kN113NAx01t01t01.DB 5955584 623470ae2f558c3f4ce5cc69b1ada935 be6ffe0fcf6da5c8160146e1d7371332 8dac714ad3be9c0977b1ce465e4bcf6d
XAC_NA_4_4_1 kN113NAx01t01.db 1992142848 bfa6a2ccb61af6829da9de59a4ea4f6a 0f0255683542c5ecd748cd004747b903 d6864df5aef9388ae232b83b1911e85f
Attention_NA_4_7_1 APN143NA1510P30961b.5_1.ATLAS 641166112 2cb9ca911b2bf7ebac14ebb67ae4615e a3922a2dec8b7410b3c20adeca7e0e9a 6eba7c691b340849948c57d60e8cee6e
Attention_NA_OLD_4_7_1 NA_Q314_PCM31_DBX00738.lwd 1112064 6e38839719a1257a55d718adf8714c4c 4a42336dbb68d49f8958f2f5229be177 2413a7a82bd5534284891cd36dc9da18
City_NA_4_7_0 3PN143NA1443P30960a.4_2.ATLAS 1145013264 98399c2da71e526110c1bfc94946e710 40dc19546d4ae2500c1a7721caadfb7c b28577d3899251a12edec89f7a734bf1
GDB_NA_4_7_1 AN432_v36b.gdb 1834008906 abae4fc2acaefd19e48634776e5da074 d0ddf9f447b5296a90b26919ea6e90eb d5eeb0816428db1c975e967cc7e6e753
LABEL_NA_4_5_1 LABELdata.DB 2048 e2a09b032b493fb2f7f96098e4f97083 e2a09b032b493fb2f7f96098e4f97083 e2a09b032b493fb2f7f96098e4f97083
LIT3_NA_4_7_2_A AN432a_L1.DB3 1999978496 8e807b6eb41e2fe9d9ccd09d6f2e9e7f 8485f36795eb72398da81ed2a063b510 446e2b1ec7c6800566db778b866f7c7b
LIT3_NA_4_7_2_B AN432a_L2.DB3 1999992832 353482d8820b6313ea32b08023f92c27 1cb9e8af45d7275b62196d17828cbe4f 4fde980d63e2b875a02f563e67a25bcd
LIT3_NA_4_7_2_C AN432a_L3.DB3 456749056 6fa8af4034b9c611b5e45ca5640ff378 a0aa48a839b38f189d7bb2dfe8ca3277 d962df7a21474ab05f65fc979257ad09
LIT_NA_4_7_2_A AN432z_L1.DB_LIT 1999992832 b6ee987a7d82fa22269fef301b883c8f ec21457a838015383b1ff8a88026926f c17ddc3a31ea0ed4eaeb86ecf25ff494
LIT_NA_4_7_2_B AN432z_L2.DB_LIT 1422721024 1927b449032f6abe3eeba96bc13425b9 d73823ceabbb358800458feec15be563 2398f29db72ebb8dc1472ae142432046
SDB_NA_4_5_1 SP_1884WP_01.DB 11812864 cc8e7b96cbd360bde34c2eb5539d4c3e 15f6594a1fdf8387624f4a2c6eb7b554 9a02bb9a541b126823286c70cf19d587
SDS_NA_4_7_1 SDS_Data.iso 128497664 67125a86450142bb047f3ef56fc1ee7e c5bd1aa9dd2484ad2bab2b7e5a143655 4c6426ac7ef186464ecbb0d81cbfcb1e
TMC_NA_4_7_1 kN143NAx12t01.db 6275072 6eb3400e76368e72166548eb46fc9727 b518783fc3d1199f043f917ecd796c3f d0b70ac3cf3b31f3d251320c29d79f67
XAC_NA_4_7_1_A kN143NAx12_0.db 2141562880 b9af48e6b778f0fcba7c9f50856fd6f9 6bcd3dae9eceb21dc7580535e9bfa26e aa7d6bf8ccc3cee02267fd284c090456
XAC_NA_4_7_1_B kN143NAx12_1.db 195035136 3a427f1d073109fb188f3bb3459fb3d8 6cea83ce3388d1e4c44de8c92937e663 f1199681686dccb64e39dd3d6fab460c
Terrain_NA_4_0_2A 86_DTM_3G_NT_NAR.4_4.0.ATLAS 2097143696 90bdaf5faea74c479394c14b6395da35 b359a16092c6460d63ceba7cf4257630 3f5ebfdc734326cf4c496a6d3381a3f0
Terrain_NA_4_0_2B 86_DTM_3G_NT_NAR.4_4.1.ATLAS 2097149808 43526661310554f52a42801df4260acc 92d89f7167a1a7cf32c2e9d3862c23f2 7dbc8f0c16fc02d94ab707b34558b476
Terrain_NA_4_0_2C 86_DTM_3G_NT_NAR.4_4.2.ATLAS 1202786576 c9a17d3029c6cf5cac3a82936e8c7e50 ccb12c3504362854aa69078a935ae4e9 39a7953dfa9db1427e77c7aa7403c43f
Satellite_World_1_0_4A PN0809WO00B0926I263.4_4.0.ATLAS 2097122496 57bb1fb756dc7b3535464aeb2238ec09 11d27775f6cfac8d9e4a57d8180c3f47 2fcae456d36b66eee89715a85e0cf4d2
Satellite_World_1_0_4B PN0809WO00B0926I263.4_4.1.ATLAS 1240262752 1dc3ddddcc4609e1f4ac30bbf8aceb4f 8775e018fdd602168a4b11b2dea79687 a16d0e7d0ae707965d908123e5757cf6
GDB_NA_6_24_0 AJ031_v36a.gdb 2133257978 9036e46b82214e5f473268605a0b2e7e c5d73801826c45bcedc60e8effce179c b87059ddc6d2516bdbafd51c20a0adbc
GDB_NA_6_24_0 AJ031_v36a.gdb 2147358156 4e16d4d25b96ce14dc6511539dda7b77 e84fc2afa7c71b8cfba30974b19253c0 da76fd37926337ce749bc71c2493f97f
LIT_NA_6_24_0_A AJ031Ga_L1.DB_LIT 2146977792 6fd9f6a7b595755e00aff24a249d0d0d add3b7bae5d1a3c1373935604a6cc63f d00d6fa2fe2e4224f63e6d6c432a20e5
LIT_NA_6_24_0_B AJ031Ga_L2.DB_LIT 2146981888 a920918dc8070d7e1d969c2122ceec26 dab99b973c5448908fefd0120e22099b 358a6409bb36b482d588ee1241483a95
LIT_NA_6_24_0_C AJ031Ga_L3.DB_LIT 2146998272 399802fba05af2430497b66683e44046 9415f94cb92208fbea295c288158cc25 71664aca53c69947fd16c998c87f4a40
LIT_NA_6_24_0_D AJ031Ga_L4.DB_LIT 328812544 ba8698b5b90ee020dc83e4c9ff5b9c9a 455f42773471b9d3ac5234a459134bfe cba80e955a90fad569b3d156cb7d10f6
GDB2_NA_6_24_0 AJ031_v36a.gd2 782338350 460d58588cc2dc85b61a751e6d2d8497 c227a489b7446ef13187db172b96a621 bcc0f24a4009cbe23c94a407e7778cf0
LIT3_NA_6_24_0_A AJ031Pa_L1.DB3 2146977792 eec6f8d674aea81f7080cb6aaeaa3e82 f654a6c28c5b4a8262bf6b56125a0c1f 93ed7dfb8118cd9997b2d82e578c84e3
LIT3_NA_6_24_0_B AJ031Pa_L2.DB3 2146985984 b177e56370003a981c9a332fcec0f7d0 6fd0deddff7d36ba5a5eeff645260c89 68f7dc0532881d02f3505b1e673442f9
LIT3_NA_6_24_0_C AJ031Pa_L3.DB3 2147002368 b0775920becab10d48ccd77aa166f05f a9c15c7fa02ca1e22a99425d177bc5d3 5da13169025bb417a32b53cad64a590b
LIT3_NA_6_24_0_D AJ031Pa_L4.DB3 1151293440 6c0fba7d3ccda34853290db609b23cc8 5097826bc11b800239606afc89adf2b6 952aac3d3c31de56ecb3c0c12f1cb5af
Attention_NA_6_24_0_A APN203NA20343P1595a.5_1.0.ATLAS 2097141456 f3894e4126929c1cedc66a8167ae0452 bce01fe6810e471cdfaeb678e7193322 e33865c402b685b29c6690f00088625d
Attention_NA_6_24_0_B APN203NA20343P1595a.5_1.1.ATLAS 684799712 8f98198208f6ec80018c2aee52c3ec43 04bfdf9a447c03ff374d416104deb991 4588f56f46dc5136fc24e75f1dfd6246
City_NA_6_24_0 3PN203NA20343H1596a.4_2.ATLAS 950208160 2b0b12fa3110dd9f1135fc3230455b59 fde0145334139c9e45567ccbcd58e4a4 6d0f8efeb23b14d331866af0dc172d8c
LABEL_NA_6_24_0 LABELdata.DB 2048 e2a09b032b493fb2f7f96098e4f97083 e2a09b032b493fb2f7f96098e4f97083 e2a09b032b493fb2f7f96098e4f97083
PIT_NA_6_24_0 AJ031a.PIT 11290519 4f6b508ab569fac37ad6fd21f67325cc 4fcb070da1650d1a6985effbe705fe08 678519b542474a16dfaa9927917bc039
SDB_NA_6_24_0 SP_1884WP_01.DB 11812864 cc8e7b96cbd360bde34c2eb5539d4c3e 15f6594a1fdf8387624f4a2c6eb7b554 9a02bb9a541b126823286c70cf19d587
SDS_NA_6_24_0 SDS_Data.iso 464660480 6d506a0411000bd0dc586f1cc9411023 ed82c4d66063e03f1b435b9cbaea355e 4c6426ac7ef186464ecbb0d81cbfcb1e
TMC_NA_6_24_0 kN203NAx01t01.db 10115072 6b0a002406e4bb42ec4f55d6bba9c4bc 5b7bf65cce2f932ce413b7390381cac7 61252a00b269919211d9f5d606efe29d
XAC_NA_6_24_0_A kN203NAx01_0.db 2141927424 83a4f4a969cfcbc06f6210ec1f5fb1a3 51678de21720af244c54b4ba570fc262 d7ddbc104807591cb1379ae1a3325a60
XAC_NA_6_24_0_B kN203NAx01_1.db 837376000 6f71af6b3545d8b402c4a6ad9bd51c56 87c5e54b9252d6aa3ea9c3001407ffc0 eea7b3e6ddbdcf0067660c23da324c45
SUMS
}
if [ $HDD = 1 ]; then
  prog "2/3 Checking the map files"
  # forgebox 1.1 and newer hash a part of a file; 1.0 and the no-op (no forgebox) don't
  FBOK=0
  case $("$FB" md5sum -s 0 -n 0 /dev/null < /dev/null 2>/dev/null) in d41d8cd98f00b204e9800998ecf8427e*) FBOK=1;; esac
  if [ $FBOK = 0 ]; then
    rep "map files: not checked (the stick's forgebox cannot hash a part of a file: build the stick again)"
  else
    T0=$("$FB" date +%s 2>/dev/null)
    rep "map files (the map installer's own check: three 100 KB pieces of each file, against the released file):"
    sums
    fc_end
    T1=$("$FB" date +%s 2>/dev/null); DT=""
    case "$T0:$T1" in [0-9]*:[0-9]*) DT=$((T1 - T0));; esac
    [ $((FCHK + FINC)) = 0 ] && rep "  (no pack folder of a released map on the drive)"
    rep "map files: $FCHK checked, $FOK OK, $FDAM damaged, $FUNR not readable; $FINC incomplete${DT:+ (in $DT s)}"
  fi
  # the map installer's checkpoint files: a copy it did not finish (it picks it up on the next run)
  LVMCN=""
  for g in "$P"/lvm/checkpoints/* "$P"/lvm.checkpoints/*; do
    [ -f "$g" ] || continue
    LVMCP=$((LVMCP + 1)); LVMCN="$LVMCN ${g##*/}"
  done
  if [ $LVMCP = 0 ]; then rep "map installer checkpoints: none"
  else rep "map installer checkpoints: $LVMCP, of a copy it did not finish:$LVMCN"; fi
fi
rep "map activation: not read. If navigation works today it is active; the web app's Read Stick tab shows its level from a diagnostic or System Info stick."

# --- the 3.43 zoom add-on (gd2map) ---
# Without it, 3.43 reads only the first 2 GB of the two-file 3.xx set's GDB, so the map is blank
# when zoomed out. GZ: none / off (switched off) / nohook (no start-up line) / on.
# GR, from this boot's log: working (size fix done) / failed / waiting (serving, the map has not
# opened the GDB yet) / stopped (did not start or serve) / nolog.
GD=$P/gd2map; GZ=none; GR=""
if [ -f "$GD/gd2map" ]; then
  if [ -f "$GD/off" ]; then GZ=off
  elif grep -q '# gd2map$' "$P/hdd_ready.sh" 2>/dev/null; then GZ=on
  else GZ=nohook; fi
fi
if [ $GZ != none ]; then
  GL=$(sed -n 's/.*\(size fix: .*\)/\1/p' "$GLOG" 2>/dev/null | sed -n '$p')
  case $GL in
    *"size fix: GDB resource"*|*"size fix: already done"*) GR=working;;
    ?*) GR=failed;;
    *) if grep -q ']: serving '  "$GLOG" 2>/dev/null; then GR=waiting
       elif [ -f "$GLOG" ]; then GR=stopped; GL=$(sed -n '$p' "$GLOG")
       else GR=nolog; fi;;
  esac
fi
case $GZ in
  none)   rep "3.43 zoom add-on (gd2map): not installed";;
  off)    rep "3.43 zoom add-on (gd2map): installed, but switched off ($GD/off is there)";;
  nohook) rep "3.43 zoom add-on (gd2map): installed, but its start-up line in $P/hdd_ready.sh is missing, so it does not start";;
  on)     rep "3.43 zoom add-on (gd2map): installed and switched on";;
esac
case $GR in
  working) rep "  this boot: working (${GL#size fix: })";;
  failed)  rep "  this boot: NOT working (${GL#size fix: })";;
  waiting) rep "  this boot: running; the map has not opened its data yet (open the map, then run the check again)";;
  stopped) rep "  this boot: not running ($GL)";;
  nolog)   rep "  this boot: no log, so it did not start";;
esac
[ $GZ != none ] && [ "$SET" = 4 ] && rep "WARNING: the zoom add-on is built for software 3.43 and 2.47 only and must not be on this PCM. Remove it with its uninstall step (see the Maps tab)."
# the two-file 3.xx set on 3.43 needs it
TWOF=0; case "$CHK" in *" U3G "*) TWOF=1;; esac

# the Porsche restore set for this software
case $SET in 3) RS="$R12";; 4) RS="$R15";; *) RS="the Porsche restore set for this software";; esac

# --- verdict (first match wins). S = the line for the status screen, at most 36 characters.
#     H, F1, F2 = the result for the status screen v3 (forge_result): headline <= 23, lines <= 40 ---
RES=notready; H="NOT READY"; F2="Details: map_check_report.txt"
ENEED=$NEEDE4; [ "$SET" = 3 ] && ENEED=$NEEDE3
if [ $FAM = 0 ]; then
  W="NOT READY: unknown software."
  S="NOT READY: unknown software"; F1="The software could not be read."
elif [ $FAM = 1 ] || { { [ $FAM = 2 ] || [ $FAM = 5 ]; } && [ $EU = 1 ]; }; then
  H="NOT TESTED"
  if [ -n "$SET" ]; then
    T=3.43; [ $SET = 4 ] && T=4.76
    W="NOT TESTED: software $SW. The map sets are tested on 3.43 and 4.76 (2.47 on one real unit, 4.73 in the emulator). The nearest is the $SET.xx set, but it is not tested on this software: the tested way is to update the PCM to $T with Porsche's update disc first. Please send map_check_report.txt to the project; it helps to test more versions."
    F2="Tested way: update to $T first."
  else
    W="NOT TESTED: software $SW. The map sets are tested on 3.43 and 4.76 (2.47 on one real unit, 4.73 in the emulator), and neither is known to work on this software."
    # 1.xx: Porsche's update disc takes 0919/0920 units to 2.47; the 2008 units (0828/0829) stop at 1.35
    case $REL/$HW in
      V1*/*0919|V1*/*0920) W="$W Porsche's update disc takes this unit (${HW}) to software 2.47, where the 3.xx set and the zoom add-on run (tested on one real unit)."
                           F2="Porsche's disc takes it to 2.47.";;
      V1*/*0828|V1*/*0829) W="$W This unit (${HW}) is a 2008 unit: Porsche's update discs stop at 1.35 for it.";;
    esac
    W="$W Please send map_check_report.txt to the project; it helps to test more versions."
  fi
  S="NOT TESTED: send the report"; F1="No map set is tested on this software."
elif [ $HDD = 0 ]; then
  W="NOT READY: no navigation drive. Units without a hard drive cannot take a map update."
  S="NOT READY: no navigation drive"; F1="This PCM has no navigation drive."
elif [ $FDAM -gt 0 ]; then
  FW="files"; AR="do"; [ $FDAM = 1 ] && FW="file" && AR="does"
  W="DAMAGED MAP FILES: $FDAM map $FW on the drive $AR not match the released files (the report names them). The PCM's map installer stops an install with Error code 1036 (Data error) when a file it has just copied fails this check, and running the same install again may not copy the file again. Please send map_check_report.txt to the project before installing again."
  [ $LVMCP -gt 0 ] && W="$W The map installer also keeps $LVMCP checkpoint file(s) of a copy it did not finish, so a damaged file may be one it has not finished copying."
  S="DAMAGED MAP FILES: see the report"; H="DAMAGED MAP FILES"; F1="$FDAM map $FW damaged (error 1036)."; F2="Send the report to the project."
elif [ $NOMAPS = 1 ]; then
  W="NOT READY: no map is installed. Install $RT first, then the $SET.xx set. ($RS puts Porsche's own map back instead.)"
  S="NOT READY: no map installed"; F1="No map is installed."; F2="Install the terrain discs first."
  [ "$REG" != USA ] && W="$W In Europe: install Porsche's own Europe map first; the Europe update builds on its terrain packs."
elif [ $EU = 1 ] && [ $TER = 0 ]; then
  W="NOT READY: Porsche's Europe terrain packs (Terrain_ECE_4_1_0 A and B) are missing, incomplete or another version. The Europe update needs them. The report lists the terrain folders this drive has."
  S="NOT READY: Europe terrain differs"; F1="The Europe terrain packs differ."
elif [ $EU = 1 ] && [ "$PMB" -gt 0 ] && [ "$PMB" -lt $ENEED ]; then
  W="NOT READY: the nav partition has $PMB MB, the Europe $SET.xx set needs about $ENEED MB."
  S="NOT READY: nav drive too small"; F1="The nav partition is too small."
elif [ $EU = 1 ] && [ "$E6" = "$SET" ] && [ $BADU -gt 0 ]; then
  PW="packs"; AR="are"; [ $BADU = 1 ] && PW="pack" && AR="is"
  W="MAP PACKS MISSING: the Europe 6.36 update ($SET.xx set) is installed, but $BADU of its packs $AR missing or incomplete. Install the Europe $SET.xx set again."
  S="MAP PACKS MISSING: see the report"; H="MAP PACKS MISSING"; F1="$BADU map $PW missing or incomplete."; F2="Install the Europe $SET.xx set again."
elif [ $EU = 1 ] && [ "$E6" = "$SET" ]; then
  W="UP TO DATE: the Europe 6.36 update ($SET.xx set) is installed."
  S="UP TO DATE: Europe 6.36 map"; RES=ok; H="UP TO DATE"; F1="The Europe 6.36 map ($SET.xx set)."
elif [ $EU = 1 ] && [ "$E6" = 3 ]; then
  W="WRONG SET: the Europe 3.xx set is installed, but this PCM runs software $SW. Install the Europe 4.xx set over it."
  S="WRONG SET: install the 4.xx set"; H="WRONG SET"; F1="The 3.xx set is on a $SET.xx PCM."; F2="Install the Europe 4.xx set over it."
elif [ $EU = 1 ] && [ "$E6" = 4 ]; then
  W="WRONG SET: the Europe 4.xx set is installed on software $SW. This combination is not tested: ask on the project's GitHub before changing anything."
  S="WRONG SET: see the report"; H="WRONG SET"; F1="The 4.xx set is on a $SET.xx PCM."; F2="Ask before changing it."
elif [ $EU = 1 ]; then
  W="READY: the Europe $SET.xx set fits this PCM (software $SW). The Europe update is still in testing and not released yet."
  S="READY: Europe $SET.xx set"; RES=ok; H="READY: Europe $SET.xx set"; F1="Software $SW."; F2="Map: ${MAP#Porsche }"
elif [ "$REG" != USA ]; then
  W="NOT READY: the map region is not North America, and no Porsche Europe map is installed. The updates are for North America and Europe."
  S="NOT READY: not a North America map"; F1="The map region is not North America."
elif [ $NREL -gt 1 ]; then
  W="NOT READY: packages of two North America maps are installed. Install $RS, then the $SET.xx set."
  S="NOT READY: two maps mixed"; F1="Packages of two maps are installed."; F2="Install the restore set first."
elif [ $TER = 0 ] && [ -n "$V6" ]; then
  W="NOT READY: Porsche's terrain data is missing or incomplete, and the 6.24 update cannot work without it. Install $RT; after the restart the $V6.xx set activates (tested on 3.43). If it does not, install the $V6.xx set again."
  S="NOT READY: terrain data missing"; F1="Porsche's terrain data is missing."; F2="Install the terrain discs."
elif [ $TER = 0 ]; then
  W="NOT READY: Porsche's terrain data is missing or incomplete. Install $RT first, then the $SET.xx set."
  S="NOT READY: Porsche map data missing"; F1="Porsche's terrain data is missing."; F2="Install the terrain discs first."
elif NEED=$NEED4; [ "$SET" = 3 ] && NEED=$NEED3; [ "$PMB" -gt 0 ] && [ "$PMB" -lt $NEED ]; then
  W="NOT READY: the nav partition has $PMB MB, the $SET.xx set needs about $NEED MB."
  S="NOT READY: nav drive too small"; F1="The nav partition is too small."
elif [ "$V6" = "$SET" ] && [ $BADU -gt 0 ]; then
  PW="packs"; AR="are"; [ $BADU = 1 ] && PW="pack" && AR="is"
  W="MAP PACKS MISSING: the 6.24 update ($SET.xx set) is installed, but $BADU of its packs $AR missing or incomplete. Install the $SET.xx set again."
  S="MAP PACKS MISSING: see the report"; H="MAP PACKS MISSING"; F1="$BADU map $PW missing or incomplete."; F2="Install the $SET.xx set again."
elif [ "$V6" = "$SET" ] && { [ $FAM = 3 ] || [ $FAM = 2 ]; } && [ $TWOF = 1 ] && [ $GZ$GR != onworking ] && [ $GZ$GR != onwaiting ]; then
  case $GZ$GR in
    none)  WZ="is not installed"; F1="The zoom add-on is not installed.";;
    off*)  WZ="is switched off";  F1="The zoom add-on is switched off.";;
    *)     WZ="is installed but not working this boot (the report says why)"; F1="The zoom add-on is not working.";;
  esac
  ZN="3.43 zoom add-on"; [ $FAM = 2 ] && ZN="zoom add-on (experimental on 2.47)"
  W="ZOOM ADD-ON NEEDED: the 6.24 update (3.xx set) is installed, but the $ZN $WZ, so the map is blank when zoomed out. See the Maps tab."
  S="ZOOM ADD-ON NEEDED: see the report"; H="ZOOM ADD-ON NEEDED"; F2="The map is blank zoomed out."
elif [ "$V6" = "$SET" ]; then
  W="UP TO DATE: the 6.24 update ($SET.xx set) is installed."
  S="UP TO DATE: 6.24 map is installed"; RES=ok; H="UP TO DATE"; F1="The 6.24 map ($SET.xx set) is installed."
elif [ "$V6" = 3 ]; then
  W="WRONG SET: the 3.xx set is installed, but this PCM runs software $SW. Install the 4.xx set over it."
  S="WRONG SET: install the 4.xx set"; H="WRONG SET"; F1="The 3.xx set is on a $SET.xx PCM."; F2="Install the 4.xx set over it."
elif [ "$V6" = 4 ]; then
  W="WRONG SET: the 4.xx set is installed on software $SW. On 3.43 it works, but the map is blank when zoomed out. See 'I installed the wrong set' on the Maps tab before changing anything."
  S="WRONG SET: see the Maps tab"; H="WRONG SET"; F1="The 4.xx set is on a $SET.xx PCM."; F2="See the Maps tab before changing it."
elif [ $BADP -gt 0 ]; then
  PW="packs"; AR="are"; [ $BADP = 1 ] && PW="pack" && AR="is"
  W="NOT READY: $BADP $PW of the Porsche map $AR missing or incomplete. Install $RS first, then the $SET.xx set."
  S="NOT READY: map packs missing"; F1="$BADP Porsche map $PW $AR missing."; F2="Install the restore set first."
elif [ $FAM = 2 ]; then
  W="READY: use the 3.xx set (this PCM runs software 2.47), then the zoom add-on (Maps tab, step 5), or the map is blank when zoomed out. Both run on one real 2.47 unit; installing the set on 2.47 has run in the emulator only. Please send map_check_report.txt to the project."
  S="READY: 3.xx set (2.47)"; RES=ok; H="READY: 3.xx set (2.47)"; F1="Software 2.47: one real unit tested."; F2="Map: ${MAP#Porsche }"
elif [ $FAM = 5 ]; then
  W="READY (emulator only): use the 4.xx set (this PCM runs software 4.73). In the emulator it installs from the discs and from the USB stick, and the map, address entry, POI search and routes work, but it is not tested in a car yet. Updating to 4.76 first with Porsche's update disc is the tested way. Please send map_check_report.txt to the project."
  S="READY: 4.xx set (4.73, untested)"; RES=ok; H="READY: 4.xx set (4.73)"; F1="Software 4.73: emulator-tested only."; F2="Map: ${MAP#Porsche }"
else
  W="READY: use the $SET.xx set (this PCM runs software $SW)."
  S="READY: use the $SET.xx map set"; RES=ok; H="READY: use $SET.xx set"; F1="Software $SW."; F2="Map: ${MAP#Porsche }"
fi
rep "VERDICT: $W"
rep "map check: done"

# the result for the status screen v3 (the current status screen ignores this file)
{ echo "$RES"; echo "$H"; echo "$F1"; echo "$F2"; [ "$F2" = "Details: map_check_report.txt" ] || echo "Details: map_check_report.txt"; } > "$TMPD/forge_result" 2>/dev/null

# the verdict stays on the status screen for a while; the report on the stick has the details
prog "3/3 $S"
echo "$S"
[ "$HOLD" -gt 0 ] 2>/dev/null && sleep "$HOLD"
exit 0
