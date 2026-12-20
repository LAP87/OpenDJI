/* FUN_6110870c @ 0x6110870c */

void FUN_6110870c(undefined4 param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  int extraout_r2;
  
  iVar1 = *(int *)(DAT_6110872c + 4);
  if (iVar1 != DAT_6110872c) {
    FUN_61108668();
    iVar1 = extraout_r2;
  }
  FUN_6110beb8(param_2,param_1,iVar1,param_4);
  return;
}

