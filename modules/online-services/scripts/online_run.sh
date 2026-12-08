#!/bin/ksh
# ============================================================
# PCM-Forge  online-services  --  online weather + NAVI online
# POI search on a PCM 3.1, with no phone
# ------------------------------------------------------------
# The PCM's online services are requests to Harman's Aha app on
# a phone (over Bluetooth); that app and its servers are gone.
# aha_online is a stand-in that runs on the PCM itself and answers
# them over the PCM's own internet (the USB Ethernet module):
# weather from Open-Meteo, places from OpenStreetMap (Nominatim).
#
#   online_run.sh USBROOT MODE
#   MODE: install   every boot: aha_online + aha_hook.sh in
#                   /HBpersistence, one line in debugTools.sh
#         session   this session only, from RAM (a restart undoes it)
#         remove    take the every-boot files and line out again
#
# Needs: USB Ethernet with internet (usb-net, Every boot for the
# every-boot install), and the Online Services activation (Codes tab).
# Writes only /HBpersistence (install/remove), never the firmware.
# Part of PCM-Forge: github.com/dspl1236/PCM-Forge
# ============================================================
USBROOT="${1:-/fs/usb0}"
MODE="${2:-install}"
P="${FORGE_P:-/HBpersistence}"          # override only for off-car testing
T="${FORGE_TMP:-/dev/shmem}"
# the build of bin/aha_online this script ships with (tests/test_online_services.py
# checks it against the binary): an install copies the binary only when this differs
VER="1.1 sha256:4ce6590e3b46"
HOOK="[ -f $P/aha_hook.sh ] && /bin/ksh $P/aha_hook.sh > /dev/null 2>&1 &   # PCM-Forge online-services: online weather + POI search at every boot (remove with the online-services stick)"
TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs
LOG="${USBROOT}/pcm_online.txt"
CHANGED=0

prog()   { echo "$1" > "$TMPD/forge_progress" 2>/dev/null; }
note()   { echo "$1" >> "$LOG"; }
result() { note "[..] $1"; echo "online-services: $1" >> "${USBROOT}/pcm_ran.txt"; sync 2>/dev/null; }

# the stick's copies (the web app puts scripts in scripts/, binaries in bin/)
BIN=""; for c in "$USBROOT/bin/aha_online" "$USBROOT/scripts/OnlineServices/aha_online"; do
    [ -f "$c" ] && { BIN="$c"; break; }
done
HK=""; for c in "$USBROOT/scripts/aha_hook.sh" "$USBROOT/scripts/OnlineServices/aha_hook.sh"; do
    [ -f "$c" ] && { HK="$c"; break; }
done

echo "PCM-Forge online-services $VER -- mode=$MODE" > "$LOG"

# what the PCM has now: internet, the usb-net every-boot setup (hints for the log)
net_hint() {
    IFOK=""
    for i in en5 en0 en1 en2; do
        ifconfig $i 2>/dev/null | grep -q "inet " && { IFOK=$i; break; }
    done
    if [ -n "$IFOK" ] && route -n show 2>/dev/null | grep -q "^default"; then
        note "[OK] internet now: $IFOK has an address and there is a default route"
    else
        note "[..] no internet right now (no USB Ethernet address or no gateway): aha_online waits up to 10 min for it"
        NONET=1
    fi
    if [ -f $P/forge_net.sh ]; then note "[OK] usb-net Every boot is set up"
    else note "[..] usb-net Every boot is NOT set up: after a restart there is no internet unless a stick or adapter provides it"; NOBOOTNET=1; fi
}
stop_running() {      # (an old one holds /dev/spp1: one aha_online at a time)
    if pidin -f an 2>/dev/null | grep -q aha_online; then
        slay -f aha_online > /dev/null 2>&1; sleep 2; note "[..] stopped the running aha_online"
    fi
}
fsize() {
    ls -l "$1" > $T/.os_ls 2>/dev/null || { echo 0; return; }
    read _p _l _o _g _s _rest < $T/.os_ls; rm -f $T/.os_ls; echo "${_s:-0}"
}

case "$MODE" in
session)
    prog "1/2 Starting online services (this session)"
    [ -n "$BIN" ] && [ -n "$HK" ] || { result "FAILED: aha_online or aha_hook.sh not on the stick"; exit 1; }
    NONET=0; NOBOOTNET=0; net_hint
    stop_running
    cp "$BIN" $T/aha_online && cp "$HK" $T/aha_hook.sh && chmod 755 $T/aha_online \
        || { result "FAILED: could not copy aha_online to $T"; exit 1; }
    ( /bin/ksh $T/aha_hook.sh $T/aha_online > /dev/null 2>&1 & )
    prog "2/2 Online services started"
    if [ $NONET -eq 1 ]; then M="started from RAM; waiting for internet (plug in the USB Ethernet adapter). A restart undoes it."
    else M="started from RAM: NAVI > POI > Online search and online weather. A restart undoes it."; fi
    result "$M"
    ;;

