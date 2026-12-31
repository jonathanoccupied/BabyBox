#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
jpeg=$(brew --prefix jpeg-turbo)
png=$(brew --prefix libpng)
out=components/app_hello/bear
mkdir -p "$out" build-tests
c++ -std=c++17 -I"$jpeg/include" -L"$jpeg/lib" -ljpeg -I"$png/include" -L"$png/lib" -lpng -O3 -ffast-math tools/bear/render.cpp -o build-tests/cub
if [ "$#" -eq 0 ]; then set -- $(seq 0 47); fi
printf '%s\n' "$@" | xargs -P 4 -n1 sh -c '
    file="components/app_hello/bear/$(printf %02d "$1").jpg"
    if [ "$1" = 0 ]; then
        build-tests/cub 0 "$file" components/app_hello/ui/art/cub.png
    else
        build-tests/cub "$1" "$file"
    fi
' render
