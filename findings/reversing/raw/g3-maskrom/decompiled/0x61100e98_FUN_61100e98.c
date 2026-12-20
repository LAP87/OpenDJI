/* FUN_61100e98 @ 0x61100e98 */

void FUN_61100e98(int param_1)

{
  uint uVar1;
  
  uVar1 = *(int *)(param_1 + 0x38) + *(int *)(param_1 + 0x34) & 0xfffffff8;
  *(undefined4 *)(uVar1 - 4) = DAT_61100eb4;
  *(uint *)(param_1 + 0x2c) = uVar1 - 0x24;
  *(undefined1 *)(param_1 + 0x30) = 0;
  return;
}

