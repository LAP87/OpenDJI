/* FUN_611047d4 @ 0x611047d4 */

void FUN_611047d4(int *param_1,uint param_2,undefined4 param_3)

{
  uint uVar1;
  
  if (7 < param_2) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  uVar1 = (uint)*(byte *)(param_1 + param_2 * 0x90 + 7);
  FUN_61105a76(param_1,param_2,0,param_1 + param_2 * 0x90,param_1,param_2,param_3);
  param_1[(param_2 + 1) * 0x90 + 1] = 1;
  FUN_61105a58(param_1,uVar1);
  *(uint *)(*param_1 + 0xc720) = *(uint *)(*param_1 + 0xc720) | 1 << uVar1 & 0xffffffU;
  return;
}

