/* thunk_FUN_6110c008 @ 0x61106834 */

void thunk_FUN_6110c008(int param_1)

{
  if (param_1 == 0) {
    return;
  }
  *(undefined4 *)(*(int *)(param_1 + -8) + 8) = *(undefined4 *)(param_1 + -4);
  FUN_6110be30();
  return;
}

