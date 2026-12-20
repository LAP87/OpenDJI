/* FUN_61108cc0 @ 0x61108cc0 */

undefined1 *
FUN_61108cc0(undefined1 *param_1,undefined4 param_2,int param_3,uint param_4,uint param_5)

{
  char cVar1;
  int iVar2;
  uint uVar3;
  uint uVar4;
  char *pcVar5;
  uint uVar6;
  uint uVar7;
  undefined8 uVar8;
  undefined1 local_29 [5];
  
  uVar3 = (param_4 & 0x7fffffff) >> 0x14;
  uVar7 = DAT_61108edc & param_4;
  if (-1 < (int)param_4) {
    uVar6 = param_4;
  }
  else {
    *param_1 = 0x2d;
    uVar6 = param_4 + 0x80000000;
  }
  uVar4 = (uint)(-1 >= (int)param_4);
  if (uVar3 == 0x7ff) {
    if (param_3 == 0 && uVar7 == 0) {
      if ((param_5 & 0x100) == 0) {
        iVar2 = DAT_61108eb8 - uVar4;
        for (; cVar1 = *(char *)(iVar2 + uVar4), cVar1 != '\0'; uVar4 = uVar4 + 1) {
          param_1[uVar4] = cVar1;
        }
      }
      else {
        iVar2 = DAT_61108ebc - uVar4;
        for (; cVar1 = *(char *)(iVar2 + uVar4), cVar1 != '\0'; uVar4 = uVar4 + 1) {
          param_1[uVar4] = cVar1;
        }
      }
    }
    else if ((param_5 & 0x100) == 0) {
      iVar2 = DAT_61108ec0 - uVar4;
      for (; cVar1 = *(char *)(iVar2 + uVar4), cVar1 != '\0'; uVar4 = uVar4 + 1) {
        param_1[uVar4] = cVar1;
      }
    }
    else {
      iVar2 = DAT_61108ec4 - uVar4;
      for (; cVar1 = *(char *)(iVar2 + uVar4), cVar1 != '\0'; uVar4 = uVar4 + 1) {
        param_1[uVar4] = cVar1;
      }
    }
  }
  else if (uVar3 == 0) {
    if (param_3 == 0 && uVar7 == 0) {
      iVar2 = DAT_61108ec8 - uVar4;
      for (; cVar1 = *(char *)(iVar2 + uVar4), cVar1 != '\0'; uVar4 = uVar4 + 1) {
        param_1[uVar4] = cVar1;
      }
    }
    else if ((param_5 & 0x100) == 0) {
      iVar2 = DAT_61108ecc - uVar4;
      for (; cVar1 = *(char *)(iVar2 + uVar4), cVar1 != '\0'; uVar4 = uVar4 + 1) {
        param_1[uVar4] = cVar1;
      }
    }
    else {
      iVar2 = DAT_61108ed0 - uVar4;
      for (; cVar1 = *(char *)(iVar2 + uVar4), cVar1 != '\0'; uVar4 = uVar4 + 1) {
        param_1[uVar4] = cVar1;
      }
    }
  }
  else {
    if (uVar3 - 0x3cb < 0x69) {
      param_1[0x1f] = 0;
      iVar2 = 0x1f;
      do {
        iVar2 = iVar2 + -1;
        param_1[iVar2] = 0x30;
      } while (iVar2 != 0x18);
      if ((int)(uVar3 - 0x3ff) < 0) {
        param_1[0x17] = 0x30;
        uVar8 = 0;
        iVar2 = 0x17;
      }
      else {
        uVar8 = FUN_6110c188(param_3,uVar7 | 0x100000,0x34 - (uVar3 - 0x3ff));
        local_29[0] = 0;
        iVar2 = FUN_611089be(param_1,0x19,(int)uVar8,(int)((ulonglong)uVar8 >> 0x20),0x19,param_5,
                             local_29);
        iVar2 = iVar2 - (int)param_1;
      }
      param_1[0x18] = 0x2e;
      uVar8 = FUN_6110c4a4((int)uVar8,(int)((ulonglong)uVar8 >> 0x20));
      uVar8 = FUN_6110c1a8(param_3,uVar6,(int)uVar8,(int)((ulonglong)uVar8 >> 0x20));
      uVar8 = FUN_6110c510((int)uVar8,(int)((ulonglong)uVar8 >> 0x20),DAT_61108eb0,DAT_61108eb4);
      FUN_6110c1ac((int)uVar8,(int)((ulonglong)uVar8 >> 0x20),0,DAT_61108ed8);
      uVar3 = FUN_6110c934();
      pcVar5 = param_1 + 0x1f;
      while (uVar3 != 0) {
        pcVar5 = pcVar5 + -1;
        *pcVar5 = (char)uVar3 + (char)(uVar3 / 10) * -10 + '0';
        uVar3 = uVar3 / 10;
      }
      if (((int)param_4 < 0) && (iVar2 != 0)) {
        iVar2 = iVar2 + -1;
        param_1[iVar2] = 0x2d;
      }
      return param_1 + iVar2;
    }
    iVar2 = DAT_61108ed4 - uVar4;
    for (; cVar1 = *(char *)(iVar2 + uVar4), cVar1 != '\0'; uVar4 = uVar4 + 1) {
      param_1[uVar4] = cVar1;
    }
  }
  param_1[uVar4] = 0;
  return param_1;
}

