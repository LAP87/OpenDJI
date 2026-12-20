/* FUN_6110c9f8 @ 0x6110c9f8 */

undefined8 FUN_6110c9f8(uint param_1,uint param_2,uint param_3,uint param_4)

{
  longlong lVar1;
  uint uVar2;
  int extraout_r1;
  uint uVar3;
  int extraout_r1_00;
  int extraout_r1_01;
  int extraout_r1_02;
  int extraout_r1_03;
  int extraout_r1_04;
  int extraout_r1_05;
  int extraout_r1_06;
  int iVar4;
  int iVar5;
  int iVar6;
  uint uVar7;
  uint uVar8;
  uint uVar9;
  uint uVar10;
  uint uVar11;
  uint uVar12;
  bool bVar13;
  
  if ((int)param_2 < 0) {
    bVar13 = param_1 != 0;
    param_1 = -param_1;
    param_2 = -param_2 - (uint)bVar13;
    uVar7 = 0xffffffff;
  }
  else {
    uVar7 = 0;
  }
  if ((int)param_4 < 0) {
    bVar13 = param_3 != 0;
    param_3 = -param_3;
    param_4 = -param_4 - (uint)bVar13;
    uVar7 = ~uVar7;
  }
  if (param_4 == 0) {
    if (param_3 <= param_2) {
      if (param_3 == 0) {
        param_3 = FUN_6110d000(1,0);
      }
      iVar5 = LZCOUNT(param_3);
      if (iVar5 == 0) {
        iVar6 = param_2 - param_3;
        uVar3 = 1;
      }
      else {
        param_3 = param_3 << iVar5;
        uVar3 = param_2 >> (0x20U - iVar5 & 0xff);
        uVar12 = param_1 >> (0x20U - iVar5 & 0xff);
        uVar8 = param_3 >> 0x10;
        param_1 = param_1 << iVar5;
        iVar6 = FUN_6110d000(uVar3,uVar8);
        uVar12 = uVar12 | param_2 << iVar5;
        uVar2 = (param_3 & 0xffff) * iVar6;
        FUN_6110d090(uVar3,uVar8);
        uVar3 = uVar12 >> 0x10 | extraout_r1_01 << 0x10;
        if (uVar3 < uVar2) {
          bVar13 = CARRY4(uVar3,param_3);
          uVar3 = uVar3 + param_3;
          iVar5 = iVar6 + -1;
          if ((!bVar13) && (uVar3 < uVar2)) {
            uVar3 = uVar3 + param_3;
            iVar5 = iVar6 + -2;
          }
        }
        else {
          iVar5 = iVar6;
        }
        uVar10 = FUN_6110d000(uVar3 - uVar2,uVar8);
        uVar11 = uVar10 * (param_3 & 0xffff);
        FUN_6110d090(uVar3 - uVar2,uVar8);
        uVar8 = uVar12 & 0xffff | extraout_r1_02 << 0x10;
        if (uVar8 < uVar11) {
          bVar13 = CARRY4(uVar8,param_3);
          uVar8 = uVar8 + param_3;
          uVar3 = uVar10 - 1;
          if ((!bVar13) && (uVar8 < uVar11)) {
            uVar8 = uVar8 + param_3;
            uVar3 = uVar10 - 2;
          }
        }
        else {
          uVar3 = uVar10;
        }
        iVar6 = uVar8 - uVar11;
        uVar3 = uVar3 | iVar5 << 0x10;
      }
      uVar2 = param_3 >> 0x10;
      iVar5 = FUN_6110d000(iVar6,uVar2);
      uVar12 = (param_3 & 0xffff) * iVar5;
      FUN_6110d090(iVar6,uVar2);
      uVar8 = param_1 >> 0x10 | extraout_r1_03 << 0x10;
      if (uVar8 < uVar12) {
        bVar13 = CARRY4(uVar8,param_3);
        uVar8 = uVar8 + param_3;
        iVar6 = iVar5 + -1;
        if ((!bVar13) && (uVar8 < uVar12)) {
          uVar8 = uVar8 + param_3;
          iVar6 = iVar5 + -2;
        }
      }
      else {
        iVar6 = iVar5;
      }
      uVar10 = FUN_6110d000(uVar8 - uVar12,uVar2);
      uVar11 = (param_3 & 0xffff) * uVar10;
      FUN_6110d090(uVar8 - uVar12,uVar2);
      uVar8 = param_1 & 0xffff | extraout_r1_04 << 0x10;
      if (uVar8 < uVar11) {
        uVar12 = uVar10 - 1;
        if ((!CARRY4(uVar8,param_3)) && (uVar8 + param_3 < uVar11)) {
          uVar12 = uVar10 - 2;
        }
      }
      else {
        uVar12 = uVar10;
      }
      uVar8 = uVar12 | iVar6 << 0x10;
      goto LAB_6110cd18;
    }
    iVar5 = LZCOUNT(param_3);
    if (iVar5 != 0) {
      param_3 = param_3 << iVar5;
      param_2 = param_1 >> (0x20U - iVar5 & 0xff) | param_2 << iVar5;
      param_1 = param_1 << iVar5;
    }
    uVar8 = param_3 >> 0x10;
    iVar5 = FUN_6110d000(param_2,uVar8);
    uVar12 = (param_3 & 0xffff) * iVar5;
    FUN_6110d090(param_2,uVar8);
    uVar3 = param_1 >> 0x10 | extraout_r1 << 0x10;
    if (uVar3 < uVar12) {
      bVar13 = CARRY4(uVar3,param_3);
      uVar3 = uVar3 + param_3;
      iVar6 = iVar5 + -1;
      if ((!bVar13) && (uVar3 < uVar12)) {
        uVar3 = uVar3 + param_3;
        iVar6 = iVar5 + -2;
      }
    }
    else {
      iVar6 = iVar5;
    }
    uVar2 = FUN_6110d000(uVar3 - uVar12,uVar8);
    uVar10 = (param_3 & 0xffff) * uVar2;
    FUN_6110d090(uVar3 - uVar12,uVar8);
    uVar3 = param_1 & 0xffff | extraout_r1_00 << 0x10;
    if (uVar3 < uVar10) {
      uVar8 = uVar2 - 1;
      if ((!CARRY4(uVar3,param_3)) && (uVar3 + param_3 < uVar10)) {
        uVar8 = uVar2 - 2;
      }
    }
    else {
      uVar8 = uVar2;
    }
    uVar8 = uVar8 | iVar6 << 0x10;
LAB_6110cd16:
    uVar3 = 0;
  }
  else {
    if (param_4 <= param_2) {
      iVar5 = LZCOUNT(param_4);
      if (iVar5 != 0) {
        uVar8 = 0x20 - iVar5;
        uVar12 = param_3 >> (uVar8 & 0xff) | param_4 << iVar5;
        uVar3 = param_2 >> (uVar8 & 0xff);
        uVar2 = uVar12 >> 0x10;
        uVar8 = param_2 << iVar5 | param_1 >> (uVar8 & 0xff);
        iVar6 = FUN_6110d000(uVar3,uVar2);
        uVar10 = (uVar12 & 0xffff) * iVar6;
        FUN_6110d090(uVar3,uVar2);
        uVar3 = uVar8 >> 0x10 | extraout_r1_05 << 0x10;
        if (uVar3 < uVar10) {
          bVar13 = CARRY4(uVar3,uVar12);
          uVar3 = uVar3 + uVar12;
          iVar4 = iVar6 + -1;
          if ((!bVar13) && (uVar3 < uVar10)) {
            uVar3 = uVar3 + uVar12;
            iVar4 = iVar6 + -2;
          }
        }
        else {
          iVar4 = iVar6;
        }
        uVar11 = FUN_6110d000(uVar3 - uVar10,uVar2);
        uVar9 = uVar11 * (uVar12 & 0xffff);
        FUN_6110d090(uVar3 - uVar10,uVar2);
        uVar3 = uVar8 & 0xffff | extraout_r1_06 << 0x10;
        if (uVar3 < uVar9) {
          bVar13 = CARRY4(uVar3,uVar12);
          uVar3 = uVar3 + uVar12;
          uVar8 = uVar11 - 1;
          if ((!bVar13) && (uVar3 < uVar9)) {
            uVar3 = uVar3 + uVar12;
            uVar8 = uVar11 - 2;
          }
        }
        else {
          uVar8 = uVar11;
        }
        uVar8 = uVar8 | iVar4 << 0x10;
        lVar1 = (ulonglong)uVar8 * (ulonglong)(param_3 << iVar5);
        uVar12 = (uint)((ulonglong)lVar1 >> 0x20);
        if ((uVar3 - uVar9 < uVar12) ||
           ((uVar12 == uVar3 - uVar9 && (param_1 << iVar5 < (uint)lVar1)))) {
          uVar8 = uVar8 - 1;
        }
        goto LAB_6110cd16;
      }
      if ((param_4 < param_2) || (param_3 <= param_1)) {
        uVar3 = 0;
        uVar8 = 1;
        goto LAB_6110cd18;
      }
    }
    uVar3 = 0;
    uVar8 = uVar3;
  }
LAB_6110cd18:
  if (uVar7 != 0) {
    bVar13 = uVar8 != 0;
    uVar8 = -uVar8;
    uVar3 = -uVar3 - (uint)bVar13;
  }
  return CONCAT44(uVar3,uVar8);
}

