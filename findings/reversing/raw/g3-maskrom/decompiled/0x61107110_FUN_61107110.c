/* FUN_61107110 @ 0x61107110 */

void FUN_61107110(int param_1,uint param_2)

{
  undefined1 uVar1;
  int iVar2;
  undefined4 *puVar3;
  uint uVar4;
  int iVar5;
  uint uVar6;
  uint uVar7;
  uint uVar8;
  undefined1 local_38 [4];
  undefined4 auStack_34 [4];
  
  iVar5 = param_1;
  for (uVar4 = 0; uVar4 < param_2; uVar4 = uVar4 + 0x10) {
    uVar7 = param_2 - uVar4;
    if (0xf < uVar7) {
      uVar7 = 0x10;
    }
    FUN_61109434(DAT_611071c0,iVar5);
    uVar6 = uVar7 + 3 >> 2;
    puVar3 = (undefined4 *)(iVar5 + -4);
    for (uVar8 = 0; uVar8 != uVar6; uVar8 = uVar8 + 1) {
      puVar3 = puVar3 + 1;
      *(undefined4 *)(local_38 + (-uVar4 - param_1) + (int)puVar3) = *puVar3;
      FUN_61109434(DAT_611071c4);
    }
    for (; uVar6 != 4; uVar6 = uVar6 + 1) {
      FUN_61109434(DAT_611071c8);
    }
    FUN_61109434(DAT_611071cc);
    uVar6 = 0;
    do {
      uVar1 = local_38[uVar6];
      if ((uVar6 < (uVar7 + 3 & 0xfffffffc)) && (iVar2 = FUN_61108990(uVar1), iVar2 != 0)) {
        FUN_61109434(DAT_611071d0,uVar1);
      }
      else {
        FUN_61109434(DAT_611071d4);
      }
      uVar6 = uVar6 + 1;
    } while (uVar6 != 0x10);
    FUN_61109434(DAT_611071d8);
    iVar5 = iVar5 + 0x10;
  }
  return;
}

