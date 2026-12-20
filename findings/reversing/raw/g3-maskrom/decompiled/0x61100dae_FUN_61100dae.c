/* FUN_61100dae @ 0x61100dae */

void FUN_61100dae(void)

{
  int iVar1;
  undefined1 auStack_a8 [128];
  
  FUN_61109434(DAT_61100ccc);
  FUN_61100bdc(auStack_a8 + 0x88);
  iVar1 = *(int *)(DAT_61100cd0 + 0x28);
  if (iVar1 << 0x1f < 0) {
    FUN_61109434(DAT_61100cd4);
  }
  if (iVar1 << 0x1e < 0) {
    FUN_61109434(DAT_61100cd8);
  }
  if (iVar1 << 0x1c < 0) {
    FUN_61109434(DAT_61100cdc);
  }
  if (iVar1 << 0x1b < 0) {
    FUN_61109434(DAT_61100ce0);
  }
  if (iVar1 << 0x1a < 0) {
    FUN_61109434(DAT_61100ce4);
  }
  if (iVar1 << 0x18 < 0) {
    FUN_61109434(DAT_61100ce8,*(undefined4 *)(DAT_61100cd0 + 0x34));
  }
                    /* WARNING: Subroutine does not return */
  FUN_611000e4(0,9);
}

