/* FUN_61102ce8 @ 0x61102ce8 */

int FUN_61102ce8(uint param_1,uint param_2)

{
  uint *puVar1;
  undefined4 uVar2;
  uint *puVar3;
  int iVar4;
  
  uVar2 = DAT_61102d38;
  puVar1 = DAT_61102d34;
  if (0x3f < param_1) {
    return -1;
  }
  *DAT_61102d34 = *DAT_61102d34 | 2;
  iVar4 = FUN_61102cb8(uVar2,4,4);
  puVar3 = DAT_61102d3c;
  uVar2 = DAT_61102d38;
  if (iVar4 == 0) {
    *DAT_61102d3c = param_1;
    puVar3[1] = param_2;
    *puVar1 = *puVar1 | 1;
    iVar4 = FUN_61102cb8(uVar2,1,1);
  }
  *DAT_61102d34 = *DAT_61102d34 & 0xfffffffd;
  return iVar4;
}

