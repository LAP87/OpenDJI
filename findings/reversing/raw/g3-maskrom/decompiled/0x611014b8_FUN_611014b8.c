/* FUN_611014b8 @ 0x611014b8 */

undefined4 FUN_611014b8(void)

{
  char *pcVar1;
  undefined4 *puVar2;
  uint *puVar3;
  uint *puVar4;
  int *piVar5;
  undefined4 uVar6;
  int iVar7;
  uint uVar8;
  
  pcVar1 = DAT_61101584;
  if (*DAT_61101584 != '\0') {
    return 0;
  }
  FUN_611070e8(1,DAT_61101588);
  FUN_611017fc();
  puVar2 = DAT_6110158c;
  *DAT_6110158c = DAT_61101590;
  puVar2[1] = puVar2[1] | 0x10;
  uVar8 = 0;
  do {
    piVar5 = DAT_611015a0;
    puVar4 = DAT_6110159c;
    puVar3 = DAT_61101594;
    if (-1 < (int)(puVar2[1] << 0x1b)) {
      if (uVar8 < 10000) {
        *DAT_61101594 = *DAT_61101594 | 1;
        *puVar4 = ~(~(*puVar4 >> 10) << 10);
        *DAT_611015a4 = *DAT_611015a4 & 0xfffffff8 | 5;
        FUN_611025bc(100);
        *DAT_611015a8 = *DAT_611015a8 | 0x1000000;
        *puVar3 = *puVar3 | 8;
        *DAT_611015ac = *DAT_611015ac | 1;
        iVar7 = 10000;
        do {
          if (*piVar5 << 7 < 0) {
            *DAT_611015b4 = 0x1000000;
            *pcVar1 = '\x01';
            return 0;
          }
          FUN_611025bc(1);
          iVar7 = iVar7 + -1;
        } while (iVar7 != 0);
        uVar6 = DAT_611015b0;
        goto LAB_61101564;
      }
      break;
    }
    uVar8 = uVar8 + 1;
    FUN_611025bc(1);
  } while (uVar8 != 50000);
  uVar6 = DAT_61101598;
LAB_61101564:
  FUN_61109434(uVar6);
  return 0xffffffff;
}

