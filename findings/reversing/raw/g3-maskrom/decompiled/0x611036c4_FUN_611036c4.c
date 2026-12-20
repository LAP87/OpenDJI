/* FUN_611036c4 @ 0x611036c4 */

undefined4 FUN_611036c4(undefined4 param_1,int param_2,undefined4 param_3)

{
  int iVar1;
  int local_c;
  undefined4 uStack_8;
  
  local_c = param_2;
  uStack_8 = param_3;
  iVar1 = FUN_6110018c();
  if (iVar1 != 0) {
    local_c = 0;
    iVar1 = FUN_6110acf4(&local_c);
    if (iVar1 != 0) {
      FUN_611070e8(0xffffffff,DAT_61103718,iVar1);
      return 0xf3;
    }
    if (local_c == 1) {
      return 0xf1;
    }
    FUN_611070e8(0,DAT_6110371c,0,local_c,param_1);
    if (local_c == 3) {
      iVar1 = FUN_6110019c();
      if (iVar1 == 0) {
        return 0xf1;
      }
      return 0xf2;
    }
  }
  return 0xf0;
}

