/* FUN_611043c8 @ 0x611043c8 */

int FUN_611043c8(int param_1)

{
  int iVar1;
  
  if (param_1 < 3) {
    iVar1 = DAT_611043e8 + param_1 * 0x38;
    *(undefined4 *)(DAT_611043e8 + param_1 * 0x38) = *(undefined4 *)(DAT_611043e4 + param_1 * 4);
    return iVar1;
  }
  return 0;
}

