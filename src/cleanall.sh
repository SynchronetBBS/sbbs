#!/bin/sh
DIR=$(dirname "$0")

# GNU make is required, and is named gmake where make is another (e.g. BSD) make
if [ -z "$MAKE" ]; then
	MAKE=make
	$MAKE --version 2>/dev/null | grep -q "GNU Make" || MAKE=gmake
fi

for d in conio conio/tests sbbs3 sbbs3/scfg sbbs3/uedit sbbs3/umonitor smblib/tests uifc xpdev xpdev/tests encode hash; do
	$MAKE -C "$DIR/$d" clean "$@"
done

# Delete only the CMake build directories of these: building src/sbbs3 doesn't
# rebuild the programs, which can be in use through symbolic links
for d in sexpots ../xtrn/dpoker ../xtrn/sbj ../xtrn/tbd; do
	if [ -f "$DIR/$d/GNUmakefile" ]; then
		$MAKE -C "$DIR/$d" cmake-clean "$@"
	fi
done
