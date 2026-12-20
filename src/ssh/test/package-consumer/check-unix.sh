#!/bin/sh
# Run from the source root against a Release build with both library forms.
set -eu
build=$(cd "$1" && pwd)
work=$(mktemp -d "$build/package-test.XXXXXXXX")
prefix="$work/installed"
cmake --install "$build" --config Release --prefix "$work/stage"
mv "$work/stage" "$prefix"

cmake -S test/package-consumer -B "$work/consumer" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DDSSH_REQUIRE_BOTH=ON \
    -Ddeucessh_DIR="$prefix/lib/cmake/deucessh"
cmake --build "$work/consumer" --parallel
ctest --test-dir "$work/consumer" --timeout 120 --output-on-failure --no-tests=error

export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
export LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export DYLD_LIBRARY_PATH="$prefix/lib${DYLD_LIBRARY_PATH:+:$DYLD_LIBRARY_PATH}"
for package in deucessh deucessh-static; do
    flags=$(pkg-config --cflags --libs "$package")
    # pkg-config emits a list of compiler and linker arguments.
    cc -std=c17 -pedantic-errors -Wall -Wextra -Werror \
        test/package-consumer/consumer.c $flags -o "$work/$package"
    "$work/$package"
done
