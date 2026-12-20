/* FUN_6110306c @ 0x6110306c */

void FUN_6110306c(int param_1,uint param_2,int param_3)

{
  int iVar1;
  uint uVar2;
  uint uVar3;
  undefined4 unaff_lr;
  
  if (0x1f < param_2) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094(unaff_lr,DAT_61103014,DAT_61103018,0xb,DAT_61103010,0);
  }
  iVar1 = *(int *)(DAT_6110301c + param_1 * 4);
  uVar2 = *(uint *)(iVar1 + 4);
  uVar3 = 1 << (param_2 & 0xff);
  if (param_3 == 0) {
    uVar3 = uVar2 & ~uVar3;
  }
  else {
    uVar3 = uVar3 | uVar2;
  }
  *(uint *)(iVar1 + 4) = uVar3;
  return;
}

