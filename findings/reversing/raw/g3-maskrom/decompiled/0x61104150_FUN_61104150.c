/* FUN_61104150 @ 0x61104150 */

int FUN_61104150(undefined4 param_1,uint param_2,int param_3)

{
  int iVar1;
  int iVar2;
  
  if (param_3 == -2) {
    iVar1 = 0x1000000;
  }
  else {
    iVar1 = FUN_6110bb50(param_3);
  }
  iVar2 = FUN_6110bb34(param_3);
  if (iVar2 == 0) {
    FUN_611070e8(1,DAT_61104190);
  }
  else if (param_2 < 2) {
    if (param_2 == 0) {
      return iVar1;
    }
    return iVar1 + (iVar2 >> 1);
  }
  return -1;
}

