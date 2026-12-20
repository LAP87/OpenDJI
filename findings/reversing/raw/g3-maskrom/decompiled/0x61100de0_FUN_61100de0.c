/* FUN_61100de0 @ 0x61100de0 */

/* WARNING: Removing unreachable block (ram,0x61100dec) */
/* WARNING: Removing unreachable block (ram,0x61100dfa) */
/* WARNING: Removing unreachable block (ram,0x61100e00) */
/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

void FUN_61100de0(void)

{
  int extraout_r1;
  int extraout_r2;
  undefined4 *puVar1;
  undefined4 unaff_r5;
  int unaff_r6;
  undefined4 unaff_r7;
  undefined4 unaff_r8;
  undefined4 unaff_r9;
  undefined4 unaff_r10;
  undefined4 unaff_r11;
  int iVar2;
  
  for (puVar1 = (undefined4 *)&DAT_61116440; puVar1 != (undefined4 *)0x61119110; puVar1 = puVar1 + 1
      ) {
    *puVar1 = 0;
  }
  FUN_6110106c();
  *(int *)(extraout_r2 + 0x10) = extraout_r1;
  *(int *)(extraout_r2 + 0x10) = extraout_r1;
  *(undefined1 *)(unaff_r6 + -0x42ef499e) = 0x62;
  *(int *)(extraout_r2 + 0x10) = extraout_r1;
  _DAT_bd10b6a6 = 0xbd10b662;
  *(int *)(extraout_r2 + 0x10) = extraout_r1;
  *(int *)(extraout_r2 + 0x10) = extraout_r1;
  iVar2 = *(int *)(extraout_r1 + 0x2c);
  ClearExclusiveLocal();
  enableIRQinterrupts();
  software_interrupt(0);
  *(undefined4 *)(iVar2 + -4) = 0x61100e17;
  *(undefined4 *)(iVar2 + -8) = unaff_r11;
  *(undefined4 *)(iVar2 + -0xc) = unaff_r10;
  *(undefined4 *)(iVar2 + -0x10) = unaff_r9;
  *(undefined4 *)(iVar2 + -0x14) = unaff_r8;
  *(undefined4 *)(iVar2 + -0x18) = unaff_r7;
  *(int *)(iVar2 + -0x1c) = unaff_r6;
  *(undefined4 *)(iVar2 + -0x20) = unaff_r5;
  *(int *)(iVar2 + -0x24) = iVar2;
  _DAT_bd10b68e = (undefined1 *)(iVar2 + -0x24);
  ClearExclusiveLocal();
  return;
}

