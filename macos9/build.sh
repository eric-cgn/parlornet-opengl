#!/bin/sh
# Builds ParlorNet Play for Mac OS 9 into build/macos9 with Retro68's GCC for PowerPC, in Docker, from the image that
# the other classic Mac programs of this project are built with, pinned by digest. build/macos9/release has the files to
# hand out: ParlorNetPlay.bin (MacBinary), .hqx (BinHex) and .dsk (an 800K disk image), and SHA256SUMS:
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

# The files to hand out, dated to the commit so that the same source gives the same files: the MacBinary, a BinHex
# of it, and an 800K disk image that holds the program, with their SHA-256 sums.
DAY=$(git log -1 --format=%cd --date=format:%Y-%m-%d 2>/dev/null || date +%Y-%m-%d)
REL="$OUT/release"
rm -rf "$REL"
mkdir -p "$REL"
cp "$OUT/ParlorNetPlay.bin" "$OUT/ParlorNetPlay.dsk" "$REL/"
python3 tools/patcher_dates.py "$DAY" "$REL/ParlorNetPlay.bin" "$REL/ParlorNetPlay.dsk"
python3 tools/binhex4.py "$REL/ParlorNetPlay.bin" "$REL/ParlorNetPlay.hqx"
ls -l "$REL"
(cd "$REL" && python3 -c '
import hashlib, sys
for name in sys.argv[1:]:
    with open(name, "rb") as f:
        print("%s  %s" % (hashlib.sha256(f.read()).hexdigest(), name))
' ParlorNetPlay.hqx ParlorNetPlay.bin ParlorNetPlay.dsk | tee SHA256SUMS)
