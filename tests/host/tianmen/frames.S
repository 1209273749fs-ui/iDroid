// SPDX-License-Identifier: GPL-3.0-or-later
// Self-contained Darwin arm64 test. Parent creates one private page in
// its disposable guest root. Two slots, one-byte ready and release sequences.
.text
    adr x0, path
    mov x1, #2              // O_RDWR, no creation
    mov x2, #0
    mov x16, #5
    svc #0x80
    b.cs failed
    mov x4, x0
    mov x0, #0
    mov x1, #16384
    mov x2, #3              // read/write
    mov x3, #1              // MAP_SHARED
    mov x5, #0
    mov x16, #197
    svc #0x80
    b.cs failed
    mov x19, x0
    // Immutable RGBA layer colors after the two 1 KiB slots.
    mov w8, #0x0503
    movk w8, #0xff09, lsl #16
    str w8, [x19, #2048]
    mov w8, #0x3120
    movk w8, #0xff42, lsl #16
    str w8, [x19, #2052]
    mov w8, #0xe280
    movk w8, #0xffcf, lsl #16
    str w8, [x19, #2056]
    mov w20, #0
    mov w21, #0
    sub sp, sp, #16
frame:
    and x0, x20, #1
    add x0, x19, x0, lsl #10
    mov w1, #0
pixel:
    and w2, w1, #31
    lsl w2, w2, #3
    ubfx w3, w1, #5, #3
    orr w2, w2, w3, lsl #13
    orr w2, w2, w20, lsl #20
    orr w2, w2, #0xff000000
    str w2, [x0, x1, lsl #2]
    add w1, w1, #1
    cmp w1, #256
    b.ne pixel
    dmb ish
    strb w20, [sp]
    mov x0, #1
    mov x1, sp
    mov x2, #1
    mov x16, #4
    svc #0x80
    b.cs failed
    cmp x0, #1
    b.ne failed
    add w20, w20, #1
    cmp w20, #1
    b.eq frame              // second slot can fill while first is being read
release:
    mov x0, #0
    mov x1, sp
    mov x2, #1
    mov x16, #3
    svc #0x80
    b.cs failed
    cmp x0, #1
    b.ne failed
    ldrb w5, [sp]
    cmp w5, w21
    b.ne failed
    dmb ish
    add w21, w21, #1
    cmp w20, #16
    b.lo frame
    cmp w21, #16
    b.lo release
    add sp, sp, #16
    mov x0, #91
    b finish
failed:
    mov x0, #92
finish:
    mov x16, #1
    svc #0x80
path:
    .asciz "/frames"
