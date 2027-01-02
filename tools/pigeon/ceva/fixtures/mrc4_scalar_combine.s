// mrc4_scalar_combine.s - clean-room 4-antenna complex int16 combiner (offline artifact).
// Sums 4 complex int16 words per sample using per-antenna complex weights:
//   out = sum_a conj(w_a) * x_a, with x = (Q<<16)|I, w = (Qw<<16)|Iw,
//   real = I*Iw + Q*Qw, imag = Q*Iw - I*Qw.
// Input: weights at 0x63100..0x6310C (4 words), samples at 0x63200 (4 words/sample),
//        output at 0x64000 (1 word/sample), loop count 32.
// Layout: line (reference-simulator safe; each instruction in its own 16-byte line).
S.mov #0x1B,modg
SC.mov #0x63100,r2
SC.mov #0x63200,r0
SC.mov #0x64000,r5
S.mov #0x1F,a0
S.mov #0xFFFF,a10
LS0.ld{dw,u} (r2)+,a1
LS0.ld{dw,u} (r2)+,a2
LS0.ld{dw,u} (r2)+,a3
LS0.ld{dw,u} (r2)+,a4
SQ.mov a0,lci0
SQ.bkrep lci0,last
LS0.ld{dw,u} (r0)+,a8
M0.mpy a8l,a1l,a11
M0.mac a8h,a1h,a11
M0.mpy a8h,a1l,a12
M0.mpy a8l,a1h,a13
M0.sub a12,a13,a12
LS0.ld{dw,u} (r0)+,a8
M0.mac a8l,a2l,a11
M0.mac a8h,a2h,a11
M0.mac a8h,a2l,a12
M0.mpy a8l,a2h,a13
M0.sub a12,a13,a12
LS0.ld{dw,u} (r0)+,a8
M0.mac a8l,a3l,a11
M0.mac a8h,a3h,a11
M0.mac a8h,a3l,a12
M0.mpy a8l,a3h,a13
M0.sub a12,a13,a12
LS0.ld{dw,u} (r0)+,a8
M0.mac a8l,a4l,a11
M0.mac a8h,a4h,a11
M0.mac a8h,a4l,a12
M0.mpy a8l,a4h,a13
M0.sub a12,a13,a12
S.and a10,a11
S.and a10,a12
S.shift{dw,ar} a12,#0x10,a12
S.or a12,a11
last:
LS0.st{dw} a11,(r5)+
nop
nop
halt
