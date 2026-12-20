/* FUN_61103f14 @ 0x61103f14 */

undefined4 FUN_61103f14(int *param_1,undefined4 param_2)

{
  undefined4 uVar1;
  int iVar2;
  uint uVar3;
  int iVar4;
  int iVar5;
  
  if ((param_1 != (int *)0x0) && (iVar4 = *param_1, iVar4 != 0)) {
    *(int *)(iVar4 + 0x14) = *(int *)(iVar4 + 0x14) + 1;
    *(undefined4 *)(iVar4 + 0x10) = 0;
    if (*(int *)(iVar4 + 0xc) != 0x24) {
      FUN_611070e8(1,DAT_61103fcc);
      return 0xffffffef;
    }
    uVar1 = FUN_611025f4(0,iVar4 + 0x24,*(undefined4 *)(iVar4 + 0x1c));
    *(undefined4 *)(iVar4 + 0x20) = uVar1;
    uVar1 = FUN_611025f4(0,iVar4,*(undefined4 *)(iVar4 + 0xc));
    uVar3 = param_1[2];
    *(undefined4 *)(iVar4 + 0x10) = uVar1;
    iVar4 = 1 - uVar3;
    if (1 < uVar3) {
      iVar4 = 0;
    }
    param_1[2] = iVar4;
    iVar4 = FUN_61104150(param_1,iVar4,param_2);
    if (iVar4 != -1) {
      iVar5 = *param_1;
      uVar3 = param_1[4] + 0x1ffU & 0xfffffe00;
      iVar2 = FUN_6110408c(param_1,uVar3,param_2);
      if (iVar2 != 0) {
        return 0xfffffffb;
      }
      iVar4 = FUN_611043a2(iVar4,iVar4 >> 0x1f,uVar3,iVar5);
      if (iVar4 == 0) {
        return 0;
      }
      FUN_611070e8(1,DAT_61103fd0,iVar4);
      return 0xffffffee;
    }
  }
  return 0xffffffff;
}

