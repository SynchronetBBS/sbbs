#!/bin/sh
# Exercise the shared GNU make rules in a private tree with no sub-builds.
set -eu
src=$(cd "$(dirname "$0")/.." && pwd)
if command -v gmake >/dev/null 2>&1; then
	make_cmd=gmake
else
	make_cmd=make
fi
make_cmd=${MAKE:-$make_cmd}
"$make_cmd" --version | grep -q 'GNU Make' || { echo "GNU make required" >&2; exit 1; }

work=$(mktemp -d "${TMPDIR:-/tmp}/sbbs-commands.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
cd "$work"
cat > GNUmakefile <<'EOF'
include $(SRC_ROOT)/build/Common.gmake
members = $(OBJODIR)/value.o $(if $(EXTRA),$(OBJODIR)/extra.o)
lib = $(LIBODIR)/libtest.a
test: $(EXEODIR)/example
$(lib): $(members) check-command | $(LIBODIR)
	$(call archive,$(members))
$(EXEODIR)/example: $(OBJODIR)/main.o $(lib) check-command | $(EXEODIR)
	$(call link,$(CXX) $(LDFLAGS) -o $@ $(command_inputs))

output := $(SRCODIR)/generated
generate := cat '$(INPUT)' > $(output)
config: $(output)
$(output): $(INPUT) $(call command_prereq,$(output),$(generate)) | $(SRCODIR)
	$(invalidate_command)
	@$(generate)
	@test -z "$(FAIL_FINISH)"
	$(call save_command,$(generate))
EOF
echo 'extern "C" int value(void); int main() { return value(); }' > main.cpp
echo 'int extra(void) { return 1; }' > extra.c
cat > value.c <<'EOF'
#ifdef FAIL
#error intentional failure
#endif
int value(void) { return 0; }
EOF

build() {
	"$make_cmd" -s -j4 SRC_ROOT="$src" "$@"
}

# Count compilations, archive creations and links independently of job order.
check_build() {
	expected=$1
	shift
	log=$(build test "$@")
	actual=$(printf '%s\n' "$log" | awk '
		/^Compiling / { c++ } /^Creating / { a++ } /^Linking / { l++ }
		END { print c+0, a+0, l+0 }')
	if [ "$actual" != "$expected" ]; then
		printf 'Expected %s, got %s for %s\n%s\n' "$expected" "$actual" "$*" "$log" >&2
		exit 1
	fi
}

check_build '3 1 1' EXTRA=1
ar t ./*.lib.*/libtest.a | grep -qx extra.o
check_build '0 0 0' EXTRA=1
check_build '0 1 1'
test "$(ar t ./*.lib.*/libtest.a)" = value.o
check_build '0 0 1' LDFLAGS=-L.
check_build '0 0 1'
check_build '0 0 0'
check_build '1 0 1' CXXFLAGS=-DTEST
check_build '1 0 1'
mv ./*.obj.*/.main.o.cmd saved.cmd
check_build '1 0 1'
check_build '0 0 0'
check_build '1 1 1' CCFLAGS=-DTEST
check_build '0 0 0' CCFLAGS=-DTEST
if build test CCFLAGS=-DFAIL > failure.log 2>&1; then
	echo "Expected the compile to fail" >&2
	exit 1
fi
check_build '1 1 1' CCFLAGS=-DTEST
check_build '0 0 0' CCFLAGS=-DTEST

# Switching to an older input must regenerate. A failure after writing the
# output must also force a retry, even when reverting to the previous input.
echo first > first
echo second > second
touch -t 200001010000 first second
build config INPUT=first
build config INPUT=first FAIL_FINISH=1
build config INPUT=second
cmp second ./*.src.*/generated
if build config INPUT=first FAIL_FINISH=1 > failure.log 2>&1; then
	echo "Expected the final step to fail" >&2
	exit 1
fi
cmp first ./*.src.*/generated
build config INPUT=second
cmp second ./*.src.*/generated
echo "Command tracking tests passed"
