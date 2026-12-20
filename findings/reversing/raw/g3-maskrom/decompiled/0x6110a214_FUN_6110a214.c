/* FUN_6110a214 @ 0x6110a214 */

void FUN_6110a214(int *param_1,uint *param_2,int param_3,uint *param_4)

{
  ulonglong uVar1;
  uint *puVar2;
  int iVar3;
  uint uVar4;
  int iVar5;
  uint uVar6;
  uint *puVar7;
  uint uVar8;
  uint uVar9;
  undefined8 local_60;
  
  for (iVar5 = 0; iVar5 < *param_1; iVar5 = iVar5 + 1) {
    param_2[iVar5] = 0;
  }
  for (iVar5 = 0; iVar5 < *param_1; iVar5 = iVar5 + 1) {
    uVar9 = *(uint *)(param_3 + iVar5 * 4);
    uVar1 = (ulonglong)*param_4 * (ulonglong)uVar9 + (ulonglong)*param_2;
    uVar8 = (uint)(uVar1 >> 0x20);
    uVar6 = (int)uVar1 * param_1[1];
    local_60 = (ulonglong)(uint)param_1[2] * (ulonglong)uVar6 + (uVar1 & 0xffffffff);
    puVar2 = param_2;
    puVar7 = param_4;
    for (iVar3 = 1; iVar3 < *param_1; iVar3 = iVar3 + 1) {
      uVar4 = puVar2[1];
      puVar7 = puVar7 + 1;
      uVar1 = (ulonglong)uVar9 * (ulonglong)*puVar7 +
              (ulonglong)CONCAT14(CARRY4(uVar8,uVar4),uVar8 + uVar4);
      uVar8 = (uint)(uVar1 >> 0x20);
      local_60 = (ulonglong)uVar6 * (ulonglong)(uint)param_1[iVar3 + 2] + (uVar1 & 0xffffffff) +
                 (ulonglong)local_60._4_4_;
      *puVar2 = (uint)local_60;
      puVar2 = puVar2 + 1;
    }
    param_2[iVar3 + 0x3fffffff] = local_60._4_4_ + uVar8;
    if (CARRY4(local_60._4_4_,uVar8)) {
      FUN_6110a1e4(param_1,param_2);
    }
  }
  return;
}

