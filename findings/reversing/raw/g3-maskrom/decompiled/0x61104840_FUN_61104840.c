/* FUN_61104840 @ 0x61104840 */

undefined4 FUN_61104840(int param_1,uint param_2,uint *param_3)

{
  undefined4 *puVar1;
  uint uVar2;
  uint uVar3;
  int iVar4;
  uint uVar5;
  int iVar6;
  undefined4 uVar7;
  int iVar8;
  uint uVar9;
  uint *puVar10;
  uint uVar11;
  uint uVar12;
  uint local_2c [2];
  
  if ((7 < param_2) || (iVar8 = param_2 * 0x240 + param_1, iVar8 == -8)) goto LAB_61104880;
  puVar10 = *(uint **)(iVar8 + 0x220);
  uVar11 = *param_3;
  uVar9 = param_3[1];
  uVar12 = param_3[2];
  if (*(int *)(iVar8 + 0x244) != 1) {
    return 0xffffffff;
  }
  if (*(int *)(iVar8 + 0x228) != 0) goto LAB_61104880;
  uVar2 = param_3[1];
  uVar3 = param_3[2];
  uVar5 = param_3[3];
  *(uint *)(iVar8 + 0x230) = *param_3;
  *(uint *)(iVar8 + 0x234) = uVar2;
  *(uint *)(iVar8 + 0x238) = uVar3;
  *(uint *)(iVar8 + 0x23c) = uVar5;
  *(uint *)(iVar8 + 0x240) = param_3[4];
  iVar6 = *(int *)(iVar8 + 0x10);
  *(undefined4 *)(iVar8 + 0x22c) = 0;
  uVar2 = DAT_61104b10;
  uVar12 = uVar12 << 4;
  if ((iVar6 == 0) || (iVar6 == 3)) {
    FUN_61108834(puVar10,0,0x10);
    puVar10[1] = 0;
    *puVar10 = uVar11;
    puVar10[2] = puVar10[2] & 0xff000000 | uVar9;
    puVar10[3] = puVar10[3] & 0xfffffc03 | uVar12 | 0x803;
LAB_61104a3e:
    *(int *)(iVar8 + 0x228) = *(int *)(iVar8 + 0x228) + 1;
    *(uint *)(iVar8 + 0x22c) = uVar9 + *(int *)(iVar8 + 0x22c);
  }
  else {
    if (iVar6 != 2) goto LAB_61104880;
    iVar6 = *(int *)(iVar8 + 0x224);
    while( true ) {
      iVar6 = iVar6 + -1;
      if (iVar6 == 0) break;
      if (uVar9 == 0) goto LAB_611049e0;
      FUN_61108834(puVar10,0,0x10);
      iVar4 = *(int *)(iVar8 + 0x228);
      uVar3 = uVar9;
      if (iVar4 == 0) {
        if (uVar2 < uVar9) {
          uVar3 = DAT_61104b10 - (uVar11 & 7);
        }
      }
      else if (uVar2 <= uVar9) {
        uVar3 = uVar2;
      }
      puVar10[1] = 0;
      *puVar10 = uVar11;
      puVar10[2] = puVar10[2] & 0xff000000 | uVar3;
      puVar10[3] = (puVar10[3] & 0xfffffc05 | uVar12) & 0xfffff7ff | 5;
      *(int *)(iVar8 + 0x228) = iVar4 + 1;
      *(uint *)(iVar8 + 0x22c) = *(int *)(iVar8 + 0x22c) + uVar3;
      uVar11 = uVar11 + uVar3;
      uVar9 = uVar9 - uVar3;
      puVar10 = puVar10 + 4;
    }
    if (uVar9 != 0) {
      FUN_611070e8(0xffffffff,DAT_61104b14);
      FUN_611070e8(0xffffffff,DAT_61104b18);
      FUN_611070e8(0xffffffff,DAT_61104b1c,param_2,param_3[1]);
      goto LAB_61104880;
    }
LAB_611049e0:
    uVar9 = (uint)*(ushort *)(iVar8 + 0x14);
    if (*(int *)(iVar8 + 0xc) == 0) {
      iVar6 = param_3[1] - uVar9 * (param_3[1] / uVar9);
      if (iVar6 == 0) {
        if (*(char *)(iVar8 + 0x16) == '\0') goto LAB_61104a54;
      }
      else {
        uVar9 = uVar9 - iVar6;
      }
      FUN_61108834(puVar10,0,0x10);
      FUN_61108834(iVar8 + 0x1eU,0,0x200);
      puVar10[1] = 0;
      *puVar10 = iVar8 + 0x1eU;
      puVar10[2] = puVar10[2] & 0xff000000 | uVar9;
      puVar10[3] = puVar10[3] & 0xfffffc03 | uVar12 | 0x803;
      goto LAB_61104a3e;
    }
LAB_61104a54:
    puVar10[-1] = puVar10[-1] & 0xfffffffb | 0x802;
  }
  FUN_61100bd8(*(undefined4 *)(iVar8 + 0x220),*(int *)(iVar8 + 0x228) << 4);
  FUN_6110482c(local_2c);
  puVar1 = DAT_61104b24;
  *DAT_61104b24 = 1;
  if (*(int *)(iVar8 + 0x244) == 1) {
    FUN_611059e0(param_1,param_2);
    iVar6 = FUN_61105bd2(param_1);
    if (iVar6 == 0) {
      uVar7 = 3;
    }
    else {
      uVar7 = 2;
    }
    *(undefined4 *)(iVar8 + 0x244) = uVar7;
    *puVar1 = 0;
    if ((local_2c[0] & 1) != 0) {
      enableIRQinterrupts();
    }
    return 0;
  }
  FUN_611070e8(0xffffffff,DAT_61104b2c,*(undefined4 *)(DAT_61104b28 + *(int *)(iVar8 + 0x244) * 4));
  FUN_6110455c(param_1);
LAB_61104880:
                    /* WARNING: Subroutine does not return */
  FUN_61107094();
}

