/* FUN_611075b4 @ 0x611075b4 */

void FUN_611075b4(undefined4 param_1)

{
  undefined4 uVar1;
  int iVar2;
  int *piVar3;
  undefined1 auStack_50 [68];
  
  uVar1 = FUN_61109622();
  iVar2 = FUN_61109630(DAT_61107620,param_1,uVar1);
  piVar3 = (int *)*DAT_61107624;
  if (iVar2 == 0) {
    for (; piVar3 != (int *)0x0; piVar3 = (int *)*piVar3) {
      FUN_611095f4(auStack_50,piVar3[1],0x40);
      FUN_611095b4(auStack_50,DAT_61107628,0x40);
      FUN_611095b4(auStack_50,piVar3[2],0x40);
      FUN_61107540(auStack_50);
      FUN_61108834(auStack_50,0,0x40);
    }
  }
  else {
    for (; piVar3 != (undefined4 *)0x0; piVar3 = (int *)*piVar3) {
      iVar2 = FUN_6110958c(piVar3[1],param_1);
      if (iVar2 == 0) {
        uVar1 = piVar3[2];
        goto LAB_61107618;
      }
    }
  }
  uVar1 = DAT_6110762c;
LAB_61107618:
  FUN_611075a8(uVar1);
  return;
}

