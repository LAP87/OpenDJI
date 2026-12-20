/* FUN_61102590 @ 0x61102590 */

void FUN_61102590(void)

{
  undefined4 *puVar1;
  undefined4 *puVar2;
  undefined4 uVar3;
  int iVar4;
  uint uVar5;
  
  uVar3 = DAT_611025a8;
  *DAT_611025a4 = 0;
  iVar4 = DAT_611025ac;
  *(int *)(DAT_611025ac + 4) = DAT_611025ac;
  *(int *)iVar4 = iVar4;
  *DAT_61101258 = uVar3;
  puVar1 = DAT_61101260;
  *DAT_6110125c = 0;
  *DAT_61101264 = 1;
  puVar2 = DAT_6110126c;
  uVar5 = *DAT_61101268;
  *puVar1 = 1000;
  puVar1[1] = 0;
  puVar2[1] = uVar5 / 1000 - 1;
  puVar2[2] = 0;
  *puVar2 = 7;
  return;
}

