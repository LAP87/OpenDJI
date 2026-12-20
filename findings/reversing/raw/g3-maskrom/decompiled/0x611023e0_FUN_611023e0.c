/* FUN_611023e0 @ 0x611023e0 */

void FUN_611023e0(int param_1)

{
  int *piVar1;
  int *piVar2;
  int iVar3;
  
  piVar1 = DAT_6110241c;
  piVar2 = (int *)DAT_6110241c[1];
  while( true ) {
    if (piVar2 == DAT_6110241c) {
      iVar3 = *DAT_6110241c;
      *(int **)(param_1 + 8) = DAT_6110241c;
      *(int *)(param_1 + 4) = iVar3;
      *piVar1 = param_1 + 4;
      *(int *)(iVar3 + 4) = param_1 + 4;
      return;
    }
    if (0 < piVar2[2] - *(int *)(param_1 + 0xc)) break;
    piVar2 = (int *)piVar2[1];
  }
  iVar3 = *piVar2;
  *(int **)(param_1 + 8) = piVar2;
  *(int *)(param_1 + 4) = iVar3;
  *(int *)(*piVar2 + 4) = param_1 + 4;
  *piVar2 = param_1 + 4;
  return;
}

