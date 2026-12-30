#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds gpu-cost for Android (arm64) and for this machine, without the NDK: it needs three
# libraries' names alone. glslc, clang, lld and the Vulkan headers. build.sh OUTDIR
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=${1:?where to}
mkdir -p "$out/gen"
{
  sh() {
    glslc --target-env=vulkan1.2 -O -mfmt=c "${@:3}" "$here/$2" -o - | sed "1s/^/static const uint32_t $1[] = /;\$s/\$/;/"
  }
  sh vert draw.vert
  sh frag_text draw.frag -DFROM=0 -DREADS=0
  sh frag_fetch draw.frag -DFROM=0 -DREADS=0 -DFETCH
  for from in 0 1 2 3 4; do sh frag_c$from draw.frag -DFROM=$from -DREADS=16; done
  for from in 1 3 5; do sh frag_s$from draw.frag -DFROM=$from -DREADS=6; done
  for n in 1 16; do sh frag_t$n draw.frag -DFROM=0 -DREADS=0 -DSAMPLES=$n; done
} > "$out/gen/shaders.h"
flags=(-std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-missing-braces -I "$out/gen")
clang "${flags[@]}" "$here/gpu-cost.c" -ldl -o "$out/gpu-cost-host"
# Bionic's libraries by the symbols used of them.
target=(--target=aarch64-linux-android29 -fPIC -nostdlib -fuse-ld=lld)
echo 'void __libc_init(void){} void printf(void){} void fflush(void){} void _exit(void){} void strcmp(void){} void memcpy(void){} void memset(void){}' > "$out/gen/c.c"
echo 'void dlopen(void){} void dlsym(void){}' > "$out/gen/dl.c"
for lib in c dl; do clang "${target[@]}" -w -shared -Wl,-soname,lib$lib.so "$out/gen/$lib.c" -o "$out/gen/lib$lib.so"; done
cat > "$out/gen/start.c" <<'S'
typedef struct { void (**a)(void), (**b)(void), (**c)(void); } Arrays;
int main(int, char**);
void __libc_init(void*, void (*)(void), int (*)(int, char**), const Arrays*);
static void (*none[2])(void) = {(void (*)(void))-1, 0};
__attribute__((used)) void begin(void* args) {
  Arrays arrays = {none, none, none};
  __libc_init(args, 0, main, &arrays);
}
__asm__(".globl _start\n_start:\n mov x29, #0\n mov x30, #0\n mov x0, sp\n b begin\n");
S
mkdir -p "$out/gen/vulkan-only"; ln -sfn "${VULKAN_INCLUDE:-/usr/include}/vulkan" "$out/gen/vulkan-only/vulkan"; ln -sfn "${VULKAN_INCLUDE:-/usr/include}/vk_video" "$out/gen/vulkan-only/vk_video"
clang "${target[@]}" "${flags[@]}" -ffreestanding -fno-builtin -isystem "$out/gen/vulkan-only" -pie \
  -Wl,-dynamic-linker,/system/bin/linker64 -Wl,-z,max-page-size=16384 -Wl,--hash-style=both \
  "$here/gpu-cost.c" "$out/gen/start.c" -L "$out/gen" -lc -ldl -o "$out/gpu-cost"
rm -r "$out/gen"
