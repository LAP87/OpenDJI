/* FUN_61103a90 @ 0x61103a90 */

uint FUN_61103a90(int param_1)

{
  if (param_1 == 0) {
    return 0xffffffff;
  }
  return *(int *)(param_1 + 4) + 0x2bU & 0xfffffffc;
}

