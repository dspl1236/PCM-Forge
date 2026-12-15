#!/bin/ksh
# ============================================================
# PCM-Forge  usb-net  --  Universal ASIX USB-Ethernet bring-up
# ------------------------------------------------------------
# Loads a universal devn-asix driver (AX88772 / 772A / 772B / 772C
# + 88178/Linksys/NetGear rebadges) into the running io-net, gets an
# IP, and enables telnet. Runs as root from the copie_scr.sh autorun --
# NO modification of the read-only firmware (loads from /tmp), so a
# bad run just needs a reboot. Result is written back to the USB.
#
#   usb_net_run.sh USBROOT MODE [IP] [MASK] [GATEWAY] [ADAPTER]
#   MODE: dhcp | static (lte = dhcp)       this session only (until a restart)
#         every mode sets the default route + DNS when there is a gateway
#         iris                             static for the Iris Wi-Fi dongle:
#                                          10.42.0.2/24, gw 10.42.0.1, DNS 1.1.1.1
#         boot-dhcp | boot-static | boot-iris
#                                          also at every boot, with no stick
#                                          (net_boot_setup.sh: small files in
#                                          /HBpersistence, undone by "remove")
#         remove                           undo the boot setup
#   ADAPTER (boot modes): auto | stock (772/772A) | universal (772B/772C)
#   github.com/dspl1236/PCM-Forge   (issue #7)
# ============================================================
DRV="devn-asix-universal.so"
MODE="${2:-dhcp}"
STATIC_IP="${3:-${STATIC_IP:-172.16.42.1}}"   # static: address, netmask, optional gateway
STATIC_MASK="${4:-${STATIC_MASK:-255.255.255.0}}"
STATIC_GW="${5:-${STATIC_GW:-}}"
ADAPTER="${6:-auto}"
BOOT=""
DNS=""                                         # empty: the gateway, then 8.8.8.8
IRIS=0
case "$MODE" in
    boot-dhcp)   BOOT=dhcp;   MODE=dhcp ;;
    boot-static) BOOT=static; MODE=static ;;
    iris)        MODE=static; IRIS=1 ;;
    boot-iris)   BOOT=static; MODE=static; IRIS=1 ;;
esac
# Iris (Wi-Fi-to-USB dongle, an AX88772 to the PCM): its car side is fixed at
# 10.42.0.1/24 and its remote-access forward goes to .2. It has no DNS server
# of its own (its DHCP hands out 1.1.1.1), so DNS must not point at 10.42.0.1.
if [ $IRIS -eq 1 ]; then
    STATIC_IP=10.42.0.2; STATIC_MASK=255.255.255.0; STATIC_GW=10.42.0.1; DNS=1.1.1.1
fi
USBROOT="$1"
[ -z "$USBROOT" ] && USBROOT="/fs/usb0"

# locate the driver (USB root, our script_dir, or any subdir)
DRVPATH=""
for c in "${USBROOT}/${DRV}" "${USBROOT}/scripts/USBNet/${DRV}" "${USBROOT}/bin/${DRV}"; do
    [ -f "$c" ] && DRVPATH="$c" && break
done
if [ -z "$DRVPATH" ]; then     # (no head on the PCM: first match by loop)
    for c in "${USBROOT}"/*/"${DRV}" "${USBROOT}"/*/*/"${DRV}"; do
        [ -f "$c" ] && { DRVPATH="$c"; break; }
    done
fi
TMPD=/tmp; [ -d /fs/tmpfs ] && TMPD=/fs/tmpfs
FB=:; [ -x "$FORGEBOX" ] && FB="$FORGEBOX"     # forgebox in RAM (run.sh puts it there), or a no-op
# each run keeps its own log; "nodate" (no forgebox) is overwritten by the next run
DTSTAMP=$("$FB" date +%Y%m%d_%H%M%S 2>/dev/null); [ -n "$DTSTAMP" ] || DTSTAMP=nodate
LOG="${USBROOT}/pcm_usbnet_${DTSTAMP}.txt"
# status screen: forge_splash shows this line ("n/m step") under its progress bar
prog() { echo "$1" > "$TMPD/forge_progress" 2>/dev/null; }
# the result for the toolkit's runner (pcm_ran.txt) and its status screen (forge_splash3):
# line 1 ok / session / notready / restart / fail, line 2 a headline of at most 23
# characters, then up to three lines of at most 40 (the last one "Details: <log>" when
# there is room). Without it the runner counts the module as ok, whatever happened.
result() {
    { echo "$1"; echo "$2"; [ -n "$3" ] && echo "$3"; [ -n "$4" ] && echo "$4"
      if [ -n "$5" ]; then echo "$5"; else echo "Details: ${LOG##*/}"; fi
    } > "$TMPD/forge_result" 2>/dev/null
}

