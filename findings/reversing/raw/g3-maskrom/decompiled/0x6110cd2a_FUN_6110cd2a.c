/* FUN_6110cd2a @ 0x6110cd2a */

undefined8 FUN_6110cd2a(uint param_1,uint param_2,uint param_3,uint param_4)

{
  longlong lVar1;
  uint uVar2;
  int extraout_r1;
  int extraout_r1_00;
  int extraout_r1_01;
  int extraout_r1_02;
  int extraout_r1_03;
  int extraout_r1_04;
  int extraout_r1_05;
  int extraout_r1_06;
  int iVar3;
  int iVar4;
  uint uVar5;
  uint uVar6;
  uint uVar7;
  uint uVar8;
  uint uVar9;
  uint uVar10;
  int iVar11;
  bool bVar12;
  
  if (param_4 == 0) {
    if (param_3 <= param_2) {
      uVar5 = param_1;
      uVar8 = param_2;
      uVar9 = param_3;
      if (param_3 == 0) {
        param_3 = FUN_6110d000(1,0,0,0,param_1,param_2,0);
      }
      iVar3 = LZCOUNT(param_3);
      if (iVar3 == 0) {
        iVar11 = param_2 - param_3;
        uVar5 = 1;
      }
      else {
        param_3 = param_3 << iVar3;
        uVar6 = 0x20 - iVar3;
        uVar7 = param_2 >> (uVar6 & 0xff);
        uVar10 = param_1 >> (uVar6 & 0xff);
        param_1 = param_1 << iVar3;
        uVar2 = param_3 >> 0x10;
        iVar11 = FUN_6110d000(uVar7,uVar2,uVar6,iVar3,uVar5,uVar8,uVar9);
        uVar10 = uVar10 | param_2 << iVar3;
        uVar8 = (param_3 & 0xffff) * iVar11;
        FUN_6110d090(uVar7,uVar2);
        uVar5 = uVar10 >> 0x10 | extraout_r1_01 << 0x10;
        if (uVar5 < uVar8) {
          bVar12 = CARRY4(uVar5,param_3);
          uVar5 = uVar5 + param_3;
          iVar3 = iVar11 + -1;
          if ((!bVar12) && (uVar5 < uVar8)) {
            uVar5 = uVar5 + param_3;
            iVar3 = iVar11 + -2;
          }
        }
        else {
          iVar3 = iVar11;
        }
        uVar9 = FUN_6110d000(uVar5 - uVar8,uVar2);
        uVar6 = (param_3 & 0xffff) * uVar9;
        FUN_6110d090(uVar5 - uVar8,uVar2);
        uVar8 = uVar10 & 0xffff | extraout_r1_02 << 0x10;
        if (uVar8 < uVar6) {
          bVar12 = CARRY4(uVar8,param_3);
          uVar8 = uVar8 + param_3;
          uVar5 = uVar9 - 1;
          if ((!bVar12) && (uVar8 < uVar6)) {
            uVar8 = uVar8 + param_3;
            uVar5 = uVar9 - 2;
          }
        }
        else {
          uVar5 = uVar9;
        }
        iVar11 = uVar8 - uVar6;
        uVar5 = uVar5 | iVar3 << 0x10;
      }
      uVar6 = param_3 >> 0x10;
      iVar3 = FUN_6110d000(iVar11,uVar6);
      uVar9 = (param_3 & 0xffff) * iVar3;
      FUN_6110d090(iVar11,uVar6);
      uVar8 = param_1 >> 0x10 | extraout_r1_03 << 0x10;
      if (uVar8 < uVar9) {
        bVar12 = CARRY4(uVar8,param_3);
        uVar8 = uVar8 + param_3;
        iVar11 = iVar3 + -1;
        if ((!bVar12) && (uVar8 < uVar9)) {
          uVar8 = uVar8 + param_3;
          iVar11 = iVar3 + -2;
        }
      }
      else {
        iVar11 = iVar3;
      }
      uVar7 = FUN_6110d000(uVar8 - uVar9,uVar6);
      uVar2 = (param_3 & 0xffff) * uVar7;
      FUN_6110d090(uVar8 - uVar9,uVar6);
      uVar8 = param_1 & 0xffff | extraout_r1_04 << 0x10;
      if (uVar8 < uVar2) {
        uVar9 = uVar7 - 1;
        if ((!CARRY4(uVar8,param_3)) && (uVar8 + param_3 < uVar2)) {
          uVar9 = uVar7 - 2;
        }
      }
      else {
        uVar9 = uVar7;
      }
      uVar9 = uVar9 | iVar11 << 0x10;
      goto LAB_6110cff6;
    }
    iVar3 = LZCOUNT(param_3);
    uVar5 = param_3;
    uVar8 = param_1;
    uVar9 = param_2;
    if (iVar3 != 0) {
      uVar5 = param_3 << iVar3;
      uVar9 = param_1 >> (0x20U - iVar3 & 0xff) | param_2 << iVar3;
      uVar8 = param_1 << iVar3;
    }
    uVar6 = uVar5 >> 0x10;
    iVar3 = FUN_6110d000(uVar9,uVar6,param_3,iVar3,param_1,param_2,param_3);
    uVar7 = (uVar5 & 0xffff) * iVar3;
    FUN_6110d090(uVar9,uVar6);
    uVar9 = uVar8 >> 0x10 | extraout_r1 << 0x10;
    if (uVar9 < uVar7) {
      bVar12 = CARRY4(uVar9,uVar5);
      uVar9 = uVar9 + uVar5;
      iVar11 = iVar3 + -1;
      if ((!bVar12) && (uVar9 < uVar7)) {
        uVar9 = uVar9 + uVar5;
        iVar11 = iVar3 + -2;
      }
    }
    else {
      iVar11 = iVar3;
    }
    uVar2 = FUN_6110d000(uVar9 - uVar7,uVar6);
    uVar10 = (uVar5 & 0xffff) * uVar2;
    FUN_6110d090(uVar9 - uVar7,uVar6);
    uVar8 = uVar8 & 0xffff | extraout_r1_00 << 0x10;
    if (uVar8 < uVar10) {
      uVar9 = uVar2 - 1;
      if ((!CARRY4(uVar8,uVar5)) && (uVar8 + uVar5 < uVar10)) {
        uVar9 = uVar2 - 2;
      }
    }
    else {
      uVar9 = uVar2;
    }
    uVar9 = uVar9 | iVar11 << 0x10;
LAB_6110cff4:
    uVar5 = 0;
  }
  else {
    if (param_4 <= param_2) {
      iVar3 = LZCOUNT(param_4);
      if (iVar3 != 0) {
        uVar5 = 0x20 - iVar3;
        uVar8 = param_2 >> (uVar5 & 0xff);
        uVar6 = param_3 >> (uVar5 & 0xff) | param_4 << iVar3;
        uVar7 = uVar6 >> 0x10;
        uVar9 = param_2 << iVar3 | param_1 >> (uVar5 & 0xff);
        iVar11 = FUN_6110d000(uVar8,uVar7,param_3,param_4 << iVar3,param_1,param_2,param_3);
        uVar2 = (uVar6 & 0xffff) * iVar11;
        FUN_6110d090(uVar8,uVar7);
        uVar5 = uVar9 >> 0x10 | extraout_r1_05 << 0x10;
        if (uVar5 < uVar2) {
          bVar12 = CARRY4(uVar5,uVar6);
          uVar5 = uVar5 + uVar6;
          iVar4 = iVar11 + -1;
          if ((!bVar12) && (uVar5 < uVar2)) {
            uVar5 = uVar5 + uVar6;
            iVar4 = iVar11 + -2;
          }
        }
        else {
          iVar4 = iVar11;
        }
        iVar11 = uVar5 - uVar2;
        uVar5 = FUN_6110d000(iVar11,uVar7);
        uVar2 = (uVar6 & 0xffff) * uVar5;
        FUN_6110d090(iVar11,uVar7);
        uVar8 = uVar9 & 0xffff | extraout_r1_06 << 0x10;
        if (uVar8 < uVar2) {
          bVar12 = CARRY4(uVar8,uVar6);
          uVar8 = uVar8 + uVar6;
          uVar9 = uVar5 - 1;
          if ((!bVar12) && (uVar8 < uVar2)) {
            uVar8 = uVar8 + uVar6;
            uVar9 = uVar5 - 2;
          }
        }
        else {
          uVar9 = uVar5;
        }
        uVar9 = uVar9 | iVar4 << 0x10;
        lVar1 = (ulonglong)uVar9 * (ulonglong)(param_3 << iVar3);
        uVar5 = (uint)((ulonglong)lVar1 >> 0x20);
        if ((uVar8 - uVar2 < uVar5) ||
           ((uVar5 == uVar8 - uVar2 && (param_1 << iVar3 < (uint)lVar1)))) {
          uVar9 = uVar9 - 1;
        }
        goto LAB_6110cff4;
      }
      if ((param_4 < param_2) || (param_3 <= param_1)) {
        uVar9 = 1;
        uVar5 = 0;
        goto LAB_6110cff6;
      }
    }
    uVar9 = 0;
    uVar5 = uVar9;
  }
LAB_6110cff6:
  return CONCAT44(uVar5,uVar9);
}

