/* FUN_61105b94 @ 0x61105b94 */

void FUN_61105b94(int *param_1,int param_2)

{
  *(uint *)(*param_1 + 0xc700) = *(uint *)(*param_1 + 0xc700) & 0xfffffc07 | param_2 << 3;
  return;
}

