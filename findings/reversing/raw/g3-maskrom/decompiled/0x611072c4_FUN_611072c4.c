/* FUN_611072c4 @ 0x611072c4 */

int FUN_611072c4(int param_1,int param_2)

{
  int *piVar1;
  int iVar2;
  undefined4 uVar3;
  int local_20;
  int local_1c;
  undefined4 local_18;
  
  piVar1 = DAT_61107368;
  if ((param_1 == 0) || (param_2 == 0)) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  if (*DAT_61107368 != 3) {
    FUN_61100bd8();
    local_18 = DAT_6110736c;
    local_20 = param_1;
    local_1c = param_2;
    iVar2 = FUN_611066bc(*DAT_61107370,&local_20);
    if (iVar2 < 0) {
      uVar3 = DAT_61107374;
    }
    else {
      FUN_61101a6c(DAT_61107378,0xffffffff);
      if (-1 < *DAT_6110737c) {
        return local_1c;
      }
      uVar3 = DAT_61107380;
    }
    FUN_611070e8(0xffffffff,uVar3);
  }
  uVar3 = DAT_61107384;
  *piVar1 = 3;
  FUN_611070e8(0xffffffff,uVar3,param_2);
  return -1;
}

