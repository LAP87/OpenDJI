/* FUN_61103bf4 @ 0x61103bf4 */

undefined4 FUN_61103bf4(int *param_1,undefined4 param_2)

{
  bool bVar1;
  int iVar2;
  undefined4 uVar3;
  int iVar4;
  undefined4 uVar5;
  int iVar6;
  undefined1 auStack_84 [12];
  int local_78;
  int local_6c;
  int local_68;
  undefined1 auStack_60 [20];
  uint local_4c;
  undefined1 auStack_3c [20];
  uint local_28;
  
  if (param_1 == (int *)0x0) {
    return 0xffffffff;
  }
  iVar2 = FUN_61103fd8();
  if (iVar2 == 0) {
    uVar3 = 1;
    uVar5 = DAT_61103dc0;
    goto LAB_61103d66;
  }
  param_1[1] = 0;
  param_1[3] = 0;
  param_1[4] = 0x24;
  iVar2 = FUN_61104150(param_1,0,param_2);
  if (iVar2 != -1) {
    iVar6 = *param_1;
    iVar4 = FUN_61104388(iVar2,iVar2 >> 0x1f,iVar6,0x200);
    if (iVar4 == 0) {
      FUN_61108834(auStack_60,0,0x24);
      FUN_611087a6(auStack_60,iVar6,0x24);
      iVar2 = FUN_61103a48(auStack_60);
      bVar1 = iVar2 != 0;
      if (!bVar1) {
        FUN_611070e8(1,DAT_61103dc8);
      }
      iVar2 = FUN_61104150(param_1,1,param_2);
      if (iVar2 != -1) {
        iVar6 = *param_1;
        FUN_61108834(iVar6,0,0x24);
        iVar4 = FUN_61104388(iVar2,iVar2 >> 0x1f,iVar6,0x200);
        if (iVar4 != 0) {
          uVar5 = DAT_61103dcc;
          goto LAB_61103cac;
        }
        FUN_61108834(auStack_3c,0,0x24);
        FUN_611087a6(auStack_3c,iVar6,0x24);
        iVar2 = FUN_61103a48(auStack_3c);
        if (iVar2 == 0) {
          FUN_611070e8(1,DAT_61103dd0);
          if (bVar1) goto LAB_61103cea;
          param_1[1] = 0;
          param_1[3] = 0;
          iVar2 = FUN_61103fd8(param_1,param_2);
          if (iVar2 == 0) {
            param_1[1] = -1;
          }
          else {
            iVar2 = *param_1;
            FUN_611087a6(iVar2,DAT_61103dd4,4);
            *(undefined4 *)(iVar2 + 4) = 0x5aa5;
            *(undefined4 *)(iVar2 + 8) = 0;
            *(undefined4 *)(iVar2 + 0xc) = 0x24;
            *(undefined4 *)(iVar2 + 0x14) = 0;
            *(undefined4 *)(iVar2 + 0x18) = 0;
            *(undefined4 *)(iVar2 + 0x1c) = 0;
            *(undefined4 *)(iVar2 + 0x20) = 0;
            *(undefined4 *)(iVar2 + 0x10) = 0;
            uVar5 = FUN_611025f4(0,iVar2);
            *(undefined4 *)(iVar2 + 0x10) = uVar5;
          }
        }
        else {
          if ((bVar1) && ((local_4c != 0xffffffff || (local_28 != 0)))) {
            if (local_28 == 0xffffffff) {
              if (local_4c != 0) {
LAB_61103cf2:
                if (local_4c < local_28) goto LAB_61103cf6;
              }
            }
            else if (local_4c <= local_28) goto LAB_61103cf2;
LAB_61103cea:
            iVar2 = 0;
          }
          else {
LAB_61103cf6:
            iVar2 = 1;
          }
          param_1[1] = iVar2;
          if (param_1[1] == 0) {
            FUN_611087a6(auStack_84,auStack_60,0x24);
LAB_61103d70:
            iVar2 = FUN_61103aa4(param_1,param_2,auStack_84);
            if (iVar2 != 0) {
              iVar2 = 1 - param_1[1];
              if (1 < (uint)param_1[1]) {
                iVar2 = 0;
              }
              param_1[1] = iVar2;
              iVar2 = FUN_61103aa4(param_1,param_2,auStack_84);
              if (iVar2 != 0) {
                FUN_611070e8(1,DAT_61103ddc);
                return 0xfffffff1;
              }
            }
            param_1[3] = local_6c;
            param_1[4] = local_78 + local_68;
            param_1[2] = param_1[1];
            return 0;
          }
          if (param_1[1] == 1) {
            FUN_611087a6(auStack_84,auStack_3c,0x24);
            goto LAB_61103d70;
          }
        }
      }
    }
    else {
      uVar5 = DAT_61103dc4;
LAB_61103cac:
      FUN_611070e8(1,uVar5,iVar2,0x24);
    }
  }
  uVar3 = 0xffffffff;
  uVar5 = DAT_61103dd8;
LAB_61103d66:
  FUN_611070e8(uVar3,uVar5);
  return 0xffffffe8;
}

