#!/bin/sh
# Runs this host's build of a native program, so one install directory can
# serve *nix hosts of different OSes and architectures.
#
# In place of the program, put a symlink to this file, with the program's
# name, in the program's dir (e.g. xtrn/sbj/sbj -> ../../exec/unixstub.sh),
# or a stub script of that name that sources it:
#
#   #!/bin/sh
#   . ${SBBSEXEC}unixstub.sh
#
# Either way it execs <dir>/<os>-<arch>/<name>, where <os>-<arch> names only
# what decides whether a host can run a binary (e.g. linux-x64, linux-arm64,
# darwin-arm64, freebsd-x64). It is spelled exactly as door_target() in
# exec/load/door_deploy.js spells it from system.platform and
# system.architecture, so a door's JS lobby, its deploy.js, and this stub
# all agree on one sub-dir.
#
# Failing that, it falls back to a build-output dir, named the way
# src/build/Common.gmake names it (<cc>.<os>.<machine>.exe.<build>, e.g.
# gcc.linux.x64.exe.release): for a program built in place, like the
# xtrn/sbj, xtrn/tbd and xtrn/dpoker doors.
#
# Run directly, it prints this host's <os>-<arch>.

unixstub_lc() {
	echo "$1" | tr '[A-Z]' '[a-z]'
}

# <os>: door_platform()'s spelling, from uname -s
unixstub_os=$(unixstub_lc "$(uname -s)")
case "$unixstub_os" in
	gnu*)		unixstub_os=gnuhurd ;;	# system.platform "GNU/Hurd"
	dragonfly)	unixstub_os=bsd ;;	# system.platform "BSD"
esac
unixstub_os=$(echo "$unixstub_os" | tr -cd 'a-z0-9')

# <arch>: door_arch()'s buckets, tested in the same order, from uname -m
unixstub_m=$(unixstub_lc "$(uname -m)")
if echo "$unixstub_m" | grep -Eq 'x86[_-]?64|amd64|x64'; then
	unixstub_arch=x64
elif echo "$unixstub_m" | grep -Eq 'aarch64|arm64|armv8'; then
	unixstub_arch=arm64
elif echo "$unixstub_m" | grep -Eq 'arm'; then
	unixstub_arch=arm
elif echo "$unixstub_m" | grep -Eq 'i[3-7]86|x86'; then
	unixstub_arch=x86
else
	unixstub_arch=$(echo "$unixstub_m" | tr -cd 'a-z0-9')
fi
# A 32-bit kernel on 64-bit Intel Mac hardware: run the 64-bit build
if [ "$unixstub_os" = darwin ] && [ "$unixstub_arch" = x86 ] \
	&& [ "$(sysctl -n hw.optional.x86_64 2> /dev/null)" = 1 ]; then
	unixstub_arch=x64
fi
unixstub_target=$unixstub_os-$unixstub_arch

unixstub_name=$(basename "$0")
if [ "$unixstub_name" = unixstub.sh ]; then
	echo "$unixstub_target"
	exit 0
fi
unixstub_dir=$(dirname "$0")

unixstub_exe="$unixstub_dir/$unixstub_target/$unixstub_name"
if [ -f "$unixstub_exe" ] && [ -x "$unixstub_exe" ]; then
	exec "$unixstub_exe" "$@"
fi

# The build-output fallback: <os>.<machine> as src/build/Common.gmake spells it
unixstub_m=$(uname -m)
unixstub_machine=
if echo "$unixstub_m" | grep -Ev '(i[3456789]*|x)86' > /dev/null; then
	unixstub_machine=$(echo "$unixstub_m" | tr '[A-Z]' '[a-z]' | tr ' ' '_')
fi
if echo "$unixstub_m" | grep 64 > /dev/null; then
	unixstub_machine=$(echo "$unixstub_m" | tr '[A-Z]' '[a-z]' | tr ' ' '_')
fi
if [ "$unixstub_os" = darwin ] && [ -z "$unixstub_machine" ] \
	&& [ "$(sysctl -n hw.optional.x86_64 2> /dev/null)" = 1 ]; then
	unixstub_machine=x86_64
fi
if [ "$unixstub_machine" = x86_64 ]; then
	unixstub_machine=x64
fi
unixstub_build_target=$(uname | tr '[A-Z]' '[a-z]' | tr ' ' '_').$unixstub_machine

for unixstub_build in \
	"gcc.$unixstub_build_target.exe.release" "gcc.$unixstub_build_target.exe.debug" \
	"clang.$unixstub_build_target.exe.release" "clang.$unixstub_build_target.exe.debug" \
	"icc.$unixstub_build_target.exe.release" "icc.$unixstub_build_target.exe.debug" \
	"*.$unixstub_build_target.exe.release" "*.$unixstub_build_target.exe.debug" \
	"*.$unixstub_build_target.exe.*"; do
	for unixstub_exe in "$unixstub_dir"/$unixstub_build/"$unixstub_name"; do
		if [ -f "$unixstub_exe" ] && [ -x "$unixstub_exe" ]; then
			exec "$unixstub_exe" "$@"
		fi
	done
done

echo "$unixstub_name: no $unixstub_target build in $unixstub_dir/$unixstub_target/" \
	"(or $unixstub_dir/*.$unixstub_build_target.exe.*/)" >&2
exit 127
