/* FUN_61101380 @ 0x61101380 */

void FUN_61101380(uint param_1,undefined4 param_2)

{
  int iVar1;
  int iVar2;
  int iVar3;
  
  iVar1 = DAT_611013cc;
  if (0x1f < param_1) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  if (*DAT_611013c8 != DAT_611013cc) {
    iVar3 = *DAT_611013c8;
    iVar2 = 0;
    do {
      *(undefined4 *)(iVar1 + iVar2) = *(undefined4 *)(iVar2 + iVar3);
      iVar2 = iVar2 + 4;
    } while (iVar2 != 0x80);
    *DAT_611013c8 = iVar1;
  }
  *(undefined4 *)(iVar1 + param_1 * 4) = param_2;
  return;
}

