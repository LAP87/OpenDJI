/* FUN_61107630 @ 0x61107630 */

void FUN_61107630(int param_1,undefined4 param_2,undefined4 param_3)

{
  uint *puVar1;
  undefined4 *puVar2;
  int iVar3;
  byte *pbVar4;
  undefined4 uVar5;
  int iVar6;
  uint uVar7;
  uint uVar8;
  undefined1 auStack_80 [96];
  
  puVar1 = DAT_611076dc;
  pbVar4 = (byte *)(param_1 + -1);
  uVar8 = 0;
  while( true ) {
    pbVar4 = pbVar4 + 1;
    uVar7 = (uint)*pbVar4;
    if (uVar7 == 0) break;
    if (uVar7 < 0x47) {
      if (uVar7 < 0x41) {
        uVar7 = uVar7 - 0x30;
        if (9 < uVar7) break;
      }
      else {
        uVar7 = uVar7 - 0x37;
      }
    }
    else {
      if (5 < uVar7 - 0x61) break;
      uVar7 = uVar7 - 0x57;
    }
    uVar8 = uVar7 | uVar8 << 4;
  }
  *DAT_611076dc = 0;
  iVar3 = DAT_611076f8;
  if (*DAT_611076e0 < uVar8) {
    FUN_6110759c(DAT_611076e4);
  }
  else {
    FUN_61109384(auStack_80,0x40,DAT_611076e8,uVar8);
    uVar5 = FUN_61109622(auStack_80);
    iVar6 = (**(code **)(iVar3 + 0x24))(auStack_80,uVar5);
    puVar2 = DAT_611076ec;
    if (-1 < iVar6) {
      FUN_61100bda(*DAT_611076ec,param_3);
      uVar7 = (**(code **)(iVar3 + 0x20))(*puVar2,uVar8);
      uVar5 = DAT_611076f4;
      if (((int)uVar7 < 0) || (uVar7 != uVar8)) {
        *DAT_611076f0 = 3;
      }
      else {
        *puVar1 = uVar8;
        FUN_611075a8(uVar5);
      }
    }
  }
  return;
}

