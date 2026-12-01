#!/bin/sh
# Builds ParlorNet Play for Mac OS 9 into build/macos9 with Retro68's GCC for PowerPC, in Docker, from the image that
# the other classic Mac programs of this project are built with, pinned by digest:
#   macos9/build.sh
# RETRO68_IMAGE names another image to use instead. Nothing built is kept in the repository.
set -eu
cd "$(dirname "$0")/.."
IMAGE="${RETRO68_IMAGE:-ghcr.io/autc04/retro68@sha256:96ae710e8c80ac92a90da19598115a572ed6a50143b713ef7444fadc0ea0fef9}"
TC=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake
OUT=build/macos9
VERSION=$(cat VERSION)
rm -rf "$OUT"
mkdir -p "$OUT"
docker run --rm --platform linux/amd64 --network none -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/src" -w /src "$IMAGE" sh -c "
	set -e
	cmake -S macos9 -B $OUT -DCMAKE_TOOLCHAIN_FILE=$TC -DCMAKE_BUILD_TYPE=Release -DPN_VERSION=$VERSION >/dev/null
	cmake --build $OUT
"

ls -l "$OUT"/ParlorNetPlay.bin
