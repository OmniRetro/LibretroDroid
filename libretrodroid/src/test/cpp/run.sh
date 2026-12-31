#!/bin/sh
# Builds and runs the native tests on this computer: needs gcc and g++, neither Android nor a device.
set -eu

tests=$(cd "$(dirname "$0")" && pwd)
sources="$tests/../../main/cpp"
common="$sources/libretro/libretro-common"
build=$(mktemp -d)
trap 'rm -rf "$build"' EXIT

for file in vfs/vfs_implementation.c string/stdstring.c encodings/encoding_utf.c file/file_path.c time/rtime.c; do
    gcc -w -DVFS_FRONTEND -DHAVE_STRL -I"$common/include" -c "$common/$file" -o "$build/$(basename "$file" .c).o"
done

# The sources count on headers that Android includes by itself.
g++ -include cstring -include memory -std=c++17 -w -DVFS_FRONTEND -I"$tests/stubs" -I"$common/include" \
    "$tests/vfs_test.cpp" "$sources/vfs/vfs.cpp" "$sources/vfs/vfsfile.cpp" "$sources/vfs/fdwrapper.cpp" \
    "$sources/utils/utils.cpp" "$build"/*.o -Wl,--wrap=close -o "$build/vfs_test"
g++ -std=c++17 -w "$tests/framerate_test.cpp" -o "$build/framerate_test"

"$build/vfs_test"
"$build/framerate_test"
