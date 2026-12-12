#!/bin/ksh
# PCM-Forge zoom add-on (gd2map) uninstall, for a root shell on the unit:
#   ksh /HBpersistence/gd2map/uninstall.sh      then restart the PCM.
# (The zoom-addon stick's Remove does the same without a shell.)
# Removes the start-up line and /HBpersistence/gd2map. The server keeps running until the
# next restart: never stop it while the map is up, the map reads through it.
P=${GD2MAP_P:-/HBpersistence}    # override only for dry runs off the unit
D=$P/gd2map
H=$P/hdd_ready.sh
if [ -f $D/hook.created ]; then
  rm -f $H && echo "gd2map uninstall: removed $H (gd2map had created it)"
elif [ -f $D/hdd_ready.sh.orig ]; then
  cp $D/hdd_ready.sh.orig $H && echo "gd2map uninstall: restored $H from $D/hdd_ready.sh.orig"
elif [ -f $H ]; then
  sed '/# gd2map$/d' $H > /dev/shmem/hdd_ready.gd2map && cp /dev/shmem/hdd_ready.gd2map $H && rm -f /dev/shmem/hdd_ready.gd2map
  echo "gd2map uninstall: removed the gd2map line from $H"
fi
rm -rf $D 2>/dev/null
if [ -d $D ]; then
  rm -rf $P/gd2map.removed 2>/dev/null
  mv $D $P/gd2map.removed && echo "gd2map uninstall: the running copy was moved to $P/gd2map.removed"
fi
echo "gd2map uninstall: done; restart the PCM"
