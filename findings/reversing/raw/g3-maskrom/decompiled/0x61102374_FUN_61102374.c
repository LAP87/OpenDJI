/* FUN_61102374 @ 0x61102374 */

undefined4 FUN_61102374(int param_1,undefined4 param_2)

{
  if (*(int *)(param_1 + 0x18) == 3) {
    FUN_61101c30(param_1 + 0xc);
    *(int *)(*(int *)(param_1 + 0x24) + 0xc) = *(int *)(*(int *)(param_1 + 0x24) + 0xc) + -1;
    *(undefined4 *)(param_1 + 0x24) = 0;
    *(undefined4 *)(param_1 + 0x18) = 1;
    *(undefined4 *)(param_1 + 0x28) = param_2;
    FUN_61101d64(param_1);
    return 0;
  }
  return 0xfffffff4;
}

