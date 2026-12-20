/* FUN_61102144 @ 0x61102144 */

int FUN_61102144(undefined4 *param_1,undefined4 *param_2,undefined4 param_3)

{
  undefined4 *puVar1;
  int iVar2;
  undefined4 *local_24;
  undefined4 uStack_20;
  
  puVar1 = DAT_611021d4;
  local_24 = param_2;
  uStack_20 = param_3;
  FUN_61101d18(&local_24);
  *puVar1 = 1;
  if ((param_1[8] & 1) == 0) {
    if ((param_1[6] == 5) || (iVar2 = FUN_611020dc(param_1 + 0x12,param_3), -1 < iVar2)) {
      if (param_2 != (undefined4 *)0x0) {
        *param_2 = param_1[0x11];
      }
      FUN_61101c30(param_1 + 1);
      *param_1 = 0;
      *puVar1 = 0;
      FUN_61101d10(local_24);
      if (((int)(param_1[8] << 0x1e) < 0) && (param_1[0xd] != 0)) {
        thunk_FUN_6110c008();
      }
      iVar2 = 0;
      if ((param_1[8] & 4) != 0) {
        thunk_FUN_6110c008(param_1);
        iVar2 = 0;
      }
    }
    else {
      *puVar1 = 0;
      FUN_61101d10(local_24);
    }
  }
  else {
    *puVar1 = 0;
    FUN_61101d10(local_24);
    iVar2 = -0x22;
  }
  return iVar2;
}

