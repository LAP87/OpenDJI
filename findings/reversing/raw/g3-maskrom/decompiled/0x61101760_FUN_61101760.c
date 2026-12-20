/* FUN_61101760 @ 0x61101760 */

undefined4 FUN_61101760(undefined4 param_1)

{
  char *pcVar1;
  int iVar2;
  undefined4 uVar3;
  undefined1 auStack_48 [52];
  
  pcVar1 = DAT_611017cc;
  if (*DAT_611017c8 == 0) {
    uVar3 = 0;
  }
  else if (*DAT_611017cc == '\0') {
    iVar2 = FUN_611015b8(DAT_611017d4,*DAT_611017c8 & 0xff,0,auStack_48,1);
    if (iVar2 == 0) {
      iVar2 = FUN_61101854(auStack_48,param_1);
      uVar3 = DAT_611017d0;
      if (iVar2 == 0) {
        *pcVar1 = '\x01';
        FUN_611087a6(uVar3,param_1,2);
        return 0;
      }
      uVar3 = DAT_611017dc;
    }
    else {
      uVar3 = DAT_611017d8;
    }
    FUN_611070e8(0xffffffff,uVar3);
    uVar3 = 0xffffffff;
  }
  else {
    FUN_611087a6(param_1,DAT_611017d0,2);
    uVar3 = 0;
  }
  return uVar3;
}

