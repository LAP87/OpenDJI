/* FUN_611056f4 @ 0x611056f4 */

/* WARNING: Removing unreachable block (ram,0x61101468) */
/* WARNING: Removing unreachable block (ram,0x6110144a) */
/* WARNING: Removing unreachable block (ram,0x6110143c) */
/* WARNING: Removing unreachable block (ram,0x6110145a) */
/* WARNING: Removing unreachable block (ram,0x61101452) */
/* WARNING: Removing unreachable block (ram,0x61101426) */

undefined4 FUN_611056f4(int param_1)

{
  int iVar1;
  
  FUN_61105ba8();
  FUN_61105d9c(param_1);
  FUN_61105d42(param_1);
  FUN_61105bde(param_1);
  FUN_61105cfe(param_1,0x47);
  FUN_61105b04(param_1,0,0);
  *(undefined1 *)(param_1 + 8) = 0;
  *(undefined4 *)(param_1 + 0xc) = 0;
  *(undefined1 *)(param_1 + 0x1c) = 0;
  *(undefined4 *)(param_1 + 0x10) = 0;
  *(undefined4 *)(param_1 + 0x244) = 0;
  *(undefined2 *)(param_1 + 0x14) = 0x200;
  *(undefined4 *)(param_1 + 0x18) = 0;
  *(undefined1 *)(param_1 + 0x1d) = 0;
  *(undefined1 *)(param_1 + 0x16) = 0;
  *(undefined4 *)(param_1 + 0x224) = 1;
  iVar1 = FUN_6110870c(0x10,0x10);
  *(int *)(param_1 + 0x220) = iVar1;
  if (iVar1 != 0) {
    *(undefined4 *)(param_1 + 0x228) = 0;
    *(undefined4 *)(param_1 + 0x22c) = 0;
    *(undefined1 *)(param_1 + 0x248) = 0;
    *(undefined4 *)(param_1 + 0x24c) = 1;
    *(undefined1 *)(param_1 + 0x25c) = 1;
    *(undefined4 *)(param_1 + 0x250) = 0;
    *(undefined4 *)(param_1 + 0x484) = 0;
    *(undefined2 *)(param_1 + 0x254) = 0x200;
    *(undefined4 *)(param_1 + 600) = 0;
    *(undefined1 *)(param_1 + 0x25d) = 0;
    *(undefined1 *)(param_1 + 0x256) = 0;
    *(undefined4 *)(param_1 + 0x464) = 1;
    iVar1 = FUN_6110870c(0x10,0x10);
    *(int *)(param_1 + 0x460) = iVar1;
    if (iVar1 != 0) {
      *(undefined4 *)(param_1 + 0x468) = 0;
      *(undefined4 *)(param_1 + 0x46c) = 0;
      FUN_611047d4(param_1,0);
      FUN_611047d4(param_1,1);
      FUN_61104b30(param_1);
      *DAT_611014a0 = 0x100;
      return 0;
    }
  }
                    /* WARNING: Subroutine does not return */
  FUN_61107094();
}

