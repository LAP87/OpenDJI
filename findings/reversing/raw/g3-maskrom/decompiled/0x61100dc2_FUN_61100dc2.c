/* FUN_61100dc2 @ 0x61100dc2 */

/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

void FUN_61100dc2(void)

{
  uint uVar1;
  undefined1 auStack_a8 [128];
  
  FUN_61109434(DAT_61100d6c);
  FUN_61100bdc(auStack_a8 + 0x88);
  uVar1 = *(uint *)(DAT_61100d70 + 0x28) >> 0x10;
  FUN_61109434(DAT_61100d74,uVar1);
  if ((int)(uVar1 << 0x1f) < 0) {
    FUN_61109434(DAT_61100d78);
  }
  if ((int)(uVar1 << 0x1e) < 0) {
    FUN_61109434(DAT_61100d7c);
  }
  if ((int)(uVar1 << 0x1d) < 0) {
    FUN_61109434(_DAT_61100d80);
  }
  if ((int)(uVar1 << 0x1c) < 0) {
    FUN_61109434(_LAB_61100d84);
  }
  if ((int)(uVar1 << 0x17) < 0) {
    FUN_61109434(_LAB_61100d88);
  }
  if ((int)(uVar1 << 0x16) < 0) {
    FUN_61109434(_LAB_61100d8c);
  }
                    /* WARNING: Subroutine does not return */
  FUN_611000e4(0,9);
}

