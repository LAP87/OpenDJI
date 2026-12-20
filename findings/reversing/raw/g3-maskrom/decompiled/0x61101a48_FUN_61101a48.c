/* FUN_61101a48 @ 0x61101a48 */

void FUN_61101a48(undefined4 *param_1,undefined1 param_2,undefined4 param_3)

{
  undefined4 uVar1;
  undefined4 uVar2;
  
  uVar1 = DAT_61101a64;
  param_1[2] = param_3;
  uVar2 = DAT_61101a68;
  param_1[4] = param_1 + 4;
  param_1[5] = param_1 + 4;
  *param_1 = uVar1;
  *(undefined1 *)(param_1 + 1) = param_2;
  param_1[3] = uVar2;
  param_1[6] = 0;
  return;
}

