#!/bin/ksh
# ============================================================
# PCM-Forge  zoom-addon  --  full map zoom for the 2021/2022
# North America map (3.xx set) on PCM 3.1 software 3.43
# (and 2.47, experimental)
# ------------------------------------------------------------
# Software 3.43 (and 2.47) cannot read the second file of the new map
# (AJ031_v36a.gd2), so without help the map is blank when
# zoomed out. gd2map is a small server that starts at every
# boot (from /HBpersistence/hdd_ready.sh) and serves the map
# file with its second part; see the Maps tab.
#
#   zoom_addon.sh USBROOT MODE
#   MODE: install   copy gd2map to /HBpersistence/gd2map and add the
#                   start-up line (also refreshes an older install)
#         disable   switch it off (stock map), files stay
#         enable    switch it back on
#         remove    take the files and the start-up line out again
# Every change works from the next PCM restart. Writes only
# /HBpersistence (never the firmware); 3.43 and 2.47 only.
# Part of PCM-Forge: github.com/dspl1236/PCM-Forge
# ============================================================
U="${1:-/fs/usb0}"
MODE="${2:-install}"
export PATH="/proc/boot:/bin:/usr/bin:/sbin:/usr/sbin:/mnt/ifs_app/bin:/mnt/ifs_app/usr/bin:/mnt/ifs_app/usr/sbin:$PATH"
P="${ZOOM_P:-/HBpersistence}"          # the overrides are for off-car testing only
N="${ZOOM_NAV:-/mnt/nav}"
EXE="${ZOOM_EXE:-/HBproject/PCM3Reload}"
UH="${ZOOM_UH:-/UpdateHistory}"
LOGF="${ZOOM_LOG:-/dev/shmem/gd2map.log}"
TMPD=${ZOOM_TMP:-/tmp}; [ -z "$ZOOM_TMP" ] && [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs
FB=:; [ -x "$FORGEBOX" ] && FB="$FORGEBOX"     # forgebox in RAM (run.sh puts it there), or a no-op
D=$P/gd2map
H=$P/hdd_ready.sh
R=$U/zoom_addon_report.txt
SIZE343=22876160                       # PCM3Reload of software 3.43
SIZE247=22863872                       # ... and of 2.47 (works on one real unit; this stick not yet run on 2.47)
GDB=$N/pkgdb/GDB_NA_6_24_0/AJ031_v36a.gdb
GD2=$N/pkgdb/GDB2_NA_6_24_0/AJ031_v36a.gd2
LINE='[ -f /HBpersistence/gd2map/run.sh ] && /proc/boot/ksh /HBpersistence/gd2map/run.sh # gd2map'
# the build of bin/gd2map this script ships with (tests/test_zoom_addon.py checks it against
# the binary): an install copies the binary only when this differs from the installed one
VER="fix2_247 sha256:57ff6d4965a4"

prog() { echo "$1" > "$TMPD/forge_progress" 2>/dev/null; }
rep()  { echo "$*" >> "$R"; }
size_of() { set -- $(ls -lL "$1" 2>/dev/null); echo "${5:-0}"; }   # -L: /HBproject/PCM3Reload is a link
running() { pidin -f an 2>/dev/null | grep -q "gd2map/gd2map"; }
# finish WORD HEADLINE LINE1 LINE2: the result for the status screen and the report, then exit
finish() {
  rep "RESULT: $1: $2. $3 $4"
  rep "files now:"; ls -l $D $H >> "$R" 2>&1
  rep "hdd_ready.sh:"; cat $H >> "$R" 2>/dev/null
  { echo "$1"; echo "$2"; echo "$3"; [ -n "$4" ] && echo "$4"; echo "Details: zoom_addon_report.txt"; } > "$TMPD/forge_result" 2>/dev/null
  echo "zoom-addon: $2" >> "$U/pcm_ran.txt" 2>/dev/null
  "$FB" sync
  exit 0
}
RESTART=""   # the RESTART NEEDED page shows the steps itself (pull the stick, INFO + CAR)

echo "PCM-Forge zoom add-on (gd2map $VER), mode '$MODE'" > "$R"
prog "1/3 Checking the PCM"

# software: 3.43, or 2.47 (experimental); the binary checks PCM3Reload's code itself as well.
# 1. The size of PCM3Reload, when the file can be listed. On real units (3.43 bench and a
#    4.76 car) it cannot: /HBproject/PCM3Reload links to a file that is gone once it runs.
# 2. Then the update history: SystemReleaseID V3.43 / V2.47 (the Map Update Check reads it the same way).
sz=$(size_of $EXE)
[ "$sz" = "$SIZE343" ] || [ -n "$ZOOM_EXE" ] || { s2=$(size_of /mnt/ifs_app/HBproject/PCM3Reload); [ "$s2" = 0 ] || sz=$s2; }
REL=$(sed -n "s/.*VersionName=SystemReleaseID *: *Version=\([^ :]*\).*/\1/p" "$UH/release.cfg" 2>/dev/null)
SW=other
case $sz in
  $SIZE343) SW=3.43;;
  $SIZE247) SW=2.47;;
  24*)      SW=4;;
  0) case $REL in V3.43) SW=3.43;; V2.47) SW=2.47;; V4*) SW=4;; esac;;
