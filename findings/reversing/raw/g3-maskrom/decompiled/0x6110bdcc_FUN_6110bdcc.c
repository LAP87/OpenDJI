/* FUN_6110bdcc @ 0x6110bdcc */

undefined4 FUN_6110bdcc(int param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  
  iVar1 = DAT_6110be08;
  if (*(int *)(param_1 + 0x10) == DAT_6110be00) {
    *(undefined2 *)(DAT_6110be08 + 6) = *(undefined2 *)(param_1 + 0x26);
    *(undefined1 *)(iVar1 + 0xc) = *(undefined1 *)(param_1 + 0x2c);
    *(undefined1 *)(iVar1 + 0xd) = *(undefined1 *)(param_1 + 0x2d);
    *(undefined4 *)(iVar1 + 8) = *(undefined4 *)(param_1 + 0x28);
    return 0;
  }
  FUN_611070e8(0xffffffff,DAT_6110be04,DAT_6110be00,*(int *)(param_1 + 0x10),param_4);
  return 0xffffffff;
}

