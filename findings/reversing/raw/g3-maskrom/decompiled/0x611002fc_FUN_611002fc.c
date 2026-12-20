/* FUN_611002fc @ 0x611002fc */

void FUN_611002fc(ushort *param_1,int param_2,int param_3)

{
  char cVar1;
  char cVar2;
  int iVar3;
  undefined4 uVar4;
  undefined4 uVar5;
  byte bVar6;
  ushort uVar7;
  uint uVar8;
  byte *pbVar9;
  ushort *puVar10;
  uint *puVar11;
  bool bVar12;
  
  uVar8 = (uint)*param_1;
  switch(uVar8 - 0x4a36) {
  case 0:
    uVar8 = (uint)*(byte *)((int)param_1 + 3);
    if (uVar8 == 0x10) {
      puVar10 = *(ushort **)(param_1 + 2);
      uVar7 = param_1[6];
LAB_61100372:
      *puVar10 = uVar7;
      return;
    }
    if (uVar8 == 0x20) {
      puVar11 = *(uint **)(param_1 + 2);
      uVar8 = *(uint *)(param_1 + 6);
LAB_6110037e:
      *puVar11 = uVar8;
      return;
    }
    if (uVar8 == 8) {
      pbVar9 = *(byte **)(param_1 + 2);
      bVar6 = (byte)param_1[6];
LAB_61100364:
      *pbVar9 = bVar6;
      return;
    }
    break;
  case 1:
    uVar8 = (uint)*(byte *)((int)param_1 + 3);
    if (uVar8 == 0x10) {
      puVar10 = *(ushort **)(param_1 + 2);
      uVar7 = *puVar10 | (ushort)*(undefined4 *)(param_1 + 6);
      goto LAB_61100372;
    }
    if (uVar8 == 0x20) {
      puVar11 = *(uint **)(param_1 + 2);
      uVar8 = *(uint *)(param_1 + 6) | *puVar11;
      goto LAB_6110037e;
    }
    if (uVar8 == 8) {
      pbVar9 = *(byte **)(param_1 + 2);
      bVar6 = (byte)param_1[6] | *pbVar9;
      goto LAB_61100364;
    }
    break;
  case 2:
    uVar8 = (uint)*(byte *)((int)param_1 + 3);
    if (uVar8 == 0x10) {
      puVar10 = *(ushort **)(param_1 + 2);
      uVar7 = *puVar10 & ~(ushort)*(undefined4 *)(param_1 + 6);
      goto LAB_61100372;
    }
    if (uVar8 == 0x20) {
      puVar11 = *(uint **)(param_1 + 2);
      uVar8 = *puVar11 & ~*(uint *)(param_1 + 6);
      goto LAB_6110037e;
    }
    if (uVar8 == 8) {
      pbVar9 = *(byte **)(param_1 + 2);
      bVar6 = *pbVar9 & ~(byte)*(undefined4 *)(param_1 + 6);
      goto LAB_61100364;
    }
    break;
  case 3:
    uVar8 = (uint)*(byte *)((int)param_1 + 3);
    if (uVar8 == 0x10) {
      do {
      } while ((param_1[6] & **(ushort **)(param_1 + 2)) == 0);
      return;
    }
    if (uVar8 == 0x20) {
      do {
      } while ((**(uint **)(param_1 + 2) & *(uint *)(param_1 + 6)) == 0);
      return;
    }
    if (uVar8 == 8) {
      do {
      } while ((**(byte **)(param_1 + 2) & (byte)param_1[6]) == 0);
      return;
    }
    break;
  case 4:
    uVar8 = (uint)*(byte *)((int)param_1 + 3);
    if (uVar8 == 0x10) {
      do {
      } while ((param_1[6] & **(ushort **)(param_1 + 2)) != 0);
      return;
    }
    if (uVar8 == 0x20) {
      do {
      } while ((**(uint **)(param_1 + 2) & *(uint *)(param_1 + 6)) != 0);
      return;
    }
    if (uVar8 == 8) {
      do {
      } while ((**(byte **)(param_1 + 2) & (byte)param_1[6]) != 0);
      return;
    }
    break;
  default:
    uVar5 = 0xffffffff;
    uVar4 = DAT_61100520;
    goto LAB_611004fa;
  case 9:
    FUN_611070e8(1,DAT_6110050c,*(undefined4 *)(param_1 + 2),*(undefined4 *)(param_1 + 6),param_3,
                 param_2,param_3);
    iVar3 = FUN_6110b248(*(int *)(param_1 + 2),*(int *)(param_1 + 6) + *(int *)(param_1 + 2),
                         DAT_61100510);
    if (iVar3 != 0) {
      return;
    }
    uVar4 = *(undefined4 *)(param_1 + 2);
LAB_611004e8:
    FUN_611087a6(uVar4,param_3,*(undefined4 *)(param_1 + 6));
    return;
  case 10:
    iVar3 = *(int *)(param_1 + 6);
    if (iVar3 == 2) {
      FUN_611025bc(*(undefined4 *)(param_1 + 2));
      uVar4 = DAT_61100518;
    }
    else {
      if (iVar3 == 3) {
        iVar3 = *(int *)(param_1 + 2);
        do {
          bVar12 = iVar3 != 0;
          iVar3 = iVar3 + -1;
        } while (bVar12);
        return;
      }
      if (iVar3 != 1) {
        return;
      }
      FUN_611025de(*(undefined4 *)(param_1 + 2));
      uVar4 = DAT_61100514;
    }
    uVar5 = 1;
    uVar8 = *(uint *)(param_1 + 2);
    goto LAB_611004fa;
  case 0xb:
    iVar3 = FUN_6110b248(*(int *)(param_1 + 2),*(int *)(param_1 + 6) + *(int *)(param_1 + 2),
                         DAT_61100510,uVar8 - 0x4a36,param_1);
    if (iVar3 == 0) {
      FUN_611087a6(*(undefined4 *)(param_1 + 2),*(int *)(param_1 + 4) + param_3,
                   *(undefined4 *)(param_1 + 6));
    }
    FUN_611070e8(1,DAT_6110050c,*(undefined4 *)(param_1 + 2),*(undefined4 *)(param_1 + 6),
                 param_3 + *(int *)(param_1 + 4));
    return;
  case 0xc:
    if (param_2 == 0x21) {
      cVar1 = *(char *)((int)param_1 + 3);
      cVar2 = *(char *)(DAT_6110051c + 0xc);
    }
    else {
      if (param_2 != 0x22) {
        return;
      }
      cVar1 = *(char *)((int)param_1 + 3);
      cVar2 = *(char *)(DAT_6110051c + 0xd);
    }
    if (cVar1 == cVar2) {
      FUN_611070e8(1,DAT_6110050c,*(undefined4 *)(param_1 + 2),*(undefined4 *)(param_1 + 6),
                   *(int *)(param_1 + 4) + param_3,param_2,param_3);
      iVar3 = FUN_6110b248(*(int *)(param_1 + 2),*(int *)(param_1 + 6) + *(int *)(param_1 + 2),
                           DAT_61100510);
      if (iVar3 == 0) {
        uVar4 = *(undefined4 *)(param_1 + 2);
        param_3 = *(int *)(param_1 + 4) + param_3;
        goto LAB_611004e8;
      }
    }
    return;
  }
  uVar5 = 0xffffffff;
  uVar4 = DAT_61100508;
LAB_611004fa:
  FUN_611070e8(uVar5,uVar4,uVar8);
  return;
}

