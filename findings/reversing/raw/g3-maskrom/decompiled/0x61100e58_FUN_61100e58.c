/* FUN_61100e58 @ 0x61100e58 */

/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

void FUN_61100e58(void)

{
  undefined4 uVar1;
  int extraout_r2;
  int unaff_r4;
  undefined8 uVar2;
  
  _DAT_61116624 = 0;
  enableIRQinterrupts();
  (**(code **)(_DAT_61118480 + 0x3c))(*(undefined4 *)(_DAT_61118480 + 0x40));
  uVar2 = FUN_61102300();
  uVar1 = (undefined4)((ulonglong)uVar2 >> 0x20);
  *(int *)(unaff_r4 + 0x60) = unaff_r4;
  *(undefined4 *)(extraout_r2 + 0x10) = uVar1;
  *(short *)((int)uVar2 + 0x24) = (short)uVar2;
  *(undefined4 *)(extraout_r2 + 0x10) = uVar1;
  return;
}

