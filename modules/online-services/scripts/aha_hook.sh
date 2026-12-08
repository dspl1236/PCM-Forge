#!/bin/ksh
# aha_hook.sh -- PCM-Forge online-services: start aha_online once the PCM is online.
#
#   aha_hook.sh [BIN]          BIN default /HBpersistence/aha_online
#
# Every boot: /HBpersistence/debugTools.sh (a script the PCM runs late in every
# boot) runs this from the one line online_run.sh added. This session only:
# online_run.sh runs it with the copy in /dev/shmem.
#
# aha_online answers the HMI's online weather and NAVI online POI search, so it
# only starts when the PCM has internet: an address on the USB Ethernet adapter
# and a default route (usb-net sets both). With none after 10 minutes it gives up
# and the PCM stays as stock (XM weather, greyed online search).
# Log (RAM, gone after a restart): /dev/shmem/aha_online.log
# Part of PCM-Forge: github.com/dspl1236/PCM-Forge

BIN="${1:-/HBpersistence/aha_online}"
LOG=/dev/shmem/aha_online.log
SLEEP=sleep; [ -x /proc/boot/sleep ] && SLEEP=/proc/boot/sleep

online() {
    up=0
    for i in en5 en0 en1 en2; do
        ifconfig $i 2>/dev/null | grep -q "inet " && { up=1; break; }
    done
    [ $up -eq 1 ] && route -n show 2>/dev/null | grep -q "^default"
}

n=0
while [ $n -lt 120 ]; do
    online && break
    $SLEEP 5
    n=$((n + 1))
done
if ! online; then
    echo "aha_hook: no internet after 10 min (USB Ethernet adapter, address and gateway?) -- aha_online not started" > $LOG
    exit 0
fi
$SLEEP 3
[ -f "$BIN" ] || { echo "aha_hook: $BIN missing" > $LOG; exit 0; }
chmod 755 "$BIN" 2>/dev/null
# one aha_online at a time (a second would fight the first for /dev/spp1): a hook
# started later by a stick replaces the one started at boot
slay -f aha_online > /dev/null 2>&1; $SLEEP 1
exec "$BIN" > $LOG 2>&1
