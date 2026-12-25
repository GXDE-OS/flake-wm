#!/bin/sh
# SPDX-License-Identifier: GPL-1.0-or-later
set -eu
cd "$(dirname "$0")/.."
build=$(mktemp -d "$PWD/tests/.blur-damage.XXXXXX")
trap 'rm -rf "$build"' EXIT HUP INT TERM
for source in src/effect/shaders/blur*; do
    name=$(basename "$source" | tr . _)
    sh data/scripts/embed.sh "$name" < "$source" > "$build/$name.h"
done
${CC:-cc} -std=c11 -D_GNU_SOURCE -DWLR_USE_UNSTABLE -ffunction-sections -fdata-sections \
    -I"$build" -I. -Iinclude -Ilibs/wlroots/include $(pkg-config --cflags wayland-server pixman-1 json-c epoxy libdrm) \
    ${CFLAGS:-} -UNDEBUG tests/blur-damage.c src/scene/scene.c src/scene/rect.c src/scene/buffer.c \
    libs/wlroots/util/region.c -Wl,--gc-sections $(pkg-config --libs wayland-server pixman-1) -lm -o "$build/test"
timeout 10 "$build/test"
