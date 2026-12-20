/* FUN_611087a6 @ 0x611087a6 */

undefined4 * FUN_611087a6(undefined4 *param_1,undefined4 *param_2,uint param_3)

{
  bool bVar1;
  undefined4 *puVar2;
  undefined4 *puVar3;
  undefined4 *puVar4;
  uint uVar5;
  int iVar6;
  int iVar7;
  uint uVar8;
  undefined4 uVar9;
  
  if ((param_3 != 0) && (param_1 != param_2)) {
    puVar3 = param_1;
    if (0xf < (int)param_3) {
      if ((((uint)param_1 ^ (uint)param_2) & 7) == 0) {
        puVar2 = param_1;
        if (((uint)param_1 & 7) != 0) {
          iVar6 = 8 - ((uint)param_1 & 7);
          param_3 = param_3 - iVar6;
          puVar4 = param_2;
          do {
            param_2 = (undefined4 *)((int)puVar4 + 1);
            iVar7 = iVar6 + -1;
            puVar2 = (undefined4 *)((int)puVar3 + 1);
            *(undefined1 *)puVar3 = *(undefined1 *)puVar4;
            bVar1 = 0 < iVar6;
            puVar3 = puVar2;
            puVar4 = param_2;
            iVar6 = iVar7;
          } while (iVar7 != 0 && bVar1);
        }
        uVar5 = param_3 >> 3;
        do {
          puVar4 = param_2 + 2;
          uVar9 = param_2[1];
          uVar8 = uVar5 - 1;
          puVar3 = puVar2 + 2;
          *puVar2 = *param_2;
          puVar2[1] = uVar9;
          bVar1 = 0 < (int)uVar5;
          puVar2 = puVar3;
          param_2 = puVar4;
          uVar5 = uVar8;
        } while (uVar8 != 0 && bVar1);
        param_3 = param_3 & 7;
      }
      else {
        puVar2 = param_1;
        if (((uint)param_1 & 3) != 0) {
          iVar6 = 4 - ((uint)param_1 & 3);
          param_3 = param_3 - iVar6;
          puVar4 = param_2;
          do {
            param_2 = (undefined4 *)((int)puVar4 + 1);
            iVar7 = iVar6 + -1;
            puVar2 = (undefined4 *)((int)puVar3 + 1);
            *(undefined1 *)puVar3 = *(undefined1 *)puVar4;
            bVar1 = 0 < iVar6;
            puVar3 = puVar2;
            puVar4 = param_2;
            iVar6 = iVar7;
          } while (iVar7 != 0 && bVar1);
        }
        uVar5 = param_3 >> 2;
        do {
          puVar4 = param_2 + 1;
          uVar8 = uVar5 - 1;
          puVar3 = puVar2 + 1;
          *puVar2 = *param_2;
          bVar1 = 0 < (int)uVar5;
          puVar2 = puVar3;
          param_2 = puVar4;
          uVar5 = uVar8;
        } while (uVar8 != 0 && bVar1);
        param_3 = param_3 & 3;
      }
      param_2 = puVar4;
      if (param_3 == 0) {
        return param_1;
      }
    }
    do {
      uVar5 = param_3 - 1;
      *(undefined1 *)puVar3 = *(undefined1 *)param_2;
      bVar1 = 0 < (int)param_3;
      puVar3 = (undefined4 *)((int)puVar3 + 1);
      param_2 = (undefined4 *)((int)param_2 + 1);
      param_3 = uVar5;
    } while (uVar5 != 0 && bVar1);
  }
  return param_1;
}

