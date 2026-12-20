/* FUN_61103e40 @ 0x61103e40 */

undefined4 FUN_61103e40(int *param_1,int param_2)

{
  int iVar1;
  int iVar2;
  
  if ((param_1 == (int *)0x0) || (param_2 == 0)) {
    return 0xffffffff;
  }
  iVar1 = FUN_61103de0();
  if ((iVar1 == 0) || (iVar2 = FUN_61103a90(), iVar2 < 0)) {
    return 0xfffffff0;
  }
  FUN_61109488(iVar1,iVar1 + iVar2,(*param_1 - (iVar1 + iVar2)) + param_1[4]);
  param_1[4] = param_1[4] - iVar2;
  param_1[3] = param_1[3] + -1;
  FUN_61103a18(param_1);
  return 0;
}

