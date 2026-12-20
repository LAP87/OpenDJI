/* FUN_61102d40 @ 0x61102d40 */

void FUN_61102d40(int param_1)

{
  if ((param_1 != 0) && (*(int *)(param_1 + 0xc) != 0)) {
    (**(code **)(*(int *)(param_1 + 0xc) + 0x10))();
  }
  return;
}

