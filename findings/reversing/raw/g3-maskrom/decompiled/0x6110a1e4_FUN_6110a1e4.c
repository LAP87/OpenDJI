/* FUN_6110a1e4 @ 0x6110a1e4 */

void FUN_6110a1e4(int *param_1,uint *param_2)

{
  uint uVar1;
  int iVar2;
  uint uVar3;
  int iVar4;
  
  uVar1 = 0;
  iVar2 = 0;
  for (iVar4 = 0; iVar4 < *param_1; iVar4 = iVar4 + 1) {
    uVar3 = uVar1 + *param_2;
    uVar1 = (iVar2 + (uint)CARRY4(uVar1,*param_2)) - (uint)(uVar3 < (uint)param_1[iVar4 + 2]);
    *param_2 = uVar3 - param_1[iVar4 + 2];
    iVar2 = (int)uVar1 >> 0x1f;
    param_2 = param_2 + 1;
  }
  return;
}

