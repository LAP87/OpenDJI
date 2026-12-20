/* FUN_61105b24 @ 0x61105b24 */

void FUN_61105b24(int *param_1,undefined4 param_2)

{
  int iVar1;
  int iVar2;
  
  iVar2 = *param_1;
  if (*(int *)(iVar2 + 0xc714) << 0x15 < 0) {
    *(undefined4 *)(iVar2 + 0xc710) = param_2;
    *(uint *)(iVar2 + 0xc714) = *(uint *)(iVar2 + 0xc714) & 0xffffff00 | 2;
    do {
      iVar1 = *(int *)(iVar2 + 0xc714) << 0x15;
    } while (-1 < iVar1);
    if ((*(uint *)(iVar2 + 0xc714) & 0xf000) == 0) {
      return;
    }
    FUN_611070e8(0xffffffff,DAT_61105b8c,iVar1,*(uint *)(iVar2 + 0xc714),param_1,param_2);
  }
                    /* WARNING: Subroutine does not return */
  FUN_61107094();
}