echo "PCM-Forge usb-net (universal) -- $("$FB" date 2>/dev/null)" > "$LOG"
echo "driver=$DRVPATH  mode=$MODE" >> "$LOG"

SCR="${USBROOT}/scripts"
[ -f "$SCR/net_boot_setup.sh" ] || SCR="${USBROOT}/scripts/USBNet"
if [ "$MODE" = "remove" ]; then
    prog "1/1 Removing the boot setup"
    R=$(ksh "$SCR/net_boot_setup.sh" remove "$LOG" 2>>"$LOG")
    case "$R" in
        removed)      M="boot setup removed: after the next restart the PCM is back to how it was"
                      result ok "REMOVED" "Back to stock after the next restart." ;;
        notinstalled) M="no boot setup on this PCM -- nothing to remove"
                      result ok "NOTHING TO REMOVE" "No every-boot setup on this PCM." ;;
        *)            M="remove FAILED: $R (see the log)"
                      result fail "FAILED" "The every-boot setup was not removed." ;;
    esac
    echo "[..] $M" >> "$LOG"
    echo "usb-net: $M" >> "${USBROOT}/pcm_ran.txt"
    "$FB" sync; exit 0
fi
if [ -z "$DRVPATH" ]; then
    echo "[ERR] ${DRV} not found on USB" >> "$LOG"
    echo "usb-net: FAILED: ${DRV} is not on the stick" >> "${USBROOT}/pcm_ran.txt"
    result fail "FAILED" "The network driver is not on the stick." "Build the stick again in the web app."
    exit 1
fi

prog "1/6 Loading the USB network driver"
# --- an AX88772 / 772A is loaded by the PCM itself on plug-in (its own
#     devn-asix.so, netif=5 -> en5, 192.168.0.90): then use that, load nothing ---
STOCK_IF=""
ifconfig en5 >/dev/null 2>&1 && STOCK_IF=en5
# --- otherwise load the driver from a writable path (RO firmware untouched) ---
cp "$DRVPATH" "${TMPD}/${DRV}" 2>>"$LOG"
if [ -n "$STOCK_IF" ]; then
    echo "[OK] $STOCK_IF already up: the PCM's own driver has the adapter -- not loading the universal one" >> "$LOG"
    ifconfig "$STOCK_IF" >> "$LOG" 2>&1
elif [ -e /dev/io-net ]; then
    echo "[OK] io-net present -- mounting universal ASIX driver (verbose)" >> "$LOG"
    mount -T io-net -o "verbose" "${TMPD}/${DRV}" >> "$LOG" 2>&1
elif [ -x /sbin/io-pkt-v4-hc ]; then
    echo "[OK] io-pkt present -- mounting via stack" >> "$LOG"
    mount -T io-pkt -o "verbose" "${TMPD}/${DRV}" >> "$LOG" 2>&1
else
    echo "[ERR] no io-net / io-pkt network stack found" >> "$LOG"
fi
[ -z "$STOCK_IF" ] && sleep 5
LOADED_UNIVERSAL=0; [ -z "$STOCK_IF" ] && LOADED_UNIVERSAL=1

# --- find the interface the driver created ---
IFACE="$STOCK_IF"
[ -z "$IFACE" ] && for ifc in en0 en1 en2 en5; do
    ifconfig "$ifc" >/dev/null 2>&1 && IFACE="$ifc" && break
done
echo "[..] interface=${IFACE:-NONE}" >> "$LOG"
if [ -n "$IFACE" ]; then prog "2/6 Adapter found: $IFACE"; else prog "2/6 No adapter plugged in"; fi
[ -n "$IFACE" ] && echo "[..] MAC: $(ifconfig "$IFACE" 2>/dev/null | sed -n 's/.*address: *//p')" >> "$LOG"

