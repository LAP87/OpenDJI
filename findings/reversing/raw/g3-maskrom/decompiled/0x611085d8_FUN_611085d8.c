/* FUN_611085d8 @ 0x611085d8 */

undefined4 FUN_611085d8(int param_1,uint param_2)

{
  uint uVar1;
  int iVar2;
  undefined4 uVar3;
  undefined4 local_10;
  undefined4 local_c;
  
  local_10 = *DAT_61108640;
  local_c = DAT_61108640[1];
  if (param_2 < 0xc0) {
    FUN_61107540(DAT_61108644);
    return 0xffffffff;
  }
  uVar1 = FUN_611036c4();
  if (uVar1 == 0xf0) {
    iVar2 = FUN_61109468(&local_10,param_1 + 0x28,4);
    if (iVar2 == 0) {
      return 0;
    }
    uVar3 = DAT_61108648;
  }
  else {
    if ((uVar1 < 0xf0) || (0xf2 < uVar1)) {
      FUN_61107540(DAT_61108650);
      return 0;
    }
    iVar2 = FUN_61109468(&local_c,param_1 + 0x28,4);
    if (iVar2 == 0) {
      return 0;
    }
    uVar3 = DAT_6110864c;
  }
  FUN_61107540(uVar3);
  return 0xfffffffe;
}

