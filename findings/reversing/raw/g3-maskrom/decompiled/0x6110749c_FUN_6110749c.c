/* FUN_6110749c @ 0x6110749c */

void FUN_6110749c(int param_1,int param_2)

{
  int *piVar1;
  int *piVar2;
  int iVar3;
  
  piVar2 = (int *)FUN_611086ec(0x10);
  if (piVar2 != (int *)0x0) {
    piVar2[1] = param_1;
    iVar3 = FUN_61109622(param_1);
    piVar1 = DAT_611074c4;
    piVar2[2] = iVar3;
    iVar3 = *piVar1;
    piVar2[3] = param_2;
    *piVar2 = iVar3;
    *piVar1 = (int)piVar2;
  }
  return;
}

