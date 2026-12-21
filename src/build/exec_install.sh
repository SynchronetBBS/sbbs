#!/bin/sh
# Installs (copies) or symlinks built files into a Synchronet exec directory,
# for the src/sbbs3 'install' and 'symlinks' make targets.
#
#   exec_install.sh install|symlinks <exec_dir> [-u] <file>...
#   exec_install.sh path <exec_dir> <name>
#
# A program whose <exec_dir>/<name> is an exec/unixstub.sh stub (a symlink to
# it, or a script that sources it) is installed into <exec_dir>/<os>-<arch>/,
# the sub-directory the stub runs for this host, and the stub is left as it
# is: replacing it would leave every other host sharing the exec directory
# with this host's build. Any other program goes in <exec_dir> itself.
#
# With -u (UNIXSTUB=1 on the make command line), every program goes in
# <exec_dir>/<os>-<arch>/ and gets a <exec_dir>/<name> -> unixstub.sh link if
# it hasn't a stub already. Without -u, so does a program new to <exec_dir>
# (no <exec_dir>/<name> at all) when this host already uses an <os>-<arch>
# sub-directory, so -u is needed only once.
#
# Shared libraries never get a stub (they're loaded, not run). They're always
# installed in <exec_dir> and, when this host uses an <os>-<arch> sub-directory
# (it exists, a program being installed has a stub, or -u), there too: a copied
# program finds its libraries beside itself.
# Other files (e.g. .glade) go in <exec_dir>.
#
# <os>-<arch> is whatever <exec_dir>/unixstub.sh prints for this host, so it is
# always the sub-directory the stub will run.
#
# 'path' prints where <name> is (or would be) installed for this host: for
# setcap.

usage() {
	echo "usage: $0 install|symlinks <exec_dir> [-u] <file>..." >&2
	echo "       $0 path <exec_dir> <name>" >&2
	exit 2
}

[ $# -ge 2 ] || usage
mode=$1
exec_dir=${2%/}
shift 2
case "$mode" in
	install|symlinks|path) ;;
	*) usage ;;
esac
convert=false
if [ "$1" = -u ]; then
	convert=true
	shift
fi

# Is $1 an exec/unixstub.sh stub? A symlink to it, or a small script that
# sources it. Over SMB, a symlink reads as the file it points to (Samba
# follows links on the server), so judge by content too.
is_stub() {
	if [ -L "$1" ]; then
		case "$(readlink "$1")" in
			unixstub.sh|*/unixstub.sh) return 0 ;;
		esac
	fi
	[ -f "$1" ] || return 1
	[ "$(wc -c < "$1")" -le 4096 ] || return 1
	[ "$(head -c 2 "$1")" = "#!" ] || return 1
	grep -q 'unixstub\.sh' "$1"
}

# Sets $target to this host's <os>-<arch>, as unixstub.sh spells it
target=
get_target() {
	[ -n "$target" ] && return 0
	[ -f "$exec_dir/unixstub.sh" ] || return 1
	target=$(sh "$exec_dir/unixstub.sh")
	[ -n "$target" ]
}
need_target() {
	if ! get_target; then
		echo "$0: $exec_dir/unixstub.sh is missing or did not report this host's <os>-<arch>" >&2
		exit 1
	fi
}

# Copy or link $1 into directory $2
put() {
	if [ "$mode" = symlinks ]; then
		ln -sf "$(realpath "$1")" "$2/" || exit 1
	else
		install "$1" "$2/" || exit 1
	fi
}

if [ "$mode" = path ]; then
	[ $# -eq 1 ] || usage
	if is_stub "$exec_dir/$1"; then
		need_target
		echo "$exec_dir/$target/$1"
	else
		echo "$exec_dir/$1"
	fi
	exit 0
fi

[ -d "$exec_dir" ] || { echo "$0: no directory $exec_dir" >&2; exit 1; }

# Does this host use an <os>-<arch> sub-directory? Decided before any file
# is installed, so a library or a new program goes there however the files
# are ordered.
per_host=$convert
if ! $per_host && get_target && [ -d "$exec_dir/$target" ]; then
	per_host=true
fi
if ! $per_host; then
	for f in "$@"; do
		if is_stub "$exec_dir/$(basename "$f")"; then
			per_host=true
			break
		fi
	done
fi

for f in "$@"; do
	name=$(basename "$f")
	if [ -d "$f" ] || [ ! -e "$f" ]; then
		echo "$0: skipping $f (not a file)" >&2
		continue
	fi
	case "$name" in
		*.so|*.so.*|*.dylib|*.dylib.*) kind=lib ;;
		*) if [ -x "$f" ]; then kind=program; else kind=other; fi ;;
	esac
	case $kind in
	program)
		if is_stub "$exec_dir/$name"; then
			need_target
			mkdir -p "$exec_dir/$target" || exit 1
			put "$f" "$exec_dir/$target"
		elif $convert || { $per_host && [ ! -e "$exec_dir/$name" ] && [ ! -L "$exec_dir/$name" ]; }; then
			need_target
			mkdir -p "$exec_dir/$target" || exit 1
			put "$f" "$exec_dir/$target"
			if [ -e "$exec_dir/$name" ] || [ -L "$exec_dir/$name" ]; then
				echo "$0: replacing $exec_dir/$name with a link to unixstub.sh"
			fi
			ln -sfn unixstub.sh "$exec_dir/$name" || exit 1
		else
			put "$f" "$exec_dir"
		fi
		;;
	lib)
		put "$f" "$exec_dir"
		if $per_host; then
			need_target
			mkdir -p "$exec_dir/$target" || exit 1
			put "$f" "$exec_dir/$target"
		fi
		;;
	other)
		put "$f" "$exec_dir"
		;;
	esac
done
