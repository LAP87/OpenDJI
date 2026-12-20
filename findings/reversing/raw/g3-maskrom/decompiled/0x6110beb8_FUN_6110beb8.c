/* FUN_6110beb8 @ 0x6110beb8 */

uint * FUN_6110beb8(int param_1,uint param_2)

{
  bool bVar1;
  uint *puVar2;
  uint *puVar3;
  uint uVar4;
  uint uVar5;
  uint *puVar6;
  uint uVar7;
  uint *puVar8;
  uint *puVar9;
  
  puVar2 = DAT_6110bff4;
  if ((param_2 - 1 & param_2) != 0) {
    return (uint *)0x0;
  }
  uVar7 = param_1 + 8;
  if (uVar7 < 0xc) {
    uVar7 = 0xc;
  }
  uVar7 = uVar7 + 3 & 0xfffffffc;
  if (param_2 != 0) {
    if (param_2 < 0x10) {
      param_2 = 0x10;
    }
    uVar7 = uVar7 + param_2;
  }
  puVar9 = DAT_6110bff4 + 0xb;
  bVar1 = false;
  do {
    FUN_6110be20();
    puVar3 = DAT_6110bff4;
    for (puVar8 = (uint *)puVar2[0xc]; puVar8 != puVar9; puVar8 = (uint *)puVar8[1]) {
      if (uVar7 <= puVar8[2]) {
        puVar6 = (uint *)puVar8[1];
        if (puVar6 == puVar9) {
          puVar6 = (uint *)0x0;
        }
        FUN_6110be0c(puVar8);
        if (uVar7 + 0xc < puVar8[2]) {
          uVar4 = (int)puVar8 + uVar7;
          *(uint *)(uVar4 + 8) = puVar8[2] - uVar7;
          puVar8[2] = uVar7;
          if (puVar6 == (uint *)0x0) {
            *(uint *)((int)puVar8 + uVar7) = puVar3[0xb];
            *(undefined4 *)(uVar4 + 4) = DAT_6110bff8;
            *(uint *)(puVar3[0xb] + 4) = uVar4;
            puVar3[0xb] = uVar4;
          }
          else {
            *(uint *)((int)puVar8 + uVar7) = *puVar6;
            uVar7 = *puVar6;
            *(uint **)(uVar4 + 4) = puVar6;
            *(uint *)(uVar7 + 4) = uVar4;
            *puVar6 = uVar4;
          }
        }
        puVar6 = puVar8 + 2;
        uVar7 = *puVar6;
        if (param_2 != 0) {
          puVar6 = (uint *)((int)puVar6 + (param_2 - 1) & -param_2);
        }
        uVar4 = puVar3[2];
        uVar5 = puVar3[3];
        puVar6[-2] = (uint)puVar8;
        uVar4 = uVar4 - uVar7;
        puVar6[-1] = uVar7;
        puVar3[2] = uVar4;
        if (uVar4 < uVar5) {
          puVar2[3] = uVar4;
        }
        goto LAB_6110bf7e;
      }
    }
    puVar6 = (uint *)0x0;
LAB_6110bf7e:
    FUN_61101bc0(DAT_6110bffc);
    if (puVar6 != (uint *)0x0) {
      return puVar6;
    }
    if (bVar1) {
      return (uint *)0x0;
    }
    uVar5 = uVar7 + 0xfff & 0xfffff000;
    uVar4 = thunk_FUN_61106a34(uVar7 + 0xfff >> 0xc,0xffffffff);
    if (uVar4 == 0) {
      FUN_61109434(DAT_6110c004,DAT_6110c000,0x1ea,uVar5);
      return (uint *)0x0;
    }
    *(uint *)(uVar4 + 8) = uVar5;
    FUN_6110be30();
    if ((uVar4 < *puVar2) || (*puVar2 == 0)) {
      *puVar3 = uVar4;
    }
    if (puVar3[1] + *puVar3 < uVar4 + uVar5) {
      puVar2[1] = (uVar4 + uVar5) - *puVar3;
    }
    if ((int)uVar5 < 0) {
      return (uint *)0x0;
    }
    bVar1 = true;
  } while( true );
}

