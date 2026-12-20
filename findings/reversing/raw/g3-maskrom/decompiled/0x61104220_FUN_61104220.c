/* FUN_61104220 @ 0x61104220 */

undefined4 FUN_61104220(int param_1,undefined4 param_2,int param_3)

{
  int iVar1;
  undefined4 uVar2;
  byte local_40 [2];
  short local_3e;
  undefined1 auStack_38 [36];
  
  if ((param_1 == 0) || (param_3 == 0)) {
    uVar2 = 0xffffffff;
  }
  else {
    local_40[0] = local_40[0] & 0x80 | 1;
    local_3e = FUN_61109622(param_3);
    local_3e = local_3e + 1;
    FUN_611095a6(auStack_38,param_3);
    iVar1 = FUN_61103e8c(param_1,param_2);
    if (iVar1 == 0) {
      FUN_611070e8(1,DAT_6110427c);
      uVar2 = 0xfffffffc;
    }
    else {
      FUN_61103e40(param_1,local_40);
      uVar2 = 0;
    }
  }
  return uVar2;
}