# --- internet: default route + DNS, in every mode. The PCM has sed and grep
#     but no awk/head. /etc is read-only, so resolv.conf lives in RAM and a
#     pathname link (ln -sP) puts it at /etc/resolv.conf until the next restart.
default_gw() {
    set -- $(route -n show 2>/dev/null | sed -n 's/^default  *\([0-9][0-9.]*\).*/\1/p')
    echo "$1"
}
net_internet() {    # $1 gateway (empty: take the DHCP one), $2 DNS (empty: the gateway)
    G="$1"; [ -z "$G" ] && G=$(default_gw)
    if [ -z "$G" ]; then
        echo "[..] internet: no gateway -- local network only (static: fill in the gateway for internet)" >> "$LOG"
        return
    fi
    # a fixed gateway replaces a default route left by an earlier setup (seen on
    # a car: the old 192.168.0.1 default stayed and the internet check failed)
    OLDGW=$(default_gw)
    if [ -n "$1" ] && [ -n "$OLDGW" ] && [ "$OLDGW" != "$G" ]; then
        route delete default >> "$LOG" 2>&1
        echo "[..] replaced the old default route via $OLDGW" >> "$LOG"
    fi
    route -n show 2>/dev/null | grep -q "^default" || route add default "$G" >> "$LOG" 2>&1
    N="${2:-$G}"
    { echo "nameserver $N"; echo "nameserver 8.8.8.8"; } > /dev/shmem/forge_resolv.conf
    grep -q nameserver /etc/resolv.conf 2>/dev/null || ln -sP /dev/shmem/forge_resolv.conf /etc/resolv.conf >> "$LOG" 2>&1
    echo "[..] internet: via $G (DNS $N, 8.8.8.8)" >> "$LOG"
}

# --- address: static | dhcp (lte = dhcp: every mode now sets up internet) ---
NOLEASE=0
if [ -n "$IFACE" ]; then
    if [ "$MODE" = "static" ]; then
        prog "3/6 Setting address $STATIC_IP"
        # a DHCP client still running (the PCM's own after a DHCP boot, or an
        # earlier stick) would put its address back at the next lease renewal
        if pidin -p dhcp.client arg 2>/dev/null | grep -q "dhcp.client"; then
            slay -f -Q dhcp.client 2>/dev/null
            echo "[..] stopped the running DHCP client (static from now on)" >> "$LOG"
            sleep 1
        fi
        ifconfig "$IFACE" "$STATIC_IP" netmask "$STATIC_MASK" up
        echo "[..] static $STATIC_IP/$STATIC_MASK" >> "$LOG"
        net_internet "$STATIC_GW" "$DNS"
    else
        prog "3/6 Getting an address (DHCP)"
        # -m: the router's DNS servers go to memory (/etc is read-only)
        dhcp.client -i "$IFACE" -m >> "$LOG" 2>&1 &
        k=0
        while [ $k -lt 6 ] && ! ifconfig "$IFACE" 2>/dev/null | grep -q "inet "; do sleep 2; k=$((k + 1)); done
        if ifconfig "$IFACE" 2>/dev/null | grep -q "inet "; then
            sleep 3        # the default route lands with the lease
            # an address can be there before the lease (a 772 / 772A comes up on the
            # PCM's own 192.168.0.90): give the router's gateway up to 10 s more
            k=0
            while [ $k -lt 5 ] && [ -z "$(default_gw)" ]; do sleep 2; k=$((k + 1)); done
            net_internet ""
        else
            ifconfig "$IFACE" 172.16.42.1 netmask 255.255.255.0 up
            echo "[..] no DHCP lease -- fell back to static 172.16.42.1/24 (no internet)" >> "$LOG"
            NOLEASE=1
        fi
    fi
fi

# --- enable telnet: inetd (port 23) + raw root shell on 2323 (session only) ---
prog "4/6 Starting telnet"
slay -f inetd 2>/dev/null; sleep 1
/usr/sbin/inetd 2>/dev/null &
echo "2323 stream tcp nowait root /bin/ksh ksh -i" > /dev/shmem/inetd_2323.conf
/usr/sbin/inetd /dev/shmem/inetd_2323.conf 2>/dev/null &

