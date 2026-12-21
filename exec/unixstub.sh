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
# Either way it execs <dir>/<cc>.<os>.<machine>.exe.<build>/<name>, named
# the way src/build/Common.gmake names its output directories (e.g.
# gcc.linux.x64.exe.release, clang.darwin.arm64.exe.debug).
#
# Run directly, it prints this host's <os>.<machine>, the part of the
# directory name that identifies the host.

unixstub_os=$(uname | tr '[A-Z]' '[a-z]' | tr ' ' '_')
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
unixstub_target=$unixstub_os.$unixstub_machine

unixstub_name=$(basename "$0")
if [ "$unixstub_name" = unixstub.sh ]; then
	echo "$unixstub_target"
	exit 0
fi
unixstub_dir=$(dirname "$0")

for unixstub_build in \
	"gcc.$unixstub_target.exe.release" "gcc.$unixstub_target.exe.debug" \
	"clang.$unixstub_target.exe.release" "clang.$unixstub_target.exe.debug" \
	"icc.$unixstub_target.exe.release" "icc.$unixstub_target.exe.debug" \
	"*.$unixstub_target.exe.release" "*.$unixstub_target.exe.debug" \
	"*.$unixstub_target.exe.*"; do
	for unixstub_exe in "$unixstub_dir"/$unixstub_build/"$unixstub_name"; do
		if [ -f "$unixstub_exe" ] && [ -x "$unixstub_exe" ]; then
			exec "$unixstub_exe" "$@"
		fi
	done
done

echo "$unixstub_name: no $unixstub_target build in $unixstub_dir/*.$unixstub_target.exe.*/" >&2
exit 127
