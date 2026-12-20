/* FUN_6110aa44 @ 0x6110aa44 */

int FUN_6110aa44(int param_1,undefined4 param_2)

{
  undefined4 uVar1;
  uint uVar2;
  int iVar3;
  int iVar4;
  int iVar5;
  bool bVar6;
  undefined1 auStack_1e [2];
  
  iVar5 = *(int *)(param_1 + 0xc);
  uVar2 = *(uint *)(param_1 + 8);
  iVar4 = param_1 + 0x10;
  iVar3 = param_1;
  FUN_6110a8b8(param_1,DAT_6110aad0,1,uVar2,param_1,param_2);
  while ((*(uint *)(param_1 + 8) & 0x3f) != 0x38) {
    FUN_6110a8b8(param_1,DAT_6110aad4,1,0,iVar3,param_2);
  }
  iVar3 = 0x38;
  do {
    FUN_6110c188(uVar2 << 3,iVar5 << 3 | uVar2 >> 0x1d,iVar3);
    FUN_6110a8b8(param_1,auStack_1e + -3,1);
    bVar6 = iVar3 != 0;
    iVar3 = iVar3 + -8;
  } while (bVar6);
  iVar3 = 0;
  do {
    uVar1 = *(undefined4 *)(param_1 + iVar3 + 0x50);
    *(char *)(iVar4 + iVar3) = (char)((uint)uVar1 >> 0x18);
    iVar5 = iVar4 + iVar3;
    iVar3 = iVar3 + 4;
    *(char *)(iVar5 + 1) = (char)((uint)uVar1 >> 0x10);
    *(char *)(iVar5 + 2) = (char)((uint)uVar1 >> 8);
    *(char *)(iVar5 + 3) = (char)uVar1;
  } while (iVar3 != 0x20);
  return iVar4;
}

