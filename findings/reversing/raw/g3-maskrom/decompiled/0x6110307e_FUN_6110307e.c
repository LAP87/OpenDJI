/* FUN_6110307e @ 0x6110307e */

void FUN_6110307e(int param_1,uint param_2,int param_3)

{
  uint *puVar1;
  uint uVar2;
  uint uVar3;
  undefined4 unaff_lr;
  
  if (0x1f < param_2) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094(unaff_lr,DAT_61103060,DAT_61103064,0x21,DAT_6110305c,0);
  }
  puVar1 = *(uint **)(DAT_61103068 + param_1 * 4);
  uVar2 = *puVar1;
  uVar3 = 1 << (param_2 & 0xff);
  if (param_3 == 0) {
    uVar3 = uVar2 & ~uVar3;
  }
  else {
    uVar3 = uVar3 | uVar2;
  }
  *puVar1 = uVar3;
  return;
}

