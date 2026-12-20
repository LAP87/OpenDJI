/* FUN_61100f4c @ 0x61100f4c */

void FUN_61100f4c(uint param_1,uint param_2,uint param_3)

{
  bool bVar1;
  uint *puVar2;
  uint *puVar3;
  uint *puVar4;
  uint *puVar5;
  uint uVar6;
  uint uVar7;
  
  puVar2 = DAT_61100fdc;
  if (param_2 == 0) {
                    /* WARNING: Subroutine does not return */
    FUN_61107094();
  }
  uVar7 = param_2 - 1;
  puVar3 = (uint *)0x0;
  do {
    bVar1 = false;
    puVar5 = (uint *)0x0;
    for (puVar4 = DAT_61100fd8; puVar4 != puVar2; puVar4 = puVar4 + 4) {
      if (puVar4 == puVar3) {
        bVar1 = true;
      }
      if (((((param_1 & puVar4[1]) != 0) && (uVar6 = *puVar4, uVar6 <= param_3)) && (uVar7 <= uVar6)
          ) && ((puVar5 == (uint *)0x0 || (uVar6 < *puVar5)))) {
        if ((uVar6 < param_2) || (uVar6 <= uVar7)) {
          if (((uVar6 == uVar7) && (puVar4 != puVar3)) && (bVar1)) {
            puVar3 = puVar4;
            goto LAB_61100fba;
          }
        }
        else {
          puVar5 = puVar4;
        }
      }
    }
    puVar3 = puVar5;
    if (puVar5 == (uint *)0x0) {
      return;
    }
LAB_61100fba:
    (*(code *)puVar3[2])(*puVar3);
    uVar7 = *puVar3;
  } while( true );
}

