#!/bin/bash
# Builds Sparrow with the compiler's memory and undefined-behaviour checks: tests/torture/build.sh
# The program goes to ~/.cache/sparrow-torture/asan/sparrow-asan (with ext/ and tools/ beside it).
. "$(dirname "$0")/cage.sh"; . "$DEV/env.sh"; O=$TT/asan; mkdir -p "$O/ext"
CHECK="-g -O1 -fno-omit-frame-pointer -fsanitize=address,undefined -fsanitize-recover=address,undefined"
cd "$PROJ" && make -s all >/dev/null || exit 1
gcc $CHECK -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers $(pkg-config --cflags webkit2gtk-4.1) \
    sparrow.c -o "$O/sparrow-asan" $(pkg-config --libs webkit2gtk-4.1) -lm || exit 1
cp ext/*.so "$O/ext/"; rm -rf "$O/tools"; cp -r tools "$O/"; cp -r icons "$O/"; cp -r filters "$O/" 2>/dev/null
echo "built: $O/sparrow-asan"
