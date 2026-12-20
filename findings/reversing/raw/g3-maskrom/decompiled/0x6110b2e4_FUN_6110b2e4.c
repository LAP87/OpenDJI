/* FUN_6110b2e4 @ 0x6110b2e4 */

undefined4 FUN_6110b2e4(undefined4 *param_1,undefined4 *param_2)

{
  uint uVar1;
  int iVar2;
  int iVar3;
  bool bVar4;
  
  if (param_1 == (undefined4 *)0x0) goto LAB_6110b31c;
  uVar1 = param_1[7];
  if ((param_1[4] & 1) == 0) {
    if (*(char *)(param_1 + 3) == '\x02') {
      if (uVar1 != 800) goto LAB_6110b31c;
      bVar4 = param_1[1] == 0xc00;
      goto LAB_6110b30c;
    }
    if ((0x20 < uVar1) || (param_1[1] != uVar1 * 8)) goto LAB_6110b31c;
  }
  else {
    bVar4 = uVar1 == 4;
LAB_6110b30c:
    if (!bVar4) {
LAB_6110b31c:
      FUN_61109434(DAT_6110b38c,*param_1);
      return 0xffffffff;
    }
  }
  iVar2 = 0;
  if (*(char *)(param_1 + 3) == '\x02') {
    do {
      iVar3 = DAT_6110b398 + iVar2;
      if (*(int *)(iVar2 + DAT_6110b398) == 0) goto LAB_6110b358;
      iVar2 = iVar2 + 0x340;
    } while (iVar2 != 0x1a00);
  }
  else {
    do {
      iVar3 = DAT_6110b390 + iVar2;
      if (*(int *)(iVar2 + DAT_6110b390) == 0) goto LAB_6110b358;
      iVar2 = iVar2 + 0x40;
    } while (iVar2 != 0x200);
  }
LAB_6110b35a:
  FUN_61109434(DAT_6110b394,*param_1);
  return 0xfffffffe;
LAB_6110b358:
  if (iVar3 != 0) {
    if (param_2 == (undefined4 *)0x0) {
      iVar2 = uVar1 + 0x20;
    }
    else {
      FUN_611087a6(iVar3,param_1,0x20);
      iVar2 = param_1[7];
      iVar3 = iVar3 + 0x20;
      param_1 = param_2;
    }
    FUN_611087a6(iVar3,param_1,iVar2);
    return 0;
  }
  goto LAB_6110b35a;
}

