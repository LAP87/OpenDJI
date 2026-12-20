/* FUN_61100074 @ 0x61100074 */

undefined4 FUN_61100074(int param_1,int param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  uint uVar2;
  uint uVar3;
  
  uVar2 = (uint)*(ushort *)(param_2 + param_1 + -2);
  uVar3 = 0x3692;
  iVar1 = param_1 + 1;
  while (iVar1 + 1 != param_2 + param_1) {
    uVar3 = (uint)*(ushort *)(DAT_611000b4 + ((*(byte *)(iVar1 + -1) ^ uVar3) & 0xff) * 2) ^
            uVar3 >> 8;
    iVar1 = iVar1 + 1;
  }
  if (uVar3 == uVar2) {
    return 0;
  }
  FUN_611070e8(0xffffffff,DAT_611000b8,uVar2,uVar3,param_4);
  return 0xffffffff;
}

