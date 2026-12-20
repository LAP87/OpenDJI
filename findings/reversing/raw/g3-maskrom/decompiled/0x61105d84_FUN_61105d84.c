/* FUN_61105d84 @ 0x61105d84 */

void FUN_61105d84(int *param_1,int param_2)

{
  *(uint *)(*param_1 + 0xc110) = *(uint *)(*param_1 + 0xc110) & 0xfffff7ff | param_2 << 0xb;
  return;
}

