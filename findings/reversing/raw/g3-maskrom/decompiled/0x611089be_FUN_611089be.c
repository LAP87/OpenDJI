/* FUN_611089be @ 0x611089be */

int FUN_611089be(int param_1,undefined4 param_2,int param_3,int param_4,int param_5,uint param_6,
                undefined1 *param_7)

{
  bool bVar1;
  char extraout_r2;
  undefined1 uVar2;
  uint uVar3;
  int iVar4;
  bool bVar5;
  undefined8 uVar6;
  
  bVar1 = false;
  iVar4 = param_4;
  if ((param_6 & 0x400) != 0) {
    if (param_4 < 0) {
      bVar5 = param_3 != 0;
      param_3 = -param_3;
      bVar1 = true;
      iVar4 = -param_4 - (uint)bVar5;
    }
    else {
      bVar1 = false;
    }
  }
  uVar6 = CONCAT44(iVar4,param_3);
  param_5 = param_5 + -1;
  *(undefined1 *)(param_1 + param_5) = 0;
  while( true ) {
    iVar4 = (int)((ulonglong)uVar6 >> 0x20);
    uVar3 = (uint)uVar6;
    param_5 = param_5 + -1;
    if (iVar4 == 0 && uVar3 < 10) break;
    FUN_6110c974(uVar3,iVar4,10,0,param_4);
    uVar6 = FUN_6110c974(uVar3,iVar4,10,0);
    *(char *)(param_1 + param_5) = extraout_r2 + '0';
  }
  *(char *)(param_1 + param_5) = (char)uVar6 + '0';
  if (bVar1) {
    uVar2 = 0x2d;
  }
  else if ((int)(param_6 << 0x16) < 0) {
    uVar2 = 0x2b;
  }
  else {
    if (-1 < (int)(param_6 << 0x12)) {
      *param_7 = 0;
      return param_1 + param_5;
    }
    uVar2 = 0x20;
  }
  *param_7 = uVar2;
  return param_1 + param_5;
}

