/* FUN_6110455c @ 0x6110455c */

void FUN_6110455c(int param_1)

{
  int iVar1;
  int iVar2;
  
  iVar1 = DAT_6110464c;
  FUN_611070e8(0xffffffff,DAT_61104648);
  FUN_611070e8(0xffffffff,DAT_61104650,*(undefined4 *)(param_1 + 4));
  FUN_611070e8(0xffffffff,DAT_61104658,*(int *)(param_1 + 0x1214),
               *(undefined4 *)(DAT_61104654 + *(int *)(param_1 + 0x1214) * 4));
  iVar2 = 0;
  do {
    FUN_611070e8(0xffffffff,DAT_61104648);
    FUN_611070e8(0xffffffff,DAT_6110465c,iVar2);
    FUN_611070e8(0xffffffff,DAT_61104660,*(undefined1 *)(param_1 + 0x1c));
    FUN_611070e8(0xffffffff,DAT_61104664,*(undefined1 *)(param_1 + 8));
    FUN_611070e8(0xffffffff,DAT_61104668,*(undefined4 *)(param_1 + 0xc));
    FUN_611070e8(0xffffffff,DAT_6110466c,*(undefined4 *)(param_1 + 0x10));
    FUN_611070e8(0xffffffff,DAT_61104670,*(undefined1 *)(param_1 + 0x21e));
    FUN_611070e8(0xffffffff,DAT_61104674,*(undefined4 *)(param_1 + 0x228));
    FUN_611070e8(0xffffffff,DAT_61104678,*(undefined4 *)(param_1 + 0x22c));
    FUN_611070e8(0xffffffff,DAT_6110467c,*(int *)(param_1 + 0x244),
                 *(undefined4 *)(iVar1 + *(int *)(param_1 + 0x244) * 4));
    FUN_611070e8(0xffffffff,DAT_61104680,*(undefined4 *)(param_1 + 0x234),
                 *(undefined4 *)(param_1 + 0x238));
    iVar2 = iVar2 + 1;
    FUN_611070e8(0xffffffff,DAT_61104648);
    param_1 = param_1 + 0x240;
  } while (iVar2 != 8);
  FUN_611070e8(0xffffffff,DAT_61104648);
  return;
}

