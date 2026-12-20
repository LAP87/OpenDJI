/* FUN_61105ba8 @ 0x61105ba8 */

void FUN_61105ba8(int *param_1)

{
  int iVar1;
  
  iVar1 = *param_1;
  *(uint *)(iVar1 + 0xc704) = *(uint *)(iVar1 + 0xc704) | 0x40000000;
  do {
  } while (*(int *)(iVar1 + 0xc704) << 1 < 0);
  return;
}

