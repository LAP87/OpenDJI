/* FUN_61105bf8 @ 0x61105bf8 */

undefined4 FUN_61105bf8(int *param_1,uint *param_2,undefined4 param_3)

{
  ushort uVar1;
  short sVar2;
  uint uVar3;
  uint uVar4;
  int iVar5;
  int iVar6;
  int *piVar7;
  
  uVar4 = *(uint *)(*param_1 + 0xc40c) & 0xffff;
  if (uVar4 == 0) {
    return 0;
  }
  if (3 < uVar4) {
    iVar6 = param_1[0x482];
    piVar7 = param_1;
    FUN_61100bda(iVar6 + (uint)*(ushort *)(param_1 + 0x484) * 4,4,param_3,uVar4,param_1,param_2,
                 param_3);
    uVar1 = *(ushort *)(param_1 + 0x484);
    uVar4 = *(uint *)(iVar6 + (uint)uVar1 * 4);
    if ((uint)*(ushort *)((int)param_1 + 0x120e) == (uint)uVar1) {
      sVar2 = 0;
    }
    else {
      sVar2 = uVar1 + 1;
    }
    *param_2 = uVar4;
    *(short *)(param_1 + 0x484) = sVar2;
    uVar3 = (uVar4 & 0xfff) >> 8;
    if (uVar3 != 0xb) {
      if ((uVar3 != 0xc) || (-1 < (int)(uVar4 << 0x1f))) {
        return 4;
      }
      FUN_61100bda(iVar6 + (uint)*(ushort *)(param_1 + 0x484) * 4,4,0xc,uVar4,piVar7);
      uVar4 = (uint)*(ushort *)(param_1 + 0x484);
      param_2[1] = *(uint *)(iVar6 + uVar4 * 4);
      if (*(ushort *)(param_1 + 0x483) == uVar4) {
        iVar5 = 0;
      }
      else {
        iVar5 = uVar4 + 1;
      }
      *(short *)(param_1 + 0x484) = (short)iVar5;
      FUN_61100bda(iVar6 + (uint)*(ushort *)(param_1 + 0x484) * 4,4,
                   (uint)*(ushort *)(param_1 + 0x483),iVar5,piVar7);
      uVar1 = *(ushort *)(param_1 + 0x484);
      param_2[1] = *(uint *)(iVar6 + (uint)uVar1 * 4);
      if ((uint)*(ushort *)(param_1 + 0x483) == (uint)uVar1) {
        sVar2 = 0;
      }
      else {
        sVar2 = uVar1 + 1;
      }
      *(short *)(param_1 + 0x484) = sVar2;
      return 0xc;
    }
    FUN_611070e8(0xffffffff,DAT_61105ccc);
  }
                    /* WARNING: Subroutine does not return */
  FUN_61107094();
}

