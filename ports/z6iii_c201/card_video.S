.text
.global video_picker_title_native
video_picker_title_native:
sub sp,sp,#0x100
ldr x16,=0x404f499c
br x16
.global video_picker_title_load
video_picker_title_load:
sub w8,w1,#0xf,lsl #12
sub w8,w8,#0x400
cmp w8,#48
b.hs 1f
mov w8,#0x89e
str w8,[sp,#0x30]
1:
b video_ui_title_resource

/* Original first instruction of the guarded My Menu population target. */
.global native_mymenu_stock_populate
native_mymenu_stock_populate:
str x30,[sp,#-32]!
ldr x16,=0x405a4c1c
br x16

.macro c201_save_context
sub sp,sp,#832
stp x0,x1,[sp,#0]
stp x2,x3,[sp,#16]
stp x4,x5,[sp,#32]
stp x6,x7,[sp,#48]
stp x8,x9,[sp,#64]
stp x10,x11,[sp,#80]
stp x12,x13,[sp,#96]
stp x14,x15,[sp,#112]
stp x16,x17,[sp,#128]
stp x18,x19,[sp,#144]
stp x20,x21,[sp,#160]
stp x22,x23,[sp,#176]
stp x24,x25,[sp,#192]
stp x26,x27,[sp,#208]
stp x28,x29,[sp,#224]
str x30,[sp,#240]
mrs x9,nzcv
str x9,[sp,#248]
stp q0,q1,[sp,#256]
stp q2,q3,[sp,#288]
stp q4,q5,[sp,#320]
stp q6,q7,[sp,#352]
stp q8,q9,[sp,#384]
stp q10,q11,[sp,#416]
stp q12,q13,[sp,#448]
stp q14,q15,[sp,#480]
stp q16,q17,[sp,#512]
stp q18,q19,[sp,#544]
stp q20,q21,[sp,#576]
stp q22,q23,[sp,#608]
stp q24,q25,[sp,#640]
stp q26,q27,[sp,#672]
stp q28,q29,[sp,#704]
stp q30,q31,[sp,#736]
mrs x9,fpcr
str x9,[sp,#768]
mrs x9,fpsr
str x9,[sp,#776]
.endm

.macro c201_restore_context
ldr x9,[sp,#768]
msr fpcr,x9
ldr x9,[sp,#776]
msr fpsr,x9
ldp q0,q1,[sp,#256]
ldp q2,q3,[sp,#288]
ldp q4,q5,[sp,#320]
ldp q6,q7,[sp,#352]
ldp q8,q9,[sp,#384]
ldp q10,q11,[sp,#416]
ldp q12,q13,[sp,#448]
ldp q14,q15,[sp,#480]
ldp q16,q17,[sp,#512]
ldp q18,q19,[sp,#544]
ldp q20,q21,[sp,#576]
ldp q22,q23,[sp,#608]
ldp q24,q25,[sp,#640]
ldp q26,q27,[sp,#672]
ldp q28,q29,[sp,#704]
ldp q30,q31,[sp,#736]
ldr x9,[sp,#248]
msr nzcv,x9
ldr x30,[sp,#240]
ldp x0,x1,[sp,#0]
ldp x2,x3,[sp,#16]
ldp x4,x5,[sp,#32]
ldp x6,x7,[sp,#48]
ldp x8,x9,[sp,#64]
ldp x10,x11,[sp,#80]
ldp x12,x13,[sp,#96]
ldp x14,x15,[sp,#112]
ldp x16,x17,[sp,#128]
ldp x18,x19,[sp,#144]
ldp x20,x21,[sp,#160]
ldp x22,x23,[sp,#176]
ldp x24,x25,[sp,#192]
ldp x26,x27,[sp,#208]
ldp x28,x29,[sp,#224]
add sp,sp,#832
.endm

/* Isolated deferred worker. Preserve the stock polling context. */
.global c201_action_trampoline
.hidden c201_action_trampoline
c201_action_trampoline:
c201_save_context
mov x19,sp
bl c201_action_stack
cbz x0,1f
mov sp,x0
bl c201_action_run
mov sp,x19
1:
c201_restore_context
nop
ldr x16,=0x40327688
br x16

.section .text.c201_ble_tap,"ax",%progbits
.global c201_ble_tap
.hidden c201_ble_tap
c201_ble_tap:
c201_save_context
bl c201_ble_capture
c201_restore_context
/* x16 is the AAPCS64 interprocedural scratch register. Keep the original
 * LR, flags, stack, arguments and BlueSDK's parser state for the tail call. */
movz x16, #0xd2f4
movk x16, #0x411e, lsl #16
br x16

/* Replay the guarded OEM layer-request entry before returning to stock. */
.section .text.native_layer_request,"ax",%progbits
.global native_layer_request
.hidden native_layer_request
native_layer_request:
ldr x8,[x0,#8]
ldr x16,=0x402b39c8
br x16

/* Replay the guarded release picker initializer entry. */
.global release_quick_init_native
release_quick_init_native:
sub sp,sp,#0x80
ldr x16,=0x4046d6a8
br x16

.section .text.og_trace,"ax",%progbits
.macro og_trace_save
sub sp,sp,#80
stp x12,x13,[sp,#0]
stp x14,x15,[sp,#16]
stp x16,x17,[sp,#32]
mrs x12,nzcv
str x12,[sp,#48]
.endm

.macro og_trace_restore
ldr x12,[sp,#48]
msr nzcv,x12
ldp x12,x13,[sp,#0]
ldp x14,x15,[sp,#16]
ldp x16,x17,[sp,#32]
add sp,sp,#80
.endm

.macro og_trace_get_slot fail_label
movz x16,#0xf010
movk x16,#0x165b,lsl #16
movk x16,#0xa,lsl #32
ldr x16,[x16]
cbz x16,\fail_label
add x13,x16,#4
90:
ldaxr w14,[x13]
add w15,w14,#1
stlxr w17,w15,[x13]
cbnz w17,90b
and w15,w14,#0x7f
add x15,x15,#1
lsl x15,x15,#5
add x15,x16,x15
.endm

.macro og_check_fx6k fail_label
movz x16,#0xf020
movk x16,#0x165b,lsl #16
movk x16,#0xa,lsl #32
ldr w17,[x16,#0]
cbz w17,\fail_label
ldr w17,[x16,#8]
cmp w17,#4032
b.ne \fail_label
ldr w17,[x16,#4]
mov w16,#6048
cmp w17,w16
b.ne \fail_label
.endm

.balign 4
// C2.01 plan join, just before x2 is reused for the memcpy length.
// x20 points at the output. Only read the two input words used for
// mode selection. Do not assume that Z8 mode IDs apply to this model.
.global og_trace_plan
.hidden og_trace_plan
og_trace_plan:
og_trace_save
// The photo planner can run ~200 times/s. Keep consecutive changes only.
// Header +12..31 holds mode, subtype, flags, packed geometry and table low
// word. All plan tables share the C2.01 0xa02bcxxxx address prefix.
movz x16,#0xf010
movk x16,#0x165b,lsl #16
movk x16,#0xa,lsl #32
ldr x16,[x16]
cbz x16,1f
ldp w13,w14,[x2]
ldrh w12,[x20,#6]
ldrh w15,[x20,#2]
orr w12,w12,w15,lsl #16
ldr w17,[x16,#12]
cmp w17,w13
ldr w17,[x16,#16]
ccmp w17,w14,#0,eq
ldr w17,[x16,#20]
ccmp w17,w19,#0,eq
ldr w17,[x16,#24]
ccmp w17,w12,#0,eq
ldr w17,[x16,#28]
ccmp w17,w1,#0,eq
b.eq 1f
stp w13,w14,[x16,#12]
stp w19,w12,[x16,#20]
str w1,[x16,#28]
og_trace_get_slot 1f
mov w12,#6
ldp w13,w14,[x2]
stp w12,w13,[x15]
stp w14,w19,[x15,#8]
ldrh w12,[x20,#6]
ldrh w13,[x20,#2]
stp w12,w13,[x15,#16]
str x1,[x15,#24]
1:
og_trace_restore
mov w2,#16
ldr x16,=0x4105d28c
br x16

.global og_observe_frontend
.hidden og_observe_frontend
og_observe_frontend:
og_trace_save
b .Lobserve_frontend

.global og_trace_frontend
.hidden og_trace_frontend
og_trace_frontend:
og_trace_save
mov w12,#6064
cmp w21,w12
b.ne 2f
mov w12,#3432
cmp w20,w12
b.ne 2f
og_check_fx6k 2f
mov w20,#4040
cmp w23,w12
csel w23,w20,w23,eq
ldrh w13,[x19,#6]
cmp w13,w12
b.ne 2f
strh w20,[x19,#6]
2:
.Lobserve_frontend:
cmp w21,#3000
b.lo 1f
movz x16,#0xf010
movk x16,#0x165b,lsl #16
movk x16,#0xa,lsl #32
ldr x16,[x16]
cbz x16,1f
orr w12,w21,w20,lsl #16
ldr w13,[x16,#8]
cmp w12,w13
b.eq 1f
str w12,[x16,#8]
og_trace_get_slot 1f
mov w12,#1
stp w12,w21,[x15,#0]
stp w20,w22,[x15,#8]
ldr w12,[x19,#0]
stp w23,w12,[x15,#16]
ldr w12,[x19,#4]
stp w12,w19,[x15,#24]
1:
og_trace_restore
strh w21,[x19,#8]
ldr x16,=0x4105e284
br x16

.balign 4
.global og_trace_raw_size
.hidden og_trace_raw_size
og_trace_raw_size:
og_trace_save
mov w12,#6060
cmp w8,w12
b.ne 2f
mov w12,#3410
cmp w9,w12
b.ne 2f
og_check_fx6k 2f
mov w9,#4040
2:
og_trace_get_slot 1f
mov w12,#2
str w12,[x15,#0]
stp w8,w9,[x15,#4]
ldr w12,[x0,#0]
ldr w13,[x0,#4]
stp w12,w13,[x15,#12]
ldr w12,[x0,#8]
ldr w13,[x0,#0x14]
ldr w14,[x0,#0x20]
stp w12,w13,[x15,#20]
str w14,[x15,#28]
1:
og_trace_restore
strh w8,[x1]
ldr x16,=0x4105ec30
br x16

.balign 4
.global og_trace_budget
.hidden og_trace_budget
og_trace_budget:
madd x8,x8,x10,x9
og_trace_save
og_trace_get_slot 1f
mov w12,#3
stp w12,w8,[x15,#0]
ldp w12,w13,[x8,#0]
ldp w14,w16,[x8,#8]
stp w12,w13,[x15,#8]
stp w14,w16,[x15,#16]
ldp w12,w13,[x8,#16]
stp w12,w13,[x15,#24]
1:
og_trace_restore
ldr x16,=0x40d22250
br x16

.balign 4
// Read the selected OEM row after the stock call. Record the requested
// preset separately. Never adjust the output height, rate or input buffer.
.global og_observe_codec
.hidden og_observe_codec
og_observe_codec:
stp x29,x30,[sp,#-32]!
str x1,[sp,#24]
ldr x16,=0x402fbe64
blr x16
og_trace_save
ldr x13,[sp,#104]
cbz x13,1f
ldr w12,[x13]
cmp w12,#1
b.ne 1f
og_trace_get_slot 1f
ldr x13,[sp,#104]
mov w12,#7
ldr w14,[x13,#4]
stp w12,w14,[x15]
ldrh w12,[x13,#8]
ldr w14,[x13,#28]
stp w12,w14,[x15,#8]
ldp w12,w14,[x13,#12]
stp w12,w14,[x15,#16]
movz x16,#0xf020
movk x16,#0x165b,lsl #16
movk x16,#0xa,lsl #32
ldar w12,[x16]
ldr w14,[x16,#16]
orr w12,w12,w14,lsl #8
ldr w14,[x16,#12]
orr w12,w12,w14,lsl #16
ldp w13,w14,[x16,#4]
orr w13,w13,w14,lsl #16
stp w12,w13,[x15,#24]
1:
og_trace_restore
ldp x29,x30,[sp],#32
ret

.global og_trace_codec_sel
.hidden og_trace_codec_sel
og_trace_codec_sel:
stp x29,x30,[sp,#-32]!
stp x0,x1,[sp,#16]
ldr x16,=0x402fbe64
blr x16
og_trace_save
ldr x13,[sp,#104]
movz x16,#0xf020
movk x16,#0x165b,lsl #16
movk x16,#0xa,lsl #32
ldr w17,[x16,#0]
cbz w17,2f
ldr w17,[x16,#16]
cmp w17,#1
b.ne 2f
ldr w17,[x16,#4]
cmp w17,#3840
b.ne 2f
ldr w17,[x16,#8]
cmp w17,#2560
b.ne 2f
ldr w12,[x13,#4]
lsr w12,w12,#16
cmp w12,#3840
b.ne 2f
ldr w12,[x13,#8]
cmp w12,#2160
b.ne 2f
mov w12,#2560
str w12,[x13,#8]
ldr w14,[x13,#28]
mov x12,#2560
mul x14,x14,x12
mov x12,#2160
udiv x14,x14,x12
str w14,[x13,#28]
2:
og_trace_get_slot 1f
ldr x12,[sp,#96]
ldr x13,[sp,#104]
mov w14,#4
stp w14,w0,[x15,#0]
ldp w14,w16,[x12,#0]
stp w14,w16,[x15,#8]
ldp w14,w16,[x12,#8]
stp w14,w16,[x15,#16]
ldp w14,w16,[x13,#0]
stp w14,w16,[x15,#24]
og_trace_get_slot 1f
ldr x13,[sp,#104]
mov w14,#5
str w14,[x15,#0]
ldp w12,w14,[x13,#8]
stp w12,w14,[x15,#4]
ldp w12,w14,[x13,#16]
stp w12,w14,[x15,#12]
ldp w12,w14,[x13,#24]
stp w12,w14,[x15,#20]
ldr w12,[x13,#32]
str w12,[x15,#28]
1:
og_trace_restore
ldp x29,x30,[sp],#32
ret

.balign 4
.global og_plan_height
.hidden og_plan_height
og_plan_height:
mov w9,#0xd68
mov x1,#0x8090
sub sp,sp,#32
stp x16,x17,[sp,#0]
mrs x16,nzcv
str x16,[sp,#16]
og_check_fx6k 1f
mov w9,#4040
mov x1,#0x8070
1:
ldr x16,[sp,#16]
msr nzcv,x16
ldp x16,x17,[sp,#0]
add sp,sp,#32
ldr x16,=0x4105d148
br x16

.balign 4
.global og_raw_active
.hidden og_raw_active
og_raw_active:
sub sp,sp,#32
stp x16,x17,[sp,#0]
mrs x16,nzcv
str x16,[sp,#16]
mov w16,#6064
cmp w8,w16
b.ne 1f
mov w16,#3432
cmp w9,w16
b.ne 1f
og_check_fx6k 1f
mov w9,#4040
1:
ldr x16,[sp,#16]
msr nzcv,x16
ldp x16,x17,[sp,#0]
add sp,sp,#32
strh w9,[x1,#2]
ldr x16,=0x4105ebb8
br x16

.balign 4
.global og_budget_override
.hidden og_budget_override
og_budget_override:
sub sp,sp,#48
stp x12,x13,[sp,#0]
stp x16,x17,[sp,#16]
mrs x12,nzcv
str x12,[sp,#32]
mov w12,#6060
movk w12,#3410,lsl #16
cmp w9,w12
b.ne 1f
og_check_fx6k 1f
mov w12,#4040
bfi x9,x12,#16,#16
mov x12,#4040
mul x8,x8,x12
mov x12,#3410
udiv x8,x8,x12
1:
ldr x12,[sp,#32]
msr nzcv,x12
ldp x12,x13,[sp,#0]
ldp x16,x17,[sp,#16]
add sp,sp,#48
stp x9,x10,[x19]
ldr x16,=0x40d2225c
br x16

.balign 4
.global og_nrmt_coded
.hidden og_nrmt_coded
og_nrmt_coded:
mov w1,#0xd52
sub sp,sp,#32
stp x16,x17,[sp,#0]
mrs x16,nzcv
str x16,[sp,#16]
og_check_fx6k 1f
mov w1,#4040
1:
ldr x16,[sp,#16]
msr nzcv,x16
ldp x16,x17,[sp,#0]
add sp,sp,#32
ldr x16,=0x4109f71c
br x16

.balign 4
.global og_nrmt_crop
.hidden og_nrmt_crop
og_nrmt_crop:
mov w20,#0xd4a
mov w21,#0x17a0
mov w1,#0xd52
mov w0,#0x17ac
sub sp,sp,#32
stp x16,x17,[sp,#0]
mrs x16,nzcv
str x16,[sp,#16]
og_check_fx6k 1f
mov w20,#4032
mov w1,#4040
1:
ldr x16,[sp,#16]
msr nzcv,x16
ldp x16,x17,[sp,#0]
add sp,sp,#32
ldr x16,=0x410a0444
br x16

.balign 4
.global og_nctg_height
.hidden og_nctg_height
og_nctg_height:
mov w8,#0xd4a
sub sp,sp,#32
stp x16,x17,[sp,#0]
mrs x16,nzcv
str x16,[sp,#16]
og_check_fx6k 1f
mov w8,#4032
1:
ldr x16,[sp,#16]
msr nzcv,x16
ldp x16,x17,[sp,#0]
add sp,sp,#32
ldr x16,=0x4070702c
br x16
