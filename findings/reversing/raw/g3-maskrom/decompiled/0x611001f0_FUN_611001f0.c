/* FUN_611001f0 @ 0x611001f0 */

void FUN_611001f0(void)

{
  byte *pbVar1;
  int iVar2;
  uint uVar3;
  
  pbVar1 = DAT_61100268;
  FUN_61102c80(0);
  FUN_61102ca0(1);
  FUN_611014b8();
  pbVar1[0] = 0;
  pbVar1[1] = 0;
  iVar2 = FUN_61101760(pbVar1);
  if (iVar2 != 0) {
    FUN_611070e8(0xffffffff,DAT_6110026c);
  }
  uVar3 = (uint)*pbVar1;
  FUN_611070e8(0,DAT_61100270,(uVar3 & 0x7f) >> 5,(uVar3 & 0x1f) >> 1,uVar3 & 1);
  FUN_6110311c((*pbVar1 & 0x1f) >> 1);
  FUN_6110453c(1,2);
  thunk_FUN_611031f4(2,0);
  FUN_611001b0();
  iVar2 = FUN_61103720();
  if (iVar2 == 0) {
    FUN_611070e8(0,DAT_61100274);
    return;
  }
  return;
}

