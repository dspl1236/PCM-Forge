#!/bin/ksh
# PCM-Forge activation — https://github.com/dspl1236/PCM-Forge
USBROOT="$1"
[ -z "$USBROOT" ] && USBROOT="/fs/usb0"
TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs
# --- status screen: forge_splash3 (full screen; the stock screen comes back when it
#     ends), or forge_splash on an older stick. The files it reads are in ${TMPD}. ---
FS_FLAG="${TMPD}/forge_done"; FS_PID=""
# A stick plugged back in starts this again. Stop the old run and its screen first.
for F in forge_run.pid forge_mod.pid forge_splash.pid; do
    [ -f "${TMPD}/$F" ] && kill "$(cat "${TMPD}/$F")" 2>/dev/null
done
W=0
while [ $W -lt 10 ]; do
    A=0
    for F in forge_run.pid forge_mod.pid forge_splash.pid; do
        [ -f "${TMPD}/$F" ] && kill -0 "$(cat "${TMPD}/$F")" 2>/dev/null && A=1
    done
    [ $A = 0 ] && break
    sleep 1; W=$((W+1))
done
echo $$ > "${TMPD}/forge_run.pid"
rm -f "${TMPD}/forge_mod.pid" "${TMPD}/forge_splash.pid"
rm -f "$FS_FLAG" "${TMPD}/forge_modules" "${TMPD}/forge_current" "${TMPD}/forge_progress" "${TMPD}/forge_detail" "${TMPD}"/forge_result*
echo "Activation" > "${TMPD}/forge_modules"
echo 1 > "${TMPD}/forge_current"
FS_BIN=""
for B in forge_splash3 forge_splash; do
    [ -z "$FS_BIN" ] && [ -f "${USBROOT}/bin/$B" ] && FS_BIN="$B"
done
if [ -n "$FS_BIN" ] && [ -f "${USBROOT}/lib/running.bin" ]; then
    waitfor /dev/layermanager 15 2>/dev/null
    cp "${USBROOT}/bin/$FS_BIN" "${TMPD}/forge_splash" 2>/dev/null && chmod +x "${TMPD}/forge_splash"
    "${TMPD}/forge_splash" "${USBROOT}/lib/running.bin" "${USBROOT}/lib/done.bin" "$FS_FLAG" 600 4 >>"${USBROOT}/splash.log" 2>&1 &
    FS_PID=$!
    echo "$FS_PID" > "${TMPD}/forge_splash.pid"
fi
# forgebox (bin/forgebox): the commands no PCM 3.1 has, here date for the backup's name.
# It runs from a copy in RAM; without it FB is ":", which does nothing.
FB=:
rm -f "${TMPD}/forgebox"
if cp "${USBROOT}/bin/forgebox" "${TMPD}/forgebox" 2>/dev/null && chmod +x "${TMPD}/forgebox" 2>/dev/null &&
   [ "$("${TMPD}/forgebox" basename /x/ok 2>/dev/null)" = ok ]; then
    FB="${TMPD}/forgebox"
fi
if [ -f /HBpersistence/PagSWAct.002 ]; then
    cp /HBpersistence/PagSWAct.002 /HBpersistence/PagSWAct.002.bak 2>/dev/null
    # each run keeps its own backup; "nodate" (no forgebox) is overwritten by the next run
    TS=$("$FB" date +%Y%m%d_%H%M%S 2>/dev/null); [ -n "$TS" ] || TS=nodate
    cp /HBpersistence/PagSWAct.002 "${USBROOT}/PagSWAct_backup_${TS}.002" 2>/dev/null
fi
for obs in /HBpersistence/CustomBootscreen_*.bin; do
    [ -f "$obs" ] && cp "$obs" "${USBROOT}/${obs##*/}.bak" 2>/dev/null
done
ACT=0; LOGO=0; WHY=""
if [ -f "${USBROOT}/PagSWAct.002" ]; then
    if cp "${USBROOT}/PagSWAct.002" /HBpersistence/PagSWAct.002 2>/dev/null; then
        ACT=1
        touch /HBpersistence/DBGModeActive 2>/dev/null
    else
        WHY="PagSWAct.002 could not be copied into the PCM."
    fi
fi
for bs in "${USBROOT}"/CustomBootscreen_*.bin; do
    [ -f "$bs" ] || continue
    if cp "$bs" /HBpersistence/ 2>/dev/null; then LOGO=1
    else [ -z "$WHY" ] && WHY="${bs##*/} could not be copied into the PCM."; fi
done
[ -z "$WHY" ] && [ $ACT = 0 ] && [ $LOGO = 0 ] && WHY="There is no PagSWAct.002 on the stick."
# the status screen's end page: RESTART NEEDED (it shows the steps), or FAILED
rm -f "${USBROOT}/pcm_ran.txt" 2>/dev/null
if [ -n "$WHY" ]; then
    { echo fail; echo "NOT SAVED"; echo "$WHY"
      echo "Run the stick again, or read it on the computer:"
      echo "Read Stick at pcm-forge.com"; } > "${TMPD}/forge_result" 2>/dev/null
    echo "PCM-Forge activation failed: $WHY" > "${USBROOT}/pcm_ran.txt" 2>/dev/null
elif [ $ACT = 1 ] && [ $LOGO = 1 ]; then
    { echo restart; echo "ACTIVATION + BOOT LOGO SAVED"
      echo "Both take effect after the restart."; } > "${TMPD}/forge_result" 2>/dev/null
elif [ $ACT = 1 ]; then
    { echo restart; echo "ACTIVATION SAVED"
      echo "The new features work after the restart."; } > "${TMPD}/forge_result" 2>/dev/null
else
    { echo restart; echo "BOOT LOGO SAVED"
      echo "It shows from the next start on."; } > "${TMPD}/forge_result" 2>/dev/null
fi
echo "PCM-Forge done" >> "${USBROOT}/pcm_ran.txt" 2>/dev/null
# --- status screen: the end page, then the stock screen comes back ---
touch "$FS_FLAG" 2>/dev/null; [ -n "$FS_PID" ] && wait "$FS_PID" 2>/dev/null
cp "${TMPD}/forge_splash.last" "${USBROOT}/forge_splash_last.txt" 2>/dev/null
rm -f "${TMPD}/forge_splash.pid" "${TMPD}/forge_run.pid"
