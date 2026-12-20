/* FUN_61103a18 @ 0x61103a18 */

undefined4 FUN_61103a18(int *param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4)

{
  int iVar1;
  
  if (param_1 != (int *)0x0) {
    iVar1 = *param_1;
    if (*(int *)(iVar1 + 0xc) == 0x24) {
      *(int *)(iVar1 + 0x18) = param_1[3];
      *(int *)(iVar1 + 0x1c) = param_1[4] + -0x24;
      return 0;
    }
    FUN_611070e8(1,DAT_61103a44,*(int *)(iVar1 + 0xc),iVar1,param_4);
  }
  return 0xffffffff;
}

