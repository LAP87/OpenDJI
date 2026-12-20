/* FUN_61101e98 @ 0x61101e98 */

void FUN_61101e98(undefined4 param_1,undefined4 param_2,undefined4 param_3)

{
  undefined4 *puVar1;
  int iVar2;
  undefined4 local_14;
  undefined4 uStack_10;
  
  iVar2 = *DAT_61101ed4;
  local_14 = param_2;
  uStack_10 = param_3;
  FUN_61101d18(&local_14);
  puVar1 = DAT_61101ed8;
  *DAT_61101ed8 = 1;
  *(undefined4 *)(iVar2 + 0x18) = 1;
  *(undefined4 *)(iVar2 + 0x1c) = 0;
  if ((*(uint *)(iVar2 + 0x20) & 0x10) == 0) {
    FUN_61101d2c(iVar2);
  }
  FUN_61101c7c();
  *puVar1 = 0;
  FUN_61101d10(local_14);
  return;
}

