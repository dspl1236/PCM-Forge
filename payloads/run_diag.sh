#!/bin/ksh
# PCM-Forge Enhanced Diagnostic + CAN Probe v3
USBROOT="$1"
[ -z "$USBROOT" ] && USBROOT="/fs/usb0"
TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs
# forgebox (bin/forgebox): the commands no PCM 3.1 has, here date for the report's name.
# It runs from a copy in RAM; without it FB is ":", which does nothing.
FB=:
rm -f "${TMPD}/forgebox"
if cp "${USBROOT}/bin/forgebox" "${TMPD}/forgebox" 2>/dev/null && chmod +x "${TMPD}/forgebox" 2>/dev/null &&
   [ "$("${TMPD}/forgebox" basename /x/ok 2>/dev/null)" = ok ]; then
    FB="${TMPD}/forgebox"
fi
# each run keeps its own report; "nodate" (no forgebox) is overwritten by the next run
DTSTAMP=$("$FB" date +%Y%m%d_%H%M%S 2>/dev/null); [ -n "$DTSTAMP" ] || DTSTAMP=nodate
LOG="${USBROOT}/pcm_debug_${DTSTAMP}.log"
DUMPDIR="${USBROOT}/pcm_dump_${DTSTAMP}"
mkdir -p "$DUMPDIR" 2>/dev/null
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
echo "Diagnostic" > "${TMPD}/forge_modules"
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
echo "PCM-Forge diag starting" > "${USBROOT}/pcm_ran.txt"
{
    echo "============================================"
    echo "  PCM-Forge Enhanced Diagnostic + CAN Probe v3"
    echo "============================================"
    echo ""
    echo "1/4 Versions and activations" > "${TMPD}/forge_progress"
    echo "=== PCM Version ==="
    cat /mnt/ifs1/HBproject/version.txt 2>&1
    cat /HBproject/version.txt 2>&1
    echo ""
    echo "=== VIN ==="
    cat /HBpersistence/vin 2>&1
    echo ""
    echo "=== Existing Activation Files ==="
    ls -la /HBpersistence/PagSWAct* 2>&1
    ls -la /HBpersistence/DBGModeActive 2>&1
    ls -la /HBpersistence/CustomBootscreen* 2>&1
    echo ""
    echo "=== Backup PagSWAct.002 ==="
    if [ -f /HBpersistence/PagSWAct.002 ]; then
        cp /HBpersistence/PagSWAct.002 "${USBROOT}/PagSWAct_backup_${DTSTAMP}.002" 2>&1
        echo "Backed up to USB"
    else
        echo "not present"
    fi
    echo ""
    echo "=== FeatureLevel / Boot Screen ==="
    ls -la /HBpersistence/CustomBootscreen_*.bin 2>&1
    echo ""
    echo "2/4 Settings files" > "${TMPD}/forge_progress"
    echo "=== CVALUE Files ==="
    ls -la /HBpersistence/CVALUE*.CVA 2>&1
    for cva in /HBpersistence/CVALUE*.CVA; do
        [ -f "$cva" ] && cp "$cva" "$DUMPDIR/" 2>/dev/null
    done
    echo ""
    echo "=== FSC Files ==="
    ls -la /HBpersistence/FSC/ 2>&1
    ls -la /mnt/efs-persist/FSC/ 2>&1
    echo ""
    echo "3/4 Mounts and processes" > "${TMPD}/forge_progress"
    echo "=== Mount Points ==="
    mount 2>&1
    echo ""
    echo "=== /HBpersistence ==="
    ls -la /HBpersistence/ 2>&1
    echo ""
    echo "=== Processes ==="
    pidin 2>&1
    echo ""
    echo "=== Network ==="
    ifconfig 2>&1
    echo ""
    echo "============================================"
    echo "  CAN / IOC Probe"
    echo "============================================"
    echo ""
    echo "4/4 CAN / IOC probe" > "${TMPD}/forge_progress"
    echo "=== IPC Devices ==="
    ls -laR /dev/ipc/ 2>&1
    echo ""
    echo "=== DSP IPC ==="
    ls -laR /dev/dspipc/ 2>&1
    echo ""
    echo "=== All /dev ==="
    ls /dev/ 2>&1
    echo ""
    echo "=== Device Nodes ==="
    ls /dev/ser* /dev/can* /dev/spi* /dev/i2c* /dev/hd* /dev/fs* 2>&1
    echo ""
    echo "=== Sysregs (FPGA) ==="
    ls -la /dev/sysregs/ 2>&1
    echo ""
    echo "=== MOST ==="
    ls -la /dev/most* 2>&1
    echo ""
    echo "=== hbsystem ==="
    ls -laR /hbsystem/ 2>&1
    echo ""
    echo "=== Service Broker ==="
    ls -la /srv/ 2>&1
    echo ""
    echo "=== /dev/name ==="
    ls -laR /dev/name/ 2>&1
    echo ""
    echo "=== /dev/dsi ==="
    ls -laR /dev/dsi/ 2>&1
    echo ""
    echo "=== Flash Partitions ==="
    ls -la /dev/fs0* 2>&1
    echo ""
    echo "=== HDD Partitions ==="
    ls -la /dev/hd0* 2>&1
    echo ""
    echo "=== IFS/EFS Paths ==="
    ls -d /mnt/ifs1/ /mnt/flash/ /mnt/efs-system/ /mnt/efs-extended/ /mnt/data/ /mnt/share/ /mnt/nav/ 2>&1
    echo ""
    echo "=== Engineering ESD ==="
    ls /mnt/flash/efs1/engdefs/ 2>&1
    ls /HBpersistence/engdefs/ 2>&1
    ls /mnt/ifs1/engdefs/ 2>&1
    echo ""
    echo "=== inetd.conf ==="
    cat /etc/inetd.conf 2>&1
    echo ""
    echo "=== screensaver.conf ==="
    cat /HBpersistence/screensaver.conf 2>&1
    echo ""
    echo "=== hybrid.bin ==="
    ls -la /HBpersistence/hybrid.bin 2>&1
    cp /HBpersistence/hybrid.bin "$DUMPDIR/" 2>/dev/null
    echo ""
    echo "=== test.html ==="
    cat /HBpersistence/test.html 2>&1
    echo ""
    echo "=== test1.html ==="
    cat /HBpersistence/test1.html 2>&1
    echo ""
    echo ""
    echo "=== Display / Layer Manager ==="
    ls -la /dev/layermanager 2>&1
    ls -la /dev/io-display/ 2>&1
    pidin ar | grep -i "layer\|display\|carmine\|PCM3Root" 2>&1
    cat /etc/system/config/img.conf 2>&1
    ls -la /dev/pv/ 2>&1
    echo ""
    echo "=== showScreen test ==="
    if [ -x "$TMPD/showScreen" ]; then
        "$TMPD/showScreen" 2>&1 | sed -n 1,5p
    else
        echo "showScreen not available"
    fi
    echo ""
    echo "============================================"
    echo "  Diagnostic + CAN Probe Complete"
    echo "============================================"
} > "$LOG" 2>&1
cp /HBpersistence/vin "$DUMPDIR/vin" 2>/dev/null
cp /HBpersistence/screensaver.conf "$DUMPDIR/" 2>/dev/null
cp /HBpersistence/test.html "$DUMPDIR/" 2>/dev/null
cp /HBpersistence/test1.html "$DUMPDIR/" 2>/dev/null
# the status screen's end page
if [ ! -s "$LOG" ]; then
    { echo fail; echo "REPORT NOT SAVED"; echo "The report could not be written to the stick."
      echo "Is the stick full or read-only?"; } > "${TMPD}/forge_result" 2>/dev/null
elif [ -f /HBpersistence/PagSWAct.002 ] && [ ! -s "${USBROOT}/PagSWAct_backup_${DTSTAMP}.002" ]; then
    { echo fail; echo "BACKUP NOT SAVED"; echo "The activation backup could not be saved."
      echo "Is the stick full? The report itself was saved."; } > "${TMPD}/forge_result" 2>/dev/null
else
    { echo ok; echo "REPORT SAVED"; echo "pcm_debug log + pcm_dump folder on the stick."
      echo "Both hold your VIN: keep them private."
      echo "Next: Read Stick at pcm-forge.com"; } > "${TMPD}/forge_result" 2>/dev/null
fi
echo "PCM-Forge diag done" > "${USBROOT}/pcm_ran.txt"
# --- status screen: the end page, then the stock screen comes back ---
touch "$FS_FLAG" 2>/dev/null; [ -n "$FS_PID" ] && wait "$FS_PID" 2>/dev/null
cp "${TMPD}/forge_splash.last" "${USBROOT}/forge_splash_last.txt" 2>/dev/null
rm -f "${TMPD}/forge_splash.pid" "${TMPD}/forge_run.pid"
