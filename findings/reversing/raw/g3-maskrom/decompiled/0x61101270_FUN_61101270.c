/* FUN_61101270 @ 0x61101270 */

int FUN_61101270(void)

{
  do {
    DataMemoryBarrier(0x1f);
  } while (DAT_611012b4[1] != DAT_611012b4[1] || *DAT_611012b4 != *DAT_611012b4);
  return *DAT_611012b8 * *DAT_611012b4 +
         ((*(uint *)(DAT_611012b0 + 4) & 0xffffff) - *(int *)(DAT_611012b0 + 8)) /
         (uint)(*DAT_611012bc * 1000);
}

