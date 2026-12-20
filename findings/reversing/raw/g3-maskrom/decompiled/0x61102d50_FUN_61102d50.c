/* FUN_61102d50 @ 0x61102d50 */

void FUN_61102d50(int param_1)

{
  int iVar1;
  uint uVar2;
  
  iVar1 = FUN_61102cb8(DAT_61102d84,1,1);
  if (iVar1 == 0) {
    if (param_1 == 0) {
      uVar2 = *DAT_61102d88 & 0xfffffffe;
    }
    else {
      uVar2 = 1;
    }
    *DAT_61102d88 = uVar2;
    *DAT_61102d8c = *DAT_61102d8c | 8;
    *DAT_61102d90 = 0;
  }
  return;
}

