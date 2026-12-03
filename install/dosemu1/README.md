# DOSEMU 1.x launch files

The stock `ctrl/dosemu.ini`, `ctrl/external.bat` and `ctrl/dosemu.conf`
are written for dosemu2. These are the versions for dosemu 1.x, as they
shipped through v3.21 (in `exec/`, except `dosemu.conf`).

To run DOS programs with dosemu 1.x:

1. Copy `dosemu.ini` and `external.bat` from here to your `ctrl/`
   directory, or to a door's start-up directory to use them for that door
   only. Synchronet looks in the door's directory first, then `ctrl/`,
   then `exec/`.
2. Use this `dosemu.conf` as your `ctrl/dosemu.conf` (or remove the
   `$_hdimage` line, which is for dosemu2, from the stock one).
3. Set `DOSemuPath` in the `[BBS]` section of `ctrl/sbbs.ini` to your
   dosemu 1.x binary, normally `/usr/bin/dosemu.bin`.

If you already have customized dosemu 1.x copies of these files, keep
using them: nothing in how Synchronet runs DOSEMU changed apart from where
it looks for the files.
