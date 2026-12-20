/* FUN_61100298 @ 0x61100298 */

void FUN_61100298(void)

{
  undefined4 uVar1;
  uint uVar2;
  undefined4 in_r3;
  
  FUN_61103648();
  FUN_611014a4();
  FUN_61101364(DAT_611002dc);
  uVar2 = FUN_61100278();
  if (uVar2 < 0x27) {
    FUN_611070e8(0,DAT_611002e4,uVar2,*(undefined4 *)(DAT_611002e0 + uVar2 * 4),in_r3);
  }
  else {
    FUN_611070e8(0xffffffff,DAT_611002e8);
  }
  FUN_611002f8();
  uVar1 = DAT_611002ec;
  *DAT_611002f0 = DAT_611002ec;
  *DAT_611002f4 = uVar1;
  return;
}

