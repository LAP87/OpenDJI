/* thunk_FUN_61106a54 @ 0x6110879c */

int thunk_FUN_61106a54(undefined4 *param_1)

{
  int iVar1;
  int iVar2;
  
  iVar1 = DAT_61106a78;
  iVar2 = *(int *)(DAT_61106a78 + 0x30);
  if (iVar2 == 0) {
    *param_1 = 0x1000;
    iVar1 = FUN_61106a34(1,0xffffffff);
    return iVar1;
  }
  *param_1 = *(undefined4 *)(DAT_61106a78 + 0x34);
  *(undefined4 *)(iVar1 + 0x30) = 0;
  *(undefined4 *)(iVar1 + 0x34) = 0;
  return iVar2;
}