install)
    prog "1/3 Installing online services (every boot)"
    [ -n "$BIN" ] && [ -n "$HK" ] || { result "FAILED: aha_online or aha_hook.sh not on the stick"; exit 1; }
    NONET=0; NOBOOTNET=0; net_hint
    # room: the binary is ~150 KB and /HBpersistence also holds the car's own
    # settings, so a first install wants 768 KB free (df -k: the last line's 4th
    # field is free KB)
    set -- $(df -k $P 2>/dev/null | sed -n '$p')
    FREE="$4"
    case "$FREE" in ''|*[!0-9]*) FREE="" ;; esac
    note "[..] /HBpersistence free: ${FREE:-unknown} KB"
    if [ -n "$FREE" ] && [ "$FREE" -lt 768 ] && [ ! -f $P/aha_online ]; then
        result "FAILED: only ${FREE} KB free in /HBpersistence (needs 768 KB) -- nothing changed"; exit 1
    fi

    # the binary: copied when the stick's build differs from the installed one
    OLDVER=""; [ -f $P/aha_online.ver ] && OLDVER="$(cat $P/aha_online.ver 2>/dev/null)"
    if [ ! -f $P/aha_online ] || [ "$OLDVER" != "$VER" ] || [ "$(fsize $P/aha_online)" != "$(fsize "$BIN")" ]; then
        stop_running
        cp "$BIN" $P/aha_online.forge-new && mv -f $P/aha_online.forge-new $P/aha_online \
            || { rm -f $P/aha_online.forge-new; result "FAILED: could not write $P/aha_online"; exit 1; }
        echo "$VER" > $P/aha_online.ver
        CHANGED=1; note "[..] copied aha_online ($VER)"
    fi
    chmod 755 $P/aha_online 2>/dev/null
    if [ "$(cat $P/aha_hook.sh 2>/dev/null)" != "$(cat "$HK")" ]; then
        cp "$HK" $P/aha_hook.sh && CHANGED=1 && note "[..] copied aha_hook.sh"
    fi

    # the hook: one line at the end of the PCM's own boot script. Any line that
    # already runs aha_hook.sh (an earlier install, or one made by hand) is kept.
    prog "2/3 Adding the boot line"
    if ! grep -q "aha_hook.sh" $P/debugTools.sh 2>/dev/null; then
        [ -f $P/debugTools.sh.aha-orig ] || cp $P/debugTools.sh $P/debugTools.sh.aha-orig 2>/dev/null
        if [ -f $P/debugTools.sh ]; then echo "$HOOK" >> $P/debugTools.sh
        else echo "#!/bin/ksh
$HOOK" > $P/debugTools.sh; fi
        CHANGED=1; note "[..] added the boot line to debugTools.sh"
    fi
    sync 2>/dev/null

    # and now, without waiting for a restart
    prog "3/3 Starting online services"
    if [ $CHANGED -eq 1 ] || ! pidin -f an 2>/dev/null | grep -q aha_online; then
        stop_running
        ( /bin/ksh $P/aha_hook.sh > /dev/null 2>&1 & )
        note "[..] started aha_hook.sh"
    fi
    if [ $CHANGED -eq 1 ]; then M="installed for every boot"; else M="already installed (nothing changed)"; fi
    [ $NOBOOTNET -eq 1 ] && M="$M -- but USB Ethernet Every boot is not set up, so after a restart it waits for internet that may not come"
    [ $NONET -eq 1 ] && [ $NOBOOTNET -eq 0 ] && M="$M; no internet right now: it starts once the adapter is online"
    result "$M"
    ;;

remove)
    prog "1/1 Removing online services"
    stop_running
    if [ ! -f $P/aha_online ] && [ ! -f $P/aha_hook.sh ] && ! grep -q "aha_hook.sh" $P/debugTools.sh 2>/dev/null; then
        result "not installed on this PCM -- nothing to remove"; exit 0
    fi
    if grep -q "aha_hook.sh" $P/debugTools.sh 2>/dev/null; then
        grep -v "aha_hook.sh" $P/debugTools.sh > $T/.os_dt && cp $T/.os_dt $P/debugTools.sh
        rm -f $T/.os_dt
        note "[..] removed the boot line from debugTools.sh"
    fi
    rm -f $P/aha_online $P/aha_online.ver $P/aha_hook.sh $P/debugTools.sh.aha-orig
    sync 2>/dev/null
    result "removed: the PCM is back to stock online services (online search greyed out)"
    ;;

*)
    result "unknown mode '$MODE'"; exit 2 ;;
esac
exit 0
