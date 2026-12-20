/* FUN_6110bae4 @ 0x6110bae4 */

int FUN_6110bae4(undefined4 param_1)

{
  int iVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  int iVar5;
  int iVar6;
  
  iVar1 = FUN_61109622();
  iVar5 = *DAT_6110bb2c;
  iVar6 = *DAT_6110bb30;
  iVar3 = 0;
  while( true ) {
    if (iVar3 == iVar5) {
      return -1;
    }
    iVar4 = iVar6 + iVar3 * 0x40;
    iVar2 = FUN_61109622(iVar4);
    if ((iVar1 == iVar2) && (iVar2 = FUN_61109468(param_1,iVar4,iVar1), iVar2 == 0)) break;
    iVar3 = iVar3 + 1;
  }
  return iVar3;
}

