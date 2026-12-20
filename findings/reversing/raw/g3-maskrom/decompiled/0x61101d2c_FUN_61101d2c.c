/* FUN_61101d2c @ 0x61101d2c */

void FUN_61101d2c(int param_1)

{
  int iVar1;
  uint uVar2;
  int iVar3;
  
  iVar1 = DAT_61101d5c;
  uVar2 = *(uint *)(param_1 + 0x14);
  iVar3 = DAT_61101d5c + uVar2 * 8;
  *(undefined4 *)(param_1 + 0xc) = *(undefined4 *)(DAT_61101d5c + uVar2 * 8);
  *(int *)(param_1 + 0x10) = iVar3;
  *(int *)(*(int *)(iVar1 + uVar2 * 8) + 4) = param_1 + 0xc;
  *(int *)(iVar1 + uVar2 * 8) = param_1 + 0xc;
  *DAT_61101d60 = *DAT_61101d60 | 1 << (uVar2 & 0xff);
  return;
}

