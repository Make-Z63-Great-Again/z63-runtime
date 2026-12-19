.section .text.entry,"ax"
.global recorder
recorder:
    b sample
    b matrix
    b close_writer
    .word 0x564f0131

/* General registers only throughout dispatch and the video module. */
.macro invoke event,writer
    sub sp,sp,#176
    stp x0,x1,[sp]
    stp x2,x3,[sp,#16]
    stp x4,x5,[sp,#32]
    stp x6,x7,[sp,#48]
    stp x8,x9,[sp,#64]
    stp x10,x11,[sp,#80]
    stp x12,x13,[sp,#96]
    stp x14,x15,[sp,#112]
    stp x16,x17,[sp,#128]
    stp x18,x30,[sp,#144]
    mrs x9,nzcv
    str x9,[sp,#160]
    mov x2,x1
    mov x1,\writer
    mov w0,#\event
    bl dispatch
    ldr x9,[sp,#160]
    msr nzcv,x9
    ldp x18,x30,[sp,#144]
    ldp x16,x17,[sp,#128]
    ldp x14,x15,[sp,#112]
    ldp x12,x13,[sp,#96]
    ldp x10,x11,[sp,#80]
    ldp x8,x9,[sp,#64]
    ldp x6,x7,[sp,#48]
    ldp x4,x5,[sp,#32]
    ldp x2,x3,[sp,#16]
    ldp x0,x1,[sp]
    add sp,sp,#176
.endm
sample:
    ldr w8,[x20,#0x55c]
    cbnz w8,1f
    invoke 0,x20
/* Original next instruction overwrites w21 with w3. */
1:  movz x21, #24408
 movk x21, #16590,lsl #16
 br x21
matrix:
    invoke 1,x19
    movz x16, #23648
 movk x16, #16590,lsl #16
 br x16
close_writer:
    invoke 2,x0
    movz x16, #15840
 movk x16, #16591,lsl #16
 br x16
