/* FUN_61107ca8 @ 0x61107ca8 */

bool FUN_61107ca8(int param_1,undefined4 param_2,undefined4 param_3,undefined4 param_4,int param_5)

{
  int iVar1;
  
  if (param_5 != 1) {
    if (param_5 == 2) {
      param_1 = param_1 + 0x40000;
    }
    else if (param_5 == 0) {
      param_1 = param_1 + 0x80000;
    }
  }
  iVar1 = FUN_611035d0(param_4,param_3,param_1,0);
  return iVar1 != 0;
}

