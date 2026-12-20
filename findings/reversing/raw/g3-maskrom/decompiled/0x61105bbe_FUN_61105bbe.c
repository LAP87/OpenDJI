/* FUN_61105bbe @ 0x61105bbe */

void FUN_61105bbe(int *param_1,int param_2)

{
  *(uint *)(*param_1 + 0xc704) = *(uint *)(*param_1 + 0xc704) & 0x7fffffff | param_2 << 0x1f;
  return;
}

