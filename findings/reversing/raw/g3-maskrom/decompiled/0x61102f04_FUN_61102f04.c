/* FUN_61102f04 @ 0x61102f04 */

undefined4 FUN_61102f04(int *param_1,undefined4 param_2,int param_3)

{
  undefined4 uVar1;
  int extraout_r2;
  int iVar2;
  int extraout_r3;
  int iVar3;
  int iVar4;
  int iVar5;
  int *piVar6;
  int iVar7;
  int local_1c;
  
  iVar4 = 0;
  local_1c = 0;
  if (*param_1 == 0x5a5a5a5a) {
    iVar3 = param_1[1];
    iVar2 = param_1[3];
    iVar5 = (param_1[2] + 1) - iVar3;
    if (iVar2 == 0) {
      iVar4 = 0;
      piVar6 = param_1;
      iVar7 = param_3;
      for (iVar2 = 0; iVar2 != iVar5; iVar2 = iVar2 + 1) {
        local_1c = param_1[iVar2 + 4];
        iVar4 = FUN_61102c90(iVar2 + iVar3);
        if (iVar4 != 0) {
          return 0xfffffffe;
        }
        param_3 = extraout_r2;
        iVar4 = extraout_r3;
      }
      for (iVar2 = 0; iVar2 != iVar5; iVar2 = iVar2 + 1) {
        FUN_61102c98(iVar2 + iVar3,&local_1c,param_3,iVar4,piVar6,param_2,iVar7);
        iVar4 = param_1[iVar2 + 4];
        if (local_1c != iVar4) {
          return 0xfffffffd;
        }
        param_3 = local_1c;
      }
    }
    else if (iVar2 == 1) {
      FUN_61102ca0(0);
      for (; iVar4 != iVar5; iVar4 = iVar4 + 1) {
        FUN_61102c98(iVar4 + iVar3,&local_1c);
        FUN_611070e8(1,DAT_61102fcc,iVar4 + iVar3,local_1c);
      }
    }
    else {
      piVar6 = param_1;
      iVar7 = param_3;
      if (iVar2 == 2) {
        for (; iVar4 != iVar5; iVar4 = iVar4 + 1) {
          FUN_61102c98(iVar4 + iVar3,&local_1c,param_3,iVar2,piVar6,param_2,iVar7);
          iVar2 = param_1[iVar4 + 4];
          if (local_1c != iVar2) {
            FUN_611070e8(0xffffffff,DAT_61102fd0,iVar4 + iVar3,iVar2,local_1c);
            return 0xfffffffd;
          }
          param_3 = local_1c;
        }
      }
    }
    uVar1 = 0;
  }
  else {
    uVar1 = 0xffffffff;
  }
  return uVar1;
}

