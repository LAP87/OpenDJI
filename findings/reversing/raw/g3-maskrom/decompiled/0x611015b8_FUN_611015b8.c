/* FUN_611015b8 @ 0x611015b8 */

undefined4 FUN_611015b8(int param_1,uint *param_2,int param_3,int param_4,char param_5)

{
  uint *puVar1;
  int iVar2;
  undefined4 uVar3;
  uint uVar4;
  int iVar5;
  int iVar6;
  uint *puVar7;
  uint uVar8;
  uint uVar9;
  int iVar10;
  uint *puVar11;
  
  if ((param_1 == 0) || (param_4 == 0)) {
    return 0xffffffff;
  }
  if (param_2 != (uint *)0x0) {
    iVar10 = param_1;
    puVar11 = param_2;
    iVar6 = param_3;
    iVar2 = FUN_611014b8();
    puVar1 = DAT_61101734;
    puVar7 = DAT_61101730;
    if (iVar2 == 0) {
      uVar9 = 0;
      for (iVar2 = 0; iVar2 < (int)param_2; iVar2 = iVar2 + 1) {
        uVar4 = (uint)*(byte *)(param_1 + iVar2);
        if (0xc < uVar4) {
          FUN_611070e8(0xffffffff,DAT_6110172c,uVar4,iVar2,iVar10,puVar11,iVar6);
          return 0xffffffff;
        }
        uVar9 = uVar9 | 1 << uVar4 & 0xffffU;
      }
      *DAT_61101730 = *DAT_61101730 | uVar9;
      puVar7[1] = puVar7[1] | 0x1000000 | uVar9;
      puVar7[0x24] = puVar7[0x24] & 0xfffffffd;
      uVar4 = *puVar1;
      if (param_3 == 0) {
        uVar4 = uVar4 & 0xfffffffd;
        iVar2 = 0x708;
      }
      else {
        uVar4 = uVar4 | 2;
        iVar2 = 0x4d0;
      }
      *puVar1 = uVar4;
      uVar4 = DAT_6110175c;
      puVar7 = DAT_61101738;
      *DAT_61101738 = *DAT_61101738 | 5;
      uVar8 = 0;
      puVar7 = puVar7 + -0x23;
      do {
        iVar5 = DAT_61101750;
        if ((int)(*puVar7 << 7) < 0) {
          if (uVar8 < 10000) {
            uVar4 = 0;
            do {
              uVar3 = DAT_61101748;
              if (((int)uVar9 >> (uVar4 & 0xff)) << 0x1f < 0) {
                uVar8 = iVar2 * (*(ushort *)((DAT_61101744 + uVar4) * 2) & 0x3ff) >> 10;
                *(uint *)(iVar5 + uVar4 * 4) = uVar8;
                FUN_611070e8(1,uVar3,uVar4,uVar8,iVar10,puVar11,iVar6);
              }
              uVar4 = uVar4 + 1;
            } while (uVar4 != 0xc);
            *DAT_6110174c = 0x1000000;
            iVar6 = DAT_61101754;
            iVar10 = DAT_61101750;
            if (param_5 == '\0') {
              iVar6 = 0;
              do {
                *(undefined4 *)(param_4 + iVar6 * 4) =
                     *(undefined4 *)(iVar10 + (uint)*(byte *)(param_1 + iVar6) * 4);
                iVar6 = iVar6 + 1;
              } while (iVar6 < (int)param_2);
              return 0;
            }
            iVar2 = 0;
            do {
              uVar9 = *(uint *)(iVar10 + (uint)*(byte *)(param_1 + iVar2) * 4);
              iVar5 = 0;
              while ((uVar9 < *(uint *)(iVar6 + iVar5 * 8) ||
                     (*(uint *)(iVar6 + iVar5 * 8 + 4) < uVar9))) {
                iVar5 = iVar5 + 1;
                if (iVar5 == 0xe) {
                  uVar3 = DAT_61101758;
                  goto LAB_6110171a;
                }
              }
              *(int *)(param_4 + iVar2 * 4) = iVar5;
              iVar2 = iVar2 + 1;
              if ((int)param_2 <= iVar2) {
                return 0;
              }
            } while( true );
          }
          break;
        }
        uVar8 = uVar8 + 1;
        FUN_611025bc(1);
        puVar11 = puVar7;
      } while (uVar8 != uVar4);
      FUN_61109434(DAT_6110173c);
      uVar3 = DAT_61101740;
LAB_6110171a:
      FUN_611070e8(0xffffffff,uVar3);
      return 0xffffffff;
    }
    FUN_611070e8(0xffffffff,DAT_61101728);
  }
  return 0;
}

