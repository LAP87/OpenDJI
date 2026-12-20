/* FUN_61105e3c @ 0x61105e3c */

undefined4 FUN_61105e3c(int *param_1,undefined1 *param_2)

{
  short sVar1;
  uint uVar2;
  ushort uVar3;
  uint uVar4;
  undefined1 *puVar5;
  int iVar6;
  undefined4 uVar7;
  ushort uVar8;
  int *piVar9;
  uint uVar10;
  undefined4 *puVar11;
  int iVar12;
  undefined2 local_22 [3];
  
  if ((param_1 == (int *)0x0) || (iVar12 = *param_1, iVar12 == 0)) goto LAB_61105e70;
  uVar4 = (uint)(byte)param_2[1];
  sVar1 = *(short *)(param_2 + 2);
  uVar10 = (uint)*(ushort *)(param_2 + 4);
  uVar8 = *(ushort *)(param_2 + 6);
  uVar3 = CONCAT11(*param_2,param_2[1]);
  if (uVar3 == 0x201) {
    FUN_61105ae8(iVar12,(uVar10 & 0xff) >> 7 | (uVar10 & 0xf) << 1);
  }
  else {
    if (0x201 < uVar3) {
      if (uVar3 == 0x8006) {
        for (puVar11 = (undefined4 *)param_1[2]; puVar11 != (undefined4 *)0x0;
            puVar11 = (undefined4 *)*puVar11) {
          if (*(short *)(puVar11 + 1) == sVar1) {
            if (param_1[8] == 3) {
              uVar2 = puVar11[2] & 2;
            }
            else {
              uVar2 = puVar11[2] & 1;
            }
            if (uVar2 != 0) {
              if (*(ushort *)((int)puVar11 + 6) < uVar8) {
                uVar8 = *(ushort *)((int)puVar11 + 6);
              }
              FUN_611087a6(param_1[7],puVar11 + 3,uVar8);
              FUN_61100bd8(param_1[7],uVar8);
              iVar12 = *param_1;
              goto LAB_61105f32;
            }
          }
        }
LAB_61106068:
        if (uVar4 < 0x31) {
          uVar7 = *(undefined4 *)(DAT_611060b4 + uVar4 * 4);
        }
        else {
          uVar7 = DAT_611060b8;
        }
        FUN_611070e8(0xffffffff,DAT_611060bc,uVar7,*param_2,uVar4,sVar1,uVar10,uVar8);
        return 0xffffffff;
      }
      if (uVar3 == 0x8008) {
        if (((sVar1 != 0) || (uVar10 != 0)) || (uVar8 != 1)) goto LAB_61105e70;
        FUN_611087a6(param_1[7],param_1 + 9,1);
        FUN_61100bd8(param_1[7],1);
        iVar12 = *param_1;
      }
      else {
        if ((uVar3 != 0x8000) || (uVar8 != 2)) goto LAB_61106068;
        local_22[0] = 0;
        FUN_611087a6(param_1[7],local_22,2);
        FUN_61100bd8(param_1[7],2);
        iVar12 = *param_1;
      }
LAB_61105f32:
      piVar9 = (int *)0x0;
      uVar7 = 1;
      iVar6 = param_1[7];
      param_1 = piVar9;
LAB_61105f34:
      FUN_61105908(iVar12,0,uVar7,iVar6,uVar8,piVar9,param_1);
      return 3;
    }
    if (uVar3 == 9) {
      if (sVar1 == 1) {
        for (piVar9 = (int *)param_1[3]; piVar9 != (int *)0x0; piVar9 = (int *)*piVar9) {
          if (*(char *)(piVar9 + 1) != '\0') {
            puVar5 = (undefined1 *)FUN_611086ec(0x240);
            if (puVar5 == (undefined1 *)0x0) {
              FUN_611070e8(0xffffffff,DAT_611060a4);
              goto LAB_61105e70;
            }
            *puVar5 = *(undefined1 *)(piVar9 + 1);
            *(uint *)(puVar5 + 4) = (uint)*(byte *)((int)piVar9 + 6);
            *(uint *)(puVar5 + 8) = (uint)*(byte *)((int)piVar9 + 5);
            *(undefined2 *)(puVar5 + 0xc) = *(undefined2 *)(piVar9 + 2);
            uVar7 = piVar9[3];
            puVar5[0xe] = 0;
            *(undefined4 *)(puVar5 + 0x10) = uVar7;
            *(int *)(puVar5 + 0x21c) = piVar9[5];
            *(int *)(puVar5 + 0x218) = piVar9[4];
            FUN_611057ec(iVar12,puVar5);
            thunk_FUN_6110c008(puVar5);
          }
        }
        FUN_611058cc(iVar12);
        (**(code **)param_1[1])(*(undefined4 *)(*DAT_611060a8 + 4),1);
        *(undefined1 *)(param_1 + 9) = 1;
      }
      else {
        if (sVar1 != 0) {
          FUN_611070e8(0xffffffff,DAT_611060ac);
          goto LAB_61105e70;
        }
        *(undefined1 *)(param_1 + 9) = 0;
      }
    }
    else {
      if (uVar3 == 0x30) {
        if (uVar8 == 0) {
LAB_61105e70:
                    /* WARNING: Subroutine does not return */
          FUN_61107094();
        }
        uVar8 = 0x200;
        uVar7 = 0;
        iVar6 = param_1[6];
        piVar9 = DAT_611060b0;
        goto LAB_61105f34;
      }
      if (uVar3 != 5) goto LAB_61106068;
      FUN_61105b94(iVar12,sVar1);
    }
  }
  return 2;
}