# --- record result back to the USB ---
prog "5/6 Checking the internet"
{
    echo ""; echo "--- ifconfig ---"; ifconfig 2>&1
    echo ""; echo "--- driver log ---"
    # the last 25 matching lines (tail is on 4.76 only: count them and print from there with sed)
    sloginfo 2>/dev/null | grep -iE 'asix|devn-ax|mii|baset|duplex|transceiver|8877' > /dev/shmem/.forge_drvlog
    _n=$(grep -c '' /dev/shmem/.forge_drvlog 2>/dev/null); _s=1
    [ "${_n:-0}" -gt 25 ] && _s=$((_n - 24))
    sed -n "${_s},\$p" /dev/shmem/.forge_drvlog; rm -f /dev/shmem/.forge_drvlog
    echo ""; echo "--- connectivity ---"
    route -n show 2>&1
    echo "resolv.conf:"; cat /etc/resolv.conf 2>&1
} >> "$LOG" 2>&1
# the PCM has no working ping: nettest (bin/nettest, tools/sh4-toolchain/nettest.c)
# looks up a name and opens a TCP connection. NET: ok / none (the check failed) /
# nogw (no default route) / unchecked (no nettest on the stick)
GW=$(default_gw)
NET=nogw; [ -n "$GW" ] && NET=unchecked
NT=""
for c in "${USBROOT}/bin/nettest" "${USBROOT}/scripts/USBNet/nettest"; do [ -f "$c" ] && { NT="$c"; break; }; done
if [ -n "$IFACE" ] && [ -n "$GW" ] && [ -n "$NT" ] && cp "$NT" "${TMPD}/nettest" 2>/dev/null; then
    chmod +x "${TMPD}/nettest"
    echo "internet check:" >> "$LOG"
    if "${TMPD}/nettest" www.google.com 80 >> "$LOG" 2>&1; then NET=ok; else NET=none; fi
fi
{
    # ping and fetch (tools/sh4-toolchain) stay in RAM for this session too
    TOOLS=""
    for t in nettest ping fetch; do
        for c in "${USBROOT}/bin/$t" "${USBROOT}/scripts/USBNet/$t"; do
            [ -f "$c" ] && cp "$c" "${TMPD}/$t" 2>/dev/null && chmod +x "${TMPD}/$t" && { TOOLS="$TOOLS ${TMPD}/$t"; break; }
        done
    done
    [ -n "$TOOLS" ] && echo "tools for this session (telnet):$TOOLS"
    echo ""
    echo "If you have an inet address: telnet <that IP>  (port 23 login root, or 2323 raw shell)."
    [ -z "$BOOT" ] && echo "This session only: re-insert the stick after a restart (or use an 'every boot' mode)."
} >> "$LOG" 2>&1

# --- this session's state, for pcm_ran.txt and the status screen ---
IP=""
[ -n "$IFACE" ] && { set -- $(ifconfig "$IFACE" 2>/dev/null | sed -n 's/.*inet  *\([0-9][0-9.]*\).*/\1/p'); IP="$1"; }
AT="$IFACE${IP:+ $IP}"
TELNET="Telnet: port 23 (root) or 2323."
L3=""
if [ -z "$IFACE" ]; then
    STATE="no adapter"
    W=fail; H="NO ADAPTER"; L1="No USB Ethernet adapter was found."; L2="Plug it in while the stick runs."
elif [ $NOLEASE -eq 1 ]; then
    STATE="no DHCP lease: fell back to 172.16.42.1, no internet"
    W=notready; H="NO DHCP ADDRESS"; L1="The router gave no address (DHCP)."; L2="Using 172.16.42.1 for now: no internet."
elif [ "$NET" = ok ]; then
    STATE="internet works"
    W=session; H="CONNECTED"; L1="$AT, internet works."; L2="$TELNET"
elif [ "$NET" = none ]; then
    STATE="no internet: the check failed"
    W=notready; H="NO INTERNET"; L1="Network up: $AT."; L2="No internet: check the router/gateway."
elif [ "$NET" = nogw ] && [ "$MODE" = static ]; then
    STATE="no gateway: local network only"
    W=session; H="LOCAL NETWORK"; L1="$AT, no gateway."; L2="$TELNET"
elif [ "$NET" = nogw ]; then
    STATE="no internet: the router gave no gateway"
    W=notready; H="NO INTERNET"; L1="Network up: $AT."; L2="The router gave no gateway (DHCP)."
