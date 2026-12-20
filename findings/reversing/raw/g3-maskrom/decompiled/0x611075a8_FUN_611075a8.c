/* FUN_611075a8 @ 0x611075a8 */

void FUN_611075a8(int param_1)

{
  int *piVar1;
  undefined4 uVar2;
  code *pcVar3;
  undefined1 auStack_60 [80];
  
  piVar1 = DAT_61107530;
  if (*DAT_61107530 == 1) {
    if (param_1 == 0) {
      param_1 = DAT_61107534;
    }
    FUN_61109384(auStack_60,0x40,DAT_61107538,DAT_611075b0,param_1);
    *piVar1 = 2;
    pcVar3 = *(code **)(DAT_6110753c + 0x24);
    uVar2 = FUN_61109622(auStack_60);
    (*pcVar3)(auStack_60,uVar2);
  }
  return;
}