esac
rep "software: $SW (PCM3Reload: $sz bytes, 3.43 is $SIZE343, 2.47 is $SIZE247; update history: ${REL:-not found})"
[ "$SW" = 2.47 ] && rep "NOTE: software 2.47: the add-on works on one real 2.47 unit (installed while it ran 3.43); this stick has not run on a 2.47 yet."
INST=0; [ -f $D/gd2map ] && INST=1
rep "installed now: $INST; running now: $(running && echo yes || echo no)"
[ -f "$LOGF" ] && { rep "this boot's gd2map log:"; cat "$LOGF" >> "$R" 2>/dev/null; }

if [ "$SW" != 3.43 ] && [ "$SW" != 2.47 ] && [ "$MODE" != remove ]; then
  case $SW in
    4) finish notready "NOT NEEDED ON 4.xx" "Software 4.xx draws the full map by itself." "Nothing was changed.";;
    *)   finish notready "NOT SOFTWARE 3.43" "The zoom add-on is for software 3.43 (and 2.47) only." "Nothing was changed.";;
  esac
fi

# hook_on: the start-up line in hdd_ready.sh (a file of the PCM's own start-up)
hook_on() {
  if [ ! -f $H ]; then
    { echo '#!/bin/ksh'; echo '# Run by the starter at "HDD ready" (pcm3_starter.cfg). Created by the gd2map install.'; echo "$LINE"; } > $H \
      && chmod 755 $H && echo created > $D/hook.created && rep "created $H"
  elif grep -q '# gd2map$' $H; then
    rep "$H already has the start-up line"
  else
    cp $H $D/hdd_ready.sh.orig && echo "$LINE" >> $H && rep "added the start-up line to $H (old file: $D/hdd_ready.sh.orig)"
  fi
}
# hook_off: the start-up line out again (as gd2map_uninstall.sh)
hook_off() {
  if [ -f $D/hook.created ]; then
    rm -f $H && rep "removed $H (the add-on had created it)"
  elif [ -f $D/hdd_ready.sh.orig ]; then
    cp $D/hdd_ready.sh.orig $H && rep "restored $H from $D/hdd_ready.sh.orig"
  elif [ -f $H ] && grep -q '# gd2map$' $H; then
    sed '/# gd2map$/d' $H > $TMPD/hdd_ready.zoom && cp $TMPD/hdd_ready.zoom $H && rm -f $TMPD/hdd_ready.zoom
    rep "removed the start-up line from $H"
  fi
}
# remove_all: hook and files out; a running binary cannot always be deleted, then its folder is
# set aside as gd2map.removed (a later Remove or install deletes it)
remove_all() {
  hook_off
  rm -rf $D 2>/dev/null
  if [ -d $D ]; then
    rm -rf $P/gd2map.removed 2>/dev/null
    mv $D $P/gd2map.removed && rep "the running copy was moved to $P/gd2map.removed"
  fi
  "$FB" sync
  [ ! -d $D ] && ! grep -q '# gd2map$' $H 2>/dev/null
}

