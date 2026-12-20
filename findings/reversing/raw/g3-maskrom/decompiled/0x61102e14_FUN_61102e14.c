/* FUN_61102e14 @ 0x61102e14 */

undefined4 FUN_61102e14(undefined4 param_1,undefined4 param_2)

{
  int iVar1;
  undefined4 uVar2;
  
  iVar1 = FUN_61102c88(1);
  if (iVar1 != 0) {
    return 0xffffffff;
  }
  FUN_611025bc(10000);
  uVar2 = 0;
  if (*DAT_61102e4c == '\0') {
    uVar2 = FUN_61102ce8(param_1,param_2);
  }
  FUN_61102c88(0);
  return uVar2;
}