else
    STATE="internet not checked (no nettest on the stick)"
    W=session; H="CONNECTED"; L1="$AT, internet unchecked."; L2="$TELNET"
fi

DONE="done (mode=$MODE, $IFACE): $STATE"
[ -z "$IFACE" ] && DONE="NO ADAPTER FOUND -- the adapter has to be plugged in while the stick runs (a USB hub works: adapter + stick together), then run the stick again"
if [ -n "$BOOT" ]; then
    # which driver the adapter needs at boot
    DRIVER="$ADAPTER"
    if [ "$DRIVER" = "auto" ]; then
        DRIVER=""
        if [ -n "$STOCK_IF" ]; then
            # up before we loaded anything: the PCM's own driver -- unless the
            # universal one is what io-net has loaded (an earlier stick or boot setup)
            DRIVER=stock
            pidin -p io-net mem 2>/dev/null | grep -q "asix-universal" && DRIVER=universal
        elif [ -n "$IFACE" ] && [ $LOADED_UNIVERSAL -eq 1 ]; then
            DRIVER=universal
        else
            # no adapter plugged in (one USB port, stick in it): install with the
            # universal driver. That covers every adapter: at boot a 772/772A comes
            # up on the PCM's own driver within seconds, and forge_net.sh only loads
            # the universal one if nothing has appeared after 60 s.
            DRIVER=universal
            echo "[..] no adapter plugged in: installing with the universal driver (works for any supported adapter)" >> "$LOG"
        fi
    fi
    prog "6/6 Saving the every-boot setup"
    if [ -z "$DRIVER" ]; then
        DONE="boot setup NOT installed: no driver chosen"
        W=fail; H="FAILED"; L1="The every-boot setup was not saved:"; L2="no driver chosen."; L3=""
    else
        ADESC=DHCP; [ "$BOOT" = "static" ] && ADESC="static $STATIC_IP"
        mkdir -p "$TMPD/forge_boot"
        cp "$SCR/forge_net.sh" "$TMPD/forge_boot/" 2>>"$LOG"
        cp "$DRVPATH" "$TMPD/forge_boot/" 2>>"$LOG"
        # the network tools stay on the unit too: forge_net checks the internet
        # with them at every boot (nettest, ping) and leaves them in /dev/shmem
        for t in nettest ping fetch; do
            for c in "${USBROOT}/bin/$t" "${USBROOT}/scripts/USBNet/$t"; do
                [ -f "$c" ] && { cp "$c" "$TMPD/forge_boot/$t" 2>>"$LOG"; break; }
            done
        done
        R=$(ksh "$SCR/net_boot_setup.sh" install "$LOG" "$DRIVER" "$BOOT" "$STATIC_IP" "$STATIC_MASK" "$STATIC_GW" "$TMPD/forge_boot" "$DNS" 2>>"$LOG")
        rm -rf "$TMPD/forge_boot"
        case "$R" in
            installed) DONE="boot setup installed ($DRIVER driver, $ADESC): network + telnet come back after every restart"
                       [ -z "$IFACE" ] && DONE="$DONE -- plug the adapter in and restart the PCM; it comes up about a minute after the screen" ;;
            unchanged) DONE="boot setup already installed with these settings -- nothing rewritten" ;;
            *)         DONE="boot setup FAILED: $R (see the log)" ;;
        esac
        [ -n "$IFACE" ] && DONE="$DONE -- now: $STATE"
        case "$R" in
            installed|unchanged)
                if [ -z "$IFACE" ]; then
                    # nothing to connect to now: the setup takes over at the next start
                    W=restart; H="SAVED FOR EVERY BOOT"; L1="Plug the adapter in before the restart."; L2=""
                elif [ "$W" = session ]; then
                    W=ok; H="SET UP FOR EVERY BOOT"
                else
                    # saved, but not working yet: the reason, and that it was saved
                    L3="$L2"; L2="$L1"; L1="Saved for every boot."
                fi ;;
            *)  W=fail; H="FAILED"; L1="The every-boot setup was not saved."; L2=""; L3="" ;;
        esac
    fi
    echo "[..] $DONE" >> "$LOG"
fi
echo "usb-net: $DONE" >> "${USBROOT}/pcm_ran.txt"
result "$W" "$H" "$L1" "$L2" "$L3"
"$FB" sync
