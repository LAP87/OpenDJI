/* FUN_6110ad68 @ 0x6110ad68 */

undefined4 FUN_6110ad68(undefined4 param_1,undefined4 param_2,undefined4 param_3)

{
  int iVar1;
  undefined4 uVar2;
  undefined1 auStack_30 [36];
  
  iVar1 = FUN_6110ac88(auStack_30,0,param_1,param_2,0x11000000,0,0,0);
  if (iVar1 == 0) {
    iVar1 = FUN_61109468(param_3,auStack_30,0x20);
    uVar2 = 0;
    if (iVar1 != 0) {
      uVar2 = 0xffffffff;
    }
  }
  else {
    uVar2 = 0xffffffff;
  }
  return uVar2;
}

