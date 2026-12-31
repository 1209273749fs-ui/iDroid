#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds scanout-probe for Android (arm64) and for this machine, without the NDK: it needs three
# libraries' names alone. clang, lld and the Vulkan headers. build.sh OUTDIR
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
out=${1:?where to}
mkdir -p "$out/gen"
flags=(-std=c11 -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-missing-braces -I "$out/gen")
clang "${flags[@]}" "$here/scanout-probe.c" -ldl -o "$out/scanout-probe-host"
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
  "$here/scanout-probe.c" "$out/gen/start.c" -L "$out/gen" -lc -ldl -o "$out/scanout-probe"
rm -r "$out/gen"
