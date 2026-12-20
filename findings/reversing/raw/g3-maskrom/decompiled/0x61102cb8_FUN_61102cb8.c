/* FUN_61102cb8 @ 0x61102cb8 */

undefined4 FUN_61102cb8(uint *param_1,uint param_2,uint param_3)

{
  undefined4 uVar1;
  int iVar2;
  bool bVar3;
  
  iVar2 = DAT_61102ce4;
  do {
    if ((*param_1 & param_2) == param_3) break;
    FUN_611025bc(1);
    bVar3 = iVar2 != 0;
    iVar2 = iVar2 + -1;
  } while (bVar3);
  if (iVar2 < 1) {
    uVar1 = 0xffffffff;
  }
  else {
    uVar1 = 0;
  }
  return uVar1;
}

