/* FUN_6110a78c @ 0x6110a78c */

undefined4
FUN_6110a78c(undefined4 param_1,uint param_2,undefined4 param_3,int param_4,undefined4 param_5,
            int param_6,int param_7,uint param_8)

{
  uint uVar1;
  int iVar2;
  undefined4 uVar3;
  int iVar4;
  uint uVar5;
  int iVar6;
  undefined1 auStack_b8 [16];
  undefined1 local_a8 [132];
  
  FUN_61108834(local_a8,0,0x80);
  uVar5 = param_8 >> 3;
  if (((param_2 == 0x80) && (param_8 < 0x7f81)) && ((uint)(param_4 + param_6) < 0x7d)) {
    if (param_4 == 0) {
      param_4 = 1;
    }
    else {
      FUN_611087a6(local_a8 + 1,param_3,param_4);
      param_4 = param_4 + 1;
    }
    iVar4 = param_4 + 1;
    local_a8[param_4] = 0;
    if (param_6 != 0) {
      FUN_611087a6(local_a8 + param_4 + 1,param_5,param_6);
      iVar4 = iVar4 + param_6;
    }
    iVar6 = iVar4 + 1;
    local_a8[iVar4] = (char)param_8;
    if (0xff < param_8) {
      local_a8[iVar4 + 1] = (char)(param_8 >> 8);
      iVar6 = iVar4 + 2;
    }
    iVar4 = 0;
    while (iVar4 < (int)(((param_2 - 1) + param_8) / param_2)) {
      local_a8[0] = (undefined1)(iVar4 + 1);
      iVar2 = FUN_6110a594(auStack_b8,local_a8,iVar6,param_1,0x10);
      if (iVar2 != 0) {
        return 0xfffffffe;
      }
      uVar1 = uVar5;
      if (0x10 < uVar5) {
        uVar5 = uVar5 - 0x10;
        uVar1 = 0x10;
      }
      FUN_611087a6(param_7 + iVar4 * 0x10,auStack_b8,uVar1);
      iVar4 = iVar4 + 1;
    }
    uVar3 = 0;
  }
  else {
    uVar3 = 0xffffffff;
  }
  return uVar3;
}

