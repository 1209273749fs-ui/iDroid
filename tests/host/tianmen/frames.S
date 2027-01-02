// SPDX-License-Identifier: GPL-3.0-or-later
// Self-contained Darwin arm64 test. Parent creates one private page in
// its disposable guest root. Process exit publishes the whole batch.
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
    mov w1, #0
pixel:
    and w2, w1, #31
    lsl w2, w2, #3
    ubfx w3, w1, #5, #3
    orr w2, w2, w3, lsl #13
    lsr w4, w1, #8         // frame number, 0..15
    orr w2, w2, w4, lsl #20
    orr w2, w2, #0xff000000
    str w2, [x0, x1, lsl #2]
    add w1, w1, #1
    cmp w1, #4096
    b.ne pixel
    mov x0, #91
    b finish
failed:
    mov x0, #92
finish:
    mov x16, #1
    svc #0x80
path:
    .asciz "/frames"
