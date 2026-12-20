/* FUN_6110bb34 @ 0x6110bb34 */

undefined8 FUN_6110bb34(int param_1)

{
  if (param_1 == -1) {
    return 0;
  }
  return *(undefined8 *)(*DAT_6110bb4c + param_1 * 0x40 + 0x38);
}

