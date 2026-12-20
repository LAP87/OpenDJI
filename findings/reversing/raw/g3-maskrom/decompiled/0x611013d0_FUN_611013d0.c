/* FUN_611013d0 @ 0x611013d0 */

void FUN_611013d0(uint param_1,int param_2)

{
  int iVar1;
  uint *puVar2;
  
  if (0x1b < param_1 - 4) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  puVar2 = *(uint **)(DAT_6110141c + (param_1 & 0xfffffffc));
  iVar1 = (param_1 & 3) << 3;
  *puVar2 = param_2 << iVar1 | *puVar2 & ~(0xff << iVar1);
  return;
}

