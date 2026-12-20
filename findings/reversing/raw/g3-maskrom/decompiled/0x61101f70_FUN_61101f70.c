/* FUN_61101f70 @ 0x61101f70 */

bool FUN_61101f70(void)

{
  int iVar1;
  int iVar2;
  
  iVar2 = *DAT_61101f90;
  if ((*(uint *)(iVar2 + 0x20) & 0x18) == 0) {
    iVar1 = *(int *)(iVar2 + 0x1c) + -1;
    *(int *)(iVar2 + 0x1c) = iVar1;
    return iVar1 < 1;
  }
  return false;
}

