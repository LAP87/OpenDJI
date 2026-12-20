/* FUN_611074c8 @ 0x611074c8 */

void FUN_611074c8(int param_1,int param_2)

{
  int *piVar1;
  int *piVar2;
  int iVar3;
  
  piVar2 = (int *)FUN_611086ec(0xc);
  piVar1 = DAT_611074e4;
  if (piVar2 != (int *)0x0) {
    piVar2[1] = param_1;
    iVar3 = *piVar1;
    piVar2[2] = param_2;
    *piVar2 = iVar3;
    *piVar1 = (int)piVar2;
  }
  return;
}

