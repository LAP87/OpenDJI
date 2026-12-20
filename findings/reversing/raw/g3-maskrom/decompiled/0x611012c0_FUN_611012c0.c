/* FUN_611012c0 @ 0x611012c0 */

void FUN_611012c0(void)

{
  uint *puVar1;
  uint *puVar2;
  undefined4 uVar3;
  int iVar4;
  uint uVar5;
  code *pcVar6;
  bool bVar7;
  
  puVar2 = DAT_611012fc;
  uVar5 = *DAT_611012fc;
  puVar1 = DAT_611012fc + 1;
  *DAT_611012fc = uVar5 + 1;
  puVar2[1] = *puVar1 + (uint)(0xfffffffe < uVar5);
  FUN_61100b98();
  pcVar6 = (code *)*DAT_61101300;
  if (pcVar6 == (code *)0x0) {
    bVar7 = false;
  }
  else {
    uVar3 = FUN_61101270();
    iVar4 = (*pcVar6)(*DAT_61101304,uVar3);
    bVar7 = iVar4 == 1;
  }
  if (bVar7) {
    *(uint *)(DAT_61100bb4 + 4) = *(uint *)(DAT_61100bb4 + 4) | 0x10000000;
  }
  bVar7 = (bool)isCurrentModePrivileged();
  if (bVar7) {
    getCurrentExceptionNumber();
  }
  enableIRQinterrupts();
  return;
}

