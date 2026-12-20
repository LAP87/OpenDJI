/* FUN_61101308 @ 0x61101308 */

longlong FUN_61101308(void)

{
  uint uVar1;
  
  do {
    DataMemoryBarrier(0x1f);
    uVar1 = *DAT_61101358;
  } while (DAT_61101358[1] != DAT_61101358[1] || uVar1 != *DAT_61101358);
  return (ulonglong)*DAT_61101360 * (ulonglong)uVar1 +
         CONCAT44(*DAT_61101360 * DAT_61101358[1] + uVar1 * DAT_61101360[1],
                  ((*(uint *)(DAT_61101354 + 4) & 0xffffff) - *(int *)(DAT_61101354 + 8)) /
                  *DAT_6110135c);
}

