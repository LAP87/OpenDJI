/* FUN_6110a09c @ 0x6110a09c */

void FUN_6110a09c(int param_1,int param_2,uint param_3,undefined4 param_4,int param_5,int param_6)

{
  uint uVar1;
  uint uVar2;
  int iVar3;
  uint uVar4;
  int iVar5;
  int iVar6;
  byte local_38 [20];
  
  if (param_6 == 0) {
    uVar4 = param_3;
    while( true ) {
      iVar6 = (param_1 + param_3) - uVar4;
      iVar5 = (param_2 + param_3) - uVar4;
      if (uVar4 < 0x10) break;
      FUN_611087a6(local_38,iVar6,0x10);
      FUN_61109d40(iVar6,iVar5,param_4);
      iVar6 = 0;
      do {
        *(byte *)(iVar5 + iVar6) = *(byte *)(iVar5 + iVar6) ^ *(byte *)(param_5 + iVar6);
        iVar6 = iVar6 + 1;
      } while (iVar6 != 0x10);
      FUN_611087a6(param_5,local_38);
      uVar4 = uVar4 - 0x10;
    }
    if ((param_3 & 0xf) == 0) {
      return;
    }
    FUN_611087a6(local_38,param_1 + (param_3 & 0xfffffff0),0x10);
    FUN_61109d40(local_38,local_38,param_4);
    uVar4 = 0;
    do {
      *(byte *)(param_2 + (param_3 & 0xfffffff0) + uVar4) =
           local_38[uVar4] ^ *(byte *)(param_5 + uVar4);
      uVar4 = uVar4 + 1;
    } while (uVar4 != (param_3 & 0xf));
  }
  else {
    uVar4 = param_3;
    while( true ) {
      iVar5 = (param_2 + param_3) - uVar4;
      if (uVar4 < 0x10) break;
      iVar6 = 0;
      do {
        iVar3 = iVar6 + 1;
        local_38[iVar6] =
             *(byte *)(((param_1 + param_3) - uVar4) + iVar6) ^ *(byte *)(param_5 + iVar6);
        iVar6 = iVar3;
      } while (iVar3 != 0x10);
      FUN_611099cc(local_38,iVar5,param_4);
      FUN_611087a6(param_5,iVar5,0x10);
      uVar4 = uVar4 - 0x10;
    }
    uVar4 = param_3 & 0xf;
    if (uVar4 == 0) {
      return;
    }
    uVar1 = 0;
    do {
      uVar2 = uVar1 + 1;
      local_38[uVar1] =
           *(byte *)(param_1 + (param_3 & 0xfffffff0) + uVar1) ^ *(byte *)(param_5 + uVar1);
      uVar1 = uVar2;
    } while (uVar2 != uVar4);
    do {
      local_38[uVar4] = *(byte *)(param_5 + uVar4);
      uVar4 = uVar4 + 1;
    } while (uVar4 != 0x10);
    FUN_611099cc(local_38,local_38,param_4);
    FUN_611087a6(param_2 + (param_3 & 0xfffffff0),local_38,0x10);
  }
  FUN_611087a6(param_5,local_38,0x10);
  return;
}

