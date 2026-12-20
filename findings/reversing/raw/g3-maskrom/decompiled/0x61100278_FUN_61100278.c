/* FUN_61100278 @ 0x61100278 */

undefined1 FUN_61100278(void)

{
  if ((*DAT_61100290 & 0x7f) < 0x41) {
    return *(undefined1 *)(DAT_61100294 + (*DAT_61100290 & 0x7f));
  }
  return 0;
}

