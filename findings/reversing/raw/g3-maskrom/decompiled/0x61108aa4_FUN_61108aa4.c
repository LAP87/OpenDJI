/* FUN_61108aa4 @ 0x61108aa4 */

undefined1 *
FUN_61108aa4(undefined1 *param_1,undefined4 param_2,int param_3,uint param_4,uint param_5)

{
  char cVar1;
  bool bVar2;
  uint uVar3;
  uint uVar4;
  int iVar5;
  int iVar6;
  undefined1 uVar7;
  uint uVar8;
  int iVar9;
  int iVar10;
  uint uVar11;
  bool bVar12;
  
  uVar11 = param_4 & DAT_61108c4c;
  uVar8 = (param_4 & 0x7fffffff) >> 0x14;
  if ((int)param_4 < 0) {
    *param_1 = 0x2d;
  }
  uVar3 = (uint)((int)param_4 < 0);
  param_5 = param_5 & 0x100;
  if (uVar8 == 0x7ff) {
    if (param_3 == 0 && uVar11 == 0) {
      if (param_5 == 0) {
        iVar5 = DAT_61108c50 - uVar3;
        for (; cVar1 = *(char *)(iVar5 + uVar3), cVar1 != '\0'; uVar3 = uVar3 + 1) {
          param_1[uVar3] = cVar1;
        }
      }
      else {
        iVar5 = DAT_61108c54 - uVar3;
        for (; cVar1 = *(char *)(iVar5 + uVar3), cVar1 != '\0'; uVar3 = uVar3 + 1) {
          param_1[uVar3] = cVar1;
        }
      }
    }
    else if (param_5 == 0) {
      iVar5 = DAT_61108c58 - uVar3;
      for (; cVar1 = *(char *)(iVar5 + uVar3), cVar1 != '\0'; uVar3 = uVar3 + 1) {
        param_1[uVar3] = cVar1;
      }
    }
    else {
      iVar5 = DAT_61108c5c - uVar3;
      for (; cVar1 = *(char *)(iVar5 + uVar3), cVar1 != '\0'; uVar3 = uVar3 + 1) {
        param_1[uVar3] = cVar1;
      }
    }
  }
  else if (uVar8 == 0) {
    if (param_3 == 0 && uVar11 == 0) {
      if (param_5 == 0) {
        iVar5 = DAT_61108c60 - uVar3;
        for (; cVar1 = *(char *)(iVar5 + uVar3), cVar1 != '\0'; uVar3 = uVar3 + 1) {
          param_1[uVar3] = cVar1;
        }
      }
      else {
        iVar5 = DAT_61108c64 - uVar3;
        for (; cVar1 = *(char *)(iVar5 + uVar3), cVar1 != '\0'; uVar3 = uVar3 + 1) {
          param_1[uVar3] = cVar1;
        }
      }
    }
    else if (param_5 == 0) {
      iVar5 = DAT_61108c68 - uVar3;
      for (; cVar1 = *(char *)(iVar5 + uVar3), cVar1 != '\0'; uVar3 = uVar3 + 1) {
        param_1[uVar3] = cVar1;
      }
    }
    else {
      iVar5 = DAT_61108c6c - uVar3;
      for (; cVar1 = *(char *)(iVar5 + uVar3), cVar1 != '\0'; uVar3 = uVar3 + 1) {
        param_1[uVar3] = cVar1;
      }
    }
  }
  else {
    if (param_5 == 0) {
      iVar5 = DAT_61108c70 - uVar3;
      for (; cVar1 = *(char *)(iVar5 + uVar3), cVar1 != '\0'; uVar3 = uVar3 + 1) {
        param_1[uVar3] = cVar1;
      }
      iVar5 = DAT_61108c7c;
    }
    else {
      iVar5 = DAT_61108c74 - uVar3;
      for (; cVar1 = *(char *)(iVar5 + uVar3), cVar1 != '\0'; uVar3 = uVar3 + 1) {
        param_1[uVar3] = cVar1;
      }
      iVar5 = DAT_61108c78;
    }
    bVar2 = false;
    iVar10 = 0;
    iVar9 = 0x30;
    do {
      uVar4 = FUN_6110c188(param_3,uVar11,iVar9);
      if ((uVar4 & 0xf) == 0) {
        iVar10 = iVar10 + 1;
      }
      else {
        if (!bVar2) {
          param_1[uVar3] = 0x2e;
          uVar3 = uVar3 + 1;
        }
        for (iVar6 = 0; iVar6 != iVar10; iVar6 = iVar6 + 1) {
          param_1[iVar6 + uVar3] = 0x30;
        }
        iVar10 = iVar10 + uVar3;
        uVar3 = iVar10 + 1;
        param_1[iVar10] = *(undefined1 *)(iVar5 + (uVar4 & 0xf));
        bVar2 = true;
        iVar10 = 0;
      }
      bVar12 = iVar9 != 0;
      iVar9 = iVar9 + -4;
    } while (bVar12);
    if (param_5 == 0) {
      uVar7 = 0x70;
    }
    else {
      uVar7 = 0x50;
    }
    param_1[uVar3] = uVar7;
    iVar5 = FUN_61108a5a(param_1 + uVar3 + 1,uVar8 - 0x3ff);
    uVar3 = iVar5 + uVar3 + 1;
  }
  param_1[uVar3] = 0;
  return param_1;
}

