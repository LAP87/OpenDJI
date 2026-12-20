/* FUN_61101d64 @ 0x61101d64 */

void FUN_61101d64(int param_1)

{
  uint uVar1;
  int iVar2;
  undefined4 uVar3;
  
  uVar1 = *(uint *)(param_1 + 0x14);
  iVar2 = DAT_61101d90 + uVar1 * 8;
  uVar3 = *(undefined4 *)(iVar2 + 4);
  *(int *)(param_1 + 0xc) = iVar2;
  *(undefined4 *)(param_1 + 0x10) = uVar3;
  **(int **)(iVar2 + 4) = param_1 + 0xc;
  *(int *)(iVar2 + 4) = param_1 + 0xc;
  *DAT_61101d94 = *DAT_61101d94 | 1 << (uVar1 & 0xff);
  return;
}

