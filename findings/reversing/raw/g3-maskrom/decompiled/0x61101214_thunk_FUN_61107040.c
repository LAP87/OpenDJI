/* thunk_FUN_61107040 @ 0x61101214 */

void thunk_FUN_61107040(undefined4 param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  undefined4 uVar2;
  int iVar3;
  
  uVar2 = FUN_61108730(0x1c,1,param_3,param_4,param_4);
  iVar3 = DAT_61107080;
  *DAT_6110707c = uVar2;
  FUN_61101b20();
  iVar1 = DAT_61107084;
  for (; iVar3 != iVar1; iVar3 = iVar3 + 0xc) {
    FUN_61107030(iVar3);
  }
  uVar2 = FUN_61108730(1,0x800);
  *DAT_61107088 = uVar2;
  *DAT_6110708c = 0;
  return;
}

