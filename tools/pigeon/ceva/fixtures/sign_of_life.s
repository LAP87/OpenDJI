// sign_of_life.s - clean-room G2/CEVA-X offline kernel artifact (HOST only).
// Writes a magic word and a short incrementing counter to scratch memory,
// then halts.  Layout: pack.  Test scratch: magic at 0x64000, counter at 0x64004.
S.mov #0x1B,modg
SC.mov #0x64000,r0
S.mov #0x5A17C0DE,a1
S.mov #0x0,a2
nop
nop
nop
LS0.st{dw} a1,(r0)+
nop
nop
nop
M0.add a2,#0x1,a2
nop
nop
nop
LS0.st{dw} a2,(r0)+
M0.add a2,#0x1,a2
nop
nop
nop
LS0.st{dw} a2,(r0)
halt
