/* FUN_6110940c @ 0x6110940c */

uint FUN_6110940c(undefined4 param_1,uint param_2,undefined4 param_3,undefined4 param_4)

{
  uint uVar1;
  undefined4 uStack_c;
  undefined4 uStack_8;
  
  uStack_c = param_2;
  uStack_8 = param_3;
  uVar1 = FUN_6110c0fe(*DAT_61109414,(int)&uStack_c + 3,1,param_4,DAT_61109414);
  if (0 < (int)uVar1) {
    uVar1 = uStack_c >> 0x18;
  }
  return uVar1;
}

