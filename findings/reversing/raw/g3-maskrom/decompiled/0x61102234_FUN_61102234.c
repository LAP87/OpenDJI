/* FUN_61102234 @ 0x61102234 */

int FUN_61102234(int param_1,int param_2,undefined4 param_3)

{
  int iVar1;
  int iVar2;
  
  if ((param_2 != 0) && (0 < *(int *)(param_1 + 0xc))) {
    *(undefined4 *)(*DAT_611022a0 + 0x18) = 1;
    FUN_61101d64();
  }
  iVar1 = 0;
  while (((iVar2 = *(int *)(param_1 + 8), iVar2 != param_1 + 4 && (FUN_61101c30(iVar2), iVar2 != 0))
         && (iVar2 != 0xc))) {
    *(int *)(param_1 + 0xc) = *(int *)(param_1 + 0xc) + -1;
    *(undefined4 *)(iVar2 + 0xc) = 1;
    *(undefined4 *)(iVar2 + 0x1c) = param_3;
    *(undefined4 *)(iVar2 + 0x18) = 0;
    FUN_61101d64();
    iVar1 = iVar1 + 1;
  }
  if ((iVar1 != 0) && (param_2 != 0)) {
    FUN_61101c7c();
  }
  return iVar1;
}

