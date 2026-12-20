/* FUN_6110d0f2 @ 0x6110d0f2 */

void FUN_6110d0f2(int param_1,undefined4 param_2,int param_3,int param_4)

{
  uint unaff_r4;
  undefined1 unaff_r7;
  code *UNRECOVERED_JUMPTABLE;
  
  *(int *)(param_1 + 0x40) = param_1;
  *(undefined1 *)(param_4 + 1) = unaff_r7;
                    /* WARNING: Could not recover jumptable at 0x6110d102. Too many branches */
                    /* WARNING: Treating indirect jump as call */
  (*UNRECOVERED_JUMPTABLE)
            (param_1,param_2,param_3 + param_1 + (uint)((unaff_r4 & 0x80000000) != 0),unaff_r4 << 1)
  ;
  return;
}

