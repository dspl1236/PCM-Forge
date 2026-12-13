# Flash Backup

**Status: beta.** Toolkit module `flash-backup`. PCM 3.1.

## What it does

Copies the PCM's whole 64 MB flash (bootloader, system images and `/HBpersistence`) to the USB
stick as `pcm_flash.bin`, with the activation file and the stored VIN next to it. It only reads:
it is the same read the PCM's own engineering menu does (CustomerService option 05), without
needing the menu.

Make one before any update or experiment, then check it on a computer with PCM-Explorer:

```
python explorer.py pcm_flash.bin check
```

**The file holds your VIN and activations, so don't post it.** See
[RECOVERY.md](../RECOVERY.md) for what to do with a backup.

## Using it

- It takes about **1-2 minutes**. Leave the stick in until the screen says **DONE**; the screen
  shows how many MB are copied.
- Keep the PCM on until then. A copy cut short by the car switching off has to be started again.
- The end page says **BACKUP SAVED** when the copy is whole (64 MB), or **FAILED** with the reason:
  no flash device, a short copy (stick full?), or nine backups already on the stick. A second copy
  started while one is running stops with **ALREADY RUNNING**. `flash_backup.log` has the details,
  and the web app's Read Stick tab shows the result.
- It copies in 1 MB writes with the stick set to `commit=low` for the copy, about 1 MB/s. Without
  `bin/fcopy` it falls back to `cp`, which takes 30-40 minutes.

## Safety

- It never overwrites an earlier backup.
- A copy cut short (stick pulled, or full) is deleted on the next run and reported.
- A second copy never runs alongside the first.
