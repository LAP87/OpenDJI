/* FUN_6110bb50 @ 0x6110bb50 */

undefined8 FUN_6110bb50(int param_1)

{
  if (param_1 == -1) {
    return 0;
  }
  return *(undefined8 *)(*DAT_6110bb68 + param_1 * 0x40 + 0x28);
}

