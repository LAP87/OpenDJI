/* FUN_61105d08 @ 0x61105d08 */

void FUN_61105d08(int *param_1)

{
  uint *puVar1;
  
  puVar1 = (uint *)(*param_1 + 0xc200);
  *puVar1 = *puVar1 & 0xffffffef;
  *puVar1 = *puVar1 | 0x80000000;
  FUN_611025bc(0x32);
  *(uint *)(*param_1 + 0xc200) = *(uint *)(*param_1 + 0xc200) & 0x7fffffff;
  FUN_611025bc(600);
  return;
}

