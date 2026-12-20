/* FUN_61109488 @ 0x61109488 */

void FUN_61109488(uint param_1,uint param_2,uint param_3)

{
  undefined4 *puVar1;
  int iVar2;
  uint uVar3;
  undefined4 *puVar4;
  uint uVar5;
  int iVar6;
  undefined4 *puVar7;
  undefined4 *puVar8;
  bool bVar9;
  
  if ((param_3 != 0) && (param_1 != param_2)) {
    if ((int)param_1 < (int)param_2) {
      if (((param_1 | param_2) & 3) != 0) {
        if ((((param_1 ^ param_2) & 3) == 0) && (3 < param_3)) {
          uVar5 = 4 - (param_1 & 3);
        }
        else {
          uVar5 = param_3;
        }
        param_3 = param_3 - uVar5;
        for (iVar2 = 0; 0 < (int)(uVar5 - iVar2); iVar2 = iVar2 + 1) {
          *(undefined1 *)(param_1 + iVar2) = *(undefined1 *)(param_2 + iVar2);
        }
        uVar5 = uVar5 & ~((int)uVar5 >> 0x1f);
        param_1 = param_1 + uVar5;
        param_2 = param_2 + uVar5;
      }
      for (uVar5 = 0; uVar5 != param_3 >> 2; uVar5 = uVar5 + 1) {
        *(undefined4 *)(param_1 + uVar5 * 4) = *(undefined4 *)(param_2 + uVar5 * 4);
      }
      for (uVar3 = 0; uVar3 != (param_3 & 3); uVar3 = uVar3 + 1) {
        *(undefined1 *)(param_1 + uVar5 * 4 + uVar3) = *(undefined1 *)(param_2 + uVar5 * 4 + uVar3);
      }
      return;
    }
    puVar4 = (undefined4 *)(param_1 + param_3);
    puVar1 = (undefined4 *)(param_2 + param_3);
    if ((((uint)puVar4 | (uint)puVar1) & 3) != 0) {
      if (((((uint)puVar4 ^ (uint)puVar1) & 3) == 0) && (4 < param_3)) {
        uVar5 = (uint)puVar4 & 3;
      }
      else {
        uVar5 = param_3;
      }
      param_3 = param_3 - uVar5;
      for (uVar3 = uVar5; 0 < (int)uVar3; uVar3 = uVar3 - 1) {
        *(undefined1 *)((int)puVar4 + uVar3 + -uVar5 + -1) =
             *(undefined1 *)((int)puVar1 + uVar3 + -uVar5 + -1);
      }
      iVar2 = -(uVar5 & ~((int)uVar5 >> 0x1f));
      puVar4 = (undefined4 *)((int)puVar4 + iVar2);
      puVar1 = (undefined4 *)((int)puVar1 + iVar2);
    }
    puVar7 = puVar1;
    puVar8 = puVar4;
    for (uVar5 = param_3 >> 2; uVar5 != 0; uVar5 = uVar5 - 1) {
      puVar7 = puVar7 + -1;
      puVar8 = puVar8 + -1;
      *puVar8 = *puVar7;
    }
    iVar6 = (param_3 >> 2) * -4;
    param_3 = param_3 & 3;
    iVar2 = -param_3;
    while (bVar9 = param_3 != 0, param_3 = param_3 - 1, bVar9) {
      *(undefined1 *)((int)puVar4 + param_3 + iVar2 + iVar6) =
           *(undefined1 *)((int)puVar1 + param_3 + iVar2 + iVar6);
    }
  }
  return;
}

