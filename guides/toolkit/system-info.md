# System Info

**Status: ready.** Toolkit module `sysinfo`. PCM 3.1.

## What it's for

A full diagnostic dump of the PCM, for troubleshooting. It only reads: nothing on the car is
changed. For a quick VIN and activation check, use the USB Stick tab's **Diagnostic** mode
instead.

**The report holds your VIN and activations, so don't post it as is.**

## Using it

It takes several minutes. Wait for **DONE** (*REPORT SAVED*) on the screen before pulling the
stick. **FAILED** (*BACKUP INCOMPLETE*) means the `/HBpersistence` copy did not fit on the stick;
`sysinfo.log` is still there. Each finished section is listed in `pcm_ran.txt`, so an early pull
still shows how far it got.

## What it collects

- The system log (full, and filtered by severity) with the boot sequence, boot gates, errors and
  amplifier detection.
- The crash record.
- The storage map, with partition tables and drive geometry.
- The amplifier: which sound profile is actually live, and whether it matches the flag.
- Odometer and vehicle data.
- Activation codes.
- Software identity and update history.
- The service manager and listening ports.
- A full, restorable `/HBpersistence` backup.
- The hardware, IPC, CAN and DSI device-tree probe.
- The DSI service registry from `/srv/servicebroker`: the broker's whole live list of registered
  interfaces and their versions, which no devctl can list.
- The Bluetooth bring-up chain (serfpga, phone-db gate, scp_pss, address-book size, boot hook
  and trace profiles): what decides whether the unit can pick Bluetooth at start-up at all.
- The drive's health (section 22), twice:
  - the PCM's own `readsmart`, which reads only the factory hard drives it knows;
  - forgebox `smart` (3.5.0 and newer), which reads any drive, a replacement SSD too: its model,
    SSD or hard drive, the transfer mode in use, whether it is a SATA drive on an IDE adapter,
    its own health verdict, every SMART attribute (reallocated and pending sectors, interface
    CRC errors, unexpected power losses, temperature and so on) and the drive's own error and
    self-test logs: the last errors it recorded, each with the command and sector it failed on.
    It only reads. The raw sectors go to `sysinfo_dump/` as `smart_*.bin` with the serial number
    blanked; `forgebox smart -f DIR` reads them again on a computer.
