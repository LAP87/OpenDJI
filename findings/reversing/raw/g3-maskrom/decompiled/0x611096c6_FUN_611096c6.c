/* FUN_611096c6 @ 0x611096c6 */

int FUN_611096c6(int param_1,undefined4 param_2)

{
  int iVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  
  iVar1 = FUN_61109622(param_2);
  if (iVar1 == 0) {
    return param_1;
  }
  iVar2 = FUN_61109622(param_1);
  param_1 = param_1 + iVar2;
  do {
    iVar4 = param_1 - iVar2;
    if (iVar2 < iVar1) {
      return 0;
    }
    iVar2 = iVar2 + -1;
    iVar3 = FUN_61109468(iVar4,param_2,iVar1);
  } while (iVar3 != 0);
  return iVar4;
}

