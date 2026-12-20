/* FUN_61101854 @ 0x61101854 */

undefined4 FUN_61101854(undefined4 *param_1,short *param_2)

{
  if ((param_1 == (undefined4 *)0x0) || (param_2 == (short *)0x0)) {
    return 0xffffffff;
  }
  *param_2 = (short)param_1[1] * 0xe + (short)*param_1;
  return 0;
}

