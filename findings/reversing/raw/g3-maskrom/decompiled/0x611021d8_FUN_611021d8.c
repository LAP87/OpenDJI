/* FUN_611021d8 @ 0x611021d8 */

undefined4 FUN_611021d8(int param_1,int param_2,undefined4 param_3)

{
  int iVar1;
  int iVar2;
  
  iVar1 = *(int *)(param_1 + 8);
  iVar2 = *DAT_61102230;
  if (((iVar1 == param_1 + 4) || (FUN_61101c30(iVar1), iVar1 == 0)) || (iVar1 + -0xc == 0)) {
    return 0;
  }
  *(int *)(param_1 + 0xc) = *(int *)(param_1 + 0xc) + -1;
  *(undefined4 *)(iVar1 + 0xc) = 1;
  *(undefined4 *)(iVar1 + 0x1c) = param_3;
  *(undefined4 *)(iVar1 + 0x18) = 0;
  if (param_2 != 0) {
    *(undefined4 *)(iVar2 + 0x18) = 1;
    FUN_61101d64(iVar2);
  }
  FUN_61101d64(iVar1 + -0xc);
  if (param_2 != 0) {
    FUN_61101c7c();
  }
  return 1;
}

