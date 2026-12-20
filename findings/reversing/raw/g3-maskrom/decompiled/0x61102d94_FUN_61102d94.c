/* FUN_61102d94 @ 0x61102d94 */

undefined4 FUN_61102d94(int param_1)

{
  uint uVar1;
  undefined4 uVar2;
  undefined4 uVar3;
  int iVar4;
  int local_30;
  undefined4 local_2c [6];
  
  local_30 = 0;
  uVar1 = FUN_61100070();
  if (uVar1 < 6) {
    if (uVar1 < 2) {
      if (uVar1 != 1) {
        return 0xffffffff;
      }
      FUN_61103148(&local_30,local_2c);
    }
    else {
      FUN_61100054(&local_30,local_2c);
    }
    if (local_30 != 0) {
      for (iVar4 = 0; iVar4 != uVar1 * 4; iVar4 = iVar4 + 4) {
        uVar2 = *(undefined4 *)((int)local_2c + iVar4);
        if (param_1 == 0) {
          uVar3 = 0;
        }
        else {
          FUN_61102d40(local_30,uVar2,0);
          if ((local_30 != 0) && (*(int *)(local_30 + 0xc) != 0)) {
            (**(code **)(*(int *)(local_30 + 0xc) + 0xc))
                      (local_30,*(undefined4 *)((int)local_2c + iVar4),DAT_61102e10);
          }
          uVar2 = *(undefined4 *)((int)local_2c + iVar4);
          uVar3 = 1;
        }
        FUN_61102d40(local_30,uVar2,uVar3);
      }
      return 0;
    }
  }
  return 0xffffffff;
}

