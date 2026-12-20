/* FUN_611059e0 @ 0x611059e0 */

void FUN_611059e0(undefined4 *param_1,int param_2)

{
  undefined4 local_1c [2];
  uint local_14;
  uint local_10;
  uint local_c;
  
  local_10 = param_1[param_2 * 0x90 + 0x88];
  local_14 = local_10 & 0xf;
  if (local_14 != 0) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  local_1c[0] = 6;
  local_c = local_14;
  FUN_61105938(*param_1,param_2,local_1c);
  return;
}