case "$MODE" in
install)
  BIN=""; for c in "$U/bin/gd2map" "$U/scripts/ZoomAddon/gd2map"; do [ -f "$c" ] && { BIN="$c"; break; }; done
  RUN=""; for c in "$U/scripts/gd2map_run.sh" "$U/scripts/ZoomAddon/gd2map_run.sh"; do [ -f "$c" ] && { RUN="$c"; break; }; done
  UNI=""; for c in "$U/scripts/gd2map_uninstall.sh" "$U/scripts/ZoomAddon/gd2map_uninstall.sh"; do [ -f "$c" ] && { UNI="$c"; break; }; done
  [ -n "$BIN" ] && [ -n "$RUN" ] && [ -n "$UNI" ] || finish fail "FAILED" "The stick is incomplete (bin/gd2map or a script)." "Nothing was changed."
  if [ ! -f $GDB ] || [ ! -f $GD2 ]; then
    rep "not found: $GDB and/or $GD2"
    finish notready "3.xx MAP SET NEEDED" "The two-file 3.xx map set is not installed." "Install the map discs first. Nothing changed."
  fi
  rep "map files: $(size_of $GDB) + $(size_of $GD2) bytes"
  # room: a first install wants 400 KB free (the binary is about 70 KB, plus a set-aside copy)
  set -- $(df -k $P 2>/dev/null | sed -n '$p')
  FREE="$4"; case "$FREE" in ''|*[!0-9]*) FREE="";; esac
  rep "/HBpersistence free: ${FREE:-unknown} KB"
  [ -n "$FREE" ] && [ "$FREE" -lt 400 ] && [ $INST = 0 ] && finish fail "FAILED" "Only $FREE KB free in /HBpersistence (needs 400)." "Nothing was changed."
  prog "2/3 Installing the zoom add-on"
  rm -rf $P/gd2map.removed 2>/dev/null
  mkdir $D 2>/dev/null; [ -d $D ] || finish fail "FAILED" "Could not create $D." "Nothing was changed."
  CH=0
  OLDVER=""; [ -f $D/version ] && read OLDVER < $D/version
  if [ ! -f $D/gd2map ] || [ "$OLDVER" != "$VER" ] || [ "$(size_of $D/gd2map)" != "$(size_of $BIN)" ]; then
    # a running gd2map cannot be overwritten ("Resource busy"), but it can be renamed:
    # set it aside (gd2map_run.sh deletes it at the next boot), then copy the new one in
    SET=""
    if [ -f $D/gd2map ]; then
      for n in old old2 old3; do
        rm -f $D/gd2map.$n 2>/dev/null
        [ -f $D/gd2map.$n ] && continue
        mv -f $D/gd2map $D/gd2map.$n && SET=$D/gd2map.$n && break
      done
      [ -f $D/gd2map ] && { remove_all; finish fail "FAILED" "The installed add-on could not be replaced." "It was removed; run Install again after a restart."; }
      rep "set the old binary aside: $SET"
    fi
    if cp "$BIN" $D/gd2map.new && mv -f $D/gd2map.new $D/gd2map && chmod 755 $D/gd2map \
       && [ "$(size_of $D/gd2map)" = "$(size_of $BIN)" ]; then
      echo "$VER" > $D/version; CH=1; rep "copied gd2map ($VER, $(size_of $D/gd2map) bytes)"
    else
      rm -f $D/gd2map.new
      [ -n "$SET" ] && mv -f $SET $D/gd2map 2>/dev/null
      [ -n "$SET" ] || remove_all
      finish fail "FAILED" "Could not copy gd2map to the PCM." "Anything half done was undone."
    fi
  fi
  if [ "$(cat $D/run.sh 2>/dev/null)" != "$(cat "$RUN")" ]; then
    cp "$RUN" $D/run.sh && chmod 755 $D/run.sh && CH=1 && rep "copied run.sh"
  fi
  if [ "$(cat $D/uninstall.sh 2>/dev/null)" != "$(cat "$UNI")" ]; then
    cp "$UNI" $D/uninstall.sh && chmod 755 $D/uninstall.sh && CH=1 && rep "copied uninstall.sh"
  fi
  [ -f $D/off ] && { rm -f $D/off; CH=1; rep "switched on (removed $D/off)"; }
  grep -q '# gd2map$' $H 2>/dev/null || { hook_on; CH=1; }
  "$FB" sync
  prog "3/3 Checking the install"
  if [ "$(size_of $D/gd2map)" != "$(size_of $BIN)" ] || [ ! -f $D/run.sh ] || ! grep -q '# gd2map$' $H 2>/dev/null; then
    remove_all
    finish fail "FAILED" "The install did not check out." "It was undone: the PCM is as before."
  fi
  if [ $CH = 0 ]; then
    if running; then finish ok "ALREADY INSTALLED" "The zoom add-on is installed and running." "Nothing was changed."
    else finish restart "ALREADY INSTALLED" "Nothing was changed. It starts at the next restart." "$RESTART"; fi
  fi
  [ $INST = 1 ] && finish restart "ZOOM ADD-ON UPDATED" "Full zoom with the new version after a restart." "$RESTART"
  finish restart "ZOOM ADD-ON INSTALLED" "Full map zoom from the next restart on." "$RESTART"
  ;;
disable|enable)
  [ $INST = 1 ] && grep -q '# gd2map$' $H 2>/dev/null || finish notready "NOT INSTALLED" "The zoom add-on is not installed." "Nothing was changed."
  prog "2/3 Switching the zoom add-on $( [ $MODE = disable ] && echo off || echo on )"
  if [ $MODE = disable ]; then
    echo off > $D/off; "$FB" sync
    [ -f $D/off ] || finish fail "FAILED" "Could not write $D/off." "Nothing was changed."
    finish restart "ZOOM ADD-ON SWITCHED OFF" "Stock map from the next restart." "$RESTART"
  fi
  rm -f $D/off; "$FB" sync
  [ -f $D/off ] && finish fail "FAILED" "Could not remove $D/off." "Nothing was changed."
  finish restart "ZOOM ADD-ON SWITCHED ON" "Full map zoom from the next restart." "$RESTART"
  ;;
remove)
  if [ $INST = 0 ] && [ ! -d $D ] && ! grep -q '# gd2map$' $H 2>/dev/null; then
    rm -rf $P/gd2map.removed 2>/dev/null
    finish ok "NOT INSTALLED" "The zoom add-on is not on this PCM." "Nothing to remove."
  fi
  prog "2/3 Removing the zoom add-on"
  remove_all || finish fail "FAILED" "The zoom add-on could not be removed." "See the report."
  prog "3/3 Removed"
  finish restart "ZOOM ADD-ON REMOVED" "Stock map from the next restart." "$RESTART"
  ;;
*)
  finish fail "FAILED" "Unknown mode '$MODE'." "Nothing was changed.";;
esac
