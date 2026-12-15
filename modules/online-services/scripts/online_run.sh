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
VER="1.2 sha256:709e36b685cf"
HOOK="[ -f $P/aha_hook.sh ] && /bin/ksh $P/aha_hook.sh > /dev/null 2>&1 &   # PCM-Forge online-services: online weather + POI search at every boot (remove with the online-services stick)"
TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs
FB=:; [ -x "$FORGEBOX" ] && FB="$FORGEBOX"     # forgebox in RAM (run.sh puts it there), or a no-op
LOG="${USBROOT}/pcm_online.txt"
CHANGED=0

prog()   { echo "$1" > "$TMPD/forge_progress" 2>/dev/null; }
note()   { echo "$1" >> "$LOG"; }
# result WORD HEADLINE "message" [LINE] [LINE]: the message goes to the log and
# pcm_ran.txt; the toolkit's status screen (forge_splash3) gets the word (ok / session /
# notready / fail), the headline (at most 23 characters) and the lines (at most 40).
# Without it the runner counts the module as ok, whatever happened.
result() {
    note "[..] $3"; echo "online-services: $3" >> "${USBROOT}/pcm_ran.txt"
    { echo "$1"; echo "$2"; [ -n "$4" ] && echo "$4"; [ -n "$5" ] && echo "$5"
      echo "Details: pcm_online.txt"; } > "$TMPD/forge_result" 2>/dev/null
    "$FB" sync
}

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
    [ -n "$BIN" ] && [ -n "$HK" ] || { result fail "FAILED" "FAILED: aha_online or aha_hook.sh not on the stick" \
        "Its files are not on the stick." "Build the stick again in the web app."; exit 1; }
    NONET=0; NOBOOTNET=0; net_hint
    stop_running
    cp "$BIN" $T/aha_online && cp "$HK" $T/aha_hook.sh && chmod 755 $T/aha_online \
        || { result fail "FAILED" "FAILED: could not copy aha_online to $T" "It could not be copied to memory."; exit 1; }
    ( /bin/ksh $T/aha_hook.sh $T/aha_online > /dev/null 2>&1 & )
    prog "2/2 Online services started"
    if [ $NONET -eq 1 ]; then
        result notready "WAITING FOR INTERNET" \
            "started from RAM; waiting for internet (plug in the USB Ethernet adapter). A restart undoes it." \
            "Started: it waits 10 min for internet." "Plug in the USB Ethernet adapter."
    else
        result session "STARTED" \
            "started from RAM: NAVI > POI > Online search and online weather. A restart undoes it." \
            "NAVI > POI > Online search, weather."
    fi
    ;;

install)
    prog "1/3 Installing online services (every boot)"
    [ -n "$BIN" ] && [ -n "$HK" ] || { result fail "FAILED" "FAILED: aha_online or aha_hook.sh not on the stick" \
        "Its files are not on the stick." "Build the stick again in the web app."; exit 1; }
    NONET=0; NOBOOTNET=0; net_hint
    # room: the binary is ~150 KB and /HBpersistence also holds the car's own
    # settings, so a first install wants 768 KB free (df -k: the last line's 4th
    # field is free KB)
    set -- $(df -k $P 2>/dev/null | sed -n '$p')
    FREE="$4"
    case "$FREE" in ''|*[!0-9]*) FREE="" ;; esac
    note "[..] /HBpersistence free: ${FREE:-unknown} KB"
    if [ -n "$FREE" ] && [ "$FREE" -lt 768 ] && [ ! -f $P/aha_online ]; then
        result fail "FAILED" "FAILED: only ${FREE} KB free in /HBpersistence (needs 768 KB) -- nothing changed" \
            "Only ${FREE} KB free in /HBpersistence;" "it needs 768 KB. Nothing was changed."; exit 1
    fi

    # the binary: copied when the stick's build differs from the installed one
    OLDVER=""; [ -f $P/aha_online.ver ] && OLDVER="$(cat $P/aha_online.ver 2>/dev/null)"
    if [ ! -f $P/aha_online ] || [ "$OLDVER" != "$VER" ] || [ "$(fsize $P/aha_online)" != "$(fsize "$BIN")" ]; then
        stop_running
        cp "$BIN" $P/aha_online.forge-new && mv -f $P/aha_online.forge-new $P/aha_online \
            || { rm -f $P/aha_online.forge-new; result fail "FAILED" "FAILED: could not write $P/aha_online" \
                 "Could not write it to /HBpersistence."; exit 1; }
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
    "$FB" sync

    # and now, without waiting for a restart
    prog "3/3 Starting online services"
    if [ $CHANGED -eq 1 ] || ! pidin -f an 2>/dev/null | grep -q aha_online; then
        stop_running
        ( /bin/ksh $P/aha_hook.sh > /dev/null 2>&1 & )
        note "[..] started aha_hook.sh"
    fi
    if [ $CHANGED -eq 1 ]; then M="installed for every boot"; H="INSTALLED"
    else M="already installed (nothing changed)"; H="ALREADY INSTALLED"; fi
    if [ $NOBOOTNET -eq 1 ]; then
        # installed, but nothing brings the internet back after a restart
        result notready "$H" "$M -- but USB Ethernet Every boot is not set up, so after a restart it waits for internet that may not come" \
            "USB Ethernet is not set up for every" "boot: no internet after a restart."
    elif [ $NONET -eq 1 ]; then
        result ok "$H" "$M; no internet right now: it starts once the adapter is online" \
            "Online search + weather, every boot." "It starts once the internet is up."
    else
        result ok "$H" "$M" "Online search + weather, every boot."
    fi
    ;;

remove)
    prog "1/1 Removing online services"
    stop_running
    if [ ! -f $P/aha_online ] && [ ! -f $P/aha_hook.sh ] && ! grep -q "aha_hook.sh" $P/debugTools.sh 2>/dev/null; then
        result ok "NOTHING TO REMOVE" "not installed on this PCM -- nothing to remove" "It is not installed on this PCM."; exit 0
    fi
    if grep -q "aha_hook.sh" $P/debugTools.sh 2>/dev/null; then
        grep -v "aha_hook.sh" $P/debugTools.sh > $T/.os_dt && cp $T/.os_dt $P/debugTools.sh
        rm -f $T/.os_dt
        note "[..] removed the boot line from debugTools.sh"
    fi
    rm -f $P/aha_online $P/aha_online.ver $P/aha_hook.sh $P/debugTools.sh.aha-orig
    "$FB" sync
    result ok "REMOVED" "removed: the PCM is back to stock online services (online search greyed out)" \
        "Back to the stock online services."
    ;;

*)
    result fail "FAILED" "unknown mode '$MODE'" "Unknown mode: build the stick again."; exit 2 ;;
esac
exit 0
