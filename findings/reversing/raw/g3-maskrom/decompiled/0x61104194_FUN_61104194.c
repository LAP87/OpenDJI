/* FUN_61104194 @ 0x61104194 */

int FUN_61104194(int param_1,undefined4 *param_2,int param_3)

{
  int iVar1;
  undefined4 uVar2;
  
  if (((param_1 == 0) || (param_2 == (undefined4 *)0x0)) || (param_3 == 0)) {
    return -1;
  }
  iVar1 = FUN_61109622(param_3);
  iVar1 = FUN_61109468(param_1 + 0x18,param_3,iVar1 + 1);
  if (iVar1 == 0) {
    *param_2 = *(undefined4 *)(param_1 + 0x14);
    return 0;
  }
  iVar1 = FUN_61109630(param_3,DAT_61104218,5);
  if (iVar1 == 0) {
    *param_2 = 0xfffffffe;
  }
  else {
    uVar2 = FUN_6110bae4(param_3);
    *param_2 = uVar2;
  }
  iVar1 = FUN_61109622(param_3);
  FUN_611087a6(param_1 + 0x18,param_3,iVar1 + 1);
  *(undefined4 *)(param_1 + 0x14) = *param_2;
  iVar1 = FUN_61103bf4(param_1,*param_2);
  if (iVar1 < 0) {
    FUN_611070e8(1,DAT_6110421c,iVar1);
  }
  return iVar1;
}

