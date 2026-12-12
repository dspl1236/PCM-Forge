#!/bin/ksh
# PCM-Forge zoom add-on (gd2map) start-up, run from /HBpersistence/hdd_ready.sh at
# every boot: starts the .gdb server in the background and returns at once.
# Touch /HBpersistence/gd2map/off to switch it off (the zoom-addon stick does that).
D=/HBpersistence/gd2map
LOG=/dev/shmem/gd2map.log
GDB=/mnt/nav/pkgdb/GDB_NA_6_24_0/AJ031_v36a.gdb
GD2=/mnt/nav/pkgdb/GDB2_NA_6_24_0/AJ031_v36a.gd2
ATT=/mnt/lvm/hd0/pkgdb/GDB_NA_6_24_0/AJ031_v36a.gdb
echo "gd2map: hook started" >> $LOG
# an update over a running copy set the old one aside; nothing runs it now
rm -f $D/gd2map.old $D/gd2map.old2 $D/gd2map.old3 2>/dev/null
if [ -f $D/off ]; then echo "gd2map: $D/off present, not started" >> $LOG; exit 0; fi
if [ ! -f $GDB ] || [ ! -f $GD2 ]; then echo "gd2map: split GDB not found, not started" >> $LOG; exit 0; fi
$D/gd2map serve $GDB $GD2 $ATT &
