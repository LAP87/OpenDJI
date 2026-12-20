/* FUN_61104280 @ 0x61104280 */

int FUN_61104280(int *param_1,undefined4 param_2)

{
  int iVar1;
  int iVar2;
  int iVar3;
  char *pcVar4;
  int iVar5;
  
  if (param_1 == (int *)0x0) {
    return -1;
  }
  iVar1 = FUN_61103e8c();
  if (iVar1 == 0) {
    FUN_611070e8(1,DAT_6110437c);
    return -4;
  }
  iVar3 = *param_1;
  iVar1 = param_1[3];
  iVar5 = *(int *)(iVar3 + 0xc);
  if (iVar1 == 0) {
    FUN_611070e8(0xffffffff,DAT_61104380);
    iVar1 = 0;
  }
  else {
    iVar2 = FUN_61108730(iVar1,0x20);
    if (iVar2 == 0) {
      FUN_611070e8(0xffffffff,DAT_61104384);
      return -0x17;
    }
    pcVar4 = (char *)(iVar3 + iVar5);
    iVar3 = 0;
    do {
      iVar5 = FUN_61103a90(pcVar4);
      if (iVar5 < 0) {
        thunk_FUN_6110c008(iVar2);
        return -5;
      }
      if (-1 < *pcVar4) {
        FUN_611095a6(iVar2 + iVar3 * 0x20,pcVar4 + 8);
        iVar3 = iVar3 + 1;
      }
      iVar1 = iVar1 + -1;
      pcVar4 = pcVar4 + iVar5;
    } while (iVar1 != 0);
    iVar1 = 0;
    while (iVar1 != iVar3) {
      iVar5 = FUN_61104220(param_1,param_2,iVar2 + iVar3 * 0x20 + -0x20 + iVar1 * -0x20);
      iVar1 = iVar1 + 1;
      if (iVar5 < 0) {
        thunk_FUN_6110c008(iVar2);
        return iVar5;
      }
    }
    iVar1 = FUN_61103f14(param_1,param_2);
    if (-1 < iVar1) {
      iVar1 = FUN_61103f14(param_1,param_2);
      thunk_FUN_6110c008(iVar2);
      return iVar1;
    }
    thunk_FUN_6110c008(iVar2);
  }
  return iVar1;
}

