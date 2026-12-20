/* FUN_61107540 @ 0x61107540 */

void FUN_61107540(int param_1)

{
  int iVar1;
  undefined4 uVar2;
  code *pcVar3;
  undefined1 auStack_60 [80];
  
  if ((*DAT_61107588 == 1) && (param_1 != 0)) {
    iVar1 = FUN_61109384(auStack_60,0x40,DAT_6110758c,param_1);
    if (iVar1 < 0) {
      FUN_611070e8(0xffffffff,DAT_61107590,DAT_61107594);
    }
    pcVar3 = *(code **)(DAT_61107598 + 0x24);
    uVar2 = FUN_61109622(auStack_60);
    (*pcVar3)(auStack_60,uVar2);
  }
  return;
}

