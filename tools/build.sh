#!/bin/sh
# Builds ParlorNet Play for the web into build/web: the core (core/) and the web platform (web/) compiled to
# WebAssembly by Emscripten, from its official image pinned by digest, with the page shell beside them.
#   tools/build.sh
# EMSDK_IMAGE names another image to use instead.
set -eu
cd "$(dirname "$0")/.."
IMAGE="${EMSDK_IMAGE:-emscripten/emsdk:7.0.0@sha256:6bd7aef93408b10bf7b36642cb7c91119b302f720b9ec2d20439f73cf07fe894}"
OUT=build/web
rm -rf "$OUT"
mkdir -p "$OUT"
# The core's drawing calls are OpenGL 1.2.1's, which web/pn_gl.js implements; Emscripten's own GL libraries are
# left out (AUTO_JS_LIBRARIES=0), so the names are ours.
docker run --rm --network none -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:/src" -w /src "$IMAGE" \
  emcc -std=c99 -O2 -Wall -Wextra -Werror -Icore \
    core/*.c web/main.c \
    --js-library web/pn_gl.js --js-library web/pn_web.js \
    -sAUTO_JS_LIBRARIES=0 -sENVIRONMENT=web -sEXPORTED_RUNTIME_METHODS=UTF8ToString -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=33554432 -sSTACK_SIZE=1048576 \
    -sEXPORTED_FUNCTIONS=_main,_malloc,_free,_pn_start,_pn_frame,_pn_timer,_pn_conn_up,_pn_conn_bytes,_pn_conn_down,_pn_pointer,_pn_wheel,_pn_key,_pn_text,_pn_resize,_pn_visible,_pn_route,_pn_cred_submit,_pn_cred_cancel,_pn_cred_stay,_pn_push_state,_pn_push_error,_pn_mirror,_pn_fetched,_pn_test_scene,_pn_stats,_pn_layout,_pn_spots \
    -o "$OUT/play.js"
cp web/index.html web/play.css web/sw.js web/manifest.webmanifest web/icon.svg "$OUT/"
python3 tools/icons.py "$OUT"
ls -l "$OUT"
